/* The keyboard: key numbers from the RP2354B -> the machine's key codes -> characters and
 * escape sequences, raw key events, and the repeat of a held key.
 *
 * KEY CODES. The keyboard is a USB one on the RP2354B, which sends the USB usage number of
 * each key as it goes down and comes up (link.c, spec "link"). key_usage turns that number
 * into the machine's own code for the key: the number a PS/2 keyboard of scan code set 2
 * sent for it, with KEY_EXTENDED for the keys that had an E0 before them. Those are the
 * codes the machine's first keyboards sent, programs read them through sys_key_event, and
 * they did not change when the keyboard did.
 *
 * Raw events (input_key_event_push): bits 7..0 the code, bit 8 (KEY_RELEASE) the key came
 * up, bit 9 (KEY_EXTENDED). Characters (input_kbd_push): printable keys with shift/caps,
 * Ctrl+letter -> 0x01..0x1A, Enter -> '\r', Backspace -> 0x08, Tab, Esc; cursor and
 * function keys as VT100/xterm sequences:
 *   Up/Down/Right/Left  ESC [ A / B / C / D      Home ESC [ H    End ESC [ F
 *   Ins/Del/PgUp/PgDn   ESC [ 2~ / 3~ / 5~ / 6~
 *   F1-F4  ESC O P/Q/R/S   F5-F12  ESC [ 15~ 17~ 18~ 19~ 20~ 21~ 23~ 24~
 *
 * REPEAT. A USB keyboard says once that a key is down, so the repeat is made here
 * (keys_service, once a frame from the VBLANK interrupt): the key pressed last, while it is
 * still down, comes again as a press after rep_delay frames and then every rep_every, as a
 * character and as a raw event both, which is what a PS/2 keyboard did by itself. Shift,
 * Ctrl, Alt, the GUI keys and the three lock keys do not repeat and do not stop the repeat
 * of another key. The two times are KEY_REPEAT_DELAY and KEY_REPEAT_EVERY (the spec's, half
 * a second and twenty a second) from a reset until sys_key_repeat sets others (keys_repeat),
 * which stay when the program that set them ends. A delay of 0 is no repeat.
 *
 * LIGHTS. Caps Lock is kept here, so its light is too: link_leds says which are lit. Num
 * Lock is always lit, because the keypad always types digits. */
#include "bios.h"

static struct {
    uint8_t shift, ctrl, alt;   /* bit 0 the left key, bit 1 the right */
    uint8_t caps;
    uint16_t rep_code;          /* the key that repeats, 0 = none */
    uint8_t rep_wait;           /* frames until it next does */
    uint8_t rep_delay;          /* frames a key is held before it first repeats, 0 = no repeat */
    uint8_t rep_every;          /* frames from one repeat to the next */
} st;

