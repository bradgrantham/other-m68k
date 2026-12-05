# hdl/ status

**This directory is board revision 2 (spec rev 14), which is not built.** Nothing here has
run in a chip. The chips on the rev C3 board are at the tag `rev-c3`, and work on that
board goes on the branch `rev-c3-bringup`.

## Done

* `cpld1_mmu.v`, `cpld2_io.v`: complete implementations of architecture.md sections 2-5,
  Verilog-2001, one clock, async reset, no inferred memories. Lint clean (`iverilog -Wall`).
* `tb/`: 68000 bus master, 512Kx8 55 ns SRAM model (AS6C4008-55 timings) with timing
  checks, SST39SF040 flash model (JEDEC program/erase/ID, busy status, write-timing checks)
  and 74AHCT245 models, whole-board testbench with 18 tests, a frame monitor, monitors on
  the video pins, the burst and composite sync, a bus-contention checker and an MA18..17
  edge checker; a second testbench for CPLD2's video alone.
  `make -C hdl sim` ends in `RESULT: PASS` three times (18 tests, 0 errors, with slow and
  with fast CPU delays; then the video bench; ~80 s).
* **Real Atmel fits** (`make fit`, `fit.sh`, `pins.py`; tables in README.md): CPLD1 115/128
  (pass 2, fan-in 36/40, no pin of any kind left) and CPLD2 125/128 (pass 2, fan-in 38/40,
  no I/O pin spare) with the pin blocks kept. JEDs in `build/fit/`. No SVF files have been made:
  there is no board to take them, and they must not go into a rev C3 board.
* **The link to the RP2354B (2026-12-05; glue revision 5, ID 0x6805).** The PS/2 sockets
  are gone from the board (`docs/rp2350-proposal.md`): the keyboard and the mouse are USB
  devices on an RP2354B, which sends their events as bytes through the receiver that used
  to serve the PS/2 ports (`spec/board.json`, `link`).
  * Out: port B's two pins, the port flag `ps2_port`, GPIO bits 0, 1, 6 and 7 (the PS/2
    drive, select and hold bits) and INTSTAT bits 4, 9 and 10 (PS2PORT and the two line
    levels). GPIO resets to 0 and stores bits 2 to 5.
  * Kept under new names: the receiver (`link_clk` on pin 37, open drain and pulled low
    only while a byte waits; `link_dat` on pin 80, an input), LINKDATA with the parity bit
    in bit 8, LINKRDY, LINKERR, INTEN.LINK, level 2, the watchdog. A write to LINKDATA
    stores nothing: it is a command the RP2354B hears on the bus.
  * In: `pixhi[3:0]`, bits 7..4 of the pixel register, on pins 75, 76, 79 and 81 (the
    board's PIX4..PIX7), so that with LUMA0..3 the whole pixel byte is on pins for the
    RP2354B to capture. In the 640-wide mode they carry the nibble that comes next.
  * Fit: 125/128 macrocells as before, 80 flip-flops (86), 9 foldbacks (27), fan-in 38/40
    (39), pass 2, every earlier pin where it was. No I/O pin is spare now.
  * Testbench: the PS/2 device models became a model of the RP2354B's sender; the tests of
    port B and of the host sending to a keyboard are gone (20 tests -> 18); the monitor
    checks PIXHI on every fast clock in both widths; new checks that a write to LINKDATA
    changes nothing, that GPIO's old bits do nothing, and that a second byte waits for the
    read of the first. Three deliberate faults each fail.
* **The audio input (2026-11-29).** With AUDCTL.REC set the AUDIO register is a
  single-slope converter: once a line, in the count that begins with HSYNC, CPLD2 releases
  the ramp capacitor (AIN_RAMP, pin 77) and the register counts until the comparator
  (AIN_CMP, pin 45) is seen high; the audio pin stays low. AUDIO reads back. 121 -> 125
  macrocells with the pin block kept, which depends on which data bit the record bit comes
  from (README.md). Test 10c: a model of the ramp and comparator; the register advances by
  the clocks to the comparator's edge, rounded up, plus one, once a line; no trip gives 255;
  playing is as before and after. Four deliberate faults (the count not stopped by the
  comparator, a conversion restarted inside HSYNC, the pin not silenced, the count running
  through HSYNC) each fail it. The analog parts are in the spec (`audio_in`) by calculation
  only, and on the schematic (`kicad/board.py`, sheet "audio").
* **Audio as a pulse of variable width (2026-11-28).** The AUDIO register was a rotating
  pulse-density shifter, eight bits a line; on the rev C3 board that gave noise through the
  whole range of levels, and a model puts it about 21 dB below full scale on this clock.
  * CPLD1's AUDSTEP is now a level: high for 32 slots (256 fast clocks) of each of four
    periods of 57 slots a line, a count beginning in the slot where HSYNC begins. The burst
    has its own length in the spec (`burst_slots`); it used to end with the first audio step.
  * CPLD2's AUDIO register counts while AUDSTEP is high and is back at the written value
    after the 256 counts; the pin is high from the count's wrap to the end of AUDSTEP:
    (value + 1) clocks. No holding register and no second counter.
  * CPLD1 does not service a write to AUDIO while AUDSTEP is high, so a write cannot spoil
    a count; the CPU waits up to 128 clocks. The 25 slots between counts are where the
    BIOS's line handler makes its write (128 to 228 CPU clocks after HSYNC's leading edge).
  * CPLD2 126 -> 121 macrocells, CPLD1 113 -> 115, both pin blocks unchanged.
  * Testbench: test 10b rewritten with a monitor on every pulse; the video bench tries all
    256 values; the bus master waits up to 200 clocks for DTACK. Five deliberate faults
    each fail the suite.
  * AUDSTEP is now sampled by CPLD2 on every fast clock, where it used to matter only at
    E4. It leaves a flip-flop of CPLD1 and reaches flip-flops of CPLD2 on the same clock:
    4.5 ns from clock to pin and 6 ns of set-up at a pin by the data-sheet figures in
    `docs/rev2-plan.md`, about 12 ns more if the fitter put a foldback in the way, against
    a clock of 34.9 ns. By arithmetic only; nothing has run in a chip.
