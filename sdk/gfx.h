/* gfx.h: drawing on the frame buffer and on buffers of the program's own (in build/libsys.a;
 * gfx_core.c, gfx_shape.c, gfx_blit.c, gfx_text.c, gfx_color.c, gfx_screen.c, gfx_bmp.c,
 * gfx_pointer.c).
 *
 *     struct gfx_surface s;
 *     gfx_back(&s);                              // the page that is not on show
 *     gfx_clear(&s, HSL(3, 1, 4));
 *     gfx_fcircle(&s, 160, 120, 50, HSL(7, 1, 12));
 *     gfx_text(&s, 10, 10, "Hello", HSL(0, 0, 15), GFX_CLEAR);
 *     gfx_flip();                                // show it at the next frame
 *
 * A SURFACE is a block of memory that holds a picture, with a clip rectangle: nothing is
 * ever written outside the clip, so a shape may hang off any edge. It is one of the two
 * pages (gfx_screen, gfx_back) or memory of the program's (gfx_buffer). It has one of the
 * two formats the display has (docs/programmers-guide.md, "The two video modes"):
 *
 *   GFX_COLOR  a byte a pixel: hue, saturation, luminance (HSL() in hw.h). 320 a line.
 *   GFX_WIDE   a byte is two pixels of 16 grays, the left one in the high half. 640 a line.
 *
 * Every call works on both. A color is the pixel's value: a byte on a color surface, 0..15
 * on a wide one (higher bits are ignored). Coordinates are pixels of the surface, x to the
 * right and y down from the top left corner, and may be anything an int16_t holds.
 *
 * THE PEN. gfx_dot, gfx_line and the outlines (gfx_rect, gfx_circle, gfx_ellipse, gfx_poly)
 * stamp a rectangle, the pen, at each of their points; it reaches right and down from the
 * point. It starts 1 x 1. The library draws what it is told: on a television a colored
 * mark one pixel wide has the right brightness and no hue of its own, because a pixel
 * lasts half a cycle of the color signal (programmer's guide, "Thin colored lines"). A pen
 * two wide is the least that shows a hue.
 *
 * THE SHAPE OF A PIXEL. Pixels are not square: a color pixel is about 6/7 as wide as it is
 * high and a wide one 3/7 (gfx_aspect). gfx_circle and gfx_fcircle allow for that and are
 * round on the screen; their radius is in lines. Everything else is in pixels as given.
 *
 * Nothing here is safe to call from an interrupt handler. */
#ifndef GFX_H
#define GFX_H
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GFX_COLOR 0             /* formats */
#define GFX_WIDE  1

#define GFX_CLEAR (-1)          /* as a text background or a blit key: leave what is there */

#define GFX_FONT_6X10 0         /* the 53-column console's letters */
#define GFX_FONT_8X10 1         /* the 80-column console's letters */

#define GFX_PEN_MAX 16
#define GFX_POLY_MAX 32         /* corners of a filled polygon */

#define GFX_E_INVAL (-1)        /* an argument the call cannot use */
#define GFX_E_FULL  (-2)        /* gfx_flood: the area was too tangled, part of it is filled */
#define GFX_E_NOMEM (-3)
#define GFX_E_IO    (-4)        /* the file could not be opened, read or written */

struct gfx_surface {
    uint8_t *pix;               /* the byte of the top left pixel */
    int16_t  w, h;              /* size in pixels */
    int16_t  stride;            /* bytes from one line to the next */
    uint8_t  format;            /* GFX_COLOR or GFX_WIDE */
    uint8_t  pen_w, pen_h;
    uint8_t  font, text_kx, text_ky;
    int16_t  cx0, cy0, cx1, cy1;    /* the clip rectangle: cx0 <= x < cx1, cy0 <= y < cy1 */
};

struct gfx_point { int16_t x, y; };

/* ---- surfaces (gfx_core.c, gfx_screen.c) ---- */

/* A surface on memory of the program's: h lines of gfx_stride(w, format) bytes. Pen 1 x 1,
 * the font the format's console uses, the clip the whole surface. */
void gfx_buffer(struct gfx_surface *s, void *mem, int w, int h, int format);
int  gfx_stride(int w, int format);            /* bytes a line of w pixels takes */

/* A page (0 or 1) in the video mode in use, clipped to the part of the page the display
 * shows (video_safe_pixels in video.h). 0, or GFX_E_INVAL for another page. */
