/* paint_test.c: the paint program's tools (examples/paint_core.c) and the library's
 * pointer (gfx_pointer.c), on the PC. Each case drives the tools as paint.c does, with
 * presses, moves and releases, and compares the picture with one drawn by calling the
 * graphics library directly. Run by `make -C sdk test`, on a color and on a wide picture. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gfx.h"
#include "syscalls.h"
#include "../examples/paint.h"

static int checks, fails;
#define CHECK(ok, ...) do { checks++; if (!(ok)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define H 240
static int W, FMT, U;                           /* U: pixels across for a brush of size 1 */
static uint8_t pic_mem[320 * H], undo_mem[320 * H], want_mem[320 * H], first_mem[320 * H];
static struct gfx_surface pic, want;
static struct paint p;

static void start(void)
{
    gfx_buffer(&pic, pic_mem, W, H, FMT);
    gfx_buffer(&want, want_mem, W, H, FMT);
    /* something under the drawing, so that a shape rubbed out has to bring it back */
    for (int y = 0; y < H; y += 16)
        for (int x = 0; x < W; x += 16 * U) {
            gfx_frect(&pic, x, y, 16 * U, 16, ((x / (16 * U)) * 3 + y / 16) & 15);
        }
    memcpy(want_mem, pic_mem, sizeof pic_mem);
    memcpy(first_mem, pic_mem, sizeof pic_mem);
    paint_init(&p, &pic, undo_mem);
}
static int same(void) { return !memcmp(pic_mem, want_mem, sizeof pic_mem); }
static int as_first(void) { return !memcmp(pic_mem, first_mem, sizeof pic_mem); }

static void drag(int x0, int y0, int x1, int y1, int which, int shift)
{
    paint_press(&p, x0, y0, which, shift);
    /* by a roundabout way, so that every earlier form of the shape has to go */
    paint_move(&p, x0 + 40, y0 + 3, shift);
    paint_move(&p, x1 + 31, y1 - 60, 0);
    paint_move(&p, x1 - 7, y1 + 44, shift);
    paint_release(&p, x1, y1, shift);
}