* **DUART selects spaced, CPLD1 timing the audio steps and burst, a second PS/2 port
  (2026-11-27).**
  * *DUARTCS* waits until four fast clocks have passed since it was last on, because the
    68681 wants 90 ns between selects and two DUART cycles in a row gave about 78 (58 with
    slow strobes). Tested with three cycles in a row and the strobes at their limits: the
    selects come 117 and 137 ns apart.
  * *AUDSTEP and BURST* are two new outputs of CPLD1, decoded from its slot counter: the
    slots where CPLD2 turned the audio shifter (the audio has since become a pulse: above),
    and the burst window. CPLD2's own counter,
    its `aud_first` flag and its compares are gone (six flip-flops).
    CPLD1 has no pin left: two address inputs are on its input-only pins.
  * *PS/2 port B* (the mouse) shares CPLD2's receiver with port A. New: GPIO.PS2SEL,
    GPIO.PS2INH, INTSTAT.PS2PORT, pins `ps2b_clk` and `ps2b_dat`. README.md, "Two PS/2
    ports, one receiver", says how frames are told apart and what a device that is not
    heard does. New testbench test with a device model that gives a frame up when its
    clock is held and sends again.
  * Both pin blocks are new (free placement). CPLD2 is at 126 of 128 and one more
    flip-flop did not fit in a trial: **treat it as full.**
  * Seven deliberate faults in the new logic each fail the suite.