int  gfx_screen(struct gfx_surface *s, int page);
int  gfx_back(struct gfx_surface *s);          /* the page that is not on show; returns its number */

/* Narrow or widen the clip rectangle (it is kept inside the surface); gfx_unclip makes it
 * the whole surface, margins included. */
void gfx_clip(struct gfx_surface *s, int x, int y, int w, int h);
void gfx_unclip(struct gfx_surface *s);

/* The pen, 1..GFX_PEN_MAX each way (out of range is brought in). */
void gfx_pen(struct gfx_surface *s, int w, int h);

/* The shape of the surface's pixels: width / height = *num / *den (6/7 or 3/7). */
void gfx_aspect(const struct gfx_surface *s, int *num, int *den);

/* ---- the display (gfx_screen.c) ---- */

/* Set the video mode (VIDEO_MODE_320 or VIDEO_MODE_640 in syscalls.h; sys_video_mode) and
 * return the one that was on, or a negative error. The pages are not converted: clear or
 * redraw. Surfaces made by gfx_screen before the change are stale; make them again. The
 * BIOS puts the monitor's mode back when the program ends. */
int  gfx_mode(int mode);

int  gfx_flip(void);            /* show the other page at the next frame and wait for it; returns the page now on show */
void gfx_wait_frame(void);      /* wait for the next frame */
void gfx_done(void);            /* show the page that was on show when the library was first used */

/* The format of the picture on a page: what sys_video_page_mode says, so for page 1 the
 * mode that was on when a program last showed it. GFX_COLOR from a BIOS without the call. */
int  gfx_page_format(int page);

/* ---- color (gfx_color.c) ---- */

int  gfx_rgb(int r, int g, int b);              /* the color byte nearest to a red, green and blue (0..255); searches the palette */
void gfx_to_rgb(int c, uint8_t rgb[3]);         /* what a color byte shows (generated/palette.h, a model) */
int  gfx_gray(int c);                           /* the gray (0..15) of a color byte: its luminance */

/* ---- exact pixels: no pen (gfx_core.c) ---- */

void gfx_clear(struct gfx_surface *s, int c);   /* fill the clip rectangle */
void gfx_pixel(struct gfx_surface *s, int x, int y, int c);
int  gfx_get(const struct gfx_surface *s, int x, int y);    /* the pixel, or -1 outside the surface (the clip is not consulted) */
void gfx_hline(struct gfx_surface *s, int x, int y, int n, int c);   /* n pixels to the right of (x, y) */
void gfx_vline(struct gfx_surface *s, int x, int y, int n, int c);   /* n pixels down from (x, y) */
void gfx_frect(struct gfx_surface *s, int x, int y, int w, int h, int c);

/* ---- drawn with the pen (gfx_core.c, gfx_shape.c) ---- */

void gfx_dot(struct gfx_surface *s, int x, int y, int c);
void gfx_line(struct gfx_surface *s, int x0, int y0, int x1, int y1, int c);
/* The sides are drawn inward from the rectangle's edge, so the outline lies on the border
 * of what gfx_frect fills with the same numbers. */
void gfx_rect(struct gfx_surface *s, int x, int y, int w, int h, int c);
void gfx_circle(struct gfx_surface *s, int x, int y, int r, int c);            /* round on the screen; r in lines */
void gfx_ellipse(struct gfx_surface *s, int x, int y, int rx, int ry, int c);  /* radii in pixels, as given */
void gfx_poly(struct gfx_surface *s, const struct gfx_point *p, int n, int c); /* closed: the last corner joins the first */

/* ---- filled (gfx_shape.c) ---- */

void gfx_fcircle(struct gfx_surface *s, int x, int y, int r, int c);
void gfx_fellipse(struct gfx_surface *s, int x, int y, int rx, int ry, int c);
/* Any polygon of 3..GFX_POLY_MAX corners, filled by the even-odd rule: where it crosses
 * itself the doubly covered part is left. A line y is filled where it lies in
 * top <= y < bottom of an edge, so shapes that share an edge do not overlap; draw gfx_poly
 * over it for a crisp border. GFX_E_INVAL for a corner count out of range. */
