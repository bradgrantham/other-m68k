/* paint: draw pictures with the mouse, the joystick or the keyboard, and keep them as BMP
 * files.
 *
 *   paint [FILE]       a picture of 320 x 240 pixels in the 144 colors
 *   paint -w [FILE]    a picture of 640 x 240 pixels in 16 grays
 *
 * The picture is page 1, which is on show, so what is seen is what is saved, and it is
 * still on page 1 when the program has ended (`page 1`, `sstv --page 1`). It is always the
 * whole page. The pointer, the panel and the line of messages keep to the part of the
 * page the display shows (the monitor's `margin`).
 *
 * This file is the program around the tools: where the pointer is and what is pressed
 * (three sources at once: the mouse, the joystick, the keys), the panel of tools and
 * colors, the line of messages and questions, and files. What a tool does to the picture
 * is paint_core.c, which is tested on the PC (test/paint_test.c).
 *
 * The panel and the line of messages are drawn over the picture, and the pointer too.
 * Each keeps what it covered and puts it back, and all three are taken off before a tool
 * draws and before the picture is saved (clear_way). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "syscalls.h"
#include "hw.h"
#include "gfx.h"
#include "paint.h"

static struct gfx_surface pic;          /* page 1, all of it: what the tools draw on */
static struct gfx_surface view;         /* page 1, the part that shows: the pointer, the panel, messages */
static struct paint P;
static struct gfx_pointer ptr;
static int wide, U;                     /* U: pixels across that are as wide as a line is high, nearly */
static char name[64];                   /* the picture's file, "" before it has one */

#define WHITE 15                        /* in both formats */
#define BLACK 0
#define DARK  3                         /* the panel's own grays */
#define MID   6

/* ---- what is drawn over the picture ---------------------------------------------------- */

#define PANEL_H 60
#define BAR_H   12
enum { OV_NONE, OV_PANEL, OV_BAR };
static uint8_t *under;                  /* the lines of the picture an overlay covers */
static int ov, ov_y, ov_h;
static int bar_frames;                  /* a message goes by itself after this many frames; 0: stays */

static void ov_close(void)
{
    if (!ov) return;
    gfx_pointer_hide(&ptr);
    memcpy(pic.pix + (long)ov_y * pic.stride, under, (size_t)ov_h * (size_t)pic.stride);
    ov = OV_NONE;
}

static void ov_open(int kind, int h)
{
    ov_close();
    gfx_pointer_hide(&ptr);
    ov = kind;
    ov_h = h;
    ov_y = view.cy1 - h;
    memcpy(under, pic.pix + (long)ov_y * pic.stride, (size_t)h * (size_t)pic.stride);
}

/* before the picture is drawn on, read or saved */
static void clear_way(void)
{
    ov_close();
    gfx_pointer_hide(&ptr);
}

/* ---- colors ------------------------------------------------------------------------------ */

/* A color picture's palette is nine rows of sixteen: a row for each hue, dark to bright,
 * and the grays. A wide picture has the grays only. */
#define ROW_GRAY 8
static int color_at(int row, int l) { return wide || row == ROW_GRAY ? l : HSL(row, 1, l); }
static int color_row(int c) { return wide || !(c & 0x10) ? ROW_GRAY : (c >> 5) & 7; }
static int color_lum(int c) { return c & 15; }
static int text_on(int c) { return color_lum(c) >= 8 ? BLACK : WHITE; }    /* a color that shows on c */

/* ---- the line of messages ---------------------------------------------------------------- */

static void swatches(int x, int y, int w, int h)   /* the drawing color in front of the background color */
{
    gfx_frect(&view, x + w / 3, y + h / 3, w - w / 3, h - h / 3, P.color[1]);
    gfx_rect(&view, x + w / 3, y + h / 3, w - w / 3, h - h / 3, text_on(P.color[1]));
    gfx_frect(&view, x, y, w - w / 3, h - h / 3, P.color[0]);
    gfx_rect(&view, x, y, w - w / 3, h - h / 3, text_on(P.color[0]));
}

