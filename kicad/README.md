# kicad/ - generated schematic and PCB for other-m68k

The board is not drawn by hand. `board.py` describes parts and nets in Python (the API is
in `gen_sch.py`), the KiCad 9 schematic files are generated from it, verified with
`kicad-cli` (ERC) and against the description itself (`check_netlist.py`), then carried to a
PCB with `gen_pcb.py` (KiCad's `pcbnew` Python module), placed from `placement.json`,
autorouted with freerouting and checked with DRC. Everything is Python 3 standard library
plus `pcbnew`.

**State (2026-12-05): the schematic is board revision 2 with its RP2354B, the board is still rev C3.**
`board.py` describes revision 2's circuit as far as it is decided: the 28.636 MHz oscillator
and the 68HC000, composite video from eight CPLD2 pins and a resistor network (no AD724, no
S-video jack), the audio output's divider, and the audio input (jack
J14, nine passive parts and the comparator U15, a TLV3201). It takes every value of the video network, the
audio output's filter and the audio input from `spec/board.json`. `make sch-board` builds
it: 11 pages, ERC clean, the netlist equal to the description (313 nets, 256 parts). **The
RP2354B decided on 2026-12-04 is drawn (2026-12-05)**, on two sheets: the chip with its
crystal, core regulator, four 74LVC541 buffers, BOOTSEL button and debug header, and the
HDMI socket, the two USB-A sockets and their power switches; the USB-C socket is the 16-pin
one, with its data pair to the chip. Which GPIO is which signal is the spec's table
(`rp.pins`), which `board.py` reads; "The RP2354B's sheets" below has what was chosen
here. The PS/2 sockets J3 and J13 are out. Nothing after the schematic
has been done for revision 2. `placement.json`, `release/` and `ORDER.md`
are rev C3's (`parts-to-gather.csv` is revision 2's since 2026-12-08), and so are the sections below from "Assembly package"
on, except where they say otherwise; `make board` and `make route` would place and route
revision 2's parts on rev C3's plan, which is not a board anyone should order. Connectors
that `docs/rev2-plan.md` leaves open (the serial headers J2 and J11)
are drawn as rev C3 had them (the analyzer sockets J9 and J19 and the JTAG header J7 are
revision 2's, drawn 2026-12-08: "Analyzer sockets" and "JTAG header" below), and of the footprint faults of its
section 1, J5's pads are fixed in the footprint (2026-12-08; "Library choices") and its two
notches in the board edge wait for the layout (J3, the PS/2 socket, is gone). The part numbers added for
revision 2 are marked `verify` in `parts.json` unless they were read from the maker's data
sheet: none has been checked against a distributor's stock. Revision 2 is meant to be
assembled by JLCPCB with parts from LCSC (Brad, 2026-12-05: "I'm going to try to PCBA with
JLCPCB, so I suppose we'll source parts through LCSC"). Who fits what was agreed the same
day and is in "Assembly package" below: JLCPCB mounts the surface-mount parts, and
everything through-hole and the two SOIC-20 are soldered by hand. Of the 61 kinds JLCPCB
mounts, every one has an LCSC number.

```
make sch-board # schematic (10 sheets), ERC, netlist check, PDF: all that is revision 2 so far
make board    # the same, then the PCB from placement.json, DRC, DSN
make route    # freerouting (ROUTE_PASSES=40) under route_watch.py, SES import, DRC, unrouted count
make fab      # Gerbers (+zip), drill files, BOM, JLCPCB/PCBWay assembly files into build/fab/ (routed board if present)
make test     # the small spike board (test_small.py): regression for the generators
make clean
```

Requires KiCad 9.0.9 (`kicad-cli`, `python3 -c "import pcbnew"`), the system libraries in
`/usr/share/kicad/{symbols,footprints}` (override with `KICAD_SYMBOL_DIR` /
`KICAD_FOOTPRINT_DIR`) and, for `make route`, a Java 25 runtime at `~/.local/jre25` plus the
freerouting 2.5.0 jar at `~/.local/share/freerouting/freerouting-2.5.0.jar` (`JAVA=...`,
`FREEROUTING_JAR=...` to point elsewhere).

Outputs land in `build/other-m68k/`:

| file | what |
|---|---|
| `other-m68k.kicad_pro`, `other-m68k.kicad_sch`, `other-m68k-<sheet>.kicad_sch` | the project; open `other-m68k.kicad_pro` in KiCad |
| `other-m68k.pdf` | the schematic, 11 pages (root + 10 sheets) |
| `other-m68k.kicad_pcb` | placed board with GND/VCC fanout vias, signals unrouted (DRC 0, 4 layers, GND/VCC planes filled) |
| `other-m68k-placement.svg` | top view of the placement |
| `other-m68k.dsn`, `other-m68k.ses`, `other-m68k-routed.kicad_pcb`, `other-m68k-routed.svg` | routing |
| `erc.json`, `drc.json`, `drc-routed.json` | the reports the Makefile evaluates |
| `../fab/` | Gerbers (`*.gbr`, zipped in `other-m68k-gerbers.zip`), drills (`*.drl` + PDF map), `other-m68k-pos.csv`, `other-m68k-bom.csv` (every field), and the assembly files below |

## Reading the schematic PDF

The generator draws each part once with a short wire stub and a **global label** on every
connected pin; nets are joined by name, not by drawn wires, so read it like a netlist with
pictures. Page 1 is the root with the ten sheet symbols; the power-net anchors
(power symbol + PWR_FLAG per rail) are at the top of the first sheet with parts (cpu). A
part whose pins point up and down is given room for its labels, so a column of resistors on
one node reads without its labels running together.

| page | sheet | contents |
|---|---|---|
| 2 | cpu | U1 MC68HC000P16, DTACK/BR/BGACK/RESET/HALT pull-ups, the two reset diodes, decoupling, the analyzer sockets J9 and J19 and their twelve resistor arrays |
| 3 | memory | U2/U3 SRAM (hi/lo byte), U4/U5 SST39SF040 flash (even/odd), U8/U9 74AHCT245 (hi/lo) |
| 4 | cpld1 | U6 ATF1508AS "MMU" with every pin labelled from `hdl/pins_cpld1_mmu.json`, X1 28.636 MHz oscillator, J7 JTAG with its series resistors and TCK's pull-down, JTAG pull-ups, 8+1 decoupling capacitors |
| 5 | cpld2 | U7 ATF1508AS "I/O", the two pull-ups of the link from the RP2354B, J4 microSD with its six 10 k pull-ups (native 4-bit SD bus, CPLD2 open-drain), SW2 NMI, D3/D4 LEDs, decoupling |
| 6 | video | the eight resistors from CPLD2's video pins into `VID_NODE`, its two bias resistors, Q2 BC847C follower, 75 ohm, 220 uF, J5 RCA |
| 7 | audio | out: the 1 k / 33 nF filter, the 10 k : 4.7 k divider, 10 uF, J6. In: J14, the series capacitor, the two filter stages, the bias divider, the ramp's resistor and capacitor and the 100 ohm to CPLD2's pin, U15 TLV3201, test pads TP5..TP7 |
| 8 | io | U10 MC68681 DUART, Y1 3.6864 MHz, J2 FTDI (channel A), J11 FTDI (channel B), U13 MCP130 + SW1 reset, DUART pull-ups, J12 Atari joystick/paddle port with U14 74HC14, Q1 dual NPN, D6/D7, F2 |
| 9 | power | J1 USB-C (16 pins: power, and the data pair to the RP2354B), F1 polyfuse, CC pull-downs, bulk capacitors, D5 power LED, U12 AP2114H-3.3 (SOT-223), H1..H4, test pads |
| 10 | rp | U16 RP2354B with its decoupling, L1 and the core regulator's capacitors, Y3 12 MHz, SW3 BOOTSEL, the 27 ohm resistors of its own USB port, J18 debug header, D9, and U17..U20, the four 74LVC541 buffers between 5 V logic and its inputs |
| 11 | sockets | J15 HDMI with eight 270 ohm resistors, U24/U25 protection and U23, the switch for its 5 V; J16 and J17 USB-A, each with a TPS2051C power switch (U21, U22), 220 uF, series and pull-down resistors and an SRV05-4 (U26, U27) |

Net names follow the spec (`A1..A23`, `D0..D15` CPU data bus, `MD0..MD15` SRAM-side bus,
`MA0..MA16` SRAM address, `AS`, `UDS`, `LDS`, `RW`, `DTACK`, `BERR`, `VPA`, `ROMOE`, `ROMWE`,
`RAMOE`, `WEU`, `WEL`, `BUFEN`, `IOCS`, `LATCH`, `DE`, `HSYNC`, `VSYNC`, `AUDSTEP`, `BURST`,
`DUARTCS`, `SYSRESET`, `FCLK`, `CPUCLK`, `IPL0..2`, `LINK_CLK/DAT`,
`SD_CLK SD_CMD SD_DAT0..3`, `LED0/1`, `AUDIO`, `LUMA0..3`, `CHROMA0..2`, `CSYNC`, `AIN_CMP`,
`AIN_RAMP`, `NMIBTN`, `DUART_IRQ`). Active-low signals keep their plain spec names; the
polarity is in `spec/board.json`. Rails: `VCC` (+5 V), `GND`, `+3V3` (SD card only), `VBUS`
(USB side of the polyfuse). The nets inside the two analog circuits:

| net | what it is |
|---|---|
| `VID_NODE` | where the eight video resistors and the two bias resistors meet; the base of Q2 |
| `VID_E`, `VIDEO_DC`, `VIDEO` | Q2's emitter; after the 75 ohm resistor; after the 220 uF capacitor, at the jack |
| `AUDIO_LP`, `AUDIO_DIV`, `AUDIO_OUT` | the audio pulse after its filter; after the divider; at the output jack |
| `AIN_JACK`, `AIN_AC` | the input jack's tip; the far side of the series capacitor |
| `AIN_F1` | between the two filter stages |
| `AIN_SIG` | the comparator's inverting input (pin 4): the filtered signal on its bias, 1.67 V at rest; TP5 |
| `AIN_RAMP` | the comparator's non-inverting input (pin 3) and the ramp's capacitor; TP6 |
| `AIN_DIS` | the far side of the 100 ohm from `AIN_RAMP`: CPLD2 pin 77 (the pin map's `AIN_RAMP`), which holds the capacitor near ground between conversions |
| `AIN_CMP` | the comparator's push-pull output (pin 1), to CPLD2 pin 45: high when the ramp has passed the signal; TP7 |

## Decisions taken here (not spelled out in the spec/docs)

* **74AHCT245 sides.** DIR is R/W straight from the CPU. The TI function table says DIR
  high = A->B, and a CPU read (R/W high) must move SRAM->CPU, so the SRAM-side bus
  (`MD*`) is on the **A** side and the CPU bus (`D*`) on the **B** side. This is the same
  behaviour as the testbench's `dir = ~rw` with A = CPU; `docs/architecture.md` just says
  "direction from R/W".
* **Flash CE tied to GND**; CPLD1 drives OE (`ROMOE`, the old ROMCE expression) and WE
  (`ROMWE`, pin 50) so the firmware can reprogram the SST39SF040 pair in place (spec rev 3).
  Data appears 35 ns after OE instead of 70 ns after CE; the flash symbol's pin 31 is
  named PGM and is /WE.
* **Video output stage** (revision 2). The spec (`video.dac`) gives the ten resistors of the
  network and the 75 ohm series resistor; the rest follows the drawing in
  `docs/rev2-plan.md` ("The resistors and the output stage"): Q2 is a BC847C emitter
  follower with its collector on +5 V and a 100 nF beside it, 470 ohm from its emitter to
  ground, then 75 ohm, then 220 uF with its positive end toward the transistor, then J5's
  center. The eight resistors and the two bias resistors are anchored next to Q2, and Q2
  next to J5.
* **Audio input** (revision 2; spec `audio_in`). J14 is the same three-contact 3.5 mm jack
  as J6. Its tip is the signal and its ring is left open, so a stereo cable records the left
  channel and a mono plug, whose sleeve reaches the ring contact, shorts nothing. The
  comparator U15 is a TLV3201 in SOT-23-5 (since 2026-11-29; an LM311 before, and the
  spec's `audio_in` says why not). KiCad's library has no symbol for it, so it is drawn
  with `Comparator:MCP6561-OT`: the MCP6561 has the same pins and is the second source.
  Its output is push-pull, so `AIN_CMP` has no pull-up. A 100 ohm resistor stands between
  the ramp's capacitor and CPLD2's pin, so the pin does not short a charged capacitor.
  Three test pads, TP5 to TP7, are on the comparator's two inputs and its output. For the
  layout (the spec's `audio_in.layout_desc`): the passive parts are anchored to U15 and
  U15 to CPLD2 (U7); the 100 nF, the ramp's capacitor and the 680 pF go at U15's pins and
  the output's track stays away from the inputs. The ramp's capacitor is C0G and 5 %,
  because the conversion times it. The filter's two were C0G as well and are X7R, 10 %,
  since 2026-12-06, which are parts JLCPCB keeps loaded: they only set the filter's two
  corners, which move by the tolerance and a little more with temperature, and the 1.4 V
  of a line-level signal is a small part of their 50 V rating, so their change of value
  with voltage should add less distortion than one step in 256 is (reckoned from what such
  capacitors usually do, not from these parts' curves, and not measured).
  Nothing protects the input beyond
  the 26.7 k in series with the comparator's pin.
* **The link from the RP2354B** (revision 2, 2026-12-05; spec `link`): `LINK_CLK` (CPLD2
  pin 37) and `LINK_DAT` (pin 80), each with a 4.7 k pull-up to +3V3 beside U7. CPLD2 only
  pulls the clock low and reads both at TTL levels, so nothing on the two wires is at 5 V
  and the RP2354B's pins (GPIO 24 and 25) need no buffer there. The PS/2 sockets J3 and J13 (the second one was added for revision 2 on
  2026-11-29 and never built) and their pull-ups to 5 V are gone.
* **The RP2354B's sheets** (revision 2, 2026-12-05; spec `rp`, `docs/rp2350-proposal.md`).
  What the documents fix: the part, four 74LVC541 buffers for the 25 inputs from 5 V logic,
  HDMI on GPIO 12 to 19, two USB-A sockets with switched power, the 16-pin USB-C socket, a
  BOOTSEL button. What was chosen here:
  * *The pins* (the spec's table). A PIO block sees 32 pins in a row, GPIO 0 to 31 or 16 to
    47 (data sheet, the PIO `GPIOBASE` register). The pixel byte is GPIO 0 to 7; CPUCLK,
    HSYNC, VSYNC and the reset line are 20 to 23, which both windows include; the thirteen
    bus signals (MD0..7, A1..3, IOCS, R/W) are 32 to 44 in a row; the two USB host ports
    are 8 to 11, below 32 where the PIO USB library was tried. CPUCLK is on GPIO 20, which
    can also be a clock input of the chip. GPIO 40 to 44 are pads that can be analog inputs
    and are not the 5 V tolerant kind, which does not matter behind a buffer.
  * *The buffers.* U17 the pixel byte (LUMA0..3 and PIX4..7), U18 MD0..7, U19 A1..A3, IOCS,
    R/W and SYSRESET, U20 CPUCLK, HSYNC and VSYNC. Twenty-five signals do not go into three
    packages; the fourth stands at CPLD1, where the clock and the syncs are made, and the
    other three at CPLD2, so that each of the board's nets gains a short stub and one
    input. Seven channels are spare (inputs to ground). TSSOP-20, drawn with the library's
    74LS541 symbol. Data sheet TI SCAS298: inputs to 5.5 V at any supply and no current
    into them with the supply at 0 V, so the order the two rails rise in does not matter.
  * *Supplies and crystal* are Raspberry Pi's circuit ("Hardware design with RP2350",
    release 3; data sheet Figure 22): 100 nF a supply pin, the core regulator with a 3.3 uH
    inductor that must be the Abracon part with its dot the right way round, 4.7 uF in,
    out and on the analog supply behind 33 ohms; the Abracon ABM8-272-T3 with 15 pF each
    side and 1 k in series with XOUT. 0402 parts, to be placed as their layout shows.
    **The block has its own 3.3 V since 2026-12-09** (Brad: "the second 3.3V regulator will
    be great"): U28, a second AP2114H-3.3, on its own net `+3V3_RP`, which on the board is
    an island in the 5 V layer under U16 and the four buffers ("Revision 2: first pass").
    The reason is the chip, not the current: U16 has twelve 3.3 V pins among its signal
    pins on all four sides and the board had no 3.3 V plane to bring them to. The same part
    as U12 adds no extended-part fee (the quote charged per kind). On the net: U16's 3.3 V
    pins and their capacitors, the 33 ohms of its analog supply, the four buffers, the two
    USB fault pull-ups (moved beside U16 for it), 4.7 uF, and the test pad TP8. U12 at the
    front keeps the SD card alone, as on rev C3. What follows was written when U12 was to
    feed both, and its figures for the part hold for U28:
    the 3.3 V came from U12, which on rev C3 fed only the SD card and was an AP2112K in
    SOT-23-5. It is now an AP2114H-3.3 in SOT-223 (Brad, 2026-12-05: "Move U12 to a SOT-223
    now"): 1 A, a typical 450 mV of dropout at 1 A, 4.7 uF ceramic in and out, pins as the
    1117's (1 GND, 2 VOUT, 3 VIN, tab VOUT), so a 1117-3.3 fits the pads if this part cannot
    be had, at a volt or more of dropout. With some 150 mA from 5 V it turns about a
    quarter of a watt into heat. The data sheets give 184 degrees a watt for the SOT-23-5
    and 128 for the SOT-223, both with no copper to help: 46 degrees of rise against 32,
    and less with a pour of 3.3 V copper under the tab, which is to be drawn in the layout.
    (The AP2114HA has other pins and its tab on ground; it is not this part.)
  * *No button on RUN.* The 68000's reset does not restart the RP2354B (it keeps its USB
    devices and tells the BIOS which keys are down); RUN is on the debug header. BOOTSEL
    (SW3) held while the power comes on makes the chip a USB drive on the USB-C socket; a
    chip with nothing in its flash does that by itself, so the first firmware needs no
    button.
  * *J18*, six pins, not fitted: SWCLK, GND, SWDIO, RUN, and UART0's TX and RX (GPIO 28 and
    29) for the firmware's own messages. The order stays as drawn (2026-12-08): the probe
    is to be a Pico running Raspberry Pi's debug probe firmware, joined by single jumper
    wires, so no cable's order has to be matched (Brad: "I can use a Pico as a probe or I
    can use an ST-Link V2 with duponts"). The ST-Link is not expected to work: OpenOCD
    sets the RP2350 up with `-adiv6`, and the ST-Link's own firmware is reported not to
    speak multidrop SWD (found in a search, not tried here).
  * *HDMI.* The pairs in the order the bench test used, 270 ohms in each wire (eight single
    0603 since 2026-12-07, when no 4 x 270 array was found at JLCPCB; the two of a pair
    go side by side), a TPD4E05U06 on each four wires at the socket. Its 5 V through an AP2331SA,
    which limits at 0.4 A and blocks current coming back from a display with the board off;
    drawn with the MCP1700 symbol, whose three pins are the same. DDC, CEC, the utility pin
    and hot plug detect are not connected, as on the bench, where six displays of six
    showed the picture so: the firmware sends one mode and asks the display nothing.
    HDMI wants pull-ups to 5 V on DDC from a source; there are none. If a display turns up
    that insists, that is two resistors.
  * *USB-A.* A TPS2051C for each socket (rated 0.5 A; it limits at 0.85 A typical), with
    an enable pin and a fault pin of its own on the RP2354B (GPIO 26, 27 and 30, 31), 10 k
    from enable to ground so that a socket has no power until the firmware gives it, and
    220 uF behind the switch (USB asks at least 120 uF of a host port; from memory of the
    USB 2.0 specification). 27 ohms in series with each data wire, which the bench
    test did not have (the wires went straight to the pins there; a driver wants about that
    much in series, and the chip's own USB port is told to have it). 15 k from each data
    wire to ground (Brad, 2026-12-05: "better to go with best practice"): a host holds
    both wires low to tell an empty socket, 15 k is USB's figure for that, and it is what
    the RP2350's own USB port has inside (data sheet, the USB pins' table: 14.25 to 15.75
    k). The 8.2 k recorded on 2026-12-04 was the cure for erratum E9 of the A2 stepping,
    the chip on the bench's Pico 2 ("a low impedance source of 8.2 k or less"); the data
    sheet lists E9 as affecting the A2 only and as fixed in the A3, and this board's chip
    is the A4, so nothing calls for it here and it would load a device's 1.5 k pull-up
    twice as hard as USB allows for. An A2 chip must not be fitted with 15 k. For the
    firmware: the PIO USB library turns on the pads' own pull-downs (36 to 113 k), which
    beside 15 k make 10.6 to 13.2 k; turn them off on these four pins after it starts.
    An SRV05-4 at each socket (a USBLC6-2SC6 until 2026-12-07; the same pads and nets).
  * *The protection parts* (U24 to U27) hang on their wires and may be left off the board
    without another change.
* **68681 unused inputs** IP0..IP5: 10 k to VCC each (data sheet: "operation is enhanced if
  unused inputs are tied to an appropriate logic level"). OP0..OP7 open. IACK: 4.7 k to
  VCC. Crystal per section 2.2/2.3: 15 pF from X1/CLK to GND, 0-5 pF from X2 to GND as a
  DNP 0603 footprint (C43, marked DNP in the BOM and left out of the position file).
* **ATF1508 dedicated inputs** OE1 (pin 84) and OE2/GCLK2 (pin 2) carry signals where the
  pin map uses them (revision 2: CPLD1 takes A3 on 84 and A14 on 2, CPLD2 takes A19 on 2)
  and are tied to GND where it does not (CPLD2's pin 84); unused I/O pins are left open (no-connect) - the fitter configures
  them and the parts have pin-keepers. Every VCC pin (3, 43 VCCINT; 13, 26, 38, 53, 66,
  78 VCCIO) has its own 100 nF, plus 10 uF per chip.
* **JTAG header** J7 (revision 2, 2026-12-08; rev C3 had a 2x5 in the ByteBlaster's order:
  1 TCK, 2 GND, 3 TDO, 4 VCC, 5 TMS, 6 GND, 7 n/c, 8 GND, 9 TDI, 10 GND). One row of five
  pins, vertical: 1 GND, 2 TCK, 3 TDI, 4 TDO, 5 TMS, which are the pins GND and D0 to D3
  that Adafruit's FT232H breakout (the USB-C one, the adapter in hand) has side by side.
  No supply pin: the adapter has its own USB cable. Chain: header TDI -> U6 (TDI 14, TDO
  71) -> U7 TDI -> U7 TDO -> header. 10 k pull-ups on TMS and on both TDIs.
  * *Which way round, for the layout* (Brad, 2026-12-08: "GND is nearer the USB-C socket.
    I'd prefer the USB-C to be towards the back so that means GND at the rear then D0
    through D3 increasing forward"): the row runs front to back with pin 1, ground, at the
    back, so the standing adapter's USB-C socket points to the back.
  * *How the adapter sits* (Brad, 2026-12-08): J7 is inboard, wherever it fits, and the
    adapter gets a right-angle socket in place of its straight one, so that it stands on
    edge in J7 with its USB cable well above the board. A header at the board's edge was
    set aside because it "occupies space no other connector can use on that edge". With
    its straight socket the adapter lay flat over the board and tall parts were in its
    cable's way.
  * *From rev C3's bring-up* ("Known limitations", "from CPLD bring-up"; Brad agreed to all
    six, 2026-12-08): the row in the adapter's order; no 2x5; 100 ohm in series with TCK,
    TDI and TMS at the header and with TDO at U7, which drives it; 10 k from TCK to ground,
    so the clock is defined with no adapter; pads for a capacitor from TCK to ground at U7,
    not fitted; and for the layout, J7 beside the CPLDs with TCK run as one line J7 -> U6
    -> U7 and no branch. 100 ohm is more than the trace wants for a matched source (some
    30 to 50 ohm, reckoned): it is the value already on the board, and with the 20 to 30 pF
    of two pins and a trace it slows the edge by 3 to 4 ns, which a JTAG clock of a few MHz
    does not notice. Whether this cures rev C3's failure is not known until a board is
    built, since its cause was never captured.
* **Analyzer sockets** J9 and J19 (revision 2, 2026-12-08; Brad: "the two side-by-side
  (parallel), each with USB to the back and a set of 3 pin-socket duponts for chaining").
  Each is a vertical 2x16 socket in which one of gusmanb's LogicAnalyzer boards of 2024
  stands on edge on its own right-angle 2x16 pin header. That board is the project's
  second hardware design (`Electronics/LogicAnalyzer/LogicAnalyzerV2` in
  github.com/gusmanb/logicanalyzer: a Pico, six TXU0104 level shifters, a switch for the
  shifters' reference marked EXT, 3v3 and 5v0, and two 3-pin connectors for chaining), and
  it is the analyzer in hand; the project's wiki still describes the older pair of boards
  with a 2x15 header, which is what rev C3's J9 was drawn from.
  * *Pins.* Socket pin n is the analyzer's header pad n, read from its board file
    (`designs/jitx-design/kicad/jitx-design.kicad_pcb`, 2026-12-08) and agreeing with the
    silkscreen beside the header: 1 and 2 GND, 3 VRF, 4 TRG, 5 and 6 5V0, 7 and 8 3V3,
    channel c on pad 33 - 2c for channels 1 to 12 and on pad 2c - 16 for 13 to 24. Ground
    is connected; pins 3 to 8 are not, so the analyzer takes nothing from the board and
    gives it nothing. Odd pads are the analyzer's upper row of pins (the row farther from
    its board), which is channels 1 to 12.
  * *Placement, which the pin numbers depend on.* Seen from above with the back of the
    board away: pin 1 at the front end of the socket and the odd pins in the left column
    (KiCad's socket footprint turned half a turn). Then the analyzer stands with its Pico
    facing left and its USB socket toward the back, channels 1 to 12 run down the left
    column from the back and 24 down to 13 down the right, as Brad read them off the
    analyzer. The two sockets are parallel, both this way round, and far enough apart for
    the inner analyzer's USB plug and the switch beside it: 15 mm between them (Brad,
    2026-12-08: "I think 15mm distance can work"). In one line they
    would be 65.5 mm apart (Brad's measurement of two analyzers plugged together), but then
    the second analyzer's USB socket faces the first one's edge and a plug in it fouls the
    first analyzer (tried by Brad with a cable), and each analyzer needs its own USB cable, since the chain carries only
    the trigger (its one wire is the Pico's GPIO 0 and 1). An analyzer is 55.5 mm tall and
    65 mm long, with its USB end 18 mm behind the socket's last pin and 9 mm of board in
    front of pin 1; the socket lifts it about 8.5 mm, so low parts can sit under it.
  * *Signals*, each through 470 ohm of a 4 x 0603 array (RN1 to RN12; rev C3 had 100 ohm,
    and "Assembly package" has why it changed). J9, the first
    analyzer, has rev C3's list in rev C3's order: channels 1 to 24 are CPUCLK, AS, UDS,
    LDS, RW, DTACK, BERR, VPA, IPL0 to IPL2, SYSRESET, ROMOE, RAMOE, WEL, WEU, DUARTCS,
    BUFEN, HSYNC, VSYNC and A1 to A4. J19, the second (channels 25 to 48 in the analyzer's
    program), has IOCS, HALT, LINK_CLK, LINK_DAT and A5 to A8 on its channels 1 to 8 and D0
    to D15 on 9 to 24, the data bus being the 68000's side of the transceivers. The eight
    that are not the data bus are first because the program keeps more samples when only
    channels 1 to 8 are captured. LINK_CLK and LINK_DAT are 3.3 V signals: with the
    analyzer's switch at 3v3 they are read against a 3.3 V reference, and TI's data sheet
    for the TXU0104, as a search's summary of it had it, lets an input be driven above the
    supply, to 5.5 V, so the 5 V signals should be safe at that setting (neither that nor
    the thresholds was read from the data sheet itself).
  * *Chaining and capture.* The analyzers are joined by jumper wires between their own
    3-pin connectors (pin 1 the chain signal, pin 3 ground), not through this board. The
    program then allows only its complex and fast triggers, the first analyzer detects the
    trigger, and all of them must run the same firmware version (the project's wiki, "The
    LogicAnalyzer program").
* **Serial headers** J2 (channel A) and J11 (channel B, rev C2; it replaces the 2x8 expansion
  header J8 of rev B/C1, which by then carried only channel B and the rails): right-angle
  headers in the horizontal footprint (revision 2), both the 6-pin
  FTDI pinout GND, CTS, VCC, TXD, RXD, RTS, 5 V TTL. Each has only GND, TXD and RXD connected
  (revision 2, 2026-11-29), so an FTDI cable or breakout goes into either. Rev C3's J11 also
  carried 5 V on pin 3 through F3 (200 mA polyfuse) and D8 (BAT54W) and DUART OP1 on pin 6 (RTS)
  for the serial-mouse adapter; an FTDI breakout drives both of those pins itself, and revision 2's
  mouse is a USB one, so F3 and D8 are gone and OP1 is not connected.
* **Joystick port** J12 (rev C3, spec "joystick"): DE-9 male, Atari pinout (1 up, 2 down,
  3 left, 4 right, 5 pot B, 6 fire, 7 +5 V through F2 200 mA polyfuse, 8 GND, 9 pot A, shell
  GND). The switches go through 1 k into the DUART's IP0..IP4, which already have 10 k pull-ups.
  Each pot charges, through 1 k, a 15 nF capacitor to ground; a 74HC14 gate (U14) watches it and pulls the up
  (A) or down (B) line low through a diode (one half of a BAT54CW since 2026-12-07; a
  BAT54W on rev C3) when it passes the threshold; Q1 (MMDT3904) shorts
  both capacitors from OP0 through 4.7 k (pin high = shorted, the reset state). U14's four spare
  inputs are grounded.
* **SD card** (rev C1, spec rev 7): native 4-bit SD bus. CLK, CMD and DAT0..3 run straight
  from CPLD2 to J4, each with a 10 k pull-up to +3V3; CPLD2 drives them open-drain (low or
  released) and reads them back, so the 3.3 V pull-ups set the high level and no 5 V -> 3.3 V
  dividers are needed (rev B had 1.8k/3.3k dividers on CS/CLK/MOSI for SPI mode, which would
  fight the card when it drives CMD and DAT0..3).
* **FTDI headers** J2 and J11: 1 GND, 2 CTS (n/c), 3 VCC (n/c: the board is USB-C powered; do not
  bridge it to the cable's 5 V), 4 TXD -> DUART RXDA (J11: RXDB), 5 RXD <- DUART TXDA (J11: TXDB),
  6 RTS (n/c).
* **USB-C**: 16-pin receptacle (GCT USB4105 footprint; rev C3's had power only), 5.1 k on
  CC1 and CC2, 2 A 1206 polyfuse, 100 uF electrolytic + 10 uF, no reverse protection
  (USB-C cannot be plugged reversed). The polyfuse is not there to spare the supply and
  does nothing about a surge (such a part is slow, seconds near its trip current, from
  memory of the kind; its own data sheet was not read): it limits what a supply that
  will give 3 A or more can put into a fault on the board, such as a chip the wrong way
  round in its socket. What a USB device or a display can take is limited by the switches
  at those sockets. Its hold current only has to stay above what the board draws in use
  (about 1 A on rev C3 by ORDER.md's estimate, about 1.3 A with the RP2354B and its
  devices by the proposal's first sum).
* **Mounting holes** H1..H4 (M3, 3.2 mm) are tied to GND.
* **Reset**: MCP130T-450I/TT in SOT-23 (1 RST, 2 VDD, 3 VSS in the KiCad symbol), 4.5 V
  threshold because the USB-C supply can legitimately sit at 4.75 V; open-drain output on
  SYSRESET with a 10 k pull-up and the reset button in parallel; SYSRESET pulls the CPU's
  RESET and HALT low through separate diodes.

## Library choices

All symbols and footprints are KiCad 9 system libraries except:

| part | symbol used | footprint | note |
|---|---|---|---|
| MC68681 (U10) | `Interface:68681` | `Package_DIP:DIP-40_W15.24mm_Socket` | pin numbers checked against MC68681 Table 2-1 |
| TLV3201 (U15) | `Comparator:MCP6561-OT` | `Package_TO_SOT_SMD:SOT-23-5` | the symbol's pins checked against TI SBOS561C (DBV package) and Microchip DS20002139E (MCP6561, SOT-23-5), which agree: 1 OUT, 2 GND, 3 IN+, 4 IN-, 5 VCC |
| BC847C (Q2) | `Transistor_BJT:BC847` | `Package_TO_SOT_SMD:SOT-23` | 1 base, 2 emitter, 3 collector |
| AS6C4008-55PCN (U2/U3) | `Memory_RAM:AS6C4008-55PCN` | `Package_DIP:DIP-32_W15.24mm_Socket` | 512Kx8; A0..A16 from CPLD1 (MA0..MA16), A17/A18 from CPLD2 (MA17/MA18); same dual-wipe socket as the flash |
| SST39SF040 (U4/U5) | `Memory_Flash:SST39SF040` | `Package_DIP:DIP-32_W15.24mm_Socket` | plain dual-wipe socket (Assmann A 32-LC-TT); the TL866 programs the first image, later ones go in from the SD card |
| 74AHCT245 (U8/U9) | `74xx:74HC245` | `Package_SO:SOIC-20W_7.5x12.8mm_P1.27mm` | no AHCT symbol, pins identical; SN74AHCT245DW |
| MCP130 (U13) | `Power_Supervisor:MCP130-xxxxTT` | `Package_TO_SOT_SMD:SOT-23` | MCP130T-450I/TT |
| ATF1508AS (U6/U7) | `CPLD_Microchip:ATF1508ASx-xxJx84` | `Package_LCC:PLCC-84_THT-Socket` | all I/O pins are named "I/O", so they are wired by number from `hdl/pins_*.json` |
| PS/2 (J3; rev C3 only, not in revision 2's schematic since 2026-12-05) | `other-m68k:Mini-DIN-6_Shield` (project library `lib/other-m68k.kicad_sym`: the system Mini-DIN-6 plus a shield pin) | `other-m68k:MiniDIN-6_CUI_MD-60SM_Horizontal` (project library `lib/other-m68k.pretty`) | no mini-DIN footprint in the system libraries; dimensions from the CUI/Same Sky MD-60SM drawing ("date codes prior to 03/03/2022" layout) |
| RP2354B (U16) | `MCU_RaspberryPi:RP2354B` | `Package_DFN_QFN:QFN-80-1EP_10x10mm_P0.4mm_EP3.4x3.4mm` | every pin number of the symbol agrees with the data sheet's Table 1674 (release 9); `board.py` checks each GPIO's pin name as it wires it |
| 74LVC541A (U17..U20) | `74xx:74LS541` | `Package_SO:TSSOP-20_4.4x6.5mm_P0.65mm` | no LVC symbol, pins identical (TI SCAS298: 1 and 19 enables, 2..9 in, 18..11 out) |
| TPS2051C (U21, U22) | `Power_Management:TPS2051CDBV` | `Package_TO_SOT_SMD:SOT-23-5` | TI SLVSAU6: 1 OUT, 2 GND, 3 FLT, 4 EN, 5 IN |
| AP2331SA (U23) | `Regulator_Linear:MCP1700x-330xxTT` | `Package_TO_SOT_SMD:SOT-23` | no symbol for it; the MCP1700's three pins are the same (Diodes AP2331: 1 GND, 2 OUT, 3 IN) |
| AP2114H-3.3 (U12) | `Regulator_Linear:AZ1117-3.3` | `Package_TO_SOT_SMD:SOT-223-3_TabPin2` | no symbol for it; the 1117's pins are the same (AP2114 data sheet, H package: 1 GND, 2 VOUT, 3 VIN, tab VOUT) |
| TPD4E05U06 (U24, U25) | `Power_Protection:TPD4E05U06DQA` | `Package_SON:USON-10_2.5x1.0mm_P0.5mm` | TI SLVSBO7: 1, 2, 4, 5 the four channels, 3 and 8 ground |
| SRV05-4 (U26, U27) | `Power_Protection:USBLC6-2SC6` | `Package_TO_SOT_SMD:SOT-23-6` | no symbol for it; drawn as the USBLC6-2SC6, which fits the same pads (ST: 1 and 6 one wire, 3 and 4 the other, 2 ground, 5 VBUS; ProTek SRV05-4: 1, 3, 4, 6 four lines, 2 ground, 5 the supply) |
| BAT54CW (D6, D7) | `Diode:BAT54W` | `Package_TO_SOT_SMD:SOT-323_SC-70` | drawn as the BAT54W (1 anode, 2 not connected, 3 cathode); the BAT54CW has a second anode on pin 2, whose pad must stay unconnected |
| HDMI (J15) | `Connector:HDMI_A` | `Connector_Video:HDMI_A_Amphenol_10029449-x01xLF_Horizontal` | type A: 1/3 data 2, 4/6 data 1, 7/9 data 0, 10/12 clock, 18 +5 V |
| USB-A (J16, J17) | `Connector:USB_A` | `Connector_USB:USB_A_Molex_67643_Horizontal` | single, through hole |
| USB-C (J1) | `Connector:USB_C_Receptacle_USB2.0_16P` | `Connector_USB:USB_C_Receptacle_GCT_USB4105-xx-A_16P_TopMnt_Horizontal` | A6/B6 and A7/B7 joined |
| crystal (Y3), inductor (L1) | `Device:Crystal_GND24`, `Device:L` | `Crystal:Crystal_SMD_Abracon_ABM8G-4Pin_3.2x2.5mm`, `other-m68k:L_Abracon_AOTA-B201610S` | the inductor's footprint has the pads of Raspberry Pi's minimal design R4 (0.7 x 1.7 mm, 1.4 mm between centers) since 2026-12-09, pad 1 the dotted end on +1V1; before that a library 2016 pattern stood in. The regulator's two 4.7 uF are on `other-m68k:C_0402_1005Metric_RP`, the same design's 0402 with its pads further apart |
| RCA (J5) | `Connector:Conn_Coaxial` | `other-m68k:RCA_CUI_RCJ-041_Horizontal` | no RCA footprint in the system libraries; dimensions from the RCJ-04x drawing. Revision 2 keeps the family (RCJ-044 is the yellow one; Brad, 2026-12-08: "Just pick a part"), because its drawing (Same Sky, rev 1.07 of 2026-10-15) explains both of rev C3's faults. The pads: the front slot (x = 4, 1.3 x 2.5) is the maker's terminal 1, the shell, and the rear slot (x = 8.5, 2.5 x 1.0) is terminal 2, the centre, which is what the meter found on rev C3; the footprint now numbers the rear slot 1 (centre) and the front slot 2 (shell). The toes: the body has two feet 1.5 mm below the board top at its front (7 mm between them), and the recommended layout cuts two notches in the board edge for them, 1.7 mm deep and from 3.35 to 5.15 mm either side of the axis; rev C3's board had none, so the jack could not sit down with its face at the edge. The footprint draws the notches on `Dwgs.User`; cutting them in the outline is for the layout (`gen_pcb.py` draws a plain rectangle today), a little wider than drawn, since a toe has 0.15 mm a side and the router leaves round corners. With them the body ends at the edge and nothing is below the board outside it, which is what the case wanted. Also from the drawing, for the case: the barrel is 8.3 mm across and 9.4 mm long, its axis 6.5 mm above the board, the body 11.5 mm above it (`enclosure/parts.json` has 5.5 and 10.5, marked verify). Kycon's KLPX-0848A-2-Y has the same two slots and toes and would be a second source. To check on a jack in hand with calipers and a meter: the toes' size and the 7 mm between them, the barrel's length, that the front tab is the shell, and that the pins (2.4 and 2.5 mm long) come through a 1.6 mm board far enough to solder |
| analyzer sockets (J9, J19) | `Connector_Generic:Conn_02x16_Odd_Even` | `Connector_PinSocket_2.54mm:PinSocket_2x16_P2.54mm_Vertical` | pin n is pad n of the header of gusmanb's 2024 LogicAnalyzer board ("Analyzer sockets" above), 470 ohm arrays `Device:R_Pack04` / `Resistor_SMD:R_Array_Convex_4x0603` in series |

The project libraries are referenced from the generated `sym-lib-table` / `fp-lib-table`
relative to the project directory (`${KIPRJMOD}/../../lib/...`), so the build directory
must stay under `kicad/`.

## Assembly package (`parts.json`, `fab_export.py`)

Rev C3 went to PCBWay (see `ORDER.md`) as bare boards plus assembly of everything except
the chips from the bin; revision 2 is meant for JLCPCB (above), whose BOM and placement
files `fab_export.py` also writes. `parts.json` holds the sourcing data for every part, keyed by
`value|footprint` (or by reference for the socketed chips): manufacturer, MPN, optional LCSC
number, a description, and an `assembly` class:

| class | meaning |
|---|---|
| `pcba` | the assembler buys and mounts it: on revision 2, every surface-mount part but the two 74AHCT245 |
| `socket` | a socketed chip. The socket (`socket.mfr/mpn`) is mounted by the assembler, or by us when `socket_supply` is `customer`, as all of revision 2's are; the chip is a separate line, supplied by `chip_supply` |
| `customer` | we supply and fit it ourselves; not in the assembly files. On revision 2: every through-hole part and the two 74AHCT245 in SOIC-20 |
| `dnp` | not fitted (the crystal trim capacitor, mounting holes, test pads) |

**Who fits what on revision 2** (agreed 2026-12-05). The aim is two boards with their
surface-mount parts on for $200, against about $480 that the same from PCBWay came to with
shipping and tariffs. Brad: parts the size of rev C3's lights and smaller are not for
hand soldering ("I don't think I want to hand-solder items sized like the LEDs on the
Griffin Jr rev 1"), a chip with legs like the AD724 is fine, and so is everything
through-hole, "including PLCC-84 and DIP and jacks". So JLCPCB mounts 212 parts a board (195 until
the HDMI wires' two arrays became eight resistors, 201 until the second analyzer socket
brought six more arrays, 207 until the JTAG header's five resistors),
and what is left for the iron is the two SOIC-20 transceivers U8 and U9, for which no LCSC
listing in that package was found, and the through-hole parts: the eight sockets, the
connectors and jacks, the headers, the buttons, the electrolytic capacitors, the crystal
and the oscillator.

JLCPCB charges a fee for each kind of part in an order that is not in its "basic" library,
whatever the number of that kind, so each mounted entry has its class in `jlc`: `basic`
(no fee), `preferred` (an extended part with no fee on Economic assembly) or `extended`.
The basic and preferred classes come from a public copy of JLCPCB's list
(`cdfer.github.io/jlcpcb-parts-database`, rows dated up to 2026-11-20), and the maker and
part number of those entries are the list's, so a resistor that was a Yageo for PCBWay is
now the UNI-ROYAL one JLCPCB keeps loaded. The count on 2026-12-08: 35 basic kinds (162
parts a board), 10 preferred (29) and 16 extended (21). Every resistor value of the video
and audio networks is basic or preferred. The extended kinds are the RP2354B, its inductor
and crystal, the 74LVC541A, the regulator, supervisor, comparator and power switches, the
HDMI wires' protection part, the HDMI, USB-C and microSD sockets, both fuses and the C0G
capacitor of the audio input's ramp. JLCPCB's
pages gave about $3 for each extended kind
and one outside page says about $1.50 since 2025-12-19; no order has been quoted.
The RP2354B's page at JLCPCB gives its assembly type as "Economic and Standard", and
Economic assembly takes parts on one side only and IC pins down to 0.4 mm, which is this
board's finest.

Four changes on 2026-12-06 took six kinds off the extended list (Brad: "Please make all 4
of those changes and check the MMDT3904 if possible"):

* **The lights** are JLCPCB's basic ones: green a KENTO KT-0805G (D3, D4, D9), red a
  NationStar NCD0805R1 (D5). The green is not rev C3's: its data sheet gives 175 to 430 mcd
  at 5 mA, 513 to 528 nm and 2.6 to 3.1 V, where the Lite-On was a yellow-green of some
  35 mcd at 20 mA and 2.1 V (that figure from memory). So its series resistor is 10 k in
  place of 1 k, which from CPLD2's 3.9 V and from the RP2354B's 3.3 V is 0.1 to 0.15 mA and,
  reckoned in proportion from the 5 mA figures, 4 to 14 mcd, against about 3 for rev C3's.
  To be looked at on the first board: 22 k would bring it down to about rev C3's, and a
  change of value needs no new routing. The red is 50 to 230 mcd at 20 mA, typically 115,
  about twice the Lite-On's, and keeps its 1 k.
* **The two 27 ohm resistors of the RP2354B's own USB port** are 0603 like the four at the
  USB-A sockets, one kind in place of two.
* **Q1** is JLCPCB's preferred MMDT3904, from Zhuhai Hongjiacheng. Its data sheet (rev 2.0,
  read 2026-12-06) has the pins the symbol has (1 E1, 2 B1, 3 C2, 4 E2, 5 B2, 6 C1), the
  same marking K6N, 40 V, 200 mA, a gain of 100 to 300 at 10 mA and 0.3 V at most saturated
  at 50 mA. Q1 shorts two 15 nF capacitors with at most 5 mA through each half and 0.7 mA
  into each base, which asks little of any 3904.
* **The audio input's two filter capacitors** are X7R ("Audio input" above).

Looked up on 2026-12-07: JLCPCB's own pages list the AP2331SA-7 (C500764), the 24 V 200 mA
fuse (C207035), the USB-C socket (C3020560, marked "Assembly Difficulty High"), the HDMI
socket (C428493) and the 4 x 100 array (C25506), each an extended part for Economic and
Standard assembly; stock was not read and is for the day of the order. No 4 x 270 ohm
array was found at LCSC or JLCPCB under either maker's number.

Three more changes on 2026-12-07 (Brad: "yes on your three suggestions"), each taking one
kind off the extended list:

* **Eight single 270 ohm 0603** (C22966, basic) in place of the two 4 x 270 arrays, which
  also ends the search for the array.
* **BAT54CW** from Hongjiacheng (C22392482, preferred) for D6 and D7 on the BAT54W's
  footprint: its data sheet has anodes on pins 1 and 2 and the cathode on pin 3, so with
  pin 2's pad left unconnected, as the symbol has it, it is the BAT54W; the forward voltage
  table is the same (0.32 V at most at 1 mA).
* **SRV05-4** from ProTek (C85364, preferred) for the two USBLC6-2SC6 on the same
  footprint and nets: pins 1, 3, 4 and 6 are four lines, 2 ground and 5 the supply, so each
  USB wire has two of its channels where the USBLC6 has one line on two pins, about 7 pF a
  wire in place of 3.5.

Changed on 2026-12-08 (Brad: "I'll defer to you on the 470ohm arrays"): **4 x 470 ohm
arrays** (C25510, preferred) for the twelve 4 x 100 (C25506, extended)
at the analyzer sockets J9 and J19, which takes that kind off the fee list (17 to 16)
and slows the edges the analyzer sees by a few nanoseconds (470 ohm into the 10 to 20 pF
of a socket, a shifter's input and the trace between is 5 to 10 ns, against 1 to 2 ns for
100 ohm, reckoned and not measured; the analyzer samples every 10 ns at its fastest).

`board.py` attaches these as symbol fields (`Manufacturer`, `MPN`, `LCSC`, `Assembly`,
`Desc`, `Socket_*`, `Chip_Supply`), so they reach the schematic, the XML netlist and KiCad's
own BOM export, and it refuses to build when a part has no entry. `make fab` then runs
`fab_export.py`, which writes into `build/fab/`:

| file | for |
|---|---|
| `other-m68k-jlcpcb-bom.csv`, `-jlcpcb-cpl.csv` | JLCPCB: Comment/Designator/Footprint/LCSC Part #, and Designator/Mid X/Mid Y/Layer/Rotation |
| `other-m68k-pcbway-bom.csv`, `-pcbway-centroid.csv` | PCBWay: Item/Designator/Qty/Manufacturer/Mfg Part #/Description/Package/Type/Supplied By, and the centroid file |
| `other-m68k-customer-parts.csv` | the chips we fit after assembly (and who supplies each) |
| `other-m68k-bom-check.txt` | part numbers still marked `verify` in `parts.json`, assembled parts without an MPN, parts without an LCSC number |
| `other-m68k-gerbers.zip` | every Gerber and drill file in the directory |

`make gather` (`gather.py`) writes `parts-to-gather.csv` beside this file from the
schematic's netlist and `parts.json`: the checklist of what we buy and fit ourselves on
revision 2. It has each socket we solder, every part marked `customer`, the chips that go
into the sockets, the headers left off the order, and from `parts.json`'s `bench` list the
things for the bench that are not on the board (the right-angle socket for the FT232H, the
analyzers' chain wires, a Pico as a debug probe). Quantities are for two boards; the last
two columns are for ticking off by hand, and the file is rewritten whole each time. A part
whose number is still marked `verify` says so in its note.

Positions follow KiCad's own position-file convention (mm, Y up, KiCad rotation), which
both houses accept from KiCad users; `parts.json` `jlc_rotation.rules` (footprint regex ->
degrees) corrects the CPL for footprints JLCPCB's DFM preview shows turned. `verify: true`
marks a part number written from a data sheet or memory that has not been checked against a
distributor listing; clear the flag once it has.

## Editing the placement (`placement.json`)

```json
"board": {"width": 180, "height": 125, "corner_radius": 3, "layers": 4,
          "zones": {"In1.Cu": "GND", "In2.Cu": "VCC"}},
"checks": {"sockets": true},
"parts": {"U1": {"x": 100, "y": 85.5, "rot": 90},
          "U4": {"x": 126, "y": 113, "rot": 90, "keepout": [[x0, y0, x1, y1, "why"], ...]}, ...}
```

* `x`, `y` are the **centre of the footprint courtyard** in mm from the board's top-left
  corner (x to the right, y down). `rot` is in degrees in KiCad's sense (positive turns
  counter-clockwise on screen; a DIP is vertical at 0 and horizontal at 90). `side` is
  `top` (default) or `bottom`.
* Parts that are **not listed** are placed automatically next to the part named in their
  `PcbNear` schematic field (set in `board.py`: decoupling capacitors next to their IC,
  pull-ups next to the connector or IC they serve, the DAC resistors next to U11 ...),
  steered toward the anchor pads they connect to and never overlapping anything placed
  before them. Add an entry to pin one down.
* `auto.margin` is the gap kept between parts (mm), `auto.pitch` the search step. A part's
  extent is its courtyard plus its reference text, unless the reference is hidden.
* `texts` adds silkscreen text. Zones are full-board pours on the named layers.
* `fanout` names the plane nets whose SMD pads get a via each (see "Flow details").
* **Sockets are part of the placement.** Every DIP and PLCC part is placed with its
  *socket* footprint (`Package_DIP:*_Socket`, `Package_LCC:PLCC-84_THT-Socket`).
  `checks.sockets: true` makes `gen_pcb.py build` fail on any DIP/PLCC part with a
  bare-chip footprint; an optional `checks.zif: [refs]` demands a zero-insertion-force
  socket for the listed parts (rev B used it for the EPROMs; a ZIF footprint's courtyard
  must include the lever travel, e.g. the 3M Textool one in the `Socket` library is
  25.2 x 63.8 mm against 18.4 x 36.3 for a plain DIP-28 socket). The build prints the
  socket table (ref, footprint, courtyard size) so the sizes used for placement are visible.
* **Collisions are errors.** `gen_pcb.py build` stops when two listed parts' extents
  (courtyard plus reference text) overlap, naming both rectangles; set
  `"allow_overlap": true` on one of them if it is intended. A note is printed for
  courtyards past the outline (normal for edge connectors). KiCad's DRC checks courtyard
  overlaps again on the finished board, so a keepout that gets something placed in
  it by hand in KiCad is still reported.
* **Keepouts.** `"keepout": [[x0, y0, x1, y1, "why"], ...]` on a part (footprint-local mm,
  unrotated, y down, origin at the footprint anchor) adds a KiCad rule area on the part's
  copper side that forbids *footprints* (tracks, vias and pads stay allowed). Listed parts
  inside it fail the build, auto-placed parts avoid it, and DRC reports anything moved into
  it later. Use it for mechanical clearance a footprint does not model (an extractor tool,
  a heatsink, a lever on a socket whose footprint stops at the body).

* **Edge notches.** `"board": {"notches_from": ["J5"], "notch_allowance": 0.25}` cuts out of
  the board edge every rectangle the named footprints draw on User.Drawings, each made
  `notch_allowance` mm larger all round because the router leaves a radius in an inside
  corner. Revision 2 uses it for the composite jack, whose body has two toes below the board
  top at the edge ("Library choices"): the build prints each notch, 2.4 mm wide and 2.0 mm
  deep where the maker's drawing has 1.8 by 1.7.
* **Compact groups.** `"auto": {"compact_near": [refs], "compact_gap": 0.2}`: the parts that
  follow one of the named anchors (directly or through another follower) are packed by their
  courtyards with the smaller gap and get **no reference on the silkscreen**. A 0603's name
  takes more board than the 0603, and the RP2354B has some fifty small parts around it. The
  assembly drawing (F.Fab) still names them.
  A follower placed by hand in `"parts"` loses its name the same way; `"hide_ref": false` on
  its entry keeps it (the BOOTSEL button, J18), and `"hide_ref": true` takes the name off any
  hand-placed part (U16, J15 and J5, whose names took a strip of board the small parts need).
* **Islands.** `"board": {"islands": [{"layer": "In2.Cu", "net": "+3V3_RP", "rects": [[x0, y0,
  x1, y1], ...]}]}`: the union of the overlapping rectangles is a zone of that net with a
  higher priority than the layer's own plane, which the fill cuts out of it. The net is then
  a plane net like the two others: name it in `"fanout": {"nets"}` and in the Makefile's
  `--plane-nets`. The build ends with an error, after writing the board, if a via or plated
  hole of the island's net stands outside the island (it would touch nothing) or one of the
  plane's own net stands inside it (it would be cut off), each within 0.75 mm of the edge.
  Parts placed by the tool move from build to build, so a part on either net near the
  island's edge is better placed by hand.
* **Fanout toward the part.** `"fanout": {"inward": [refs]}`: the stubs of these footprints
  run toward the footprint's center instead of away from it: U16, whose supply pins have
  signal pins either side and 2.8 mm of bare board between the pad row and the center pad,
  and J15, whose ground pads between the pairs have free board only under the socket. A
  stub is checked at its own width along its whole length since 2026-12-09 (it was checked
  as a via at its midpoint, which refused every stub leaving a fine-pitch pad straight).
* **Copper by hand.** `"copper": {"via": {"diameter", "drill"}, "vias": [{"at": point}],
  "tracks": [{"points": [point, ...], "width", "layer"}]}`: locked vias and tracks for what
  neither the fanout nor the router does. A point is `[x, y]` in mm, a pad (`"U16-62"`, its
  center; `"J1-S1@2"` is the third pad numbered S1), or `["U16-62", dx, dy]`, that far from
  the pad's center, so the copper moves with its part. The net is that of the first pad
  named, or `"net"`. The fanout keeps clear of this copper and leaves alone any pad that a
  hand track or via of the pad's own net touches. Revision 2 uses it for the RP2354B's block
  ("The RP2354B's block by hand" below) and for the USB-C socket: its two pairs of ground
  pads run to the shell's plated holes beside them, and its two rows of data pins are
  joined pin to pin, D+ (A6 and B6) by a loop below the pads and D- (A7 and B7) by a loop
  above them, under the back of the socket's body, which needs no via (the router had left
  both unconnected, having only 0.8 mm vias for pads 0.5 mm apart). Not checked against
  GCT's drawing: that nothing bare under the USB4105's body reaches the D- loop, which
  the solder mask covers. A hand via that only the router will connect (one end of a pair
  that leaves the chip by a via) is a "via dangling" to the rule check until the board is
  routed; `make pcb-board` counts those apart and does not stop for them.
* **Cut-outs.** `"board": {"cutouts": [{"layer": "In1.Cu", "points": [[x, y], ...], "why":
  "..."}]}`: a rule area that keeps the zone fill out of a polygon on one layer and allows
  everything else, for a hole in a plane where a part's maker asks for one. Revision 2 has
  one, under the RP2354B's core regulator.
* **Followers wait for their anchor.** A part whose `PcbNear` anchor is itself placed
  automatically is placed after it (C35 follows U15, which follows U7); before 2026-12-08 the
  parts went in reference order and such a follower landed wherever the board was empty.

### A plate to print (`make mock`)

`make mock` (`mock_board.py`) turns the placed board, routed or not, into
`build/other-m68k/other-m68k-mock.stl`: a 1.6 mm plate with the board's outline and notches,
every drilled hole and slot 0.3 mm over the drill size (a printed hole comes out small), and
on the top face the outline and reference of each part that has holes or is larger than
20 mm^2, engraved 0.4 mm. Printed flat with the engraved face up, it takes the real
sockets, headers and jacks, so what stands where and what fouls what can be tried before
anything is routed: the two analyzers in J9 and J19, the JTAG adapter in J7 between the
CPLD sockets, the jacks against the case. It needs OpenSCAD and numpy; the plate and its
skin are rendered as two solids and merged as meshes (`enclosure/merge_stl.py`), because
OpenSCAD takes a second for each and many minutes for their union.

### Revision 2: first pass (2026-12-08)

`placement.json` is revision 2's since 2026-12-08, from an arrangement Brad looked at as a
sketch that day ("This looks like a fine layout to attempt to route"). **Settled enough to
print the plate:** the outline, the CPU, both CPLDs, the memory, the transceivers, the DUART
(3 mm right of rev C3's place), the buttons and LEDs, and the connectors. Back edge from the
left: J1 USB-C at 16, J2 serial A at 34, J11 serial B at 60, J5 composite at 79, J15 HDMI at
105 (mm from the left edge, center of the courtyard). Front edge: J16 and J17 USB-A at 19 and
38, J6 audio out at 55, J14 audio in at 69, J4 microSD at 86, J12 joystick at 113, the
buttons at 140 and 154. Left side: the analyzer sockets J9 at 4.5 and J19 at 19.5, turned
half a turn, each with its six arrays to its right. J7 is between the CPLD sockets with
2.1 mm of bare board between its plastic and each socket body.

**From the printed plate (Brad, 2026-12-09):** the JTAG header and the two analyzers fit as
placed, and the composite jack's toes fit its notches. Three parts moved for it: the joystick
socket J12 3.5 mm forward (y 122.0; the plugs in hand are 12.5 mm deep), the microSD socket J4
1 mm forward (y 116) so that it ends flush with the edge, and the RP2354B's debug header J18
1 mm toward the front (y 16.2), away from serial A's header. Some sockets are snug on the
plate, the flash chips' most (their courtyards are 0.6 mm apart), and Brad allows up to 10 mm
more board width for room; how to spend it is proposed and not decided.

**The board is 190 mm wide since 2026-12-09.** Brad, of the plate: "bring the two analyzer
sockets 2mm inward, please", after "I think it's probably okay to relax up to 10mm in width
if that helps give a little room", and with a proposal for the other 8 mm in front of him.
Everything but the two left mounting holes is 2 mm further right, which is the analyzer
sockets' 2 mm (J9 at 6.5, J19 at 21.5); the CPLD sockets are 4 mm further apart with J7
midway (4.1 mm of bare board each side of its plastic); the flash sockets are 2 mm further
from the CPU and from each other. So the positions above read, back edge: J1 18, J2 36,
J11 62, J5 81, J15 111; front edge: J16 21, J17 40, J6 57, J14 71, J4 88, J12 119, the
buttons at 148 and 162. `placement.json`'s comment has the same, and the generator of the
file keeps the 180 mm numbers with the shifts applied after them.

**Decided the same day** ("I think HDMI pair swap is fine, dropping silkscreen is fine, the
second 3.3V regulator will be great"): the pairs are swapped in the spec's `rp` table (GPIO
12 to 19 are now clock N, clock P, D0 N, D0 P, D1 N, D1 P, D2 N, D2 P, the socket's order);
the names of the RP2354B block's small parts stay off the silkscreen; and U28 with its
island is in ("The RP2354B's sheets" has the circuit). U28 stands between the composite
jack and the crystal with its tab toward the back edge, its output capacitor under it. The
island is the strip under the four buffers, the chip to just below its lower pads, a piece
at U17's supply pin, one in the slot between the CPLD sockets for the chip's lower left
corner, and the regulator; it keeps off the strip along the CPLD sockets' top edges, where
their 5 V capacitors stand. With it the build passes the design rule check with no
violation.

**Track rules (Brad, 2026-12-09: "Track changes sounds fine to me"):** tracks 0.2 mm,
clearance 0.15 mm, and 0.5 mm tracks for the supplies that are routed and end on no
fine-pitch pad (`+3V3` to the SD card, `VBUS`, the two USB sockets' 5 V, the joystick's
5 V). They are `b.rules` in `board.py`, which `gen_sch.py` writes into the project file as
the default class and a class "Power"; the design rule check and the router export both
read them from there (the export has `(class Power ... (width 500))`). `+1V1`, `RP_LX`,
`RP_AVDD` and `HDMI_5V` stay in the default class: they end on 0.2 and 0.3 mm pads that a
0.5 mm track cannot leave, and nothing here narrows a track at a pad. The fanout stubs are
0.2 mm with 0.15 mm clearance (`"fanout"` in `placement.json`).
**A correction with it:** rev C3 was not checked and routed at 0.25 mm and 0.2 mm, as this
file and Brad were told on 2026-12-08, but at 0.2 mm and 0.2 mm. The project file said 0.25,
and saving the board, which the tool makes from nothing, wrote KiCad's defaults over it
before the check and the export read it (rev C3's routed board has 5907 track segments, all
0.2 mm wide). `gen_pcb.py build` now puts the project file back after each save. So the
change for revision 2 is the clearance, 0.2 to 0.15 mm, and the wider supply class; the
track width is what rev C3 already had. At 0.2 mm clearance a 0.2 mm track leaves a 0.2 mm
pad between its neighbors with nothing to spare, which is why the clearance had to give.

**More depth does not place the capacitors** (Brad, 2026-12-09: "If the board was deeper
would that give more room to automatically place the capacitors?"; tried the same day on
copies of the placement). 5 mm more between the back strip and the CPLD sockets with nothing
else changed left 22 pads without a via against 19, because the tool gives each follower
the nearest free spot to its anchor however much board there is. `compact_gap` of 0.8 and
1.2 mm in place of 0.2 gave every capacitor pad its via at 1.2, but the capacitors then
stand 0.9 to 1.3 mm from the pad row on all four sides, in front of the signal pins, and
five to seven vias fell across the island's edge. So the block is placed by hand.

**The board is 130 mm deep** (Brad, 2026-12-09: "Yes", to the recommendation of 5 mm more
between the RP2354B and the CPLD sockets). Working the hand placement through from U16's
pin map had shown the bottleneck: between the chip's bottom edge (y 24.55) and the CPLD
sockets (their names at y 26.1, courtyards at 27.45) there was 1.6 mm of free board, and
that strip is where the core regulator's inductor and capacitors, the USB device pair's
resistors and the 3.3 V capacitors want to stand; and on the chip's right the HDMI wires
to pins 11 to 19 ran through where the pixel buffer U17 stood. The back strip stays where
it was: the back connectors, the RP2354B and its parts, the four buffers, the composite
network, the oscillator and the upper flash socket U2. The CPLD sockets and everything
level with or in front of them are 5 mm further forward, with the front mounting holes
(y 125) and the texts; the lower flash socket U3 moves with them, so the two flash sockets
are 5.6 mm apart instead of 0.6. The plate printed from the 125 mm board no longer fits
anything in front of the back strip.

**Trial route of the board as it stood** (2026-12-09, a copy in a scratch directory, the
block's small parts where the tool put them and 19 plane-net pads without a via;
freerouting 2.5.0, 40 passes allowed, no optimizer). It stopped itself after 35 passes and
2 hours with 60 connections unrouted, where rev C3 finished in 12 minutes with none. 37 of
the 60 touch U16 (its bus, pixel, HDMI, USB, debug and crystal pins), 17 touch CPLD1's
socket, and three are the USB-C socket's data pins. Passes took about 4 minutes each. It
also showed two faults in the export, since fixed: three ground stubs (Q1-4, U21-2, U22-2)
had lost their net, because a footprint placed a nanometer off put its pad on the other
side of a rounding from what the export wrote (`island_nets` now matches within 2 um and
works by connected piece, which hand copper also needs); and 13 of the 19 clearance
faults the router reports before it starts are the USB-C socket's two plastic-peg holes
against the socket's own pads, 0.175 mm away in the footprint, inside the 0.3 mm ring the
export draws round every unplated hole. Those are left: the ring is right everywhere else,
and no track fits through that gap anyway. With the hand copper the router reports 16
before it starts: 11 of those, and the five vias in U16's center pad, which it counts
against the pad they are in.

**Placed by hand the same day**, in the parts of the board the depth question does not
touch. The composite output's network stands under the serial B header beside its
transistor Q2: the emitter's 470 ohms (R45) and the 75 ohm output resistor (R46) left of
Q2 toward the 220 uF, Q2's capacitor C39 to its right, and below Q2 two columns of five
resistors with their summing-node pads facing each other 1.5 mm apart: the bias pair in
the top row (R43 to 5 V, R44 to ground), luma down the left (R35 to R38), sync and chroma
down the right (R39 to R42). The tool had spread them from x 18 to x 73. The JTAG
header's four resistors stand in the 3 mm either side of it (R10 and R9 toward CPLD2, R11
and R12 toward CPLD1). All are without silkscreen names, which did not fit. The island's
left edge moved from x 54 to 56.2 to leave C39's 5 V via outside it, with U20's capacitor
C73 placed above the buffer's supply pin, and CPLD2's capacitors C22 and C23 are placed
at the socket's top edge, from where the tool had sent them to its bottom edge.

**The RP2354B's block by hand** (2026-12-09 and 10, `"parts"` and `"copper"` in the
placement). Every part of the block has its place and the fanout finds a via for every
supply and ground pad on the board; the rule check has no violation.

* *The core regulator* is Raspberry Pi's own corner, which the data sheet (6.3.8.1) says to
  follow as closely as possible: the coordinates are read from their minimal design
  (RPI-RP2350A-MINIMAL R4, MIT license, <https://datasheets.raspberrypi.com/rp2350/Minimal-KiCAD.zip>)
  and turned half a turn about the LX pin. The input capacitor C62 stands across VIN and
  PGND right below pins 62 to 64 with the LX track between its pads, the output capacitor
  C63 below it, the inductor L1 below that; PGND meets the ground plane at one place, two
  vias beside the capacitors' ground pads, and not at the center pad (the hand track of
  the day before, from pin 62 to the center pad, is gone); +1V1 leaves by two vias beside
  the output capacitor, where the feedback pin joins it; the analog supply's capacitor C67
  has its own ground via and the 33 ohms R67 stands beyond it. Two footprints are theirs
  too, in `lib/other-m68k.pretty`: `C_0402_1005Metric_RP`, an 0402 with its pads 0.56 mm
  apart (KiCad's are 0.40) and a pad clearance of 0.125 mm, for C62 and C63, and
  `L_Abracon_AOTA-B201610S`, whose pad 1 is the end with the dot. **L1's pad 1 is now
  +1V1** (it was LX): the dot goes to the output capacitor (data sheet Figure 26), and pad
  1 is the dotted end in Raspberry Pi's design as well. The data sheet also asks for no
  copper under the LX node on the layer below (Figure 27): `"board": "cutouts"` cuts the
  ground plane there in the figure's shape, which takes in the LX track, the inductor,
  the output's two vias and the VIN and FB pins and leaves the capacitors' ground pads and
  their two vias on solid plane. The 3.3 V island two layers down is not cut.
* *1.1 V* reaches the three DVDD pins (10, 32, 51) by a via under the chip at each, joined
  on the bottom layer to the regulator's two; each pin also has its 100 nF on a track
  straight out from the pin (C65 right, C64 behind, C66 left).
* *3.3 V*: the twelve pins reach the island by vias under the chip. Pins that stand side
  by side share a via (59 and 60; 68 and 69), pin 50's is set off from pin 51's, VIN's is
  by hand because the pin also runs out to C62; the rest are the fanout's. The ten 100 nF
  stand where there is room for a via at each end (4.3 x 1.05 mm each): one right of the
  chip between the HDMI and pixel wires, six left of the regulator and three below it,
  between the CPLD sockets. They are 3 to 12 mm from their pins by way of the planes,
  which is further than a capacitor at each pin; the pins' sides are taken by the bus,
  the HDMI pairs and the pixel wires.
* *HDMI*: each pair runs from the socket's pads into its protection array's far pads,
  through the array, and to its two 270 ohm resistors, whose row is 0.4 mm further forward
  (y 14.3) so that a 0.6 mm ground via for each array fits between the array and the row,
  with one wire of each inner pair passing under it. From the row the eight wires go down
  and left to pins 11 to 19 as nested corners, each at its pin's own height. All of it is
  drawn by hand; the two halves mirror each other about x 109.
* *The pixel buffer U17* is 3.5 mm forward of where it was (y 24.5), clear of the HDMI
  wires, with its capacitor C70 beside its supply pin; the eight pixel wires from pins 1
  to 4 and 77 to 80 reach its pads in order, left to the router.
* *USB*: the device pair runs past the regulator to its 27 ohms below the chip, as in
  Raspberry Pi's layout; the two host pairs run on the top layer from pins 6 to 9 to
  their 27 ohms right of U17, about 25 mm of track from the chip (Raspberry Pi
  asks for them close to the chip; at 12 Mbit/s that length is not a transmission line,
  my judgment and not a measured one). The system clock leaves pin 20 by a via, being
  boxed in by the HDMI wires.
* *Between the CPLD sockets*, above the JTAG header: the LED D9 and its resistor, the test
  pad TP8, and USB_B_FLT's pull-up; USB_A_FLT's is below the chip's right corner. The
  regulator U28's output capacitor is under it and its input capacitor right of it.
* *The island* covers the strip under the buffers, the chip and what is below it down to
  the JTAG header's first pin, U17's supply pin, and U28.
* *Rules*: the hand tracks from pins 61 and 65 to 67 are 0.15 mm wide with 0.15 mm
  between them, as Raspberry Pi's are (0.2 mm tracks do not fit side by side out of pins
  0.4 mm apart and past the capacitor's pad); the project's smallest track is 0.15 mm and
  its smallest clearance 0.125 mm (the two capacitors' pads against the LX track, 0.13 mm)
  for that. The default class stays 0.2 and 0.15. JLCPCB's limit is 0.09 mm for both.

Not done: the texts; the capacitors and pull-ups of the two CPLD sockets, which the tool
places (CPLD1's are mostly along its left and bottom edges now); and the footprint paper
checks before the order.

**The board is 200 x 140 mm** (Brad, 2026-12-10: "I am in favor of adding more depth,
ballooning parts apart, etc.", having offered that size for $4 more on five boards). The
room goes where the first routed trial was fullest and where the big parts stood a
millimeter apart, not to the edges. A map of that trial's copper in 5 mm squares showed the
two routing layers 21 % used over the whole board, the front 25 mm almost empty, and the
band between the CPLD sockets and the CPU, with the CPU's upper pin row, at 50 to 70 %.
Across: 2 mm more between the analyzer block and the DUART, 3 between the DUART and CPLD2,
3 between CPLD1 and the bus transceivers, 2 between those and the flash sockets (those
gaps were 1.0, 1.3, 0.5 and 0.8 mm between courtyards). So the DUART's column is 2 mm
further right, the CPLD sockets with everything behind and in front of them 5 (the
RP2354B's block and the back connectors from serial B on among them, moved as one piece
with their hand copper, island and cut-out), the transceivers 8, the memory 10. In depth:
7 mm more between the CPLD sockets and the CPU, which moves the CPU and the flash sockets,
and 3 mm between the back strip and the RP2354B: the chip and everything in front of it
(buffers, composite network, analyzer block, DUART, CPLD sockets and on) stand 3 mm
further from the back connectors, the crystal, the regulator U28 and the HDMI parts, which
stay with the BOOTSEL button, the debug header, the oscillator and the two SRAM sockets.
Those 3 mm were first put in front of the CPU and moved the same day: the pockets behind
the chip, where its top row's sixteen signals turn away or drop to the bottom layer, were
1.8 mm (left) and 3.2 mm (right) deep, and two routes of the larger board each left two
or three of exactly those pins unconnected. The front connectors are 10 mm further
forward than on the 190 x 130 mm board and 5 mm further right from audio out on; the
USB-C socket and serial A are where they were. No plate printed before this fits.

### Routing revision 2 (2026-12-09 and 10)

Four trial routes of the 190 x 130 mm board with the block placed by hand, each on a copy
in a scratch directory (freerouting 2.5.0, no optimizer), and what they settled:

| trial | vias | router's neckdown | router clearance | passes, time | left unconnected (KiCad's check) |
|---|---|---|---|---|---|
| 1 | 0.8 / 0.4 mm | on | 0.15 mm | 40, 68 min | 6 |
| 2 | 0.6 / 0.3 for the RP2354B's nets only | off | 0.16 | stopped at 26, 60 min | 33 (the router's count) |
| 3 | 0.6 / 0.3 | off | 0.16 | stopped itself at 27, 57 min | 21 |
| 4 | 0.6 / 0.3 | on | 0.17 | stopped itself at 40, 48 min | 0 |

* **Neckdown stays on.** freerouting's "automatic neckdown" narrows a track where it is
  squeezed: to 75 % (0.2 mm to 0.15, about a meter of the 26 m in trial 1) and in a few
  dozen short places to 60 or 50 % (0.12 and 0.10 mm). No setting holds it at 0.15
  (`neck_width_um` does not). Without it the router leaves bus lines unconnected. So
  `gen_pcb.py ses --min-track 0.15` widens what is narrower back to 0.15 mm when the route
  is brought in (40 segments in trial 4), and the rule check after says whether that fits.
  The board's rules are then: tracks 0.2 mm, necked to 0.15 where the router is squeezed.
* **Vias are 0.6 mm on 0.3 mm holes**, the router's and the fanout's (`b.rules` in
  `board.py`, `"fanout"` in the placement); rev C3 had 0.8 on 0.4, and the project's limits
  always allowed 0.6 and 0.3. By reports of JLCPCB's order form a hole of 0.3 mm or more
  costs nothing extra (to be seen on the form).
* **The router is given 0.02 mm more clearance than the rule** (`dsn --clearance-margin`),
  because it rounds: trial 1 had a via 0.139 mm from a track under the 0.15 mm rule. Trial
  4 still had one at 0.144 mm.
* **Export faults found on the way**, fixed in `gen_pcb.py`: KiCad joins track segments
  end to end into one wire of three points, which `island_nets` did not read, so two hand
  wires and a via lost their net; and the outline given to the router was shrunk by scaling
  toward the board's center, which moved the sides of the composite jack's notches the
  wrong way (a track of trial 3 stood 0.43 mm from a notch). It is a true inward offset now.
* **Trial 4 says the 190 x 130 mm board can be routed**: nothing unconnected, and two faults
  left, the 0.144 mm clearance and a ground pin of CPLD2's socket with one spoke to the
  plane. The larger board was decided while it ran, for margin and not from need.

**The 200 x 140 mm board is routed** (`make route`, 2026-12-10): nothing unconnected and
no rule violation; 27.8 m of track, 26.3 m of it 0.2 mm wide, 1.0 m necked to 0.15 mm (864
segments, 32 of them widened from less), the supplies 0.5 mm; 956 vias, all 0.6 mm on
0.3 mm holes. It took four runs of about 35 minutes, and what each left says what the
router cannot do by itself around the RP2354B:

| run | change | left unconnected |
|---|---|---|
| 1 | the larger board, router clearance 0.17 | 2 (debug pin 34; one USB host line), and a widened track 0.147 mm from its neighbor |
| 2 | C64 straight behind pin 32 with the crystal's two tracks drawn; router clearance 0.18 | 5, then 3 after a second stage (pins 28, 39, 52) |
| 3 | 3 mm between the back strip and the chip; C66 off pin 52's height | 2 (pin 28; a USB host line whose via the pruning had wrongly taken) |
| 4 | the USB host pairs and the back-right pins drawn by hand | 0 |

* **Two stages.** The router stops itself when its score no longer improves, which is
  with half a dozen connections still open (by its own count, which runs a few high).
  `make route` then exports the routed board and runs the router again from its own
  result, where it has only the leftovers to solve; that took run 2 from 5 to 3 and
  costs about 8 minutes.
* **Router clearance 0.18 mm** against the 0.15 mm rule (`--clearance-margin 0.03`): a
  track necked to 0.11 mm and widened back to 0.15 comes 0.02 mm nearer its neighbors,
  and the router's own rounding takes up to 0.01 more.
* **Hand vias the router did not use are taken out** (`gen_pcb.py prune`, from the rule
  check's "via dangling" list, with the track end that led to them), except on a net that
  is not fully routed, where the via is where the missing connection would arrive.
* **Drawn by hand since the block's first placement:** the crystal's two tracks (XOUT a
  quarter millimeter right of its pin and back to the 1 k, XIN over pin 29's column to the
  crystal), because C64 stands straight behind pin 32 and reaches over pin 31's column;
  the two USB host pairs as four top-layer tracks from pins 6 to 9 past C65, over the
  pixel buffer's top edge and down to their resistors, as nested corners with no via
  (the staircase of vias first drawn left one or another of the four unrouted in every
  run); and the seven signals behind the chip's right half (pins 21 to 23 and 25 to 28),
  each straight back to a via of its own, the vias in a staircase 0.7 mm apart so that
  each stands where the tracks of the pins to its right have ended. C65 stands close
  beside pin 10 and C54 below the chip's right corner, out of the USB tracks' way.

**Not settled:** the small parts. The first run of the
tool showed that the strip behind the back connectors does not hold the RP2354B's parts the
way the sketch had them: the automatic placement pushed the crystal, the HDMI resistors and
protection, and the core regulator's inductor to the far side of the board. What was changed
in answer, and is in the file: U16 turned so that its HDMI pins face right, with the HDMI
socket to its upper right instead of straight behind it (that leaves room between them for
the eight series resistors and the two protection parts, and puts the buffers' pins on its
left); X1 3 mm right; the BOOTSEL button and the debug header J18 moved to the back left
corner under the USB-C socket; the followers of U16, J15 and the four buffers packed as a
compact group, which leaves their names off the silkscreen (a trial then; agreed
2026-12-09). It is still not good enough: about fifty parts of that block want placing by
hand, the crystal and the HDMI path first. Also open: the 3.3 V supply, which is a routed
net from the regulator at the front and should get a wide track or a second regulator near
U16; and the order of the four HDMI pairs on U16's pins, which crosses the socket's order
pair by pair (the socket has D2, D1, D0, clock from the left; the chip's pins give D1, D2,
clock, D0 whichever way it is turned), so either the spec's `rp` table swaps them, which the
chip's HSTX block allows for any of its eight pins, or each pair changes layer once.

**Second pass the same day: the HDMI path and the crystal are placed by hand**, and the
check is down to two violations (a ground stub 0.175 mm from U16's pad 61, and one
silkscreen overlap). From the socket's pads toward the chip: the two protection arrays U25
(D2, D1) and U24 (D0, clock) directly behind the pads, then the eight series resistors in
one row in the socket's order, P and N of a pair side by side, then U16's pins; the socket's
5 V switch U23 and its capacitors to the right of the row. The arrays' far pads (6, 7, 9,
10) connect to nothing inside the part (TI SLVSBO7) and are now on the same nets as the
pads opposite them (`board.py`), so each wire runs straight through its array instead of
ending on it. The crystal Y3 is behind pins 30 and 31, turned a quarter so XIN and XOUT
reach it without crossing, with R68 and its two capacitors beside it; the composite
output's 220 uF (C40) moved to the left of J11 out of its way. That the eight pins can
carry the pairs in any order is confirmed by Raspberry Pi's own example, which sets each
pin's source and inversion separately (`hstx_ctrl_hw->bit[n]` in pico-examples,
`hstx/dvi_out_hstx_encoder`).

What that pass showed, not acted on yet:

* **The track rules must be finer than rev C3's** (decided 2026-12-09, below, where the
  figures given here for rev C3 are corrected). U16's pads are 0.2 mm wide on a 0.4 mm
  pitch, so a 0.25 mm track with 0.2 mm clearance cannot leave a pad beside its neighbors.
  JLCPCB's limit for 1 oz multilayer boards is 0.09 mm track and gap (its capabilities page,
  read 2026-12-08), so 0.2 mm tracks with 0.15 mm clearance are well inside it. Neither
  `gen_sch.py`'s project file nor the DSN export has more than the one default class today;
  a wider class for the supply nets (3.3 V, 1.1 V, the USB sockets' 5 V) is wanted too.
* **U16's supply pins.** It has twelve 3.3 V pins and three 1.1 V pins spread over all four
  sides, between signal pins, and the board has no 3.3 V plane. Capacitors set against the
  pads, as the tool places them, block the signals beside them. What fits a chip like this:
  each supply pin goes inward to a via under the chip (there are 2.8 mm between the pad row
  and the center pad), the capacitors stand a little way out, and the 3.3 V is a plane under
  the block. Proposed to Brad, not decided: a second AP2114H beside the block on its own net,
  and that net as an island in the 5 V layer under U16 and the four buffers. The same part
  as U12 adds no extended-part fee (the quote charges per kind).
* The ground stubs with no room, and the parts the tool placed badly, are settled by the
  hand placement of 2026-12-09 and 10 above.

Layout rev C2, which the rest of this section still describes (180 x 125 mm, 4 layers: F.Cu / GND / VCC / B.Cu, all parts on top; the
sheet's bottom edge is the machine's front, the top edge its back):

* Back edge, left to right: J1 USB-C, J2 serial A, J11 serial B, J5 RCA, J10 S-video; the
  AD724 video section (U11, Y2, the DACs) right of the S-video jack above CPLD1, X1 next to
  it. Front edge, left to right: J3 PS/2, J6 audio, J4 microSD (U12, the 3.3 V LDO, behind
  it), J12 the joystick port with U14 beside it (rev C3), then SW1 reset and SW2 NMI with the three LEDs D5 power, D3 LED0, D4 LED1 behind them,
  labelled on the silkscreen, so a case can expose the front. Left edge: J9 logic analyzer
  (2x15, gusmanb pinout, 100 ohm series arrays RN1-RN6 beside it; see ORDER.md) and J7 JTAG,
  used with the case off.
* U10 DUART stands vertically left of centre under the two serial headers; Y1 and U13 below it.
* U7 (CPLD2, I/O) left of centre; U6 (CPLD1, bus and memory) right of centre next to the
  SRAM pair U2/U3 (top right, horizontal) and the two bus transceivers U8/U9 (SOIC-20,
  under the SRAMs). U1 lies horizontally under both CPLDs.
* The two flash chips U5 (odd) and U4 (even) stand vertically at the right edge next to the
  CPU's end (plain DIP-32 sockets). The dedication text sits under the SRAMs, right of the bus
  buffers (rev C3 moved it there to make room for the joystick port).

Rev A had CPLD1 on the left and the memory stacked down the right edge, which put the
whole bus across the board; rev B put the memory along the bottom and every connector on the
left and top edges; rev C2 (2026-10-21) sorted the connectors into a front and a back,
moved the buttons and LEDs to the front, added the S-video jack and replaced the expansion
header by the second serial header.

Knobs the author may want to turn: board size, which edge the video connectors use,
whether the SMD passives should go to the bottom side under the sockets (`"side":
"bottom"` per part, not yet exercised), and the netclass (0.25 mm tracks, 0.2 mm
clearance, 0.8/0.4 mm vias in `gen_sch.project_json`).

## Description API (`gen_sch.py`)

```python
from gen_sch import Board

b  = Board("other-m68k", title="...", rev="A")
b.sheet("cpu", "68000 CPU")                                  # optional titles
u1 = b.part("U1", "CPU_NXP_68000", "MC68000P",               # ref, library, symbol
            "Package_DIP:DIP-64_W22.86mm_Socket", "MC68000P12",  # footprint, value
            sheet="cpu", PcbNear="U6", dnp=False)            # sheet, extra fields, DNP

u1.pin("A1")        # by number ("29"), by name ("~{AS}") or cleaned name ("AS", "R/W", "VCC")
u1.pins("VCC")      # every pin matching (the 68000 has two VCC and two GND pins)

b.net("ROMCS", u1.pin("AS"), u2.pin("CE"))                  # a named net
b.bus("A", 1, 23, u1, (u3, "A{}", -1))                       # nets A1..A23 with pin templates
b.power("VCC", u1.pins("VCC"))                               # power net: symbols + one PWR_FLAG
b.power("+3V3", u12.pin("VOUT"), flag=False)                 # driven by a power_out pin: no flag
u1.nc("BR", "BG"); u6.nc_unused = True                        # no-connect flags

b.check()            # warnings: unconnected pins, single-pin nets, off-grid pins, hidden-pin traps
b.write("build/other-m68k")
b.expected_nets()    # {net: {(ref, pin number)}} for check_netlist.py
```

Rules enforced: a pin is in one net only; pins stacked at the same symbol location (hidden
second VCC/GND pins of the 68000, the ATF1508's six VCCIO and eight GND pins, USB-C B9/B12)
must all be in the net because KiCad connects them by position; a hidden pin not stacked on
a visible one cannot be wired. Symbol libraries are looked up in the system directory first
and then in `kicad/lib/`.

Each power net gets an anchor on the first sheet, a power symbol with its PWR_FLAG. A net
that has no pin on that sheet and no label anywhere (`+1V1` since 2026-12-09, when all its
pins on the rp sheet came to carry power symbols) also gets two global labels on the
anchor: ERC calls a power symbol wired only to a flag "pin not connected", and one label
alone would be "global label only once".

## Flow details

* `gen_pcb.py build --placement` loads footprints from the system `.pretty` libraries or
  `lib/`, strips footprint graphics on Edge.Cuts (the CUI audio jack footprint carries a
  "board edge here" line that would break the outline) and silkscreen that would cross the
  board edge, places, draws the rounded outline, adds the zones, saves, then **reloads the
  file to fill the zones** (`ZONE_FILLER` segfaults on a board built in memory without a
  project behind it).
* The physical stackup table is not reachable from the Python API in 9.0.9; the board has
  4 copper layers and KiCad applies its default 4-layer stackup when plotting.
* **Power planes and freerouting.** freerouting cannot be trusted with copper areas (the
  2.5.0 native CLI dies in GraalVM serialization as soon as the DSN contains a plane or a
  footprint keepout) and ignores `(type power)` layers. So the planes live in KiCad only:
  * `gen_pcb.py build` adds a **fanout**: every SMD pad on GND or VCC gets a locked via
    (0.8/0.4 mm) and a short locked stub, placed with copper and hole clearance against all
    other pads and vias (`"fanout"` in `placement.json`, 133 vias on this board). THT pads
    reach the planes through their barrels, so after the zone fill GND and VCC are complete
    before routing starts (464 -> 331 ratsnest lines).
  * `gen_pcb.py dsn --power-layers In1.Cu,In2.Cu --plane-nets GND,VCC` exports a
    **2-layer DSN**: planes dropped, inner layers removed, GND/VCC taken out of the routed
    network, footprint `(outline)` and `(keepout)` groups stripped. Each fanout stub (SMD
    pad + track + via) is kept as its own one-pin net (`GND__12` ...) so the router sees a
    finished connection (one net per connected piece of locked copper, named for its first
    pad, `GND__C12-2`: a fanout stub is a piece of one pad, hand copper that joins pads is
    one piece with them all; a footprint's GND pads are otherwise kept
    apart, or the router wires them to each other through the part) instead of netless
    items on top of each other, which freerouting counted as 309 "unfixable clearance
    violations" and scored against every pass. The fanout itself keeps every via 0.25 mm
    off its own pad (solder dam) and clear of all other pads, stubs and footprint
    keepouts. The board outline in the DSN is shrunk by 0.6 mm because freerouting
    routes right up to it while KiCad wants 0.5 mm edge clearance. Three cosmetic
    violations remain in freerouting's report: the microSD socket's keepout obstacles
    overlap its own shield pad. What KiCad does not export is synthesised as netless pins
    (= obstacles): NPTH holes (circle, drill + 0.6 mm) and footprint keepout zones (the
    Hirose microSD socket's), so the router keeps the hole and keepout clearances.
  * `gen_pcb.py ses` removes the board's unlocked tracks (the session carries them again),
    renames the session's `Via[0-1]` padstacks to the 4-layer form, forces every via to a
    through via (KiCad would otherwise read them as blind vias) and refills the zones.
* **Which freerouting.** The 2.5.0 native CLI crashes (`java.lang.Number` serialization)
  when it snapshots the board after a pass, then sleeps forever at 0 % CPU; the 2.1.0 jar
  runs on Java 21 but ignores the pass limit and never finishes (it plateaued at 14-25
  unrouted for 40 passes here). The 2.5.0 **jar on Java 25** (portable Temurin JRE in
  `~/.local/jre25`, `JAVA=...` to override) honours `--router.autorouter.max_passes`,
  writes the session at the end and reports its pre-existing clearance violations up
  front; `--router.fanout.enabled=false` keeps its own SMD fanout stage off (it only adds
  dangling vias here). About 30-40 s per pass on this board. `make route` runs it through
  `route_watch.py`, which every `ROUTE_WATCH` seconds (default 900) compares the number of
  `pass #` lines in `build/other-m68k/route.log` and the process's CPU time with the
  previous check and kills a run that moved on neither, printing the log tail and exiting
  3; otherwise it prints a one-line progress status per check.
* DRC is run with `--severity-all`; the Makefile fails on any violation including warnings.
  Before routing the ratsnest shows up as `unconnected_items` and is allowed; after routing
  `make route` reports the remaining unrouted count (it does not fail on it).

## Known limitations

* **Serial mouse: rev C3 only.** On revision 2 the mouse is a USB one on the RP2354B, and J11
  no longer powers an adapter (2026-11-29). What follows is the rev C3 decision of 2026-10-20: an
  adapter, not a board change. A Microsoft/Logitech
  serial mouse (1200 baud 7N1, RS-232 levels, powered from RTS/DTR) hangs off DUART channel
  B on the serial B header J11 (FTDI pinout: GND 1, TXD 4, RXD 5; rev C1 had it on the
  expansion header) through a small MAX232 adapter: one receiver mouse TXD -> RXDB, one driver
  TXDB -> mouse RXD (idle negative = the mouse's negative rail), the other driver(s) holding
  RTS and DTR positive. The adapter schematic and the channel-B mouse driver are on the list;
  the main board is unchanged.

* **For the next board revision, from the first case assembly (2026-11-21;** details and
  measurements in `enclosure/README.md`, "First assembly"**).** Not decided yet:
  * J5 RCA: the jacks in hand have toes that hang over the board edge and do not suit the
    footprint or the case; another jack is to be chosen and the footprint checked against it.
    Revision 2 (2026-12-08): the same jack, with the two notches in the board edge that its
    maker's drawing asks for and rev C3's board lacked ("Library choices", the RCA row).
  * J2/J11 serial: right-angle 1x6 headers reached through a wall notch are not practical in
    the case as rev C3 has them. Decided for revision 2 (2026-11-29; `docs/rev2-plan.md`,
    "Serial"): they stay 6-pin FTDI headers, as right-angle parts in the horizontal footprint,
    each with 25.4 mm of the back edge to itself so that two FTDI breakouts (17.9 mm wide) go
    in side by side through the wall. The USB-serial bridge and the RS-232 port that were
    options here are not taken, and J11 is wired as J2 is (pins 3 and 6 not connected). Open:
    which end pin 1 is at for a breakout to lie component side up, and how far the pins reach.
  * J6 audio: the jack's nose reaches 2.3 mm past the front edge and the case's round opening
    is closed beneath it. Opening the case slot to the split fixes it without a board change;
    moving the jack back is the board-side alternative.
  * J4 microSD: the socket sits too far from the front edge for the card to be latched or
    released through the case wall; move it forward (about 1.5 mm is available before the
    pads reach the edge) together with a finger recess in the case wall.

* **For the next board revision, from CPLD bring-up (2026-11-20/21).** Not decided yet:
  * JTAG TCK signal quality. Seen on the first rev C3 board: with two blank chips the chain
    scanned and CPLD1 programmed and verified in U6. With the CPLD1 image running, OpenOCD
    reported `tap1.tap: IR capture error; saw 0x3ff not 0x1` at init, carried on, and the
    CPLD2 program failed its first verify word; the chip in U7 then stopped answering JTAG
    until it was erased alone in Griffin's ENGINE socket. Both chips program correctly one at
    a time in that socket. The cause is not established (no scope capture of TCK yet); the
    layout facts are that `JTAG_TCK` is about 152 mm of unterminated 0.15/0.2 mm trace from J7
    to both chips with no series resistor (TMS and TDI are about 180 mm), driven by an FT232H
    over jumper wires. Options: a 33 to 100 ohm series resistor on TCK at J7 (and on TMS, TDI,
    TDO for symmetry), a footprint for a small capacitor or an AC termination from TCK to GND
    at the far chip, TCK routed as one short daisy chain J7 -> U6 -> U7 with J7 next to the
    CPLDs, and a pull-down on TCK so it is defined with no adapter attached.
  * J7 pinout. The ByteBlaster 2x5 needs an adapter or five loose jumper wires for the
    FT232H/UM232H, which has GND, D0 (TCK), D1 (TDI), D2 (TDO), D3 (TMS) in one row. Option: a
    1x5 or 1x6 header in that order (with a ground beside TCK), in place of or beside J7.
    Revision 2 (2026-12-08) has the 1x5 in J7's place, the series resistors, the pull-down
    and the capacitor's pads ("JTAG header" above); the routing is for the layout.
  * J9 does not match the analyzer's level-shifter board (seen 2026-11-22 on the gusmanb
    Pico 2 analyzer in hand). The shifter header is 2x16: twelve channel rows (24|1 down to
    13|12, numbered from 1), then 3V3|3V3, 5V0|5V0, TRG|VRF, GND|GND. J9 is 2x15 with the
    twelve channel rows in the same pairing but GND on row 13 (pins 25/26) and rows 14-15
    open, so a straight 2-row cable would put the shifter's 3V3 row on our ground and leave
    its GND row unconnected. The two columns are also mirrored: seen from the mating side
    with channel 1 at the top, the shifter's 1..12 column is on the right (its upper pin row,
    judged from a photo of the right-angle header, not measured) and J9's is on the left, so
    a straight ribbon would deliver signal n on analyzer channel 25-n. Rev C3 is used with
    single jumper wires. Next revision: 2x16 with the two columns swapped (check against the
    analyzer with a meter first), rows 13-15 open, GND on row 16, and silkscreen channel
    numbers 1-24 to match the analyzer. Both headers are pins, so the cable is socket-to-socket either way.
    Revision 2 (2026-12-08) has two 2x16 sockets the analyzers stand in, with the pins taken
    from the analyzer's own board file ("Analyzer sockets" above).
  * Scope ground points. Rev C3 has one ground pad (TP4, at the composite jack); probing
    during bring-up wanted a ground within a probe lead of every area. Add several wire-loop
    ground test points (through-hole loops a probe ground clip holds on to): near the CPU,
    the CPLDs, the flash/RAM, the video section and J9.

* **For the next board revision, from video bring-up (2026-11-23).**
  * **J5 RCA pads are swapped.** On the first rev C3 board the jack's shell measures 0 ohm
    to TP1 (VIDEO) and its centre pin 0 ohm to TP4 (GND). The netlist is right (pin 1
    centre, pin 2 shell); the footprint `RCA_CUI_RCJ-041_Horizontal` numbers the pads the
    wrong way round: its front slot (x = 4) is the shell tab and its rear slot (x = 8.5) the
    centre contact, the opposite of what its description says. The footprint was drawn from
    the drawing and not checked against a part. Swap the pad numbers (and fix the
    description) when the jack is replaced, and check the result with a meter before
    ordering. On rev C3 a TV on J5 gets inverted video and does not sync; a cable with its
    tip on the shell and its shield on ground gives a good picture. The pad numbers were
    swapped in the footprint on 2026-12-08, for revision 2; the meter check stands.
  * **J3 (PS/2) and J10 (S-video) are unverified** for the same reason: check each pin with
    a meter against the netlist before trusting them.

* The schematic is a generated, label-per-pin drawing: correct and ERC-clean, but not a
  pretty hand-drawn sheet. Everything connects by global label name.
* The two project footprints (mini-DIN, RCA) were drawn from the manufacturers' PCB layout
  drawings and have not been checked against physical parts; compare with the jack you buy
  (the MD-60SM changed its PCB layout in March 2022, the footprint follows the older,
  larger-hole drawing which also fits most generic PS/2 jacks).
* Placement is a first proposal: decoupling capacitors and pull-ups are auto-placed next to
  their anchors, not hand-optimised, and every SMD part is on the top side.
* Autorouting results depend on freerouting's run; see the numbers in the final report
  and `build/other-m68k/drc-routed.json`.

## Pitfalls found (kept from the spike, still true)

* **Library tables.** A fresh account has no `~/.config/kicad/9.0/sym-lib-table`, so the
  generator writes project-local tables using `${KICAD9_SYMBOL_DIR}` / `${KICAD9_FOOTPRINT_DIR}`.
* **Y axis.** Library symbols have y up, schematics y down. Global label rotation per outward
  direction: left = 180/right, right = 0/left, down = 270/right, up = 90/left.
* **Power symbols** only fit at the end of upward (VCC-style) or downward (GND-style) stubs;
  sideways pins get a global label instead. A power net whose sideways pins produced exactly
  one label gets a partner label at its anchor, or ERC reports "global label only once".
* **PWR_FLAG + power_out** on one net is an ERC error, hence `power(..., flag=False)` for +3V3.
* **Hidden stacked pins** must be listed in the net (`check()` enforces it).
* **No-connects.** Every unconnected visible pin needs a `(no_connect)` marker.
* **Instance paths.** Child-sheet symbols use `/<root-uuid>/<sheet-symbol-uuid>`.
* **pcbnew Python quirks.** `BOARD.GetLayerID("F.SilkS")` returns -1 (use the `pcbnew.F_SilkS`
  constants); `PCB_TEXT` on an undefined layer makes the saved board unloadable;
  `ZONE_FILLER` needs a board loaded from disk.
* **kicad-cli pcb has no netlist import**; `pcbnew` does it.

## release/

`make release` copies the finished design into `kicad/release/`, which is tracked in git: the
KiCad project with the routed board, the schematic PDF, placement/routing SVGs and the fab
package (`release/fab/`). The autorouted board is not reproducible from the sources (it is a
freerouting run), so this directory is what another machine should `git pull` to review the
design or upload to PCBWay. Regenerate it after every `make route` / `make fab`.
