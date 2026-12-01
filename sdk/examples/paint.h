/* paint.h: what the paint program's tools do to a picture (paint_core.c). No BIOS calls
 * and no screen of its own: paint.c feeds it where the pointer is and what was pressed,
 * and it draws on a surface with the graphics library. The PC tests (test/paint_test.c)
 * drive it the same way.
 *
 * Before a tool changes the picture, the whole picture is copied to a second surface.
 * That copy is the one step of undo, and it is also what a shape being dragged, or text
 * being typed, is rubbed out from before it is drawn again in its new form. */
#ifndef PAINT_H
#define PAINT_H
#include "gfx.h"

enum { PT_BRUSH, PT_LINE, PT_RECT, PT_ELLIPSE, PT_FILL, PT_PICK, PT_TEXT, PT_TOOLS };
enum { PS_IDLE, PS_STROKE, PS_DRAG, PS_TEXT };

#define PAINT_TEXT_MAX 80
#define PAINT_SIZE_MAX 8        /* the brush is 1, 2, 4 or 8 lines high */

struct paint {
    struct gfx_surface *pic;    /* the picture; its clip rectangle is the whole surface */
    struct gfx_surface  undo;   /* the picture as it was before the last change */
    uint8_t  color[2];          /* the drawing color and the background color */
    uint8_t  tool, back_tool;   /* back_tool: the one Pick returns to */
    uint8_t  size;              /* 1, 2, 4 or 8 */
    uint8_t  filled[2];         /* rectangles, ellipses: filled or outline */
    uint8_t  state;             /* PS_* */
    uint8_t  ink;               /* the color of the stroke, shape or text in hand */
    uint8_t  can_undo, changed; /* changed: since paint_saved */
    uint8_t  len;               /* letters typed */
    int16_t  ax, ay;            /* where the button went down, or where the text starts */
    int16_t  lx, ly;            /* the last place the pointer was */
    int16_t  bx, by, bw, bh;    /* what the shape or text in hand covers (bw 0: nothing) */
    char     text[PAINT_TEXT_MAX + 1];
};

/* pic is the picture, already holding what the program starts with; mem is room for the
 * copy, pic->h lines of gfx_stride(pic->w, pic->format) bytes. */
void paint_init(struct paint *p, struct gfx_surface *pic, void *mem);

/* The button went down, the pointer moved, the button came up, at a pixel of the picture.
 * which is 0 to use the drawing color and 1 the background color. constrain (Shift) makes
 * a line level or upright and an ellipse a circle that is round on the screen. A move or
 * release with no press before it does nothing.
 * paint_press returns 0, or GFX_E_FULL from a fill that could not finish. */
int  paint_press(struct paint *p, int x, int y, int which, int constrain);
void paint_move(struct paint *p, int x, int y, int constrain);
void paint_release(struct paint *p, int x, int y, int constrain);

/* A key while text is being typed: a letter, '\b' to take one back, '\r' to finish.
 * Returns 1 if the key was used (text was being typed), 0 otherwise. */
int  paint_type(struct paint *p, int c);

void paint_finish(struct paint *p);     /* end what is in hand and keep it: text typed so far, a stroke, a shape as it stands */
void paint_cancel(struct paint *p);     /* give up a shape being dragged or text being typed; a stroke is kept */

void paint_tool(struct paint *p, int tool);     /* choosing Rectangle or Ellipse again switches outline and filled */
void paint_size(struct paint *p, int size);     /* brought to 1, 2, 4 or 8 */
void paint_swap(struct paint *p);               /* the two colors change places */

void paint_new(struct paint *p);        /* the background color all over; can be undone */
void paint_keep(struct paint *p);       /* copy the picture for undo; call before changing the picture from outside (loading a file) */
int  paint_undo(struct paint *p);       /* 1, or 0 if there is nothing to take back; again puts it back */
void paint_saved(struct paint *p);      /* the picture is in a file as it stands */

#endif