static void bar(const char *msg, int frames)
{
    if (ov != OV_BAR) ov_open(OV_BAR, BAR_H);
    int x0 = view.cx0, w = view.cx1 - view.cx0;
    gfx_frect(&view, x0, ov_y, w, BAR_H, BLACK);
    gfx_hline(&view, x0, ov_y, w, MID);
    gfx_clip(&view, x0, view.cy0, w - 22 * U, view.cy1 - view.cy0);     /* long text stops short of the colors */
    gfx_text(&view, x0 + 2 * U, ov_y + 2, msg, WHITE, BLACK);
    gfx_clip(&view, x0, view.cy0, w, view.cy1 - view.cy0);
    swatches(x0 + w - 20 * U, ov_y + 2, 18 * U, 9);
    bar_frames = frames;
}

static const char *const tool_name[PT_TOOLS] = { "Brush", "Line", "Rectangle", "Ellipse", "Fill", "Pick a color", "Text" };

/* ---- the panel --------------------------------------------------------------------------- */

/* Places are in units of U pixels across and lines down, from the panel's top left corner,
 * so that the panel looks the same in both modes. */
#define BOX_W 20
#define BOX_H 18
#define PAL_X 110                       /* where the palette starts */
#define PAL_Y 3
#define PAL_H 54
enum { IT_TOOL = 0, IT_SIZE = PT_TOOLS, IT_SWAP = IT_SIZE + 4, IT_COUNT };

static void item_box(int i, int *x, int *y, int *w, int *h)    /* in pixels of the view */
{
    int col, row;
    *w = BOX_W * U;
    *h = BOX_H;
    if (i == IT_SWAP) { col = 4; row = 0; *w = 22 * U; *h = 2 * BOX_H + 1; }
    else if (i >= IT_SIZE) { col = i - IT_SIZE; row = 2; }
    else { col = i & 3; row = i >> 2; }
    *x = view.cx0 + (2 + col * (BOX_W + 1)) * U;
    *y = ov_y + 2 + row * (BOX_H + 1);
}

static int pal_cell_w(void) { return ((view.cx1 - view.cx0) / U - PAL_X - 2) / 16; }
static int pal_rows(void) { return wide ? 1 : 9; }

static void pal_box(int row, int l, int *x, int *y, int *w, int *h)
{
    *w = pal_cell_w() * U;
    *h = PAL_H / pal_rows();
    *x = view.cx0 + PAL_X * U + l * *w;
    *y = ov_y + PAL_Y + row * *h;
}

static void panel_draw(void)
{
    static const char letters[PT_TOOLS + 1] = "BLREFPT";
    int x, y, w, h, x0 = view.cx0, vw = view.cx1 - view.cx0;
    int cw = wide ? 8 : 6;
    gfx_frect(&view, x0, ov_y, vw, PANEL_H, DARK);
    gfx_hline(&view, x0, ov_y, vw, WHITE);
    for (int i = 0; i < PT_TOOLS; i++) {
        int on = i == P.tool, fg = on ? BLACK : WHITE, bg = on ? WHITE : MID;
        char s[2] = { letters[i], 0 };
        item_box(i, &x, &y, &w, &h);
        gfx_frect(&view, x, y, w, h, bg);
        if (i == PT_RECT || i == PT_ELLIPSE) {
            /* the letter, and beside it the shape as it will be drawn: outline or filled */
            int sx = x + 10 * U, sy = y + 5, filled = P.filled[i - PT_RECT];
            gfx_text(&view, x + 2 * U, y + 4, s, fg, GFX_CLEAR);
            if (i == PT_RECT) {
                if (filled) gfx_frect(&view, sx, sy, 8 * U, 8, fg);
                else { gfx_pen(&view, U, 1); gfx_rect(&view, sx, sy, 8 * U, 8, fg); }
            } else {
                if (filled) gfx_fellipse(&view, sx + 4 * U, sy + 4, 4 * U, 4, fg);
                else { gfx_pen(&view, U, 1); gfx_ellipse(&view, sx + 4 * U - U / 2, sy + 4, 4 * U, 4, fg); }
            }
            gfx_pen(&view, 1, 1);
        } else gfx_text(&view, x + (w - cw) / 2, y + 4, s, fg, GFX_CLEAR);
    }
    for (int i = 0; i < 4; i++) {
        int n = 1 << i, on = n == P.size;
        item_box(IT_SIZE + i, &x, &y, &w, &h);
        gfx_frect(&view, x, y, w, h, on ? WHITE : MID);
        gfx_frect(&view, x + (w - n * U) / 2, y + (h - n) / 2, n * U, n, on ? BLACK : WHITE);
    }
    item_box(IT_SWAP, &x, &y, &w, &h);
    swatches(x + 2 * U, y + 4, w - 4 * U, h - 8);
    for (int row = 0; row < pal_rows(); row++)
        for (int l = 0; l < 16; l++) {
            pal_box(row, l, &x, &y, &w, &h);
            gfx_frect(&view, x, y, w, h, color_at(row, l));
        }
    /* the drawing color's place in the palette */
    pal_box(wide ? 0 : color_row(P.color[0]), color_lum(P.color[0]), &x, &y, &w, &h);
    gfx_pen(&view, U, 1);
    gfx_rect(&view, x, y, w, h, text_on(P.color[0]));
    gfx_pen(&view, 1, 1);
}

