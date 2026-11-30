/* PS/2 keyboard emulation.
 *
 * SDL key events become scan code set 2 make/break sequences (E0 prefix for
 * the extended keys, F0 for release), queued and delivered one byte per
 * ~1 ms of emulated time (a real keyboard needs ~1.1 ms per 11-bit frame).
 * CPLD2 holds the keyboard's clock low while PS2RDY is set, so delivery
 * waits until the byte has been read.  --type queues the sequences for a
 * whole string.
 *
 * The keyboard is also a device the host can talk to ("the keyboard as a
 * device" below): it sends 0xAA half a second after power-on, takes bytes
 * the host clocks out through GPIO.PS2CLK / GPIO.PS2DAT, and answers them.
 * It is modelled on the keyboard the board was built around, which sends
 * 0xAA again every second, and sends no keys, until the host has sent it
 * something.  Keys pressed or typed before that wait in the queue.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>

#include "hw.h"
#include "emu.h"
#include "io.h"
#include "ps2.h"

#define BYTE_INTERVAL (CPU_CLOCK_HZ / 1000)     /* 1 ms */

struct key { uint8_t code; uint8_t ext; };

/* SDL_Scancode -> set 2 make code. */
static struct key keymap[SDL_NUM_SCANCODES];
static int keymap_ready;

/* ASCII -> (scancode, shift) for --type, US layout. */
static struct { uint8_t sc; uint8_t shift; } ascii_map[128];

static void map(int sc, int code, int ext)
{
    keymap[sc].code = (uint8_t)code;
    keymap[sc].ext = (uint8_t)ext;
}

static void ascii(int c, int sc, int shift)
{
    ascii_map[c].sc = (uint8_t)sc;
    ascii_map[c].shift = (uint8_t)shift;
}

