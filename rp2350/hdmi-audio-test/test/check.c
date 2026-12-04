/* Host test.  Runs the firmware's own line preparation and hand-over (src/scanout.c and
 * what it calls) against a model of the HSTX command expander and a model of an HDMI sink,
 * and checks what a sink would see: line and frame timing, the periods of each line and
 * the rules between them (HDMI 1.3a, 5.2), every packet's parity, the InfoFrames, the
 * clock packets, the samples in order, and every pixel against the frame store.
 *
 * The sink here is written apart from the encoder on purpose: its TERC4 table is typed
 * from the specification's binary, its parity is a polynomial division the other way
 * round, and its idea of where things are on a line comes from the rules, not from
 * src/hdmi_line.c. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "scanout.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { if (failures++ < 20) { printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

/* ---------------------------------------------------------------- a model of the expander */

typedef struct { uint8_t tmds; uint32_t w; } px_t;      /* one pixel clock: raw 30 bits, or a pixel */

static px_t *stream;
static size_t n_px, cap_px;

static void emit(int tmds, uint32_t w)
{
    if (n_px == cap_px) {
        cap_px = cap_px ? cap_px * 2 : 1 << 20;
        stream = realloc(stream, cap_px * sizeof *stream);
    }
    stream[n_px].tmds = (uint8_t)tmds;
    stream[n_px].w = w;
    n_px++;
}

static unsigned cmd, left;          /* the command in hand and the pixel clocks it still owes */
static bool want_cmd = true;

/* When each word left the FIFO, in pixel clocks, and where each DMA transfer ended: for
 * working out when the transfers finished (handover_check). */
static uint32_t *pop_time;
static size_t n_words, cap_words;
static size_t *xfer_end;
static size_t n_xfers, cap_xfers;

static void popped(void)
{
    if (n_words == cap_words) {
        cap_words = cap_words ? cap_words * 2 : 1 << 20;
        pop_time = realloc(pop_time, cap_words * sizeof *pop_time);
    }
    pop_time[n_words++] = (uint32_t)n_px;
}

static void expander(const uint32_t *w, uint32_t n)
{
    const unsigned enc_shifts = SCANOUT_EXPANDER_DOUBLES ? 2 : 1;
    while (n) {
        popped();                                       /* this word leaves the FIFO now */
        if (want_cmd) {
            cmd = *w >> 12;
            left = *w & 0xfff;
            CHECK((*w >> 16) == 0, "command word %08x has bits above 15", *w);
            w++, n--;
            if (cmd == 0xf)
                continue;
            CHECK(cmd <= 3 && left > 0, "bad command %x length %u", cmd, left);
            want_cmd = false;
        } else if (cmd == 0) {                          /* RAW: a word a pixel clock */
            emit(0, *w++), n--;
            if (--left == 0) want_cmd = true;
        } else if (cmd == 1) {                          /* RAW_REPEAT */
            while (left) emit(0, *w), left--;
            w++, n--;
            want_cmd = true;
        } else if (cmd == 2) {                          /* TMDS: a word is enc_shifts pixels */
            for (unsigned i = 0; i < enc_shifts && left; i++, left--)
                emit(1, *w);
            w++, n--;
            if (left == 0) want_cmd = true;
        } else {                                        /* TMDS_REPEAT */
            while (left) emit(1, *w), left--;
            w++, n--;
            want_cmd = true;
        }
    }
    if (n_xfers == cap_xfers) {
        cap_xfers = cap_xfers ? cap_xfers * 2 : 1 << 16;
        xfer_end = realloc(xfer_end, cap_xfers * sizeof *xfer_end);
    }
    xfer_end[n_xfers++] = n_words - 1;
}

/* The serialiser's FIFO holds eight words, and DMA keeps it full: a word goes in when the
 * word eight before it comes out, so a transfer has finished when the word eight before
 * its last has been taken.  When a transfer finishes, the other channel starts by itself
 * and the interrupt handler has until THAT one finishes to give the first its next list.
 * A list short enough to sit wholly in the FIFO finishes while the line before it is
 * still going out, 16 pixel clocks after the row of pixels before it: two thirds of a
 * microsecond, which the handler cannot meet.  (That was the "plain DVI" mode of
 * 2026-12-03, with lists of eight words: no picture on any display.  The HDMI lists were
 * eleven words or more and had 34 pixel clocks, which the handler met, narrowly.)
 * Every transfer must leave the handler at least HANDOVER_MIN pixel clocks. */
