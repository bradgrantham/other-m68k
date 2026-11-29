/* audioin.c: the audio input of board revision 2 (spec audio_in).
 *
 * The board has a ramp (a capacitor charged through a resistor, held at ground by CPLD2
 * between conversions), a comparator, and in front of the comparator a series capacitor, two
 * resistor-capacitor low-pass stages and a divider that sets the resting level.  Once a
 * video line CPLD2 releases the ramp and the AUDIO register counts fast clocks until the
 * comparator's output is seen high.
 *
 * Here: the sound file is filtered and scaled once, when it is loaded, into the voltage at
 * the comparator's input, and a conversion solves for the moment the ramp passes that
 * voltage (the input moves while the ramp rises, so the answer is found by iteration), adds
 * the comparator's delay and counts as CPLD2 does: the clocks to the comparator's edge,
 * rounded up, plus AUDIO_IN_COUNT_OFFSET.  Every figure is from generated/audio_in.h, the
 * same ones tools/gen.py makes audio_in_sample[] from, so a program that uses that table
 * gets back what went in, less what eight bits and the filter cost.  Parts off their
 * nominal values, noise and the comparator's real behaviour are not modelled. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "emu.h"
#include "hw.h"
#include "audio_in.h"
#include "audioin.h"

static float   *volts;          /* the comparator's input for each sample of the file */
static size_t   nsamples;
static double   rate;           /* samples a second */
static uint64_t t_start;        /* fast clock at which the file began */

static uint32_t le(const unsigned char *p, int n)
{
    uint32_t v = 0;
    for (int i = n - 1; i >= 0; i--) v = (v << 8) | p[i];
    return v;
}

int audioin_init(const char *path)
{
    free(volts); volts = NULL; nsamples = 0; t_start = 0;
    if (!path) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "m68k-emu: cannot open %s\n", path); return -1; }
    fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char *b = malloc((size_t)(len > 0 ? len : 1));
    if (!b || len < 44 || fread(b, 1, (size_t)len, f) != (size_t)len || memcmp(b, "RIFF", 4) || memcmp(b + 8, "WAVE", 4)) {
        fprintf(stderr, "m68k-emu: %s is not a WAV file\n", path); fclose(f); free(b); return -1;
    }
    fclose(f);
    unsigned fmt = 0, ch = 0, bits = 0; const unsigned char *data = NULL; uint32_t dlen = 0;
    for (long p = 12; p + 8 <= len; ) {
        uint32_t n = le(b + p + 4, 4);
        if (!memcmp(b + p, "fmt ", 4) && n >= 16) {
            fmt = le(b + p + 8, 2); ch = le(b + p + 10, 2); rate = le(b + p + 12, 4); bits = le(b + p + 22, 2);
        } else if (!memcmp(b + p, "data", 4)) {
            data = b + p + 8; dlen = n;
            if ((long)dlen > len - (p + 8)) dlen = (uint32_t)(len - (p + 8));
        }
        p += 8 + (long)n + (n & 1);
    }
    if (fmt != 1 || !data || ch < 1 || (bits != 8 && bits != 16) || rate < 1000) {
        fprintf(stderr, "m68k-emu: %s: only PCM WAV of 8 or 16 bits is read\n", path); free(b); return -1;
    }
    unsigned bytes = bits / 8;
    nsamples = dlen / (bytes * ch);
    volts = malloc(sizeof *volts * (nsamples ? nsamples : 1));
    if (!volts) { free(b); return -1; }
    /* the two low-pass stages, then the divider's load and the resting level */
    double a1 = 1 - exp(-2 * M_PI * AUDIO_IN_FILTER1_HZ / rate), a2 = 1 - exp(-2 * M_PI * AUDIO_IN_FILTER2_HZ / rate);
    double y1 = 0, y2 = 0;
    for (size_t i = 0; i < nsamples; i++) {
        double x = 0;
        for (unsigned c = 0; c < ch; c++) {
            const unsigned char *s = data + (i * ch + c) * bytes;
            x += bits == 8 ? ((int)s[0] - 128) / 128.0 : (int16_t)le(s, 2) / 32768.0;
        }
        x /= ch;
        y1 += a1 * (x - y1);
        y2 += a2 * (y1 - y2);
        volts[i] = (float)((AUDIO_IN_BIAS_MV + y2 * AUDIO_IN_FULL_MV) / 1000.0);
    }
    free(b);
    fprintf(stderr, "m68k-emu: audio in: %s, %.2f s at %.0f Hz\n", path, (double)nsamples / rate, rate);
    return 0;
}

void audioin_start(uint64_t fast)
{
    t_start = fast;
}

/* The comparator's input `t` seconds after the file began (four-point interpolation). */
static double input_at(double t)
{
    double bias = AUDIO_IN_BIAS_MV / 1000.0;
    if (!volts || t < 0) return bias;
    double p = t * rate;
    long i = (long)floor(p);
    if (i < 1 || (size_t)i + 2 >= nsamples) return (i >= 0 && (size_t)i < nsamples) ? volts[i] : bias;
    double u = p - (double)i, a = volts[i - 1], b = volts[i], c = volts[i + 1], d = volts[i + 2];
    return b + 0.5 * u * (c - a + u * (2 * a - 5 * b + 4 * c - d + u * (3 * (b - c) + d - a)));
}

int audioin_convert(uint64_t fast)
{
    const double vcc = AUDIO_IN_VCC_MV / 1000.0, low = AUDIO_IN_RAMP_LOW_MV / 1000.0, tau = AUDIO_IN_RAMP_TAU_NS * 1e-9;
    double t0 = (double)(fast - t_start) / OSC_HZ, t = 0;
    for (int k = 0; k < 6; k++) {                    /* the ramp is at the input's level at time t after the release */
        double v = input_at(t0 + t);
        if (v <= low) { t = 0; break; }
        if (v >= vcc - 0.001) return AUDIO_IN_COUNT_MAX;
        t = -tau * log((vcc - v) / (vcc - low));
    }
    double clocks = (t + AUDIO_IN_DELAY_NS * 1e-9) * OSC_HZ;
    long n = (long)ceil(clocks) + AUDIO_IN_COUNT_OFFSET;
    return n > AUDIO_IN_COUNT_MAX ? AUDIO_IN_COUNT_MAX : (int)n;
}
