/* Text console on a 320x240 page of hue/saturation/luminance bytes, 6x10 font (X11
 * misc-fixed, font6x10.h).
 *
 * The text keeps inside the part of the page the display shows (the "safe" rectangle: spec
 * video.safe_area at reset, changed by con_set_safe, which is the monitor's `margin` and
 * sys_set_video_safe). As many whole cells as fit are centred in the rectangle; with the
 * whole page that is 53 x 24 from pixel (0, 0), and the two pixels to the right of column
 * 52 stay background. Everything outside the cells is the background colour and whole
 * lines of the page scroll, margins included.
 *
 * Renders through con_fb so the host tests can point it at a malloc'd buffer. The first
 * cell's left edge is on an even pixel, so a cell starts long aligned or word aligned and
 * each glyph row is one aligned long write and one aligned word write taken from a 4-pixel
 * and a 2-pixel table rebuilt when the colours change. */
#include "bios.h"
#include "font6x10.h"

_Static_assert(CON_FONT_W == FONT6X10_W && CON_FONT_H == FONT6X10_H, "console cell size");
_Static_assert(VIDEO_BYTES_PER_LINE % 4 == 0, "lines are long aligned");

#define ROW_BYTES (CON_FONT_H * VIDEO_BYTES_PER_LINE)

uint8_t *con_fb;
static struct video_safe safe = { VIDEO_SAFE_X, VIDEO_SAFE_Y, VIDEO_SAFE_WIDTH, VIDEO_SAFE_HEIGHT };
static int cols, rows;                      /* cells in use */
static int org_x, org_y;                    /* top left pixel of cell (0, 0); org_x is even */
static int cx, cy;
static uint8_t fg = HSL(0, 0, 15), bg = HSL(4, 1, 1);    /* white on deep blue */
static uint32_t pix4[16];                   /* 4 pixels, bit 3 of the index leftmost, memory order */
static uint16_t pix2[4];                    /* 2 pixels, bit 1 leftmost */
static uint32_t bg4;
static char text[CON_MAX_ROWS][CON_MAX_COLS];   /* what the cells show: for the cursor and for laying out again */
static int cursor_on;

/* Whole cells of rectangle r, centred. The left edge has to be even: the centred place is
 * moved one pixel left if that stays inside the rectangle, else one right, and if neither
 * fits (the cells fill the width exactly and it starts on an odd pixel) a column goes. */
static void place(const struct video_safe *r, int *pc, int *pr, int *px, int *py)
{
    int c = (int)r->width / CON_FONT_W, w = (int)r->width, x0 = (int)r->x;
    if (c > CON_MAX_COLS) c = CON_MAX_COLS;
    for (;;) {
        int x = x0 + (w - c * CON_FONT_W) / 2;
        if (!(x & 1)) { *px = x; break; }
        if (x - 1 >= x0) { *px = x - 1; break; }
        if (x + 1 + c * CON_FONT_W <= x0 + w) { *px = x + 1; break; }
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

void con_get_layout(struct con_layout *l)
{
    l->x = (uint32_t)org_x;
    l->y = (uint32_t)org_y;
    l->cell_width = CON_FONT_W;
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
    for (int n = 0; n < 16; n++)
        pix4[n] = pack4((n & 8) ? fg : bg, (n & 4) ? fg : bg, (n & 2) ? fg : bg, (n & 1) ? fg : bg);
    for (int n = 0; n < 4; n++)
        pix2[n] = pack2((n & 2) ? fg : bg, (n & 1) ? fg : bg);
    bg4 = pack4(bg, bg, bg, bg);
}

static void draw_glyph(int x, int y, int c, int invert)
{
    const unsigned char *g = font6x10[(c >= 0 && c < 128) ? c : '?'];
    unsigned off = (unsigned)(org_x + x * CON_FONT_W);
    uint8_t *p = con_fb + (org_y + y * CON_FONT_H) * VIDEO_BYTES_PER_LINE + off;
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

void con_set_colors(uint8_t f, uint8_t b)
{
    fg = f;
    bg = b;
    build_tables();
}

void con_init(uint8_t *fb)
{
    con_fb = fb;
    build_tables();
    place(&safe, &cols, &rows, &org_x, &org_y);
    con_clear();
}

void con_clear(void)
{
    fill_lines(0, VIDEO_HEIGHT);
    memset(text, ' ', sizeof text);
    cx = cy = 0;
    cursor_on = 0;
}

/* The rectangle the display shows has changed: lay the cells out in it and paint the page
 * again from the copy of the text. Lines keep their place from the left; what is beyond
 * the new right edge is cut off, and if the cursor's line would be below the last row the
 * lines above it move up and the top ones are lost. 0, or -1 with nothing changed if the
 * rectangle leaves the page or is under the least size. */
int con_set_safe(const struct video_safe *r)
{
    if (r->x > VIDEO_WIDTH || r->width > VIDEO_WIDTH - r->x || r->y > VIDEO_HEIGHT || r->height > VIDEO_HEIGHT - r->y ||
        r->width < VIDEO_SAFE_MIN_WIDTH || r->height < VIDEO_SAFE_MIN_HEIGHT)
        return -1;
    int was_on = cursor_on, c, n, x, y;
    place(r, &c, &n, &x, &y);
    safe = *r;
    cursor_on = 0;
    int drop = cy >= n ? cy - (n - 1) : 0;          /* lines lost from the top */
    if (drop) memmove(text[0], text[drop], (size_t)(CON_MAX_ROWS - drop) * CON_MAX_COLS);
    for (int j = 0; j < CON_MAX_ROWS; j++)
        for (int i = 0; i < CON_MAX_COLS; i++)
            if (j >= n || j >= CON_MAX_ROWS - drop || i >= c) text[j][i] = ' ';
    cy -= drop;
    if (cx > c) cx = c;
    cols = c; rows = n; org_x = x; org_y = y;
    fill_lines(0, VIDEO_HEIGHT);
    for (int j = 0; j < rows; j++)
        for (int i = 0; i < cols; i++)
            if (text[j][i] != ' ') draw_glyph(i, j, text[j][i], 0);
    if (was_on) con_cursor_show(1);
    return 0;
}

static void scroll(void)
{
    uint8_t *top = con_fb + org_y * VIDEO_BYTES_PER_LINE;
    memmove(top, top + ROW_BYTES, (size_t)(rows - 1) * ROW_BYTES);
    fill_lines(org_y + (rows - 1) * CON_FONT_H, CON_FONT_H);
    memmove(text[0], text[1], (size_t)(rows - 1) * CON_MAX_COLS);
    memset(text[rows - 1], ' ', CON_MAX_COLS);
}

static void newline(void)
{
    cx = 0;
    if (++cy >= rows) {
        cy = rows - 1;
        scroll();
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
#endif
