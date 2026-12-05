/* The RP2354B as the 68000 sees it: the USB keyboard and mouse.  Host key and mouse events
 * (SDL, or --type) become the messages of spec/board.json "link" (generated/link.h) and are
 * clocked a byte at a time into CPLD2's receiver (LINKDATA).  The picture and sound it
 * sends over HDMI are not modelled here: the emulator's window is that display. */
#ifndef RP_H
#define RP_H

#include <stdint.h>

/* What is fitted and plugged in; set before the first rp_reset.
 *   rp_enable(0)         the RP2354B has no firmware: it never sends a byte and hears nothing
 *   rp_keyboard_kind(0)  no keyboard is plugged in (1, the default: one is)
 *   rp_mouse_kind(k)     0 = no mouse, 1 = three buttons and no wheel, 2 = with a wheel (the default) */
void rp_enable(int on);
void rp_keyboard_kind(int present);
void rp_mouse_kind(int kind);
int  rp_mouse_present(void);

/* The 68000's reset line.  The first call is power-on; a later one (the reset button) does
 * not restart the RP2354B, but what it was sending is dropped. */
void rp_reset(void);

/* Once a video line: start, finish or hold a byte on the link, find the devices when their
 * time comes, and take the next step of --type. */
void rp_tick(uint64_t now);

/* A byte the 68000 wrote to LINKDATA (LINK_CMD_*). */
void rp_command(uint64_t now, uint8_t b);

/* Host key event: an SDL_Scancode value, which is the USB keyboard usage number.  A key
 * already down, or already up, is ignored, so SDL's repeats may be passed or not. */
void rp_key(int sdl_scancode, int down);

/* Queue the key sequence that types `text` (US layout; \n = Enter, \\ = '\'); \<m:...> in it
 * is a step of the mouse (rp.c, type_mouse). */
void rp_type_text(const char *text);

/* What the host's mouse did: counts moved (right and down positive), a button (mask 1 left,
 * 2 right, 4 middle) going down or up, the wheel turned (toward the user positive). */
void rp_mouse_move(int dx, int dy);
void rp_mouse_button(int mask, int down);
void rp_mouse_wheel(int notches);

int rp_queue_empty(void);       /* everything from --type has been taken */
int rp_leds(void);              /* the keyboard's lights as the BIOS last set them (LINK_LED_*) */

#endif
