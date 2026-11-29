/* The audio input (spec audio_in): a sound file played into the jack, and the single-slope
 * converter CPLD2 times.  Times are in fast clocks (two to a CPU clock). */
#ifndef AUDIOIN_H
#define AUDIOIN_H

#include <stdint.h>

/* Load the sound file that plays into the jack (--audio-in; NULL for none, which leaves the
 * input silent).  PCM WAV, 8 or 16 bits, any rate; several channels are mixed to one.  Full
 * scale in the file is line level, 1 V rms.  Returns 0, or -1 if the file cannot be used. */
int audioin_init(const char *wav_path);

/* Recording was turned on at `fast`: the file plays from its beginning from that moment. */
void audioin_start(uint64_t fast);

/* One conversion whose ramp CPLD2 releases at `fast`: the number of clocks the AUDIO
 * register counts, 0 to AUDIO_IN_COUNT_MAX. */
int audioin_convert(uint64_t fast);

#endif
