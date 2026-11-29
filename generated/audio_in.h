/* Generated from spec/board.json by tools/gen.py -- DO NOT EDIT; edit the spec and run `make gen`. */
#ifndef AUDIO_IN_H_GENERATED
#define AUDIO_IN_H_GENERATED
#include <stdint.h>

/* The audio input (spec audio_in): a ramp, a comparator and the AUDIO register's count.  The
 * figures are the spec's parts at their nominal values; the emulator converts with them and
 * audio_in_sample[] undoes them, so in the emulator the two agree exactly.  A board will not. */
#define AUDIO_IN_VCC_MV          5000     /* the ramp charges toward this */
#define AUDIO_IN_RAMP_LOW_MV     150      /* where the ramp starts */
#define AUDIO_IN_RAMP_TAU_NS     10000    /* ramp_r_ohm x ramp_c_nf */
#define AUDIO_IN_BIAS_MV         1667     /* the comparator's input with no signal */
#define AUDIO_IN_FULL_MV         1037     /* line level (1 V rms) at the jack, peak, at the comparator */
#define AUDIO_IN_LINE_PEAK_MV    1414     /* the same at the jack */
#define AUDIO_IN_DELAY_NS        200      /* comparator, from crossing to output */
#define AUDIO_IN_COUNT_OFFSET    1        /* fast clocks CPLD2 adds */
#define AUDIO_IN_COUNT_MAX       255      /* the count when the comparator never trips */
#define AUDIO_IN_FILTER1_HZ      10261    /* corner of the first filter stage */
#define AUDIO_IN_FILTER2_HZ      10639    /* and of the second */

/* count -> unsigned sample: 128 is no signal, 1 V rms at the jack is full scale */
static const uint8_t audio_in_sample[256] = {
      0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
      0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
      0,   0,   0,   0,   0,   1,   3,   5,   6,   8,  10,  12,  14,  16,  17,  19,
     21,  23,  25,  26,  28,  30,  32,  33,  35,  37,  39,  40,  42,  44,  46,  47,
     49,  51,  52,  54,  56,  57,  59,  61,  62,  64,  66,  67,  69,  71,  72,  74,
     76,  77,  79,  80,  82,  84,  85,  87,  88,  90,  91,  93,  94,  96,  98,  99,
    101, 102, 104, 105, 107, 108, 110, 111, 113, 114, 116, 117, 118, 120, 121, 123,
    124, 126, 127, 129, 130, 131, 133, 134, 136, 137, 138, 140, 141, 143, 144, 145,
    147, 148, 149, 151, 152, 153, 155, 156, 157, 159, 160, 161, 163, 164, 165, 167,
    168, 169, 170, 172, 173, 174, 175, 177, 178, 179, 180, 182, 183, 184, 185, 187,
    188, 189, 190, 191, 193, 194, 195, 196, 197, 199, 200, 201, 202, 203, 204, 206,
    207, 208, 209, 210, 211, 213, 214, 215, 216, 217, 218, 219, 220, 221, 223, 224,
    225, 226, 227, 228, 229, 230, 231, 232, 233, 234, 235, 236, 237, 239, 240, 241,
    242, 243, 244, 245, 246, 247, 248, 249, 250, 251, 252, 253, 254, 255, 255, 255,
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
};

#endif
