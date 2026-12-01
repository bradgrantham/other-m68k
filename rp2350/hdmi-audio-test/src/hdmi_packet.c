#include "hdmi_packet.h"
#include <string.h>

/* TERC4: four bits to ten (HDMI 1.3a, 5.4.3). */
static const uint16_t terc4[16] = {
    0x29c, 0x263, 0x2e4, 0x2e2, 0x171, 0x11e, 0x18e, 0x13c,
    0x2cc, 0x139, 0x19c, 0x2c6, 0x28e, 0x271, 0x163, 0x2c3,
};
#define DATA_GUARD 0x133u            /* the data island guard band on lanes 1 and 2 */

static uint8_t  bch[256];            /* the parity register after one more byte */
static uint32_t spread[256];         /* bit b of the index at bit 4b */
static uint32_t terc4_l1[16], terc4_l2[16];

void hdmi_packet_init(void)
{
    /* The parity generator of HDMI 1.3a figure 5-5: polynomial 1 + x^6 + x^7 + x^8, data
     * bits in from the least significant bit of each byte. */
    for (unsigned i = 0; i < 256; i++) {
        unsigned v = i;
        for (int b = 0; b < 8; b++)
            v = (v >> 1) ^ ((v & 1) ? 0x83u : 0);
        bch[i] = (uint8_t)v;
        uint32_t s = 0;
        for (int b = 0; b < 8; b++)
            if (i & (1u << b))
                s |= 1u << (4 * b);
        spread[i] = s;
    }
    for (unsigned i = 0; i < 16; i++) {
        terc4_l1[i] = (uint32_t)terc4[i] << 10;
        terc4_l2[i] = (uint32_t)terc4[i] << 20;
    }
}

static uint8_t parity_of(const uint8_t *p, unsigned n)
{
    uint8_t v = 0;
    while (n--)
        v = bch[*p++ ^ v];
    return v;
}

static void finish(hdmi_packet_t *p)
{
    p->header[3] = parity_of(p->header, 3);
    for (int i = 0; i < 4; i++)
        p->sub[i][7] = parity_of(p->sub[i], 7);
}

void hdmi_packet_null(hdmi_packet_t *p)
{
    memset(p, 0, sizeof *p);
    finish(p);
}

/* Audio Clock Regeneration (5.3.3): the sink makes 128 x the sample rate as the pixel clock
 * x N / CTS.  The same seven bytes in all four subpackets. */
void hdmi_packet_acr(hdmi_packet_t *p, uint32_t n, uint32_t cts)
{
    memset(p, 0, sizeof *p);
    p->header[0] = 0x01;
    for (int i = 0; i < 4; i++) {
        uint8_t *d = p->sub[i];
        d[1] = (cts >> 16) & 0x0f;
        d[2] = (uint8_t)(cts >> 8);
        d[3] = (uint8_t)cts;
        d[4] = (n >> 16) & 0x0f;
        d[5] = (uint8_t)(n >> 8);
        d[6] = (uint8_t)n;
    }
    finish(p);
}

/* An InfoFrame's bytes PB0.. run on through the subpackets, seven to each; PB0 is the
 * checksum that makes the sum of the header and the payload zero. */
static void infoframe_finish(hdmi_packet_t *p)
{
    unsigned sum = p->header[0] + p->header[1] + p->header[2];
    unsigned len = p->header[2];
    for (unsigned i = 1; i <= len; i++)
        sum += p->sub[i / 7][i % 7];
    p->sub[0][0] = (uint8_t)(0u - sum);
    finish(p);
}

/* AVI InfoFrame, version 2 (CEA-861-D, 6.4): RGB, 4:3, the picture fills the frame, the
 * display should not overscan it, full-range levels, and the video code. */
void hdmi_packet_avi(hdmi_packet_t *p, unsigned vic)
{
    memset(p, 0, sizeof *p);
    p->header[0] = 0x82;
    p->header[1] = 0x02;
    p->header[2] = 13;
    p->sub[0][1] = 0x12;        /* Y = RGB, A = 1 (R is valid), S = underscanned */
    p->sub[0][2] = 0x18;        /* M = 4:3, R = same as the picture */
    p->sub[0][3] = 0x08;        /* Q = full range */
    p->sub[0][4] = (uint8_t)vic;
    infoframe_finish(p);
}

/* Audio InfoFrame (CEA-861-D, 6.6): two channels, front left and right.  With
 * HDMI_AIF_STREAM_HEADER (the default) the coding type, sample size and sample rate are 0,
 * "refer to the stream header", which is what HDMI 1.3a 8.2.2 asks for; without it they
 * say PCM, 16 bits, 48 kHz, as the two encoders named in hdmi_packet.h do. */
