/* HDMI data island packets: the 36 characters of an island (guard band, one 32-character
 * packet, guard band) as 30-bit words for the RP2350's HSTX, one word a pixel clock:
 * lane 0 in bits 9..0, lane 1 in bits 19..10, lane 2 in bits 29..20.
 *
 * Written from the HDMI 1.3a specification's section 5 (TERC4, the BCH parity, the packet
 * layouts) and CEA-861 (the InfoFrames).  Two published encoders were read to check it:
 * Shuichi Takano's (pico_lib, as carried in hsdaoh-rp2350) and pico_hdmi (as carried in
 * CircuitPython's picodvi).  test/check.c decodes what this makes with code that shares
 * nothing with it.  Portable C: no hardware in this file. */
#ifndef HDMI_PACKET_H
#define HDMI_PACKET_H
#include <stdint.h>
#include <stdbool.h>

typedef struct {
    uint8_t header[4];      /* HB0..HB2 and their parity */
    uint8_t sub[4][8];      /* four subpackets: seven bytes and their parity */
} hdmi_packet_t;

#define HDMI_ISLAND_WORDS 36

/* The ten-bit control characters, by (D1, D0). */
#define TMDS_CTRL_00 0x354u
#define TMDS_CTRL_01 0x0abu
#define TMDS_CTRL_10 0x154u
#define TMDS_CTRL_11 0x2abu

void hdmi_packet_init(void);                                   /* builds the tables; call once */
void hdmi_packet_null(hdmi_packet_t *p);
void hdmi_packet_acr(hdmi_packet_t *p, uint32_t n, uint32_t cts);
void hdmi_packet_avi(hdmi_packet_t *p, unsigned vic);
/* stated: the InfoFrame says "PCM, 16 bits, 48 kHz" itself; otherwise it says "see the
 * stream", which is what the specification asks for. */
void hdmi_packet_audio_infoframe(hdmi_packet_t *p, bool stated);

/* Up to four stereo samples of 16 bits.  `frame` is the position in the 192-frame channel
 * status block (0..191) of the first sample; returns the position after the last. */
unsigned hdmi_packet_audio(hdmi_packet_t *p, const int16_t (*lr)[2], unsigned n, unsigned frame);

/* hv is the level of the two sync wires during the island: bit 1 VSYNC, bit 0 HSYNC. */
void hdmi_island_encode(uint32_t out[HDMI_ISLAND_WORDS], const hdmi_packet_t *p, unsigned hv);

/* A control character on lane 0 for the sync levels hv, with lanes 1 and 2 given. */
uint32_t hdmi_ctrl_word(unsigned hv, uint32_t lane1, uint32_t lane2);
#endif
