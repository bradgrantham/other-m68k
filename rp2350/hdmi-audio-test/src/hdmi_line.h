/* One line of 640 x 480 at 60 Hz, with HDMI data islands, as a list of words for the
 * RP2350's HSTX command expander.  Portable C: no hardware in this file. */
#ifndef HDMI_LINE_H
#define HDMI_LINE_H
#include <stdint.h>
#include <stdbool.h>
#include "hdmi_packet.h"

/* 640 x 480 at 59.94/60 Hz, CEA-861 video code 1: 800 x 525 in total.  A line here starts
 * with its front porch, as in Raspberry Pi's dvi_out_hstx_encoder example. */
#define MODE_H_FRONT   16
#define MODE_H_SYNC    96
#define MODE_H_BACK    48
#define MODE_H_ACTIVE  640
#define MODE_H_TOTAL   800
#define MODE_V_FRONT   10
#define MODE_V_SYNC    2
#define MODE_V_BACK    33
#define MODE_V_ACTIVE  480
#define MODE_V_TOTAL   525
#define MODE_V_BLANK   (MODE_V_FRONT + MODE_V_SYNC + MODE_V_BACK)
#define MODE_VIC       1

/* The pixel clock and the sound: 25.2 MHz and 48 kHz give whole numbers everywhere.
 * 128 x 48000 = 25.2 MHz x N / CTS with the recommended N. */
#define HDMI_PIXEL_HZ   25200000u
#define HDMI_SAMPLE_HZ  48000u
#define HDMI_ACR_N      6144u
#define HDMI_ACR_CTS    25200u

#define HSTX_CMD_RAW         (0x0u << 12)
#define HSTX_CMD_RAW_REPEAT  (0x1u << 12)
#define HSTX_CMD_TMDS        (0x2u << 12)
#define HSTX_CMD_TMDS_REPEAT (0x3u << 12)
#define HSTX_CMD_NOP         (0xfu << 12)

#define HDMI_LINE_WORDS_MAX 64

/* Every list has HDMI_TAIL_WORDS words after the command for its back porch.  The
 * serialiser's FIFO holds eight words and DMA keeps it full, so a transfer has finished
 * once the word eight before its last has been taken.  A list of eight words or fewer is
 * in the FIFO whole while the line before it is still going out, and the transfer after
 * it then finishes before the interrupt handler has had time to give this channel its
 * next list.  With eight words after the back porch's command, no list finishes until
 * that command is taken, 112 pixel clocks into its line.  The padding is NOPs at the END
 * (before the pixel command of an active line): NOPs at the start would be taken at once
 * and buy nothing.  test/check.c measures it.  The shortest list is thirteen words. */
#define HDMI_TAIL_WORDS 8
#define HDMI_LINE_WORDS_MIN (2 + 2 + 1 + HDMI_TAIL_WORDS)

/* What is sent.  It can be changed while running: a line already prepared keeps the mode
 * it was made in.
 *   HDMI_MODE_STREAM  HDMI with sound; the audio InfoFrame says "see the stream"
 *   HDMI_MODE_STATED  HDMI with sound; the audio InfoFrame says "PCM, 16 bits, 48 kHz"
 *   HDMI_MODE_DVI     plain DVI: no data islands, no preamble or guard band, no sound.
 *                     For telling a display that dislikes this HDMI from a poor connection. */
enum { HDMI_MODE_STREAM, HDMI_MODE_STATED, HDMI_MODE_DVI, HDMI_MODES };
/* The mode at the start: HDMI_AIF_STREAM_HEADER=0 on the compiler's line starts in STATED. */
#ifndef HDMI_AIF_STREAM_HEADER
#define HDMI_AIF_STREAM_HEADER 1
#endif

/* Fills lr[0..n-1] with the next n stereo samples. */
typedef void (*hdmi_audio_fn)(int16_t (*lr)[2], unsigned n);

typedef struct {
    hdmi_audio_fn audio;
    volatile uint8_t mode;          /* HDMI_MODE_...; another core may write it */
    uint32_t sample_phase;          /* samples owed, in units of 1/HDMI_PIXEL_HZ of a sample */
    uint32_t acr_phase;
    unsigned cs_frame;              /* position in the channel status block */
    uint32_t island_acr[2][HDMI_ISLAND_WORDS];      /* by the level of VSYNC */
    uint32_t island_avi[HDMI_ISLAND_WORDS];
    uint32_t island_aif[2][HDMI_ISLAND_WORDS];       /* by STREAM or STATED */
    /* counters, for whoever is watching */
    uint32_t n_audio_packets, n_samples, n_acr, n_infoframes;
} hdmi_tx_t;

void hdmi_tx_init(hdmi_tx_t *tx, hdmi_audio_fn audio);

/* Writes the words for line `line` (0..524: front porch, sync, back porch, 480 active) to
 * out and returns how many.  For an active line the last word is the command for 640
 * pixels and the pixels follow from elsewhere (*active = true); a blanking line is
 * complete.  Lines must be asked for in order: the sound is scheduled as they go by. */
unsigned hdmi_tx_line(hdmi_tx_t *tx, unsigned line, uint32_t out[HDMI_LINE_WORDS_MAX], bool *active);

/* A whole line of blanking with no island, for the sync level of that line: what is sent
 * when a prepared line is not ready in time.  Returns the count, HDMI_LINE_WORDS_MIN. */
unsigned hdmi_blank_line(unsigned line, uint32_t out[HDMI_LINE_WORDS_MAX]);
#endif
