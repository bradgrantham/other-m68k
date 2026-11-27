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

/* ---- byte queue ------------------------------------------------------------- */

/* Bytes waiting to go to the keyboard port.  A value of 0x100 + n is not a byte: it holds
 * the queue back for n tenths of a second (\\p in typed text). */
static uint16_t *queue;
static size_t q_len, q_cap, q_head;
static uint64_t next_deliver;

static void push(uint16_t b)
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

/* ---- the keyboard as a device ---------------------------------------------------
 *
 * Host-to-device frames.  The host asks to send by holding the clock low for at least
 * 100 us and then leaving the data line low with the clock released.  The keyboard
 * answers with eleven clock pulses (40 us low, 40 us high here).  It takes a bit from
 * the data line at each of the first ten rising edges (eight data bits, odd parity,
 * stop) and pulls the data line low itself during the eleventh pulse to acknowledge.
 * The lines are evaluated lazily: io.c calls ps2_host_lines() before every change the
 * host makes and ps2_dev_clk()/ps2_dev_dat() whenever the host looks, and each call
 * first plays the keyboard's edges that are due.
 *
 * CPLD2's receiver sees those clock pulses like any others.  It samples the data line
 * at each falling edge, a moment before the host changes it, so it shifts in the
 * host's bits one late; at the eleventh edge it sees the acknowledge where a stop bit
 * should be and sets PS2RDY with PS2ERR.  That is delivered here as it would happen.
 *
 * Every byte goes to CPLD2 with its parity bit (PS2DATA bit 8): the host checks parity. */
#define BAT_DELAY   (CPU_CLOCK_HZ / 2)          /* self-test takes half a second */
#define BAT_REPEAT  ((uint64_t)CPU_CLOCK_HZ)    /* 0xAA again every second until the host speaks */
#define CLK_HALF    (CPU_CLOCK_HZ / 25000)      /* 40 us: a 12.5 kHz clock */
#define RTS_MIN     (CPU_CLOCK_HZ / 10000)      /* the request: clock low for 100 us */
#define RTS_DELAY   (CPU_CLOCK_HZ / 2000)       /* clocking starts 0.5 ms after the request */

static int powered;
static uint64_t bat_due;                /* when the next 0xAA goes out; 0 = none */
static int host_spoke;                  /* the host has sent a byte since power-on or a reset command */
static int scanning = 1;
static uint8_t pending_cmd, leds;
static uint8_t reply_q[8];
static int reply_n;

static int host_clk = 1, host_dat = 1;  /* the lines as the host's GPIO drives them, 1 = released */
static uint64_t host_clk_low_since;
static int dev_clk = 1, dev_dat = 1;    /* as the keyboard drives them */
static int rx_active, rx_event;         /* a host-to-device frame; event 2k = falling edge k, 2k+1 = rising */
static uint64_t rx_t0;
static uint16_t rx_bits;                /* what the keyboard sampled */
static uint16_t cpld_bits;              /* what CPLD2's receiver sampled: data in bits 7..0, parity bit 8 */

/* A byte as a frame carries it: the odd parity bit in bit 8. */
static uint16_t framed(uint8_t b)
{
    int ones = 0;
    for (int i = 0; i < 8; i++)
        ones += (b >> i) & 1;
    return (uint16_t)(b | ((ones & 1) ? 0 : 0x100));
}

/* --ps2-bad-parity N: the Nth byte the keyboard sends goes out with its parity bit wrong. */
static long sent_count;
static uint16_t next_frame(uint8_t b)
{
    uint16_t f = framed(b);
    if (++sent_count == opts.ps2_bad_parity)
        f ^= 0x100;
    return f;
}

static void reply(uint8_t b)
{
    if (reply_n < (int)sizeof reply_q)
        reply_q[reply_n++] = b;
}

static void command(uint64_t now, uint8_t b)
{
    host_spoke = 1;
    bat_due = 0;                                        /* no more power-on codes once spoken to */
    if (opts.io_trace)
        fprintf(stderr, "m68k-emu: ps2: %10llu host -> keyboard %02X\n", (unsigned long long)now, b);
    if (pending_cmd == 0xED || pending_cmd == 0xF3) {   /* the data byte of set LEDs / set typematic */
        if (pending_cmd == 0xED)
            leds = b;
        pending_cmd = 0;
        reply(0xFA);
        return;
    }
    switch (b) {
    case 0xFF:                                          /* reset: acknowledge, then the self-test again */
        q_len = q_head = 0;
        reply_n = 0;
        leds = 0;
        scanning = 1;
        host_spoke = 0;
        reply(0xFA);
        bat_due = now + BAT_DELAY;
        break;
    case 0xF2: reply(0xFA); reply(0xAB); reply(0x83); break;    /* identify: an MF2 keyboard */
    case 0xED: case 0xF3: pending_cmd = b; reply(0xFA); break;
    case 0xF4: scanning = 1; reply(0xFA); break;
    case 0xF5: scanning = 0; reply(0xFA); break;
    case 0xEE: reply(0xEE); break;                              /* echo */
    default:   reply(0xFE); break;                              /* not understood: send it again */
    }
}

