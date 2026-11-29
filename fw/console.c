/* Text console on a page of the frame buffer, in either video mode:
 *
 *   320 wide   a byte a pixel (hue, saturation, luminance); 6x10 font (X11 misc-fixed,
 *              font6x10.h); 53 x 24 cells on the whole page
 *   640 wide   a byte is two pixels of four bits of luminance, the high nibble on the
 *              left; 8x10 font with strokes two pixels wide (Schumacher Clean Bold,
 *              font8x10.h); 80 x 24 cells. The colours' luminance is what shows.
 *
 * A cell is 6 bytes of the page in the first and 4 in the second, and 10 lines in both, so
 * everything but drawing a glyph counts in bytes and lines and is the same code.
 *
 * The text keeps inside the part of the page the display shows (the "safe" rectangle: spec
 * video.safe_area at reset, changed by con_set_safe, which is the monitor's `margin` and
 * sys_set_video_safe). As many whole cells as fit are centred in the rectangle. Everything
 * outside the cells is the background colour, and whole lines of the page scroll, margins
 * included.
 *
 * Renders through con_fb so the host tests can point it at a malloc'd buffer. The first
 * cell's left edge is on an even byte, so glyph rows are written as aligned longs and
 * words taken from small tables rebuilt when the colours or the mode change. */
#include "bios.h"
#include "font6x10.h"
#include "font8x10.h"

_Static_assert(CON_FONT_W == FONT6X10_W && CON_FONT_H == FONT6X10_H && CON_FONT_H == FONT8X10_H, "console cell size");
_Static_assert(CON_HIRES_FONT_W == FONT8X10_W && CON_MAX_COLS >= VIDEO_WIDTH / CON_FONT_W, "console cell size");
_Static_assert(VIDEO_BYTES_PER_LINE % 4 == 0, "lines are long aligned");

#define ROW_BYTES (CON_FONT_H * VIDEO_BYTES_PER_LINE)
#define CELL_BYTES_LO CON_FONT_W            /* bytes of the page across a cell, 320 wide */
#define CELL_BYTES_HI (CON_HIRES_FONT_W / 2)    /* and 640 wide */

uint8_t *con_fb;
static struct video_safe safe = { VIDEO_SAFE_X, VIDEO_SAFE_Y, VIDEO_SAFE_WIDTH, VIDEO_SAFE_HEIGHT };
static int hires;                           /* the 640-wide mode */
static int cell;                            /* bytes of the page across a cell */
static int cols, rows;                      /* cells in use */
static int org_x, org_y;                    /* byte and line of cell (0, 0)'s top left corner; org_x is even */
static int cx, cy;
static uint8_t fg = HSL(0, 0, 15), bg = HSL(4, 1, 1);    /* white on deep blue; 640 wide, luminance 15 on 1 */
static uint32_t pix4[16];                   /* 320: 4 pixels, bit 3 of the index leftmost, memory order */
static uint16_t pix2[4];                    /* 320: 2 pixels, bit 1 leftmost */
static uint16_t nib4[16];                   /* 640: 4 pixels in two bytes, bit 3 leftmost */
static uint32_t bg4;
/* What the cells show: for the cursor and for laying out again. It is as wide as the widest
 * console; columns past the last one in use keep what they had, so text written 80 wide is
 * still there after a program has had the screen 53 wide for a while. */
static char text[CON_MAX_ROWS][CON_MAX_COLS];
static int cursor_on;

/* Whole cells of rectangle r, centred. The left edge has to be on an even byte: the centred
 * place is moved one byte left if that stays inside the rectangle, else one right, and if
 * neither fits (the cells fill the width exactly and it starts on an odd byte) a column
 * goes. */
static void place(const struct video_safe *r, int cb, int *pc, int *pr, int *px, int *py)
{
    int c = (int)r->width / cb, w = (int)r->width, x0 = (int)r->x;
    if (c > CON_MAX_COLS) c = CON_MAX_COLS;
    for (;;) {
        int x = x0 + (w - c * cb) / 2;
        if (!(x & 1)) { *px = x; break; }
        if (x - 1 >= x0) { *px = x - 1; break; }
        if (x + 1 + c * cb <= x0 + w) { *px = x + 1; break; }
        c--;
    }
    int n = (int)r->height / CON_FONT_H;
    if (n > CON_MAX_ROWS) n = CON_MAX_ROWS;
    *pc = c;
    *pr = n;
    *py = (int)r->y + ((int)r->height - n * CON_FONT_H) / 2;
}

int con_cols(void) { return cols; }
int con_rows(void) { return rows; }

void con_get_safe(struct video_safe *r) { *r = safe; }

