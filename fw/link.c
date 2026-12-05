/* The link to the RP2354B, which is the machine's keyboard and mouse (spec "link").
 *
 * The RP2354B is a USB host for a keyboard and a mouse. What they do reaches the 68000 as
 * messages, a byte at a time through CPLD2's serial receiver: each byte raises the level-2
 * interrupt and is read from LINKDATA with its parity bit, and CPLD2 holds the link's clock
 * until it has been read, so the RP2354B cannot send faster than this is serviced.
 *
 *   KEY     2 bytes   a key by its USB usage number, down or up        -> keys.c
 *   MOUSE   4 bytes   counts moved, the wheel, the three buttons       -> mouse.c
 *   STATUS  3 bytes   a keyboard, a mouse, a wheel; the RP2354B's version; "I have restarted"
 *
 * The first byte of a message has bit 7 set and the rest have it clear, so a byte that is
 * lost or arrives damaged costs the message it was in and no more: the next first byte
 * starts again. A first byte of a kind not known here is skipped with what follows it.
 *
 * The other way there is no wire. The BIOS writes a byte to LINKDATA, which CPLD2 ignores
 * and the RP2354B hears, as it hears the writes to GPIO and AUDIO for the picture and sound
 * it sends over HDMI: the keyboard's lights, and "send your STATUS". Nothing acknowledges
 * such a write. So the BIOS asks for the STATUS once a second until one has come, which is
 * all the cost of an RP2354B that is slow to start or has no firmware in it; and a STATUS
 * that says the RP2354B has restarted is answered with GPIO written again (it shows the
 * video mode that register sets, and missed the writes while it was away) and the lights.
 *
 * A board whose RP2354B has no firmware boots, shows its picture on composite video and
 * cannot be typed at; `info` says there is no answer. */
#include "bios.h"

#define KBD_WAIT_FRAMES 90      /* how long the first prompt waits for a keyboard to be found */
#define RP_WAIT_FRAMES  15      /* ... and for the RP2354B to say anything at all */
#define KEY_WAIT_FRAMES 3       /* ... and then for the keys held on that keyboard */

uint32_t link_errors;           /* bytes with a wrong parity or stop bit */
uint32_t link_messages;         /* whole messages taken */
uint32_t link_dropped;          /* messages cut short, damaged, or of a kind not known */

static uint8_t msg[LINK_MOUSE_BYTES], have, want;
static volatile uint8_t answered;       /* a STATUS has come since start-up */
static volatile uint8_t flags;          /* LINK_STATUS_KBD, _MOUSE, _WHEEL of the newest STATUS */
static volatile uint8_t version;
static volatile uint8_t refresh;        /* the RP2354B restarted: link_service says the mode and the lights again */

/* A frame as LINKDATA shows it: the byte in bits 7..0 and its parity bit in bit 8. The glue
 * does not check parity; a good frame has an odd number of ones. */
int link_parity_ok(uint16_t d)
{
    d &= 0x1FF;
    d ^= d >> 8;
    d ^= d >> 4;
    d ^= d >> 2;
    d ^= d >> 1;
    return d & 1;
}

void link_leds(uint8_t leds)
{
    link_send((uint8_t)(LINK_CMD_LEDS | (leds & (LINK_LED_NUM | LINK_LED_CAPS | LINK_LED_SCROLL))));
}

static void status(uint8_t f, uint8_t v)
{
    uint8_t was = flags;
    flags = f & (LINK_STATUS_KBD | LINK_STATUS_MOUSE | LINK_STATUS_WHEEL);
    version = v;
    answered = 1;
    /* a keyboard that went away, or an RP2354B that forgot which keys were down, will not
     * say that they came up */
    if (((was & LINK_STATUS_KBD) && !(f & LINK_STATUS_KBD)) || (f & LINK_STATUS_RESTART)) keys_release_all();
    mouse_attach(f & LINK_STATUS_MOUSE, f & LINK_STATUS_WHEEL);
    if (f & LINK_STATUS_RESTART) refresh = 1;
}

/* A byte that arrived damaged (irq_link): the message it belonged to is given up. */
void link_rx_error(void)
{
    link_errors++;
    if (have) { have = 0; link_dropped++; }
}

/* A good byte from the RP2354B (irq_link, level 2). */
void link_byte(uint8_t b)
{
    if (b & LINK_FIRST) {
        if (have) link_dropped++;               /* the message before was cut short */
        have = 0;
        want = (b & LINK_MOUSE_MASK) == LINK_MOUSE ? LINK_MOUSE_BYTES
             : (b & LINK_KEY_MASK) == LINK_KEY ? LINK_KEY_BYTES
             : b == LINK_STATUS ? LINK_STATUS_BYTES : 0;
        if (!want) { link_dropped++; return; }  /* not known: its other bytes fall through below */
        msg[0] = b;
        have = 1;
        return;
    }
    if (!have) return;                          /* the rest of something given up */
    msg[have++] = b;
    if (have < want) return;
    have = 0;
    link_messages++;
    if (want == LINK_KEY_BYTES) {
        key_usage((uint8_t)(msg[1] | ((msg[0] & LINK_KEY_USAGE7) ? 0x80 : 0)), (msg[0] & LINK_KEY_DOWN) != 0);
    } else if (want == LINK_MOUSE_BYTES) {
        int x = msg[1] | ((msg[3] & LINK_MOUSE_X7) ? 0x80 : 0), y = msg[2] | ((msg[3] & LINK_MOUSE_Y7) ? 0x80 : 0);
        int w = msg[3] & LINK_MOUSE_WHEEL;
        if (msg[0] & LINK_MOUSE_X8) x -= 256;
        if (msg[0] & LINK_MOUSE_Y8) y -= 256;
        if (w & ((LINK_MOUSE_WHEEL + 1) >> 1)) w -= LINK_MOUSE_WHEEL + 1;
        mouse_report(x, y, w, (uint8_t)(msg[0] & LINK_MOUSE_BUTTONS));
    } else {
        status(msg[1], msg[2]);
    }
}

/* Once a frame, from the VBLANK interrupt. */
void link_service(void)
{
    if (refresh) {
        refresh = 0;
        link_gpio_again();
        link_leds(keys_leds());
    }
    if (!answered && ticks % 60 == 1) link_send(LINK_CMD_STATUS);
}

void link_init(void)
{
    have = 0;
    answered = flags = version = refresh = 0;
}

int link_answered(void) { return answered; }
int link_version(void) { return version; }
int link_keyboard(void) { return (flags & LINK_STATUS_KBD) != 0; }

/* Before the first prompt: a USB keyboard takes up to a second to be found after power-on,
 * and the keys held on it are sent when it is. Wait for that, so that ESC held during the
 * POST is seen; not at all long when a keyboard is already there, a second and a half when
 * none is plugged in, and a quarter of a second when the RP2354B says nothing. */
void link_wait_keyboard(void)
{
    uint32_t t;
    while (!link_keyboard() && ticks < KBD_WAIT_FRAMES && (answered || ticks < RP_WAIT_FRAMES)) ;
    if (!link_keyboard()) return;
    for (t = ticks + KEY_WAIT_FRAMES; ticks < t; ) ;
}