/* USB keyboard usage number -> key code. 0 = no code (the key is ignored). X = KEY_EXTENDED. */
#define X KEY_EXTENDED
static const uint16_t usage_code[] = {
    /* 04 a..z */ 0x1C, 0x32, 0x21, 0x23, 0x24, 0x2B, 0x34, 0x33, 0x43, 0x3B, 0x42, 0x4B, 0x3A,
                  0x31, 0x44, 0x4D, 0x15, 0x2D, 0x1B, 0x2C, 0x3C, 0x2A, 0x1D, 0x22, 0x35, 0x1A,
    /* 1E 1..0 */ 0x16, 0x1E, 0x26, 0x25, 0x2E, 0x36, 0x3D, 0x3E, 0x46, 0x45,
    /* 28 Enter Esc Backspace Tab Space */ 0x5A, 0x76, 0x66, 0x0D, 0x29,
    /* 2D - = [ ] \ */ 0x4E, 0x55, 0x54, 0x5B, 0x5D,
    /* 32 (the key beside Enter on other layouts) ; ' ` , . / */ 0x5D, 0x4C, 0x52, 0x0E, 0x41, 0x49, 0x4A,
    /* 39 Caps Lock */ 0x58,
    /* 3A F1..F12 */ 0x05, 0x06, 0x04, 0x0C, 0x03, 0x0B, 0x83, 0x0A, 0x01, 0x09, 0x78, 0x07,
    /* 46 PrtSc, Scroll Lock, Pause (no code) */ X | 0x7C, 0x7E, 0,
    /* 49 Insert Home PgUp Delete End PgDn */ X | 0x70, X | 0x6C, X | 0x7D, X | 0x71, X | 0x69, X | 0x7A,
    /* 4F Right Left Down Up */ X | 0x74, X | 0x6B, X | 0x72, X | 0x75,
    /* 53 Num Lock, keypad / * - + Enter */ 0x77, X | 0x4A, 0x7C, 0x7B, 0x79, X | 0x5A,
    /* 59 keypad 1..9 0 . */ 0x69, 0x72, 0x7A, 0x6B, 0x73, 0x74, 0x6C, 0x75, 0x7D, 0x70, 0x71,
    /* 64 (the key beside left Shift on other layouts), Menu */ 0x61, X | 0x2F,
};
#define USAGE_FIRST 0x04
#define USAGE_LAST  (USAGE_FIRST + (int)(sizeof usage_code / sizeof usage_code[0]) - 1)
/* E0..E7: left Ctrl, Shift, Alt, GUI; right Ctrl, Shift, Alt, GUI */
static const uint16_t mod_code[8] = { 0x14, 0x12, 0x11, X | 0x1F, X | 0x14, 0x59, X | 0x11, X | 0x27 };
#undef X

/* index = scan code (set 2, non-E0), value = ASCII unshifted; 0 = not a character */
static const char map_plain[128] = {
    /* 00 */ 0,    0,    0,    0,    0,    0,    0,    0,
    /* 08 */ 0,    0,    0,    0,    0,    '\t', '`',  0,
    /* 10 */ 0,    0,    0,    0,    0,    'q',  '1',  0,
    /* 18 */ 0,    0,    'z',  's',  'a',  'w',  '2',  0,
    /* 20 */ 0,    'c',  'x',  'd',  'e',  '4',  '3',  0,
    /* 28 */ 0,    ' ',  'v',  'f',  't',  'r',  '5',  0,
    /* 30 */ 0,    'n',  'b',  'h',  'g',  'y',  '6',  0,
    /* 38 */ 0,    0,    'm',  'j',  'u',  '7',  '8',  0,
    /* 40 */ 0,    ',',  'k',  'i',  'o',  '0',  '9',  0,
    /* 48 */ 0,    '.',  '/',  'l',  ';',  'p',  '-',  0,
    /* 50 */ 0,    0,    '\'', 0,    '[',  '=',  0,    0,
    /* 58 */ 0,    0,    '\r', ']',  0,    '\\', 0,    0,
    /* 60 */ 0,    0,    0,    0,    0,    0,    '\b', 0,
    /* 68 */ 0,    '1',  0,    '4',  '7',  0,    0,    0,
    /* 70 */ '0',  '.',  '2',  '5',  '6',  '8',  0x1B, 0,
    /* 78 */ 0,    '+',  '3',  '-',  '*',  '9',  0,    0,
};
static const char map_shift[128] = {
    /* 00 */ 0,    0,    0,    0,    0,    0,    0,    0,
    /* 08 */ 0,    0,    0,    0,    0,    '\t', '~',  0,
    /* 10 */ 0,    0,    0,    0,    0,    'Q',  '!',  0,
    /* 18 */ 0,    0,    'Z',  'S',  'A',  'W',  '@',  0,
    /* 20 */ 0,    'C',  'X',  'D',  'E',  '$',  '#',  0,
    /* 28 */ 0,    ' ',  'V',  'F',  'T',  'R',  '%',  0,
    /* 30 */ 0,    'N',  'B',  'H',  'G',  'Y',  '^',  0,
    /* 38 */ 0,    0,    'M',  'J',  'U',  '&',  '*',  0,
    /* 40 */ 0,    '<',  'K',  'I',  'O',  ')',  '(',  0,
    /* 48 */ 0,    '>',  '?',  'L',  ':',  'P',  '_',  0,
    /* 50 */ 0,    0,    '"',  0,    '{',  '+',  0,    0,
    /* 58 */ 0,    0,    '\r', '}',  0,    '|',  0,    0,
    /* 60 */ 0,    0,    0,    0,    0,    0,    '\b', 0,
    /* 68 */ 0,    '1',  0,    '4',  '7',  0,    0,    0,
    /* 70 */ '0',  '.',  '2',  '5',  '6',  '8',  0x1B, 0,
    /* 78 */ 0,    '+',  '3',  '-',  '*',  '9',  0,    0,
};

