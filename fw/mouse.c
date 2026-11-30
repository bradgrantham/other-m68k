/* The mouse on PS/2 port B: starting it, taking its reports apart, and the queue of them
 * that sys_mouse and sys_mouse_next read.
 *
 * STARTING IT. A PS/2 mouse says nothing until the host has told it to report. Half a second
 * after the BIOS starts, and again whenever a mouse announces itself (0xAA 0x00, which one
 * sends when it gets power, so a mouse plugged in later comes up by itself), the bytes below
 * go to it one a frame, each acknowledged with 0xFA:
 *
 *   0xFF              reset; the mouse answers 0xFA, tests itself, then sends 0xAA 0x00
 *   0xF3 200, 0xF3 100, 0xF3 80
 *                     three sample rates in a row: the request that turns a wheel mouse's
 *                     wheel on (a mouse without one takes them as three rates and no more)
 *   0xF2              "who are you": 0x03 from a mouse whose wheel is now on (its reports are
 *                     four bytes from here), 0x00 from one without
 *   0xF3 MOUSE_RATE   reports a second: 60, one a frame
 *   0xF4              start reporting
 *
 * A mouse that announced itself is not reset again; the list starts at the first 0xF3.
 * mouse_service does this from the VBLANK interrupt (level 1), a step a frame, and never
 * waits there for an answer: the answers arrive by the PS/2 interrupt (level 2) and are
 * looked at on the next frame. The last acknowledge is the exception: mouse_byte itself
 * turns to reading reports when it sees it, because the first report may follow within the
 * same frame. With no mouse the reset is tried MOUSE_TRIES times, each a ps2_send that
 * gives up after 15 ms with interrupts masked, and that is all an empty socket costs.
 *
 * A REPORT is three bytes, or four with a wheel:
 *
 *   byte 0   bit 0 left, 1 right, 2 middle button; bit 3 always 1; bit 4 the sign of X,
 *            bit 5 the sign of Y; bits 6 and 7 X and Y overflow
 *   byte 1   X, the low eight bits of a nine-bit count; right is positive
 *   byte 2   Y, likewise; AWAY from the user is positive, so it is negated here
 *   byte 3   the wheel, a signed byte; toward the user is positive
 *
 * Nothing marks the first byte but bit 3, so the bytes are counted, and three things put
 * the count right when it has gone wrong: a first byte without bit 3 is refused; a report
 * whose bytes are three frames apart is begun again; and after a byte that arrived damaged
 * (irq_ps2 calls mouse_rx_error) or was refused, everything is dropped until the mouse has
 * been silent for two frames, so that the tail of a broken report is never taken for the
 * head of the next. The price is that a mouse in steady motion stays unheard after such a
 * byte until it pauses.
 *
 * THE QUEUE holds MOUSE_QUEUE reports. When it is full a new report is added into the
 * newest entry, which is marked MOUSE_OVERRUN: the sum of the movement and the buttons that
 * changed stay right. The interrupt fills it and the two calls empty it, an entry at a time
 * with interrupts masked for the length of one copy. */
#include "bios.h"

#define MOUSE_TRIES   2
#define BOOT_FRAMES   30        /* the BIOS waits this long before it speaks to the mouse */
#define ACK_FRAMES    6         /* an acknowledge is due within 20 ms; this is 100 */
#define BAT_FRAMES    120       /* the self-test after a reset takes about half a second; this is two */

enum { M_BOOT, M_OFF, M_HELLO, M_SEND, M_ACK, M_BAT, M_BAT_ID, M_ID, M_STREAM };

static const uint8_t setup[] = { 0xF3, 200, 0xF3, 100, 0xF3, 80, 0xF2, 0xF3, MOUSE_RATE, 0xF4 };
#define SETUP_ID    6           /* 0xF2: an ID byte follows its acknowledge */
#define SETUP_LAST  ((int)sizeof setup - 1)

static volatile uint8_t state;
static volatile uint8_t hello;          /* a mouse announced itself: begin at setup[0] */
static volatile uint8_t arm;            /* the next 0xFA is the last: reports follow it */
static int8_t step;                     /* -1 the reset, else an index into setup[] */
static uint8_t wait, tries, has_wheel;

