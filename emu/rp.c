/* The RP2354B as the 68000 sees it: USB keyboard and mouse -> messages on the link.
 *
 * On the board an RP2354B is the USB host for a keyboard and a mouse, and tells the 68000
 * what they do in messages of the board's own (spec/board.json, "link"; generated/link.h):
 * KEY, MOUSE and STATUS, each a first byte with bit 7 set and one to three more with it
 * clear.  It clocks them into CPLD2's serial receiver as eleven-bit frames at
 * LINK_CLOCK_HZ, so a byte takes 0.55 ms, and CPLD2 holds the clock from the stop bit until
 * the 68000 has read LINKDATA: no frame starts while INTSTAT.LINKRDY is set.  The 68000
 * speaks to it by writing LINKDATA, which CPLD2 ignores and the RP2354B hears on the bus
 * (rp_command).
 *
 * What is modelled:
 *   - Time is counted from the emulator's power-on.  The RP2354B runs from time 0 and
 *     answers commands at once.  It finds the keyboard at 0.5 s and the mouse at 0.7 s and
 *     sends a STATUS at each.  The first STATUS that gets through, whenever that is, has
 *     LINK_STATUS_RESTART set.  The reset button does not restart it; what it was sending
 *     is dropped, as CPLD2's receiver forgets the frame it was in.
 *   - Keys: an SDL scancode is the USB usage number, so it goes into the KEY message as it
 *     is.  Each change is sent once; a held key is not sent again (the BIOS makes the
 *     repeats).  Keys already down when the keyboard is found are sent as presses then,
 *     and again after every STATUS the BIOS asks for: a BIOS that has just come out of
 *     reset asks, and so learns of a key held through the reset.
 *   - The mouse: movement, wheel and buttons gather and go out as MOUSE messages, at most
 *     LINK_MOUSE_RATE a second and none while nothing has changed.  Movement beyond nine
 *     bits, or a wheel beyond five, is carried to the next message.  Every change of the
 *     buttons has a message of its own, in order, with the movement that came before it
 *     sent before it.
 *   - Messages are never interleaved: one goes out whole before the next begins.  STATUS
 *     and KEY messages wait in a queue; a MOUSE message is made when its turn comes.
 *   - --type: keys, pauses and steps of the mouse, taken in order once the keyboard has
 *     been found (--keyboard none: the keys are dropped and the rest still happens).
 *
 * --io-trace prints every byte in either direction and the keyboard's lights when the BIOS
 * sets them. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>

#include "hw.h"
#include "link.h"
#include "emu.h"
#include "io.h"
#include "rp.h"

#define BIT_TIME        (CPU_CLOCK_HZ / LINK_CLOCK_HZ)
#define FRAME_TIME      (11u * BIT_TIME)                /* start, eight data, parity, stop */
#define KBD_FOUND_AT    (CPU_CLOCK_HZ / 2)              /* USB enumeration: half a second */
#define MOUSE_FOUND_AT  (CPU_CLOCK_HZ * 7ull / 10)
#define MOUSE_INTERVAL  (CPU_CLOCK_HZ / LINK_MOUSE_RATE)
#define TYPE_KEY_TIME   (CPU_CLOCK_HZ * 3ull / 2000)    /* --type: a key event every 1.5 ms, so a
                                                           character is 3 ms as it was on PS/2 */
#define TYPE_STEP_TIME  (CPU_CLOCK_HZ / 50)             /* --type: a step of the mouse is 20 ms */
#define FIRMWARE_VERSION 1

#define USAGE_FIRST 0x04
#define USAGE_LAST  0xE7

static int fitted = 1;                  /* --rp off clears it */
static int kbd_kind = 1, mouse_kind = 2;
static int kbd_found, mouse_found;
static int restart_pending = 1;         /* no STATUS has got through since it started */
static uint8_t leds;
static uint8_t held[32];                /* keys down, by usage number */

