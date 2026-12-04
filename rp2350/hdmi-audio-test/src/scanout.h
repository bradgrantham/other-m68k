/* The lines on their way to the serialiser: a ring of prepared lines, filled by a loop
 * that runs ahead and emptied one DMA transfer at a time by the interrupt handler.
 * Portable C: no hardware in this file, so the test runs the same code on the host. */
#ifndef SCANOUT_H
#define SCANOUT_H
#include <stdint.h>
#include <stdbool.h>
#include "hdmi_line.h"

#define FB_W 320
#define FB_H 240

/* 1: a pixel is one word and the command expander sends it twice (ENC_N_SHIFTS = 2,
 * ENC_SHIFT = 0).  0: a pixel is written twice into the row, for an expander that turns
 * out not to repeat. */
#ifndef SCANOUT_EXPANDER_DOUBLES
#define SCANOUT_EXPANDER_DOUBLES 1
#endif
#define ROW_WORDS (SCANOUT_EXPANDER_DOUBLES ? FB_W : 2 * FB_W)

#define SC_RING     16          /* prepared lines; a power of two */
#define SC_INFLIGHT 3           /* lines taken by the handler that DMA may still be reading */
#define SC_ROWS     16          /* converted rows kept; a power of two */

typedef struct {
    uint32_t line;              /* which line this is, counting from the start for ever */
    uint16_t nwords;
    bool     active;
    const uint32_t *pixels;     /* the row for an active line */
    uint32_t words[HDMI_LINE_WORDS_MAX];
} sc_line_t;

typedef struct {
    hdmi_tx_t tx;
    const uint8_t *fb;                  /* FB_H rows of FB_W bytes: hue, saturation, luminance */
    uint32_t colour[256];               /* what each byte looks like: 0x00RRGGBB */

    sc_line_t ring[SC_RING];
    volatile uint32_t head;             /* lines written, in all */
    volatile uint32_t tail;             /* lines taken (or dropped) by the handler, in all */

    /* the preparing side */
    uint32_t prep_line;                 /* the next line to prepare */
    uint32_t prep_lif;                  /* the same within its frame, 0..524 */
    uint32_t prep_frame;
    uint32_t rows[SC_ROWS][2 * FB_W];
    uint32_t row_tag[SC_ROWS];          /* which frame and row is in each */

    /* the handler's side */
    volatile bool running;              /* the handler has started taking lines */
    volatile uint32_t scan_line;        /* the next line to hand to DMA */
    uint32_t scan_lif;
    bool     scan_pixels_next;          /* the next transfer is the row of the line in hand */
    const uint32_t *scan_pixels;
    uint32_t blank[2][HDMI_LINE_WORDS_MIN];     /* a blanking line, by the level of VSYNC */

    volatile uint32_t frames;           /* frames handed over */
    volatile uint32_t late;             /* lines that were not ready and went out blank */
    volatile uint32_t skipped;          /* times the preparing side jumped ahead */
} scanout_t;

void scanout_init(scanout_t *sc, const uint8_t *fb, const uint8_t (*rgb)[3], hdmi_audio_fn audio);

/* Prepares one more line, if there is room for it.  Returns false if there was not. */
bool scanout_prepare(scanout_t *sc);

/* The next DMA transfer.  Called once for each transfer as the one before it starts. */
void scanout_next(scanout_t *sc, const uint32_t **words, uint32_t *count);
#endif