static void build_maps(void)
{
    static const int letters[26] = {
        0x1C, 0x32, 0x21, 0x23, 0x24, 0x2B, 0x34, 0x33, 0x43, 0x3B, 0x42, 0x4B, 0x3A,
        0x31, 0x44, 0x4D, 0x15, 0x2D, 0x1B, 0x2C, 0x3C, 0x2A, 0x1D, 0x22, 0x35, 0x1A,
    };
    static const int digits[10] = { 0x45, 0x16, 0x1E, 0x26, 0x25, 0x2E, 0x36, 0x3D, 0x3E, 0x46 };
    static const int fkeys[12] = { 0x05, 0x06, 0x04, 0x0C, 0x03, 0x0B, 0x83, 0x0A, 0x01, 0x09, 0x78, 0x07 };
    static const char shifted_digits[] = ")!@#$%^&*(";

    for (int i = 0; i < 26; i++) {
        map(SDL_SCANCODE_A + i, letters[i], 0);
        ascii('a' + i, SDL_SCANCODE_A + i, 0);
        ascii('A' + i, SDL_SCANCODE_A + i, 1);
    }
    for (int i = 0; i < 10; i++) {
        int sc = (i == 0) ? SDL_SCANCODE_0 : SDL_SCANCODE_1 + i - 1;
        map(sc, digits[i], 0);
        ascii('0' + i, sc, 0);
        ascii(shifted_digits[i], sc, 1);
    }
    for (int i = 0; i < 12; i++)
        map(SDL_SCANCODE_F1 + i, fkeys[i], 0);

    struct { int sc, code, ext; int plain, shift; } punct[] = {
        { SDL_SCANCODE_GRAVE,        0x0E, 0, '`', '~' },
        { SDL_SCANCODE_MINUS,        0x4E, 0, '-', '_' },
        { SDL_SCANCODE_EQUALS,       0x55, 0, '=', '+' },
        { SDL_SCANCODE_BACKSLASH,    0x5D, 0, '\\', '|' },
        { SDL_SCANCODE_BACKSPACE,    0x66, 0, '\b', 0 },
        { SDL_SCANCODE_SPACE,        0x29, 0, ' ', 0 },
        { SDL_SCANCODE_TAB,          0x0D, 0, '\t', 0 },
        { SDL_SCANCODE_CAPSLOCK,     0x58, 0, 0, 0 },
        { SDL_SCANCODE_LSHIFT,       0x12, 0, 0, 0 },
        { SDL_SCANCODE_LCTRL,        0x14, 0, 0, 0 },
        { SDL_SCANCODE_LGUI,         0x1F, 1, 0, 0 },
        { SDL_SCANCODE_LALT,         0x11, 0, 0, 0 },
        { SDL_SCANCODE_RSHIFT,       0x59, 0, 0, 0 },
        { SDL_SCANCODE_RCTRL,        0x14, 1, 0, 0 },
        { SDL_SCANCODE_RGUI,         0x27, 1, 0, 0 },
        { SDL_SCANCODE_RALT,         0x11, 1, 0, 0 },
        { SDL_SCANCODE_APPLICATION,  0x2F, 1, 0, 0 },
        { SDL_SCANCODE_RETURN,       0x5A, 0, '\n', 0 },
        { SDL_SCANCODE_ESCAPE,       0x76, 0, 27, 0 },
        { SDL_SCANCODE_SCROLLLOCK,   0x7E, 0, 0, 0 },
        { SDL_SCANCODE_LEFTBRACKET,  0x54, 0, '[', '{' },
        { SDL_SCANCODE_RIGHTBRACKET, 0x5B, 0, ']', '}' },
        { SDL_SCANCODE_SEMICOLON,    0x4C, 0, ';', ':' },
        { SDL_SCANCODE_APOSTROPHE,   0x52, 0, '\'', '"' },
        { SDL_SCANCODE_COMMA,        0x41, 0, ',', '<' },
        { SDL_SCANCODE_PERIOD,       0x49, 0, '.', '>' },
        { SDL_SCANCODE_SLASH,        0x4A, 0, '/', '?' },
        { SDL_SCANCODE_INSERT,       0x70, 1, 0, 0 },
        { SDL_SCANCODE_HOME,         0x6C, 1, 0, 0 },
        { SDL_SCANCODE_PAGEUP,       0x7D, 1, 0, 0 },
        { SDL_SCANCODE_DELETE,       0x71, 1, 127, 0 },
        { SDL_SCANCODE_END,          0x69, 1, 0, 0 },
        { SDL_SCANCODE_PAGEDOWN,     0x7A, 1, 0, 0 },
        { SDL_SCANCODE_UP,           0x75, 1, 0, 0 },
        { SDL_SCANCODE_LEFT,         0x6B, 1, 0, 0 },
        { SDL_SCANCODE_DOWN,         0x72, 1, 0, 0 },
        { SDL_SCANCODE_RIGHT,        0x74, 1, 0, 0 },
        { SDL_SCANCODE_NUMLOCKCLEAR, 0x77, 0, 0, 0 },
        { SDL_SCANCODE_KP_DIVIDE,    0x4A, 1, 0, 0 },
        { SDL_SCANCODE_KP_MULTIPLY,  0x7C, 0, 0, 0 },
        { SDL_SCANCODE_KP_MINUS,     0x7B, 0, 0, 0 },
        { SDL_SCANCODE_KP_PLUS,      0x79, 0, 0, 0 },
        { SDL_SCANCODE_KP_ENTER,     0x5A, 1, 0, 0 },
        { SDL_SCANCODE_KP_PERIOD,    0x71, 0, 0, 0 },
        { SDL_SCANCODE_KP_0,         0x70, 0, 0, 0 },
        { SDL_SCANCODE_KP_1,         0x69, 0, 0, 0 },
        { SDL_SCANCODE_KP_2,         0x72, 0, 0, 0 },
        { SDL_SCANCODE_KP_3,         0x7A, 0, 0, 0 },
        { SDL_SCANCODE_KP_4,         0x6B, 0, 0, 0 },
        { SDL_SCANCODE_KP_5,         0x73, 0, 0, 0 },
        { SDL_SCANCODE_KP_6,         0x74, 0, 0, 0 },
        { SDL_SCANCODE_KP_7,         0x6C, 0, 0, 0 },
        { SDL_SCANCODE_KP_8,         0x75, 0, 0, 0 },
        { SDL_SCANCODE_KP_9,         0x7D, 0, 0, 0 },
    };
    for (size_t i = 0; i < sizeof punct / sizeof punct[0]; i++) {
        map(punct[i].sc, punct[i].code, punct[i].ext);
        if (punct[i].plain) ascii(punct[i].plain, punct[i].sc, 0);
        if (punct[i].shift) ascii(punct[i].shift, punct[i].sc, 1);
    }
    ascii('\r', SDL_SCANCODE_RETURN, 0);
    keymap_ready = 1;
}