static void tools(void)
{
    /* the brush: a dot where the button goes down, lines after it, the point in the pen's middle */
    start();
    paint_size(&p, 4);
    p.color[0] = 9;
    paint_press(&p, 30, 30, 0, 0);
    paint_move(&p, 90, 50, 0);
    paint_move(&p, 60, 120, 0);
    paint_release(&p, 61, 121, 0);
    gfx_pen(&want, 4 * U, 4);
    gfx_dot(&want, 30 - 2 * U, 28, 9);
    gfx_line(&want, 30 - 2 * U, 28, 90 - 2 * U, 48, 9);
    gfx_line(&want, 90 - 2 * U, 48, 60 - 2 * U, 118, 9);
    gfx_line(&want, 60 - 2 * U, 118, 61 - 2 * U, 119, 9);
    CHECK(same(), "brush stroke");
    CHECK(p.changed && p.can_undo && p.state == PS_IDLE, "brush state");
    CHECK(pic.pen_w == 1 && pic.pen_h == 1, "the pen is put back");
    /* undo, and undo again */
    CHECK(paint_undo(&p) == 1 && as_first(), "undo takes the stroke back");
    CHECK(paint_undo(&p) == 1 && same(), "undo again puts it back");
    /* the other button draws in the background color */
    start();
    p.color[1] = 5;
    paint_press(&p, 100, 100, 1, 0);
    paint_release(&p, 100, 100, 0);
    gfx_pen(&want, 2 * U, 2);
    gfx_dot(&want, 100 - U, 99, 5);
    CHECK(same(), "background color dot");
    /* a move or release with no press does nothing */
    start();
    paint_move(&p, 50, 50, 0);
    paint_release(&p, 60, 60, 0);
    CHECK(as_first() && !p.changed && !p.can_undo, "no press, no mark");
    CHECK(paint_undo(&p) == 0, "nothing to undo at first");

    /* a line: only its last form is left */
    start();
    paint_tool(&p, PT_LINE);
    drag(20, 200, 300, 40, 0, 0);
    gfx_pen(&want, 2 * U, 2);
    gfx_line(&want, 20 - U, 199, 300 - U, 39, 15);
    CHECK(same(), "line");
    start();
    paint_tool(&p, PT_LINE);
    paint_size(&p, 1);
    drag(20, 200, 300, 190, 0, 1);
    gfx_pen(&want, U, 1);                       /* size 1 is one line high and as wide: two pixels of a wide picture */
    gfx_line(&want, 20 - U / 2, 200, 300 - U / 2, 200, 15);
    CHECK(same(), "line held level");
    start();
    paint_tool(&p, PT_LINE);
    paint_size(&p, 1);
    drag(100, 20, 103, 220, 0, 1);
    gfx_pen(&want, U, 1);
    gfx_line(&want, 100 - U / 2, 20, 100 - U / 2, 220, 15);
    CHECK(same(), "line held upright");
    /* a line off the edges */
    start();
    paint_tool(&p, PT_LINE);
    paint_size(&p, 8);
    drag(0, 0, W - 1, H - 1, 0, 0);
    gfx_pen(&want, 8 * U, 8);
    gfx_line(&want, -4 * U, -4, W - 1 - 4 * U, H - 1 - 4, 15);
    CHECK(same(), "line corner to corner with the widest brush");

    /* rectangles, either corner first */
    start();
    paint_tool(&p, PT_RECT);
    paint_size(&p, 4);
    drag(200, 150, 40, 30, 0, 0);
    gfx_pen(&want, 4 * U, 4);
    gfx_rect(&want, 40, 30, 161, 121, 15);
    CHECK(same(), "rectangle outline");
    start();
    paint_tool(&p, PT_RECT);
    paint_tool(&p, PT_RECT);
    CHECK(p.filled[0] == 1, "choosing the rectangle again fills it");
    p.color[0] = 3;
    drag(40, 30, 200, 150, 0, 0);
    gfx_frect(&want, 40, 30, 161, 121, 3);
    CHECK(same(), "filled rectangle");
    /* dragged through every way one rectangle can lie over the last */
    start();
    paint_tool(&p, PT_RECT);
    paint_tool(&p, PT_RECT);
    paint_press(&p, 150, 100, 0, 0);
    static const int16_t to[][2] = { { 200, 150 }, { 180, 130 }, { 260, 110 }, { 170, 220 }, { 100, 60 }, { 140, 180 },
                                     { 300, 20 }, { 150, 100 }, { 0, 0 }, { 319, 239 }, { 151, 239 }, { 10, 101 }, { 190, 90 } };
    for (unsigned i = 0; i < sizeof to / sizeof to[0]; i++) {
        paint_move(&p, to[i][0] * U, to[i][1], 0);
        memcpy(want_mem, first_mem, sizeof want_mem);
        int x0 = to[i][0] * U < 150 ? to[i][0] * U : 150, y0 = to[i][1] < 100 ? to[i][1] : 100;
        int x1 = to[i][0] * U > 150 ? to[i][0] * U : 150, y1 = to[i][1] > 100 ? to[i][1] : 100;
        gfx_frect(&want, x0, y0, x1 - x0 + 1, y1 - y0 + 1, 15);
        CHECK(same(), "filled rectangle dragged, step %u", i);
    }
    paint_cancel(&p);
    CHECK(as_first(), "and given up");

    /* ellipses from the center */
    start();
    paint_tool(&p, PT_ELLIPSE);
    drag(160, 120, 220, 90, 0, 0);
    gfx_pen(&want, 2 * U, 2);
    gfx_ellipse(&want, 160 - U, 119, 60, 30, 15);
    CHECK(same(), "ellipse outline");
    start();
    paint_tool(&p, PT_ELLIPSE);
    paint_tool(&p, PT_ELLIPSE);
    drag(160, 120, 100, 170, 1, 0);
    gfx_fellipse(&want, 160, 120, 60, 50, 0);
    CHECK(same(), "filled ellipse in the background color");
    start();
    paint_tool(&p, PT_ELLIPSE);
    paint_size(&p, 1);
    drag(160, 120, 160, 180, 0, 1);
    gfx_pen(&want, U, 1);
    gfx_circle(&want, 160 - U / 2, 120, 60, 15);
    CHECK(same(), "circle, radius from the pointer below");
    start();
    paint_tool(&p, PT_ELLIPSE);
    paint_tool(&p, PT_ELLIPSE);
    drag(160, 120, 160 + 70 * U, 121, 0, 1);
    gfx_fcircle(&want, 160, 120, 60, 15);       /* 70 pixels of 6/7 across are 60 lines */
    CHECK(same(), "filled circle, radius from the pointer beside");
    /* a shape given up leaves nothing */
    start();
    paint_tool(&p, PT_ELLIPSE);
    paint_press(&p, 160, 120, 0, 0);
    paint_move(&p, 300, 230, 1);
    paint_cancel(&p);
    CHECK(as_first() && p.state == PS_IDLE, "a shape given up");
    paint_move(&p, 10, 10, 0);
    CHECK(as_first(), "and nothing follows the pointer afterward");

    /* fill */
    start();
    paint_tool(&p, PT_FILL);
    p.color[0] = 12;
    int was = gfx_get(&pic, 40 * U, 40);
    CHECK(paint_press(&p, 40 * U, 40, 0, 0) == 0, "fill returns 0");
    paint_release(&p, 40 * U, 40, 0);
    gfx_flood(&want, 40 * U, 40, 12);
    CHECK(same() && !as_first(), "fill");
    CHECK(paint_undo(&p) && as_first(), "fill undone");
    start();
    paint_tool(&p, PT_FILL);
    p.color[0] = (uint8_t)was;
    paint_press(&p, 40 * U, 40, 0, 0);
    CHECK(as_first() && !p.changed && !p.can_undo, "filling with the color already there does nothing");

    /* pick, with either button, and back to the tool before */
    start();
    paint_tool(&p, PT_LINE);
    paint_tool(&p, PT_PICK);
    paint_press(&p, 20 * U, 20, 0, 0);
    CHECK(p.color[0] == gfx_get(&pic, 20 * U, 20) && p.tool == PT_LINE, "pick the drawing color");
    paint_release(&p, 20 * U, 20, 0);
    paint_tool(&p, PT_PICK);
    paint_press(&p, 50 * U, 70, 1, 0);
    CHECK(p.color[1] == gfx_get(&pic, 50 * U, 70) && p.tool == PT_LINE, "pick the background color");
    CHECK(as_first(), "picking draws nothing");
    paint_swap(&p);
    CHECK(p.color[0] == gfx_get(&pic, 50 * U, 70) && p.color[1] == gfx_get(&pic, 20 * U, 20), "swap");

    /* text: typed, corrected, finished */
    start();
    paint_tool(&p, PT_TEXT);
    p.color[0] = 14;
    CHECK(paint_type(&p, 'x') == 0, "a key before the click is not text");
    paint_press(&p, 30, 40, 0, 0);
    paint_release(&p, 30, 40, 0);
    CHECK(p.state == PS_TEXT && !as_first() && !p.changed, "the cursor shows, and nothing has changed yet");
    const char *keys = "Helo\blo, world\r";
    for (const char *k = keys; *k; k++) CHECK(paint_type(&p, *k) == 1, "key taken");
    gfx_text_scale(&want, 2, 2);
    gfx_text(&want, 30, 40, "Hello, world", 14, GFX_CLEAR);
    CHECK(same() && p.state == PS_IDLE && p.changed, "text");
    CHECK(pic.text_kx == 1 && pic.text_ky == 1, "the text scale is put back");
    CHECK(paint_undo(&p) && as_first(), "text undone");
    /* given up; finished by choosing another tool; size changed while typing; empty */
    start();
    paint_tool(&p, PT_TEXT);
    paint_press(&p, 30, 40, 0, 0);
    paint_type(&p, 'A');
    paint_type(&p, 'B');
    paint_cancel(&p);
    CHECK(as_first(), "text given up");
    paint_press(&p, 200 * U, 230, 0, 0);
    paint_type(&p, 'Q');
    paint_size(&p, 8);
    paint_type(&p, 'j');
    paint_tool(&p, PT_BRUSH);
    gfx_text_scale(&want, 8, 8);
    gfx_text(&want, 200 * U, 230, "Qj", 15, GFX_CLEAR);
    CHECK(same() && p.tool == PT_BRUSH, "text finished by another tool, at the size chosen last, off the edge");
    start();
    paint_tool(&p, PT_TEXT);
    paint_press(&p, 30, 40, 0, 0);
    paint_type(&p, '\r');
    CHECK(as_first() && !p.changed, "no letters, no change");
    /* a click elsewhere finishes one piece and starts the next */
    start();
    paint_tool(&p, PT_TEXT);
    paint_size(&p, 1);
    paint_press(&p, 10, 10, 0, 0);
    paint_type(&p, 'a');
    paint_press(&p, 10, 60, 0, 0);
    paint_type(&p, 'b');
    paint_finish(&p);
    gfx_text(&want, 10, 10, "a", 15, GFX_CLEAR);
    gfx_text(&want, 10, 60, "b", 15, GFX_CLEAR);
    CHECK(same(), "two pieces of text");
    /* more letters than there is room for are dropped */
    start();
    paint_tool(&p, PT_TEXT);
    paint_press(&p, 0, 0, 0, 0);
    for (int i = 0; i < 200; i++) paint_type(&p, 'm');
    CHECK(p.len == PAINT_TEXT_MAX - 1, "text length kept in bounds");
    paint_cancel(&p);
    CHECK(as_first(), "long text given up");

    /* a new picture, and back */
    start();
    p.color[1] = 6;
    paint_new(&p);
    gfx_frect(&want, 0, 0, W, H, 6);
    CHECK(same() && p.changed, "new picture");
    CHECK(paint_undo(&p) && as_first(), "new picture undone");
    paint_saved(&p);
    CHECK(!p.changed, "saved");

    /* sizes and tools out of range */
    paint_size(&p, 0);   CHECK(p.size == 1, "size 0");
    paint_size(&p, 3);   CHECK(p.size == 2, "size 3");
    paint_size(&p, 100); CHECK(p.size == 8, "size 100");
    paint_tool(&p, 99);  CHECK(p.tool < PT_TOOLS, "tool 99");
}

