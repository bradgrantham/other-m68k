#include "hdmi_line.h"
#include <string.h>

/* The video leading guard band (5.2.2.1) and the two preambles (5.2.1.1): CTL0 and CTL1
 * ride on lane 1, CTL2 and CTL3 on lane 2.  CTL3..0 = 0001 says video follows, 0101 says a
 * data island follows. */
#define VIDEO_GUARD   (0x2ccu | (0x133u << 10) | (0x2ccu << 20))

/* The levels of the sync wires: both are low while asserted in this mode. */
static inline unsigned v_level(unsigned line)
{
    return (line >= MODE_V_FRONT && line < MODE_V_FRONT + MODE_V_SYNC) ? 0 : 1;
}

void hdmi_tx_init(hdmi_tx_t *tx, hdmi_audio_fn audio)
{
    hdmi_packet_t p;
    memset(tx, 0, sizeof *tx);
    tx->audio = audio;
    hdmi_packet_init();
    hdmi_packet_acr(&p, HDMI_ACR_N, HDMI_ACR_CTS);
    hdmi_island_encode(tx->island_acr[0], &p, 0);       /* VSYNC low, HSYNC low */
    hdmi_island_encode(tx->island_acr[1], &p, 2);       /* VSYNC high, HSYNC low */
    /* The InfoFrames go on lines 0 and 1, which are in the front porch: VSYNC high. */
    hdmi_packet_audio_infoframe(&p, false);
    hdmi_island_encode(tx->island_aif[HDMI_MODE_STREAM], &p, 2);
    hdmi_packet_audio_infoframe(&p, true);
    hdmi_island_encode(tx->island_aif[HDMI_MODE_STATED], &p, 2);
    tx->mode = HDMI_AIF_STREAM_HEADER ? HDMI_MODE_STREAM : HDMI_MODE_STATED;
    hdmi_packet_avi(&p, MODE_VIC);
    hdmi_island_encode(tx->island_avi, &p, 2);
}

unsigned hdmi_blank_line(unsigned line, uint32_t out[HDMI_LINE_WORDS_MAX])
{
    unsigned v = v_level(line) << 1;
    uint32_t *o = out;
    *o++ = HSTX_CMD_RAW_REPEAT | MODE_H_FRONT;
    *o++ = hdmi_ctrl_word(v | 1, TMDS_CTRL_00, TMDS_CTRL_00);
    *o++ = HSTX_CMD_RAW_REPEAT | MODE_H_SYNC;
    *o++ = hdmi_ctrl_word(v | 0, TMDS_CTRL_00, TMDS_CTRL_00);
    uint32_t *back = o;
    *o++ = HSTX_CMD_RAW_REPEAT | (MODE_H_BACK + MODE_H_ACTIVE);
    *o++ = hdmi_ctrl_word(v | 1, TMDS_CTRL_00, TMDS_CTRL_00);
    while (o - back < 1 + HDMI_TAIL_WORDS)
        *o++ = HSTX_CMD_NOP;
    return (unsigned)(o - out);
}

/* The horizontal blanking, 160 pixel clocks, laid out as CircuitPython's picodvi does on
 * the same serialiser:
 *
 *    16  front porch
 *     8  data island preamble           \
 *    36  guard, one packet, guard        >  the 96 of the sync pulse
 *    52  the rest of the sync pulse     /
 *    38  back porch                     \
 *     8  video preamble                  >  the 48 of the back porch (active lines)
 *     2  video guard band               /
 *
 * A line with no packet has the sync pulse plain.  A blanking line has the back porch and
 * the 640 clocks of the active width plain. */