/* ---- queue of what is typed ---------------------------------------------------- */

/* What waits to go to the keyboard port, in the order it was typed.  The top four bits say
 * what an entry is: a byte for the keyboard to send, or something from --type that is not a
 * byte (a pause, or a step of the mouse, which is kept here so that it happens in its place
 * among the keys). */
#define Q_BYTE    0u
#define Q_PAUSE   1u                    /* low bits: tenths of a second (\p is five) */
#define Q_MOVE    2u                    /* bits 23..12 dx, 11..0 dy, each with 2048 added */
#define Q_BUTTON  3u                    /* bit 8: down; bits 2..0: the button's mask */
#define Q_WHEEL   4u                    /* low bits: notches, with 2048 added */
#define Q(tag, v) (((uint32_t)(tag) << 28) | (uint32_t)(v))
static uint32_t *queue;
static size_t q_len, q_cap, q_head;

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

/* ---- a PS/2 device: the keyboard on port A, the mouse on port B ------------------
 *
 * Host-to-device frames.  The host asks to send by holding the clock low for at least
 * 100 us and then leaving the data line low with the clock released.  The device
 * answers with eleven clock pulses (40 us low, 40 us high here).  It takes a bit from
 * the data line at each of the first ten rising edges (eight data bits, odd parity,
 * stop) and pulls the data line low itself during the eleventh pulse to acknowledge.
 * The lines are evaluated lazily: io.c calls ps2_host_lines() before every change the
 * host makes and ps2_dev_clk()/ps2_dev_dat() whenever the host looks, and each call
 * first plays the device's edges that are due.
 *
 * CPLD2's receiver sees those clock pulses like any others, if it is turned to that
 * port: always for port A; for port B only when the host is not holding port A's clock
 * (the BIOS does hold it, with GPIO.PS2INH, so a byte to the mouse is not heard).  It
 * samples the data line at each falling edge, a moment before the host changes it, so
 * it shifts in the host's bits one late; at the eleventh edge it sees the acknowledge
 * where a stop bit should be and sets PS2RDY with PS2ERR.  That is delivered here as it
 * would happen.
 *
 * Device-to-host bytes are not played edge by edge: a byte is handed to CPLD2 whole
 * (io_ps2_deliver) when the device may send, which is when its clock is not held by the
 * host or by CPLD2 (a byte waiting to be read holds both ports), no frame from the host
 * is in progress, and a millisecond has passed since the last byte on either port, the
 * time a frame takes.  On the board two devices that start together both run their
 * clocks and the loser sends again; here the second one waits, which comes to the same.
 *
 * Every byte goes to CPLD2 with its parity bit (PS2DATA bit 8): the host checks parity. */
#define BAT_DELAY   (CPU_CLOCK_HZ / 2)          /* self-test takes half a second */
#define BAT_REPEAT  ((uint64_t)CPU_CLOCK_HZ)    /* 0xAA again every second until the host speaks */
#define CLK_HALF    (CPU_CLOCK_HZ / 25000)      /* 40 us: a 12.5 kHz clock */
#define RTS_MIN     (CPU_CLOCK_HZ / 10000)      /* the request: clock low for 100 us */
#define RTS_DELAY   (CPU_CLOCK_HZ / 2000)       /* clocking starts 0.5 ms after the request */

