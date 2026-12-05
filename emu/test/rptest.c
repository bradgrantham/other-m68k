/* Host-side unit test of the RP2354B model (../rp.c): the messages it puts on the link, in
 * what order and when.  io.c and main.c are replaced by the few functions below: a receiver
 * that holds one byte until the "BIOS" reads it, and a clock that ticks once a video line. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>

#include "hw.h"
#include "link.h"
#include "emu.h"
#include "io.h"
#include "rp.h"

struct emu_opts opts;
static uint64_t now;
uint64_t emu_cycles(void) { return now; }

#define LINE   912u                             /* CPU clocks between ticks */
#define MS(x)  ((uint64_t)(x) * CPU_CLOCK_HZ / 1000)
#define FRAME  (11u * (CPU_CLOCK_HZ / LINK_CLOCK_HZ))

static int ready;
static uint64_t read_delay;                     /* the BIOS reads a byte this long after it arrives */
static uint64_t arrived;
static struct { uint64_t t; uint16_t d; } rx[4096];
static int nrx;

void io_link_deliver(uint16_t data9, int frame_error)
{
    (void)frame_error;
    if (ready) { printf("FAIL: a byte was delivered while the last one was unread\n"); exit(1); }
    ready = 1;
    arrived = now;
    if (nrx < 4096) { rx[nrx].t = now; rx[nrx].d = data9; nrx++; }
}
int io_link_ready(void) { return ready; }

static void run_to(uint64_t t)
{
    while (now < t) {
        now += LINE;
        if (ready && now - arrived >= read_delay)
            ready = 0;
        rp_tick(now);
    }
}

static int fails, checks;
static void check(int ok, const char *what)
{
    checks++;
    if (!ok) { fails++; printf("FAIL: %s\n", what); }
}

static int parity_ok(uint16_t d)
{
    int ones = 0;
    for (int i = 0; i < 9; i++) ones += (d >> i) & 1;
    return ones & 1;
}

/* the bytes received from index `from` on, as text: "A0 09 01" */
static const char *bytes_from(int from)
{
    static char buf[4096];
    char *p = buf;
    buf[0] = 0;
    for (int i = from; i < nrx && p < buf + sizeof buf - 4; i++)
        p += sprintf(p, "%s%02X", i > from ? " " : "", rx[i].d & 0xFF);
    return buf;
}

static void expect(int from, const char *want, const char *what)
{
    checks++;
    if (strcmp(bytes_from(from), want)) {
        fails++;
        printf("FAIL: %s: got \"%s\", want \"%s\"\n", what, bytes_from(from), want);
    }
}

/* a MOUSE message at rx[i..i+3], taken apart as the BIOS will */
static int mouse_at(int i, int *dx, int *dy, int *dz, int *buttons)
{
    if (i + 4 > nrx) return 0;
    int b0 = rx[i].d & 0xFF, b1 = rx[i + 1].d & 0xFF, b2 = rx[i + 2].d & 0xFF, b3 = rx[i + 3].d & 0xFF;
    if ((b0 & LINK_MOUSE_MASK) != LINK_MOUSE || ((b1 | b2 | b3) & 0x80)) return 0;
    *dx = b1 | ((b3 & LINK_MOUSE_X7) ? 0x80 : 0) | ((b0 & LINK_MOUSE_X8) ? ~0xFF : 0);
    *dy = b2 | ((b3 & LINK_MOUSE_Y7) ? 0x80 : 0) | ((b0 & LINK_MOUSE_Y8) ? ~0xFF : 0);
    *dz = (b3 & LINK_MOUSE_WHEEL) | ((b3 & 0x10) ? ~0x1F : 0);
    *buttons = b0 & LINK_MOUSE_BUTTONS;
    return 1;
}