static void panel_toggle(void)
{
    if (ov == OV_PANEL) { ov_close(); return; }
    ov_open(OV_PANEL, PANEL_H);
    panel_draw();
}

static int inside(int px, int py, int x, int y, int w, int h) { return px >= x && px < x + w && py >= y && py < y + h; }

/* a press on the panel; which is 0 for the left button and 1 for the right */
static void panel_click(int px, int py, int which)
{
    int x, y, w, h;
    for (int i = 0; i < IT_COUNT; i++) {
        item_box(i, &x, &y, &w, &h);
        if (!inside(px, py, x, y, w, h)) continue;
        if (i == IT_SWAP) paint_swap(&P);
        else if (i >= IT_SIZE) paint_size(&P, 1 << (i - IT_SIZE));
        else paint_tool(&P, i);
    }
    pal_box(0, 0, &x, &y, &w, &h);
    if (inside(px, py, x, y, w * 16, h * pal_rows()))
        P.color[which] = (uint8_t)color_at((py - y) / h, (px - x) / w);
    gfx_pointer_hide(&ptr);
    panel_draw();
}

/* ---- the keyboard ------------------------------------------------------------------------ */

/* The machine's key codes (those of PS/2 scan code set 2), US layout: the BIOS's tables (fw/keys.c), as the editor has them. The keys
 * are read as presses and releases (sys_key_event), because the arrow keys and Space are
 * held down to move and to draw. */
static const char map_plain[128] = {
    0,0,0,0,0,0,0,0, 0,0,0,0,0,'\t','`',0, 0,0,0,0,0,'q','1',0, 0,0,'z','s','a','w','2',0,
    0,'c','x','d','e','4','3',0, 0,' ','v','f','t','r','5',0, 0,'n','b','h','g','y','6',0,
    0,0,'m','j','u','7','8',0, 0,',','k','i','o','0','9',0, 0,'.','/','l',';','p','-',0,
    0,0,'\'',0,'[','=',0,0, 0,0,'\r',']',0,'\\',0,0, 0,0,0,0,0,0,'\b',0,
    0,'1',0,'4','7',0,0,0, '0','.','2','5','6','8',0x1B,0, 0,'+','3','-','*','9',0,0,
};
static const char map_shift[128] = {
    0,0,0,0,0,0,0,0, 0,0,0,0,0,'\t','~',0, 0,0,0,0,0,'Q','!',0, 0,0,'Z','S','A','W','@',0,
    0,'C','X','D','E','$','#',0, 0,' ','V','F','T','R','%',0, 0,'N','B','H','G','Y','^',0,
    0,0,'M','J','U','&','*',0, 0,'<','K','I','O',')','(',0, 0,'>','?','L',':','P','_',0,
    0,0,'"',0,'{','+',0,0, 0,0,'\r','}',0,'|',0,0, 0,0,0,0,0,0,'\b',0,
    0,'1',0,'4','7',0,0,0, '0','.','2','5','6','8',0x1B,0, 0,'+','3','-','*','9',0,0,
};
#define K_CTRL 0x100                    /* with a letter: K_CTRL | 's' */
#define SC_SPACE 0x29