struct dev {
    const char *name;
    int port;                           /* 0 = A, 1 = B */
    uint64_t bat_due;                   /* when the next power-on code goes out; 0 = none */
    uint64_t next_deliver;              /* nothing from this device before then */
    uint8_t reply_q[16];
    int reply_n;
    int host_clk, host_dat;             /* the lines as the host's GPIO drives them, 1 = released */
    uint64_t host_clk_low_since;
    int dev_clk, dev_dat;               /* as the device drives them */
    int rx_active, rx_event;            /* a host-to-device frame; event 2k = falling edge k, 2k+1 = rising */
    int rx_heard;                       /* CPLD2's receiver is following this frame */
    uint64_t rx_t0;
    uint16_t rx_bits;                   /* what the device sampled */
    uint16_t cpld_bits;                 /* what CPLD2's receiver sampled: data in bits 7..0, parity bit 8 */
    void (*command)(uint64_t now, uint8_t b);
    void (*bat)(struct dev *d, uint64_t now);
};
static void kbd_command(uint64_t now, uint8_t b);
static void mouse_command(uint64_t now, uint8_t b);
static void kbd_bat(struct dev *d, uint64_t now);
static void mouse_bat(struct dev *d, uint64_t now);
static struct dev kbd = { .name = "keyboard", .port = 0, .host_clk = 1, .host_dat = 1, .dev_clk = 1, .dev_dat = 1,
                          .command = kbd_command, .bat = kbd_bat };
static struct dev mouse = { .name = "mouse", .port = 1, .host_clk = 1, .host_dat = 1, .dev_clk = 1, .dev_dat = 1,
                            .command = mouse_command, .bat = mouse_bat };
static uint64_t wire_free;              /* the receiver is busy with a frame until then */

static int powered;
static int host_spoke;                  /* the host has sent the keyboard a byte since power-on or a reset command */
static int scanning = 1;
static uint8_t pending_cmd, leds;

/* A byte as a frame carries it: the odd parity bit in bit 8. */
static uint16_t framed(uint8_t b)
{
    int ones = 0;
    for (int i = 0; i < 8; i++)
        ones += (b >> i) & 1;
    return (uint16_t)(b | ((ones & 1) ? 0 : 0x100));
}

/* --ps2-bad-parity N: the Nth byte the keyboard sends goes out with its parity bit wrong;
 * --mouse-bad-parity N: the same for the mouse. */
static long sent_count[2];
static uint16_t next_frame(struct dev *d, uint8_t b)
{
    uint16_t f = framed(b);
    if (++sent_count[d->port] == (d->port ? opts.mouse_bad_parity : opts.ps2_bad_parity))
        f ^= 0x100;
    return f;
}

static void reply(struct dev *d, uint8_t b)
{
    if (d->reply_n < (int)sizeof d->reply_q)
        d->reply_q[d->reply_n++] = b;
}

static void kbd_bat(struct dev *d, uint64_t now)
{
    if (d->reply_n == 0)
        reply(d, 0xAA);
    d->bat_due = host_spoke ? 0 : now + BAT_REPEAT;
}

static void kbd_command(uint64_t now, uint8_t b)
{
    struct dev *d = &kbd;
    host_spoke = 1;
    d->bat_due = 0;                                     /* no more power-on codes once spoken to */
    if (pending_cmd == 0xED || pending_cmd == 0xF3) {   /* the data byte of set LEDs / set typematic */
        if (pending_cmd == 0xED)
            leds = b;
        pending_cmd = 0;
        reply(d, 0xFA);
        return;
    }
    switch (b) {
    case 0xFF:                                          /* reset: acknowledge, then the self-test again */
        q_len = q_head = 0;
        d->reply_n = 0;
        leds = 0;
        scanning = 1;
        host_spoke = 0;
        reply(d, 0xFA);
        d->bat_due = now + BAT_DELAY;
        break;
    case 0xF2: reply(d, 0xFA); reply(d, 0xAB); reply(d, 0x83); break;   /* identify: an MF2 keyboard */
    case 0xED: case 0xF3: pending_cmd = b; reply(d, 0xFA); break;
    case 0xF4: scanning = 1; reply(d, 0xFA); break;
    case 0xF5: scanning = 0; reply(d, 0xFA); break;
    case 0xEE: reply(d, 0xEE); break;                           /* echo */
    default:   reply(d, 0xFE); break;                           /* not understood: send it again */
    }
}

