/* Host tests of mouse.c: starting a mouse (the bytes sent and the answers taken), reports
 * taken apart, the queue with its overrun, and the count of a report's bytes put right
 * after a damaged byte. ps2_send is a stand-in that records what was sent; the answers
 * are fed to mouse_byte as the PS/2 interrupt would, and mouse_service is called once for
 * each frame, with `ticks` moved on by hand. */
#include "test.h"

static uint8_t sent[64];
static int sent_n, send_ok = 1;
int ps2_send(int port, uint8_t b)
{
    CHECK_EQ(port, 1);
    if (sent_n < (int)sizeof sent) sent[sent_n] = b;
    sent_n++;
    return send_ok;
}

static void frame(void) { ticks++; mouse_service(); }
static void frames(int n) { while (n--) frame(); }

/* Run the start-up: every byte sent is acknowledged; the reset is followed by 0xAA 0x00
 * and "who are you" by `id`. Returns the number of frames it took. */
static int start(uint8_t id)
{
    int n = 0, seen = sent_n;
    while (!mouse_present() && n < 600) {
        frame();
        n++;
        if (sent_n > seen) {
            uint8_t b = sent[sent_n - 1];
            seen = sent_n;
            mouse_byte(0xFA);
            if (b == 0xFF) { mouse_byte(0xAA); mouse_byte(0x00); }
            if (b == 0xF2) mouse_byte(id);
        }
    }
    return n;
}

static void rep3(int b0, int b1, int b2) { mouse_byte((uint8_t)b0); mouse_byte((uint8_t)b1); mouse_byte((uint8_t)b2); }
static void rep4(int b0, int b1, int b2, int b3) { rep3(b0, b1, b2); mouse_byte((uint8_t)b3); }

