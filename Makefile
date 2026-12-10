# Top-level build. Sub-makes live in fw/, emu/, sdk/, hdl/.
XTOOLS ?= $(HOME)/x-tools/m68k-unknown-elf/bin
export XTOOLS

.SECONDEXPANSION:
.PHONY: all gen check-gen fw emu sdk hdl flash card run check clean

all: gen fw emu sdk flash

gen:
	python3 tools/gen.py

check-gen:
	python3 tools/gen.py --check

fw: gen
	$(MAKE) -C fw

sdk: gen fw
	$(MAKE) -C sdk

emu: gen
	$(MAKE) -C emu

hdl:
	$(MAKE) -C hdl

# The flash window image: the BIOS image plus the C: volume (flashfs/ and the SDK's example
# programs, except the constructor demo `ctors`), and the two chip images for the TL866. `make run` boots it and keeps what the
# machine writes to C: in fw/build/flash.img across runs (--rom-save).
# Optional programs (CARD_PROGRAMS below) are not on C:; `make card` packages them for D:.
FLASHFS_PROGRAMS = hello plasma demo paint lander bmpview tune abench sdplay record term joytest mousetest keyrate edit
FLASHFS_FILES = flashfs/AUTOEXEC.CMD flashfs/README.TXT $(foreach p,$(FLASHFS_PROGRAMS),fw/build/cfiles/$(shell echo $(p) | tr a-z A-Z).ELF)

# BASIC is built in its own tree (make griffinjr there); it goes on C: when it has been built.
POLYBASIC ?= ../polybasic
BASIC_ELF := $(wildcard $(POLYBASIC)/build/griffinjr/BASIC.ELF)
ifneq ($(BASIC_ELF),)
FLASHFS_FILES += fw/build/cfiles/BASIC.ELF
fw/build/cfiles/BASIC.ELF: $(BASIC_ELF)
	mkdir -p fw/build/cfiles
	$(XTOOLS)/m68k-unknown-elf-strip -o $@ $<
else
$(warning BASIC.ELF not found under $(POLYBASIC): C: is built without BASIC)
endif

flash: fw sdk fw/build/flash.img

# The card package: optional programs, the user's guide's BASIC listings and script, and a
# README, as a directory to copy onto an SD card (drive D:) and as a zip of the same.
# (ls and cat are programmers' examples that duplicate monitor commands)
CARD_PROGRAMS = sstv fstest ls cat
CARD_EXTRAS   = cardfs/README.TXT $(wildcard docs/users-guide/card/*.BAS) docs/users-guide/card/GREET.CMD
CARD_ELFS     = $(foreach p,$(CARD_PROGRAMS),fw/build/cfiles/$(shell echo $(p) | tr a-z A-Z).ELF)

card: sdk build/griffin-jr-card.zip

build/griffin-jr-card.zip: $(CARD_ELFS) $(CARD_EXTRAS)
	rm -rf build/card && mkdir -p build/card
	cp $(CARD_ELFS) $(CARD_EXTRAS) build/card/
	rm -f $@ && cd build/card && zip -q -X ../griffin-jr-card.zip *
	@echo "card: build/card/ and $@: $$(ls build/card | tr '\n' ' ')"

# programs go in stripped (the loader reads only the program headers; symbols would double the size)
fw/build/cfiles/%.ELF: sdk/build/$$(shell echo % | tr A-Z a-z).elf
	mkdir -p fw/build/cfiles
	$(XTOOLS)/m68k-unknown-elf-strip -o $@ $<

fw/build/c.img: tools/mkflashvol.sh $(FLASHFS_FILES) generated/hw.h
	sh tools/mkflashvol.sh $@ $(FLASHFS_FILES)

fw/build/flash.img fw/build/rom_even.bin fw/build/rom_odd.bin: fw/build/rom.bin fw/build/c.img fw/mkrom.py
	python3 fw/mkrom.py --split fw/build/flash.img fw/build/rom_even.bin fw/build/rom_odd.bin fw/build/rom.bin fw/build/c.img

# all the tests: firmware host tests, static constructors in the ROM (emulator), emulator
# tests, the SSTV encoder (host + emulator), static constructors in a program (emulator),
# the editor (host + emulator), the console's modes and margins (emulator), the audio input
# (emulator), memcpy and memmove in a program (emulator), the mouse (emulator), the graphics
# library, the paint program's tools and the lander game's flight (host), the paint program
# (emulator), the lander game (emulator), the HDMI stream
# of the RP2350 experiment (host)
check: flash emu
	$(MAKE) -C fw test
	$(MAKE) -C fw test-ctors
	$(MAKE) -C emu test
	$(MAKE) -C tests/sstv check
	$(MAKE) -C tests/sdk-ctors check
	$(MAKE) -C tests/edit check
	$(MAKE) -C tests/console check
	$(MAKE) -C tests/audioin check
	$(MAKE) -C tests/memops check
	$(MAKE) -C tests/mouse check
	$(MAKE) -C sdk test
	$(MAKE) -C tests/paint check
	$(MAKE) -C tests/lander check
	$(MAKE) -C rp2350/hdmi-audio-test/test check

run: flash emu
	./emu/build/m68k-emu --rom fw/build/flash.img --rom-save fw/build/flash.img $(EMUFLAGS)

clean:
	-$(MAKE) -C fw clean
	-$(MAKE) -C emu clean
	-$(MAKE) -C sdk clean
	-$(MAKE) -C hdl clean

# a failed recipe (a full C: volume, say) must not leave a half-made target behind
.DELETE_ON_ERROR:
