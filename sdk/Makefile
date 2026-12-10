# other-m68k SDK: libsys.a (syscall stubs + newlib shim + video rectangle + graphics + BMP loader + SSTV encoder + editor + audio input), crt0, and example programs.
# See README.md. Add a program: put foo.c (or foo.cpp) in examples/ and add it to EXAMPLES.

XTOOLS ?= $(HOME)/x-tools/m68k-unknown-elf/bin
CROSS   = $(XTOOLS)/m68k-unknown-elf-
CC      = $(CROSS)gcc
CXX     = $(CROSS)g++
AR      = $(CROSS)ar
OBJCOPY = $(CROSS)objcopy
SIZE    = $(CROSS)size
GEN = ../generated
B   = build

CFLAGS  = -m68000 -Os -Wall -Wextra -ffunction-sections -fdata-sections -I$(GEN) -I. -MMD -MP
# C++ programs: crt0 runs static constructors and destructors; they link with the same
# libraries as C programs (no libstdc++), so no exceptions, RTTI or guards for local statics.
# newlib's printf formats floating point, which costs every program about 21 KB (the
# formatter, dtoa and the soft-float routines under it). Nothing here prints a float, so
# the printf family is mapped onto newlib's integer-only twins: hello is 13 KB of text
# instead of 34 KB. A program that needs %f, %e or %g: add its name to FLOAT_PRINTF.
INT_PRINTF = -Dprintf=iprintf -Dfprintf=fiprintf -Dsprintf=siprintf -Dsnprintf=sniprintf \
             -Dvprintf=viprintf -Dvfprintf=vfiprintf -Dvsprintf=vsiprintf -Dvsnprintf=vsniprintf
FLOAT_PRINTF =
CFLAGS += $(INT_PRINTF)
$(FLOAT_PRINTF:%=$(B)/%.o): INT_PRINTF =
CXXFLAGS = $(CFLAGS) -fno-exceptions -fno-rtti -fno-threadsafe-statics
ASFLAGS = -m68000 -I$(GEN) -I. -x assembler-with-cpp
# newlib in this toolchain expects the libgloss names (write/read/sbrk/_exit/...), which
# newlib_shim.c provides; libsys comes after libc so libc's references resolve into it.
# -n: no page alignment in the file. The default leaves 8 KB of padding before the one
# load segment; the BIOS loader reads the segment from whatever offset the header gives.
LDFLAGS = -m68000 -nostartfiles -T user.ld -Wl,--gc-sections -Wl,-n -Wl,--no-warn-rwx-segments -L$(B)
LDLIBS  = -Wl,--start-group -lc -lsys -Wl,--end-group -lgcc

EXAMPLES = hello plasma ls cat fstest bmpview tune abench sdplay term joytest mousetest keyrate sstv ctors edit record demo gfxbench gfxtest paint lander

.PHONY: all clean check-sources host-bmpview test

all: check-sources $(B)/libsys.a $(B)/crt0.o $(EXAMPLES:%=$(B)/%.elf) $(EXAMPLES:%=$(B)/%.srec)

check-sources:
	@test -f crt0.S -a -f newlib_shim.c || { echo "sdk: sources are not written yet (crt0.S / newlib_shim.c missing)."; \
	  echo "sdk: see fw/STATUS.md for the design and next steps."; exit 1; }

$(B):
	mkdir -p $(B)

$(B)/libsys.a: $(B)/syscall_stubs.o $(B)/newlib_shim.o $(B)/video.o $(B)/bmp.o $(B)/sstv_enc.o $(B)/sstv_play.o \
             $(B)/edit_core.o $(B)/edit_ui.o $(B)/audioin.o \
             $(B)/gfx_core.o $(B)/gfx_shape.o $(B)/gfx_blit.o $(B)/gfx_text.o $(B)/gfx_color.o $(B)/gfx_screen.o $(B)/gfx_bmp.o $(B)/gfx_pointer.o
	$(AR) rcs $@ $^

$(B)/syscall_stubs.o: $(GEN)/syscall_stubs.S | $(B)
	$(CC) $(ASFLAGS) -c -o $@ $<

$(B)/crt0.o: crt0.S ../fw/memops.S | $(B)
	$(CC) $(ASFLAGS) -c -o $@ $<

$(B)/%.o: %.c | $(B)
	$(CC) $(CFLAGS) -c -o $@ $<

$(B)/%.o: examples/%.c | $(B)
	$(CC) $(CFLAGS) -c -o $@ $<

