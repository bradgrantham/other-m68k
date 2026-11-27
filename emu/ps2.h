/* PS/2 keyboard: SDL key events -> scan code set 2 bytes -> PS2DATA. */
#ifndef PS2_H
#define PS2_H

#include <stdint.h>

void ps2_reset(void);

/* Host key event (SDL_Scancode value), down = 1 for press/repeat. */
void ps2_key(int sdl_scancode, int down);

/* Deliver at most one queued byte to CPLD2 (one per ~1 ms, held until read). */
void ps2_tick(uint64_t now);

/* The host's side of the two lines changed (1 = released); called before the change takes
 * effect.  A request to send starts the keyboard clocking a byte in. */
void ps2_host_lines(uint64_t now, int clk_released, int dat_released);
/* The keyboard's side of the lines at `now` (1 = released). */
int ps2_dev_clk(uint64_t now);
int ps2_dev_dat(uint64_t now);

/* Queue the key sequence that types `text` (US layout; \n = Enter, \\ = '\'). */
void ps2_type_text(const char *text);

int ps2_queue_empty(void);

#endif