void test_mouse(void)
{
    struct mouse m;
    static const uint8_t want[] = { 0xFF, 0xF3, 200, 0xF3, 100, 0xF3, 80, 0xF2, 0xF3, MOUSE_RATE, 0xF4 };

    /* ---- nothing is sent for half a second, and bytes that arrive before are ignored ---- */
    mouse_init();
    mouse_byte(0xAA); mouse_byte(0x00);
    frames(29);
    CHECK_EQ(sent_n, 0);
    CHECK(!mouse_present());
    CHECK_EQ(mouse_take(&m, 1), E_NODEV);
    CHECK_EQ(m.buttons, 0);

    /* ---- a mouse with a wheel ---- */
    int n = start(0x03);
    CHECK(mouse_present());
    CHECK(mouse_has_wheel());
    CHECK_EQ(sent_n, (int)sizeof want);
    CHECK(!memcmp(sent, want, sizeof want));
    CHECK(n < 60);                                  /* with answers at once: under a second */
    CHECK_EQ(mouse_starts, 1);
    CHECK_EQ(mouse_take(&m, 1), 0);
    CHECK_EQ(m.flags, MOUSE_WHEEL);
    CHECK_EQ(m.tick, ticks);

    /* one report: 10 right, 5 away from the user (up the screen), left button, wheel 2 toward the user */
    rep4(0x09, 10, 5, 2);
    CHECK_EQ(mouse_take(&m, 0), 1);
    CHECK_EQ(m.dx, 10); CHECK_EQ(m.dy, -5); CHECK_EQ(m.wheel, 2);
    CHECK_EQ(m.buttons, MOUSE_LEFT); CHECK_EQ(m.pressed, MOUSE_LEFT); CHECK_EQ(m.released, 0);
    CHECK_EQ(m.flags, MOUSE_WHEEL);
    CHECK_EQ(mouse_take(&m, 0), 0);
    CHECK_EQ(m.buttons, MOUSE_LEFT);                /* none waiting: the buttons as they are */
    CHECK_EQ(m.dx, 0);

    /* the signs: X -1 (bit 4, 0xFF), Y -256 (bit 5, 0x00) is 256 down; wheel -1 */
    rep4(0x38, 0xFF, 0x00, 0xFF);
    CHECK_EQ(mouse_take(&m, 0), 1);
    CHECK_EQ(m.dx, -1); CHECK_EQ(m.dy, 256); CHECK_EQ(m.wheel, -1);
    CHECK_EQ(m.buttons, 0); CHECK_EQ(m.released, MOUSE_LEFT); CHECK_EQ(m.pressed, 0);

    /* the sum: three reports, a click of the right button begun and ended among them */
    ticks += 5;
    rep4(0x08, 3, 0, 0);
    rep4(0x0A, 4, 0xFE, 0);                         /* right down; Y is +254 with no sign bit: up */
    ticks += 2;
    rep4(0x28, 5, 0xFF, 1);                         /* right up; Y -1: one down */
    CHECK_EQ(mouse_take(&m, 1), 3);
    CHECK_EQ(m.dx, 12); CHECK_EQ(m.dy, -254 + 1); CHECK_EQ(m.wheel, 1);
    CHECK_EQ(m.buttons, 0); CHECK_EQ(m.pressed, MOUSE_RIGHT); CHECK_EQ(m.released, MOUSE_RIGHT);
    CHECK_EQ(m.tick, ticks);
    CHECK_EQ(mouse_reports, 5);

    /* the queue in order, and what a full one does */
    for (int i = 1; i <= MOUSE_QUEUE; i++) rep4(0x08, i, 0, 0);
    CHECK_EQ(mouse_overruns, 0);
    rep4(0x0C, 100, 0xF6, 0);                       /* into the newest entry: middle down, 10 up... */
    rep4(0x08, 100, 0, 3);                          /* ...and up again */
    CHECK_EQ(mouse_overruns, 2);
    for (int i = 1; i < MOUSE_QUEUE; i++) {
        CHECK_EQ(mouse_take(&m, 0), 1);
        CHECK_EQ(m.dx, i);
        CHECK_EQ(m.flags, MOUSE_WHEEL);
    }
    CHECK_EQ(mouse_take(&m, 0), 1);
    CHECK_EQ(m.dx, MOUSE_QUEUE + 200); CHECK_EQ(m.dy, -246); CHECK_EQ(m.wheel, 3);
    CHECK_EQ(m.flags, MOUSE_WHEEL | MOUSE_OVERRUN);
    CHECK_EQ(m.pressed, MOUSE_MIDDLE); CHECK_EQ(m.released, MOUSE_MIDDLE); CHECK_EQ(m.buttons, 0);
    CHECK_EQ(mouse_take(&m, 0), 0);

    /* a program starts: nothing from before */
    rep4(0x08, 1, 1, 0);
    mouse_flush();
    CHECK_EQ(mouse_take(&m, 1), 0);

    /* ---- the count of bytes put right ---- */
    uint32_t r0 = mouse_resyncs;
    mouse_byte(0x08); mouse_byte(7);                /* a report begun ... */
    mouse_rx_error();                               /* ... its third byte damaged ... */
    mouse_byte(0x00);                               /* ... its fourth, which would pass for nothing */
    rep4(0x09, 1, 1, 0);                            /* the next report follows at once: still dropped */
    CHECK_EQ(mouse_take(&m, 1), 0);
    CHECK_EQ(mouse_resyncs, r0 + 1);
    ticks += 2;                                     /* the mouse pauses for two frames */
    rep4(0x09, 2, 0, 0);
    CHECK_EQ(mouse_take(&m, 1), 1);
    CHECK_EQ(m.dx, 2); CHECK_EQ(m.pressed, MOUSE_LEFT);
    /* a first byte without bit 3 is refused, and what follows it until a pause */
    mouse_byte(0x01); rep3(0x08, 9, 9);
    CHECK_EQ(mouse_take(&m, 1), 0);
    CHECK_EQ(mouse_resyncs, r0 + 2);
    ticks += 2;
    rep4(0x08, 3, 0, 0);
    CHECK_EQ(mouse_take(&m, 1), 1); CHECK_EQ(m.dx, 3); CHECK_EQ(m.released, MOUSE_LEFT);
    /* half a report, then nothing for three frames: the next byte begins a new one */
    mouse_byte(0x08); mouse_byte(50);
    ticks += 3;
    rep4(0x08, 4, 0, 0);
    CHECK_EQ(mouse_take(&m, 1), 1); CHECK_EQ(m.dx, 4);
    CHECK_EQ(mouse_resyncs, r0 + 3);

    /* ---- the mouse is unplugged and another, without a wheel, plugged in ---- */
    sent_n = 0;
    mouse_byte(0xAA); mouse_byte(0x00);
    CHECK(!mouse_present());
    CHECK_EQ(mouse_take(&m, 1), E_NODEV);
    start(0x00);
    CHECK(mouse_present());
    CHECK(!mouse_has_wheel());
    CHECK_EQ(sent_n, (int)sizeof want - 1);         /* not reset again: from the first 0xF3 */
    CHECK(!memcmp(sent, want + 1, sizeof want - 1));
    CHECK_EQ(mouse_starts, 2);
    rep3(0x18, 0xFB, 3);                            /* three bytes now: 5 left, 3 up */
    rep3(0x08, 1, 0);
    CHECK_EQ(mouse_take(&m, 1), 2);
    CHECK_EQ(m.dx, -4); CHECK_EQ(m.dy, -3); CHECK_EQ(m.wheel, 0); CHECK_EQ(m.flags, 0);

    /* ---- no mouse: the reset is tried twice and that is all ---- */
    mouse_init();
    sent_n = 0;
    send_ok = 0;
    uint32_t f0 = mouse_send_failures;
    frames(200);
    CHECK_EQ(sent_n, 2);
    CHECK_EQ(sent[0], 0xFF); CHECK_EQ(sent[1], 0xFF);
    CHECK_EQ(mouse_send_failures, f0 + 2);
    CHECK(!mouse_present());
    /* one plugged in later announces itself and is started */
    send_ok = 1;
    sent_n = 0;
    mouse_byte(0xAA); mouse_byte(0x00);
    start(0x03);
    CHECK(mouse_present()); CHECK(mouse_has_wheel());
    CHECK_EQ(sent_n, (int)sizeof want - 1);

    /* ---- a mouse that takes the reset and never finishes its self-test ---- */
    mouse_init();
    sent_n = 0;
    frames(31);                                     /* the wait, and the frame that sends */
    CHECK_EQ(sent_n, 1);
    mouse_byte(0xFA);
    frames(130);                                    /* two seconds and more */
    CHECK_EQ(sent_n, 2);                            /* asked again */
    mouse_byte(0xFA);
    frames(130);
    CHECK_EQ(sent_n, 2);                            /* and given up */
    CHECK(!mouse_present());

    /* ---- a mouse left reporting by a reset of the board: its reports among the answers ---- */
    mouse_init();
    sent_n = 0;
    rep4(0x08, 1, 1, 0);
    frames(31);
    CHECK_EQ(sent_n, 1); CHECK_EQ(sent[0], 0xFF);
    rep4(0x08, 2, 2, 0);                            /* it was in the middle of saying this */
    n = start(0x03);
    CHECK(mouse_present()); CHECK(mouse_has_wheel());
    CHECK_EQ(mouse_take(&m, 1), 0);
}