static int shift, ctrl, caps;
static int arrows;                      /* the arrow keys held, as JOY_* bits */

/* Shift, Ctrl and Caps Lock: 1 if the event was one of them */
static int modifier(int code, int down)
{
    if (code == 0x12 || code == 0x59) { shift = down; return 1; }
    if (code == 0x14 || code == 0x214) { ctrl = down; return 1; }
    if (code == 0x58) { if (down) caps = !caps; return 1; }
    return 0;
}

static int arrow_bit(int code)
{
    switch (code) {
    case 0x275: return JOY_UP;
    case 0x272: return JOY_DOWN;
    case 0x26B: return JOY_LEFT;
    case 0x274: return JOY_RIGHT;
    }
    return 0;
}

/* the character a key press stands for, K_CTRL | letter, or 0 */
static int key_char(int code)
{
    if (code == 0x25A) return '\r';                     /* keypad Enter */
    if (code & KEY_EXTENDED) return 0;
    int c = (unsigned char)(shift ? map_shift : map_plain)[code & 0x7F];
    int letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
    if (caps && letter) c ^= 0x20;
    if (ctrl && letter) return K_CTRL | (c | 0x20);
    return c;
}

/* ---- questions on the line of messages ---------------------------------------------------- */

/* The next character typed, waiting for it. The mouse is not followed meanwhile. */
static int wait_char(void)
{
    for (;;) {
        struct mouse m;
        int ev;
        while (sys_pollchar() >= 0) ;
        while (sys_mouse_next(&m) == 1) ;
        while ((ev = sys_key_event()) >= 0) {
            int code = ev & 0x2FF, down = !(ev & KEY_RELEASE);
            if (modifier(code, down) || !down) continue;
            int c = key_char(code);
            if (c) return c;
        }
        sys_wait_vblank();
    }
}

/* A line of input after label, with what buf holds offered. 1 on Enter, 0 on ESC. */
static int ask(const char *label, char *buf, size_t size)
{
    char line[120];
    size_t n = strlen(buf);
    for (;;) {
        snprintf(line, sizeof line, "%s%s_", label, buf);
        bar(line, 0);
        int c = wait_char();
        if (c == '\r') { ov_close(); return 1; }
        if (c == 0x1B) { ov_close(); return 0; }
        if (c == '\b') { if (n) buf[--n] = 0; }
        else if (c > ' ' && c < 127 && n + 1 < size) { buf[n++] = (char)c; buf[n] = 0; }
    }
}

static int ask_yes(const char *question)
{
    bar(question, 0);
    for (;;) {
        int c = wait_char();
        if (c == 'y' || c == 'Y') { ov_close(); return 1; }
        if (c == 'n' || c == 'N' || c == 0x1B) { ov_close(); return 0; }
    }
}

/* ---- commands ---------------------------------------------------------------------------- */

static int held;                        /* what is holding the button down: SRC_* */
enum { SRC_LEFT = 1, SRC_RIGHT = 2, SRC_JOY = 4, SRC_KEY = 8 };
static int drag_moved;                  /* the shape in hand is to be drawn again where the pointer now is */

/* say on the line of messages what the tool, the size and the colors are */
static void status(void)
{
    char s[64];
    const char *how = (P.tool == PT_RECT && P.filled[0]) || (P.tool == PT_ELLIPSE && P.filled[1]) ? ", filled" : "";
    snprintf(s, sizeof s, "%s%s  size %d", tool_name[P.tool], how, P.size);
    bar(s, 90);
}

/* a setting changed: show it, on the panel if that is open */
static void show_setting(void)
{
    if (ov == OV_PANEL) { gfx_pointer_hide(&ptr); panel_draw(); }
    else if (P.state != PS_TEXT) status();      /* not over text being typed */
}

