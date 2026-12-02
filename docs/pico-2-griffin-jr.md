# Griffin Jr. on a Pico 2 alone (an aside, 2026-12-02; not planned)

**Not planned.** Brad asked what it would be and said "I don't plan to do that". This is
the answer, kept apart from `docs/rp2350-proposal.md` so that the two are not confused: the
proposal adds an RP2350 to the 68000 board as its display and keyboard adapter; this drops
the 68000 board altogether. Nothing here is built or measured, and the figures are
estimates unless a source is named.

## What was asked

Brad, 2026-12-02: "for a 'retro experience' it sounds like all of the Griffin Jr.
functionality except joystick and serial could be supported through a Pico 2 with two USB,
HDMI, with firmware and C: in the RP2350 flash, D: off an attached SD, and everything
recompiled to ARM."

## What it would be

| part of the machine | on the 68000 board | on a Pico 2 alone |
|---|---|---|
| processor | MC68HC000 at 14.3 MHz | the RP2350's Cortex-M33, native code |
| RAM | 1 MB | 520 KB in the chip |
| BIOS and drive C: | 256 KB and 768 KB of flash | the chip's flash (4 MB on a Pico 2), so a C: several times larger |
| drive D: | microSD on CPLD2's pins | microSD on the chip's pins; FatFs as it is |
| picture | composite from CPLD2 and resistors | HDMI from the serialiser, the frame buffer read straight out of RAM |
| sound | a pulse from CPLD2 to a jack | samples straight into the HDMI stream |
| keyboard and mouse | PS/2 | USB: the chip's own port and one made with PIO, or one port and a hub |
| joystick and paddles, serial | the 68681 | pins and two analogue inputs; a UART |

* **What carries over.** The monitor, the console, FatFs, scripts, the SDK's programs and
  BASIC are C and would be compiled again. The picture is nearly what
  `rp2350/hdmi-audio-test/` already does, without its conversion from a second store: the
  frame buffer is in the chip's RAM.
* **What is written again.** The BIOS's 68000 assembly (`crt0.S`, `post.S`,
  `irq_hsync.S`, `duart.S`, `memops.S`, `flashram.S`, the SD card's bit-banging), the
  system-call mechanism (a trap on the 68000), the program loader for ARM programs, and
  every driver. The spec's memory map and registers describe a machine that would not be
  there.
* **Memory is the squeeze.** 520 KB less two frame buffer pages (154 KB) and the display
  and USB code leaves perhaps 250 to 300 KB for programs, by guess. `BASIC.ELF` is 162 KB
  as 68000 code (`fw/README.md`), so BASIC fits and not much beside it. More needs
  external PSRAM on the flash bus, whose lines a Pico 2 does not bring to its header (from
  memory; some other RP2350 boards carry the part).
* **Far too fast.** Some 50 to 100 times a 14 MHz 68000, by estimate. Anything paced by
  the processor (`plasma`, a game's loop) would have to be held back to feel like the
  same machine.
* **The joystick port and the serial port are no obstacle**: a few pins each.

## What it loses

* **The 68000.** The assembler, debugger and Forth of `docs/experience-plan.md` would
  teach ARM. This is most of what is period about the machine from the inside.
* **Hardware to poke.** The registers of `HARDWARE.md` would not exist, and programs that
  touch them directly would not work. The bus, the slot timing of
  `docs/architecture.md`, the CPLDs and the chips in sockets would have no reason to be.
* **A reason to be this machine.** Computers of this kind exist on this chip (PicoMite:
  BASIC with HDMI, a USB keyboard and an SD card; from memory). Griffin Jr. in this form
  would be a set of programs for one of them, and what is its own would be the monitor,
  the programs and the guide.

## Brad's summary, and two corrections

Brad: "that form really would need some QSPI SRAM, the joystick/paddle port, a serial port
(to be a terminal) and it only partially would express the 'retro experience'. Finally it
doesn't output composite, and that's a substantial part of the value for me - extremely
low latency from controller to beam."

* The joystick and serial ports are easy to add; the RAM is the real cost.
* Composite is not what tells the two apart. An RP2350 can make composite from a few
  resistors and read its frame buffer straight out, with the same short path from a
  written byte to the beam. What this form cannot have is the 68000.

His words about composite are recorded where they count, in `docs/rp2350-proposal.md`
("A decision, not a risk"): they settle that the pixel stays the byte composite needs.

## The form between

Run the emulator (`emu/`) on the chip. That keeps the 68000's instructions, the registers
and every program already built, with the same display, keyboard and storage as above.
Whether it reaches the speed of the real processor is not measured, and it needs the
external RAM for the full megabyte. It was part of the RP2350 proposal rejected on
2026-11-29 (`docs/rev2-plan.md`, "Open before anything else"), and nothing since has
reopened it.

## Where it stands against the proposal

The test in `docs/rp2350-proposal.md` ("The line") is whether the RP2350 could do the job
without the 68000. In the proposal it could not. Here it does, which is why this is a
different machine and not a further step of the same one.