/* function keys: scan code -> F number */
static int fkey(uint8_t sc)
{
    switch (sc) {
    case 0x05: return 1;  case 0x06: return 2;  case 0x04: return 3;  case 0x0C: return 4;
    case 0x03: return 5;  case 0x0B: return 6;  case 0x83: return 7;  case 0x0A: return 8;
    case 0x01: return 9;  case 0x09: return 10; case 0x78: return 11; case 0x07: return 12;
    default: return 0;
    }
}

static void push_str(const char *s)
{
    while (*s) input_kbd_push((uint8_t)*s++);
}

void keys_init(void)
{
    memset(&st, 0, sizeof st);
    st.rep_delay = KEY_REPEAT_DELAY;
    st.rep_every = KEY_REPEAT_EVERY;
}

static uint8_t leds(void) { return (uint8_t)(LINK_LED_NUM | (st.caps ? LINK_LED_CAPS : 0)); }

/* The lights as they should be now: link.c sends them when the RP2354B has (re)started. */
uint8_t keys_leds(void) { return leds(); }

static void ext_key(uint8_t sc)
{
    const char *seq = 0;
    switch (sc) {
    case 0x75: seq = "\033[A"; break;   /* up */
    case 0x72: seq = "\033[B"; break;   /* down */
    case 0x74: seq = "\033[C"; break;   /* right */
    case 0x6B: seq = "\033[D"; break;   /* left */
    case 0x6C: seq = "\033[H"; break;   /* home */
    case 0x69: seq = "\033[F"; break;   /* end */
    case 0x70: seq = "\033[2~"; break;  /* insert */
    case 0x71: seq = "\033[3~"; break;  /* delete */
    case 0x7D: seq = "\033[5~"; break;  /* page up */
    case 0x7A: seq = "\033[6~"; break;  /* page down */
    case 0x5A: input_kbd_push('\r'); return;    /* keypad enter */
    case 0x4A: input_kbd_push('/'); return;     /* keypad / */
    default: return;
    }
    push_str(seq);
}

static void held(uint8_t *keys, uint8_t bit, int release)
{
    if (release) *keys &= (uint8_t)~bit; else *keys |= bit;
}

/* One key by its code (with KEY_EXTENDED), going down or coming up: the raw event, and the
 * character or sequence it types. Called for the key itself and for each repeat. */