/* ---- what waits to be sent --------------------------------------------------------- */

enum { M_STATUS, M_KEY };
struct msg { uint8_t type, usage, down; };
#define MSGQ 512
static struct msg msgq[MSGQ];
static unsigned mq_head, mq_n;

static uint8_t cur[4];                  /* the message going out */
static int cur_n, cur_i;
static int cur_restart;                 /* it is a STATUS that says "restarted" */
static int in_flight;                   /* a frame is on the wire */
static uint64_t frame_end;
static long sent_count;

/* 1 = the message was added. */
static int msg_push(int type, int usage, int down)
{
    if (mq_n == MSGQ) {
        fprintf(stderr, "m68k-emu: link: the RP2354B's queue is full; a message is dropped\n");
        return 0;
    }
    if (type == M_STATUS)               /* one waiting STATUS says all there is to say */
        for (unsigned i = 0; i < mq_n; i++)
            if (msgq[(mq_head + i) % MSGQ].type == M_STATUS)
                return 0;
    msgq[(mq_head + mq_n++) % MSGQ] = (struct msg){ (uint8_t)type, (uint8_t)usage, (uint8_t)down };
    return 1;
}

static int key_held(int u) { return (held[u >> 3] >> (u & 7)) & 1; }

/* A STATUS, and after it a press for every key that is down: what the BIOS is told when a
 * keyboard is found and whenever it asks. */
static void status_and_held_keys(void)
{
    if (!msg_push(M_STATUS, 0, 0) || !kbd_found)
        return;
    for (int u = USAGE_FIRST; u <= USAGE_LAST; u++)
        if (key_held(u))
            msg_push(M_KEY, u, 1);
}

/* A key went down or came up, on the host's keyboard or in --type.  A key already in that
 * state is ignored. */
static void key_change(int u, int down)
{
    if (u < USAGE_FIRST || u > USAGE_LAST)      /* SDL's numbers past the keyboard page: not keys of a USB keyboard */
        return;
    if (key_held(u) == (down != 0))
        return;
    held[u >> 3] ^= (uint8_t)(1 << (u & 7));
    if (kbd_found)
        msg_push(M_KEY, u, down != 0);
}

/* ---- the mouse ------------------------------------------------------------------------
 *
 * What it has done and not yet reported, as a list of stretches: each is the movement and
 * wheel since the buttons last changed, with the buttons as they were during it.  A change
 * of the buttons starts a new stretch, so a press and a release between two messages are
 * two messages, and movement stays on the side of the change it happened on. */
struct stretch { int dx, dy, dz; uint8_t buttons; };
#define STRETCHES 64
static struct stretch st[STRETCHES];
static unsigned st_head, st_n = 1;      /* never empty: the last one gathers */
static uint8_t sent_buttons;
static uint64_t next_mouse;

static struct stretch *st_tail(void) { return &st[(st_head + st_n - 1) % STRETCHES]; }

void rp_mouse_kind(int kind) { mouse_kind = kind; }
void rp_keyboard_kind(int present) { kbd_kind = present; }
void rp_enable(int on) { fitted = on; }
int  rp_mouse_present(void) { return fitted && mouse_kind != 0; }
int  rp_leds(void) { return leds; }

void rp_mouse_move(int dx, int dy)
{
    if (!mouse_found)
        return;
    st_tail()->dx += dx;
    st_tail()->dy += dy;
}

void rp_mouse_wheel(int notches)
{
    if (mouse_found && mouse_kind == 2)
        st_tail()->dz += notches;
}

