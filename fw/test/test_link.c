/* Host checks of link.c, keys.c and mouse.c together: messages as the RP2354B sends them go
 * in a byte at a time (link_byte, as irq_link would call it), and what the keyboard queue,
 * the raw events and the mouse calls then show is checked. link_send and link_gpio_again
 * are stand-ins that record what the BIOS wrote for the RP2354B to hear. */
#include "test.h"

static uint8_t sent[64];
static int n_sent, n_gpio;
void link_send(uint8_t b) { if (n_sent < 64) sent[n_sent++] = b; }
void link_gpio_again(void) { n_gpio++; }

/* test_main.c: what keys.c pushed */
extern char test_kbd_out[]; extern int test_kbd_n;
extern uint16_t test_ev_out[]; extern int test_ev_n;
void test_kbd_reset(void);

static void frame(void) { ticks++; keys_service(); link_service(); }
static void frames(int n) { while (n--) frame(); }

static void key(int usage, int down)
{
    link_byte((uint8_t)(LINK_KEY | (down ? LINK_KEY_DOWN : 0) | ((usage & 0x80) ? LINK_KEY_USAGE7 : 0)));
    link_byte((uint8_t)(usage & 0x7F));
}
static void tap(int usage) { key(usage, 1); key(usage, 0); }

static void mouse(int dx, int dy, int wheel, int buttons)
{
    link_byte((uint8_t)(LINK_MOUSE | ((dy & 0x100) ? LINK_MOUSE_Y8 : 0) | ((dx & 0x100) ? LINK_MOUSE_X8 : 0) | buttons));
    link_byte((uint8_t)(dx & 0x7F));
    link_byte((uint8_t)(dy & 0x7F));
    link_byte((uint8_t)(((dx & 0x80) ? LINK_MOUSE_X7 : 0) | ((dy & 0x80) ? LINK_MOUSE_Y7 : 0) | (wheel & LINK_MOUSE_WHEEL)));
}

static void status(int flags, int version)
{
    link_byte(LINK_STATUS);
    link_byte((uint8_t)flags);
    link_byte((uint8_t)version);
}

static void start(void)
{
    ticks = 0;
    keys_init(); mouse_init(); link_init();
    n_sent = n_gpio = 0;
    link_errors = link_messages = link_dropped = 0;
    mouse_reports = mouse_overruns = 0;
    test_kbd_reset();
}

