/* video.h: the part of the screen a program may draw on (in build/libsys.a; see video.c).
 *
 * A display hides some of the picture at its edges, and how much is a setting of the
 * machine: the monitor's `margin` command. sys_video_safe gives the rectangle that shows in
 * units of the 320 x 240 page whatever the video mode. video_safe_pixels gives the same
 * rectangle in pixels of the mode in use, which is what a program that writes the frame
 * buffer wants:
 *
 *     struct video_safe r;
 *     video_safe_pixels(&r);          // draw inside r.x, r.y, r.width, r.height
 *
 * Call it when the program starts, and again after changing the video mode. A program that
 * only prints needs none of this: the console already keeps to the rectangle. */
#ifndef VIDEO_H
#define VIDEO_H
#include "syscalls.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 0, or a negative error from the BIOS (the rectangle is then the whole screen). */
int video_safe_pixels(struct video_safe *r);

#ifdef __cplusplus
}
#endif

#endif