void rp_mouse_button(int mask, int down)
{
    struct stretch *t = st_tail();
    uint8_t b = (uint8_t)(down ? t->buttons | mask : t->buttons & ~mask);
    if (b == t->buttons)
        return;
    if (!mouse_found || st_n == STRETCHES) {    /* not reporting, or too far behind: only the state is kept */
        t->buttons = b;
        return;
    }
    st_n++;
    *st_tail() = (struct stretch){ 0, 0, 0, b };
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* The next MOUSE message into cur[], if the mouse has anything to say.  1 = made. */
static int mouse_message(void)
{
    struct stretch *h = &st[st_head];
    while (st_n > 1 && !h->dx && !h->dy && !h->dz && h->buttons == sent_buttons) {
        st_head = (st_head + 1) % STRETCHES;    /* said in full */
        st_n--;
        h = &st[st_head];
    }
    if (!h->dx && !h->dy && !h->dz && h->buttons == sent_buttons)
        return 0;
    int dx = clampi(h->dx, -256, 255), dy = clampi(h->dy, -256, 255), dz = clampi(h->dz, -16, 15);
    h->dx -= dx;
    h->dy -= dy;
    h->dz -= dz;
    sent_buttons = h->buttons;
    cur[0] = (uint8_t)(LINK_MOUSE | (h->buttons & LINK_MOUSE_BUTTONS)
                       | ((dx & 0x100) ? LINK_MOUSE_X8 : 0) | ((dy & 0x100) ? LINK_MOUSE_Y8 : 0));
    cur[1] = (uint8_t)(dx & 0x7F);
    cur[2] = (uint8_t)(dy & 0x7F);
    cur[3] = (uint8_t)(((dx & 0x80) ? LINK_MOUSE_X7 : 0) | ((dy & 0x80) ? LINK_MOUSE_Y7 : 0) | (dz & LINK_MOUSE_WHEEL));
    cur_n = LINK_MOUSE_BYTES;
    return 1;
}

/* ---- sending ------------------------------------------------------------------------- */

/* A byte as a frame carries it: the odd parity bit in bit 8.  --link-bad-parity N: the Nth
 * byte goes out with that bit wrong. */
static uint16_t framed(uint8_t b)
{
    int ones = 0;
    for (int i = 0; i < 8; i++)
        ones += (b >> i) & 1;
    uint16_t f = (uint16_t)(b | ((ones & 1) ? 0 : 0x100));
    if (++sent_count == opts.link_bad_parity)
        f ^= 0x100;
    return f;
}

/* Choose the message that goes next: what waits in the queue first, then the mouse. */
static int next_message(uint64_t now)
{
    cur_i = 0;
    cur_restart = 0;
    if (mq_n) {
        struct msg m = msgq[mq_head];
        mq_head = (mq_head + 1) % MSGQ;
        mq_n--;
        if (m.type == M_STATUS) {
            cur[0] = LINK_STATUS;
            cur[1] = (uint8_t)((kbd_found ? LINK_STATUS_KBD : 0) | (mouse_found ? LINK_STATUS_MOUSE : 0)
                               | (mouse_found && mouse_kind == 2 ? LINK_STATUS_WHEEL : 0)
                               | (restart_pending ? LINK_STATUS_RESTART : 0));
            cur[2] = FIRMWARE_VERSION;
            cur_n = LINK_STATUS_BYTES;
            cur_restart = restart_pending;
        } else {
            cur[0] = (uint8_t)(LINK_KEY | (m.down ? LINK_KEY_DOWN : 0) | ((m.usage & 0x80) ? LINK_KEY_USAGE7 : 0));
            cur[1] = (uint8_t)(m.usage & 0x7F);
            cur_n = LINK_KEY_BYTES;
        }
        return 1;
    }
    if (mouse_found && now >= next_mouse && mouse_message()) {
        next_mouse = now + MOUSE_INTERVAL;
        return 1;
    }
    cur_n = 0;
    return 0;
}

static void send_tick(uint64_t now)
{
    if (in_flight) {
        if (now < frame_end)
            return;
        in_flight = 0;                          /* the stop bit: CPLD2 has the byte and holds the clock */
        uint8_t b = cur[cur_i++];
        if (opts.io_trace)
            fprintf(stderr, "m68k-emu: link: %10llu RP2354B -> BIOS %02X\n", (unsigned long long)frame_end, b);
        io_link_deliver(framed(b), 0);
        if (cur_i == cur_n) {
            if (cur_restart)
                restart_pending = 0;
            cur_n = cur_i = 0;
        }
        return;
    }
    if (io_link_ready())                        /* the clock is held: the last byte has not been read */
        return;
    if (cur_i == cur_n && !next_message(now))
        return;
    in_flight = 1;
    frame_end = now + FRAME_TIME;
}

static void type_clear(void);

/* ---- the 68000's side ---------------------------------------------------------------- */

void rp_command(uint64_t now, uint8_t b)
{
    if (!fitted)
        return;
    if (opts.io_trace)
        fprintf(stderr, "m68k-emu: link: %10llu BIOS -> RP2354B %02X\n", (unsigned long long)now, b);
    if (b == LINK_CMD_STATUS) {
        status_and_held_keys();
    } else if ((b & 0xF8) == LINK_CMD_LEDS) {
        leds = b & (LINK_LED_NUM | LINK_LED_CAPS | LINK_LED_SCROLL);
        if (opts.io_trace)
            fprintf(stderr, "m68k-emu: link: %10llu keyboard lights:%s%s%s%s\n", (unsigned long long)now,
                    (leds & LINK_LED_NUM) ? " num" : "", (leds & LINK_LED_CAPS) ? " caps" : "",
                    (leds & LINK_LED_SCROLL) ? " scroll" : "", leds ? "" : " none");
    }                                           /* anything else is not a command it knows */
}

void rp_reset(void)
{
    /* The reset button does not take the RP2354B's power away: only the first call is a
     * power-on.  CPLD2's receiver forgets the frame it was in, and the RP2354B, which sees
     * the reset line, drops what it was sending and what waited; the BIOS asks for a
     * STATUS when it starts, and is told then of the keys that are down, which are not
     * forgotten here.  What --type had left goes too, as it always did (a key it was
     * holding stays held). */
    mq_head = mq_n = 0;
    cur_n = cur_i = 0;
    in_flight = 0;
    type_clear();
}

void rp_key(int sdl_scancode, int down)
{
    key_change(sdl_scancode, down);
}

/* ---- queue of what is typed ---------------------------------------------------------- */

/* What --type has left to do, in order.  The top four bits say what an entry is. */
#define Q_KEY     0u                    /* bit 8: down; bits 7..0: the usage number */
#define Q_PAUSE   1u                    /* low bits: tenths of a second (\p is five) */
#define Q_MOVE    2u                    /* bits 23..12 dx, 11..0 dy, each with 2048 added */
#define Q_BUTTON  3u                    /* bit 8: down; bits 2..0: the button's mask */
#define Q_WHEEL   4u                    /* low bits: notches, with 2048 added */
#define Q(tag, v) (((uint32_t)(tag) << 28) | (uint32_t)(v))
static uint32_t *queue;
static size_t q_len, q_cap, q_head;
static uint64_t type_next;              /* nothing more from --type before then */

static void push(uint32_t b)
{
    if (q_len == q_cap) {
        if (q_head) {
            memmove(queue, queue + q_head, (q_len - q_head) * sizeof *queue);
            q_len -= q_head;
            q_head = 0;
        }
        if (q_len == q_cap) {
            q_cap = q_cap ? q_cap * 2 : 256;
            queue = realloc(queue, q_cap * sizeof *queue);
            if (!queue) {
                perror("realloc");
                exit(1);
            }
        }
    }
    queue[q_len++] = b;
}

static void type_clear(void)
{
    q_len = q_head = 0;
    type_next = 0;
}

int rp_queue_empty(void)
{
    return q_head == q_len;
}

/* The next step of --type.  A key waits until the keys before it have been sent and read,
 * so typing goes no faster than the BIOS takes it, as a person's does not. */
static void type_tick(uint64_t now)
{
    if (q_head == q_len) {
        q_head = q_len = 0;
        return;
    }
    if (now < type_next)
        return;
    if (kbd_kind && (!kbd_found || mq_n || cur_n || in_flight || io_link_ready()))
        return;
    uint32_t e = queue[q_head++], v = e & 0x0FFFFFFF;
    switch (e >> 28) {
    case Q_PAUSE:
        type_next = now + (uint64_t)v * (CPU_CLOCK_HZ / 10);
        return;
    case Q_MOVE:
        rp_mouse_move((int)(v >> 12) - 2048, (int)(v & 0xFFF) - 2048);
        break;
    case Q_BUTTON:
        rp_mouse_button((int)(v & 7), (v & 0x100) != 0);
        break;
    case Q_WHEEL:
        rp_mouse_wheel((int)v - 2048);
        break;
    default:
        if (kbd_found)                          /* with no keyboard there is nothing to press */
            key_change((int)(v & 0xFF), (v & 0x100) != 0);
        type_next = now + TYPE_KEY_TIME;
        return;
    }
    type_next = now + TYPE_STEP_TIME;           /* a step of the mouse: 20 ms, so each is a message of its own */
}

void rp_tick(uint64_t now)
{
    if (!fitted)
        return;
    if (!kbd_found && kbd_kind && now >= KBD_FOUND_AT) {
        kbd_found = 1;
        status_and_held_keys();
    }
    if (!mouse_found && mouse_kind && now >= MOUSE_FOUND_AT) {
        mouse_found = 1;
        sent_buttons = 0;                       /* a button held as it is found is reported */
        next_mouse = now;
        msg_push(M_STATUS, 0, 0);
    }
    type_tick(now);
    send_tick(now);
}

/* ---- --type --------------------------------------------------------------------------- */

/* ASCII -> (scancode, shift), US layout. */
static struct { uint8_t sc; uint8_t shift; } ascii_map[128];
static int maps_ready;

static void ascii(int c, int sc, int shift)
{
    ascii_map[c].sc = (uint8_t)sc;
    ascii_map[c].shift = (uint8_t)shift;
}

static void build_maps(void)
{
    static const char shifted_digits[] = ")!@#$%^&*(";
    for (int i = 0; i < 26; i++) {
        ascii('a' + i, SDL_SCANCODE_A + i, 0);
        ascii('A' + i, SDL_SCANCODE_A + i, 1);
    }
    for (int i = 0; i < 10; i++) {
        int sc = (i == 0) ? SDL_SCANCODE_0 : SDL_SCANCODE_1 + i - 1;
        ascii('0' + i, sc, 0);
        ascii(shifted_digits[i], sc, 1);
    }
    static const struct { int sc; int plain, shift; } punct[] = {
        { SDL_SCANCODE_GRAVE,        '`', '~' },
        { SDL_SCANCODE_MINUS,        '-', '_' },
        { SDL_SCANCODE_EQUALS,       '=', '+' },
        { SDL_SCANCODE_BACKSLASH,    '\\', '|' },
        { SDL_SCANCODE_BACKSPACE,    '\b', 0 },
        { SDL_SCANCODE_SPACE,        ' ', 0 },
        { SDL_SCANCODE_TAB,          '\t', 0 },
        { SDL_SCANCODE_RETURN,       '\n', 0 },
        { SDL_SCANCODE_ESCAPE,       27, 0 },
        { SDL_SCANCODE_LEFTBRACKET,  '[', '{' },
        { SDL_SCANCODE_RIGHTBRACKET, ']', '}' },
        { SDL_SCANCODE_SEMICOLON,    ';', ':' },
        { SDL_SCANCODE_APOSTROPHE,   '\'', '"' },
        { SDL_SCANCODE_COMMA,        ',', '<' },
        { SDL_SCANCODE_PERIOD,       '.', '>' },
        { SDL_SCANCODE_SLASH,        '/', '?' },
        { SDL_SCANCODE_DELETE,       127, 0 },
    };
    for (size_t i = 0; i < sizeof punct / sizeof punct[0]; i++) {
        if (punct[i].plain) ascii(punct[i].plain, punct[i].sc, 0);
        if (punct[i].shift) ascii(punct[i].shift, punct[i].sc, 1);
    }
    ascii('\r', SDL_SCANCODE_RETURN, 0);
    maps_ready = 1;
}

static void push_key(int sc, int down)
{
    push(Q(Q_KEY, (down ? 0x100 : 0) | (sc & 0xFF)));
}

/* \<m:...> in typed text: a step of the mouse, taken when the keys before it have gone.
 *   \<m:DX,DY>   move by counts (right and down positive; up to 2047 either way)
 *   \<m:+l> \<m:-l>   press and let go of a button: l, r or m
 *   \<m:wN>      turn the wheel N notches (toward the user positive)
 * Each takes 20 ms.  1 if `spec` (what is between the colon and the >) was understood. */
static int type_mouse(const char *spec, size_t n)
{
    char buf[32];
    int a, b;
    if (n >= sizeof buf)
        return 0;
    memcpy(buf, spec, n);
    buf[n] = 0;
    if ((buf[0] == '+' || buf[0] == '-') && buf[1] && !buf[2] && strchr("lrm", buf[1])) {
        int mask = buf[1] == 'l' ? 1 : buf[1] == 'r' ? 2 : 4;
        push(Q(Q_BUTTON, (buf[0] == '+' ? 0x100 : 0) | mask));
        return 1;
    }
    if (buf[0] == 'w' && sscanf(buf + 1, "%d", &a) == 1 && a > -2048 && a < 2048) {
        push(Q(Q_WHEEL, a + 2048));
        return 1;
    }
    if (sscanf(buf, "%d,%d", &a, &b) == 2 && a > -2048 && a < 2048 && b > -2048 && b < 2048) {
        push(Q(Q_MOVE, ((uint32_t)(a + 2048) << 12) | (uint32_t)(b + 2048)));
        return 1;
    }
    return 0;
}

/* \<name> in typed text: a key that has no character.  The name may start with C- and/or
 * S- for Ctrl and Shift held: \<S-right>, \<C-home>, \<C-S-end>.  \^x is Ctrl with a
 * letter.
 *
 * \<+KEY> presses a key and leaves it down, \<-KEY> lets it go, with whatever steps are
 * between them happening while it is held: \<+a>\p\p\<-a> holds A for a second.  KEY is
 * one of the names below or a single character, which stands for the key that types it
 * (\<+A> and \<+a> are the same key; Shift is a key of its own, \<+shift>). */
static const struct { const char *name; int sc; } named_keys[] = {
    { "up", SDL_SCANCODE_UP }, { "down", SDL_SCANCODE_DOWN }, { "left", SDL_SCANCODE_LEFT },
    { "right", SDL_SCANCODE_RIGHT }, { "home", SDL_SCANCODE_HOME }, { "end", SDL_SCANCODE_END },
    { "pgup", SDL_SCANCODE_PAGEUP }, { "pgdn", SDL_SCANCODE_PAGEDOWN }, { "del", SDL_SCANCODE_DELETE },
    { "ins", SDL_SCANCODE_INSERT }, { "f1", SDL_SCANCODE_F1 }, { "f2", SDL_SCANCODE_F2 },
    { "f3", SDL_SCANCODE_F3 }, { "f4", SDL_SCANCODE_F4 }, { "caps", SDL_SCANCODE_CAPSLOCK },
    { "esc", SDL_SCANCODE_ESCAPE }, { "enter", SDL_SCANCODE_RETURN }, { "space", SDL_SCANCODE_SPACE },
    { "tab", SDL_SCANCODE_TAB }, { "bksp", SDL_SCANCODE_BACKSPACE }, { "shift", SDL_SCANCODE_LSHIFT },
    { "ctrl", SDL_SCANCODE_LCTRL }, { "alt", SDL_SCANCODE_LALT },
};

/* The key a name or a single character stands for; 0 if there is none. */
static int key_by_name(const char *name, size_t n)
{
    if (n == 1)
        return ascii_map[(unsigned char)name[0] & 0x7F].sc;
    for (size_t i = 0; i < sizeof named_keys / sizeof named_keys[0]; i++)
        if (strlen(named_keys[i].name) == n && !strncmp(named_keys[i].name, name, n))
            return named_keys[i].sc;
    return 0;
}

static void type_chord(int sc, int ctrl, int shift)
{
    if (ctrl) push_key(SDL_SCANCODE_LCTRL, 1);
    if (shift) push_key(SDL_SCANCODE_LSHIFT, 1);
    push_key(sc, 1);
    push_key(sc, 0);
    if (shift) push_key(SDL_SCANCODE_LSHIFT, 0);
    if (ctrl) push_key(SDL_SCANCODE_LCTRL, 0);
}

void rp_type_text(const char *text)
{
    if (!maps_ready)
        build_maps();
    for (const char *p = text; *p; p++) {
        int c = (unsigned char)*p;
        if (c == '\\' && p[1] == '^' && p[2] && ascii_map[(unsigned char)p[2] & 0x7F].sc) {
            type_chord(ascii_map[(unsigned char)p[2] & 0x7F].sc, 1, 0);
            p += 2;
            continue;
        }
        if (c == '\\' && p[1] == '<') {
            const char *q = p + 2, *end = strchr(q, '>');
            int ctrl = 0, sh = 0, found = 0;
            if (end && q[0] == 'm' && q[1] == ':') {
                if (!type_mouse(q + 2, (size_t)(end - q - 2)))
                    fprintf(stderr, "m68k-emu: --type: not a mouse step: \\<%.*s>\n", (int)(end - (p + 2)), p + 2);
                p = end;
                continue;
            }
            if (end && (q[0] == '+' || q[0] == '-') && end > q + 1) {      /* hold a key, or let it go */
                int sc = key_by_name(q + 1, (size_t)(end - q - 1));
                if (sc) push_key(sc, q[0] == '+');
                else fprintf(stderr, "m68k-emu: --type: unknown key \\<%.*s>\n", (int)(end - (p + 2)), p + 2);
                p = end;
                continue;
            }
            if (end) {
                for (;;) {
                    if (q[0] == 'C' && q[1] == '-') { ctrl = 1; q += 2; }
                    else if (q[0] == 'S' && q[1] == '-') { sh = 1; q += 2; }
                    else break;
                }
                int sc = (end - q > 1) ? key_by_name(q, (size_t)(end - q)) : 0;
                if (sc) {
                    type_chord(sc, ctrl, sh);
                    found = 1;
                }
                if (!found) fprintf(stderr, "m68k-emu: --type: unknown key \\<%.*s>\n", (int)(end - (p + 2)), p + 2);
                p = end;
                continue;
            }
        }
        if (c == '\\' && p[1] == 'p') {           /* pause: let the program catch up */
            push(Q(Q_PAUSE, 5));
            p++;
            continue;
        }
        if (c == '\\' && p[1]) {
            p++;
            switch (*p) {
            case 'n': c = '\n'; break;
            case 'r': c = '\r'; break;
            case 't': c = '\t'; break;
            case 'e': c = 27; break;
            case 'b': c = '\b'; break;
            case '\\': c = '\\'; break;
            default: c = (unsigned char)*p; break;
            }
        }
        if (c >= 128 || ascii_map[c].sc == 0)
            continue;
        type_chord(ascii_map[c].sc, 0, ascii_map[c].shift);
    }
}