/* in pixels of the mode in use */
void con_get_layout(struct con_layout *l)
{
    l->x = (uint32_t)(hires ? 2 * org_x : org_x);
    l->y = (uint32_t)org_y;
    l->cell_width = hires ? CON_HIRES_FONT_W : CON_FONT_W;
    l->cell_height = CON_FONT_H;
}

static uint32_t pack4(uint8_t a, uint8_t b, uint8_t c, uint8_t d)
{
    uint32_t v;
    uint8_t t[4] = { a, b, c, d };
    __builtin_memcpy(&v, t, 4);
    return v;
}

static uint16_t pack2(uint8_t a, uint8_t b)
{
    uint16_t v;
    uint8_t t[2] = { a, b };
    __builtin_memcpy(&v, t, 2);
    return v;
}

static void build_tables(void)
{
    if (hires) {
        uint8_t f = fg & 15, b = bg & 15;   /* the luminance of the two colours */
        for (int n = 0; n < 16; n++)
            nib4[n] = pack2((uint8_t)(((n & 8) ? f : b) << 4 | ((n & 4) ? f : b)),
                            (uint8_t)(((n & 2) ? f : b) << 4 | ((n & 1) ? f : b)));
        bg4 = pack4((uint8_t)(b << 4 | b), (uint8_t)(b << 4 | b), (uint8_t)(b << 4 | b), (uint8_t)(b << 4 | b));
        return;
    }
    for (int n = 0; n < 16; n++)
        pix4[n] = pack4((n & 8) ? fg : bg, (n & 4) ? fg : bg, (n & 2) ? fg : bg, (n & 1) ? fg : bg);
    for (int n = 0; n < 4; n++)
        pix2[n] = pack2((n & 2) ? fg : bg, (n & 1) ? fg : bg);
    bg4 = pack4(bg, bg, bg, bg);
}

static void draw_glyph(int x, int y, int c, int invert)
{
    unsigned off = (unsigned)(org_x + x * cell);
    uint8_t *p = con_fb + (org_y + y * CON_FONT_H) * VIDEO_BYTES_PER_LINE + off;
    if (c < 0 || c >= 128) c = '?';
    if (hires) {                            /* 8 pixels: two words, at a word-aligned place */
        const unsigned char *g = font8x10[c];
        unsigned mask = invert ? 0xFF : 0;
        for (int r = 0; r < CON_FONT_H; r++) {
            unsigned row = g[r] ^ mask;
            *(uint16_t *)p = nib4[row >> 4];
            *(uint16_t *)(p + 2) = nib4[row & 15];
            p += VIDEO_BYTES_PER_LINE;
        }
        return;
    }
    const unsigned char *g = font6x10[c];
    unsigned mask = invert ? 0x3F : 0;
    if (off & 2) {                          /* word at +0, long at +2 */
        for (int r = 0; r < CON_FONT_H; r++) {
            unsigned row = g[r] ^ mask;
            *(uint16_t *)p = pix2[row >> 4];
            *(uint32_t *)(p + 2) = pix4[row & 15];
            p += VIDEO_BYTES_PER_LINE;
        }
    } else {                                /* long at +0, word at +4 */
        for (int r = 0; r < CON_FONT_H; r++) {
            unsigned row = g[r] ^ mask;
            *(uint32_t *)p = pix4[row >> 2];
            *(uint16_t *)(p + 4) = pix2[row & 3];
            p += VIDEO_BYTES_PER_LINE;
        }
    }
}

/* Whole lines of the page, margins included. */
static void fill_lines(int line0, int nlines)
{
    uint32_t *p = (uint32_t *)(con_fb + line0 * VIDEO_BYTES_PER_LINE);
    uint32_t v = bg4;
    for (int i = nlines * VIDEO_BYTES_PER_LINE / 4; i > 0; i--)
        *p++ = v;
}

static void repaint(void)
{
    fill_lines(0, VIDEO_HEIGHT);
    for (int j = 0; j < rows; j++)
        for (int i = 0; i < cols; i++)
            if (text[j][i] != ' ') draw_glyph(i, j, text[j][i], 0);
}

void con_set_colors(uint8_t f, uint8_t b)
{
    fg = f;
    bg = b;
    build_tables();
}

void con_init(uint8_t *fb)
{
    con_fb = fb;
    hires = 0;
    cell = CELL_BYTES_LO;
    build_tables();
    place(&safe, cell, &cols, &rows, &org_x, &org_y);
    con_clear();
}

void con_clear(void)
{
    fill_lines(0, VIDEO_HEIGHT);
    memset(text, ' ', sizeof text);
    cx = cy = 0;
    cursor_on = 0;
}

