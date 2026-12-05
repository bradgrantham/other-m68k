# other-m68k architecture and bus timing

This document is the contract between the glue logic (hdl/), the emulator (emu/) and the
firmware (fw/). Addresses, register bits and timing constants come from `spec/board.json`;
this file explains the mechanism. If the two disagree, fix the spec and regenerate.

## 1. Block diagram

```
             28.636 MHz osc (8 x the NTSC colour subcarrier): FCLK
                     |
   +-----------------v------------------+        +-----------------------------+
   |  CPLD1  "MMU"  (ATF1508AS)         |        |  CPLD2  "I/O + shifter"     |
   |  /2 -> CPUCLK (14.318 MHz)         | LATCH  |  (ATF1508AS)                |
   |  decode, overlay, DTACK/BERR/VPA   |------->|  video word latch -> LUMA0..3, CHROMA0..2, CSYNC --> resistors --> composite
   |  SRAM addr mux + video counter     | DE,HS, |  interrupt ctrl -> IPL0..2  |
   |  H/V timing -> HSYNC,VSYNC, and    |  VS,   |  link rx (RP2354B), DUART   |
   |  AUDSTEP, BURST for CPLD2          |AUDSTEP,|  IRQ -> IPL                 |
   |  soft switches (page)              | BURST  |  SD / GPIO / LED / audio    |
   |  DUARTCS                           |        |  MA17..18 <- A18..19 / FB   |
   +---+---------------+----------------+        +------+------------+---------+
       |A1..A23,AS,     |MA0..16, RAMOE, WEU/WEL         | D0..D15    | MA17..18
       |UDS,LDS,RW      |                                | (SRAM-side bus)
   +---+------+     +---v----------------+    +----------+-----+
   |  68000   |     | 2x AS6C4008 SRAM   |====| 2x 74AHCT245   |==== CPU data bus ==== 2x SST39SF040 flash
   | 14.3 MHz |==== | 1 MB (SRAM-side    |    | (BUFEN, dir=RW)|                  \== 68681 DUART (D0..D7) -> serial
   +----------+     |  bus)              |    +----------------+
                    +--------------------+
```

Two data buses:

* **CPU bus**: 68000, the two flash chips, the 68681 DUART (low byte only), A-side of the transceivers.
* **SRAM-side bus**: SRAMs, CPLD2, B-side of the transceivers.

The transceivers are enabled only during the CPU half of a slot for RAM and I/O cycles, so
the video fetch (SRAM -> CPLD2) never shares wires with the CPU driving write data or the
flash chips driving read data. This is what makes 14.3 MHz with 55-70 ns parts close cleanly.

**SRAM address (spec rev 4, 1 MB = 2x 512Kx8).** The 19-bit word address is split between
the CPLDs because CPLD1 ran out of pins: CPLD1 drives MA16..MA0 (A17..A1 or the video
counter), CPLD2 drives MA18..MA17. Both run from the same fast clock and load on the same
edges: at E4 CPLD2 loads the CPU's A19..A18 while CPLD1 loads A17..A1; at E1 CPLD2 loads
`FB_PAGE_HI` (the fixed address bits 19..18 of both framebuffer pages) while CPLD1 loads the
17-bit video counter. The two framebuffer pages therefore sit in the same 256 KB quarter,
the top one (0xDA800 and 0xED400), which leaves 0x008000-0xDA7FF (842 KB) contiguous for
user programs. Nothing in the timing analysis below changes: the extra bits have the same
clock-to-output as CPLD1's and the SRAM sees one address change per edge.

## 2. Clocks and the slot

The oscillator is 28.636 MHz, eight times the NTSC colour subcarrier: the **fast clock**
(FCLK). CPLD1 divides it by two and drives the 68000's CLK pin, 14.318 MHz. Everything is
described on the fast-clock grid. Edges are **E0..E7** (34.92 ns apart); the interval after
edge En is **Fn**. Eight fast clocks form one **slot** = 4 CPU clocks = 279.4 ns, which is
also exactly one cycle of the colour subcarrier: the slot phase the two CPLDs count is the
subcarrier phase in steps of 45 degrees, and section 4 makes the colour from it.

