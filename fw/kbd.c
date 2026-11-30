/* Host-to-device transmission on the PS/2 ports, and the answer to the keyboard's power-on
 * code. (The mouse on port B is started by mouse.c, with ps2_send from here.)
 *
 * A PS/2 keyboard sends 0xAA when its self-test has passed. Some keyboards (the one this
 * board was built around is one) send it again and again, and send no keys, until the host
 * has spoken to them. The answer here is the one the Griffin firmware gives: the "set
 * LEDs" command, 0xED, and its data byte, 0x00. The keyboard acknowledges each with 0xFA.
 *
 * There is no transmitter in CPLD2. The byte is sent by driving the two open-drain lines
 * through GPIO.PS2CLK / GPIO.PS2DAT and watching them in INTSTAT.PS2CLK / INTSTAT.PS2DAT:
 *
 *   0. the keyboard is PS/2 port A: GPIO.PS2SEL is 0, as it always is at rest. GPIO.PS2INH is
 *      set for the whole exchange, which holds port B (the mouse) quiet and keeps CPLD2's
 *      one receiver turned to port A.
 *   1. clock low for 350 us. 100 us is what the keyboard needs to see as a request; the
 *      rest lets CPLD2's receiver give up a frame the keyboard may have been sending
 *      (its watchdog takes four line times).
 *   2. data low (the start bit), then release the clock.
 *   3. the keyboard makes eleven clock pulses. After each of the first ten falling edges
 *      the host puts out the next bit (eight data bits, low bit first, odd parity, and the
 *      stop bit, which is the line released); the keyboard takes it on the rising edge.
 *   4. on the eleventh pulse the keyboard pulls data low: its acknowledge bit.
 *
 * CPLD2's receiver cannot tell this frame from one sent by the keyboard. It shifts the
 * bits in (one late, so the byte means nothing), sets PS2RDY and PS2ERR at the eleventh
 * edge, and from spec revision 13 holds the clock low. Step 5 is therefore to read PS2DATA
 * and clear PS2ERR, which lets the clock go; the keyboard's 0xFA then arrives as any byte
 * does. Interrupts are masked from step 2 to step 5, about 1.2 ms, so that nothing delays
 * a bit and the PS/2 interrupt does not take the meaningless byte for a key. A playing
 * sound repeats one pattern byte for those lines.
 *
 * Port B, the mouse, is sent to the same way with the ports changed over: GPIO.PS2SEL is
 * set for the exchange, so the two drive bits and the two INTSTAT bits are port B's, and
 * GPIO.PS2INH then holds port A's clock. With port A's clock low the receiver stays turned
 * to port A and sees none of the frame (hdl/README.md, "Two PS/2 ports"), so there is no
 * meaningless byte and step 5 is left out. A keyboard stopped in the middle of a byte by
 * the hold sends it again, as the protocol has it do.
 *
 * kbd_service runs once a frame from the VBLANK interrupt (level 1), below the PS/2
 * interrupt, so the acknowledge bytes reach ps2_feed and kbd_response while it waits from
 * one frame to the next. It does one step a frame and never waits inside the interrupt
 * for the keyboard's reply. */
#include "bios.h"

#define KBD_FIRST_CLOCK_LOOPS 8000      /* the keyboard may take 15 ms to start clocking */
#define KBD_BIT_LOOPS         600       /* half a clock is 30 to 50 us; give up after ~2 ms */
#define KBD_REPLY_FRAMES      4         /* a reply is due within 20 ms */
#define KBD_TRIES             3

static volatile uint8_t bat_seen;       /* 0xAA arrived and has not been answered */
static volatile uint8_t reply;          /* last 0xFA / 0xFE from the keyboard, 0 = none */
static uint8_t state, wait, tries;
uint32_t kbd_bat_answered;              /* times the power-on code was answered and acknowledged */
uint32_t kbd_send_failures;             /* frames the keyboard did not clock or did not acknowledge */

enum { KBD_IDLE, KBD_SEND_CMD, KBD_WAIT_CMD, KBD_WAIT_DATA };

/* From ps2_feed (PS/2 interrupt): a byte that is a reply, not a key. */
void kbd_response(uint8_t b)
{
    if (b == 0xAA) bat_seen = 1;
    else reply = b;
}

static int wait_clock(int level, uint32_t loops)
{
    while (loops--)
        if (((IO_INTSTAT & INTSTAT_PS2CLK) != 0) == level) return 1;
    return 0;
}

/* Send one byte to the device on a port (0 = A, the keyboard; 1 = B, the mouse).
 * 1 = the device clocked it in and acknowledged. */
int ps2_send(int port, uint8_t b)
{
    uint16_t bits = b;                  /* ten bits after the start bit: data, parity, stop */
    uint8_t p = b;
    p ^= p >> 4; p ^= p >> 2; p ^= p >> 1;
    if (!(p & 1)) bits |= 0x100;        /* odd parity */
    bits |= 0x200;                      /* stop */
    int ok = 0;

    gpio_set(port ? GPIO_PS2SEL | GPIO_PS2INH : GPIO_PS2INH);   /* the other port waits */
    gpio_clear(GPIO_PS2CLK);
    delay_us(350);
    uint16_t sr = irq_disable();
    gpio_clear(GPIO_PS2DAT);
    gpio_set(GPIO_PS2CLK);
    uint32_t loops = KBD_FIRST_CLOCK_LOOPS;
    for (int i = 0; i < 10; i++) {
        if (!wait_clock(0, loops)) goto out;
        if (bits & 1) gpio_set(GPIO_PS2DAT); else gpio_clear(GPIO_PS2DAT);
        bits >>= 1;
        loops = KBD_BIT_LOOPS;
        if (!wait_clock(1, loops)) goto out;
    }
    if (!wait_clock(0, loops)) goto out;
    ok = !(IO_INTSTAT & INTSTAT_PS2DAT);                /* the acknowledge bit */
    for (loops = KBD_BIT_LOOPS; loops && !(IO_INTSTAT & INTSTAT_PS2DAT); loops--) ;
out:
    gpio_set(GPIO_PS2CLK | GPIO_PS2DAT);
    if (!port) {
        (void)IO_PS2DATA;               /* what the receiver made of the frame; frees the clock */
        IO_INTSTAT = INTSTAT_PS2ERR;
    }
    gpio_clear(GPIO_PS2SEL | GPIO_PS2INH);
    irq_restore(sr);
    return ok;
}

int kbd_send(uint8_t b)
{
    int ok = ps2_send(0, b);
    if (!ok) kbd_send_failures++;
    return ok;
}

static void send_step(uint8_t b, uint8_t next)
{
    reply = 0;
    kbd_send(b);                        /* a failure shows as no reply and is retried */
    state = next;
    wait = KBD_REPLY_FRAMES;
}

void kbd_service(void)
{
    if (bat_seen) {
        bat_seen = 0;
        state = KBD_SEND_CMD;
        tries = KBD_TRIES;
    }
    switch (state) {
    case KBD_SEND_CMD:
        send_step(0xED, KBD_WAIT_CMD);                  /* set LEDs ... */
        break;
    case KBD_WAIT_CMD:
    case KBD_WAIT_DATA:
        if (reply == 0xFA) {
            if (state == KBD_WAIT_CMD) send_step(0x00, KBD_WAIT_DATA);      /* ... all off */
            else { state = KBD_IDLE; kbd_bat_answered++; }
        } else if (reply == 0xFE || --wait == 0) {
            state = --tries ? KBD_SEND_CMD : KBD_IDLE;
        }
        break;
    default:
        break;
    }
}