/* ---- the pointer ---- */

static struct mouse queue[8];
static int queued, taken, no_mouse;
int sys_mouse_next(struct mouse *m)
{
    memset(m, 0, sizeof *m);
    if (no_mouse) return E_NODEV;
    if (taken >= queued) return 0;
    *m = queue[taken++];
    return 1;
}

static void pointer(void)
{
    struct gfx_pointer ptr;
    struct gfx_pointer_event ev;
    start();
    gfx_clip(&pic, 16, 8, W - 32, H - 16);
    CHECK(gfx_pointer_init(&ptr, &pic, NULL, 0, 0, 0) == 0, "pointer init");
    CHECK(ptr.x == W / 2 && ptr.y == H / 2, "it starts in the middle");
    gfx_pointer_show(&ptr);
    CHECK(!as_first(), "shown: the picture has it");
    CHECK(gfx_get(&pic, ptr.x, ptr.y) == gfx_get(&want, ptr.x, ptr.y), "the pixel pointed at is not covered");
    gfx_pointer_show(&ptr);
    gfx_pointer_hide(&ptr);
    CHECK(as_first(), "hidden: the picture is as it was");
    gfx_pointer_hide(&ptr);
    CHECK(as_first(), "hidden twice");
    gfx_pointer_show(&ptr);
    gfx_pointer_move(&ptr, 10, -7);
    CHECK(ptr.x == W / 2 + 10 * U && ptr.y == H / 2 - 7, "a count is %d across", U);
    gfx_pointer_move(&ptr, -30000, -30000);
    CHECK(ptr.x == 16 && ptr.y == 8, "stopped at the clip's corner");
    gfx_pointer_move(&ptr, 30000, 30000);
    CHECK(ptr.x == W - 17 && ptr.y == H - 9, "and at the other");
    gfx_pointer_set(&ptr, 40, 50);
    CHECK(ptr.x == 40 && ptr.y == 50 && ptr.shown, "set");
    gfx_pointer_hide(&ptr);
    CHECK(as_first(), "nothing left behind after moving while shown");

    queued = taken = 0;
    queue[queued++] = (struct mouse){ .dx = 5, .dy = 3 };
    queue[queued++] = (struct mouse){ .buttons = MOUSE_LEFT, .pressed = MOUSE_LEFT };
    queue[queued++] = (struct mouse){ .dx = -100, .dy = 0, .buttons = MOUSE_LEFT, .wheel = -2 };
    queue[queued++] = (struct mouse){ .released = MOUSE_LEFT };
    CHECK(gfx_pointer_mouse(&ptr, &ev) == 1 && ev.x == 40 + 5 * U && ev.y == 53 && ev.dx == 5 * U && ev.dy == 3 && !ev.buttons, "a move");
    CHECK(gfx_pointer_mouse(&ptr, &ev) == 1 && ev.pressed == MOUSE_LEFT && ev.buttons == MOUSE_LEFT && ev.dx == 0, "a press");
    CHECK(gfx_pointer_mouse(&ptr, &ev) == 1 && ev.x == 16 && ev.dx == 16 - (40 + 5 * U) && ev.wheel == -2, "a move into the edge");
    CHECK(gfx_pointer_mouse(&ptr, &ev) == 1 && ev.released == MOUSE_LEFT && !ev.buttons, "a release");
    CHECK(gfx_pointer_mouse(&ptr, &ev) == 0 && ev.x == 16 && ev.y == 53 && !ev.pressed, "no more");
    no_mouse = 1;
    CHECK(gfx_pointer_mouse(&ptr, &ev) == E_NODEV && ev.x == 16, "no mouse");
    no_mouse = 0;

    /* a picture of the program's own, with its pointing pixel */
    uint8_t im[8 * 8];
    struct gfx_surface image;
    struct gfx_pointer mine;
    gfx_buffer(&image, im, 8, 8, FMT);
    gfx_clear(&image, 7);
    gfx_frect(&image, 0, 0, 3, 3, 12);
    CHECK(gfx_pointer_init(&mine, &pic, &image, 7, 1, 1) == 0, "a pointer with its own picture");
    gfx_pointer_set(&mine, 100, 100);
    gfx_pointer_show(&mine);
    CHECK(gfx_get(&pic, 99, 99) == 12 && gfx_get(&pic, 101, 101) == 12 && gfx_get(&pic, 102, 102) == gfx_get(&want, 102, 102), "drawn about its pointing pixel, see-through elsewhere");
    gfx_pointer_free(&mine);
    CHECK(as_first(), "freed: hidden");
    gfx_pointer_free(&ptr);
}

int main(void)
{
    for (int wide = 0; wide < 2; wide++) {
        FMT = wide ? GFX_WIDE : GFX_COLOR;
        W = wide ? 640 : 320;
        U = wide ? 2 : 1;
        tools();
        pointer();
    }
    printf("paint: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