/* end whatever is in hand, keeping it, before a command that is not a tool's */
static void settle(void)
{
    if (P.state != PS_IDLE) { clear_way(); paint_finish(&P); }
    held = 0;
    arrows = 0;
    drag_moved = 0;
}

static void with_bmp(char *path, size_t size)
{
    const char *dot = strrchr(path, '.'), *sep = strrchr(path, '/');
    const char *colon = strrchr(path, ':');
    if (!sep || (colon && colon > sep)) sep = colon;
    if ((!dot || (sep && dot < sep)) && strlen(path) + 5 <= size) strcat(path, ".BMP");
}

static void message(const char *what, const char *path)
{
    char s[100];
    snprintf(s, sizeof s, "%s%s", what, path);
    bar(s, 150);
}

static void save(void)
{
    char path[sizeof name];
    settle();
    strcpy(path, name);
    if (!ask("Save as: ", path, sizeof path) || !path[0]) return;
    with_bmp(path, sizeof path);
    clear_way();
    if (gfx_save_bmp(&pic, path) != 0) { message("Could not write ", path); return; }
    strcpy(name, path);
    paint_saved(&P);
    message("Saved ", path);
}

/* read a file over the picture; the picture before it can be had back with undo */
static int load(const char *path)
{
    clear_way();
    paint_keep(&P);
    gfx_frect(&pic, 0, 0, pic.w, pic.h, P.color[1]);
    int r = gfx_load_bmp(&pic, path);
    if (r != 0) {
        gfx_blit(&pic, 0, 0, &P.undo, 0, 0, pic.w, pic.h);
        message(r == GFX_E_IO ? "Could not open " : r == GFX_E_NOMEM ? "No room in memory for " :
                wide ? "Not a 640-wide picture: " : "Not a picture this can show: ", path);
        return r;
    }
    strncpy(name, path, sizeof name - 1);
    paint_saved(&P);
    return 0;
}

static void open_file(void)
{
    char path[sizeof name];
    settle();
    strcpy(path, name);
    if (!ask("Open: ", path, sizeof path) || !path[0]) return;
    with_bmp(path, sizeof path);
    if (load(path) == 0) message("Opened ", path);
}

static void step_color(int drow, int dlum)
{
    int c = P.color[0], row = color_row(c), l = color_lum(c);
    if (wide) dlum += drow;             /* one row: all four keys go darker or lighter */
    else row = (row + drow + 9) % 9;
    l += dlum;
    if (l < 0) l = 0;
    if (l > 15) l = 15;
    P.color[0] = (uint8_t)color_at(row, l);
}

/* A key that is not text. Returns 1 to leave the program. */
static int command(int c)
{
    static const char tools[] = "blrefpt";
    const char *t;
    if (c >= 'A' && c <= 'Z') c |= 0x20;
    if (c == 0x1B) {
        if (P.state == PS_DRAG || P.state == PS_TEXT) { clear_way(); paint_cancel(&P); held = 0; return 0; }
        if (ov == OV_PANEL) { ov_close(); return 0; }
    }
    if (c == 0x1B || c == (K_CTRL | 'q')) {
        settle();
        return !P.changed || ask_yes("The picture is not saved. Leave? (Y/N)");
    }
    if (c == '\t') {
        settle();
        panel_toggle();
        return 0;
    }
    if (c == (K_CTRL | 's')) { save(); return 0; }
    if (c == (K_CTRL | 'o')) { open_file(); return 0; }
    if (c == (K_CTRL | 'n')) {
        settle();
        clear_way();
        paint_new(&P);
        name[0] = 0;
        bar("New picture", 90);
        return 0;
    }
    if (c == (K_CTRL | 'z')) {
        clear_way();
        held = 0;
        bar(paint_undo(&P) ? "Undo" : "Nothing to undo", 60);
        return 0;
    }
    if (c & K_CTRL) return 0;
    if ((t = strchr(tools, c)) != NULL && c) {
        if (P.state != PS_IDLE) { clear_way(); held = 0; }
        paint_tool(&P, (int)(t - tools));
    }
    else if (c >= '1' && c <= '4') { if (P.state == PS_TEXT) clear_way(); paint_size(&P, 1 << (c - '1')); }
    else if (c == 'x') paint_swap(&P);
    else if (c == '[') step_color(-1, 0);
    else if (c == ']') step_color(1, 0);
    else if (c == '-') step_color(0, -1);
    else if (c == '=' || c == '+') step_color(0, 1);
    else return 0;
    show_setting();
    return 0;
}

