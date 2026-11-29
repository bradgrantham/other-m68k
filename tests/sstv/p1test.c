/* p1test: the BIOS's note of the video mode page 1's picture was made for
 * (sys_video_page_mode), for tests/sstv/run.sh. Each run adds a line to D:P1.LOG, because
 * the runs follow one another in one session and a fault's report fills the screen.
 *
 *   p1test       the checks; ends with a 640-wide picture of four gray bands on page 1,
 *                page 1 on show and the 640 mode on, for the BIOS to put the monitor's back
 *   p1test -q    log the note as it stands
 *   p1test -c    a 320-wide picture of eight color bars on page 1, shown
 *   p1test -f    the gray bands again, shown in the 640 mode, then an illegal instruction */
#include <stdio.h>
#include <string.h>
#include "syscalls.h"
#include "hw.h"

static FILE *out;
static int checks, wrong;

static void expect(const char *what, int got, int want)
{
    checks++;
    if (got == want) return;
    wrong++;
    fprintf(out, "wrong: %s: %d, not %d\n", what, got, want);
}

/* bytes whose two halves average to luminance 0, 8, 10 and 15, and which as bytes of the
 * 320-wide mode would be black and three strong colors */
static void bands640(uint8_t *p)
{
    static const uint8_t band[4] = { 0x00, 0xF0, 0x5F, 0xFF };
    for (int y = 0; y < VIDEO_HEIGHT; y++)
        for (int b = 0; b < 4; b++) memset(p + y * VIDEO_BYTES_PER_LINE + b * 80, band[b], 80);
}

static void bars320(uint8_t *p)
{
    for (int y = 0; y < VIDEO_HEIGHT; y++)
        for (int h = 0; h < 8; h++) memset(p + y * VIDEO_BYTES_PER_LINE + h * 40, HSL(h, 1, 9), 40);
}

int main(int argc, char **argv)
{
    struct video_info vi;
    out = fopen("D:P1.LOG", "a");
    if (!out || sys_video_info(&vi) != 0) { printf("p1test: no log or no video\n"); return 1; }
    uint8_t *p1 = (uint8_t *)vi.page_addr[1];
    const char *a = argc > 1 ? argv[1] : "";

    if (!strcmp(a, "-q")) {
        fprintf(out, "note %d\n", sys_video_page_mode(1));
    } else if (!strcmp(a, "-c")) {
        sys_video_mode(VIDEO_MODE_320);
        bars320(p1);
        sys_video_set_page(1);
        fprintf(out, "bars shown, note %d\n", sys_video_page_mode(1));
    } else if (!strcmp(a, "-f")) {
        sys_video_mode(VIDEO_MODE_640);
        bands640(p1);
        sys_video_set_page(1);
        fprintf(out, "bands shown, note %d, now a fault\n", sys_video_page_mode(1));
        fclose(out);
        __asm__ volatile("illegal");
    } else {
        int shell = sys_video_mode(-1), start = sys_video_page_mode(1);
        expect("a page that is not there", sys_video_page_mode(2), E_INVAL);
        expect("a negative page", sys_video_page_mode(-1), E_INVAL);
        expect("page 0 is the mode in use", sys_video_page_mode(0), shell);
        sys_video_mode(VIDEO_MODE_640);
        expect("page 0 follows the mode", sys_video_page_mode(0), VIDEO_MODE_640);
        expect("a change with page 0 on show", sys_video_page_mode(1), start);
        bands640(p1);
        expect("drawing alone", sys_video_page_mode(1), start);
        sys_video_set_page(1);
        expect("page 1 put on show at 640", sys_video_page_mode(1), VIDEO_MODE_640);
        sys_video_mode(VIDEO_MODE_HIRES);
        expect("a change with page 1 on show", sys_video_page_mode(1), VIDEO_MODE_HIRES);
        sys_video_mode(-1);
        expect("asking the mode", sys_video_page_mode(1), VIDEO_MODE_HIRES);
        expect("a mode that is not one", sys_video_mode(8), E_INVAL);
        expect("after the refusal", sys_video_page_mode(1), VIDEO_MODE_HIRES);
        sys_video_mode(VIDEO_MODE_320);
        expect("back to 320 with page 1 on show", sys_video_page_mode(1), VIDEO_MODE_320);
        sys_video_set_page(0);
        sys_video_mode(VIDEO_MODE_640);
        expect("page 0 on show again", sys_video_page_mode(1), VIDEO_MODE_320);
        sys_video_set_page(0);
        expect("page 0 put on show", sys_video_page_mode(1), VIDEO_MODE_320);
        sys_video_set_page(1);
        expect("page 1 on show a second time", sys_video_page_mode(1), VIDEO_MODE_640);
        fprintf(out, "checks %d wrong %d, shell %d start %d\n", checks, wrong, shell, start);
    }
    fclose(out);
    return 0;                                       /* page 1 stays on show: the BIOS puts page 0 back */
}