int  gfx_fpoly(struct gfx_surface *s, const struct gfx_point *p, int n, int c);
void gfx_ftri(struct gfx_surface *s, int x0, int y0, int x1, int y1, int x2, int y2, int c);   /* the same pixels as gfx_fpoly of three corners, faster */
/* Fill the area of one color that holds (x, y) and is joined to it left, right, up or
 * down, inside the clip rectangle. 0, or GFX_E_FULL if the area had more unfinished
 * branches at once than the fixed list holds (what was reached is filled; fill again from
 * a point in what is left). */
int  gfx_flood(struct gfx_surface *s, int x, int y, int c);

/* ---- copying (gfx_blit.c) ---- */

/* Copy w x h pixels from (sx, sy) of src to (dx, dy) of dst. The part outside src or
 * outside dst's clip is not copied. The two may be the same surface and may overlap. With
 * key >= 0 (gfx_blit_key) pixels of src that hold that color are not copied. 0, or
 * GFX_E_INVAL if the formats differ. On a wide surface a copy between an odd and an even
 * x goes a pixel at a time and is several times slower than one that keeps to even or to
 * odd. */
int  gfx_blit(struct gfx_surface *dst, int dx, int dy, const struct gfx_surface *src, int sx, int sy, int w, int h);
int  gfx_blit_key(struct gfx_surface *dst, int dx, int dy, const struct gfx_surface *src, int sx, int sy, int w, int h, int key);

/* A sprite: a picture with a see-through color that remembers what it was drawn over, on
 * each of two surfaces (the two pages). Draw the frame's sprites in one order and erase
 * them in the opposite order before drawing the next frame on that page. */
struct gfx_sprite {
    const struct gfx_surface *image;
    int      key;
    struct gfx_sprite_save {
        uint8_t *mem;           /* room for the bytes under the sprite */
        uint8_t *at;            /* where they came from (NULL: nothing saved) */
        int16_t  bytes, lines, stride;
    } save[2];
};
/* image is all of a buffer surface; key its see-through color or GFX_CLEAR for none.
 * Takes memory with malloc: 0 or GFX_E_NOMEM. */
int  gfx_sprite_init(struct gfx_sprite *sp, const struct gfx_surface *image, int key);
void gfx_sprite_free(struct gfx_sprite *sp);
/* which is 0 or 1: the surface's slot (a page's number). Saves what is under the sprite
 * within s's clip, then draws it. */
void gfx_sprite_draw(struct gfx_sprite *sp, int which, struct gfx_surface *s, int x, int y);
void gfx_sprite_erase(struct gfx_sprite *sp, int which);    /* put back what gfx_sprite_draw saved; nothing if nothing is saved */

/* ---- a pointer (gfx_pointer.c) ---- */

/* A pointer for the mouse: a position kept inside the clip rectangle of a surface, and a
 * picture drawn there as a sprite. The BIOS queues what the mouse reports and keeps no
 * position of its own (programmer's guide, "The mouse").
 *
 *     struct gfx_surface scr;
 *     struct gfx_pointer ptr;
 *     struct gfx_pointer_event ev;
 *     gfx_screen(&scr, 0);
 *     gfx_pointer_init(&ptr, &scr, NULL, 0, 0, 0);
 *     gfx_pointer_show(&ptr);
 *     for (;;) {
 *         gfx_wait_frame();
 *         while (gfx_pointer_mouse(&ptr, &ev) == 1)
 *             if (ev.pressed & MOUSE_LEFT) ...        // at ev.x, ev.y
 *     }
 *
 * The pointer is part of the surface's picture while it is shown. Hide it before drawing
 * where it is, before reading pixels back and before saving the picture, and show it
 * again afterward; moving it does both. Do not move the struct after gfx_pointer_init. */
#define GFX_POINTER_BYTES 170
struct gfx_pointer {
    struct gfx_surface *s;
    struct gfx_sprite   sp;
    struct gfx_surface  image;
    int16_t  x, y;              /* the pixel pointed at */
    int16_t  hot_x, hot_y;      /* that pixel's place in the image */
    uint8_t  shown;
    uint8_t  step_x;            /* pixels across for one count of the mouse: 2 on a wide surface */
    uint8_t  own[GFX_POINTER_BYTES];    /* the library's cross-hair */
};

/* What one report of the mouse did. Buttons are MOUSE_LEFT, MOUSE_RIGHT and MOUSE_MIDDLE of
 * syscalls.h. */