#define FIFO_DEPTH 8
#define HANDOVER_MIN 100            /* 4 microseconds: some 470 clocks of a 120 MHz core */
static void handover_check(const char *what)
{
    uint32_t prev = 0, least = 0xffffffffu;
    for (size_t i = 0; i < n_xfers; i++) {
        size_t e = xfer_end[i];
        uint32_t done = e >= FIFO_DEPTH ? pop_time[e - FIFO_DEPTH] : 0;
        if (done < prev)
            done = prev;
        if (i >= 4 && done - prev < least)
            least = done - prev;
        prev = done;
    }
    printf("%s: the handler's shortest time to hand over is %u pixel clocks\n", what, least);
    CHECK(least >= HANDOVER_MIN, "%s: a transfer finishes %u pixel clocks after the one before it", what, least);
}

/* ---------------------------------------------------------------- a model of a sink */

static const uint16_t spec_terc4[16] = {
    0b1010011100, 0b1001100011, 0b1011100100, 0b1011100010,
    0b0101110001, 0b0100011110, 0b0110001110, 0b0100111100,
    0b1011001100, 0b0100111001, 0b0110011100, 0b1011000110,
    0b1010001110, 0b1001110001, 0b0101100011, 0b1011000011,
};
static int terc4_of(unsigned sym)
{
    for (int i = 0; i < 16; i++)
        if (spec_terc4[i] == sym) return i;
    return -1;
}
static int ctrl_of(unsigned sym)
{
    switch (sym) {
    case 0b1101010100: return 0;
    case 0b0010101011: return 1;
    case 0b0101010100: return 2;
    case 0b1010101011: return 3;
    }
    return -1;
}

/* The parity as a remainder: the bits in the order they are sent are the coefficients of
 * a polynomial, highest power first; eight zeros are appended and it is divided by
 * x^8 + x^7 + x^6 + 1.  The first parity bit sent is the remainder's x^7. */
static unsigned spec_parity(const uint8_t *p, unsigned nbytes)
{
    unsigned r = 0;
    for (unsigned i = 0; i < nbytes * 8 + 8; i++) {
        unsigned bit = i < nbytes * 8 ? (p[i / 8] >> (i % 8)) & 1 : 0;
        unsigned top = (r >> 7) & 1;
        r = ((r << 1) | bit) & 0xff;
        if (top) r ^= 0xc1;                     /* x^7 + x^6 + 1 */
    }
    unsigned sent = 0;
    for (int b = 0; b < 8; b++)                 /* bit b of the byte sent is x^(7-b) */
        if (r & (0x80u >> b)) sent |= 1u << b;
    return sent;
}

static struct {
    unsigned long packets, audio_packets, samples, acr, avi, aif, null, islands, video_lines, blank_active_lines;
    unsigned long status_blocks;
    int want_mode;                  /* HDMI_MODE_..., or -1 for any, line by line */
    unsigned long dvi_lines;
    long next_sample;               /* -1: take the first as it comes */
    int gaps_allowed;
    unsigned long gaps;
    unsigned cs_pos;                /* position in the channel status block, or 999 before the first start */
    uint8_t cs[24];
} sink;

static const uint8_t *the_fb;
static const uint32_t *the_colour;