/* ---- the button and the pointer ---------------------------------------------------------- */

static void press(int which)
{
    int x = ptr.x, y = ptr.y;
    if (ov == OV_PANEL) {
        if (y >= ov_y) panel_click(x, y, which);
        else ov_close();                /* a press on the picture puts the panel away and draws nothing */
        return;
    }
    int tool = P.tool;
    clear_way();
    if (paint_press(&P, x, y, which, shift) == GFX_E_FULL) bar("The fill stopped early: fill again", 150);
    else if (tool == PT_PICK) status();
    drag_moved = 0;
}

static void button(int src, int down)
{
    int was = held;
    if (down) held |= src; else held &= ~src;
    if (!was && held) press(src == SRC_RIGHT);
    else if (was && !held && (P.state == PS_STROKE || P.state == PS_DRAG)) {
        clear_way();
        paint_release(&P, ptr.x, ptr.y, shift);
        drag_moved = 0;
    }
}

/* the pointer has moved */
static void moved(void)
{
    if (P.state == PS_STROKE) { clear_way(); paint_move(&P, ptr.x, ptr.y, shift); }
    else if (P.state == PS_DRAG) drag_moved = 1;        /* drawn once for all the moves of this pass */
}

static void nudge(int dirs, int n)      /* n pixels */
{
    int x = ptr.x, y = ptr.y;
    if (dirs & JOY_LEFT) x -= n;
    if (dirs & JOY_RIGHT) x += n;
    if (dirs & JOY_UP) y -= n;
    if (dirs & JOY_DOWN) y += n;
    int ox = ptr.x, oy = ptr.y;
    gfx_pointer_set(&ptr, x, y);
    if (ptr.x != ox || ptr.y != oy) moved();
}

/* ---- the program ------------------------------------------------------------------------- */