struct gfx_pointer_event {
    int16_t x, y;               /* where the pointer is after it */
    int16_t dx, dy;             /* pixels it moved, after the edges stopped it */
    int16_t wheel;              /* notches, toward the user positive */
    uint8_t buttons;            /* held down after it */
    uint8_t pressed, released;  /* that it changed */
};

/* A pointer on s, in the middle of its clip rectangle and not yet shown. image is its
 * picture (all of a buffer surface of s's format; it is not copied, so keep it), key the
 * picture's see-through color, and (hot_x, hot_y) the pixel of it that points. With image
 * NULL the pointer is the library's cross-hair and the last three are not used. Takes
 * memory with malloc: 0 or GFX_E_NOMEM. */
int  gfx_pointer_init(struct gfx_pointer *p, struct gfx_surface *s, const struct gfx_surface *image, int key,
                      int hot_x, int hot_y);
void gfx_pointer_free(struct gfx_pointer *p);       /* hides it too */
void gfx_pointer_show(struct gfx_pointer *p);       /* draw it, keeping what is under it */
void gfx_pointer_hide(struct gfx_pointer *p);       /* put back what was under it */
/* Put the pointer at a pixel, or move it by counts of the mouse: a count is one pixel,
 * and two across on a wide surface, so that the same movement of the hand covers the
 * same part of the screen in both modes. The position is kept inside the clip rectangle
 * that s has at the time. A shown pointer is redrawn in its new place. */
void gfx_pointer_set(struct gfx_pointer *p, int x, int y);
void gfx_pointer_move(struct gfx_pointer *p, int dx, int dy);
/* Take the oldest report waiting in the BIOS's queue (sys_mouse_next), move the pointer by
 * it and say what it did. 1 with a report; 0 when none is waiting; E_NODEV (syscalls.h)
 * while no mouse answers, which a program may ignore and go on asking, since a mouse
 * plugged in later starts by itself. Call it until it does not return 1 and act on each
 * report in turn, so that a stroke follows the path the mouse took. */
int  gfx_pointer_mouse(struct gfx_pointer *p, struct gfx_pointer_event *ev);

/* ---- text (gfx_text.c) ---- */

/* Draw a string with its top left corner at (x, y), in color fg on bg, or with
 * bg = GFX_CLEAR over what is there. Letters are 6 x 10 or 8 x 10 times the scale. A
 * newline goes to x on the next line of text. Returns the x after the last letter. */
int  gfx_text(struct gfx_surface *s, int x, int y, const char *str, int fg, int bg);
void gfx_text_font(struct gfx_surface *s, int font);          /* GFX_FONT_6X10 or GFX_FONT_8X10 */
void gfx_text_scale(struct gfx_surface *s, int kx, int ky);   /* whole numbers 1..8 across and down */
int  gfx_text_width(const struct gfx_surface *s, const char *str);   /* pixels the longest line of str takes */
int  gfx_text_height(const struct gfx_surface *s);                   /* pixels a line of text takes */

/* ---- pictures in files (gfx_bmp.c) ---- */

/* Write all of a surface as a BMP file. A color surface is 8 bits a pixel with the color
 * table of generated/palette.h, so a PC shows the colors of the model; a wide one is 4
 * bits a pixel in 16 grays. Either comes back byte for byte with gfx_load_bmp. The file
 * records the shape of the pixels (as its resolution), which few programs on a PC heed: a
 * wide picture looks stretched sideways there. 0 or GFX_E_IO. */
int  gfx_save_bmp(const struct gfx_surface *s, const char *path);

/* Read a BMP file into a surface, inside its clip rectangle.
 *  - A file gfx_save_bmp wrote from a surface of the same format is copied exactly, its
 *    top left corner at the clip's.
 *  - Any other BMP that bmp.h reads goes onto a color surface scaled to fit the clip
 *    rectangle, centered, in the nearest colors with dithering (bmp_show); what the
 *    picture does not cover is left as it was.
 *  - A wide surface takes only its own kind of file: GFX_E_INVAL otherwise.
 * 0, GFX_E_IO, GFX_E_INVAL (also: not a BMP this reads) or GFX_E_NOMEM. */
int  gfx_load_bmp(struct gfx_surface *s, const char *path);

#ifdef __cplusplus
}
#endif

#endif