* **Board revision 2 (spec rev 13, 2026-11-27)**: the conversion planned in
  `docs/rev2-plan.md`.
  * The clock is 28.636 MHz (8 x the colour subcarrier), the CPU 14.318 MHz, and a line is
    228 slots. The clock input is named `fclk` (it was `clk24`), and the net FCLK.
  * CPLD1: the PAL table, the `pal` and `pal_req` flip-flops and the NTSC/PAL soft switches
    are gone; the compare constants are fixed. 111 -> 106 macrocells, pins unchanged.
  * CPLD2 is the experiment that was in `hdl/rev2/`: a pixel of hue, saturation and
    luminance on four luminance pins and three chroma pins, the burst, composite sync,
    GPIO.MONO, GPIO.HIRES (640 pixels of four bits), no PS/2 holding register (PS2DATA
    reads the shifter and the keyboard's clock is held low until it is read), and a
    29-slot audio step. The PALJMP input and its INTSTAT bit are gone. The audio step and
    the burst start now come from the spec (`AUDIO_PDM_STEP_SLOTS`, `NTSC_BURST_START`),
    and `tools/gen.py` checks that the burst lies between the end of sync and the picture.
  * **CPLD2's pins all moved.** It fits with the rev C3 pins only when the fitter is left
    to place the video pins, and not when that same placement is then fixed; a free
    placement fits on pass 1 and fits again when fixed. README.md, "Results", has the
    table and the fallback that keeps the rev C3 positions.
  * Testbench: the clock period comes from `OSC_HZ`; the bus master has two sets of delays
    and the suite runs with each; the pixel check is now on the luminance and chroma pins
    on every fast clock; new checks for the burst, CSYNC, HIRES, MONO and the PS/2 clock
    hold; the PAL test is gone. Eight deliberate faults in CPLD2 each fail it.
  * PS/2 parity is checked by the host (Brad, 2026-11-27): the parity flip-flop and its
    term in PS2ERR are gone, PS2DATA bit 8 is the frame's parity bit, PS2ERR is the stop
    bit alone, and the ID register reads 0x6804. 121 -> 119 macrocells, pins unchanged.
  * Host to keyboard (2026-11-27): no logic for it, the BIOS drives the lines through GPIO,
    but the receiver sees the frame. A test runs the BIOS's sequence against CPLD2: the
    receiver sets PS2RDY and PS2ERR at the eleventh clock and holds the clock until
    PS2DATA is read, and the keyboard's reply is then received normally.
  * Timing figures read from the data sheets (2026-11-27): the 68000 numbers used were
    right and the testbench's fast set is now the manual's 16 MHz column; the CPLDs have
    time to spare (register to register about 12 to 15 ns through a foldback and cascades,
    against 34.9 ns; macrocells are not in reduced-power mode and outputs are fast).
  * Measured in simulation at the new clock: SRAM write pulse 69 ns (45 needed), data to
    end of write 94 ns (25), flash write pulse 99 ns (40), no contention, RAM cycles of
    4, 5, 6 and 7 clocks by alignment as before, ROM cycles of 4.
* **DTACK release is registered (2026-11-23, found on the first rev C3 board)**: with the
  68681 fitted the CPU hung on its first DUART access with DTACK at a steady 2 V. The fitter
  (1918) had built the DTACK pin's output enable from the complement of a foldback node. The
  device has no such signal (a foldback enters the AND array in one polarity), and the JED
  had the uncomplemented node fused: CPLD1 drove DTACK high during DUART cycles, against the
  68681, and released it instead for AS-low addresses with A18..15 = 0010 and A22..19 not all
  ones (0x010000-0x017FFF and its images, where it would never have answered). The `.fit`
  equations looked right; the fault was found by decoding the product-term fuses. The release
  is now the flip-flop `dtack_rel` (the DUART-cycle decode sampled on the fast clock), which reaches
  the enable as one literal: `dtack_n.OE = !id.Q`, confirmed in the JED. `fit.sh` gained two
  checks that refuse a fit: a foldback node used complemented, and a pin whose enable is the
  constant 0. The second caught a flaw in the synthesis script on the way: yosys did not
  know the TRI cell's ENA pin was an input (cells.lib calls it EN), so logic driving only an
  enable was deleted. Fit 111/128 macrocells (now at pass 5; one cell carries both VSYNC and a buried
  register), 71 flip-flops, pins unchanged; CPLD2's fuses are
  identical under the changed script. With the new image that board runs the POST and prints
  the banner on serial A. Details in docs/atf15xx.md section 3.6.
* **CPUCLK runs during reset (2026-11-22, found on the first rev C3 board)**: CPLD1's phase
  counter was cleared by SYSRESET, so CPUCLK stood still while reset was asserted and the
  68000 booted only about half the time (LED0 on or HALT low). `ph` now has no reset and
  free-runs from power-on. With the new image LED0 comes on at every reset on that board.
  Fit unchanged at 111/128 macrocells, pins unchanged; new testbench test (CPUCLK edges
  while reset is held).
* **Spec rev 7 (2026-10-21, rev C board)**: the SD card moved from bit-banged SPI to its native
  4-bit bus. SDIO now holds six open-drain drivers (DAT3, CLK, CMD, DAT0, DAT1, DAT2; 1 =
  released, reset 0x3F) and reads back the pin levels in the same bits; INTSTAT.SDMISO is gone;
  USERIO and the four UIO pins (74-77) were removed to make room. New pins: `sd_dat1` 16,
  `sd_dat2` 58; `sd_cs`/`sd_mosi`/`sd_miso` became `sd_dat3`/`sd_cmd`/`sd_dat0` on the same
  pins (4, 24, 8). Fit 119 -> 123 macrocells, 127 -> 126 nodes+foldbacks, 60 -> 58 I/O;
  unused I/O pins 60, 61, 74-77. Testbench test 15 checks drive-low/release, read-back and the
  wired-AND with a card-side driver; the old SDMISO/USERIO checks in test 5 were replaced.
* **Spec rev 5 (2026-10-21)**: audio became an 8-bit rotating PDM shifter fed by the new
  write-only AUDIO register (byte offset 10): bit 7 drives pin 25, the register rotates at the
  HSYNC leading edge and every 24 slots after it (8 bits per line, ~126 kHz, resynchronised
  each line; a line without a write repeats the byte; a write loads immediately and wins over
  a coincident rotate). GPIO bit 2 is stored but unused. Fit: 107 -> 119 macrocells, 73 -> 85
  flops, 107 -> 127 nodes+foldbacks, pins identical to the rev 4 fit, so the rev B4 boards
  take it as a JED update. New testbench test 14 checks the bit sequence, repeat and replace.
* **Spec rev 4 (2026-10-20)**: the SRAMs became two AS6C4008-55 (512Kx8), 1 MB in all. The
  two new address lines MA18..MA17 come from CPLD2 (CPLD1 has no pin left): CPU A19..A18 are
  inputs on pins 54/55, MA17/MA18 outputs on pins 56/57, loaded at the same E4/E1 edges as
  CPLD1's MA16..0 (both CPLDs run on the same clock, so the SRAM sees one address change per edge).
  During the video fetch they carry `FB_PAGE_HI`, the fixed bits 19..18 of both framebuffer
  pages, which therefore live in the top 256 KB (0xDA800 and 0xED400); `tools/gen.py`
  asserts that both pages share those bits. The timing analysis does not change: the extra
  bits have the same clock-to-output as CPLD1's.
* **Spec rev 3 (2026-10-20)**: the EPROMs became two SST39SF040 flash chips (CE tied low).
  CPLD1's ROMCE is now ROMOE (same logic) and a new combinational ROMWE (real ROM region,
  write, UDS|LDS) on pin 50 lets the firmware program the flash in place; the ROM window is
  1 MB (A23..A20). The bus-master model now honours the 68000's data hold after DS (#25),
  which the flash's tDH needs and the earlier t_rel = 0 case violated.