CPU clock C0 = F0+F1, C1 = F2+F3, C2 = F4+F5, C3 = F6+F7. CPU rising edges are E0, E2, E4,
E6. A zero-wait 68000 bus cycle starting at E0 has S0 at E0, S1 at E1, ... S7 at E7:

| state begins at | S0 | S1 | S2 | S3 | S4 | S5 | S6 | S7 | next S0 |
|---|---|---|---|---|---|---|---|---|---|
| edge | E0 | E1 | E2 | E3 | E4 | E5 | E6 | E7 | E0' |
| ns | 0 | 34.9 | 69.8 | 104.8 | 139.7 | 174.6 | 209.5 | 244.4 | 279.4 |

The CPU is a 16 MHz part (MC68HC000P16) run at 14.318 MHz; a 12.5 MHz part is outside its
rating at this clock, which needs an 80 ns cycle and 35 ns halves (`docs/rev2-plan.md`,
"Enabling 12 MHz parts"). 68000 facts used below are from the M68000 User's Manual, ninth
edition, section 10, the "16 MHz" column (cycle 60 to 125 ns, each half 27 to 62.5 ns):
address valid <= 30 ns after the S1 (clock-low) edge (#6); AS and DS asserted 3..30 ns after
their state edge (#9; read: DS at S2, write: DS at S4); AS/DS negated <= 30 ns after the S7
edge (#12); write data valid <= 30 ns after the S3 edge (#23) and held 15 ns after AS/DS
negate (#25); asynchronous inputs DTACK/BERR/VPA need 5 ns setup to the sampling falling
edge (#47; one of the manual's three tables prints 10) and are sampled at S4->S5 (E5 for a
cycle starting at E0) and every following falling edge while waiting; read data needs 5 ns
setup to the S6->S7 falling edge (#27) and 0 ns hold (#29); DTACK must be negated within
110 ns of AS negating (#28); RESET and HALT must be held 100 ms at power-up, and the clock
"should not be gated off at any time". The CPLDs are -7 parts with fast outputs: 4.5 ns from
clock to pin and 6 ns of set-up at a pin; the figures below allow 7.5 ns for clock to pin,
and the CPU's own clock lags the CPLD's internal edge by that much too. The whole-board
simulation is run twice, with strobes as slow as 55 ns and 20 ns of DTACK setup (slower than
any part the socket might hold) and with the manual's figures; both pass (`hdl/README.md`).

### Slot schedule

| edge | CPLD1 action |
|---|---|
| E0 | WEU/WEL off, BUFEN off, IOCS off, DTACK(RAM/IO) off, RAMOE off (it was on for a CPU read). "Serviced" latch set if a cycle was serviced. |
| E1 | MA16..0 <- video address (VA); CPLD2: MA18..17 <- FB_PAGE_HI. |
| E2 | RAMOE on (video read) in fetch slots (DE); blanking slots skip the read. |
| E3 | LATCH <- 1 (tells CPLD2 to capture at E4). |
| E4 | LATCH <- 0. MA16..0 <- CPU address A1..A17; CPLD2: MA18..17 <- A18..A19. VA <- VA+1 if fetching. RAMOE stays on only if this slot services a CPU **read** of RAM, else off. **Decision point**: if AS is low, the address decodes to RAM or I/O, and this cycle has not been serviced, service it this slot: DTACK on. One exception: a write to the AUDIO register is not serviced while AUDSTEP is high (section 4, Audio). |
| E5 | If servicing: BUFEN on (direction from R/W), IOCS on (if I/O). |
| E6 | If servicing a write to RAM: WEU on if UDS low, WEL on if LDS low (gated combinationally by UDS/LDS, bounded by phase F6|F7). |
| E7 | nothing. |

CPLD2 on the same grid (its phase counter is synchronised by LATCH, which is high only
during F3): at E4 capture D and DE; at E0 capture D into a register if IOCS and write.

### Why this works (margins at 14.318 MHz, AS6C4008-55 SRAM, 70 ns flash, 74AHCT245)

Times are ns from E0 of the slot. SRAM: tAA 55, tOE 25, tHZOE 20, tWP 45, tDW 25.

* Video read: MA valid at E1+7.5 = 42; OE at E2+7.5 = 77. Data valid at
  max(42+55, 77+25) = 102 ns. CPLD2 captures at E4 = 140. **Margin 37 ns.**
* OE off at E4+7.5 = 147 -> SRAM Hi-Z by 167. BUFEN low at E5+7.5 = 182 and the transceiver
  drives 8 to 10 ns later. **Margin 15 to 25 ns.**
* CPU read: MA <- CPU at E4 (147), data at 202 + 10 (transceiver) = 212; CPU samples at E7
  (+7.5 clock lag) - 5 setup = 247. **Margin 35 ns** (30 with 10 ns of setup).
* CPU write: WE low from E6+7.5 = 217 to E0'+7.5 = 287 -> tWP 70 ns (>= 45). Data reaches
  the SRAM when the transceiver turns on, 192 ns -> tDW 95 ns (>= 25). Address changes to VA
  at E1' -> tWR 35 ns. CPU holds data >= 0 ns after E0 and the transceiver adds 10 ns ->
  tDH >= 10 ns (>= 0). The simulation measures tWP 69 and tDW 94.
* UDS/LDS for a write assert at S4: for a serviced cycle S4 is at E4 at the latest, so they
  are low by 177 ns, before the E6 WE gate (210). **Margin 32 ns.**
* The decision at E4: a cycle with S0 at E0 has S2 at E2 (70) and AS low by 70 + 7.5 + 30
  = 107, against E4 at 140. **Margin 32 ns, less CPLD1's set-up time; this is the tightest
  one.** (It was 36 ns at 12 MHz. A cycle that misses is serviced in the next slot.)
* AS is asserted no earlier than 3 ns after the CPU's clock edge, which itself lags the
  CPLD's edge, so a cycle whose S2 falls exactly on E4 is always sampled "AS high" at that
  E4 and serviced in the next slot: the decision is deterministic, never a race.
* DTACK for a serviced cycle: asserted at E4+7.5 = 147, sampled at E5 + 7.5 = 182 less
  5 or 10 ns of setup (the manual prints both). **Margin 25 to 30 ns.**
* ROM read: the flash chips' CE is tied low, so the only read strobe is ROMOE = region & AS
  & R/W, combinational. Address valid by 72 ns (S1 + 7.5 + 30), AS low by 107 (S0 at E0) ->
  data by max(72 + 70 tACC, 107 + 7.5 + 35 tOE) = 150 ns, sampled at 247. **Margin 97 ns,
  and 67 ns with the slowest strobes the simulation uses**, so the 70 ns flash needs no
  wait state at any phase; the flash only ever drives the CPU bus (ROMOE is high whenever
  R/W is low).
* ROM write (flash programming): ROMWE = real-ROM region & AS & !R/W & (UDS | LDS),
  combinational, so it follows the data strobes: low from S4 + 45 ns, high 45 ns after the
  S7 edge -> tWP about 105 ns (>= 40; the simulation measures 99 with its slow strobes).
  Write data is valid from S3 + 37.5, i.e. about 40 ns before WE falls and 147 ns before it
  rises (tDS >= 40); the 68000 holds it after DS negates (tDH 0). The address is stable from
  S1 to after S7 (tAH 30 after the WE falling edge). ROMOE is high throughout because R/W
  is low, so the chips never drive against the CPU's write data. The immediate DTACK makes
  it a 4-clock cycle.
* Transceiver B-side stops driving 22 ns after E0; next video OE at E2 (77 ns after E0).

### Alignment (the "cycle stealing" cost)

A RAM or I/O cycle is serviced in the first slot whose E4 (140 ns) finds AS already low.
Because AS asserts at most 37.5 ns after the S2 edge (7.5 clock lag + 30):

| S0 at | AS low by | serviced at | cycle length |
|---|---|---|---|
| E0 | 107 (this slot) | this slot | 4 clocks (zero wait) |
| E6 of previous slot | 38 (this slot) | this slot | 5 clocks (DTACK at E4 is first seen at E5) |
| E2 | 177 (after E4) | next slot | 7 clocks (S4 began at E6; DTACK at E4' is first seen at E5') |
| E4 | 247 | next slot | 6 clocks |

Every serviced cycle ends at E0, so after the first RAM or I/O access the CPU is realigned to
the slot. 68000 bus cycles then start on even CPU clocks relative to each other (cycles are 4
clocks, internal operations come in 2-clock units), so in steady state RAM accesses cost 4 or
6 clocks; the odd-phase cases (E2, E6) occur only once, coming out of reset. The TAS instruction (read-modify-write with AS held low) is not supported on RAM/IO: the serviced flag would block its write half, so firmware must not use TAS. ROM accesses
always take 4 clocks. Expect code in ROM with data in RAM to run roughly 10%
slower than an unshared system, code in RAM 15-25%. The video fetch itself never costs the
CPU a slot.

DTACK for a serviced cycle is asserted at E4 and recognised at the E5 falling edge, so S6
lands at E6 and the cycle ends at E0 regardless of where S0 was. During waits the CPU just
sits in S4 with the address and (for writes) data stable, which is what the schedule needs.

## 3. Address decode (CPLD1)

| region | condition | DTACK | notes |
|---|---|---|---|
| RAM 0x000000-0x0FFFFF | A23..A20 = 0 | slot-aligned | 1 MB, overlaid by ROM at reset |
| ROM 0xE00000-0xEFFFFF | A23..A20 = 1110 | immediate | reads: ROMOE; writes: ROMWE pulse to both flash chips (JEDEC command protocol, see below) |
| IO 0xF00000-0xF0FFFF | A23..A16 = 0xF0 | slot-aligned | CPLD2 registers, A1..A3 select. A write to AUDIO (A3..A1 = 5) waits while the audio register counts: up to 32 slots |
| SWITCHES 0xF10000-0xF1FFFF | A23..A16 = 0xF1 | immediate | write performs action; A1..A2 select |
| DUART 0xF20000-0xF2FFFF | A23..A16 = 0xF2 | **from the DUART** | DUARTCS asserted; byte registers at odd addresses, A1..A4 -> RS1..RS4 |
| IACK | A23..A4 all 1 (and FC=7, not checked) | VPA instead | autovector |
| anything else | | **BERR** | bus error exception |

**Overlay**: a flip-flop set by SYSRESET. While set, the RAM condition is treated as ROM
(reads return flash contents, flash address = A1..A19; writes get DTACK but no ROMWE). It clears when AS rises at the end
of any cycle whose address is in the real ROM region. The reset vector's initial PC must
therefore point into 0xE0xxxx, and nothing else is required of software. The RESET
instruction does not reset the CPLDs, so the overlay does not come back under software.

**BERR** is asserted combinationally (AS & unmapped & !IACK) so the CPU sees it at its first
DTACK sample. The firmware's bus-error handler prints the faulting address.

**DTACK sharing**: DTACK is an open-drain bus with a 4.7 k pull-up. CPLD1 drives it (low,
then high again at the end of the cycle) for RAM, ROM, IO and SWITCHES cycles and releases it
(high-Z) during DUART cycles; the 68681's open-drain DTACK answers those
cycles, about 2-3 of its 3.6864 MHz clocks after DUARTCS (the CPU simply waits). The release
is a register: "AS low in the DUART region" sampled on every fast-clock edge, so the pin lets go
up to one fast-clock period (35 ns) after DUARTCS falls, long before the 68681 answers, and CPLD1
drives DTACK high again within about 45 ns of AS rising. Two limits of the 68681 are close at
this clock (its data sheet of September 1985). It may hold DTACK low for 100 ns after chip
select ends, and the 68000 wants it gone within 110 ns of AS: 2.5 ns to spare after CPLD1's
delay. And it wants chip select high for 90 ns between cycles, where two DUART cycles in a
row (`bset`, `or.b`, `movep`, a move between two of its registers) leave AS high for only
about 78 ns. **CPLD1 therefore spaces the selects**: DUARTCS does not come on until four fast
clocks have passed since it was last on (105 to 140 ns), and the CPU waits that much longer
for the 68681's DTACK. A select that follows any other kind of cycle is not delayed. (The enable was combinational until
2026-11-23; the fitter mis-built it and CPLD1 fought the 68681. See hdl/STATUS.md.) The DUART
sits on the CPU bus (D0..D7), so BUFEN stays off and the video fetch is undisturbed.

**Soft switches** (0xF10000 + 2n): decoded from A1..A2 on a write; one flip-flop, PAGE, which
takes effect when VA is reloaded at the start of the frame. (The NTSC and PAL switches at
offsets 4 and 6 went with PAL in spec revision 13; writes there do nothing.)

**Flash programming**: the two SST39SF040 (512K x 8, one per byte lane, CE tied low) are
written through the JEDEC command sequence described in the `flash` section of
`spec/board.json` (constants `FLASH_*` in `generated/hw.h`): every command is a word write,
so both chips see it at once, and chip byte address N is CPU address ROM_BASE + 2N. The
glue adds nothing but the ROMWE strobe; the unlock sequence is the only write protection.
While a program or erase is in progress the chips return status instead of data, so the
routine that issues the commands runs from RAM with interrupts masked (the vector table and
the handlers live in ROM), and the NMI button must not be pressed meanwhile. The BIOS
image occupies the first 256 KB of the window (`ROM_IMAGE_SIZE`) and the remaining 768 KB
hold the FAT12 volume the BIOS mounts as drive C: (written through the same command sequence,
one 8 KB sector at a time from a RAM-resident routine, spec `flash.volume_desc`); the TL866
programs blank chips with the even/odd images of the whole window for the first boot, after
that `flash` in the monitor rewrites the BIOS image in place and leaves C: alone.

## 4. Video (CPLD1 counters, CPLD2 pixel path)

There is no encoder chip (spec revision 13). CPLD2 makes luminance, chroma and sync on
eight pins, and resistors sum them into the composite output. NTSC only: the colour comes
from the slot phase, which is the subcarrier phase only at this clock and line length.

* H counter counts **slots** 0..227, advancing at E0: a line is 228 subcarrier cycles,
  15,700 Hz. Slots 0..159 are active (DE high, fetch), then front porch (20 slots), sync
  (HSYNC high, 17 slots, 4.75 us) and back porch (31 slots), which centres the picture.
* V counter counts lines 0..261, advancing at the slot where HSYNC begins. Lines 0..239
  active. VSYNC high for the spec'd lines. VA reloads with the selected page base (as a word
  address, A1..A17) at the start of line 0 (the first active line; blanking lines never fetch).
  Address bits A19..A18 of every fetch are `FB_PAGE_HI`, driven by CPLD2 (section 1), so both
  pages must lie in the same 256 KB quarter; `tools/gen.py` checks this.
* DE is presented to CPLD2 **in the slot of the fetch** (so that CPLD2 captures data and DE
  together at E4). CPLD2: at E4 with LATCH high: `pix <= DE ? D[15:8] : 0; lo <= DE ?
  D[7:0] : 0` and at E0: `pix <= lo`. Each pixel is therefore 4 fast clocks = 139.7 ns
  (7.16 MHz); 320 pixels fill 44.7 us, 85% of the standard active line.
* **The pixel byte** is hue (bits 7..5), saturation (bit 4), luminance (bits 3..0).
  LUMA3..0 are `pix[3:0]`, straight to a resistor DAC.
* **Chroma** is a square wave at the subcarrier frequency: bit 2 of (slot phase + hue), so
  hue n leads hue 0 by n eighths of a cycle. It leaves on three pins through resistors of
  conductance a, b and a+b, driven so that every state has the same mean and switching
  colour on and off does not move the luminance: no colour (1, 1, 0), nothing toggling;
  burst (w, ~w, w), amplitude 2a; colour (w, w, w), amplitude 2a+2b. The pins are
  registered, one fast clock behind the luminance, the burst and the colour alike.
* **The burst** is hue 0 (a pixel is zero outside the active line, so this costs no logic).
  CPLD1's slot counter says when: its BURST output is high from `burst_start_slots` (19)
  slots after the slot where HSYNC begins, for `burst_slots` (10) slots: 10
  cycles, beginning two slots (0.6 us) after sync ends and ending 5.3 us before the picture.
  There is none on the VSYNC lines.
* **GPIO.MONO** removes the burst and the chroma (a colour set then shows greys, without
  false colour on fine detail). **GPIO.HIRES** shows the word of each slot as four nibbles,
  bits 15..12 first, two fast clocks each: 640 pixels a line of sixteen greys, from the
  same fetch, the same addresses and the same page size. HIRES turns the chroma of the
  picture off but leaves the burst to MONO.
* **CSYNC** (low = sync) is HSYNC xor VSYNC, registered in CPLD2. HSYNC and VSYNC stay
  separate between the CPLDs (active low at the pins); CPLD2 also uses them for the HSYNC
  and VBLANK interrupt flags (VBLANK flag = rising edge of VSYNC).
* The eight pins each drive a resistor into one node, with a resistor to +5 V and one to
  ground to set the size and the bias; an emitter follower and 75 ohms take it to the jack.
  The values are in the spec (`video.dac`), `generated/HARDWARE.md` has the levels they
  give, and `docs/rev2-plan.md` ("The resistors and the output stage") the reasoning. They
  are calculated, not built, and rest on the CPLD's output-high level being 3.9 V. The
  emulator's colours are a model of an ideal set fed from those values, not a measurement:
  `tools/gen.py` works out the red, green and blue of each of the 256 bytes and writes them
  to `generated/palette.h`, which the emulator draws with and the SDK converts pictures
  with. Programs write hue, saturation and luminance directly; no RGB332 byte is left on
  `main`.

## 5. CPLD2 peripherals

Registers are 16-bit at `IO_BASE + 2n`, selected by A1..A3; see the spec for bits.
Reads: CPLD2 drives D during F5..F7 of a serviced I/O read (IOCS low & R/W high). Writes:
CPLD2 latches D at E0 when IOCS low & R/W low. INTEN, GPIO and AUDCTL are write-only (they
read as 0; AUDIO reads back, for the audio input): every readable bit is a product term and a fan-in on the data-bus LAB, and the
fitter budget (section 7) does not allow them. SDIO reads back the six card lines (rev 7).

* **Interrupt controller**: flags VBLANK (edge of VSYNC), HSYNC (edge of HSYNC), LINKRDY,
  and the live DUART IRQ pin; enables in INTEN. IPL2..0 encodes the highest enabled pending
  level (1 VBLANK, 2 LINK, 3 DUART, 4 HSYNC); NMIBTN pressed forces level 7. VPA is asserted by CPLD1 on
  IACK so all vectors are autovectors (24 + level).
* **The link's receiver** (glue revision 5, 2026-12-05; `spec/board.json`, `link`): the
  keyboard and the mouse are USB devices on an RP2354B, which sends the 68000 messages of
  the board's own a byte at a time on two wires, LINK_CLK and LINK_DAT, each pulled up to
  3.3 V. A byte is the eleven-bit frame a PS/2 device sends, which is what this receiver
  was built for on the earlier boards: LINK_CLK synchronised to FCLK, falling-edge detect,
  an 11-bit frame shift (start 0, 8 data LSB first, odd parity, stop 1). On the 11th bit:
  LINKRDY <- 1, LINKERR <- stop bit not 1, and **CPLD2 holds LINK_CLK low until LINKDATA is
  read**. The RP2354B makes the clock (20 kHz) and starts no frame while the wire is low,
  so a byte that is not read at once waits in the RP2354B instead of being overwritten.
  There is no holding register: LINKDATA reads the shifter, which cannot move while the
  clock is held. **Parity is the host's to check** (glue revision 3 on; Brad, 2026-11-27):
  LINKDATA shows the frame's parity bit in bit 8 beside the byte, a good frame has an odd
  number of ones in bits 8..0, and the BIOS's level-2 handler drops and counts a byte that
  has not, with the message it belonged to. The frame aborts if no clock edge comes for 3
  HSYNC periods (~190 us) so a glitch cannot desynchronise it permanently. The messages
  (KEY, MOUSE, STATUS; a first byte with bit 7 set) are the BIOS's business (`fw/link.c`)
  and are described in the programmer's guide, 2.9.
* **To the RP2354B there is no wire.** A write to LINKDATA stores nothing in CPLD2. The
  RP2354B listens to writes in the I/O region on the SRAM side of the transceivers (D0 to
  D7, A1 to A3, IOCS, R/W, never driving them) and takes a write there as a command; the
  same listening gives it the video mode (GPIO), the sound (AUDIO) and the recording bit
  (AUDCTL), and it takes the reset line because a reset clears GPIO without a write. The
  whole-board testbench has a model of the RP2354B's sender and checks that a LINKDATA
  write changes no register and no pin. Glue revisions 2 to 4 had PS/2 sockets on this
  receiver, revision 4 two of them with a port flag and four GPIO bits to drive their
  lines; those are gone, and with them the bit-banged sending to a keyboard (the record
  is in this file's history; rev C3 still works that way, on its branch).
* **The pixel byte on pins.** LUMA0..3 are bits 3..0 of the pixel register and PIX4..7
  (new in glue revision 5) bits 7..4, so that the RP2354B can capture the byte CPLD2 shows,
  at the CPU clock with HSYNC and VSYNC, and send the picture over HDMI. In the 640-wide
  mode PIX4..7 carry the nibble that comes next, and 0 beside the last nibble of a word.
  Not tried on anything but the testbench: `docs/rp2350-proposal.md`.
* **Serial**: not in the CPLDs. A 68681 DUART on the CPU bus provides channel A (FTDI
  header J2, 38400 8N1, the top of the chip's fixed baud table) and channel B (a second FTDI
  header, J11, since board rev C2). Its input port carries the Atari joystick switches (IP0..IP4)
  and, on IP0/IP1, the paddle end-of-charge signals; OP0 shorts the paddle capacitors and the
  counter/timer times them while a program reads paddles (board rev C3, spec rev 11); OP1 to OP7 are not connected, and the two serial headers are wired alike, ground and one
  wire each way (rev C3's J11 had OP1 on pin 6 and 5 V on pin 3 for a serial-mouse adapter). Its open-drain IRQ is an input of CPLD2 and maps to level 3 when INTEN.DUART is
  set; INTSTAT.DUARTIRQ shows the pin. The DUART's IACK is tied high: all interrupts are
  autovectored and the ISR reads the DUART's own ISR register.
* **SD card** (spec rev 7, board rev C1): native 4-bit SD bus, bit-banged. The six lines
  CLK, CMD, DAT0..3 are open-drain outputs of CPLD2 (write 0 = drive low, 1 = release) with
  10 k pull-ups to 3.3 V, and SDIO reads their levels back, so the 3.3 V card needs no level
  dividers. Two clock pulses move a byte (a nibble per pulse) instead of eight in SPI mode.
  Rev B4 boards have SPI wiring instead (dividers on CS/CLK/MOSI, MISO straight in, DAT1/2
  only pulled up): see the `rev-b` tag.
* **Audio** (board revision 2, 2026-11-28): the AUDIO register sets the width of a pulse.
  The line is divided into four audio periods of 57 slots (456 fast clocks, 62.8 kHz). For
  the first 32 slots of each period, which is 256 fast clocks, CPLD1 holds AUDSTEP high, and
  while it is high CPLD2's AUDIO register counts up on every fast clock: it goes once round
  and holds the written value again. The pin goes high when the count passes 0xFF and low
  when AUDSTEP falls, so the pulse is (value + 1) fast clocks wide and the level after the
  filter is (value + 1) / 456 of 5 V. The register is the only counter; there is no holding
  register and no period counter in CPLD2. The price is that a write must not land during
  a count, so CPLD1 does not service a write to AUDIO while AUDSTEP is high: the CPU waits
  with its cycle open, 128 clocks at most, and the write is loaded at the E0 that follows a
  slot with AUDSTEP low. A count begins in the slot where HSYNC begins, so the 25 slots in
  which a write goes straight through run from 128 to 228 CPU clocks after the leading
  edge of HSYNC; the BIOS's line handler reaches its write 128 clocks after the interrupt
  is taken and so does not normally wait. -> 1 k / 33 nF low-pass (4.8 kHz) -> 10 k : 4.7 k
  divider (2.2 k on rev C3; 4.7 k keeps the level at the jack, 0.9 V peak to peak at full
  scale, now that the pulse is at most 56% of its period) -> 10 uF -> 3.5 mm jack. The BIOS streams buffers of samples from the HSYNC
  interrupt (audio_start/next/last), one per line. Until 2026-11-28 the register was an
  8-bit rotating pulse-density shifter (spec rev 5), one bit per eighth of a line: its
  noise in the audio band was about 21 dB below full scale at any signal level, which is
  what it sounded like on the rev C3 board; the pulse gives about 52 dB
  (docs/rev2-plan.md, "Audio: a pulse of variable width").
* **Audio input** (2026-11-29; spec `audio_in`): the AUDIO register is also a single-slope
  converter. With AUDCTL.REC set the audio pin stays low and the register counts only
  during a conversion, one a line, in the count that begins with HSYNC: CPLD2 lets go of
  AIN_RAMP (open drain), a capacitor charges through a resistor from +5 V, and the
  register counts fast clocks until AIN_CMP, a comparator with the ramp on one input and
  the filtered, biased signal from the input jack on the other, is seen high. The register
  is not cleared, so each line it is further on by that line's count (0 to 255), and the
  line handler's reader subtracts its last reading. The count is the clocks from the
  release to the comparator's edge, rounded up, plus one. A table made by `tools/gen.py`
  from the ramp's parts (`generated/audio_in.h`) turns a count into a sample. The
  conversion is over 128 CPU clocks after HSYNC begins, before the line handler or an
  audio callback can reach the register. Nothing in CPLD1 changes.
* **USERIO**: removed in spec rev 7; its four macrocells and pins went to the SD data lines.
  The expansion header that carried them went in board rev C2; DUART channel B has its own
  FTDI header instead.

## 6. Reset

Open-drain supervisor (plus pushbutton) -> SYSRESET, held >= 150 ms at power-up. Diodes
from SYSRESET to the 68000's RESET and HALT (both pulled up separately, so the RESET
instruction cannot pull HALT). SYSRESET is also the asynchronous reset of both CPLDs
(overlay set, PAGE 0, INTEN 0, GPIO 0: LEDs off, colour on and the 320-wide mode, SDIO 0x3F = all six card lines released).
CPUCLK is the exception: the divider that makes it is not reset and runs from power-on, because
the 68000 must be clocked while RESET and HALT are low.

## 7. Pin and macrocell budget (ATF1508AS PLCC84: 60 I/O with JTAG kept, plus 4 input-only)

Measured with the Atmel fitter (hdl/README.md has the full ladder):

* CPLD1: 27 inputs (A1..A23, AS, UDS, LDS, RW) + 35 outputs (AUDSTEP and BURST the newest)
  on all 60 regular I/O and both input-only pins, plus FCLK on GCLK1 and SYSRESET on GCLR.
  No pin of any kind is spare. 115 of 128 macrocells.
* CPLD2: 16 inputs (LINK_DAT and the audio input's AIN_CMP among them), 24 bidirectional
  (D0..D15, six SD lines, LINK_CLK, AIN_RAMP) and 20 outputs (LUMA0..3, PIX4..7,
  CHROMA0..2, CSYNC, IPL0..2, AUDIO, two LEDs, MA17, MA18) = 60, every regular I/O pin,
  with FCLK, SYSRESET and A19 on three of the four dedicated pins: no I/O pin is spare.
  125 of 128 macrocells (80 flip-flops), the same count as with two PS/2 ports, which had
  86 flip-flops and three times the foldbacks (27 against 9). What made room for the video in the first place:
  no holding register in the receiver (the sender's clock is held instead), no parity check (the
  host does it), and no audio step counter (CPLD1 times the audio and the burst). It was
  126, and full, until the audio became a pulse (2026-11-28), which gave five cells back.
  Earlier: 107 at spec rev 4, 119 with the PDM audio shifter (rev 5) and 123 with the six
  open-drain SD lines (rev 7).

History: the original plan (serial RX and PS/2 RX both in CPLD2, hardware serial TX
optional) does not fit. The fitter refuses the transmitter outright and lands at 127/128
without it even after the control registers were made write-only; removing small features
(ID, USERIO, a LED) buys two cells. Either frame engine had to leave, and the serial side
left for a 68681 (which also removes the interrupt-masking bit-banged transmitter).

## 8. Emulator timing model

Musashi runs 912 x 262 = 238,944 CPU clocks per frame.
Per line: HSYNC flag at the line's sync start; VBLANK flag at the
first vsync line. RAM accesses may optionally add the alignment penalty (average +1 clock)
for realism; ROM accesses none. The 68681 is modelled at register level (FIFOs, status,
interrupts, counter/timer, bit-rate-timed transmit and receive); channel A is the emulator's
stdin/stdout, carrying the POST and banner and then whatever a program sends through
`/dev/ttya` (the BIOS console is video only after the banner, spec rev 8).
