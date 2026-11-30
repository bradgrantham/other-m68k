/* gfxtest: the graphics library's PC tests (test/gfx_test.c) run on the machine itself,
 * with fewer repetitions, to check the library as the 68000 compiler built it. It writes
 * and deletes D:GFXTEST.BMP. Not on C: or the card. */
#define GFX_TEST_ON_BOARD
#include "../test/gfx_test.c"
