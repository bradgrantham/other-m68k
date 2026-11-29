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
 * only prints needs none of this: the console already keeps to the rectangle.
 *
 * The video mode (sys_video_mode) is 320 pixels a line, a byte each, or 640 of four bits of
 * luminance. The same bytes are a different picture in the other mode, so a program that
 * writes the frame buffer sets the mode it draws in before it draws, or reads
 * sys_video_info and draws in what it finds. The BIOS puts the console's mode back when
 * the program ends. sys_video_mode(VIDEO_MODE_320) is 320 wide in colour;
 * video_use_320() is for a program that draws a byte a pixel but has no need of colour. */
#ifndef VIDEO_H
#define VIDEO_H
#include "syscalls.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 0, or a negative error from the BIOS (the rectangle is then the whole screen). */
int video_safe_pixels(struct video_safe *r);

/* Leave the 640-wide mode if it is on, and keep monochrome as it was set. Returns the mode
 * that was on (VIDEO_MODE_*), or a negative error. */
int video_use_320(void);

#ifdef __cplusplus
}
#endif

#endif