static void sink_packet(const px_t *p, unsigned line, unsigned vlevel, int first)
{
    uint8_t hdr[4] = {0}, sub[4][8];
    memset(sub, 0, sizeof sub);
    for (int k = 0; k < 32; k++) {
        int t0 = terc4_of(p[k].w & 0x3ff), t1 = terc4_of((p[k].w >> 10) & 0x3ff), t2 = terc4_of((p[k].w >> 20) & 0x3ff);
        CHECK(!p[k].tmds && t0 >= 0 && t1 >= 0 && t2 >= 0, "line %u: packet character %d is not TERC4", line, k);
        if (t0 < 0 || t1 < 0 || t2 < 0) return;
        CHECK((t0 & 1) == 0, "line %u: HSYNC is high inside the island", line);
        CHECK(((t0 >> 1) & 1) == (int)vlevel, "line %u: VSYNC in the island is not the line's", line);
        CHECK(((t0 >> 3) & 1) == !(first && k == 0), "line %u: bit 3 of lane 0 at character %d", line, k);
        hdr[k / 8] |= (uint8_t)(((t0 >> 2) & 1) << (k % 8));
        for (int s = 0; s < 4; s++) {
            sub[s][(2 * k) / 8]     |= (uint8_t)(((t1 >> s) & 1) << ((2 * k) % 8));
            sub[s][(2 * k + 1) / 8] |= (uint8_t)(((t2 >> s) & 1) << ((2 * k + 1) % 8));
        }
    }
    CHECK(spec_parity(hdr, 3) == hdr[3], "line %u: header parity %02x, expected %02x", line, hdr[3], spec_parity(hdr, 3));
    for (int s = 0; s < 4; s++)
        CHECK(spec_parity(sub[s], 7) == sub[s][7], "line %u: subpacket %d parity", line, s);
    sink.packets++;

    if (hdr[0] == 0x00) {
        sink.null++;
    } else if (hdr[0] == 0x01) {                        /* clock regeneration */
        sink.acr++;
        CHECK(hdr[1] == 0 && hdr[2] == 0, "line %u: ACR header", line);
        for (int s = 0; s < 4; s++) {
            unsigned cts = ((sub[s][1] & 15u) << 16) | (sub[s][2] << 8) | sub[s][3];
            unsigned n   = ((sub[s][4] & 15u) << 16) | (sub[s][5] << 8) | sub[s][6];
            CHECK(n == 6144 && cts == 25200 && sub[s][0] == 0, "line %u: ACR N %u CTS %u", line, n, cts);
            /* what the sink would make of it */
            CHECK((unsigned long long)HDMI_PIXEL_HZ * n == 128ull * 48000 * cts, "N and CTS do not make 48 kHz");
        }
    } else if (hdr[0] == 0x02) {                        /* audio samples */
        sink.audio_packets++;
        unsigned present = hdr[1] & 15, starts = hdr[2] >> 4;
        CHECK((hdr[1] & 0xf0) == 0 && (hdr[2] & 15) == 0, "line %u: audio header %02x %02x", line, hdr[1], hdr[2]);
        CHECK(present == 1 || present == 3 || present == 7 || present == 15, "line %u: samples present %x", line, present);
        for (int s = 0; s < 4; s++) {
            if (!(present & (1u << s))) continue;
            const uint8_t *d = sub[s];
            unsigned l = d[1] | (d[2] << 8), r = d[4] | (d[5] << 8);
            CHECK(d[0] == 0 && d[3] == 0, "line %u: low byte of a 16-bit sample is not 0", line);
            unsigned c = (d[6] >> 2) & 1;
            CHECK((d[6] & 3) == 0 && ((d[6] >> 4) & 3) == 0, "line %u: validity or user bit set", line);
            CHECK(((d[6] >> 6) & 1) == c, "line %u: the two channel status bits differ", line);
            CHECK(((__builtin_popcount(l) + c + ((d[6] >> 3) & 1)) & 1) == 0, "line %u: left parity", line);
            CHECK(((__builtin_popcount(r) + c + ((d[6] >> 7) & 1)) & 1) == 0, "line %u: right parity", line);
            /* the test's sound is a count: left n, right ~n */
            if (sink.next_sample < 0) sink.next_sample = l;
            if (l != (unsigned)(sink.next_sample & 0xffff)) {
                sink.gaps++;
                CHECK(sink.gaps_allowed, "line %u: sample %u where %ld was due", line, l, sink.next_sample & 0xffff);
                sink.next_sample = l;
            }
            CHECK(r == (~l & 0xffffu), "line %u: right sample", line);
            sink.next_sample++;
            sink.samples++;
            /* channel status, 192 frames to a block */
            if (starts & (1u << s)) {
                if (sink.cs_pos == 192) {
                    sink.status_blocks++;
                    static const uint8_t want[24] = { 0x04, 0, 0, 0x02 };
                    CHECK(memcmp(sink.cs, want, 24) == 0, "channel status block %02x %02x %02x %02x ...", sink.cs[0], sink.cs[1], sink.cs[2], sink.cs[3]);
                } else {
                    CHECK(sink.cs_pos == 999 || sink.gaps_allowed, "line %u: a status block of %u frames", line, sink.cs_pos);
                }
                sink.cs_pos = 0;
                memset(sink.cs, 0, sizeof sink.cs);
            }
            if (sink.cs_pos < 192) {
                sink.cs[sink.cs_pos / 8] |= (uint8_t)(c << (sink.cs_pos % 8));
                sink.cs_pos++;
            } else if (sink.cs_pos != 999) {
                CHECK(sink.gaps_allowed, "line %u: no block start after 192 frames", line);
            }
        }
    } else if (hdr[0] == 0x82 || hdr[0] == 0x84) {      /* InfoFrames */
        unsigned len = hdr[2], sum = hdr[0] + hdr[1] + hdr[2];
        uint8_t pb[28];
        for (unsigned i = 0; i < 28; i++) pb[i] = sub[i / 7][i % 7];
        for (unsigned i = 0; i <= len; i++) sum += pb[i];
        CHECK((sum & 0xff) == 0, "line %u: InfoFrame %02x checksum", line, hdr[0]);
        if (hdr[0] == 0x82) {
            sink.avi++;
            CHECK(hdr[1] == 2 && len == 13, "AVI version and length");
            CHECK((pb[1] >> 5) == 0, "AVI: not RGB");
            CHECK(((pb[2] >> 4) & 3) == 1, "AVI: not 4:3");
            CHECK(pb[4] == 1, "AVI: video code %u", pb[4]);
            CHECK((pb[5] & 15) == 0, "AVI: pixel repetition");
        } else {
            sink.aif++;
            CHECK(hdr[1] == 1 && len == 10, "audio InfoFrame version and length");
            CHECK((pb[1] & 7) == 1, "audio InfoFrame: channel count");
            CHECK(pb[4] == 0, "audio InfoFrame: speaker allocation");
            int stated = (pb[1] >> 4) == 1 && ((pb[2] >> 2) & 7) == 3 && (pb[2] & 3) == 1;     /* PCM, 48 kHz, 16 bits */
            int stream = (pb[1] >> 4) == 0 && pb[2] == 0;
            CHECK(stated || stream, "audio InfoFrame: coding %02x %02x", pb[1], pb[2]);
            CHECK(sink.want_mode != HDMI_MODE_STREAM || stream, "audio InfoFrame should say: see the stream");
            CHECK(sink.want_mode != HDMI_MODE_STATED || stated, "audio InfoFrame should say: PCM, 16 bits, 48 kHz");
        }
    } else {
        CHECK(0, "line %u: packet type %02x", line, hdr[0]);
    }
}