#ifndef HDMI_AIF_STREAM_HEADER
#define HDMI_AIF_STREAM_HEADER 1
#endif
void hdmi_packet_audio_infoframe(hdmi_packet_t *p)
{
    memset(p, 0, sizeof *p);
    p->header[0] = 0x84;
    p->header[1] = 0x01;
    p->header[2] = 10;
#if HDMI_AIF_STREAM_HEADER
    p->sub[0][1] = 0x01;                    /* CC = 2 channels */
#else
    p->sub[0][1] = 0x11;                    /* CT = PCM, CC = 2 channels */
    p->sub[0][2] = (3 << 2) | 1;            /* SF = 48 kHz, SS = 16 bits */
#endif
    infoframe_finish(p);
}

/* Audio Sample Packet (5.3.4), layout 0: a subpacket is one IEC 60958 frame, 24 bits left,
 * 24 bits right (ours are 16, in the top of the 24), then for each side the validity,
 * user, channel status and parity bits.  Channel status, as both encoders named above
 * send it: byte 0 = 0x04 (copy permitted), byte 3 = 0x02 (48 kHz), the rest 0. */
unsigned hdmi_packet_audio(hdmi_packet_t *p, const int16_t (*lr)[2], unsigned n, unsigned frame)
{
    memset(p, 0, sizeof *p);
    if (n > 4)
        n = 4;
    unsigned start = 0;
    for (unsigned i = 0; i < n; i++) {
        uint8_t *d = p->sub[i];
        uint16_t l = (uint16_t)lr[i][0], r = (uint16_t)lr[i][1];
        unsigned c = (frame == 2) || (frame == 25);     /* bit 2 of byte 0, bit 1 of byte 3 */
        if (frame == 0)
            start |= 1u << i;
        d[1] = (uint8_t)l;
        d[2] = (uint8_t)(l >> 8);
        d[4] = (uint8_t)r;
        d[5] = (uint8_t)(r >> 8);
        unsigned pl = (unsigned)__builtin_parity(l) ^ c;
        unsigned pr = (unsigned)__builtin_parity(r) ^ c;
        d[6] = (uint8_t)((c << 2) | (pl << 3) | (c << 6) | (pr << 7));
        if (++frame == 192)
            frame = 0;
    }
    p->header[0] = 0x02;
    p->header[1] = (uint8_t)((1u << n) - 1);            /* which subpackets hold a sample */
    p->header[2] = (uint8_t)(start << 4);               /* which one starts a status block */
    finish(p);
    return frame;
}

uint32_t hdmi_ctrl_word(unsigned hv, uint32_t lane1, uint32_t lane2)
{
    static const uint16_t ctrl[4] = { TMDS_CTRL_00, TMDS_CTRL_01, TMDS_CTRL_10, TMDS_CTRL_11 };
    return ctrl[hv & 3] | (lane1 << 10) | (lane2 << 20);
}

/* Lane 0 carries, for each of the 32 characters, the two sync levels, one header bit, and a
 * bit that is 0 only in the first character of the island's first packet.  Lanes 1 and 2
 * carry two bits of each of the four subpackets: character k has bit 2k of each on lane 1
 * and bit 2k+1 on lane 2 (5.2.3.4). */
void hdmi_island_encode(uint32_t out[HDMI_ISLAND_WORDS], const hdmi_packet_t *p, unsigned hv)
{
    hv &= 3;
    uint32_t guard = terc4[0xc | hv] | (DATA_GUARD << 10) | (DATA_GUARD << 20);
    uint32_t hdr = (uint32_t)p->header[0] | ((uint32_t)p->header[1] << 8) |
                   ((uint32_t)p->header[2] << 16) | ((uint32_t)p->header[3] << 24);
    uint32_t *o = out;
    *o++ = guard;
    *o++ = guard;
    unsigned first = hv;                    /* bit 3 clear in the first character only */
    unsigned rest = hv | 8;
    for (int i = 0; i < 8; i++) {
        uint32_t w = spread[p->sub[0][i]] | (spread[p->sub[1][i]] << 1) |
                     (spread[p->sub[2][i]] << 2) | (spread[p->sub[3][i]] << 3);
        for (int j = 0; j < 4; j++) {
            unsigned l0 = ((hdr & 1) << 2) | (i == 0 && j == 0 ? first : rest);
            *o++ = terc4[l0] | terc4_l1[w & 15] | terc4_l2[(w >> 4) & 15];
            hdr >>= 1;
            w >>= 8;
        }
    }
    *o++ = guard;
    *o++ = guard;
}
