/* The two PS/2 devices: the keyboard on port A (SDL key events -> scan code set 2 bytes ->
 * PS2DATA) and the mouse on port B (SDL mouse events -> reports of three or four bytes). */
#ifndef PS2_H
#define PS2_H

#include <stdint.h>

void ps2_reset(void);

/* Host key event (SDL_Scancode value), down = 1 for press/repeat. */
void ps2_key(int sdl_scancode, int down);

/* Deliver at most one queued byte from each device to CPLD2 (one per ~1 ms on the two
 * ports together, held until read). */
void ps2_tick(uint64_t now);

/* The host's side of a port's two lines changed (port 0 = A, 1 = B; 1 = released); called
 * before the change takes effect.  A request to send starts the device clocking a byte in. */
void ps2_host_lines(int port, uint64_t now, int clk_released, int dat_released);
/* The device's side of a port's lines at `now` (1 = released). */
int ps2_dev_clk(int port, uint64_t now);
int ps2_dev_dat(int port, uint64_t now);

/* Queue the key sequence that types `text` (US layout; \n = Enter, \\ = '\'); \<m:...> in it
 * is a step of the mouse (ps2.c, type_mouse). */
void ps2_type_text(const char *text);

/* The mouse on port B.  kind: 0 = no mouse plugged in, 1 = a plain three-button mouse,
 * 2 = one with a wheel (the default); set before the first ps2_reset. */
void ps2_mouse_kind(int kind);
int ps2_mouse_present(void);
/* What the host's mouse did: counts moved (right and down positive), a button (mask 1 left,
 * 2 right, 4 middle) going down or up, the wheel turned (toward the user positive). */
void ps2_mouse_move(int dx, int dy);
void ps2_mouse_button(int mask, int down);
void ps2_mouse_wheel(int notches);

int ps2_queue_empty(void);

#endif
