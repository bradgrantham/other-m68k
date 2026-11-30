/* CPLD2 registers, interrupt controller, soft switches. */
#ifndef IO_H
#define IO_H

#include <stdint.h>

void io_reset(void);

/* Register access by offset (0..14, even).  lanes: bit 1 = upper byte valid,
 * bit 0 = lower byte valid (byte accesses are lane-masked halves). */
uint16_t io_read16(uint32_t offset, int lanes);
void     io_write16(uint32_t offset, uint16_t val, int lanes);
uint16_t io_peek16(uint32_t offset);       /* no side effects */

/* Soft switch write at SWITCHES_BASE + offset (0,2,4,6). */
void io_switch_write(uint32_t offset);

/* Interrupt flag sources (set by video, ps2). */
void io_set_flag(uint16_t mask);           /* INTSTAT flag bits */
int  io_flag_set(uint16_t mask);
void io_set_nmi(int held);                 /* NMI button level */

/* Recompute IPL from flags, enables, the DUART IRQ pin and the NMI button
 * and tell the CPU. */
void io_update_ipl(void);
int  io_current_ipl(void);

/* Peripheral deliveries. */
void io_ps2_deliver(int port, uint16_t data9, int frame_error);   /* from port 0 (A) or 1 (B): byte and parity bit; frame_error = stop bit not 1 */
int  io_ps2_ready(void);                   /* PS2RDY still set (byte unread) */
int  io_ps2_receiver_hears(int port);      /* would CPLD2's receiver follow a frame the host sends to this port now? */

/* Current GPIO output register (LEDs for the window title, etc.).  The
 * register is write-only for the CPU; this is the emulator's view of the pins. */
uint16_t io_gpio(void);

/* Audio pulse (AUDIO register).  io_audio_line_start: the leading edge of HSYNC at `cycle`
 * (the first call fixes where the audio periods lie).  io_audio_advance: give the renderer
 * the pulses of every count that begins before `until`.  io_audio_stats: writes to AUDIO,
 * how many of them waited for a count to end, and the CPU clocks they waited. */
void io_audio_line_start(uint64_t cycle);
void io_audio_advance(uint64_t until);
uint8_t io_audio_reg(void);
uint64_t io_audio_conversions(void);    /* conversions of the audio input so far (recording) */
void io_audio_stats(uint64_t *writes, uint64_t *held, uint64_t *waited);

/* Soft-switch requests pending for the next frame. */
int  io_pending_page(void);                /* 0 or 1 */

#endif