/* One line of 800 pixel clocks, by the rules. */
static void sink_line(const px_t *p, unsigned line)
{
    unsigned vlevel = !(line >= 10 && line < 12);
    int is_active = line >= 45;
    unsigned x = 0, run = 0;            /* run: control characters since the last period */
    int had_video = 0, had_hdmi = 0, had_dvi = 0;
    unsigned pre_island = 0, pre_video = 0;   /* how many of the last characters were each preamble */
    /* blanking continues from the line before: at least the 12 a control period needs */
    run = 12;
    while (x < 800) {
        unsigned l0 = p[x].w & 0x3ff, l1 = (p[x].w >> 10) & 0x3ff, l2 = (p[x].w >> 20) & 0x3ff;
        int c0 = ctrl_of(l0), c1 = ctrl_of(l1), c2 = ctrl_of(l2);
        if (!p[x].tmds && c0 >= 0 && c1 >= 0 && c2 >= 0) {
            unsigned h = c0 & 1, v = (c0 >> 1) & 1;
            CHECK(h == !(x >= 16 && x < 112), "line %u x %u: HSYNC level %u", line, x, h);
            CHECK(v == vlevel, "line %u x %u: VSYNC level %u", line, x, v);
            pre_island = (c1 == 1 && c2 == 1) ? pre_island + 1 : 0;
            pre_video  = (c1 == 1 && c2 == 0) ? pre_video + 1 : 0;
            CHECK((c1 == 0 || c1 == 1) && (c2 == 0 || c2 == 1) && !(c1 == 0 && c2 == 1), "line %u x %u: CTL %d %d", line, x, c1, c2);
            run++, x++;
        } else if (p[x].tmds && x == 160 && run >= 12 && pre_video == 0) {
            /* plain DVI: 640 pixels straight after the blanking */
            CHECK(is_active, "line %u: video in the vertical blanking", line);
            unsigned row = (line - 45) / 2;
            for (unsigned i = 0; i < 640 && x < 800; i++, x++) {
                uint32_t want = the_colour[the_fb[row * FB_W + i / 2]];
                CHECK(p[x].tmds && p[x].w == want, "line %u pixel %u: %06x, expected %06x", line, i, p[x].w, want);
            }
            had_video = had_dvi = 1;
            sink.video_lines++;
            run = 0;
        } else if (!p[x].tmds && l1 == 0x133 && l2 == 0x133) {
            /* a data island */
            had_hdmi = 1;
            CHECK(pre_island >= 8, "line %u x %u: island after %u preamble characters", line, x, pre_island);
            CHECK(run >= 12, "line %u x %u: island after a control period of %u", line, x, run);
            CHECK(x >= 16 && x < 112, "line %u x %u: island outside the sync pulse (the rules allow it; this firmware does not do it)", line, x);
            int g = terc4_of(l0);
            CHECK(g == (int)(0xc | (vlevel << 1)), "line %u: leading guard on lane 0 is %d", line, g);
            CHECK(x + 36 <= 800 && p[x + 1].w == p[x].w, "line %u: leading guard is not two characters", line);
            unsigned k = x + 2;
            int first = 1;
            while (k + 32 <= 800 && !(((p[k].w >> 10) & 0x3ff) == 0x133 && ((p[k].w >> 20) & 0x3ff) == 0x133)) {
                sink_packet(p + k, line, vlevel, first);
                first = 0;
                k += 32;
            }
            CHECK(!first, "line %u: an island with no packet", line);
            CHECK(k + 2 <= 800 && p[k].w == p[x].w && p[k + 1].w == p[x].w, "line %u: trailing guard", line);
            sink.islands++;
            x = k + 2;
            run = 0, pre_island = pre_video = 0;
        } else if (!p[x].tmds && l0 == 0x2cc && l1 == 0x133 && l2 == 0x2cc) {
            /* the video guard band, then 640 pixels */
            CHECK(pre_video >= 8, "line %u x %u: video after %u preamble characters", line, x, pre_video);
            CHECK(run >= 12, "line %u x %u: video after a control period of %u", line, x, run);
            CHECK(x == 158 && p[x + 1].w == p[x].w, "line %u: video guard at %u", line, x);
            CHECK(is_active, "line %u: video in the vertical blanking", line);
            x += 2;
            unsigned row = (line - 45) / 2;
            for (unsigned i = 0; i < 640 && x < 800; i++, x++) {
                uint32_t want = the_colour[the_fb[row * FB_W + i / 2]];
                CHECK(p[x].tmds && p[x].w == want, "line %u pixel %u: %06x, expected %06x", line, i, p[x].w, want);
            }
            CHECK(x == 800, "line %u: video ends at %u", line, x);
            had_video = had_hdmi = 1;
            sink.video_lines++;
            run = 0, pre_island = pre_video = 0;
        } else {
            CHECK(0, "line %u x %u: %s %08x fits no period", line, x, p[x].tmds ? "pixel" : "raw", p[x].w);
            x++;
        }
    }
    if (is_active && !had_video) sink.blank_active_lines++;
    sink.dvi_lines += had_dvi;
    CHECK(!(had_hdmi && had_dvi), "line %u: half HDMI and half DVI", line);
    CHECK(sink.want_mode != HDMI_MODE_DVI || !had_hdmi, "line %u: an island or a guard band in DVI", line);
    CHECK(sink.want_mode < 0 || sink.want_mode == HDMI_MODE_DVI || !had_dvi, "line %u: bare video in HDMI", line);
    CHECK(is_active || !had_video, "line %u: video in blanking", line);
}