/* The rectangle the display shows, or the mode, has changed: lay the cells out and paint
 * the page again from the copy of the text. Lines keep their place from the left; what is
 * beyond the new right edge is not shown (and comes back if the console is widened again),
 * and if the cursor's line would be below the last row the lines above it move up and the
 * top ones are lost. */
static void lay_out(const struct video_safe *r, int hi)
{
    int was_on = cursor_on, c, n, x, y;
    int cb = hi ? CELL_BYTES_HI : CELL_BYTES_LO;
    place(r, cb, &c, &n, &x, &y);
    safe = *r;
    cursor_on = 0;
    int drop = cy >= n ? cy - (n - 1) : 0;          /* lines lost from the top */
    if (drop) memmove(text[0], text[drop], (size_t)(CON_MAX_ROWS - drop) * CON_MAX_COLS);
    for (int j = n < CON_MAX_ROWS - drop ? n : CON_MAX_ROWS - drop; j < CON_MAX_ROWS; j++)
        memset(text[j], ' ', CON_MAX_COLS);
    cy -= drop;
    if (cx > c) cx = c;
    hires = hi; cell = cb;
    cols = c; rows = n; org_x = x; org_y = y;
    build_tables();
    repaint();
    if (was_on) con_cursor_show(1);
}

/* 0, or -1 with nothing changed if the rectangle leaves the page or is under the least size. */
int con_set_safe(const struct video_safe *r)
{
    if (r->x > VIDEO_WIDTH || r->width > VIDEO_WIDTH - r->x || r->y > VIDEO_HEIGHT || r->height > VIDEO_HEIGHT - r->y ||
        r->width < VIDEO_SAFE_MIN_WIDTH || r->height < VIDEO_SAFE_MIN_HEIGHT)
        return -1;
    lay_out(r, hires);
    return 0;
}

/* The video mode changed (bios_video_mode has set the hardware): 640 wide or not. */
void con_set_hires(int on)
{
    if (!on == !hires) return;
    struct video_safe r = safe;
    lay_out(&r, on != 0);
}

static void scroll(void)
{
    uint8_t *top = con_fb + org_y * VIDEO_BYTES_PER_LINE;
    memmove(top, top + ROW_BYTES, (size_t)(rows - 1) * ROW_BYTES);
    fill_lines(org_y + (rows - 1) * CON_FONT_H, CON_FONT_H);
    memmove(text[0], text[1], (size_t)(rows - 1) * CON_MAX_COLS);
    memset(text[rows - 1], ' ', CON_MAX_COLS);
}

/* A line begun again from the left is a new line: what an earlier, wider console left
 * beyond the columns now in use on that row goes. */
static void newline(void)
{
    cx = 0;
    if (++cy >= rows) {
        cy = rows - 1;
        scroll();
    } else if (cols < CON_MAX_COLS) {
        memset(text[cy] + cols, ' ', (size_t)(CON_MAX_COLS - cols));
    }
}

void con_putc(int c)
{
    int was_on = cursor_on;
    if (was_on) con_cursor_show(0);
    switch (c) {
    case '\n': newline(); break;
    case '\r': cx = 0; break;
    case '\b': if (cx > 0) cx--; else if (cx == 0 && cy > 0) { /* stay */ } break;
    case '\t': if (cx >= cols) newline(); cx = (cx + 8) & ~7; if (cx > cols) cx = cols; break;
    default:
        if (c < 0x20 || c > 0x7E) break;
        if (cx >= cols) newline();
        draw_glyph(cx, cy, c, 0);
        text[cy][cx] = (char)c;
        cx++;
        break;
    }
    if (was_on) con_cursor_show(1);
}

void con_puts(const char *s)
{
    while (*s) con_putc(*s++);
}

void con_set_cursor(int x, int y)
{
    int was_on = cursor_on;
    if (was_on) con_cursor_show(0);
    if (x < 0) x = 0;
    if (x > cols) x = cols;
    if (y < 0) y = 0;
    if (y >= rows) y = rows - 1;
    cx = x;
    cy = y;
    if (was_on) con_cursor_show(1);
}

void con_get_cursor(int *x, int *y)
{
    *x = cx;
    *y = cy;
}

void con_cursor_show(int on)
{
    if (on == cursor_on) return;
    cursor_on = on;
    int x = cx < cols ? cx : cols - 1;
    draw_glyph(x, cy, text[cy][x], on);
}

#ifdef HOST_TEST
const unsigned char *test_font_row(int c, int r) { return &font6x10[c][r]; }
const unsigned char *test_font8_row(int c, int r) { return &font8x10[c][r]; }
#endif
