/* video.c: video_safe_pixels and video_use_320 (video.h). */
#include "syscalls.h"
#include "hw.h"
#include "video.h"

/* sys_video_safe counts in 1/320 of the picture's width and 1/240 of its height;
 * sys_video_info says how many pixels the mode in use puts across and down the picture. */
int video_safe_pixels(struct video_safe *r)
{
    struct video_info vi;
    int rc = sys_video_info(&vi);
    if (rc) { r->x = r->y = 0; r->width = VIDEO_WIDTH; r->height = VIDEO_HEIGHT; return rc; }
    rc = sys_video_safe(r);
    if (rc) { r->x = r->y = 0; r->width = vi.width; r->height = vi.height; return rc; }
    uint32_t x1 = (r->x + r->width) * vi.width / VIDEO_WIDTH, y1 = (r->y + r->height) * vi.height / VIDEO_HEIGHT;
    r->x = (r->x * vi.width + VIDEO_WIDTH - 1) / VIDEO_WIDTH;          /* inwards, if it does not divide */
    r->y = (r->y * vi.height + VIDEO_HEIGHT - 1) / VIDEO_HEIGHT;
    r->width = x1 - r->x;
    r->height = y1 - r->y;
    return 0;
}

int video_use_320(void)
{
    int m = sys_video_mode(-1);
    if (m >= 0 && (m & VIDEO_MODE_HIRES)) sys_video_mode(m & ~VIDEO_MODE_HIRES);
    return m;
}