/* ---------------------------------------------------------------- the firmware's code, driven */

static unsigned long counter;
static void count_audio(int16_t (*lr)[2], unsigned n)
{
    for (unsigned i = 0; i < n; i++, counter++) {
        lr[i][0] = (int16_t)counter;
        lr[i][1] = (int16_t)~counter;
    }
}

static uint8_t fb[FB_H * FB_W];
static uint8_t rgb[256][3];
static scanout_t sc;

/* Runs `frames` frames.  DMA is two channels that take turns: when one starts, the handler
 * is asked for the transfer after it.  `starve` is how often, in 1000 transfers, the
 * preparing loop stops for a while (up to 60 transfers, some 30 lines). */
static int start_mode = HDMI_MODE_STREAM;
static unsigned switch_every;           /* transfers between changes of mode; 0 for never */

static void run(unsigned frames, unsigned starve)
{
    const uint32_t *w[2];
    uint32_t n[2];
    n_px = 0, want_cmd = true, n_words = 0, n_xfers = 0;
    memset(&sink, 0, sizeof sink);
    sink.next_sample = -1, sink.cs_pos = 999, sink.gaps_allowed = starve != 0;
    sink.want_mode = switch_every ? -1 : start_mode;
    counter = 0;
    scanout_init(&sc, fb, (const uint8_t (*)[3])rgb, count_audio);
    sc.tx.mode = (uint8_t)start_mode;
    the_fb = fb, the_colour = sc.colour;
    unsigned transfers = 0;
    while (scanout_prepare(&sc))
        ;
    scanout_next(&sc, &w[0], &n[0]);
    scanout_next(&sc, &w[1], &n[1]);
    int ch = 0;
    while (n_px < (size_t)frames * 800 * 525) {
        /* this transfer runs; the frame store changes under it; the loop prepares what it can */
        static unsigned burst;
        if (starve && !burst && (unsigned)(rand() % 1000) < starve)
            burst = 1 + (unsigned)rand() % 60;          /* nothing gets prepared for this many transfers */
        if (burst)
            burst--;
        else
            while (scanout_prepare(&sc))
                ;
        if (!switch_every)
            fb[rand() % sizeof fb] = (uint8_t)rand();
        else if (++transfers % switch_every == 0)
            sc.tx.mode = (uint8_t)((sc.tx.mode + 1) % HDMI_MODES);      /* as the button does */
        expander(w[ch], n[ch]);
        /* it has finished: its channel gets the transfer after the one now starting */
        scanout_next(&sc, &w[ch], &n[ch]);
        ch ^= 1;
    }
}