/* Play the keyboard's side up to `now`. */
static void advance(uint64_t now)
{
    if (bat_due && now >= bat_due) {
        if (reply_n == 0)
            reply(0xAA);
        bat_due = host_spoke ? 0 : now + BAT_REPEAT;
    }
    while (rx_active) {
        int k = rx_event >> 1;
        uint64_t t = rx_t0 + (uint64_t)k * 2 * CLK_HALF + ((rx_event & 1) ? CLK_HALF : 0);
        if (t > now)
            break;
        int line = host_dat & dev_dat;
        if (!(rx_event & 1)) {                          /* falling edge k */
            dev_clk = 0;
            if (k >= 1 && k <= 9)
                cpld_bits |= (uint16_t)(line << (k - 1));
            if (k == 10)                                /* CPLD2: the stop edge; it is never a 1 here */
                io_ps2_deliver(cpld_bits, !line);
        } else {                                        /* rising edge k */
            dev_clk = 1;
            if (k <= 9)
                rx_bits |= (uint16_t)(line << k);
            if (k == 9)
                dev_dat = 0;                            /* the acknowledge, through the eleventh pulse */
            if (k == 10) {
                int par = 0;
                for (int i = 0; i < 9; i++)
                    par ^= (rx_bits >> i) & 1;
                dev_dat = 1;
                rx_active = 0;
                next_deliver = t + BYTE_INTERVAL;
                if (par && (rx_bits & 0x200))
                    command(t, (uint8_t)rx_bits);
                else
                    reply(0xFE);
            }
        }
        rx_event++;
    }
}

void ps2_host_lines(uint64_t now, int clk_released, int dat_released)
{
    advance(now);                                       /* edges before this change saw the old levels */
    if (host_clk && !clk_released) {
        host_clk_low_since = now;
        if (rx_active) {                                /* the host stopped the frame */
            rx_active = 0;
            dev_clk = dev_dat = 1;
        }
    }
    int was_request = host_clk && !host_dat;
    int long_enough = host_clk || now - host_clk_low_since >= RTS_MIN;
    host_clk = clk_released;
    host_dat = dat_released;
    if (!rx_active && host_clk && !host_dat && !was_request && long_enough) {
        rx_active = 1;
        rx_event = 0;
        rx_t0 = now + RTS_DELAY;
        rx_bits = cpld_bits = 0;
    }
}

int ps2_dev_clk(uint64_t now)
{
    advance(now);
    return dev_clk;
}

int ps2_dev_dat(uint64_t now)
{
    advance(now);
    return dev_dat;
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

void ps2_reset(void)
{
    if (!keymap_ready)
        build_maps();
    q_len = q_head = 0;
    next_deliver = 0;
    /* The reset button does not take the keyboard's power away: only the first call is a
     * power-on, with its self-test.  A frame the host was sending is forgotten. */
    if (!powered) {
        powered = 1;
        bat_due = BAT_DELAY;
    }
    host_clk = host_dat = dev_clk = dev_dat = 1;
    rx_active = 0;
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

void ps2_tick(uint64_t now)
{
    advance(now);
    /* nothing goes to the host during a frame from it, while it holds the clock low, or
     * while CPLD2 holds it because the last byte has not been read */
    if (rx_active || !host_clk || now < next_deliver || io_ps2_ready())
        return;
    if (reply_n) {                                      /* answers go before keys */
        if (opts.io_trace)
            fprintf(stderr, "m68k-emu: ps2: %10llu keyboard -> host %02X\n", (unsigned long long)now, reply_q[0]);
        io_ps2_deliver(next_frame(reply_q[0]), 0);
        memmove(reply_q, reply_q + 1, (size_t)--reply_n);
        next_deliver = now + BYTE_INTERVAL;
        return;
    }
    if (q_head == q_len) {
        q_head = q_len = 0;
        return;
    }
    if (!host_spoke)                                    /* this keyboard sends no keys until then */
        return;
    if (queue[q_head] & 0x100) {
        next_deliver = now + (uint64_t)(queue[q_head++] & 0xFF) * (CPU_CLOCK_HZ / 10);
        return;
    }
    io_ps2_deliver(next_frame((uint8_t)queue[q_head++]), 0);
    next_deliver = now + BYTE_INTERVAL;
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
            push(0x100 + 5);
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