/* ---- the mouse -------------------------------------------------------------------
 *
 * A standard PS/2 mouse (--mouse plain) or one with a wheel (--mouse wheel, the default),
 * which is a standard mouse until the host sets the sample rate to 200, 100 and 80 in a
 * row; after that it answers "identify" with 3 and its reports have a fourth byte.
 * --mouse none leaves the socket empty: the lines stay high and nothing clocks a byte in.
 *
 * It says 0xAA 0x00 half a second after power-on and after a reset command, and reports
 * nothing until the host enables it (0xF4).  Then, at its sample rate and only when
 * something has changed, it sends a report of what the host's mouse (or --type's \<m:..>
 * steps) did since the last one.  A count that does not fit in a report (255 either way,
 * 7 notches) is carried to the next, where a real mouse would set its overflow bit. */
static struct {
    int kind;                           /* 0 none, 1 plain, 2 wheel */
    int reporting, rate, wheel_on;
    uint8_t pending, rates[3];
    int dx, dy, dz;                     /* not yet reported; dy as the screen has it, down positive */
    uint8_t buttons, sent_buttons;
    uint64_t next_report;
    uint8_t out[4];
    int out_n, out_i;
} ms = { .kind = 2, .rate = 100 };

static void mouse_defaults(void)
{
    ms.reporting = 0;
    ms.rate = 100;
    ms.pending = 0;
    ms.dx = ms.dy = ms.dz = 0;
    ms.out_n = ms.out_i = 0;
    ms.sent_buttons = ms.buttons;
}