/* The frame store changes while lines wait in the ring, so the pixel check needs the store
 * as it was when each row was converted.  For the pixel check, run with a store that does
 * not change. */
static void run_still(unsigned frames)
{
    const uint32_t *w[2];
    uint32_t n[2];
    n_px = 0, want_cmd = true, n_words = 0, n_xfers = 0;
    memset(&sink, 0, sizeof sink);
    sink.next_sample = -1, sink.cs_pos = 999;
    sink.want_mode = HDMI_MODE_STREAM;
    counter = 0;
    scanout_init(&sc, fb, (const uint8_t (*)[3])rgb, count_audio);
    CHECK(sc.tx.mode == HDMI_MODE_STREAM, "the mode at the start");
    the_fb = fb, the_colour = sc.colour;
    while (scanout_prepare(&sc))
        ;
    scanout_next(&sc, &w[0], &n[0]);
    scanout_next(&sc, &w[1], &n[1]);
    int ch = 0;
    while (n_px < (size_t)frames * 800 * 525) {
        while (scanout_prepare(&sc))
            ;
        expander(w[ch], n[ch]);
        scanout_next(&sc, &w[ch], &n[ch]);
        ch ^= 1;
    }
}

static void sink_all(unsigned frames)
{
    for (unsigned f = 0; f < frames; f++)
        for (unsigned l = 0; l < 525; l++)
            sink_line(stream + ((size_t)f * 525 + l) * 800, l);
}