unsigned hdmi_tx_line(hdmi_tx_t *tx, unsigned line, uint32_t out[HDMI_LINE_WORDS_MAX], bool *active)
{
    unsigned v = v_level(line) << 1;
    uint32_t *o = out;
    const uint32_t *island = 0;
    uint32_t fresh[HDMI_ISLAND_WORDS];

    /* What this line carries.  The InfoFrames once a frame, the clock packet a thousand
     * times a second (128 x 48000 / N), and a packet of four samples whenever four are
     * owed.  One packet a line: the others wait a line, and the phases keep the count. */
    unsigned mode = tx->mode;
    if (mode < HDMI_MODE_DVI) {             /* in DVI: no packets, and nothing owed for the time */
        tx->sample_phase += HDMI_SAMPLE_HZ * MODE_H_TOTAL;
        tx->acr_phase += (128u * HDMI_SAMPLE_HZ / HDMI_ACR_N) * MODE_H_TOTAL;
        if (line == 0) {
            island = tx->island_aif[mode];
            tx->n_infoframes++;
        } else if (line == 1) {
            island = tx->island_avi;
            tx->n_infoframes++;
        } else if (tx->acr_phase >= HDMI_PIXEL_HZ) {
            tx->acr_phase -= HDMI_PIXEL_HZ;
            island = tx->island_acr[v >> 1];
            tx->n_acr++;
        } else if (tx->sample_phase >= 4 * HDMI_PIXEL_HZ) {
            int16_t lr[4][2];
            hdmi_packet_t p;
            tx->sample_phase -= 4 * HDMI_PIXEL_HZ;
            tx->audio(lr, 4);
            tx->cs_frame = hdmi_packet_audio(&p, lr, 4, tx->cs_frame);
            hdmi_island_encode(fresh, &p, v | 0);
            island = fresh;
            tx->n_audio_packets++;
            tx->n_samples += 4;
        }
    }

    *o++ = HSTX_CMD_RAW_REPEAT | MODE_H_FRONT;
    *o++ = hdmi_ctrl_word(v | 1, TMDS_CTRL_00, TMDS_CTRL_00);
    if (island) {
        *o++ = HSTX_CMD_RAW_REPEAT | 8;
        *o++ = hdmi_ctrl_word(v | 0, TMDS_CTRL_01, TMDS_CTRL_01);
        *o++ = HSTX_CMD_RAW | HDMI_ISLAND_WORDS;
        memcpy(o, island, HDMI_ISLAND_WORDS * sizeof *o);
        o += HDMI_ISLAND_WORDS;
        *o++ = HSTX_CMD_RAW_REPEAT | (MODE_H_SYNC - 8 - HDMI_ISLAND_WORDS);
        *o++ = hdmi_ctrl_word(v | 0, TMDS_CTRL_00, TMDS_CTRL_00);
    } else {
        *o++ = HSTX_CMD_RAW_REPEAT | MODE_H_SYNC;
        *o++ = hdmi_ctrl_word(v | 0, TMDS_CTRL_00, TMDS_CTRL_00);
    }
    uint32_t *back = o;                     /* the back porch's command: see HDMI_TAIL_WORDS */
    if (line < MODE_V_BLANK) {
        *active = false;
        *o++ = HSTX_CMD_RAW_REPEAT | (MODE_H_BACK + MODE_H_ACTIVE);
        *o++ = hdmi_ctrl_word(v | 1, TMDS_CTRL_00, TMDS_CTRL_00);
        while (o - back < 1 + HDMI_TAIL_WORDS)
            *o++ = HSTX_CMD_NOP;
    } else if (mode >= HDMI_MODE_DVI) {
        *active = true;
        *o++ = HSTX_CMD_RAW_REPEAT | MODE_H_BACK;
        *o++ = hdmi_ctrl_word(v | 1, TMDS_CTRL_00, TMDS_CTRL_00);
        while (o - back < HDMI_TAIL_WORDS)
            *o++ = HSTX_CMD_NOP;
        *o++ = HSTX_CMD_TMDS | MODE_H_ACTIVE;
    } else {
        *active = true;
        *o++ = HSTX_CMD_RAW_REPEAT | (MODE_H_BACK - 10);
        *o++ = hdmi_ctrl_word(v | 1, TMDS_CTRL_00, TMDS_CTRL_00);
        *o++ = HSTX_CMD_RAW_REPEAT | 8;
        *o++ = hdmi_ctrl_word(v | 1, TMDS_CTRL_01, TMDS_CTRL_00);
        *o++ = HSTX_CMD_RAW_REPEAT | 2;
        *o++ = VIDEO_GUARD;
        while (o - back < HDMI_TAIL_WORDS)
            *o++ = HSTX_CMD_NOP;
        *o++ = HSTX_CMD_TMDS | MODE_H_ACTIVE;
    }
    return (unsigned)(o - out);
}
