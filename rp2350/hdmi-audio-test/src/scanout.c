#include "scanout.h"
#include <string.h>

void scanout_init(scanout_t *sc, const uint8_t *fb, const uint8_t (*rgb)[3], hdmi_audio_fn audio)
{
    memset(sc, 0, sizeof *sc);
    sc->fb = fb;
    for (int i = 0; i < 256; i++)
        sc->colour[i] = ((uint32_t)rgb[i][0] << 16) | ((uint32_t)rgb[i][1] << 8) | rgb[i][2];
    for (int i = 0; i < SC_ROWS; i++)
        sc->row_tag[i] = 0xffffffffu;
    hdmi_tx_init(&sc->tx, audio);
    uint32_t w[HDMI_LINE_WORDS_MAX];
    hdmi_blank_line(0, w);
    memcpy(sc->blank[1], w, sizeof sc->blank[1]);
    hdmi_blank_line(MODE_V_FRONT, w);
    memcpy(sc->blank[0], w, sizeof sc->blank[0]);
}

/* One row of the frame store to words for the TMDS encoder.  This loop and the packet
 * encoder are where the time goes. */
static void convert_row(uint32_t *dst, const uint8_t *src, const uint32_t *colour)
{
    for (int x = 0; x < FB_W; x += 4) {
        uint32_t a = colour[src[0]], b = colour[src[1]], c = colour[src[2]], d = colour[src[3]];
        src += 4;
#if SCANOUT_EXPANDER_DOUBLES
        dst[0] = a; dst[1] = b; dst[2] = c; dst[3] = d;
        dst += 4;
#else
        dst[0] = a; dst[1] = a; dst[2] = b; dst[3] = b;
        dst[4] = c; dst[5] = c; dst[6] = d; dst[7] = d;
        dst += 8;
#endif
    }
}

bool scanout_prepare(scanout_t *sc)
{
    uint32_t head = sc->head;
    if (head - sc->tail >= SC_RING - SC_INFLIGHT)
        return false;

    /* If the handler has caught up, a line prepared now would be thrown away as late.
     * Jump ahead of it instead; the sound loses the lines jumped. */
    uint32_t scan = sc->scan_line;
    if (sc->running && (int32_t)(sc->prep_line - (scan + 2)) < 0) {
        uint32_t to = scan + 4;
        sc->prep_frame += (sc->prep_lif + (to - sc->prep_line)) / MODE_V_TOTAL;
        sc->prep_lif = (sc->prep_lif + (to - sc->prep_line)) % MODE_V_TOTAL;
        sc->prep_line = to;
        sc->skipped++;
    }

    sc_line_t *e = &sc->ring[head & (SC_RING - 1)];
    e->line = sc->prep_line;
    e->nwords = (uint16_t)hdmi_tx_line(&sc->tx, sc->prep_lif, e->words, &e->active);
    if (e->active) {
        unsigned row = (sc->prep_lif - MODE_V_BLANK) / 2;
        uint32_t tag = sc->prep_frame * FB_H + row;
        uint32_t *buf = sc->rows[tag & (SC_ROWS - 1)];
        if (sc->row_tag[tag & (SC_ROWS - 1)] != tag) {
            convert_row(buf, sc->fb + row * FB_W, sc->colour);
            sc->row_tag[tag & (SC_ROWS - 1)] = tag;
        }
        e->pixels = buf;
    }
    sc->head = head + 1;            /* the handler may take it from here on */

    sc->prep_line++;
    if (++sc->prep_lif == MODE_V_TOTAL) {
        sc->prep_lif = 0;
        sc->prep_frame++;
    }
    return true;
}

void scanout_next(scanout_t *sc, const uint32_t **words, uint32_t *count)
{
    sc->running = true;
    if (sc->scan_pixels_next) {
        sc->scan_pixels_next = false;
        *words = sc->scan_pixels;
        *count = ROW_WORDS;
    } else {
        uint32_t tail = sc->tail, head = sc->head, want = sc->scan_line;
        const sc_line_t *e = 0;
        while (tail != head) {
            const sc_line_t *c = &sc->ring[tail & (SC_RING - 1)];
            if ((int32_t)(c->line - want) > 0)
                break;                      /* for later: leave it */
            tail++;
            if (c->line == want) {
                e = c;
                break;
            }                               /* else it is late: drop it */
        }
        sc->tail = tail;
        if (e) {
            *words = e->words;
            *count = e->nwords;
            if (e->active) {
                sc->scan_pixels_next = true;
                sc->scan_pixels = e->pixels;
                return;                     /* the line is not over until its row has gone */
            }
        } else {
            unsigned v = (sc->scan_lif >= MODE_V_FRONT && sc->scan_lif < MODE_V_FRONT + MODE_V_SYNC) ? 0 : 1;
            *words = sc->blank[v];
            *count = HDMI_LINE_WORDS_MIN;
            sc->late++;
        }
    }
    sc->scan_line++;
    if (++sc->scan_lif == MODE_V_TOTAL) {
        sc->scan_lif = 0;
        sc->frames++;
    }
}