static uint8_t rbuf[8];                 /* answers while it is being set up */
static volatile uint8_t r_w, r_r;

static uint8_t pkt[4], phase, hold, saw_aa;
static uint32_t byte_tick;

struct entry {
    int16_t dx, dy;
    int8_t wheel;
    uint8_t buttons, pressed, released, flags;
    uint32_t tick;
};
#define QMASK (MOUSE_QUEUE - 1)
_Static_assert((MOUSE_QUEUE & QMASK) == 0, "MOUSE_QUEUE is a power of two");
static struct entry q[MOUSE_QUEUE];
static volatile uint8_t q_head, q_count;
static volatile uint8_t cur_buttons;    /* after the newest report */

uint32_t mouse_reports;                 /* reports taken apart since start-up */
uint32_t mouse_resyncs;                 /* times the count of a report's bytes had to be put right */
uint32_t mouse_overruns;                /* reports added into the newest entry of a full queue */
uint32_t mouse_send_failures;           /* bytes the mouse did not clock in or acknowledge */
uint32_t mouse_starts;                  /* times a mouse has been set up and begun reporting */

static int sat(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* One report, from the PS/2 interrupt. */
static void report(int dx, int dy, int dz, uint8_t b)
{
    uint8_t was = cur_buttons;
    struct entry *e;
    mouse_reports++;
    cur_buttons = b;
    if (q_count == MOUSE_QUEUE) {
        e = &q[(q_head + MOUSE_QUEUE - 1) & QMASK];
        e->flags |= MOUSE_OVERRUN;
        mouse_overruns++;
    } else {
        e = &q[(q_head + q_count) & QMASK];
        memset(e, 0, sizeof *e);
        q_count++;
    }
    e->dx = (int16_t)sat(e->dx + dx, -32768, 32767);
    e->dy = (int16_t)sat(e->dy + dy, -32768, 32767);
    e->wheel = (int8_t)sat(e->wheel + dz, -128, 127);
    e->buttons = b;
    e->pressed |= (uint8_t)(b & ~was);
    e->released |= (uint8_t)(was & ~b);
    e->tick = ticks;
}

/* A byte from port B that arrived with a bad parity or stop bit (irq_ps2). */
void mouse_rx_error(void)
{
    if (state != M_STREAM) return;
    hold = 1;
    byte_tick = ticks;
    mouse_resyncs++;
}

/* A good byte from port B (irq_ps2, level 2). */
void mouse_byte(uint8_t b)
{
    uint32_t now = ticks;
    if (state != M_STREAM) {
        if (state == M_OFF) {                       /* a mouse plugged in later says 0xAA 0x00 */
            if (b == 0xAA) saw_aa = 1;
            else {
                if (saw_aa && b == 0x00) { hello = 1; state = M_HELLO; }
                saw_aa = 0;
            }
        } else if (state == M_BOOT || state == M_HELLO) {
            /* not listening yet */
        } else if (arm && b == 0xFA) {              /* reporting is on from this byte */
            arm = 0;
            phase = hold = 0;
            byte_tick = now;
            mouse_starts++;
            state = M_STREAM;
        } else {
            rbuf[r_w & 7] = b;
            r_w++;
        }
        return;
    }

    uint32_t gap = now - byte_tick;
    byte_tick = now;
    if (hold) {
        if (gap < 2) return;
        hold = 0;
        phase = 0;
    } else if (phase && gap >= 3) {
        phase = 0;
        mouse_resyncs++;
    }
    switch (phase) {
    case 0:
        if (!(b & 0x08)) { hold = 1; mouse_resyncs++; return; }
        pkt[0] = b;
        phase = 1;
        return;
    case 1:
        if (pkt[0] == 0xAA && b == 0x00) {          /* another mouse, or this one after losing power */
            phase = 0;
            hello = 1;
            state = M_HELLO;
            return;
        }
        pkt[1] = b;
        phase = 2;
        return;
    case 2:
        pkt[2] = b;
        if (has_wheel) { phase = 3; return; }
        pkt[3] = 0;
        break;
    default:
        pkt[3] = b;
        break;
    }
    phase = 0;
    report((int)pkt[1] - ((pkt[0] & 0x10) ? 256 : 0),
           ((pkt[0] & 0x20) ? 256 : 0) - (int)pkt[2],
           (int8_t)pkt[3], (uint8_t)(pkt[0] & (MOUSE_LEFT | MOUSE_RIGHT | MOUSE_MIDDLE)));
}

/* The mouse did not do what was expected: from the reset once more, or give it up. */
static void fail(void)
{
    uint16_t sr = irq_disable();
    if (state != M_STREAM) {                        /* the interrupt may just have seen the last acknowledge */
        arm = 0;
        if (tries && --tries) { step = -1; state = M_SEND; }
        else { saw_aa = 0; state = M_OFF; }
    }
    irq_restore(sr);
}

static void answer(uint8_t b)
{
    switch (state) {
    case M_ACK:
        if (b == 0xFA) {
            if (step < 0) { state = M_BAT; wait = BAT_FRAMES; }
            else if (step == SETUP_ID) { state = M_ID; wait = ACK_FRAMES; }
            else { step++; state = M_SEND; }
        } else if (b == 0xFE || b == 0xFC) {
            fail();
        }                                           /* anything else is a report from a mouse left running by a reset of the board */
        break;
    case M_BAT:
        if (b == 0xAA) { state = M_BAT_ID; wait = ACK_FRAMES; }
        else if (b == 0xFC) fail();                 /* its self-test failed */
        break;
    case M_BAT_ID:                                  /* 0x00: a mouse */
        step = 0;
        state = M_SEND;
        break;
    case M_ID:
        has_wheel = (b == 0x03);
        step++;
        state = M_SEND;
        break;
    default:
        break;
    }
}

/* Once a frame, from the VBLANK interrupt. */
void mouse_service(void)
{
    if (hello) {
        hello = 0;
        step = 0;
        tries = MOUSE_TRIES;
        r_r = r_w;
        state = M_SEND;
    }
    switch (state) {
    case M_STREAM: case M_OFF: case M_HELLO:
        return;
    case M_BOOT:
        if (++wait >= BOOT_FRAMES) { step = -1; tries = MOUSE_TRIES; state = M_SEND; }
        return;
    default:
        break;
    }
    while (r_r != r_w && state != M_SEND) {
        uint8_t b = rbuf[r_r & 7];
        r_r++;
        answer(b);
    }
    if (state == M_SEND) {
        uint8_t b = step < 0 ? 0xFF : setup[step];
        r_r = r_w;
        if (step < 0) has_wheel = 0;
        if (step == SETUP_LAST) arm = 1;
        wait = ACK_FRAMES;
        state = M_ACK;
        if (!ps2_send(1, b)) { mouse_send_failures++; fail(); }
    } else if (state != M_STREAM && --wait == 0) {
        fail();
    }
}

void mouse_init(void)
{
    state = M_BOOT;
    wait = 0;
    hello = arm = 0;
    r_r = r_w = 0;
    q_head = q_count = 0;
    cur_buttons = 0;
}

int mouse_present(void) { return state == M_STREAM; }
int mouse_has_wheel(void) { return has_wheel; }

/* Forget what is queued: a program starts with nothing from before it ran. */
void mouse_flush(void)
{
    uint16_t sr = irq_disable();
    q_count = 0;
    irq_restore(sr);
}

/* sys_mouse (all != 0: every waiting report, added up) and sys_mouse_next (the oldest one). */
int mouse_take(struct mouse *m, int all)
{
    int n = 0;
    memset(m, 0, sizeof *m);
    if (state != M_STREAM) return E_NODEV;
    m->tick = ticks;
    m->buttons = cur_buttons;
    for (;;) {
        struct entry e;
        uint16_t sr = irq_disable();
        if (!q_count) { irq_restore(sr); break; }
        e = q[q_head];
        q_head = (uint8_t)((q_head + 1) & QMASK);
        q_count--;
        irq_restore(sr);
        n++;
        m->dx += e.dx;
        m->dy += e.dy;
        m->wheel += e.wheel;
        m->buttons = e.buttons;
        m->pressed |= e.pressed;
        m->released |= e.released;
        m->tick = e.tick;
        m->flags |= e.flags;
        if (!all) break;
    }
    if (has_wheel) m->flags |= MOUSE_WHEEL;
    return n;
}