static void mouse_bat(struct dev *d, uint64_t now)
{
    (void)now;
    reply(d, 0xAA);
    reply(d, 0x00);
    d->bat_due = 0;
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* Build a report from what has gathered. */
static void mouse_packet(void)
{
    int dx = clampi(ms.dx, -255, 255), dy = clampi(-ms.dy, -255, 255), dz = clampi(ms.dz, -8, 7);
    ms.dx -= dx;
    ms.dy += dy;
    ms.dz -= dz;
    ms.sent_buttons = ms.buttons;
    ms.out[0] = (uint8_t)(0x08 | ms.buttons | (dx < 0 ? 0x10 : 0) | (dy < 0 ? 0x20 : 0));
    ms.out[1] = (uint8_t)dx;
    ms.out[2] = (uint8_t)dy;
    ms.out[3] = (uint8_t)dz;
    ms.out_n = ms.wheel_on ? 4 : 3;
    ms.out_i = 0;
}

static void mouse_command(uint64_t now, uint8_t b)
{
    struct dev *d = &mouse;
    ms.out_n = ms.out_i = 0;                            /* a command cuts a report short */
    if (ms.pending) {
        if (ms.pending == 0xF3) {
            ms.rates[0] = ms.rates[1]; ms.rates[1] = ms.rates[2]; ms.rates[2] = b;
            ms.rate = b ? b : 100;
            if (ms.kind == 2 && ms.rates[0] == 200 && ms.rates[1] == 100 && ms.rates[2] == 80)
                ms.wheel_on = 1;
        }
        ms.pending = 0;
        reply(d, 0xFA);
        return;
    }
    switch (b) {
    case 0xFF:                                          /* reset: acknowledge, the self-test, then 0xAA 0x00 */
        d->reply_n = 0;
        mouse_defaults();
        ms.wheel_on = 0;
        memset(ms.rates, 0, sizeof ms.rates);
        reply(d, 0xFA);
        d->bat_due = now + BAT_DELAY;
        break;
    case 0xF2: reply(d, 0xFA); reply(d, ms.wheel_on ? 0x03 : 0x00); break;
    case 0xF3: case 0xE8: ms.pending = b; reply(d, 0xFA); break;    /* sample rate, resolution: a byte follows */
    case 0xF4: mouse_defaults(); ms.reporting = 1; ms.next_report = now; reply(d, 0xFA); break;
    case 0xF5: ms.reporting = 0; reply(d, 0xFA); break;
    case 0xF6: mouse_defaults(); reply(d, 0xFA); break;
    case 0xE6: case 0xE7: case 0xEA: reply(d, 0xFA); break;         /* scaling 1:1, 2:1, stream mode */
    case 0xE9:                                                      /* status: flags, resolution, rate */
        reply(d, 0xFA);
        reply(d, (uint8_t)((ms.reporting ? 0x20 : 0) | ((ms.buttons & 1) << 2) | (ms.buttons & 2) | ((ms.buttons & 4) >> 2)));
        reply(d, 0x02);
        reply(d, (uint8_t)ms.rate);
        break;
    case 0xEB:                                                      /* read data: one report now */
        reply(d, 0xFA);
        mouse_packet();
        for (int i = 0; i < ms.out_n; i++)
            reply(d, ms.out[i]);
        ms.out_n = 0;
        break;
    default: reply(d, 0xFE); break;
    }
}

void ps2_mouse_kind(int kind)
{
    ms.kind = kind;
}

int ps2_mouse_present(void)
{
    return ms.kind != 0;
}

void ps2_mouse_move(int dx, int dy)
{
    if (!ms.reporting)
        return;
    ms.dx += dx;
    ms.dy += dy;
}

void ps2_mouse_button(int mask, int down)
{
    ms.buttons = (uint8_t)(down ? ms.buttons | mask : ms.buttons & ~mask);
}

void ps2_mouse_wheel(int notches)
{
    if (ms.reporting && ms.wheel_on)
        ms.dz += notches;
}

/* ---- both devices ---------------------------------------------------------------- */

/* Play a device's side up to `now`. */
static void advance(struct dev *d, uint64_t now)
{
    if (d->bat_due && now >= d->bat_due)
        d->bat(d, now);
    while (d->rx_active) {
        int k = d->rx_event >> 1;
        uint64_t t = d->rx_t0 + (uint64_t)k * 2 * CLK_HALF + ((d->rx_event & 1) ? CLK_HALF : 0);
        if (t > now)
            break;
        int line = d->host_dat & d->dev_dat;
        if (!(d->rx_event & 1)) {                       /* falling edge k */
            d->dev_clk = 0;
            if (k == 0)
                d->rx_heard = io_ps2_receiver_hears(d->port);
            if (k >= 1 && k <= 9)
                d->cpld_bits |= (uint16_t)(line << (k - 1));
            if (k == 10 && d->rx_heard)                 /* CPLD2: the stop edge; it is never a 1 here */
                io_ps2_deliver(d->port, d->cpld_bits, !line);
        } else {                                        /* rising edge k */
            d->dev_clk = 1;
            if (k <= 9)
                d->rx_bits |= (uint16_t)(line << k);
            if (k == 9)
                d->dev_dat = 0;                         /* the acknowledge, through the eleventh pulse */
            if (k == 10) {
                int par = 0;
                for (int i = 0; i < 9; i++)
                    par ^= (d->rx_bits >> i) & 1;
                d->dev_dat = 1;
                d->rx_active = 0;
                d->next_deliver = t + BYTE_INTERVAL;
                if (par && (d->rx_bits & 0x200)) {
                    if (opts.io_trace)
                        fprintf(stderr, "m68k-emu: ps2: %10llu host -> %s %02X\n", (unsigned long long)t, d->name, (uint8_t)d->rx_bits);
                    d->command(t, (uint8_t)d->rx_bits);
                } else
                    reply(d, 0xFE);
            }
        }
        d->rx_event++;
    }
}

static struct dev *dev_of(int port)
{
    return port ? &mouse : &kbd;
}

void ps2_host_lines(int port, uint64_t now, int clk_released, int dat_released)
{
    struct dev *d = dev_of(port);
    if (port && !ms.kind)                               /* an empty socket */
        return;
    advance(d, now);                                    /* edges before this change saw the old levels */
    if (d->host_clk && !clk_released) {
        d->host_clk_low_since = now;
        if (d->rx_active) {                             /* the host stopped the frame */
            d->rx_active = 0;
            d->dev_clk = d->dev_dat = 1;
        }
    }
    int was_request = d->host_clk && !d->host_dat;
    int long_enough = d->host_clk || now - d->host_clk_low_since >= RTS_MIN;
    d->host_clk = clk_released;
    d->host_dat = dat_released;
    if (!d->rx_active && d->host_clk && !d->host_dat && !was_request && long_enough) {
        d->rx_active = 1;
        d->rx_event = 0;
        d->rx_t0 = now + RTS_DELAY;
        d->rx_bits = d->cpld_bits = 0;
    }
}

int ps2_dev_clk(int port, uint64_t now)
{
    struct dev *d = dev_of(port);
    if (port && !ms.kind)
        return 1;
    advance(d, now);
    return d->dev_clk;
}

int ps2_dev_dat(int port, uint64_t now)
{
    struct dev *d = dev_of(port);
    if (port && !ms.kind)
        return 1;
    advance(d, now);
    return d->dev_dat;
}

static void push_key(struct key k, int down)
{
    if (!scanning)
        return;
    if (k.ext)
        push(0xE0);
    if (!down)
        push(0xF0);
    push(k.code);
}

static void dev_reset(struct dev *d)
{
    d->next_deliver = 0;
    d->host_clk = d->host_dat = d->dev_clk = d->dev_dat = 1;
    d->rx_active = 0;
}

void ps2_reset(void)
{
    if (!keymap_ready)
        build_maps();
    q_len = q_head = 0;
    wire_free = 0;
    /* The reset button does not take the devices' power away: only the first call is a
     * power-on, with its self-test.  A frame the host was sending is forgotten, and a
     * mouse that was reporting goes on reporting. */
    if (!powered) {
        powered = 1;
        kbd.bat_due = BAT_DELAY;
        if (ms.kind)
            mouse.bat_due = BAT_DELAY;
    }
    dev_reset(&kbd);
    dev_reset(&mouse);
}

void ps2_key(int sdl_scancode, int down)
{
    if (!keymap_ready)
        build_maps();
    if (sdl_scancode < 0 || sdl_scancode >= SDL_NUM_SCANCODES)
        return;
    if (sdl_scancode == SDL_SCANCODE_PAUSE) {
        /* The Pause key has its own 8-byte make and no break code; it is the
         * NMI button here anyway, so send nothing. */
        return;
    }
    struct key k = keymap[sdl_scancode];
    if (k.code == 0)
        return;
    push_key(k, down);
}

/* May this device hand CPLD2 a byte now?  Not during a frame from the host, while the host
 * holds its clock low, while CPLD2 holds it because the last byte (from either port) has
 * not been read, or while the receiver is still busy with the frame before. */
static int may_send(struct dev *d, uint64_t now)
{
    return !d->rx_active && d->host_clk && now >= d->next_deliver && now >= wire_free && !io_ps2_ready();
}

static void deliver(struct dev *d, uint64_t now, uint8_t b)
{
    if (opts.io_trace)
        fprintf(stderr, "m68k-emu: ps2: %10llu %s -> host %02X\n", (unsigned long long)now, d->name, b);
    io_ps2_deliver(d->port, next_frame(d, b), 0);
    d->next_deliver = wire_free = now + BYTE_INTERVAL;
}

static void mouse_tick(uint64_t now)
{
    struct dev *d = &mouse;
    advance(d, now);
    if (ms.reporting && !ms.out_n && !d->reply_n && now >= ms.next_report
        && (ms.dx || ms.dy || ms.dz || ms.buttons != ms.sent_buttons)) {
        mouse_packet();
        ms.next_report = now + CPU_CLOCK_HZ / (unsigned)ms.rate;
    }
    if (!may_send(d, now))
        return;
    if (d->reply_n) {                                   /* answers go before reports */
        deliver(d, now, d->reply_q[0]);
        memmove(d->reply_q, d->reply_q + 1, (size_t)--d->reply_n);
    } else if (ms.out_n) {
        deliver(d, now, ms.out[ms.out_i++]);
        if (ms.out_i == ms.out_n)
            ms.out_n = ms.out_i = 0;
    }
}

void ps2_tick(uint64_t now)
{
    struct dev *d = &kbd;
    if (ms.kind)
        mouse_tick(now);
    advance(d, now);
    if (!may_send(d, now))
        return;
    if (d->reply_n) {                                   /* answers go before keys */
        deliver(d, now, d->reply_q[0]);
        memmove(d->reply_q, d->reply_q + 1, (size_t)--d->reply_n);
        return;
    }
    if (q_head == q_len) {
        q_head = q_len = 0;
        return;
    }
    if (!host_spoke)                                    /* this keyboard sends no keys until then */
        return;
    uint32_t e = queue[q_head++], v = e & 0x0FFFFFFF;
    switch (e >> 28) {
    case Q_PAUSE:
        d->next_deliver = now + (uint64_t)v * (CPU_CLOCK_HZ / 10);
        return;
    case Q_MOVE:
        ps2_mouse_move((int)(v >> 12) - 2048, (int)(v & 0xFFF) - 2048);
        break;
    case Q_BUTTON:
        ps2_mouse_button((int)(v & 7), (v & 0x100) != 0);
        break;
    case Q_WHEEL:
        ps2_mouse_wheel((int)v - 2048);
        break;
    default:
        deliver(d, now, (uint8_t)v);
        return;
    }
    d->next_deliver = now + CPU_CLOCK_HZ / 50;          /* a step of the mouse: 20 ms, so each is a report of its own */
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
 * letter. */
static const struct { const char *name; int sc; } named_keys[] = {
    { "up", SDL_SCANCODE_UP }, { "down", SDL_SCANCODE_DOWN }, { "left", SDL_SCANCODE_LEFT },
    { "right", SDL_SCANCODE_RIGHT }, { "home", SDL_SCANCODE_HOME }, { "end", SDL_SCANCODE_END },
    { "pgup", SDL_SCANCODE_PAGEUP }, { "pgdn", SDL_SCANCODE_PAGEDOWN }, { "del", SDL_SCANCODE_DELETE },
    { "ins", SDL_SCANCODE_INSERT }, { "f1", SDL_SCANCODE_F1 }, { "f2", SDL_SCANCODE_F2 },
    { "f3", SDL_SCANCODE_F3 }, { "f4", SDL_SCANCODE_F4 }, { "caps", SDL_SCANCODE_CAPSLOCK },
};

static void type_chord(struct key k, int ctrl, int shift)
{
    if (ctrl) push_key(keymap[SDL_SCANCODE_LCTRL], 1);
    if (shift) push_key(keymap[SDL_SCANCODE_LSHIFT], 1);
    push_key(k, 1);
    push_key(k, 0);
    if (shift) push_key(keymap[SDL_SCANCODE_LSHIFT], 0);
    if (ctrl) push_key(keymap[SDL_SCANCODE_LCTRL], 0);
}

void ps2_type_text(const char *text)
{
    if (!keymap_ready)
        build_maps();
    struct key shift = keymap[SDL_SCANCODE_LSHIFT];
    for (const char *p = text; *p; p++) {
        int c = (unsigned char)*p;
        if (c == '\\' && p[1] == '^' && p[2] && ascii_map[(unsigned char)p[2] & 0x7F].sc) {
            type_chord(keymap[ascii_map[(unsigned char)p[2] & 0x7F].sc], 1, 0);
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
            if (end) {
                for (;;) {
                    if (q[0] == 'C' && q[1] == '-') { ctrl = 1; q += 2; }
                    else if (q[0] == 'S' && q[1] == '-') { sh = 1; q += 2; }
                    else break;
                }
                for (size_t i = 0; i < sizeof named_keys / sizeof named_keys[0]; i++)
                    if (strlen(named_keys[i].name) == (size_t)(end - q) && !strncmp(named_keys[i].name, q, (size_t)(end - q))) {
                        type_chord(keymap[named_keys[i].sc], ctrl, sh);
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
        struct key k = keymap[ascii_map[c].sc];
        if (ascii_map[c].shift)
            push_key(shift, 1);
        push_key(k, 1);
        push_key(k, 0);
        if (ascii_map[c].shift)
            push_key(shift, 0);
    }
}

int ps2_queue_empty(void)
{
    return q_head == q_len;
}
