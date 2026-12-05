/* The mouse: the queue of its reports, which sys_mouse and sys_mouse_next read.
 *
 * The mouse is a USB one on the RP2354B, which adds up what it reports and sends MOUSE
 * messages over the link, at most MOUSE_RATE a second and none while it rests (link.c,
 * spec "link"). Each message is one report here: counts moved since the one before (right
 * and down positive), the wheel (toward the user positive) and the three buttons as they
 * now are. Whether there is a mouse, and whether it has a wheel, comes in the RP2354B's
 * STATUS message (mouse_attach).
 *
 * THE QUEUE holds MOUSE_QUEUE reports. When it is full a new report is added into the
 * newest entry, which is marked MOUSE_OVERRUN: the sum of the movement and the buttons that
 * changed stay right. The link's interrupt fills it and the two calls empty it, an entry at
 * a time with interrupts masked for the length of one copy. */
#include "bios.h"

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

static volatile uint8_t present, has_wheel;

uint32_t mouse_reports;                 /* reports received since start-up */
uint32_t mouse_overruns;                /* reports added into the newest entry of a full queue */

static int sat(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* One report, from the link's interrupt. */
void mouse_report(int dx, int dy, int dz, uint8_t b)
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

/* From a STATUS message: a mouse is there or not, with a wheel or not. One that goes away
 * with a button down lets it go first, so a program is not left holding a drag. */
void mouse_attach(int there, int wheel)
{
    if (present && !there && cur_buttons) mouse_report(0, 0, 0, 0);
    present = there != 0;
    has_wheel = there && wheel;
}

void mouse_init(void)
{
    q_head = q_count = 0;
    cur_buttons = 0;
    present = has_wheel = 0;
}

int mouse_present(void) { return present; }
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
    if (!present) return E_NODEV;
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
