# Bring-up plan

Each stage has a ROM image or test that proves one thing. Do them in order; every stage
assumes the previous ones pass.

## 0. Before power
* Visual inspection, continuity on all power pins, no shorts 5V-GND / 3V3-GND.
* No ICs in sockets. Apply 5 V from USB-C; check 5 V and 3.3 V rails, reset supervisor output
  goes high after ~150 ms, 24 MHz oscillator running.

## 1. CPLDs alone
* Program CPLD1 and CPLD2 through the JTAG header (FT232H + OpenOCD, SVF files from `hdl/`).
* With no CPU fitted: CPUCLK is 12 MHz; HSYNC and VSYNC have the right periods (63.6 us,
  16.7 ms); LATCH pulses every 333 ns; the AD724 produces a black composite picture that a TV
  syncs to.

## 2. Free-running CPU
* Fit the 68000 and the flash chips (programmed in the TL866) with `fw/test/freerun` (a ROM of NOPs / `bra` loop that never
  touches RAM). Address lines toggle; AS pulses; no BERR. A ROM that only blinks LED0 via the
  GPIO register proves the I/O path through the transceivers.

## 3. RAM
* Fit the SRAMs. Boot the real ROM. The POST runs the RAM test (1 MB, about 4 s, three dots) before
  using a stack and reports over serial; LED codes in `fw/README.md` tell you how far it got without serial.
  The banner is the last thing on serial: after it the BIOS releases port A to programs (spec rev 8),
  so the monitor needs the video output and a keyboard (on revision 2, a USB keyboard and an RP2354B with its firmware loaded). Until video works the serial report
  (`RAM ... OK`, then the banner: `Griffin Jr.` and `842K RAM available`) is all the firmware says;
the firmware version, ROM checksum and ID are in the monitor's `info`, which needs video and a keyboard.

## 4. Video
* The banner appears. Check the four alignment cases with a scope if the picture has
  columns of garbage: that would be the transceiver enable or RAMOE phase.

## 5. Keyboard, SD, audio
* Type in the monitor; `dir` on a FAT32 card; `beep`.

## 6. Run a program
* `hello` (the monitor finds HELLO.ELF on C: or the card), `dir C:`, `copy D:X.ELF C:`, or type
  `srec`, send an S-record over serial and `go`.

## Programming
* ROM: the two SST39SF040 flash chips are programmed once in the TL866 (minipro device
  `SST39SF040`): `fw/build/rom_even.bin` into U4 (D15..D8) and `rom_odd.bin` into U5 (D7..D0),
  built by the top-level `make flash` from `flash.img` = the 256 KB BIOS image plus the C: volume
  (AUTOEXEC.CMD and the example programs), so the first boot already has a populated C:.
  Every later update is done in system: `rom.bin` on the SD card, `flashid`, `flash D:ROM.BIN`,
  answer `y`, watch the 32 dots on the serial port (the flash routine runs from RAM while the ROM with the console code is rewritten) and the new banner (see `fw/README.md`).
  Do not press NMI or reset while it runs; a failed update is recovered with the TL866.
* CPLDs: FT232H as JTAG adapter; `openocd -f interface/ftdi/um232h.cfg` with the SVF produced
  from the JED.