* **Spec rev 2 (2026-10-20)**: the user chose a 68681 DUART for serial after the fitter
  showed CPLD2 could not hold both frame engines. CPLD1 decodes DUARTCS and releases DTACK in
  the DUART region; CPLD2 lost the serial receiver and gained the DUART IRQ input; INTEN,
  SDIO, GPIO, USERIO.OUT are write-only. The testbench has a 68681 bus-interface stub.

## Open for board revision 2

1. **Nothing has been tried in a chip.** The burst, the chroma levels and the colours
   need a television; the audio pulse needs ears and a look at the pin.
2. **The hold of the link's clock is now a rule for our own sender.** CPLD2 pulls the clock
   wire low within three fast clocks of the stop bit's falling edge, while the RP2354B
   still has it low, and keeps it low until LINKDATA is read. The RP2354B's firmware has
   to let go of the wire after the stop bit, find it still low, and wait for it to rise
   before the next frame; it must not take the low wire for a fault. With PS/2 keyboards
   this was a question about other people's devices; that question has gone with the
   sockets. (The one-flip-flop fallback, a hold that starts after the clock has risen, is
   not needed for a sender we write.)
3. **The link has met no RP2354B.** The receiver has run against the testbench's sender
   and the emulator's, nothing else. Untried on a board: the two wires with pull-ups to
   3.3 V read by a 5 V CPLD at TTL levels, the RP2354B's open-drain drive of them, its
   20 kHz clock against the receiver's synchroniser and watchdog, and the RP2354B
   sampling PIX7..0 at the CPU clock (the pins change on rising edges of CPUCLK at E0
   and E4, and at E2 and E6 as well in the 640-wide mode).
4. **The 68681 may hold DTACK for 100 ns after its select ends** and the 68000 allows
   110 ns after AS: 2.5 ns to spare by the worst figures.
5. **CPLD2 is at 125 of 128 with no I/O pin spare** (2026-12-05; it was 121 when the audio
   became a pulse, 125 with the audio input and the second PS/2 port). The
   one-flip-flop fallback for the clock hold was never tried with the pins fixed and is
   no longer wanted (item 2). Three macrocells are free; what can be added with the pins
   fixed has not been tried.
6. **Resistor values are calculated, not tried** (`spec/board.json` `video.dac`), and rest
   on the CPLD's output-high level being 3.9 V: measure a pin before buying parts.
7. `kicad/board.py` draws revision 2's circuit from the current pin tables (`LINK_CLK`,
   `LINK_DAT`; 206 nets, the netlist check and ERC pass), but not yet the RP2354B: `PIX4`
   to `PIX7` are open and the link's two wires end at their pull-ups to 3.3 V. No board
   has been placed or routed for revision 2.

## Open on the first rev C3 board (2026-11-23)

Kept here because `docs/rev2-plan.md` refers to it. That board runs the chips at the tag
`rev-c3`, not the ones in this directory, and anything found on it from now on is recorded
on the branch `rev-c3-bringup`. Revision 2 answers items 2 and 3 by design: the line is a
whole number of subcarrier cycles, so false colour on text stands still (and GPIO.MONO
removes it), and the picture is 44.7 us wide and centred.

The board boots: POST, `RAM ... OK` and the banner on serial A, and a picture on composite
through a jumpered cable. Open, in the order found:

1. **J5 composite jack is wired backwards** (board fault, not HDL): the shell carries the
   video and the centre pin is ground. A TV on a normal cable sees the signal inverted and
   cannot sync. Until the board is reworked, the cable's tip goes to the jack's shell and its
   shield to ground. See `kicad/README.md`, "Known limitations". J3 (PS/2) and J10
   (S-video) use footprints drawn the same way and have not been checked with a meter.
2. **Text on composite has heavy moving cross-colour.** Expected from the numbers: pixels
   are 6 MHz, so the one-pixel strokes of the 6x10 font (53 columns) are 3 MHz luminance,
   next to the 3.58 MHz subcarrier, and the subcarrier is not locked to the line so the
   pattern crawls. Not tried yet: S-video (separate luminance, no cross-colour); a wider
   font or fewer columns; a colour-off mode for text. The AD724 has no colour-kill pin; the
   candidates are feeding the jack from LUMA (pin 11) or suppressing the burst by taking
   HSYNC outside the width the chip accepts as a line sync, which needs an experiment (the
   datasheet gives no limits, and the input clamp runs in the burst period).
3. **Picture sits off the left edge of the screen**, beyond the monitor's horizontal
   control. The active line is 53.3 us, slightly more than the standard 52.7 us, and starts
   9.0 us after the leading edge of sync against the standard 9.4 us, so some loss to
   overscan on both sides is expected. On the monitor used the left edge is lost and the
   right edge shows no black, so it is cut on both sides (not yet counted in characters). Moving slots from the front porch to the back porch (`spec/board.json`
   `video.timing`, then `make gen`) shifts the picture right by 2 pixels (0.33 us) per slot,
   and only 2 or 3 slots are available; a larger loss needs a margin in the console or a
   narrower active line.
