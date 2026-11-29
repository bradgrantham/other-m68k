/* audioin.h: recording from the audio input (in build/libsys.a; see audioin.c).
 *
 * Board revision 2 has a 3.5 mm input jack and converts what it hears once a video line,
 * 15,700 times a second, to an unsigned 8-bit sample (128 is silence, and line level, 1 V
 * rms, is full scale). That is the format the audio stream plays, so a recording can be
 * played, or written to a file for `sdplay`, as it is.
 *
 *     static uint8_t buf[15700 * 5];                 // five seconds
 *     if (audio_in_start(buf, sizeof buf) == 0) {
 *         while (audio_in_count() < sizeof buf) sys_wait_vblank();
 *         audio_in_stop();
 *     }
 *
 * The samples are taken in the line interrupt, so the program is free meanwhile: it can
 * draw, read keys, or write the part of the buffer already filled to a file. The audio
 * output is silent while recording, and a recording cannot run beside the audio stream
 * (sys_audio_start) or another audio callback. */
#ifndef AUDIOIN_H
#define AUDIOIN_H
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Begin recording n samples into buf. 0, or a negative error from the BIOS (E_INVAL while
 * the audio stream is open). The first sample arrives two video lines later. */
int audio_in_start(uint8_t *buf, uint32_t n);

/* Samples recorded so far. Recording stops by itself when the buffer is full, but the
 * input stays switched on until audio_in_stop. */
uint32_t audio_in_count(void);

/* End the recording: the callback is removed and the AUDIO register plays again. Returns
 * the number of samples recorded. */
uint32_t audio_in_stop(void);

#ifdef __cplusplus
}
#endif
#endif