int main(int argc, char **argv)
{
    const char *mode = argc > 1 ? argv[1] : "main";
    int dx, dy, dz, b, n;

    if (!strcmp(mode, "off")) {                 /* --rp off: silence */
        rp_enable(0);
        rp_reset();
        rp_command(0, LINK_CMD_STATUS);
        rp_key(SDL_SCANCODE_A, 1);
        rp_type_text("hello\n\\<m:5,5>");
        run_to(MS(2000));
        check(nrx == 0, "no firmware: nothing is ever sent");
        check(!rp_mouse_present(), "no firmware: no mouse for the window to take");
        goto done;
    }
    if (!strcmp(mode, "nokbd")) {               /* --keyboard none, --mouse plain */
        rp_keyboard_kind(0);
        rp_mouse_kind(1);
        rp_reset();
        rp_key(SDL_SCANCODE_A, 1);
        run_to(MS(800));
        rp_type_text("ab\\<m:3,-4>\\<m:w2>");
        run_to(MS(2000));
        expect(0, "A0 0A 01 E0 03 7C 20", "no keyboard: one STATUS (mouse, no wheel, restarted), no keys, the move, no wheel");
        check(rp_queue_empty(), "no keyboard: --type's keys are dropped and its queue empties");
        goto done;
    }
    if (!strcmp(mode, "parity")) {              /* --link-bad-parity 2 */
        opts.link_bad_parity = 2;
        rp_reset();
        run_to(MS(600));
        check(nrx == 3 && parity_ok(rx[0].d) && !parity_ok(rx[1].d) && parity_ok(rx[2].d), "the second byte, and only it, has wrong parity");
        goto done;
    }
    if (!strcmp(mode, "held")) {                /* a key held from power-on is sent when the keyboard is found */
        rp_reset();
        rp_key(SDL_SCANCODE_ESCAPE, 1);
        run_to(MS(499));
        check(nrx == 0, "nothing before the keyboard is found");
        run_to(MS(600));
        expect(0, "A0 09 01 82 29", "STATUS, then the held key as a press");
        goto done;
    }
    if (!strcmp(mode, "early")) {               /* a STATUS asked for before anything is found */
        rp_reset();
        run_to(MS(10));
        rp_command(now, LINK_CMD_STATUS);
        uint64_t asked = now;
        run_to(MS(20));
        expect(0, "A0 08 01", "asked early: nothing plugged in yet, restarted");
        check(nrx == 3 && rx[0].t - asked <= FRAME + 2 * LINE && rx[2].t - asked <= 3 * (FRAME + 2 * LINE),
              "the answer's first byte is there within a frame time and two lines, the whole within three");
        run_to(MS(800));
        expect(3, "A0 01 01 A0 07 01", "then a STATUS at each finding, without the restart flag");
        goto done;
    }

    /* ---- the main run: a keyboard and a mouse with a wheel ---- */
    rp_reset();
    run_to(MS(499));
    check(nrx == 0, "silent until the keyboard is found");
    run_to(MS(510));
    expect(0, "A0 09 01", "keyboard found at 0.5 s: STATUS with KBD and RESTART, version 1");
    check(nrx == 3 && rx[0].t >= MS(500) + FRAME - LINE && rx[0].t <= MS(500) + FRAME + 2 * LINE, "its first byte arrives one frame time after 0.5 s");
    check(nrx == 3 && rx[1].t - rx[0].t >= FRAME && rx[1].t - rx[0].t <= FRAME + 2 * LINE, "a byte follows the one before by a frame time");
    for (int i = 0; i < nrx; i++) check(parity_ok(rx[i].d), "odd parity");
    run_to(MS(699));
    check(nrx == 3, "nothing more until the mouse is found");
    run_to(MS(710));
    expect(3, "A0 07 01", "mouse found at 0.7 s: STATUS with KBD, MOUSE and WHEEL, no RESTART");

    n = nrx;                                    /* keys */
    rp_key(SDL_SCANCODE_A, 1);
    rp_key(SDL_SCANCODE_A, 1);                  /* the host's repeat */
    run_to(now + MS(5));
    rp_key(SDL_SCANCODE_A, 0);
    rp_key(SDL_SCANCODE_A, 0);
    rp_key(SDL_SCANCODE_RCTRL, 1);
    rp_key(SDL_SCANCODE_RCTRL, 0);
    rp_key(600, 1);                             /* not on the keyboard page */
    run_to(now + MS(10));
    expect(n, "82 04 80 04 83 64 81 64", "A down once, A up once, right Ctrl (0xE4) down and up");

    n = nrx;                                    /* commands */
    rp_command(now, LINK_CMD_LEDS | LINK_LED_CAPS);
    check(rp_leds() == LINK_LED_CAPS, "the lights are kept");
    rp_command(now, LINK_CMD_STATUS);
    rp_command(now, LINK_CMD_STATUS);
    rp_command(now, 0x7F);
    run_to(now + MS(10));
    expect(n, "A0 07 01", "two requests waiting together are one STATUS; an unknown command is ignored");

    n = nrx;                                    /* a STATUS that is asked for is followed by the keys that are down */
    rp_key(SDL_SCANCODE_D, 1);
    rp_key(SDL_SCANCODE_LSHIFT, 1);
    run_to(now + MS(10));
    expect(n, "82 07 83 61", "D and left Shift go down");
    n = nrx;
    rp_command(now, LINK_CMD_STATUS);
    rp_command(now, LINK_CMD_STATUS);
    run_to(now + MS(10));
    expect(n, "A0 07 01 82 07 83 61", "asked while they are held: the STATUS, then a press for each, once");
    n = nrx;
    rp_key(SDL_SCANCODE_D, 0);
    rp_key(SDL_SCANCODE_LSHIFT, 0);
    run_to(now + MS(10));
    rp_command(now, LINK_CMD_STATUS);
    run_to(now + MS(10));
    expect(n, "80 07 81 61 A0 07 01", "let go, and asked again: the STATUS alone");

    n = nrx;                                    /* the mouse: a large move goes in two messages */
    run_to(now + MS(20));
    rp_mouse_move(300, -5);
    run_to(now + MS(40));
    check(nrx == n + 8 && mouse_at(n, &dx, &dy, &dz, &b) && dx == 255 && dy == -5 && dz == 0 && b == 0, "move 300,-5: first message 255,-5");
    check(nrx == n + 8 && mouse_at(n + 4, &dx, &dy, &dz, &b) && dx == 45 && dy == 0 && dz == 0 && b == 0, "the rest, 45,0, in the next");
    check(nrx == n + 8 && rx[n + 4].t - rx[n].t >= CPU_CLOCK_HZ / LINK_MOUSE_RATE, "the two are at least a sixtieth of a second apart");
    for (int i = n; i < nrx; i++) check(parity_ok(rx[i].d), "odd parity");

    n = nrx;                                    /* a click between two sends is two messages */
    rp_mouse_move(-300, 7);
    rp_mouse_button(1, 1);
    rp_mouse_move(2, 2);
    rp_mouse_button(1, 0);
    rp_mouse_wheel(-20);
    run_to(now + MS(120));
    check(nrx == n + 20, "five messages");
    check(mouse_at(n, &dx, &dy, &dz, &b) && dx == -256 && dy == 7 && b == 0, "the movement before the press, button up");
    check(mouse_at(n + 4, &dx, &dy, &dz, &b) && dx == -44 && dy == 0 && b == 0, "the rest of it, button still up");
    check(mouse_at(n + 8, &dx, &dy, &dz, &b) && dx == 2 && dy == 2 && b == 1, "the press, with the movement made while it was down");
    check(mouse_at(n + 12, &dx, &dy, &dz, &b) && dx == 0 && dy == 0 && dz == -16 && b == 0, "the release, with 16 notches of the wheel");
    check(mouse_at(n + 16, &dx, &dy, &dz, &b) && dz == -4 && b == 0, "the other 4 notches");
    n = nrx;
    run_to(now + MS(200));
    check(nrx == n, "a mouse at rest sends nothing");

    n = nrx;                                    /* a slow BIOS: nothing is lost, nothing starts while a byte waits */
    read_delay = MS(3);
    rp_key(SDL_SCANCODE_B, 1);
    rp_key(SDL_SCANCODE_B, 0);
    rp_mouse_button(2, 1);
    run_to(now + MS(40));
    expect(n, "82 05 80 05 C2 00 00 00", "with each byte read 3 ms late: the keys whole, then the mouse message whole");
    check(nrx == n + 8 && rx[n + 1].t - rx[n].t >= MS(3), "the next byte waited for the read");
    read_delay = 0;
    rp_mouse_button(2, 0);
    run_to(now + MS(40));

    n = nrx;                                    /* --type */
    rp_type_text("aB\\n\\^s\\<S-end>\\<f3>");
    run_to(now + MS(100));
    expect(n, "82 04 80 04 83 61 82 05 80 05 81 61 82 28 80 28 83 60 82 16 80 16 81 60 83 61 82 4D 80 4D 81 61 82 3C 80 3C",
           "typed: a, B with Shift round it, Enter, Ctrl-S, Shift-End, F3");
    check(nrx > n + 2 && rx[n + 2].t - rx[n].t >= MS(1) && rx[n + 2].t - rx[n].t <= MS(2), "typed key events are 1.5 ms apart");
    check(rp_queue_empty(), "the queue is empty afterwards");

    n = nrx;
    rp_type_text("x\\py\\<m:10,-5>\\<m:+l>\\<m:-l>\\<m:w2>z");
    run_to(now + MS(700));
    expect(n, "82 1B 80 1B 82 1C 80 1C E0 0A 7B 20 C1 00 00 00 C0 00 00 00 C0 00 00 02 82 1D 80 1D",
           "typed with a pause and four steps of the mouse, each a message, in order");
    check(nrx == n + 28 && rx[n + 4].t - rx[n + 3].t >= MS(499), "\\p waits half a second");
    check(nrx == n + 28 && rx[n + 12].t - rx[n + 8].t >= MS(19) && rx[n + 12].t - rx[n + 8].t <= MS(22), "steps of the mouse are 20 ms apart");

    n = nrx;                                    /* --type holds a key across other steps */
    rp_type_text("\\<+a>\\p\\<m:1,0>\\<-a>\\<+right>\\<-right>\\<+esc>\\<-esc>\\<+nokey>");
    run_to(now + MS(300));
    expect(n, "82 04", "\\<+a>: A goes down and stays down");
    rp_command(now, LINK_CMD_STATUS);
    run_to(now + MS(400));
    expect(n, "82 04 A0 07 01 82 04 C0 01 00 00 80 04 82 4F 80 4F 82 29 80 29",
           "held through a status request (told again), a pause and a mouse step, then let go; an arrow and Esc by name");
    check(nrx == n + 21 && rx[n + 11].t - rx[n].t >= MS(519), "A was down for the pause and the step, over half a second");
    check(rp_queue_empty(), "an unknown name is passed over");

    n = nrx;                                    /* the reset button: what was going out is dropped, the RP2354B is not restarted */
    rp_key(SDL_SCANCODE_E, 1);
    run_to(now + MS(10));
    rp_key(SDL_SCANCODE_C, 1);
    rp_key(SDL_SCANCODE_C, 0);
    run_to(now + MS(1) / 2);
    rp_reset();
    ready = 0;
    run_to(now + MS(20));
    expect(n, "82 08", "after a reset nothing of the old messages arrives, and nothing is volunteered");
    rp_command(now, LINK_CMD_STATUS);
    run_to(now + MS(10));
    expect(n, "82 08 A0 07 01 82 08", "asked after the reset: what is plugged in, no restart flag, and the key held through it");
    rp_key(SDL_SCANCODE_E, 0);
    run_to(now + MS(10));
    expect(n, "82 08 A0 07 01 82 08 80 08", "and its release when it comes");

done:
    printf("%s: rptest %s: %d checks, %d failed\n", fails ? "FAIL" : "PASS", mode, checks, fails);
    return fails != 0;
}