$(B)/%.o: examples/%.cpp | $(B)
	$(CXX) $(CXXFLAGS) -c -o $@ $<

$(B)/bmp.o: CFLAGS += -O2            # pixel loops: speed over size
$(B)/sstv_enc.o: CFLAGS += -O2          # per-sample NCO loop: speed over size
$(B)/plasma.o: CFLAGS += -O2         # inner loop: speed over size (frame times are in plasma.c)
$(B)/edit_ui.o: CFLAGS += -O2        # the redraw: typing and scrolling speed
$(B)/gfx_core.o $(B)/gfx_shape.o $(B)/gfx_blit.o $(B)/gfx_text.o: CFLAGS += -O2   # drawing loops (times in the programmer's guide)

$(B)/gfxtest.elf: LDLIBS = -Wl,--start-group -lm -lc -lsys -Wl,--end-group -lgcc   # sqrt, for the test's own arithmetic

# paint is two files: the program, and the tools that the PC tests also build
$(B)/paint.elf: $(B)/paint.o $(B)/paint_core.o $(B)/crt0.o $(B)/libsys.a user.ld $(GEN)/user.ld
	$(CC) $(LDFLAGS) -o $@ $(B)/crt0.o $(B)/paint.o $(B)/paint_core.o $(LDLIBS)
	$(SIZE) $@

$(B)/%.elf: $(B)/%.o $(B)/crt0.o $(B)/libsys.a user.ld $(GEN)/user.ld
	$(CC) $(LDFLAGS) -o $@ $(B)/crt0.o $< $(LDLIBS)
	$(SIZE) $@

$(B)/%.srec: $(B)/%.elf
	$(OBJCOPY) -O srec $< $@

# lander is two files in the same way: the program, and the game without its screen
$(B)/lander.elf: $(B)/lander.o $(B)/lander_core.o $(B)/crt0.o $(B)/libsys.a user.ld $(GEN)/user.ld
	$(CC) $(LDFLAGS) -o $@ $(B)/crt0.o $(B)/lander.o $(B)/lander_core.o $(LDLIBS)
	$(SIZE) $@

# host build of the BMP viewer's scaler/dither pipeline (writes a PPM); see examples/bmpview.c
host-bmpview: $(B)/host/bmpview

$(B)/host/bmpview: examples/bmpview.c bmp.c bmp.h $(GEN)/palette.h
	mkdir -p $(B)/host
	gcc -std=gnu11 -O2 -Wall -Wextra -DHOST -I. -I$(GEN) -o $@ examples/bmpview.c bmp.c

# the graphics library checked on the PC against slow, obvious versions of each call
# (test/gfx_test.c), with the compiler's address and undefined-behavior checks on
GFX_HOST = gfx_core.c gfx_shape.c gfx_blit.c gfx_text.c gfx_color.c gfx_bmp.c bmp.c
test: $(B)/host/gfx_test $(B)/host/paint_test $(B)/host/lander_test
	$(B)/host/gfx_test
	$(B)/host/paint_test
	$(B)/host/lander_test

$(B)/host/gfx_test: test/gfx_test.c $(GFX_HOST) gfx.h gfx_impl.h bmp.h $(GEN)/palette.h
	mkdir -p $(B)/host
	gcc -std=gnu11 -O1 -g -fsanitize=address,undefined -Wall -Wextra -DHOST -I. -I$(GEN) -o $@ test/gfx_test.c $(GFX_HOST) -lm

# the paint program's tools and the library's pointer, driven as the program drives them
$(B)/host/paint_test: test/paint_test.c examples/paint_core.c examples/paint.h gfx_pointer.c $(GFX_HOST) gfx.h gfx_impl.h
	mkdir -p $(B)/host
	gcc -std=gnu11 -O1 -g -fsanitize=address,undefined -Wall -Wextra -DHOST -I. -I$(GEN) -o $@ test/paint_test.c examples/paint_core.c gfx_pointer.c $(GFX_HOST) -lm

# the lander game without its screen: the flight, the landing rules, the sites, the automatic pilot
$(B)/host/lander_test: test/lander_test.c examples/lander_core.c examples/lander.h
	mkdir -p $(B)/host
	gcc -std=gnu11 -O1 -g -fsanitize=address,undefined -Wall -Wextra -DHOST -I. -Iexamples -I$(GEN) -o $@ test/lander_test.c examples/lander_core.c

clean:
	rm -rf $(B)

-include $(wildcard $(B)/*.d)
