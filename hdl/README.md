# hdl/ -- glue logic for the other-m68k board

Two ATF1508AS CPLDs (PLCC84, 5 V, 128 macrocells each) implement everything between the
68000, the SRAMs, the flash ROMs, the video output and the peripherals, and since spec
revision 13 (board revision 2, which has no encoder chip) they make the composite video's
luminance, chroma and sync themselves. This is the logic of board revision 2, which is not
built; the chips that run on the rev C3 board are at the tag `rev-c3`. The mechanism is
specified in `docs/architecture.md`; every address, bit position and timing constant comes
from `generated/board_params.vh` (generated from `spec/board.json`), which both modules
`include`. Nothing from the spec is hard-coded here.

| file | contents |
|---|---|
| `cpld1_mmu.v` | CPLD1 "MMU": CPU clock, slot sequencer, decode, overlay, DTACK/BERR/VPA, SRAM address mux and strobes, video counters, the audio count and burst windows for CPLD2, the hold on writes to AUDIO during a count, the DUART select and its spacing, the page soft switch |
| `cpld2_io.v` | CPLD2 "I/O + shifter": pixel path, luminance, chroma, burst and composite sync, the 640-wide mode, registers, interrupt controller, the receiver for the RP2354B's bytes (the link), the whole pixel byte on pins, DUART IRQ routing, the audio pulse, upper SRAM address bits MA18..MA17 |
| `tb/tb_m68k_bus.v` | behavioural 68000 bus master with two sets of delays (slow, and about a 16 MHz part's) |
| `tb/tb_sram.v` | 512Kx8 55 ns SRAM model (AS6C4008-55 class) with read timing and write-timing checks |
| `tb/tb_system.v` | whole-board testbench: both CPLDs, 2 SRAM, 2 74AHCT245, 2 flash, bus master, frame monitor, video-pin, burst and sync monitors, contention checker, MA18..17 edge checker, a model of the RP2354B's sender on the link, a model of the audio input's ramp and comparator, 18 tests |
| `tb/tb_video.v` | CPLD2 by itself on a ten-line frame: every fast clock of the luminance, PIXHI and chroma pins against a model, hue against the burst, the chroma mean, the audio pulse for every value, the hold of the link's clock |
| `Makefile` | `sim`, `wave`, `lint`, `synth`, `fit`, `clean` |
| `fit.sh` | yosys -> EDIF -> Atmel fitter (wine); see "Synthesis and fitting" |
| `pins.py` | harvest the fitter's pin choices into the sources' pin blocks / check them |
| `STATUS.md` | what is done, what was found, what is open |

```
make -C hdl sim        # iverilog + vvp; three runs, ~80 s; nonzero exit on any failing test
make -C hdl fit        # Atmel fitter: build/fit/*.{fit,jed} (needs the wine setup below)
make -C hdl wave       # writes build/tb_system.vcd (first 2 ms; +vcd_all for everything)
make -C hdl lint       # iverilog -tnull on the two CPLD sources
make -C hdl synth      # yosys generic synthesis + cell counts -> build/synth_*.log
```

## Coding conventions (CPLD-friendly Verilog-2001)

* One clock, `fclk` (the 28.636 MHz oscillator), posedge only. One asynchronous active-low reset, `sysreset_n`, on every
  flop (the ATF1508AS global clear). No latches, no inferred memories, no `initial` in the
  synthesisable sources.
* Each module is a single `always` process plus continuous assigns. All outputs are
  registered except where `architecture.md` says they are combinational: ROMOE, ROMWE, BERR, VPA,
  the immediate (ROM/SWITCHES) half of DTACK, and the UDS/LDS gating inside WEU/WEL.
* Tri-state only on CPLD2's data bus and the open-drain pins (`pin = drive_low ? 0 : z`).
* Active-low pins carry a `_n` suffix. Internal copies are active-high.
* `board_params.vh` is included *inside* each module (its `localparam`s are illegal at file
  scope in Verilog-2001); the include guard is `undef`'d first so that several modules in one
  compilation unit all see the constants.

## Time base

All timing is on the grid of the fast clock (28.636 MHz, 34.92 ns): edges **E0..E7**, the
interval after En is **Fn**, eight fast clocks form one **slot** (4 CPU clocks, 279 ns, one
cycle of the colour subcarrier). CPLD1's phase counter `ph` holds n
during Fn, so "at En" is coded as `if (ph == n-1)`. `cpuclk = ~ph[0]` is high during
F0/F2/F4/F6: E0 is a CPU rising edge, S0 of a zero-wait cycle starting at E0 maps onto
S0=E0 ... S7=E7.

CPLD2 has its own counter `ph2`, loaded with 4 on the edge at which `latch` is sampled high
(LATCH is high only during F3), so it is locked to CPLD1 after the first slot (the testbench
asserts this on every clock).

## Per-edge schedule

| edge | `ph` before | CPLD1 | CPLD2 |
|---|---|---|---|
| **E0** | 7 | WE phase off, BUFEN off, IOCS off, DTACK(RAM/IO) off, RAMOE off. `serviced <= 1` if this slot serviced a cycle. H counter advances; DE for the new slot; HSYNC/VSYNC/V counter/VA reload at the appropriate slot. AUDSTEP and BURST for the new slot. | `pix <= lo` (second pixel; in the 640-wide mode the next nibble, as at E2 and E6). Write capture: if IOCS low and R/W low, latch D into the selected register (W1C for INTSTAT; AUDIO loads the PDM shifter). Read side effects: PS2DATA read clears PS2RDY and with it the hold on the keyboard's clock. |
| **E1** | 0 | `ma <= va` | |
| **E2** | 1 | RAMOE on if this slot fetches (`de`) | |
| **E3** | 2 | LATCH <= 1 | |
| **E4** | 3 | LATCH <= 0. `ma <= a[17:1]`. `va <= va+1` if fetching. **Decision**: `svc = AS low & (RAM or IO) & !serviced & !(write to AUDIO & audstep)`; `service <= svc`; DTACK <= svc; RAMOE <= svc & RAM & R/W (read). | `latch` sampled high: `ph2 <= 4`; `pix <= de ? d[15:8] : 0; lo <= de ? d[7:0] : 0` (640 wide: the first two nibbles into `pix`). In a slot CPLD1 marks with AUDSTEP the PDM shifter turns. |
| **E5** | 4 | if `service`: BUFEN on, IOCS on if IO | CPLD2 drives D combinationally while IOCS low & R/W high (F5..F7). |
| **E6** | 5 | if `service` & RAM & write: WE phase on. `weu_n = ~(we_phase & ~uds_n)`, `wel_n = ~(we_phase & ~lds_n)`. | |
| **E7** | 6 | nothing | |

Every fast edge (independent of phase): `serviced` clears and the overlay-clear bookkeeping
runs when AS is sampled high; soft-switch flops are set while AS is low in the SWITCHES
region with R/W low (idempotent, so "end of the write cycle" and "during the write cycle"
are the same thing).

### Cycle lengths by alignment (measured by the testbench)

| S0 at | serviced | CPU clocks | note |
|---|---|---|---|
| E0 | this slot | 4 | zero wait |
| E6 (previous slot) | this slot | 5 | DTACK (E4) seen at E5 |
| E2 | next slot | **7** | S2 is E4 itself, so AS falls after the decision |
| E4 | next slot | 6 | |

ROM, SWITCHES and overlay accesses take 4 clocks at any alignment (immediate DTACK).

### Timing as simulated

The testbench adds 7.5 ns to every CPLD1 output (including CPUCLK), 10 ns to the
transceivers, and models the SRAM and flash access times. Observed, the same with both sets
of CPU delays: SRAM write pulse 69 ns (>= 45), data valid to WE high 94 ns (>= 25), flash
write pulse 99 ns (>= 40), SRAM address stable across the whole WE pulse, no overlap of
drivers on either bus at any time during 129 ms of simulation (including the SRAM ->
transceiver hand-off at E4/E5 and the transceiver -> SRAM hand-off at E0/E2). The margins
worked by hand are in `docs/architecture.md` section 2; the tightest is AS reaching CPLD1
before the decision at E4.

## CPLD1 `cpld1_mmu` (parameter `SYNC_ACTIVE_LOW = 1`)

| signal | dir | description |
|---|---|---|
| `fclk`, `sysreset_n` | in | 28.636 MHz oscillator (GCLK pin), system reset (GCLR pin) |
| `a[23:1]`, `as_n`, `uds_n`, `lds_n`, `rw` | in | 68000 |
| `cpuclk` | out | `fclk` / 2, 14.318 MHz, to the 68000 |
| `dtack_n` | out | registered slot-aligned part OR combinational immediate part; released (high-Z) during DUART cycles by the register `dtack_rel` |
| `berr_n` | out | combinational: AS & unmapped & !IACK |
| `vpa_n` | out | combinational: AS & IACK (A23..A4 all ones) |
| `ma[16:0]` | out | SRAM word address bits 16..0: VA during F1..F3, CPU A17..A1 during F4..F0 (bits 18..17 come from CPLD2, same edges) |
| `ramoe_n`, `weu_n`, `wel_n` | out | SRAM strobes |
| `romoe_n` | out | combinational: AS & (ROM or overlaid RAM) & R/W; the flash chips' CE is tied low |
| `romwe_n` | out | combinational: AS & real ROM region & !R/W & (UDS or LDS): flash write strobe, both chips |
| `duartcs_n` | out | AS & DUART region, and not before four fast clocks have passed since it was last on (the 68681 wants 90 ns between selects; AS alone gives about 78) |
| `iocs_n` | out | to CPLD2, F5..F7 of a serviced I/O cycle |
| `bufen_n` | out | 74AHCT245 enable, F5..F7 of a serviced RAM/IO cycle |
| `latch` | out | F3 of every slot |
| `de` | out | fetch slot (slot < H_ACTIVE on line < V_ACTIVE), presented in the slot of the fetch |
| `hsync`, `vsync` | out | sync, active-low at the pin by default |
| `audstep` | out | high while CPLD2's audio register counts: the first `AUDIO_PWM_COUNT_SLOTS` (32) slots, 256 fast clocks, of each audio period of `AUDIO_PWM_PERIOD_SLOTS` (57), four periods a line, the first count of a line beginning in slot `AUDIO_PWM_FIRST_SLOT` (9; so one begins in slot 180, where HSYNC does). While it is high CPLD1 does not service a write to AUDIO |
| `burst` | out | high in the slots of the colour burst: `NTSC_BURST_SLOTS` (10) slots from `NTSC_BURST_START` (19) slots after the slot where HSYNC begins, not on the lines of vertical sync |

Decode (section 3 of the architecture doc) uses `*_DECODE_BITS` and `*_BASE` from the
parameters file. `overlay` is set by reset and cleared on the first AS rising edge after an
AS-low cycle whose address is in the real ROM region. While set, RAM-region accesses are
treated as ROM (immediate DTACK, ROMOE on reads, writes get DTACK but no ROMWE).

Video: `h` counts slots, advancing at E0; `v` counts lines, advancing at the slot where
HSYNC begins; `vact` tracks `v < V_ACTIVE`; `de` is set at the slot wrap (if `vact`) and
cleared when `h` reaches H_ACTIVE. VA reloads from the `page` flop when `v` wraps to 0. The
compare constants are the `NTSC_*` values of the parameters file (a 228-slot line, HSYNC in
slots 180..196); there is one television standard, and removing the PAL table and its switch
took CPLD1 from 111 macrocells to 106.

Reset state: `h=0`, `v=0`, `de=1`, `va=FB_PAGE0_WORD`, `overlay=1`, `page=0`,
all strobes inactive. The phase counter `ph` is not reset: it free-runs from
power-on, so CPUCLK keeps running while SYSRESET is asserted and the first slot after reset
starts at an arbitrary phase (CPLD2 picks the phase up from LATCH). Until 2026-11-22 `ph` was
held at 0 in reset, which stopped CPUCLK; the 68000 then came out of reset in an undefined
state about half the time on the first rev C3 board.

## CPLD2 `cpld2_io` (parameter `SYNC_ACTIVE_LOW = 1`)

| signal | dir | description |
|---|---|---|
| `fclk`, `sysreset_n` | in | |
| `a[3:1]`, `iocs_n`, `rw` | in | register select, I/O strobe from CPLD1, 68000 R/W |
| `latch`, `de`, `hsync`, `vsync`, `audstep`, `burst_in` | in | from CPLD1 |
| `d[15:0]` | inout | SRAM-side data bus; driven while `iocs_n` low and `rw` high |
| `ipl_n[2:0]` | out | registered, active-low encoded level |
| `luma[3:0]` | out | luminance DAC: bits 3..0 of the pixel on show (a whole nibble in the 640-wide mode) |
| `pixhi[3:0]` | out | bits 7..4 of the same register (the board's PIX4..PIX7): with `luma` the whole pixel byte, for the RP2354B to capture at the CPU clock; in the 640-wide mode the nibble that comes next, 0 with the last nibble of a word; 0 outside the active line |
| `chroma[2:0]` | out | registered; pins A, B, C through resistors of conductance a, b, a+b. No colour: (A, B, C) = (1, 1, 0). Burst: (w, ~w, w). Colour: (w, w, w), where w is bit 2 of `ph2 + hue` |
| `csync_n` | out | registered composite sync, low = sync: HSYNC xor VSYNC |
| `sd_dat3`, `sd_clk`, `sd_cmd`, `sd_dat0`, `sd_dat1`, `sd_dat2` | inout | native 4-bit SD bus (spec rev 7): open drain, driven low when the SDIO bit is 0, released when 1; a read of SDIO returns the six pin levels in the same bit positions |
| `link_clk` | inout | the link's clock, made by the RP2354B; open drain here, pulled low while a received byte waits to be read and at no other time |
| `link_dat` | in | the link's data |
| `a18`, `a19` | in | 68000 A18, A19 (spec rev 4) |
| `ma17`, `ma18` | out | SRAM word address bits 17..18: `{a19,a18}` loaded at E4 (LATCH high), `FB_PAGE_HI` loaded at E1 (`ph2 == 0`); the same edges at which CPLD1 loads `ma[16:0]` |
| `audio` | out | one pulse in each audio period, (value + 1) fast clocks wide, where value is the AUDIO register: high from the clock after the count passes 0xFF to the clock after `audstep` falls |
| `led[1:0]` | out | GPIO bits 4..3 |
| `nmibtn` | in | read in INTSTAT; high forces IPL 7 |

Registers (word offsets `IO_*_OFF`, bit positions `*_BIT`, all from the parameters file):
INTSTAT (flags + live pins; W1C on VBLANK, HSYNC, LINKERR), INTEN, SDIO, GPIO, LINKDATA,
AUDIO, ID (`ID_VALUE`, 0x6805). Reset values INTEN 0x0000 / SDIO 0x003F / GPIO 0x0000 /
AUDIO 0x0000 as in the spec. Address bits A4..A15 are not decoded (the register block is
mirrored). The USERIO register (byte offset 12) and the UIO pins were removed in spec rev 7
to make room for the SD lines; the offset reads 0 and ignores writes.

* **Interrupts**: VBLANK flag on the rising edge of the (positive-logic) VSYNC, HSYNC flag
  on the rising edge of HSYNC, LINKRDY on a completed frame from the RP2354B.
  `ipl_n` is the complement of the highest `IRQ_*_LEVEL` whose flag and enable are both set
  (computed as a max, so it follows the levels in the spec), or `IRQ_NMI_LEVEL` while the
  synchronised `nmibtn` is high. Flag set wins over a simultaneous clear.
* **The link's receiver** (glue revision 5; `spec/board.json`, `link`): the keyboard and the
  mouse are USB devices on an RP2354B, which sends what they do as bytes on two wires in
  the eleven-bit frame a PS/2 device sends, making the clock itself (20 kHz). Two-flop
  synchroniser on `link_clk` plus one more flop for falling-edge detection. Bit 0 is the
  start bit (must be 0), bits 1..8 data LSB first into `rx_sh`, bit 9 parity, bit 10 stop:
  `LINKRDY <= 1`, `LINKERR <= !stop`. Parity is not checked here (glue revision 3 on):
  LINKDATA reads the parity bit in bit 8 beside the byte, `rx_sh[9:1]`, and the host
  checks it. There is no holding register (it cost eight macrocells the video needed),
  and while LINKRDY is set CPLD2 drives `link_clk` low, so the RP2354B, which starts no
  frame while the wire is low, keeps its next byte until LINKDATA is read. The hold
  starts within three fast clocks of the stop bit's falling edge, while the sender itself
  still has the clock low, so the receiver sees no edge from it. The pin is driven from a
  flip-flop (`link_rel`), so it changes one fast clock after its cause and does not
  glitch. A 2-bit watchdog counts HSYNC rising edges since the last clock edge and
  aborts the frame after 3 (about 190 us), so a sender that restarts in the middle of a
  byte cannot leave the receiver out of step.
* **Nothing goes the other way on these wires.** The 68000 speaks to the RP2354B by writing
  LINKDATA: CPLD2 stores nothing and moves no pin, and the RP2354B hears the write on the
  bus. Glue revisions 2 to 4 had PS/2 sockets on this receiver (revision 4 a second port,
  chosen by `ps2_port`), with GPIO bits 0, 1, 6 and 7 driving the lines and INTSTAT bits
  4, 9 and 10 showing them. Those bits are gone: GPIO stores bits 2 to 5 only, and the
  three INTSTAT bits read 0.
* **Serial**: none. The 68681 DUART on the CPU bus does it (spec rev 2); CPLD2 takes the
  DUART's open-drain IRQ on `duart_irq_n`, synchronises it, shows it as INTSTAT.DUARTIRQ and
  encodes level 3 when INTEN.DUART is set.
* **Write-only control registers**: INTEN, GPIO and AUDIO read as 0 (the BIOS keeps shadows).
* **SD card lines** (spec rev 7): `sdio[5:0]` = {DAT2, DAT1, DAT0, CMD, CLK, DAT3} drive bits,
  reset 0x3F. Each pin is `sdio[i] ? 1'bz : 1'b0` (the open-drain idiom: the flop drives
  the 0 and its complement is the output enable, so pin and register share a cell) against the
  board's 10 k pull-ups to 3.3 V. Reading SDIO returns the six pin levels in the same bit
  positions, so the CPU sees the card's CMD responses and DAT3..0 data without a shadow; the
  wired-AND of host and card drive is what the pin shows. INTSTAT bit 8 (the old SDMISO) reads 0.
  Cost over rev 6 with USERIO removed: +4 macrocells net (123/128, 126/128 nodes).
* **Audio pulse** (board revision 2, 2026-11-28): `aud_sh[7:0]` is the AUDIO register and
  also the counter. A write loads it (at E0). While `audstep` is high it counts up on every
  fast clock, 256 times, so it ends where it began. `aud_pin` is set at the clock where the
  count is seen at 0xFF and cleared at the first clock with `audstep` low: high for
  (value + 1) clocks, 1 to 256, in a period of 456. There is no compare against a second
  register and no period counter: nine flip-flops in all (the shifter had eight). A write
  during a count would leave the register off by the counts already made, for good, so
  CPLD1 leaves such a write unserviced until `audstep` is low (`aud_wr` in `cpld1_mmu.v`,
  two macrocells). `audstep` changes at E0 only and the decision is taken at E4, so the
  write is loaded at the E0 that ends a slot in which `audstep` was low throughout: at
  the latest the very edge where the next count's `audstep` goes high, which CPLD2 does
  not see until the edge after. The reset value 0 gives pulses of one clock. CPLD2 has no
  counter for the periods: CPLD1's slot counter makes AUDSTEP (2026-11-27), which took six
  flip-flops out of this chip. Every readable
  bit costs a product term and a fan-in on the data-bus LAB.
* **Pixel path**: `pix` and `lo` as in the architecture doc (both zeroed when DE is low, so
  no `active` flop); pixels are 4 fast clocks each, upper byte first. With GPIO.HIRES,
  `pix` holds two nibbles (the one on show in bits 3..0) and the word moves up a nibble
  every second fast clock: three macrocells. All eight bits of `pix` are on pins (`luma`
  and `pixhi`), so the four upper flip-flops sit in the cells of pins 75, 76, 79 and 81.
* **Chroma, burst, sync** (spec rev 13): `cwave` is bit 2 of the 3-bit sum `ph2 + pix[7:5]`.
  `colour = pix[4] & ~hires & ~mono`. `burst = burst_in & ~mono`: CPLD1 times the window
  (and keeps it off the lines of vertical sync), and hue 0 is the burst phase because `pix`
  is 0 outside the active line. Three registered pins and CSYNC: three macrocells more
  than the eight RGB pins they replace, measured.

## Testbench

`tb_system` instantiates the two CPLDs, the bus master, two SST39SF040 flash lanes (512Kx8,
tACC 70, tOE 35, float 20 ns after OE; JEDEC program/erase/ID with datasheet busy times
and write-timing checks), two 512Kx8 SRAMs (AS6C4008-55: tAA 55, tOE 25, tHZOE 20, tWP 45, tDW 25),
and two 74AHCT245 (10 ns). The 19-bit SRAM address is `{ma18, ma17}` from CPLD2 and `ma[16:0]`
from CPLD1, both through the same pin delay. CPLD1 outputs pass through
7.5 ns delays before reaching anything (including CPUCLK, so the CPU/CPLD skew matches the
analysis in the architecture doc). The bus master samples DTACK/BERR/VPA and read data
through "setup" delays, i.e. a signal has to be valid that long before the sampling edge to
count. It has two sets of delays, chosen by the parameter `CPU_SLOW` of `tb_system`: slow
(strobes 55 ns after their clock edge, 20 ns of DTACK setup, 10 ns of data setup: slower
than any part the socket might hold, and the hard case for everything that must arrive
before an edge) and fast (30 ns, 10 ns, 5 ns: the "16 MHz" column of the M68000 User's
Manual). `make sim` runs the suite with each and then `tb_video`. The clock period
is taken from `OSC_HZ`.

Monitors running throughout:

* **Contention**: driver counts for the CPU bus (68000 write data, flash, transceiver A side)
  and the SRAM-side bus (SRAM, transceiver B side, CPLD2) using each model's drive flag; any
  overlap lasting >= 1 ns is an error. The byte halves are also required to agree.
* **Phase lock**: `u1.ph == u2.ph2` on every clock after the first slot.
* **MA18..17**: CPLD2's two address bits may only change at the E1 and E4 edges (the edges
  at which CPLD1 loads `ma[16:0]`), must equal `FB_PAGE_HI` after E1 and the CPU's A19..A18
  after E4; also counts the changes (non-vacuity).
* **Frame monitor**: slots per line, fetches per line, lines and VSYNC lines per frame,
  every fetch address against `page base + v*160 + h`.
* **Video pins**: when enabled, on every fast clock, the luminance pins against the word
  the SRAM models held when CPLD2 latched it (a byte per four clocks, or a nibble per two
  in the 640-wide mode), the PIXHI pins against bits 7..4 of the same byte (or the nibble
  that comes next), and the chroma pins against the pixel and the slot phase of the
  clock before (hue, saturation, MONO, HIRES).
* **Burst and sync**: on every line, the number of burst cycles (10, or none on a VSYNC
  line or with MONO) and the time of the first one after the leading edge of HSYNC; on
  every fast clock, CSYNC against HSYNC xor VSYNC.
* **SRAM model**: tWP, tDW, data X/Z at WE rise, address movement during WE low; tracks
  the minima seen.

Tests (all pass with both sets of CPU delays; the suite runs 140 ms of board time in ~45 s):

1. reset vector fetch through the overlay (4 clocks), write under overlay ignored (no ROMWE),
   overlay clears on the first E0xxxx access, RAM visible afterwards
2. RAM word/byte write/read at S0 = E0/E2/E4/E6 with write-data release 0 and 60 ns; cycle
   lengths 4/7/6/5; back-to-back 4-clock cycles
   (2b, spec rev 4) RAM above 256 KB: a word in each 256 KB quarter lands at the right
   19-bit SRAM word (no aliasing through MA18..17), top word 0xFFFFE and bytes 0xFFFFF /
   0x80000 at two alignments, an untouched word keeps its pattern, a write to framebuffer
   page 0 (0xED400) lands at `{FB_PAGE_HI, FB_PAGE0_WORD}`
3. ROM word/byte reads 4 clocks at every alignment; a stray write to ROM gets DTACK in 4
   clocks, one ROMWE pulse per lane (>= 40 ns), ROMOE high throughout, array unchanged
   (3b) flash: software ID on both lanes, program a word (busy status seen, reads back,
   neighbour untouched), sector erase (both lanes busy, 4 KB per chip erased, neighbours
   and the vector sector untouched), program after erase; no flash timing violations
4. BERR above RAM (0x100000), below ROM, above SWITCHES, at 0x800000; VPA for IACK; edges of
   regions (top of the 1 MB RAM and of the 1 MB ROM window mapped)
5. INTEN/GPIO/SDIO/ID read/write and reset values (SDIO reads 0x3F, the former USERIO offset
   reads 0 and ignores writes), GPIO resets to 0 and holds four bits (2 to 5), its bits 0, 1,
   6 and 7 are not stored and move no pin, the LEDs follow it, the link's wires are let go,
   INTSTAT live pins (bits 4, 8, 9, 10 and 12 read 0), IO mirror, IO cycle alignment, NMI
   button -> IPL 7
6. PAGE1 soft switch: first fetch of the next frame from `{FB_PAGE_HI, FB_PAGE1_WORD}` (all
   19 address bits checked), back to PAGE0
7. one full frame: 262 lines, 240 active lines of 160 fetches, 3 VSYNC lines, 228 slots
   per line, every fetch address correct, the luminance, PIXHI and chroma pins correct on
   every fast clock (part of line 5 written over the bus first), a 10-cycle burst at the right
   place on 259 lines and none on the 3 VSYNC lines, CSYNC; VBLANK/HSYNC flags, W1C, IPL
   levels 1 and 4
   (7b) GPIO.HIRES: a full frame of four nibbles a slot on the luminance pins with the next
   nibble on PIXHI, chroma pins
   steady in the picture, burst still there; GPIO.MONO: 24 lines with luminance as before,
   no chroma and no burst; colour and burst back when MONO is cleared
8. the link: a frame from a model of the RP2354B's sender -> LINKRDY, IPL 2, the clock wire
   held low (still held 300 us later, and not taken for a new frame); a write to LINKDATA
   takes nothing, lets nothing go and changes no register or pin; LINKDATA from the shifter,
   clock released and LINKRDY cleared by the read; the parity bit in LINKDATA bit 8, right
   or wrong, and no LINKERR for a wrong one; a stop bit of 0 -> LINKERR (W1C); truncated
   frame + silence -> watchdog resynchronises; two bytes sent one after the other, of which
   the second waits for the read of the first and both arrive whole
   (10b) AUDIO pulse: a monitor measures every pulse on the pin in fast clocks and requires
   (value + 1) for the value last written (or the one before, if the write was held), and
   the pin low outside the count; values 0xB1, 0xFF (256 clocks), 0x00 (one), 0x80; a value
   repeats without a write; AUDSTEP high 256 clocks, 57 slots a period, four periods a line;
   a write begun in a count is answered only after it (more than 200 clocks later) and sets
   the next pulse; a write between counts is not delayed; and 96 writes begun at each fast
   clock from 80 before a count's start to 16 after it, every one of which gives pulses of
   the old or the new width and nothing else (they take 4 to 135 CPU clocks)
   (10c) SDIO, spec rev 7: 0x00 drives all six card lines low, 0x3F releases them (pull-ups
   read high), a mixed pattern (0x2A) on the pins and read back, the card side pulling CMD and
   DAT0 low while the host has released them reads back as 0x33, host CLK low alone reads 0x3D
   (wired-AND)
9. DUART cycles (stub 68681 with open-drain DTACK 2.5 X1 clocks after CS, held 100 ns after
   it; the stub counts selects closer than 90 ns): DUARTCS, byte
   read/write data and RS, CPLD1 releases DTACK, A5..A15 mirror, no IOCS/BUFEN/ROMOE/ROMWE
   three DUART cycles in a row with the strobes negated late and asserted early (AS high
   for 58 or 78 ns): every select at least 105 ns after the last, all answered
10. DUART IRQ pin -> INTSTAT.DUARTIRQ, IPL 3 gated by INTEN.DUART
11. no contention events, no SRAM or flash timing violations, phase lock, MA18..17 edge/value
    checker clean and exercised, every driver exercised

`tb_video` drives CPLD2 alone with the spec's line timing on a ten-line frame and compares
the chroma pins with a model on every fast clock, in colour, in MONO and 640 wide. It also
checks what the whole-board bench does not: that hue code n leads the burst by n eighths of
a cycle, that the weighted mean of the chroma pins is the same in every state (so colour
does not move the luminance), and that each of the 256 audio values gives a pulse of
(value + 1) clocks ending with AUDSTEP and leaves the register at the value. It checks the
PIXHI pins in both widths and in the blanking, the hold of the link's clock, that a write
to LINKDATA does not end the hold, and that ID reads 0x6805.

The checks added with the link were tried against three deliberate faults in copies of
`cpld2_io.v` (2026-12-05): PIXHI wired one bit off, no hold of the clock, and a write to
LINKDATA stored in GPIO; each fails. The DUART spacing and the windows from CPLD1 were
tried against three on 2026-11-27 (no spacing, a burst on the VSYNC lines, audio steps of
the wrong length); each fails the suite. (Four more of that day were faults of the
two-port PS/2 receiver, which is gone.) The audio pulse and the hold were tried against five
(2026-11-28): no hold, the hold on the wrong register, a pulse one clock too wide, a count
one slot short, a pin that falls late; each fails the suite. The video and receiver checks were tried against eight deliberate faults in a copy of
`cpld2_io.v` (2026-11-27), and each fails the suite: nibbles in the wrong order, the burst a
slot late, CSYNC as an OR, the hue subtracted, no clock hold, a burst in MONO, a burst on
the VSYNC lines, chroma in the 640-wide mode.

## Synthesis and fitting

`make synth` runs yosys's generic `synth` and prints cell counts (`build/synth_*.log`).
`make fit` (or `./fit.sh <variant> <source> <top> [chparam...] -- <fitter options>`) runs the
real flow: yosys (hoglet67's atf15xx_yosys scripts: `read_liberty cells.lib`, `synth
-flatten -noabc`, `techmap`, `dfflibmap`, `abc`, `iopadmap`, `splitnets`, `write_edif
-lsbidx`) and then Atmel's `fit1508.exe` under wine. Results in `build/fit/<variant>.fit`
(read the whole file), `.pin` (pins actually used) and `.jed`.

Setup (once): `~/.local/src/atf15xx_yosys` with `vendor/` holding `fit1508.exe`,
`aprim.lib` and `atmel.std` from a ProChip Designer installation (the WinCUPL fitters lack
`aprim.lib`); a win32 wine prefix `~/.wine_atf` with `vcrun6sp6`. Two fitter quirks that
`fit.sh` works around: it writes a scratch file and looks for `atmel.std` at the **root of
the current drive**, so the workspace is `~/.wine_atf/drive_c/m68k_fit` (`build/fit` is a
symlink to it) with `atmel.std` copied in; and a missing `.pin` file makes it exit silently.
Only run one fit at a time. `docs/atf15xx.md` is the guide to reading `.fit` files and to
what costs what on this part.

### Results

Current design (spec rev 14, board revision 2: 28.636 MHz, video without an encoder, no
PAL, the link to the RP2354B), `-preassign keep` with the pin blocks in the sources, JTAG on,
power_reset on, TDI/TMS pull-ups on (CPLD1 also xor_synthesis), fitted 2026-11-28 (CPLD2
again 2026-12-05, with the link's receiver and the pixel byte on pins):

| chip | pass | macrocells | flops | foldbacks | nodes+FB | PTs | worst LAB fan-in | I/O pins |
|---|---|---|---|---|---|---|---|---|
| `cpld1_mmu` | 2 | **115 / 128** | 74 | 17 | 131 | 415 | 36 / 40 | 64 / 64 (incl. 4 JTAG), and all four dedicated pins |
| `cpld2_io` | 2 | **125 / 128** | 80 | 9 | 134 | 428 | 38 / 40 | 64 / 64 (incl. 4 JTAG), and three of the four dedicated pins |
| `cpld2_io` with two PS/2 ports and four pixel bits on pins (until 2026-12-05) | 2 | 125 / 128 | 86 | 27 | 152 | 380 | 39 / 40 | 62 / 64 |
| `cpld2_io` before the audio input (until 2026-11-29) | 2 | 121 / 128 | 83 | 21 | 142 | 357 | 37 / 40 | 60 / 64 |
| `cpld1_mmu` with eight audio step pulses a line and no hold (until 2026-11-28) | 1 | 113 / 128 | 74 | 15 | 108 | 385 | 36 / 40 | 64 / 64 |
| `cpld2_io` with the pulse-density audio shifter (until 2026-11-28) | 2 | 126 / 128 | 82 | 7 | 133 | 433 | 36 / 40 | 60 / 64 |
| `cpld1_mmu` before it timed the audio steps and burst and spaced the DUART selects | 2 | 106 / 128 | 69 | 10 | 115 | 369 | 34 / 40 | 64 / 64 |
| `cpld2_io` with one PS/2 port and its own step counter | 1 | 119 / 128 | 82 | 36 | 151 | 369 | 34 / 40 | 57 / 64 |
| `cpld2_io` with PS/2 parity checked in the chip (until 2026-11-27) | 1 | 121 / 128 | 83 | 34 | 151 | 369 | 34 / 40 | 57 / 64 |
| `cpld1_mmu`, rev C3 (PAL table and switch) | 5 | 111 / 128 | 71 | 13 | 124 | 396 | 36 / 40 | 64 / 64 |
| `cpld2_io`, rev C3 (RGB332, PS/2 holding register) | 1 | 123 / 128 | 84 | 14 | 126 | 365 | 36 / 40 | 58 / 64 |
| `cpld2_io` rev 5/6 (SPI SD, USERIO) | 1 | 119 / 128 | 85 | 15 | 127 | 369 | 28 / 40 | 60 / 64 |
| `cpld2_io` before rev 5 (no PDM) | 1 | 107 / 128 | 73 | 9 | 107 | 322 | 28 / 40 | 60 / 64 |

**Both chips have pin blocks from a free placement (2026-11-27); nothing is where it is on
rev C3.** CPLD1 gained two outputs (AUDSTEP, BURST) and has no spare pin of any kind: two
address inputs (A3, A14) are on its input-only pins. CPLD2 gained four pins (the two from
CPLD1 and port B's clock and data) and had four spare (45, 75, 76, 77).

**The audio input (2026-11-29) took two of them and four macrocells.** AIN_CMP, the
comparator's output, is on pin 45 and AIN_RAMP, the ramp capacitor's open-drain pin, on 77;
75 and 76 are spare. The rest of the pin block did not move. The logic is three flip-flops
(AUDCTL.REC, the comparator synchronised, and `run`, which is also the ramp pin's output
enable) and a read path for the AUDIO register. **Where the record bit is taken from the
data bus decides whether the chip fits with its pins kept:** from D3, D4 or D5 it does, and
from D0, D1, D2, D6, D7 or any of D8 to D15 it does not (tried as a bit of GPIO, of INTEN
and of a register of its own; it is AUDCTL bit 4). This is the same kind of hazard as the
ID constant (`docs/atf15xx.md`): the bit's product term has to reach a block whose inputs
are nearly all in use (worst fan-in is now 39 of 40).

**The link (2026-12-05) took the last two pins and freed six flip-flops.** With the PS/2
sockets gone, CPLD2 lost port B's two pins, the port flag, the four GPIO bits that drove
PS/2 lines and three bits of INTSTAT's read path, and gained PIX4..PIX7 (bits 7..4 of the
pixel register) on pins 75, 76, 79 and 81: the two that were spare and port B's two. The
receiver's clock and data stay on 37 and 80, and no other pin moved. The macrocell count is
the same, 125, because a flip-flop that drives a pin has to sit in that pin's cell, and the
four upper pixel bits were buried before; flip-flops fell from 86 to 80 and foldbacks from
27 to 9. A trial copy with other signal names fitted at 124, so one cell either way is the
fitter's ordering and not the logic. **CPLD2 now has no spare I/O pin**; one dedicated
input (pin 84, OE1) is unused, and three macrocells are free.

**CPLD2 was at 121 of 128** when the audio became a pulse (2026-11-28), with the pin block
of 2026-11-27 kept. Before that it was at 126 and full: it fitted repeatably (pass 1 free,
pass 2 with the pins fixed, worst fan-in 36) but a scratch copy with one more flip-flop did
not fit with its pins fixed. How much of the seven cells now free can be used with the pins
fixed has not been tried; pins cannot move once the board is drawn.

For the record, the one-port CPLD2 of earlier the same week, with the rev C3 pins kept for
every unchanged signal, was at the fitter's limit:

| CPLD2 pin block | result |
|---|---|
| rev C3 pins, the eight video pins left for the fitter to choose | fits on pass 2 (fan-in 38 / 40 in four blocks); it chose CSYNC 18, CHROMA2 48, LUMA 49-52, CHROMA0 60, CHROMA1 61 |
| the same placement written into the block | **does not fit** ("Fuse mapping fail" on pass 2), so that result cannot be kept |
| rev C3 pins, all eight video pins on the old RGB pins (34, 45-52) | does not fit |
| rev C3 pins, LUMA 49-52, CHROMA 45, 46, 48, CSYNC 18 | fits on pass 1, fan-in 39 / 40 in five blocks, 40 foldbacks |
| free placement, harvested, and fitted again with that block (the one in the source) | fits on pass 1 both times, fan-in 34 / 40 at most, 34 foldbacks, 4 cascades |

The free placement is the one with room left, and the board is laid out again for revision
2 in any case. The fourth row is the fallback if the layout wants CPLD2's pins where they
were. (That table was measured with parity still checked in the chip, at 121.)
`docs/atf15xx.md` says to aim for 120 macrocells or fewer; the one-port chip was at 119,
and the two-port chip is past that on purpose. The
fitter's summary counts 17 of 16 cells in one block in some of these fits and more "nodes"
than cells; the block in question has a cell that carries both a pin and a buried register
(as CPLD1 has had since 2026-11-23), and the JED is written.

The pin blocks are **proposed**: nothing on a board depends on them until revision 2 is
drawn; re-harvest if routing wants pins moved, then re-verify with `pins.py check`.
`hdl/pins_<chip>.json` maps board signal names to pin numbers for the schematic.
`kicad/board.py` still draws the rev C3 board and names nets that are gone (`CLK24`,
`PALJMP`, the RGB pins): it has to be converted before it runs again.

What the video of spec rev 13 cost in CPLD2, measured by fitting copies (2026-11-24 to
26, free placement): the rev C3 chip 123; without the PS/2 holding register 115; with
chroma, burst and composite sync in place of the RGB pins 118; with the 640-wide mode 121;
with parity left to the host 119 (the fit of 2026-11-27, pins unchanged).

History of the rev C3 design, for the record. Spec rev 4 (2x AS6C4008 = 1 MB) needed two
more SRAM address lines; CPLD1 had no pin left, so CPLD2 drives MA18..MA17 from A19..A18:
+3 macrocells, +4 I/O. Spec rev 5 (2026-10-21) added the 8-bit PDM audio shifter to CPLD2:
+12 macrocells, +12 flops. Spec rev 7 (2026-10-21, rev C board) moved the SD card to its
native 4-bit bus: six open-drain lines with read-back in place of the four SPI pins, and
USERIO/UIO removed to pay for it, 123/128. Spec rev 3 added ROMWE (flash write strobe) to
CPLD1 on its last free I/O (pin 50) and widened the ROM window to 1 MB; with the pin block
kept the fitter needed pass 2, and after the DTACK fix of 2026-11-23 pass 5. The pin
numbers of those revisions are in the file at the tag `rev-c3`.

Ladder that led to the split between the chips (free placement, same strategies), for the
record:

| variant | pass | macrocells | flops | foldbacks | nodes+FB | PTs | worst LAB fan-in |
|---|---|---|---|---|---|---|---|
| `cpld1_mmu`, rev 1 (no DUARTCS) | 1 | 98 / 128 | 70 | 18 | 102 | 362 | 27 / 40 |
| `cpld2_io` rev 1, HW_TX=1 (107 flops) | - | refused ("design is large") | | | | | |
| `cpld2_io` rev 1, HW_TX=0 | fail | grouping fail at 125 | 88 | 70 | 195 | | 40 |
| rev 1 restructured (no TX, write-only ctrl regs, slot-tick UART, sentinel PS/2) | 1 | 127 / 128 | 99 | 32 | 159 | 357 | 39 / 40 |
| ... minus ID register | 1 | 127 | 99 | 32 | 159 | 353 | 39 |
| ... minus ID, USERIO | 1 | 126 | 95 | 14 | 131 | 421 | 36 |
| ... minus ID, USERIO, LED1 | 1 | 125 | 94 | 14 | 130 | 416 | 36 |
| ... minus ID, USERIO, LED1, DE/VSYNC pin bits | 1 | 125 | 94 | 14 | 130 | 414 | 35 |
| byte-wide registers on D7..D0 (all features) | fail | grouping fail at 124 | | 28 | 152 | | 40 |
| PS/2 receiver removed (clock-edge interrupt instead) | 2 | 105 / 128 | 76 | 11 | 116 | 343 | 27 |
| serial receiver removed (external UART) -> chosen | 1 | 104 / 128 | 70 | 8 | 103 | 309 | 29 |
| both removed | 1 | 79 / 128 | 47 | 4 | 74 | 236 | 25 |

Reading: 127/128 "fits" but is not shippable (docs/atf15xx.md: aim for <= ~120 with no LAB
above ~36 fan-in). Removing the small features buys 2 cells because the fitter spends freed
cells converting foldbacks into nodes. Only the frame engines matter; byte-wide registers
made it worse (eight pins carrying six sources each exceed one LAB's fan-in).

CPLD1 pins: 27 inputs + 35 outputs = 62 signals on the 60 regular I/O and the two input-only
pins (none spare), plus `fclk` on GCLK1 and `sysreset_n` on GCLR. CPLD2: 17 inputs, 24
bidirectional, 20 outputs = 61 signals on the 60 regular I/O and one input-only pin (A19 on
pin 2; no I/O spare, pin 84 unused), plus `fclk` and `sysreset_n`.

### Flow to the device

1. `make fit` (pin blocks `//PIN: net : pin` in the sources, `-preassign keep`); `make
   pins-check` confirms the fitter honoured them. `fit.sh` refuses a fit that uses a foldback
   node complemented or leaves a pin's enable at constant 0 (`MIS-FIT`; `docs/atf15xx.md`
   section 3.6).
2. JED -> SVF: `make svf` (`prjbureau`'s `util.fuseconv`; set `PRJBUREAU` to its checkout).
   Output is `build/fit/cpld1_mmu.svf` and `build/fit/cpld2_io.svf`.
3. Program through the JTAG header with the FT232H (UM232H) and OpenOCD. The chain is header
   TDI -> U6 (CPLD1) -> U7 (CPLD2) -> header TDO, two TAPs of IR length 10, ID 0x0150803f:
   `make jtag-scan`, then `make flash-cpld1` (U6, tap1) and `make flash-cpld2` (U7, tap0). These
   are the commands Griffin's `cpld/Makefile` uses (two `jtag newtap ... -irlen 10` lines and
   `svf FILE -tap tapN.tap`). OpenOCD's tap0 is the chip nearest TDO, so U6 is
   tap1: confirmed on the first rev C3 board (12 MHz CPUCLK after programming CPLD1 into tap1). The SVF files can be built on one machine and
   copied into `build/fit/` on the one with the adapter. Keep JTAG
   enabled so the parts stay reprogrammable in circuit.

**These images are for board revision 2 and must not go into a rev C3 board**: CPLD2's
pins are all in different places, so its outputs would drive against other chips. The
rev C3 images are built from the tag `rev-c3` (or the branch `rev-c3-bringup`). The chain
order and the tap numbers above are rev C3's and have to be confirmed again on the new
board.
