# Emulator self-test: builds a small 68000 ROM, runs it headless and checks
# the results it leaves in RAM plus the serial (DUART channel A) output.
XTOOLS ?= $(HOME)/x-tools/m68k-unknown-elf/bin
CROSS   = $(XTOOLS)/m68k-unknown-elf-
CC      = $(CROSS)gcc
OBJCOPY = $(CROSS)objcopy
OBJDUMP = $(CROSS)objdump
GEN     = ../../generated
B       = build
EMU     = ../build/m68k-emu
HOSTCC ?= cc

.PHONY: all check clean rom

all: check

rom: $(B)/test.bin $(B)/test.lst

$(B):
	mkdir -p $(B)

$(B)/test.elf: test.S test.ld $(GEN)/hw.inc | $(B)
	$(CC) -m68000 -nostdlib -nostartfiles -x assembler-with-cpp -I$(GEN) -T test.ld -Wl,--no-warn-rwx-segments -o $@ test.S

$(B)/test.bin: $(B)/test.elf
	$(OBJCOPY) -O binary $< $@

$(B)/test.lst: $(B)/test.elf
	$(OBJDUMP) -d $< > $@

# 1 MB card image: block 0 carries a signature the ROM reads back.
$(B)/sd.img: | $(B)
	rm -f $@
	printf 'M68K-SD-TEST-BLOCK0\n' > $@
	truncate -s 1M $@

# host-side unit test of the native-mode SD card model
$(B)/sdtest: sdtest.c ../sdcard.c ../sdcard.h $(GEN)/hw.h | $(B)
	$(HOSTCC) -std=gnu11 -O1 -g -Wall -Wextra -I$(GEN) -I.. -o $@ sdtest.c ../sdcard.c

# host-side unit test of the RP2354B model: the messages it puts on the link, and when
$(B)/rptest: rptest.c ../rp.c ../rp.h ../io.h ../emu.h $(GEN)/hw.h $(GEN)/link.h | $(B)
	$(HOSTCC) -std=gnu11 -O1 -g -Wall -Wextra -I$(GEN) -I.. $(shell sdl2-config --cflags) -o $@ rptest.c ../rp.c

check: $(B)/test.bin $(B)/test.lst $(B)/sd.img $(B)/sdtest $(B)/rptest
	@test -x $(EMU) || { echo "test: build the emulator first (make -C emu)"; exit 1; }
	./check.sh $(EMU) $(B)

clean:
	rm -rf $(B)