int main(void)
{
    /* the parity table against the first and last rows of the table both published
     * encoders carry */
    {
        static const uint8_t first[8] = { 0x00, 0xd9, 0xb5, 0x6c, 0x6d, 0xb4, 0xd8, 0x01 };
        static const uint8_t last[8]  = { 0x49, 0x90, 0xfc, 0x25, 0x24, 0xfd, 0x91, 0x48 };
        hdmi_packet_init();
        for (unsigned i = 0; i < 8; i++) {
            uint8_t b = (uint8_t)i, e = (uint8_t)(248 + i);
            CHECK(spec_parity(&b, 1) == first[i], "parity of byte %u", i);
            CHECK(spec_parity(&e, 1) == last[i], "parity of byte %u", 248 + i);
        }
    }

    srand(1);
    for (unsigned i = 0; i < 256; i++)
        rgb[i][0] = (uint8_t)rand(), rgb[i][1] = (uint8_t)rand(), rgb[i][2] = (uint8_t)rand();
    for (size_t i = 0; i < sizeof fb; i++)
        fb[i] = (uint8_t)rand();

    /* 1. sixty frames, the loop always ahead, a still picture: everything is checked */
    run_still(60);
    handover_check("still");
    sink_all(60);
    printf("still: %lu islands, %lu packets (%lu audio, %lu ACR, %lu AVI, %lu audio InfoFrame), %lu samples, %lu status blocks, %lu video lines; late %u, skipped %u\n",
           sink.islands, sink.packets, sink.audio_packets, sink.acr, sink.avi, sink.aif, sink.samples, sink.status_blocks, sink.video_lines,
           (unsigned)sc.late, (unsigned)sc.skipped);
    CHECK(sink.video_lines == 60 * 480, "video lines");
    CHECK(sink.avi == 60 && sink.aif == 60, "an InfoFrame of each kind a frame");
    CHECK(sink.acr >= 999 && sink.acr <= 1001, "%lu clock packets in a second", sink.acr);
    CHECK(sink.samples >= 48000 - 8 && sink.samples <= 48000 + 8, "%lu samples in a second", sink.samples);
    CHECK(sink.status_blocks >= 248, "%lu whole channel status blocks", sink.status_blocks);
    CHECK(sink.gaps == 0 && sc.late == 0 && sc.skipped == 0, "nothing late");
    CHECK(sink.null == 0, "no null packets expected");

    /* 2. the loop starved now and then: lines go out blank and sound is lost, but what is
     * sent must still be a legal stream, and it must recover */
    {
        size_t keep = sizeof fb;
        uint8_t *still = malloc(keep);
        memcpy(still, fb, keep);
        run(30, 5);
        handover_check("starved");
        memcpy(fb, still, keep);
        free(still);
        /* pixels are not checked here (the store moved): check the structure only */
        px_t *s = stream;
        for (size_t i = 0; i < n_px; i++)
            if (s[i].tmds) s[i].w = 0;
        static uint32_t zero_colour[256];
        the_colour = zero_colour;
        sink_all(30);
        printf("starved: late %u lines, jumped ahead %u times, %lu gaps in the sound, %lu active lines sent blank, %lu video lines\n",
               (unsigned)sc.late, (unsigned)sc.skipped, sink.gaps, sink.blank_active_lines, sink.video_lines);
        CHECK(sc.late > 0 && sc.skipped > 0, "the starved run was meant to be late");
        CHECK(sink.video_lines + sink.blank_active_lines == 30 * 480, "every active line is video or blank");
        CHECK(sink.video_lines > 30 * 480 / 2, "most lines still made it");
    }

    /* 3. the other two modes, each for a few frames with a still picture; then the mode
     * changed every so often, as the button changes it, which must leave a legal stream
     * at every change */
    {
        start_mode = HDMI_MODE_STATED;
        run(6, 0);                              /* (the store moves in run(): pixels are not compared) */
        handover_check("stated");
        for (size_t i = 0; i < n_px; i++) if (stream[i].tmds) stream[i].w = 0;
        static uint32_t zero_colour[256];
        the_colour = zero_colour;
        sink_all(6);
        printf("stated: %lu audio InfoFrames, %lu samples, %lu video lines\n", sink.aif, sink.samples, sink.video_lines);
        CHECK(sink.aif == 6 && sink.video_lines == 6 * 480 && sink.gaps == 0, "the stated mode");

        start_mode = HDMI_MODE_DVI;
        run(6, 0);
        handover_check("DVI");
        for (size_t i = 0; i < n_px; i++) if (stream[i].tmds) stream[i].w = 0;
        the_colour = zero_colour;
        sink_all(6);
        printf("DVI: %lu packets, %lu video lines of which %lu bare\n", sink.packets, sink.video_lines, sink.dvi_lines);
        CHECK(sink.packets == 0 && sink.video_lines == 6 * 480 && sink.dvi_lines == 6 * 480, "the DVI mode");

        start_mode = HDMI_MODE_STREAM, switch_every = 997;
        run(40, 0);
        handover_check("switching");
        for (size_t i = 0; i < n_px; i++) if (stream[i].tmds) stream[i].w = 0;
        the_colour = zero_colour;
        sink_all(40);
        printf("switching: %lu video lines of which %lu bare, %lu samples, %lu gaps\n", sink.video_lines, sink.dvi_lines, sink.samples, sink.gaps);
        CHECK(sink.video_lines == 40 * 480, "every line is video while the mode changes");
        CHECK(sink.dvi_lines > 2000 && sink.dvi_lines < 40 * 480 - 2000, "both kinds of line were sent");
        CHECK(sink.gaps == 0, "the sound picks up where it stopped");
        switch_every = 0;
    }

    if (failures)
        printf("%d FAILED\n", failures);
    else
        printf("all checks passed\n");
    return failures != 0;
}