static int run(void)
{
    int joy_was = 0, hold_frames = 0, space = 0;
    /* Keys and the mouse are two queues, and nothing says which of a key and a click came
     * first when both are waiting: the mouse is taken first. That matters only when both
     * arrive within one pass of this loop, which is a frame unless a fill or a file kept
     * it longer. */
    for (;;) {
        gfx_pointer_show(&ptr);
        struct mouse m;
        int ev, quit = 0;
        sys_wait_vblank();
        if (ov == OV_BAR && bar_frames && --bar_frames == 0) ov_close();
        while (sys_pollchar() >= 0) ;   /* the BIOS queues characters too: keep that queue empty */

        /* The mouse: each report in turn, so a stroke follows the path the hand took and
         * begins and ends where the button changed. E_NODEV (no mouse) is not an error
         * here: one plugged in later starts by itself. */
        while (sys_mouse_next(&m) == 1) {
            if (m.dx || m.dy) {
                int x = ptr.x, y = ptr.y;
                if (P.state == PS_STROKE || P.state == PS_DRAG) gfx_pointer_hide(&ptr);    /* it is about to be drawn under */
                gfx_pointer_move(&ptr, (int)m.dx, (int)m.dy);
                if (ptr.x != x || ptr.y != y) moved();
            }
            if (m.pressed & MOUSE_LEFT) button(SRC_LEFT, 1);
            if (m.pressed & MOUSE_RIGHT) button(SRC_RIGHT, 1);
            if (m.released & MOUSE_LEFT) button(SRC_LEFT, 0);
            if (m.released & MOUSE_RIGHT) button(SRC_RIGHT, 0);
            if (m.pressed & MOUSE_MIDDLE) { settle(); panel_toggle(); }
            if (m.wheel) {
                if (P.state == PS_TEXT) clear_way();
                paint_size(&P, m.wheel < 0 ? P.size * 2 : P.size / 2);      /* away from you: bigger */
                show_setting();
            }
        }

        /* the keys */
        while (!quit && (ev = sys_key_event()) >= 0) {
            int code = ev & 0x2FF, down = !(ev & KEY_RELEASE), bit;
            if (modifier(code, down)) {
                if (P.state == PS_DRAG) drag_moved = 1;         /* Shift changes the shape in hand */
                continue;
            }
            if ((bit = arrow_bit(code)) != 0) {
                if (down && !(arrows & bit)) { nudge(bit, shift ? 8 * U : 1); hold_frames = 0; }
                if (down) arrows |= bit; else arrows &= ~bit;
                continue;
            }
            if (code == SC_SPACE && P.state != PS_TEXT && !ctrl) {
                if (down != space) { space = down; button(SRC_KEY, down); }
                continue;
            }
            if (!down) continue;
            int c = key_char(code);
            if (!c) continue;
            if (P.state == PS_TEXT && !(c & K_CTRL) && c != 0x1B && c != '\t') {
                clear_way();
                paint_type(&P, c);
            } else quit = command(c);
        }
        if (quit) return 0;

        /* the joystick, and arrow keys held down: a step at once, then after a moment a
         * steady walk that gathers speed */
        int joy = sys_joystick();
        if (joy < 0) joy = 0;
        if ((joy & JOY_FIRE) != (joy_was & JOY_FIRE)) button(SRC_JOY, (joy & JOY_FIRE) != 0);
        int fresh = joy & ~joy_was & (JOY_UP | JOY_DOWN | JOY_LEFT | JOY_RIGHT);
        if (fresh) { nudge(fresh, 1); hold_frames = 0; }
        joy_was = joy;
        int dirs = (joy | arrows) & (JOY_UP | JOY_DOWN | JOY_LEFT | JOY_RIGHT);
        if (!dirs) hold_frames = 0;
        else if (++hold_frames > 15) {
            int n = hold_frames > 100 ? 4 : hold_frames > 50 ? 2 : 1;
            if (shift && arrows) n = (hold_frames & 3) ? 0 : 8;
            if (n) nudge(dirs, n * U);
        }

        if (drag_moved && P.state == PS_DRAG) {
            clear_way();
            paint_move(&P, ptr.x, ptr.y, shift);
        }
        drag_moved = 0;
    }
}

int main(int argc, char **argv)
{
    const char *file = NULL;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-w")) wide = 1;
        else if (argv[i][0] == '-' || file) { printf("usage: paint [-w] [FILE]\n"); return 1; }
        else file = argv[i];
    }
    if (gfx_mode(wide ? VIDEO_MODE_640 : VIDEO_MODE_320) < 0) { printf("paint: cannot set the video mode\n"); return 1; }
    U = wide ? 2 : 1;
    gfx_screen(&pic, 1);
    gfx_unclip(&pic);
    gfx_screen(&view, 1);
    void *copy = malloc((size_t)pic.h * (size_t)gfx_stride(pic.w, pic.format));
    under = malloc((size_t)PANEL_H * (size_t)pic.stride);
    if (!copy || !under || gfx_pointer_init(&ptr, &view, NULL, 0, 0, 0) != 0) { printf("paint: not enough memory\n"); return 1; }
    paint_init(&P, &pic, copy);
    gfx_frect(&pic, 0, 0, pic.w, pic.h, P.color[1]);
    P.can_undo = 0;
    sys_video_set_page(1);
    while (sys_key_event() >= 0) ;      /* keys from before the program started */
    if (file) {
        char path[sizeof name];
        strncpy(path, file, sizeof path - 6);
        path[sizeof path - 6] = 0;
        with_bmp(path, sizeof path);
        if (load(path) == GFX_E_IO) {   /* no such file yet: a new picture that will be saved under the name */
            strcpy(name, path);
            message("New picture: ", path);
        }
        P.can_undo = 0;
    } else bar("Tab: tools and colors   Esc: leave", 240);
    run();
    clear_way();
    gfx_pointer_free(&ptr);
    while (sys_key_event() >= 0) ;
    while (sys_pollchar() >= 0) ;
    return 0;
}