void key_code(uint16_t code, int down)
{
    uint8_t b = (uint8_t)code;
    int release = !down, ext = (code & KEY_EXTENDED) != 0;

    input_key_event_push((uint16_t)(code | (release ? KEY_RELEASE : 0)));

    if (ext) {
        if (b == 0x14) { held(&st.ctrl, 2, release); return; }
        if (b == 0x11) { held(&st.alt, 2, release); return; }
        if (!release) ext_key(b);
        return;
    }

    switch (b) {
    case 0x12: held(&st.shift, 1, release); return;
    case 0x59: held(&st.shift, 2, release); return;
    case 0x14: held(&st.ctrl, 1, release); return;
    case 0x11: held(&st.alt, 1, release); return;
    case 0x58: if (!release) { st.caps = !st.caps; link_leds(leds()); } return;
    default: break;
    }
    if (release) return;

    int f = fkey(b);
    if (f) {
        static const char f5[] = { 15, 17, 18, 19, 20, 21, 23, 24 };
        char seq[8];
        if (f <= 4) { seq[0] = 0x1B; seq[1] = 'O'; seq[2] = (char)('P' + f - 1); seq[3] = 0; }
        else ksnprintf(seq, sizeof seq, "\033[%d~", f5[f - 5]);
        push_str(seq);
        return;
    }
    if (b >= 128) return;
    char c = st.shift ? map_shift[b] : map_plain[b];
    if (!c) return;
    if (c >= 'a' && c <= 'z') {
        if (st.caps) c = (char)(c - 'a' + 'A');
    } else if (c >= 'A' && c <= 'Z') {
        if (st.caps && st.shift) c = (char)(c - 'A' + 'a');
    }
    if (st.ctrl) {
        if ((c >= 'a' && c <= 'z')) c = (char)(c - 'a' + 1);
        else if ((c >= 'A' && c <= 'Z')) c = (char)(c - 'A' + 1);
        else if (c >= '@' && c <= '_') c = (char)(c - '@');
        else if (c == ' ' || c == '2') c = 0;        /* NUL */
        else return;
    }
    input_kbd_push((uint8_t)c);
}

static int repeats(uint16_t code)
{
    switch (code) {
    case 0x12: case 0x59: case 0x14: case 0x11: case 0x58: case 0x77: case 0x7E:
    case KEY_EXTENDED | 0x14: case KEY_EXTENDED | 0x11: case KEY_EXTENDED | 0x1F: case KEY_EXTENDED | 0x27:
        return 0;
    default:
        return 1;
    }
}

/* A KEY message from the RP2354B (link.c, at the link's interrupt level): a key by its USB
 * usage number. */
void key_usage(uint8_t usage, int down)
{
    uint16_t code = usage >= 0xE0 ? (usage <= 0xE7 ? mod_code[usage - 0xE0] : 0)
                  : (usage >= USAGE_FIRST && usage <= USAGE_LAST) ? usage_code[usage - USAGE_FIRST] : 0;
    if (!code) return;
    if (down) {
        if (st.rep_delay && repeats(code)) { st.rep_code = code; st.rep_wait = st.rep_delay; }
    } else if (code == st.rep_code) {
        st.rep_code = 0;
    }
    key_code(code, down);
}

/* The keyboard went away (link.c): no key is down any more, and none will say it came up. */
void keys_release_all(void)
{
    st.shift = st.ctrl = st.alt = 0;
    st.rep_code = 0;
}

/* sys_key_repeat: set the two times, a negative one staying as it is, and return what they
 * were as delay * 256 + every. A key repeating now goes on at the new interval after its
 * next repeat, and stops if the repeat was turned off. */
int keys_repeat(int delay, int every)
{
    int old = (st.rep_delay << 8) | st.rep_every;
    if (delay > KEY_REPEAT_MAX || every > KEY_REPEAT_MAX || every == 0) return E_INVAL;
    if (every > 0) st.rep_every = (uint8_t)every;
    if (delay >= 0) {
        st.rep_delay = (uint8_t)delay;
        if (!delay) st.rep_code = 0;
    }
    return old;
}

/* Once a frame, from the VBLANK interrupt. The link's interrupt is kept out while the
 * repeat is made, because key_usage fills the same queues from there; a byte that arrives
 * meanwhile waits in CPLD2, which holds the link's clock until it is read. */
void keys_service(void)
{
    uint16_t sr;
    if (!st.rep_code) return;
    sr = irq_block_link();
    if (st.rep_code && --st.rep_wait == 0) {
        st.rep_wait = st.rep_every;
        key_code(st.rep_code, 1);
    }
    irq_restore(sr);
}
