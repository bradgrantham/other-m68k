/* keyrate: how soon a held key begins to repeat, and how fast it repeats after that.
 *
 *   keyrate              say what the setting is
 *   keyrate DELAY RATE   DELAY is thousandths of a second from the press to the first
 *                        repeat, RATE is repeats a second after it
 *   keyrate off          a held key does not repeat
 *   keyrate default      as the machine starts: 500 20
 *
 * The BIOS makes the repeat once a frame, so both times are whole frames, sixtieths of a
 * second (sys_key_repeat). The program rounds what it is given to the nearest frame and
 * says what the machine will do, which for a rate that does not divide 60 is a little
 * different from what was asked: 25 a second becomes every 2 frames, 30 a second.
 *
 * The setting is the machine's, not this program's: it stays until the reset button or the
 * power switch. A line in AUTOEXEC.CMD makes it the setting each time the machine starts. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "syscalls.h"

#define FRAMES 60                           /* frames a second: the unit of sys_key_repeat */
#define DELAY_MIN_MS (1000 / FRAMES + 1)                    /* one frame: 17 */
#define DELAY_MAX_MS (KEY_REPEAT_MAX * 1000 / FRAMES)       /* 4250 */

static int usage(void)
{
    printf("usage: keyrate              show the setting\n"
           "       keyrate DELAY RATE   set it\n"
           "       keyrate off          no repeat\n"
           "       keyrate default      %d %d\n"
           "  DELAY: thousandths of a second a key is held\n"
           "         before it repeats, %d to %d\n"
           "  RATE:  repeats a second after that, 1 to %d\n",
           KEY_REPEAT_DELAY * 1000 / FRAMES, FRAMES / KEY_REPEAT_EVERY, DELAY_MIN_MS, DELAY_MAX_MS, FRAMES);
    return 1;
}

/* A whole number and nothing else, or -1. */
static long number(const char *s)
{
    char *end;
    long v = strtol(s, &end, 10);
    return (*s && !*end && v >= 0) ? v : -1;
}

static void show(int setting)
{
    int delay = setting >> 8, every = setting & 0xFF;
    if (!delay) { printf("Keys do not repeat.\n"); return; }
    int hundredths = (delay * 100 + FRAMES / 2) / FRAMES;
    int tenths = (FRAMES * 10 + every / 2) / every;         /* repeats in ten seconds */
    printf("Keys repeat after %d.%02d s, then ", hundredths / 100, hundredths % 100);
    if (tenths == 10) printf("once a second.\n");
    else if (tenths % 10) printf("%d.%d times a second.\n", tenths / 10, tenths % 10);
    else printf("%d times a second.\n", tenths / 10);
}

int main(int argc, char **argv)
{
    int delay, every;
    int now = sys_key_repeat(-1, -1);
    if (now < 0) { printf("keyrate: this BIOS has a fixed repeat\n"); return 1; }     /* E_NOSYS: a BIOS from before the call */
    if (argc == 1) { show(now); return 0; }
    if (argc == 2 && !strcmp(argv[1], "off")) {
        delay = 0; every = -1;
    } else if (argc == 2 && !strcmp(argv[1], "default")) {
        delay = KEY_REPEAT_DELAY; every = KEY_REPEAT_EVERY;
    } else if (argc == 3) {
        long ms = number(argv[1]), rate = number(argv[2]);
        if (ms < 0 || rate < 0) return usage();
        if (ms < DELAY_MIN_MS || ms > DELAY_MAX_MS) {
            printf("keyrate: the delay is %d to %d\n", DELAY_MIN_MS, DELAY_MAX_MS);
            return 1;
        }
        if (rate < 1 || rate > FRAMES) {
            printf("keyrate: the rate is 1 to %d\n", FRAMES);
            return 1;
        }
        delay = (int)((ms * FRAMES + 500) / 1000);
        every = (int)((FRAMES + rate / 2) / rate);
    } else return usage();
    if (sys_key_repeat(delay, every) < 0) { printf("keyrate: the BIOS refused the setting\n"); return 1; }
    show(sys_key_repeat(-1, -1));
    return 0;
}
