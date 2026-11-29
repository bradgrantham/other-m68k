/* audioin.h: recording from the audio input (in build/libsys.a; see audioin.c).
 *
 * Board revision 2 has a 3.5 mm input jack and converts what it hears once a video line,
 * 15,700 times a second, to an unsigned 8-bit sample (128 is silence, and line level, 1 V
 * rms, is full scale). That is the format the audio stream plays, so a recording can be
 * played, or written to a file for `sdplay`, as it is.
 *
 * Into memory, a fixed length:
 *
 *     static uint8_t buf[15700 * 5];                 // five seconds
 *     if (audio_in_start(buf, sizeof buf) == 0) {
 *         while (audio_in_count() < sizeof buf) sys_wait_vblank();
 *         audio_in_stop();
 *     }
 *
 * For as long as you like, taking the samples out as they come (examples/record.c writes
 * them to a file this way):
 *
 *     static uint8_t ring[32768], block[512];        // the ring holds two seconds
 *     audio_in_stream(ring, sizeof ring);
 *     while (!done) {
 *         uint32_t n = audio_in_take(block, sizeof block);
 *         ...                                        // n samples, the oldest first
 *     }
 *     audio_in_stop();
 *
 * The BIOS takes the samples in its line interrupt (sys_audio_rec_start), which costs about
 * a third of the CPU while it records and leaves the program free: it can draw, read keys
 * and write to the card. The audio output is silent while recording, and a recording cannot
 * run beside the audio stream (sys_audio_start) or an audio callback. Nothing may keep
 * interrupts off for most of a video line while it runs, or samples are spoiled; a write
 * to drive C: does (the flash is programmed with interrupts off), so record to D:. */
#ifndef AUDIOIN_H
#define AUDIOIN_H
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Begin recording n samples into buf. 0, or a negative error from the BIOS (E_INVAL while
 * the audio stream is open or a callback is installed). Returns when the first sample is
 * due, a few video lines later. */
int audio_in_start(uint8_t *buf, uint32_t n);

/* Samples recorded so far. A recording begun with audio_in_start stops by itself when the
 * buffer is full, but the input stays switched on until audio_in_stop. */
uint32_t audio_in_count(void);

/* End the recording: the AUDIO register plays again. Returns the number of samples
 * recorded. */
uint32_t audio_in_stop(void);

/* Begin recording into buf as a ring of `size` bytes, which goes on until audio_in_stop.
 * The program takes the samples out with audio_in_take; the ring only has to hold what
 * arrives while the program is busy elsewhere (15,700 bytes a second). */
int audio_in_stream(uint8_t *buf, uint32_t size);

/* How many samples are waiting in the ring. */
uint32_t audio_in_avail(void);

/* Copy up to max waiting samples to dst, the oldest first, and return how many. */
uint32_t audio_in_take(uint8_t *dst, uint32_t max);

/* Samples that were overwritten in the ring before they were taken, since audio_in_stream.
 * When that happens everything waiting is dropped and the taking begins again with the
 * newest sample. */
uint32_t audio_in_lost(void);

#ifdef __cplusplus
}
#endif
#endif