void test_link(void)
{
    struct mouse m;

    /* nothing has been heard: no keyboard, no mouse, and the BIOS asks once a second */
    start();
    CHECK(!link_answered() && !link_keyboard() && !mouse_present());
    CHECK_EQ(mouse_take(&m, 1), E_NODEV);
    frames(200);
    CHECK_EQ(n_sent, 4);                                /* at ticks 1, 61, 121 and 181 */
    CHECK_EQ(sent[0], LINK_CMD_STATUS);
    CHECK_EQ(n_gpio, 0);

    /* the first STATUS: the RP2354B says it has restarted, and the BIOS says the mode and the lights again */
    n_sent = 0;
    status(LINK_STATUS_RESTART, 7);
    CHECK(link_answered() && link_version() == 7 && !link_keyboard() && !mouse_present());
    frames(120);
    CHECK_EQ(n_gpio, 1);
    CHECK_EQ(n_sent, 1);                                /* the lights, and no more asking */
    CHECK_EQ(sent[0], LINK_CMD_LEDS | LINK_LED_NUM);
    status(LINK_STATUS_KBD | LINK_STATUS_MOUSE | LINK_STATUS_WHEEL, 7);
    frames(2);
    CHECK(link_keyboard() && mouse_present() && mouse_has_wheel());
    CHECK_EQ(n_gpio, 1);                                /* a STATUS without the restart bit changes nothing */
    CHECK_EQ(link_messages, 2);

    /* keys by USB usage number: characters, raw events with the machine's codes */
    test_kbd_reset();
    tap(0x04);                                          /* a */
    CHECK_STR(test_kbd_out, "a");
    CHECK(test_ev_n == 2 && test_ev_out[0] == 0x1C && test_ev_out[1] == (0x1C | KEY_RELEASE));
    test_kbd_reset();
    key(0xE1, 1); tap(0x04); tap(0x1E); key(0xE1, 0); tap(0x1E);    /* left Shift: A ! then 1 */
    CHECK_STR(test_kbd_out, "A!1");
    test_kbd_reset();
    key(0xE5, 1); tap(0x2D); key(0xE5, 0);              /* right Shift and - */
    CHECK_STR(test_kbd_out, "_");
    CHECK(test_ev_out[0] == 0x59);
    test_kbd_reset();
    key(0xE0, 1); tap(0x06); key(0xE0, 0);              /* left Ctrl+c */
    key(0xE4, 1); tap(0x06); key(0xE4, 0);              /* right Ctrl+c */
    CHECK(test_kbd_n == 2 && test_kbd_out[0] == 3 && test_kbd_out[1] == 3);
    CHECK(test_ev_out[0] == 0x14 && test_ev_out[4] == (0x14 | KEY_EXTENDED));
    test_kbd_reset();
    tap(0x52); tap(0x51); tap(0x50); tap(0x4F);         /* up down left right */
    CHECK_STR(test_kbd_out, "\033[A\033[B\033[D\033[C");
    CHECK(test_ev_out[0] == (0x75 | KEY_EXTENDED) && test_ev_out[1] == (0x75 | KEY_EXTENDED | KEY_RELEASE));
    test_kbd_reset();
    tap(0x4A); tap(0x4D); tap(0x49); tap(0x4C); tap(0x4B); tap(0x4E);   /* Home End Ins Del PgUp PgDn */
    CHECK_STR(test_kbd_out, "\033[H\033[F\033[2~\033[3~\033[5~\033[6~");
    test_kbd_reset();
    tap(0x3A); tap(0x3E); tap(0x40); tap(0x45);         /* F1 F5 F7 F12 */
    CHECK_STR(test_kbd_out, "\033OP\033[15~\033[18~\033[24~");
    CHECK(test_ev_out[4] == 0x83);                      /* F7's code is above 0x7F */
    test_kbd_reset();
    tap(0x28); tap(0x29); tap(0x2A); tap(0x2B); tap(0x2C);  /* Enter Esc Backspace Tab Space */
    CHECK_STR(test_kbd_out, "\r\033\b\t ");
    test_kbd_reset();
    tap(0x59); tap(0x62); tap(0x63); tap(0x58); tap(0x54); tap(0x55);   /* keypad 1 0 . Enter / * */
    CHECK_STR(test_kbd_out, "10.\r/*");
    test_kbd_reset();
    tap(0x2F); tap(0x30); tap(0x31); tap(0x33); tap(0x34); tap(0x35); tap(0x36); tap(0x37); tap(0x38); tap(0x2E);
    CHECK_STR(test_kbd_out, "[]\\;'`,./=");
    test_kbd_reset();
    tap(0x48); tap(0x03); tap(0x66); tap(0xE8); tap(0xFF);  /* Pause and numbers with no key: nothing */
    CHECK(test_kbd_n == 0 && test_ev_n == 0);
    tap(0xE3); tap(0x46);                               /* a GUI key and PrtSc: raw events, no character */
    CHECK(test_kbd_n == 0 && test_ev_n == 4 && test_ev_out[0] == (0x1F | KEY_EXTENDED) && test_ev_out[2] == (0x7C | KEY_EXTENDED));

    /* Caps Lock: kept in the BIOS, and its light sent each time it changes */
    test_kbd_reset(); n_sent = 0;
    tap(0x39); tap(0x04); key(0xE1, 1); tap(0x04); key(0xE1, 0); tap(0x1E);
    CHECK_STR(test_kbd_out, "Aa1");
    CHECK(n_sent == 1 && sent[0] == (LINK_CMD_LEDS | LINK_LED_NUM | LINK_LED_CAPS));
    tap(0x39);
    CHECK(n_sent == 2 && sent[1] == (LINK_CMD_LEDS | LINK_LED_NUM));

    /* the repeat: after 30 frames, then every 3, as characters and as raw presses; one release */
    test_kbd_reset();
    key(0x04, 1);
    frames(29);
    CHECK_STR(test_kbd_out, "a");
    frame();
    CHECK_STR(test_kbd_out, "aa");
    frames(2);
    CHECK_STR(test_kbd_out, "aa");
    frame();
    CHECK_STR(test_kbd_out, "aaa");
    frames(30);
    CHECK_EQ(test_kbd_n, 13);
    key(0x04, 0);
    CHECK(test_ev_n == 14 && test_ev_out[12] == 0x1C && test_ev_out[13] == (0x1C | KEY_RELEASE));
    frames(100);
    CHECK_EQ(test_kbd_n, 13);
    /* the key pressed last is the one that repeats; letting the other go does not stop it */
    test_kbd_reset();
    key(0x04, 1); frames(10); key(0x05, 1); frames(29);
    CHECK_STR(test_kbd_out, "ab");
    key(0x04, 0); frames(4);
    CHECK_STR(test_kbd_out, "abbb");
    key(0x05, 0); frames(60);
    CHECK_STR(test_kbd_out, "abbb");
    /* Shift does not repeat and does not stop a repeat, and changes what repeats */
    test_kbd_reset();
    key(0x04, 1); frames(30);
    key(0xE1, 1); frames(3);
    CHECK_STR(test_kbd_out, "aaA");
    key(0xE1, 0); key(0x04, 0);
    key(0xE1, 1); frames(100); key(0xE1, 0);
    CHECK_STR(test_kbd_out, "aaA");
    /* an arrow repeats as its sequence; the keyboard pulled out stops a repeat and lets Shift go */
    test_kbd_reset();
    key(0x4F, 1); frames(33);
    CHECK_STR(test_kbd_out, "\033[C\033[C\033[C");
    key(0xE1, 1);
    status(LINK_STATUS_MOUSE | LINK_STATUS_WHEEL, 7);
    frames(100);
    CHECK_STR(test_kbd_out, "\033[C\033[C\033[C");
    CHECK(!link_keyboard() && mouse_present());
    status(LINK_STATUS_KBD | LINK_STATUS_MOUSE | LINK_STATUS_WHEEL, 7);
    test_kbd_reset();
    tap(0x04);
    CHECK_STR(test_kbd_out, "a");

    /* sys_key_repeat: read, set, a negative value leaves one alone, what is refused */
    CHECK_EQ(keys_repeat(-1, -1), (KEY_REPEAT_DELAY << 8) | KEY_REPEAT_EVERY);
    CHECK_EQ(keys_repeat(10, 2), (KEY_REPEAT_DELAY << 8) | KEY_REPEAT_EVERY);
    CHECK_EQ(keys_repeat(-1, -1), (10 << 8) | 2);
    test_kbd_reset();
    key(0x04, 1); frames(9);
    CHECK_STR(test_kbd_out, "a");
    frame();
    CHECK_STR(test_kbd_out, "aa");
    frames(4);
    CHECK_STR(test_kbd_out, "aaaa");
    CHECK_EQ(keys_repeat(-1, 6), (10 << 8) | 2);        /* while it repeats: the interval after the next one */
    frames(2);
    CHECK_STR(test_kbd_out, "aaaaa");
    frames(5);
    CHECK_STR(test_kbd_out, "aaaaa");
    frame();
    CHECK_STR(test_kbd_out, "aaaaaa");
    CHECK_EQ(keys_repeat(0, -1), (10 << 8) | 6);        /* off: the key repeating now stops */
    frames(300);
    CHECK_STR(test_kbd_out, "aaaaaa");
    key(0x04, 0);
    CHECK_EQ(test_ev_out[test_ev_n - 1], 0x1C | KEY_RELEASE);
    test_kbd_reset();
    key(0x05, 1); frames(300); key(0x05, 0);
    CHECK_STR(test_kbd_out, "b");
    CHECK_EQ(keys_repeat(KEY_REPEAT_MAX, KEY_REPEAT_MAX), 6);
    test_kbd_reset();
    key(0x04, 1); frames(254);
    CHECK_STR(test_kbd_out, "a");
    frame();
    CHECK_STR(test_kbd_out, "aa");
    frames(255);
    CHECK_STR(test_kbd_out, "aaa");
    key(0x04, 0);
    CHECK_EQ(keys_repeat(KEY_REPEAT_MAX + 1, 3), E_INVAL);
    CHECK_EQ(keys_repeat(30, KEY_REPEAT_MAX + 1), E_INVAL);
    CHECK_EQ(keys_repeat(30, 0), E_INVAL);
    CHECK_EQ(keys_repeat(-1, -1), (KEY_REPEAT_MAX << 8) | KEY_REPEAT_MAX);
    keys_init();                                        /* a reset puts the two times back */
    CHECK_EQ(keys_repeat(-1, -1), (KEY_REPEAT_DELAY << 8) | KEY_REPEAT_EVERY);
    status(LINK_STATUS_KBD | LINK_STATUS_MOUSE | LINK_STATUS_WHEEL, 7);

    /* the mouse: a report a message, signs, nine bits, the wheel's five */
    mouse_flush();
    CHECK_EQ(mouse_take(&m, 1), 0);
    CHECK(m.flags == MOUSE_WHEEL && m.buttons == 0);
    ticks += 5;
    mouse(10, -5, 0, 0);
    CHECK_EQ(mouse_take(&m, 0), 1);
    CHECK(m.dx == 10 && m.dy == -5 && m.wheel == 0 && m.buttons == 0);
    CHECK_EQ(m.tick, ticks);
    mouse(255, -256, 15, MOUSE_LEFT);
    mouse(-255, 255, -16, MOUSE_LEFT | MOUSE_MIDDLE);
    mouse(128, -128, -1, MOUSE_RIGHT);
    CHECK_EQ(mouse_take(&m, 0), 1);
    CHECK(m.dx == 255 && m.dy == -256 && m.wheel == 15 && m.buttons == MOUSE_LEFT && m.pressed == MOUSE_LEFT && m.released == 0);
    CHECK_EQ(mouse_take(&m, 0), 1);
    CHECK(m.dx == -255 && m.dy == 255 && m.wheel == -16 && m.buttons == (MOUSE_LEFT | MOUSE_MIDDLE) && m.pressed == MOUSE_MIDDLE);
    CHECK_EQ(mouse_take(&m, 0), 1);
    CHECK(m.dx == 128 && m.dy == -128 && m.wheel == -1 && m.buttons == MOUSE_RIGHT && m.pressed == MOUSE_RIGHT && m.released == (MOUSE_LEFT | MOUSE_MIDDLE));
    CHECK_EQ(mouse_take(&m, 0), 0);
    CHECK(m.buttons == MOUSE_RIGHT);                    /* none waiting: the buttons as they are */
    /* the sum, with a click that began and ended among the reports */
    mouse(3, 4, 0, MOUSE_RIGHT | MOUSE_LEFT); mouse(1, 1, 1, MOUSE_RIGHT); mouse(-2, 0, 1, 0);
    CHECK_EQ(mouse_take(&m, 1), 3);
    CHECK(m.dx == 2 && m.dy == 5 && m.wheel == 2 && m.buttons == 0 && m.pressed == MOUSE_LEFT && m.released == (MOUSE_LEFT | MOUSE_RIGHT));
    /* a full queue: 70 reports into 64 entries, the movement whole, the newest marked */
    for (int i = 0; i < 70; i++) mouse(1, 2, 0, 0);
    CHECK_EQ(mouse_overruns, 6);
    {
        int n = 0, dx = 0, dy = 0, marked = 0;
        while (mouse_take(&m, 0) == 1) { n++; dx += m.dx; dy += m.dy; if (m.flags & MOUSE_OVERRUN) marked++; }
        CHECK(n == 64 && dx == 70 && dy == 140 && marked == 1);
    }
    /* a program starts with nothing from before it ran */
    mouse(5, 5, 0, 0);
    mouse_flush();
    CHECK_EQ(mouse_take(&m, 1), 0);
    /* a mouse without a wheel; one pulled out with a button down lets it go first */
    status(LINK_STATUS_KBD | LINK_STATUS_MOUSE, 7);
    CHECK(mouse_present() && !mouse_has_wheel());
    mouse(0, 0, 0, MOUSE_LEFT);
    CHECK_EQ(mouse_take(&m, 1), 1);
    CHECK(m.buttons == MOUSE_LEFT && m.flags == 0);
    status(LINK_STATUS_KBD, 7);
    CHECK_EQ(mouse_take(&m, 1), E_NODEV);
    CHECK(m.dx == 0 && m.buttons == 0);
    status(LINK_STATUS_KBD | LINK_STATUS_MOUSE | LINK_STATUS_WHEEL, 7);
    CHECK_EQ(mouse_take(&m, 1), 1);
    CHECK(m.released == MOUSE_LEFT && m.buttons == 0);

    /* framing: a message cut short is given up at the next first byte, and that one is taken */
    test_kbd_reset();
    {
        uint32_t dropped = link_dropped, got = link_messages;
        link_byte(LINK_KEY | LINK_KEY_DOWN);            /* its second byte never comes */
        tap(0x05);
        CHECK_STR(test_kbd_out, "b");
        CHECK_EQ(link_dropped, dropped + 1);
        CHECK_EQ(link_messages, got + 2);
        /* a damaged byte costs the message it was in */
        dropped = link_dropped;
        link_byte((uint8_t)(LINK_MOUSE | MOUSE_LEFT)); link_byte(5); link_rx_error(); link_byte(0); link_byte(0);
        CHECK_EQ(mouse_take(&m, 1), 0);
        CHECK_EQ(link_dropped, dropped + 1);
        CHECK_EQ(link_errors, 1);
        link_rx_error();                                /* between messages: counted, nothing dropped */
        CHECK(link_errors == 2 && link_dropped == dropped + 1);
        /* bytes with no first byte before them, and a first byte of a kind not known, with its tail */
        dropped = link_dropped;
        link_byte(0x1C); link_byte(0x7F);
        link_byte(0x90); link_byte(0x01); link_byte(0x02);
        link_byte(0xC8); link_byte(0x01);               /* a mouse first byte with its spare bit set: not known */
        CHECK_EQ(link_dropped, dropped + 2);
        tap(0x06);
        CHECK_STR(test_kbd_out, "bc");
        CHECK_EQ(mouse_take(&m, 1), 0);
    }

    /* the RP2354B restarts while the machine runs: GPIO and the lights again, Caps Lock as it was */
    tap(0x39);
    key(0xE0, 1);                                       /* Ctrl is down when it happens */
    n_sent = 0; n_gpio = 0;
    status(LINK_STATUS_RESTART | LINK_STATUS_KBD, 8);
    test_kbd_reset();
    tap(0x04);
    CHECK_STR(test_kbd_out, "A");                       /* not Ctrl+A: the key it forgot is taken as let go; Caps Lock stays */
    status(LINK_STATUS_RESTART, 8);
    CHECK(!link_keyboard() && !mouse_present() && link_version() == 8);
    frame();
    CHECK_EQ(n_gpio, 1);
    CHECK(n_sent == 1 && sent[0] == (LINK_CMD_LEDS | LINK_LED_NUM | LINK_LED_CAPS));
    frames(120);
    CHECK(n_sent == 1 && n_gpio == 1);
}
