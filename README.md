# other-m68k

A complete homebrew 68000 single-board computer: hardware, glue logic, firmware, SDK and
emulator, all generated from one specification.

**`main` is board revision 2, which is planned and not yet built**, and is part-way through its
conversion: `docs/rev2-plan.md` ("State of `main`") says which layers are done. The board that
was built, rev C3 (12 MHz, RGB332, AD724 encoder), is the tag `rev-c3`; work on it continues on
the branch `rev-c3-bringup`. The table below is revision 2.

**Decided 2026-12-04:** revision 2 has an RP2354B as an I/O device, for a second picture
and sound output over HDMI and a USB keyboard and mouse in place of PS/2; composite video,
the audio jacks and the rest stay. The keyboard and mouse path is in the spec, CPLD2, the
BIOS and the emulator (the RP2354B sends messages through CPLD2's receiver: the spec's
`link`), and the chip, its buffers and its sockets are in the schematic, with its pins in
the spec (`rp`). The RP2354B's own firmware, the capture of the picture and sound, and the
board are still to come. `docs/rp2350-proposal.md` has the design and what is open.

| | |
|---|---|
| CPU | MC68HC000 at 14.318 MHz (a 28.636 MHz oscillator, 8 x the NTSC colour subcarrier, divided in the glue) |
| RAM | 1 MB: 2x AS6C4008-55PCN 512Kx8 SRAM, word wide, time-sliced with the video fetch |
| ROM | 1 MB window: 2x SST39SF040 flash, word wide; 256 KB BIOS image (in-system programmable, overlaid at address 0 at reset) plus a 768 KB FAT12 volume the BIOS mounts as drive C: |
| Video | memory-mapped 320x240 framebuffer of hue/saturation/luminance bytes, two pages, and a 640x240 mode of 16 greys in the same memory; composite video made by the glue and a few resistors, with no encoder chip; NTSC. The same picture over HDMI from the RP2354B (decided, not built) |
| Glue | two ATF1508AS CPLDs ("MMU" and "I/O + shifter"), two 74AHCT245 bus transceivers |
| I/O | USB keyboard and mouse (two USB-A sockets on an RP2354B, which reports them to the 68000 through a serial receiver in the glue and never answers a bus cycle), Atari joystick/paddle port (DE-9 on the DUART's I/O pins), microSD card on a bit-banged 4-bit SD bus, 68681 DUART serial on two FTDI headers (channel A at 38400 8N1 carries the POST and banner, then belongs to programs as `/dev/ttya`; channel B is free), 8-bit audio out (one sample per video line, played by the CPLD as a pulse of that width) and in (a line-level jack; the same register times a ramp against the input once a line), 2 LEDs, NMI button |
| Power | USB-C, 5 V |

## Layout

| path | contents |
|---|---|
| `spec/board.json` | **the single source of truth**: memory map, registers, interrupts, video timing, syscalls, ABI |
| `tools/gen.py` | generates everything in `generated/` from the spec (`make gen`; `make check-gen` in CI) |
| `generated/` | C/asm headers, linker scripts, Verilog parameters, syscall stubs/dispatcher, emulator tables, the modelled colour of every pixel byte (`palette.h`), the messages between the RP2354B and the BIOS (`link.h`), the RP2354B's pin numbers (`rp_pins.h`), `HARDWARE.md` |
| `docs/architecture.md` | the bus-timing contract: slot schedule, decode, alignment, peripherals |
| `docs/bringup.md` | staged hardware bring-up plan |
| `docs/programmers-guide.md` | programmer's guide: writing applications with the SDK, and programming the hardware directly |
| `docs/users-guide/` | user's guide: the machine from the keyboard, built to a PDF (`make -C docs/users-guide`); every screen in it is captured from the emulator |
| `docs/experience-plan.md` | the programs and systems the machine should have |
| `docs/bringup-rev-c3.md` | bring-up record of the first rev C3 board: what was tested, each fault and how it was found, and what to carry to other boards |
| `docs/rev2-plan.md` | board revision 2: the state of `main`, what the revision fixes and adds, the decisions and the checks behind them |
| `docs/rp2350-proposal.md` | decided 2026-12-04: an RP2350 on the board as an I/O device, for HDMI with sound and a USB keyboard and mouse beside composite; the design, the bench results behind it, what is still open, and the record of how it was reached (also why a board of 1983 parts was set aside) |
| `docs/pico-2-griffin-jr.md` | an aside, not planned: what the machine would be on a Pico 2 alone, with no 68000 |
| `docs/tape-in-brief.md` | the brief that asked for an audio input built from a few parts; what became of it (a converter timed by CPLD2) is in the rev 2 plan and the spec's `audio_in` |
| `hdl/` | Verilog for both CPLDs plus a system testbench with a 68000 bus model |
| `emu/` | SDL2 emulator (Musashi 68000 core), used to run the firmware and user programs; it models the RP2354B as the 68000 sees it (keys and mouse as messages) |
| `fw/` | BIOS/monitor ROM: POST, serial, video console, keyboard and mouse (the RP2354B's messages), exceptions, monitor (drives C: and D:, scripts, AUTOEXEC.CMD), syscalls, FatFs with long names, flash volume driver, clock, ELF loader |
| `sdk/` | user-program crt0, linker script, syscall library, newlib shim, the graphics library (`gfx.h`), examples |
| `flashfs/` | the files that go into the C: volume besides the SDK examples (AUTOEXEC.CMD, README.TXT) |
| `kicad/` | generated schematic and PCB |
| `enclosure/` | printed case generated from the released board (OpenSCAD) |
| `rp2350/` | bench experiments for the RP2354B, whose firmware for the machine is not written yet: `hdmi-audio-test/` is firmware for a Pico 2 that sends HDMI with sound and reads a USB keyboard and mouse, with a host test of its stream |

## Building

```
make gen        # regenerate from the spec
make fw         # fw/build/rom.bin (256 KB BIOS image, for the monitor's `flash` command)
make flash      # fw/build/flash.img (BIOS + the C: volume from flashfs/ and the SDK examples), rom_even.bin / rom_odd.bin for the two flash chips
make emu        # emu/build/m68k-emu
make sdk        # sdk/build/*.elf user programs
make card       # build/card/ and build/griffin-jr-card.zip: the optional programs and the guide's BASIC listings, for the SD card
make run        # boot flash.img in the emulator (what the machine writes to C: persists in it)
make -C hdl sim # simulate the glue logic (needs iverilog)
```

Cross toolchain: `~/x-tools/m68k-unknown-elf` (crosstool-ng, GCC 15, `--with-cpu=68000`,
newlib). Override with `XTOOLS=/path/to/bin`.

## How the pieces fit

The spec names every address and bit once. `tools/gen.py` turns it into `hw.h` for C, `hw.inc`
for assembler, `board_params.vh` for the CPLDs, `emu_map.h` for the emulator and `HARDWARE.md`
for humans, plus syscall stubs for user programs and the dispatcher for the BIOS. A pixel is
a byte of hue, saturation and luminance, and what each byte looks like is `palette.h`, made
from the video resistors in the spec: the emulator draws with it, and the SDK's picture
loader and slow-scan encoder convert with it. Programs write the byte directly (`HSL(h, s, l)`
in `hw.h`); nothing on `main` goes by way of RGB332. Changing the
memory map or adding a syscall is one edit followed by `make gen`.

`docs/architecture.md` explains the mechanism the numbers describe: the SRAM is shared on a
fixed 4-clock slot, video takes the first half, the CPU the second, and CPU cycles are
phase-aligned by delaying DTACK by zero or two clocks. The video fetch therefore never costs
the CPU a bus slot.