4. **PS/2 keyboard gives no response.** Not investigated. First check: J3 pin assignment
   and 5 V at the jack (see item 1), then PS2 clock and data at CPLD2. (2026-11-27: the
   keyboard in use sends only its power-on code until the host answers it, and that BIOS
   never answers. `fw/kbd.c` on `main` does; `docs/rev2-plan.md`, "The keyboard has to be
   answered".)

## Not done

* The pin blocks are not reconciled with board routing: CPLD1's are the rev C3 board's,
  CPLD2's are a free-placement harvest, and the revision 2 board is not drawn.

## Findings against docs/architecture.md (please review)

(Written against the 24 MHz design; the times in item 1 are that clock's. The findings
hold at 28.636 MHz, and the architecture document's table now says 7.)

1. **Alignment table, S0 at E2: 7 clocks, not 6.** S0 at E2 puts S2 at E4, so AS is low at
   229 ns, after the E4 decision; the cycle is serviced in the next slot with DTACK at
   E4' (500 ns). S4 began at E6 (250 ns) and the CPU samples DTACK at E7, E1', E3', E5'; it
   sees it at E5' (541 ns), so S5..S7 run E5'..E7' and the cycle ends at E0'' (667 ns):
   (667 - 83) / 83.3 = 7 CPU clocks. The E4 case (S0 at 167, end at 667) is 6 as stated.
   The sim measures 4/5/7/6 for E0/E6/E2/E4. Since every serviced cycle ends at E0 and the
   68000 issues cycles on even clocks thereafter, the E2 (and E6) case still only occurs once
   after reset, so the performance statements stand; only the table entry is wrong.
2. **E0 row does not mention RAMOE.** The schedule turns RAMOE on at E2 (video) and leaves it
   on through E4 for a CPU read, but never says when it goes off after a CPU read. The HDL
   turns it off at E0 (data was sampled at E7); leaving it on until the next E4 would also be
   contention-free. Worth one line in the table.
3. **RAMOE at E2 "on (video read)".** Implemented as "on at E2 only in fetch slots" (DE
   high). The doc could be read as unconditional. Either works; unconditional costs nothing
   in logic but toggles the SRAM in blanking for no reason.
4. **ROMCE glitch on writes.** `ROMCE = region & AS & R/W` is combinational; the 68000
   drives R/W low up to 20 ns *after* asserting AS on a write (spec #20A), so a write to a
   ROM-region address (or to RAM while the overlay is set) can produce a sub-20 ns ROMCE
   pulse. Harmless for the flash (OE pulses shorter than tOE produce no output, and the
   write itself is only recognised through the WE strobe, which follows the data strobes),
   but the doc's "the flash only ever drives the CPU bus" margin analysis assumes no such pulse. The
   simulation drives R/W and AS simultaneously and does not exercise this.
5. **TAS / read-modify-write.** With `serviced` set until AS goes high, the second half of a
   TAS cycle (AS stays low) would never receive DTACK. The 68000 only emits RMW cycles for
   TAS; the firmware must not use TAS on RAM or I/O. Worth a sentence in section 2 or in
   the firmware notes.
6. **PS2ERR semantics.** The spec says both "framing/parity error on last byte" and "W1C".
   Implemented as: assigned (set or cleared) on every completed frame, and clearable by W1C.
7. (resolved) CPLD2 takes `a[3:1]`; the spec glue list says A1..A3.
8. **Soft switches** "registered at the end of the write cycle": implemented as set while
   AS is low in the SWITCHES region with R/W low (idempotent, same visible behaviour since
   they only take effect at the frame start).
9. **Macrocell estimate in section 7** (CPLD2 ~105 with RX+PS/2) was optimistic: the real
   fitter needs 127 for that feature set and refuses it with the transmitter (see README).

## Open questions for the schematic

* CPLD1's two spare dedicated-input pins (OE1, GCLK2/OE2) could take two 68000 inputs and
  free two I/O pins. (Composite sync, the reason this was first asked, now comes from CPLD2.)
* HSYNC and VSYNC between the CPLDs are active low (`SYNC_ACTIVE_LOW=1` on both); nothing
  outside the CPLDs uses them now, so the polarity is free.
* Whether CPLD2's pins stay where the fitter put them (README.md, "Results").
