/* gfx_screen.c: the two pages as surfaces, the video mode and page flipping (gfx.h). The
 * only part of the library that calls the BIOS. */
#include "gfx_impl.h"
#include "syscalls.h"
#include "video.h"

static int start_page = -1;             /* the page on show when the library was first used */

static void note_start(const struct video_info *vi)
{
    if (start_page < 0) start_page = (int)vi->current_page;
}

int gfx_screen(struct gfx_surface *s, int page)
{
    struct video_info vi;
    struct video_safe r;
    if (page < 0 || page > 1) return GFX_E_INVAL;
    sys_video_info(&vi);
    note_start(&vi);
    gfx_buffer(s, (void *)vi.page_addr[page], (int)vi.width, (int)vi.height, vi.bpp == 4 ? GFX_WIDE : GFX_COLOR);
    s->stride = (int16_t)vi.bytes_per_line;
    video_safe_pixels(&r);              /* the whole page if the BIOS cannot say */
    gfx_clip(s, (int)r.x, (int)r.y, (int)r.width, (int)r.height);
    return 0;
}

int gfx_back(struct gfx_surface *s)
{
    struct video_info vi;
    sys_video_info(&vi);
    int page = vi.current_page ? 0 : 1;
    gfx_screen(s, page);
    return page;
}

int gfx_flip(void)
{
    struct video_info vi;
    sys_video_info(&vi);
    note_start(&vi);
    int page = vi.current_page ? 0 : 1;
    sys_video_set_page(page);
    sys_wait_vblank();
    return page;
}

void gfx_wait_frame(void)
{
    sys_wait_vblank();
}

void gfx_done(void)
{
    if (start_page < 0) return;
    sys_video_set_page(start_page);
    sys_wait_vblank();
}

int gfx_mode(int mode)
{
    struct video_info vi;
    sys_video_info(&vi);
    note_start(&vi);
    return sys_video_mode(mode);
}

int gfx_page_format(int page)
{
    int made = sys_video_page_mode(page);
    return made > 0 && (made & VIDEO_MODE_HIRES) ? GFX_WIDE : GFX_COLOR;
}
