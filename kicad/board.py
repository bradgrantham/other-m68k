#!/usr/bin/env python3
"""board.py - the other-m68k single-board computer as a gen_sch.Board.

    python3 board.py [outdir]      writes outdir/other-m68k*.kicad_sch, .kicad_pro, lib tables

This is board revision 2 as far as its circuit is decided (2026-12-05): the clock, the CPU
part, video from resistors, the audio pulse's divider, the audio input, and the RP2354B
decided on 2026-12-04 with its four buffers, the HDMI socket, two USB-A sockets and the
USB-C socket's data pair (sheets "rp" and "sockets"; the PS/2 sockets are gone).  It makes
a schematic that passes ERC and the netlist check.  It does not make a board:
placement.json, the routed board in release/ and the order files are still rev C3's, and the
connectors that docs/rev2-plan.md leaves open (the serial headers J2 and J11) are drawn
as rev C3 had them.  The analyzer sockets J9 and J19 and the JTAG header J7 are revision
2's (2026-12-08).

Sources of truth (read these before changing anything here):
  spec/board.json, generated/HARDWARE.md       what the board does; every resistor and
                                                capacitor of the video network (video.dac),
                                                the audio output (audio) and the audio input
                                                (audio_in) is read from the spec below
  docs/architecture.md                          buses, DTACK sharing, reset (section 6)
  docs/rev2-plan.md                             the video output stage, the audio input
  hdl/pins_cpld1_mmu.json, hdl/pins_cpld2_io.json  CPLD signal -> PLCC84 pin (loaded below)
  spec/board.json "rp"                          which RP2354B GPIO is which signal (read below)
  docs/rp2350-proposal.md                       why the RP2354B is there and what it does
  data sheets                                   every pin number below was checked against
                                                MC68000UM (DIP-64), MC68681 Table 2-1,
                                                ATF1508AS pinout tables, SN74AHCT245,
                                                TLV3201 (TI SBOS561C, DBV package) and
                                                MCP6561 (Microchip DS20002139E, SOT-23-5);
                                                for the RP2354B's sheets: RP2350 data sheet
                                                release 9 (Table 1674, Figure 22), "Hardware
                                                design with RP2350" release 3, SN74LVC541A
                                                (TI SCAS298), TPS2051C (TI SLVSAU6, DBV),
                                                AP2331 (Diodes), TPD4E05U06 (TI SLVSBO7, DQA),
                                                USBLC6-2 (ST, SOT23-6L), SRV05-4 (ProTek)

Net naming: active-low signals keep the plain spec name (AS, DTACK, ROMOE, SYSRESET ...);
the polarity is documented in the spec.  D0..D15 is the CPU data bus, MD0..MD15 the SRAM-side
bus (SRAMs, CPLD2, transceiver A side), MA0..MA16 the SRAM word address from CPLD1.

Decisions taken here that the documents leave open (also listed in kicad/README.md):
  * 74AHCT245 sides: DIR = R/W straight from the CPU, so (DIR high = A->B per the TI
    function table) a CPU read (R/W high) must move A->B = SRAM->CPU: A side = SRAM-side
    bus, B side = CPU bus.  docs/architecture.md says "direction from R/W"; the testbench
    models dir = ~rw with A = CPU, which is the same thing.
  * Flash CE tied to GND; CPLD1 drives OE (ROMOE, reads) and WE (ROMWE, writes: in-system
    programming, spec rev 3).  Data 35 ns after OE instead of 70 ns after CE.
  * Video output stage: a BC847C follower (collector on +5 V with its own 100 nF, 470 ohm
    from the emitter to ground), then the 75 ohm series resistor, then 220 uF with its
    positive end toward the transistor, then the jack.  The plan draws it so; the spec gives
    only the 75 ohms.
  * Audio input jack J14: the same three-contact 3.5 mm jack as the output.  The tip is the
    signal and the ring is left open, so a stereo cable records its left channel and a mono
    plug (whose sleeve reaches the ring contact) shorts nothing.
  * Audio input comparator U15: a TLV3201 in SOT-23-5, drawn with the library's MCP6561-OT
    symbol because the library has none for it and the two parts have the same pins (1 OUT,
    2 GND, 3 IN+, 4 IN-, 5 VCC, each checked against its data sheet), so either can be fitted.
    Push-pull output: no pull-up on AIN_CMP.  Test pads TP5..TP7 on AIN_SIG, AIN_RAMP, AIN_CMP.
  * The link from the RP2354B: LINK_CLK and LINK_DAT into CPLD2 with 4.7 k pull-ups to 3.3 V.
  * The RP2354B's sheets (2026-12-05; the choices are listed in kicad/README.md): which
    signals share a buffer and where each buffer stands; TSSOP-20 for the buffers; 0402
    parts at the chip, as Raspberry Pi's layout has them; no reset button for the chip (RUN
    is on the debug header); a debug header that is not fitted; per-socket power switches
    with an enable and a fault pin each; 27 ohms in series with the PIO USB data wires and
    15 k to ground; protection parts at the HDMI and USB-A sockets; a switch with reverse
    blocking for the HDMI socket's 5 V; DDC, CEC and hot plug detect left unconnected.
  * 68681 inputs IP0..IP5: 10 k to VCC each; IP0..IP4 carry the joystick port switches (rev C3), IP5 is spare.
    Crystal: 15 pF on X1 to GND, 0-5 pF on X2 marked DNP (data sheet section 2.2/2.3).
  * ATF1508 dedicated inputs OE1 (84) and OE2/GCLK2 (2): signal inputs where the pin map
    uses them (CPLD1 takes A3 and A14 there, CPLD2 A19 on pin 2), tied to GND where it does not.
  * JTAG header (revision 2): 1 GND, 2 TCK, 3 TDI, 4 TDO, 5 TMS, an FT232H's GND and D0..D3.
  * Expansion header (2x8, odd row = signals): 1 +5V, 3 +3V3, 5/7/9/11 no connect (the
    UIO bits went in spec rev 7 to make room in CPLD2 for the 4-bit SD bus), 13 TXDB,
    15 RXDB; every even pin is GND.
  * FTDI header: VCC pin left open (board is USB-C powered); CTS/RTS open.
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from gen_sch import Board  # noqa: E402

R0603 = "Resistor_SMD:R_0603_1608Metric"
R0402 = "Resistor_SMD:R_0402_1005Metric"
C0603 = "Capacitor_SMD:C_0603_1608Metric"
C0402 = "Capacitor_SMD:C_0402_1005Metric"
C0402RP = "other-m68k:C_0402_1005Metric_RP"      # pads further apart: the core regulator's two 4.7 uF
V3RP = "+3V3_RP"       # the RP2354B block's own 3.3 V (U28): an island in the 5 V layer
C0805 = "Capacitor_SMD:C_0805_2012Metric"
CP_RADIAL = "Capacitor_THT:CP_Radial_D6.3mm_P2.50mm"
LED0805 = "LED_SMD:LED_0805_2012Metric"
SOD123 = "Diode_SMD:D_SOD-123"


def spec():
    with open(os.path.join(HERE, "..", "spec", "board.json"), encoding="utf-8") as f:
        return json.load(f)


def ohms(v):
    """A resistance in ohms as a value string: 75, 470, 3k, 4.7k, 220k."""
    if v >= 1000:
        return f"{v / 1000:g}k"
    return f"{v:g}"


def farads_nf(v):
    """A capacitance in nanofarads as a value string: 680pF, 1nF, 3.3nF."""
    return f"{v * 1000:g}pF" if v < 1 else f"{v:g}nF"


def cpld_pins(name):
    with open(os.path.join(HERE, "..", "hdl", f"pins_{name}.json"), encoding="utf-8") as f:
        return {k: str(v) for k, v in json.load(f).items()}


class Counter:
    def __init__(self, prefix):
        self.prefix, self.n = prefix, 0

    def __call__(self):
        self.n += 1
        return f"{self.prefix}{self.n}"


def build():
    sp = spec()
    b = Board("other-m68k", title="Griffin Jr.: 68000 SBC with 68681 DUART, framebuffer, USB keyboard and mouse, SD, audio",
              rev="2 (draft, spec rev %d)" % sp["board"]["revision"])
    # Track rules (Brad, 2026-12-09: "Track changes sounds fine to me"): 0.2 mm tracks and
    # 0.15 mm clearance, where rev C3 had 0.25 and 0.2.  The RP2354B's pads are 0.2 mm wide
    # with 0.2 mm between them, so a 0.25 mm track comes within 0.175 mm of the next pad and
    # a 0.2 mm one has nothing to spare at 0.2 mm clearance.  JLCPCB's limit for a 1 oz
    # multilayer board is 0.09 mm for both.  The supplies that are routed and reach no
    # fine-pitch pad are 0.5 mm; +1V1, RP_LX, RP_AVDD and HDMI_5V stay in the default class
    # because they end on 0.2 and 0.3 mm pads that a 0.5 mm track cannot leave.
    # Vias are 0.6 mm on 0.3 mm holes (rev C3: 0.8 on 0.4; the project's limits always allowed
    # 0.6 and 0.3).  With the RP2354B's block placed by hand the router left six connections
    # of 610 at 0.8 mm, most of them at the chip's pins, where its vias stood shoulder to
    # shoulder; by reports of JLCPCB's order form a hole of 0.3 mm or more costs nothing extra.
    b.rules = dict(track=0.2, clearance=0.15, wide=0.5, via=(0.6, 0.3),
                   wide_nets=["+3V3", "VBUS", "USB_A_VBUS", "USB_B_VBUS", "JOY_5V"])
    for name, title in (("cpu", "68000 CPU"), ("memory", "SRAM, flash, bus transceivers"),
                        ("cpld1", "CPLD1 MMU, clock, JTAG"), ("cpld2", "CPLD2 I/O, link, SD, LEDs"),
                        ("video", "Composite video from resistors"), ("audio", "Audio out and in"),
                        ("io", "DUART, serial, headers, reset"), ("power", "USB-C power, 3.3 V LDO"),
                        ("rp", "RP2354B, its buffers and supplies"), ("sockets", "HDMI and USB sockets")):
        b.sheet(name, title)

    newR, newC, newD = Counter("R"), Counter("C"), Counter("D")

    def R(value, sheet, near=None, fp=R0603):
        return b.part(newR(), "Device", "R", fp, value, sheet=sheet, **({"PcbNear": near} if near else {}))

    def C(value, sheet, near=None, fp=C0603, symbol="C", dnp=False):
        return b.part(newC(), "Device", symbol, fp, value, sheet=sheet, dnp=dnp,
                      **({"PcbNear": near} if near else {}))

    def decouple(part, pins, sheet, bulk=None):
        """One 100 nF per VCC pin (pins = list of pin numbers), optional bulk capacitor."""
        caps = []
        for p in pins:
            c = C("100nF", sheet, near=part.ref)
            b.power("VCC", c.pin(1))
            b.power("GND", c.pin(2))
            caps.append(c)
        if bulk:
            c = C(bulk, sheet, near=part.ref, fp=C0805)
            b.power("VCC", c.pin(1))
            b.power("GND", c.pin(2))
            caps.append(c)
        return caps

    # ------------------------------------------------------------------ parts
    u1 = b.part("U1", "CPU_NXP_68000", "MC68000P", "Package_DIP:DIP-64_W22.86mm_Socket", sp["board"]["cpu"], sheet="cpu")
    u2 = b.part("U2", "Memory_RAM", "AS6C4008-55PCN", "Package_DIP:DIP-32_W15.24mm_Socket", "AS6C4008-55PCN (upper, D15..D8)", sheet="memory")
    u3 = b.part("U3", "Memory_RAM", "AS6C4008-55PCN", "Package_DIP:DIP-32_W15.24mm_Socket", "AS6C4008-55PCN (lower, D7..D0)", sheet="memory")
    u4 = b.part("U4", "Memory_Flash", "SST39SF040", "Package_DIP:DIP-32_W15.24mm_Socket", "SST39SF040-70 (even, D15..D8)", sheet="memory")
    u5 = b.part("U5", "Memory_Flash", "SST39SF040", "Package_DIP:DIP-32_W15.24mm_Socket", "SST39SF040-70 (odd, D7..D0)", sheet="memory")
    u6 = b.part("U6", "CPLD_Microchip", "ATF1508ASx-xxJx84", "Package_LCC:PLCC-84_THT-Socket", "ATF1508AS-7JX84 (MMU)", sheet="cpld1")
    u7 = b.part("U7", "CPLD_Microchip", "ATF1508ASx-xxJx84", "Package_LCC:PLCC-84_THT-Socket", "ATF1508AS-7JX84 (I/O)", sheet="cpld2")
    u8 = b.part("U8", "74xx", "74HC245", "Package_SO:SOIC-20W_7.5x12.8mm_P1.27mm", "74AHCT245 (hi)", sheet="memory")
    u9 = b.part("U9", "74xx", "74HC245", "Package_SO:SOIC-20W_7.5x12.8mm_P1.27mm", "74AHCT245 (lo)", sheet="memory")
    u10 = b.part("U10", "Interface", "68681", "Package_DIP:DIP-40_W15.24mm_Socket", "MC68681P", sheet="io")
    # U11 (AD724), Y2 (its crystal), FB1 and J10 (S-video) were rev C3's and are not on revision 2;
    # their references are not used again
    # U12: AP2114H-3.3 in SOT-223 (rev C3 had an AP2112K in SOT-23-5, which fed only the SD
    # card).  Pins as the 1117's, whose symbol this is: 1 GND, 2 VOUT, 3 VIN, tab VOUT.
    u12 = b.part("U12", "Regulator_Linear", "AZ1117-3.3", "Package_TO_SOT_SMD:SOT-223-3_TabPin2", "AP2114H-3.3", sheet="power")
    u13 = b.part("U13", "Power_Supervisor", "MCP130-xxxxTT", "Package_TO_SOT_SMD:SOT-23", "MCP130T-450I/TT", sheet="io")
    x1 = b.part("X1", "Oscillator", "CXO_DIP8", "Oscillator:Oscillator_DIP-8", "%.5gMHz" % (sp["board"]["osc_hz"] / 1e6), sheet="cpld1")
    y1 = b.part("Y1", "Device", "Crystal", "Crystal:Crystal_HC49-U_Vertical", "3.6864MHz", sheet="io")
    # J1: the 16-pin socket (revision 2 with the RP2354B; rev C3's had power only): power as
    # before, and its data pair to the RP2354B's own USB port, for loading that chip's firmware
    j1 = b.part("J1", "Connector", "USB_C_Receptacle_USB2.0_16P",
                "Connector_USB:USB_C_Receptacle_GCT_USB4105-xx-A_16P_TopMnt_Horizontal", "USB-C power and data", sheet="power")
    # J2, J11: right-angle headers, pins out of the back edge, so that an FTDI breakout with a
    # right-angle socket goes in through the case wall; each has 25.4 mm of the edge to itself
    # (the breakouts are 17.9 mm wide). Pin 1's end and the pins' reach are to be checked with a
    # breakout on a 1:1 print (docs/rev2-plan.md, "Serial").
    j2 = b.part("J2", "Connector_Generic", "Conn_01x06", "Connector_PinHeader_2.54mm:PinHeader_1x06_P2.54mm_Horizontal",
                "FTDI (GND CTS VCC TXD RXD RTS)", sheet="io")
    j4 = b.part("J4", "Connector", "Micro_SD_Card_Det_Hirose_DM3AT", "Connector_Card:microSD_HC_Hirose_DM3AT-SF-PEJM5",
                "microSD DM3AT-SF-PEJM5", sheet="cpld2")
    # J5: pin 1 the centre contact, pin 2 the shell.  The project footprint had the two pads
    # numbered the other way round on rev C3 (shell on the video); fixed 2026-12-08 from the
    # maker's drawing, which also wants two notches in the board edge (kicad/README.md).
    j5 = b.part("J5", "Connector", "Conn_Coaxial", "other-m68k:RCA_CUI_RCJ-041_Horizontal", "RCA composite", sheet="video")
    j6 = b.part("J6", "Connector_Audio", "AudioJack3", "Connector_Audio:Jack_3.5mm_CUI_SJ1-3523N_Horizontal",
                "3.5mm audio", sheet="audio")
    j14 = b.part("J14", "Connector_Audio", "AudioJack3", "Connector_Audio:Jack_3.5mm_CUI_SJ1-3523N_Horizontal",
                 "3.5mm audio in", sheet="audio")
    u15 = b.part("U15", "Comparator", "MCP6561-OT", "Package_TO_SOT_SMD:SOT-23-5", sp["audio_in"]["comparator"], sheet="audio", PcbNear="U7")
    q2 = b.part("Q2", "Transistor_BJT", "BC847", "Package_TO_SOT_SMD:SOT-23", "BC847C", sheet="video", PcbNear="J5")
    j7 = b.part("J7", "Connector_Generic", "Conn_01x05", "Connector_PinHeader_2.54mm:PinHeader_1x05_P2.54mm_Vertical",
                "JTAG (FT232H: GND TCK TDI TDO TMS)", sheet="cpld1")
    j11 = b.part("J11", "Connector_Generic", "Conn_01x06", "Connector_PinHeader_2.54mm:PinHeader_1x06_P2.54mm_Horizontal",
                 "FTDI B (GND CTS VCC TXD RXD RTS)", sheet="io")
    j12 = b.part("J12", "Connector", "DE9_Pins_MountingHoles",
                 "Connector_Dsub:DSUB-9_Pins_Horizontal_P2.77x2.84mm_EdgePinOffset7.70mm_Housed_MountingHolesOffset9.12mm",
                 "Joystick (Atari DE-9)", sheet="io")
    u14 = b.part("U14", "74xx", "74HC14", "Package_SO:SOIC-14_3.9x8.7mm_P1.27mm", "74HC14", sheet="io")
    q1 = b.part("Q1", "Transistor_BJT", "MMDT3904", "Package_TO_SOT_SMD:SOT-363_SC-70-6", "MMDT3904", sheet="io", PcbNear="U14")
    f2 = b.part("F2", "Device", "Polyfuse", "Fuse:Fuse_1206_3216Metric", "200mA", sheet="io", PcbNear="J12")
    j9, j19 = [b.part(ref, "Connector_Generic", "Conn_02x16_Odd_Even", "Connector_PinSocket_2.54mm:PinSocket_2x16_P2.54mm_Vertical",
                      "Logic analyzer (gusmanb 2024, 2x16)", sheet="cpu") for ref in ("J9", "J19")]
    sw1 = b.part("SW1", "Switch", "SW_Push", "Button_Switch_THT:SW_PUSH_6mm", "RESET", sheet="io")
    sw2 = b.part("SW2", "Switch", "SW_Push", "Button_Switch_THT:SW_PUSH_6mm", "NMI", sheet="cpld2")
    f1 = b.part("F1", "Device", "Polyfuse", "Fuse:Fuse_1206_3216Metric", "2A", sheet="power")
    holes = [b.part(f"H{i}", "Mechanical", "MountingHole_Pad", "MountingHole:MountingHole_3.2mm_M3_Pad", "M3", sheet="power")
             for i in range(1, 5)]

    p1 = cpld_pins("cpld1_mmu")
    p2 = cpld_pins("cpld2_io")

    # ------------------------------------------------------------------ CPU buses
    # A1..A23: CPU -> CPLD1; A1..A3 and A18..A19 also CPLD2; A1..A4 also DUART RS1..RS4; A1..A19 -> flash A0..A18
    for i in range(1, 24):
        pins = [u1.pin(f"A{i}"), u6.pin(p1[f"A{i}"])]
        if i <= 3 or i in (18, 19):
            pins.append(u7.pin(p2[f"A{i}"]))
        if i <= 4:
            pins.append(u10.pin(f"RS{i}"))
        if i <= 19:
            pins += [u4.pin(f"A{i-1}"), u5.pin(f"A{i-1}")]
        b.net(f"A{i}", *pins)
    # CPU data bus D0..D15: CPU, flash (even = D15..8, odd = D7..0), DUART D0..7, '245 B side
    for i in range(16):
        pins = [u1.pin(f"D{i}")]
        if i >= 8:
            pins += [u4.pin(f"D{i-8}"), u8.pin(f"B{i-8}")]
        else:
            pins += [u5.pin(f"D{i}"), u9.pin(f"B{i}"), u10.pin(f"D{i}")]
        b.net(f"D{i}", *pins)
    # SRAM-side bus MD0..MD15: SRAMs (U2 = upper byte), CPLD2 D0..D15, '245 A side
    for i in range(16):
        if i >= 8:
            pins = [u2.pin(f"DQ{i-8}"), u8.pin(f"A{i-8}")]
        else:
            pins = [u3.pin(f"DQ{i}"), u9.pin(f"A{i}")]
        pins.append(u7.pin(p2[f"D{i}"]))
        b.net(f"MD{i}", *pins)
    # SRAM address MA0..MA16 from CPLD1, MA17..MA18 from CPLD2 (A18/A19 in the CPU half, FB_PAGE_HI in the video half)
    for i in range(17):
        b.net(f"MA{i}", u6.pin(p1[f"MA{i}"]), u2.pin(f"A{i}"), u3.pin(f"A{i}"))
    for i in (17, 18):
        b.net(f"MA{i}", u7.pin(p2[f"MA{i}"]), u2.pin(f"A{i}"), u3.pin(f"A{i}"))

    # ------------------------------------------------------------------ CPU control
    b.net("AS", u1.pin("AS"), u6.pin(p1["AS"]))
    b.net("UDS", u1.pin("UDS"), u6.pin(p1["UDS"]))
    b.net("LDS", u1.pin("LDS"), u6.pin(p1["LDS"]))
    b.net("RW", u1.pin("R/W"), u6.pin(p1["RW"]), u7.pin(p2["RW"]), u10.pin("R/W"), u8.pin("A->B"), u9.pin("A->B"))
    r_dtack = R("4.7k", "cpu", near="U1")
    b.net("DTACK", u1.pin("DTACK"), u6.pin(p1["DTACK"]), u10.pin("DTACK"), r_dtack.pin(2))   # open-drain bus
    b.power("VCC", r_dtack.pin(1))
    b.net("BERR", u1.pin("BERR"), u6.pin(p1["BERR"]))
    b.net("VPA", u1.pin("VPA"), u6.pin(p1["VPA"]))
    b.net("CPUCLK", u1.pin("CLK"), u6.pin(p1["CPUCLK"]))
    for i in range(3):
        b.net(f"IPL{i}", u1.pin(f"IPL{i}"), u7.pin(p2[f"IPL{i}"]))
    for name in ("BR", "BGACK"):               # no bus masters: pulled high
        r = R("4.7k", "cpu", near="U1")
        b.net(name, u1.pin(name), r.pin(2))
        b.power("VCC", r.pin(1))
    # reset: SYSRESET pulls RESET and HALT low through separate diodes (architecture.md section 6)
    for name, dref in (("RESET", "D1"), ("HALT", "D2")):
        r = R("4.7k", "cpu", near="U1")
        d = b.part(dref, "Diode", "1N4148W", SOD123, "1N4148W", sheet="cpu", PcbNear="U1")
        b.net(name, u1.pin(name), r.pin(2), d.pin("A"))
        b.power("VCC", r.pin(1))
        b.net("SYSRESET", d.pin("K"))
    u1.nc("BG", "VMA", "E", "FC0", "FC1", "FC2")
    b.power("VCC", u1.pins("VCC"))             # 14 and the hidden stacked 49
    b.power("GND", u1.pins("GND"))             # 16 and the hidden stacked 53
    decouple(u1, ["14", "49"], "cpu", bulk="10uF")

    # ------------------------------------------------------------------ memory
    for u in (u2, u3):
        b.power("GND", u.pin("CE#"))            # pin 22, active low: always enabled (OE/WE gate)
        b.power("VCC", u.pin("VCC"))
        b.power("GND", u.pin("VSS"))
    b.net("RAMOE", u6.pin(p1["RAMOE"]), u2.pin("OE#"), u3.pin("OE#"))
    b.net("WEU", u6.pin(p1["WEU"]), u2.pin("WE#"))
    b.net("WEL", u6.pin(p1["WEL"]), u3.pin("WE#"))
    for u in (u4, u5):
        b.power("GND", u.pin("CE"))             # CE tied low; OE/WE from CPLD1 do the gating
        b.power("VCC", u.pin("VCC"))
        b.power("GND", u.pin("GND"))
    b.net("ROMOE", u6.pin(p1["ROMOE"]), u4.pin("OE"), u5.pin("OE"))
    b.net("ROMWE", u6.pin(p1["ROMWE"]), u4.pin("PGM"), u5.pin("PGM"))   # pin 31 = /WE
    b.net("BUFEN", u6.pin(p1["BUFEN"]), u8.pin("CE"), u9.pin("CE"))   # pin 19 = OE on the '245
    for u in (u8, u9):
        b.power("VCC", u.pin("VCC"))
        b.power("GND", u.pin("GND"))
    for u in (u2, u3, u4, u5, u8, u9):
        decouple(u, [u.pin("VCC").pin.number], "memory")

    # ------------------------------------------------------------------ CPLD1
    b.net("SYSRESET", u6.pin(p1["SYSRESET"]), u7.pin(p2["SYSRESET"]))          # GCLR, pin 1
    b.net("FCLK", x1.pin("OUT"), u6.pin(p1["FCLK"]), u7.pin(p2["FCLK"]))       # GCLK1, pin 83
    b.power("VCC", x1.pin("Vcc"), x1.pin("EN"))
    b.power("GND", x1.pin("GND"))
    decouple(x1, ["8"], "cpld1")
    # CPLD1 -> CPLD2: the I/O select, the video word latch, display enable, the two syncs, and
    # (revision 2) the audio count window and the color burst window, which CPLD1's slot counter times
    for name in ("IOCS", "LATCH", "DE", "HSYNC", "VSYNC", "AUDSTEP", "BURST"):
        b.net(name, u6.pin(p1[name]), u7.pin(p2[name]))
    b.net("DUARTCS", u6.pin(p1["DUARTCS"]), u10.pin("CS"))
    for u, sheet, pmap in ((u6, "cpld1", p1), (u7, "cpld2", p2)):
        b.power("VCC", u.pins("VCCINT"), u.pins("VCCIO"))   # 3,43 + 13,26,38,53,66,78 (stacked hidden)
        b.power("GND", u.pins("GND"))                        # 7,19,32,42,47,59,72,82
        for ded in ("84", "2"):                              # dedicated inputs OE1, OE2/GCLK2: to GND unless the pin map uses them
            if ded not in pmap.values():
                b.power("GND", u.pin(ded))
        decouple(u, ["3", "43", "13", "26", "38", "53", "66", "78"], sheet, bulk="10uF")
        u.nc_unused = True
    # JTAG chain: header -> U6 -> U7 -> header.  TDI 14, TMS 23, TCK 62, TDO 71 on both.
    # J7 (revision 2) is one row in the order of an FT232H's pins GND, D0 (TCK), D1 (TDI),
    # D2 (TDO), D3 (TMS), which is how Adafruit's FT232H breakout has them side by side; the
    # adapter stands in it on a right-angle socket.  What rev C3's bring-up asked for
    # (kicad/README.md, "from CPLD bring-up"): 100 ohm in series with each of the adapter's
    # three outputs at the header and with TDO at U7, which drives it; 10 k from TCK to
    # ground so that the clock is defined with no adapter; and an unfitted capacitor from TCK
    # to ground at U7, the far end of the clock's run J7 -> U6 -> U7.  The header has no
    # supply pin: the adapter is powered by its own USB cable.
    r_tms, r_tdi1, r_tdi2 = R("10k", "cpld1", near="U6"), R("10k", "cpld1", near="U6"), R("10k", "cpld2", near="U7")
    r_tck = R("10k", "cpld1", near="J7")
    r_s_out = {}
    c_tck = C("DNP (TCK, 22-100pF)", "cpld2", near="U7", dnp=True)
    for sig, jpin in (("TCK", 2), ("TDI", 3), ("TMS", 5)):
        r_s = R("100", "cpld1", near="J7")
        b.net(f"J7_{sig}", j7.pin(jpin), r_s.pin(1))
        r_s_out[sig] = r_s.pin(2)
    r_tdo = R("100", "cpld2", near="U7")
    b.net("J7_TDO", j7.pin(4), r_tdo.pin(1))
    b.net("JTAG_TCK", r_s_out["TCK"], u6.pin("62"), u7.pin("62"), r_tck.pin(1), c_tck.pin(1))
    b.net("JTAG_TMS", r_s_out["TMS"], u6.pin("23"), u7.pin("23"), r_tms.pin(2))
    b.net("JTAG_TDI", r_s_out["TDI"], u6.pin("14"), r_tdi1.pin(2))
    b.net("JTAG_TDO1", u6.pin("71"), u7.pin("14"), r_tdi2.pin(2))
    b.net("JTAG_TDO", u7.pin("71"), r_tdo.pin(2))
    b.power("VCC", r_tms.pin(1), r_tdi1.pin(1), r_tdi2.pin(1))
    b.power("GND", j7.pin(1), r_tck.pin(2), c_tck.pin(2))

    # ------------------------------------------------------------------ CPLD2 peripherals
    # The link from the RP2354B (spec "link"): clock and data into CPLD2's receiver, each with
    # a pull-up to 3.3 V (CPLD2 only pulls the clock low, and reads both at TTL levels, so
    # nothing on these two wires is at 5 V). The RP2354B's end of them, and PIX4..PIX7 (CPLD2
    # pins 75, 76, 79, 81: the upper half of the pixel byte), are in the RP2354B's section
    # below. The two PS/2 sockets J3 and J13 are gone.
    for name in ("LINK_DAT", "LINK_CLK"):
        r = R("4.7k", "cpld2", near="U7")
        b.net(name, u7.pin(p2[name]), r.pin(2))
        b.power("+3V3", r.pin(1))
    for i in range(4, 8):
        b.net(f"PIX{i}", u7.pin(p2[f"PIX{i}"]))
    # NMI button: active high, 10k pull-down, 100 nF debounce
    r = R("10k", "cpld2", near="SW2")
    c = C("100nF", "cpld2", near="SW2")
    b.net("NMIBTN", u7.pin(p2["NMIBTN"]), sw2.pin(2), r.pin(1), c.pin(1))
    b.power("GND", r.pin(2), c.pin(2))
    b.power("VCC", sw2.pin(1))
    # LEDs.  10 k in series (2026-12-06): the light is JLCPCB's basic green, a KENTO KT-0805G,
    # which its data sheet gives as 175 to 430 mcd at 5 mA and 2.6 to 3.1 V; rev C3's Lite-On
    # had 1 k.  The pin's high level is about 3.9 V (spec video.dac.voh_v), so about 0.15 mA.
    for name, dref in (("LED0", "D3"), ("LED1", "D4")):
        r = R("10k", "cpld2", near="U7")
        d = b.part(dref, "Device", "LED", LED0805, "LED green", sheet="cpld2", PcbNear="SW2")   # front edge, placement.json
        b.net(name, u7.pin(p2[name]), r.pin(1))
        b.net(f"{name}_A", r.pin(2), d.pin("A"))
        b.power("GND", d.pin("K"))
    # DUART interrupt (open drain) into CPLD2
    r = R("4.7k", "io", near="U10")
    b.net("DUART_IRQ", u10.pin("IRQ"), u7.pin(p2["DUART_IRQ"]), r.pin(2))
    b.power("VCC", r.pin(1))
    # microSD, native 4-bit SD bus (spec rev 7): CLK, CMD and DAT0..3 go straight from CPLD2
    # to the card. CPLD2 drives each line open-drain (low or released) and reads it back, so
    # the 10 k pull-ups to +3V3 set the high level; no 5 V -> 3.3 V dividers (the card
    # answers on CMD and drives DAT0..3 during reads, which a divider would fight).
    for name, sdpin in (("SD_DAT3", "DAT3/CD"), ("SD_CLK", "CLK"), ("SD_CMD", "CMD"),
                        ("SD_DAT0", "DAT0"), ("SD_DAT1", "DAT1"), ("SD_DAT2", "DAT2")):
        r = R("10k", "cpld2", near="J4")
        b.net(name, u7.pin(p2[name]), j4.pin(sdpin), r.pin(2))
        b.power("+3V3", r.pin(1))
    b.power("+3V3", j4.pin("VDD"))
    b.power("GND", j4.pin("VSS"), j4.pin("SHIELD"))
    j4.nc("DET_A", "DET_B")
    c = C("100nF", "cpld2", near="J4")
    b.power("+3V3", c.pin(1))
    b.power("GND", c.pin(2))
    # audio out (spec "audio"): the pulse from CPLD2 -> 1 k / 33 nF low-pass (4.8 kHz) -> 10 k : 4.7 k
    # divider (revision 2; 2.2 k on rev C3, whose pulse density gave a smaller swing) -> 10 uF ->
    # jack, both channels
    au = sp["audio"]
    r_lp, c_lp = R(ohms(au["lowpass_r_ohm"]), "audio", near="J6"), C(farads_nf(au["lowpass_c_nf"]), "audio", near="J6")
    r_div1, r_div2 = R("10k", "audio", near="J6"), R("4.7k", "audio", near="J6")
    c_out = C("10uF", "audio", near="J6", fp=C0805)
    b.net("AUDIO", u7.pin(p2["AUDIO"]), r_lp.pin(1))
    b.net("AUDIO_LP", r_lp.pin(2), c_lp.pin(1), r_div1.pin(1))
    b.net("AUDIO_DIV", r_div1.pin(2), r_div2.pin(1), c_out.pin(1))
    b.net("AUDIO_OUT", c_out.pin(2), j6.pin("T"), j6.pin("R"))
    b.power("GND", c_lp.pin(2), r_div2.pin(2), j6.pin("S"))
    # audio in (spec "audio_in", revision 2): a converter that measures time.
    #   jack tip -> series capacitor -> two low-pass stages -> AIN_SIG, held at about a third of
    #   +5 V by a divider -> the comparator's inverting input (pin 4).
    #   AIN_RAMP: a capacitor to ground charged from +5 V through a resistor, on the comparator's
    #   non-inverting input (pin 3).  A CPLD2 pin (open drain) holds it near ground through a
    #   series resistor (AIN_DIS is the pin's side of it) except while it converts.
    #   AIN_CMP: the comparator's push-pull output (pin 1); high = the ramp has passed the
    #   signal.  CPLD2 counts fast clocks from the release until it sees that.
    #   Layout (spec audio_in.layout_desc): the passives carry PcbNear = U15 and U15 PcbNear = U7.
    ai = sp["audio_in"]
    c_ser = C("%guF" % ai["series_c_uf"], "audio", near="J14")
    # the filter's two capacitors are X7R (2026-12-06: parts JLCPCB keeps loaded); the ramp's is
    # C0G, being the capacitor the conversion times
    r_f1, c_f1 = R(ohms(ai["filter_r1_ohm"]), "audio", near="U15"), C(farads_nf(ai["filter_c1_nf"]), "audio", near="U15")
    r_f2, c_f2 = R(ohms(ai["filter_r2_ohm"]), "audio", near="U15"), C(farads_nf(ai["filter_c2_nf"]), "audio", near="U15")
    r_bup, r_bdn = R(ohms(ai["bias_up_ohm"]), "audio", near="U15"), R(ohms(ai["bias_down_ohm"]), "audio", near="U15")
    r_ramp, c_ramp = R(ohms(ai["ramp_r_ohm"]), "audio", near="U15"), C(farads_nf(ai["ramp_c_nf"]) + " C0G", "audio", near="U15")
    r_ser = R(ohms(ai["ramp_series_ohm"]), "audio", near="U15")
    b.net("AIN_JACK", j14.pin("T"), c_ser.pin(1))
    b.net("AIN_AC", c_ser.pin(2), r_f1.pin(1))
    b.net("AIN_F1", r_f1.pin(2), c_f1.pin(1), r_f2.pin(1))
    b.net("AIN_SIG", r_f2.pin(2), c_f2.pin(1), r_bup.pin(2), r_bdn.pin(1), u15.pin("4"))
    b.net("AIN_RAMP", r_ramp.pin(2), c_ramp.pin(1), u15.pin("3"), r_ser.pin(1))
    b.net("AIN_DIS", r_ser.pin(2), u7.pin(p2["AIN_RAMP"]))
    b.net("AIN_CMP", u15.pin("1"), u7.pin(p2["AIN_CMP"]))
    b.power("VCC", r_bup.pin(1), r_ramp.pin(1), u15.pin("5"))
    b.power("GND", c_f1.pin(2), c_f2.pin(2), r_bdn.pin(2), c_ramp.pin(2), u15.pin("2"), j14.pin("S"))
    j14.nc("R")                                # the ring: a stereo cable's right channel, not used
    decouple(u15, ["5"], "audio")
    for ref, net in (("TP5", "AIN_SIG"), ("TP6", "AIN_RAMP"), ("TP7", "AIN_CMP")):
        tp = b.part(ref, "Connector", "TestPoint", "TestPoint:TestPoint_Pad_D1.5mm", net, sheet="audio", PcbNear="U15")
        b.net(net, tp.pin("1"))

    # ------------------------------------------------------------------ video (spec video.dac; docs/rev2-plan.md)
    # No encoder.  CPLD2's eight video pins each drive a resistor into one node, which a resistor
    # to +5 V and one to ground size and bias; an emitter follower and 75 ohms take it to the jack.
    #   LUMA0..3  the four bits of luminance      CSYNC  composite sync (low = sync)
    #   CHROMA0..2  a square wave at the subcarrier, its inverse or a level (the burst is CHROMA0)
    dac = sp["video"]["dac"]
    drives = [(f"LUMA{i}", dac["luma_ohm"][i]) for i in range(4)] + [
        ("CSYNC", dac["sync_ohm"]), ("CHROMA0", dac["chroma_a_ohm"]), ("CHROMA1", dac["chroma_b_ohm"]),
        ("CHROMA2", dac["chroma_c_ohm"])]
    for name, val in drives:
        r = R(ohms(val), "video", near="Q2")
        b.net(name, u7.pin(p2[name]), r.pin(1))
        b.net("VID_NODE", r.pin(2))
    r_vup, r_vdn = R(ohms(dac["pullup_ohm"]), "video", near="Q2"), R(ohms(dac["ground_ohm"]), "video", near="Q2")
    b.net("VID_NODE", r_vup.pin(2), r_vdn.pin(1), q2.pin("B"))
    b.power("VCC", r_vup.pin(1), q2.pin("C"))
    b.power("GND", r_vdn.pin(2))
    c = C("100nF", "video", near="Q2")          # at the follower's collector
    b.power("VCC", c.pin(1))
    b.power("GND", c.pin(2))
    # follower -> 75 ohm -> 220 uF (+ toward the transistor) -> RCA center
    r_emit, r_ser = R("470", "video", near="Q2"), R(ohms(dac["series_ohm"]), "video", near="J5")
    c_comp = C("220uF", "video", near="J5", fp=CP_RADIAL, symbol="C_Polarized")
    b.net("VID_E", q2.pin("E"), r_emit.pin(1), r_ser.pin(1))
    b.power("GND", r_emit.pin(2))
    b.net("VIDEO_DC", r_ser.pin(2), c_comp.pin(1))
    b.net("VIDEO", c_comp.pin(2), j5.pin(1))
    b.power("GND", j5.pin(2))

    # ------------------------------------------------------------------ DUART, serial, reset
    b.net("SYSRESET", u10.pin("RESET"))
    r_iack = R("4.7k", "io", near="U10")
    b.net("DUART_IACK", u10.pin("IACK"), r_iack.pin(2))
    b.power("VCC", r_iack.pin(1))
    # crystal: 3.6864 MHz across X1/CLK and X2, 10-15 pF X1 to GND, 0-5 pF X2 to GND (optional)
    c_x1 = C("15pF", "io", near="Y1")
    c_x2 = C("DNP (0-5pF)", "io", near="Y1", dnp=True)
    b.net("DUART_X1", u10.pin("X1/CLK"), y1.pin(1), c_x1.pin(1))
    b.net("DUART_X2", u10.pin("X2"), y1.pin(2), c_x2.pin(1))
    b.power("GND", c_x1.pin(2), c_x2.pin(2))
    # channel A to the FTDI header J2 (1 GND, 2 CTS, 3 VCC, 4 TXD, 5 RXD, 6 RTS), channel B to
    # the identical J11 (rev C2; the 2x8 expansion header it replaces carried only these two
    # signals and the rails after spec rev 7). TTL levels, 5 V; CTS/RTS/VCC not connected on
    # either: an FTDI breakout drives pins 3 and 6 itself. (Rev C3's J11 had 5 V on pin 3 through
    # F3 and D8 and DUART OP1 on pin 6, for a serial-mouse adapter; revision 2's mouse is a USB
    # one on the RP2354B, and F3 and D8 are not used again.)
    b.net("FTDI_TXD", j2.pin(4), u10.pin("RXDA"))
    b.net("FTDI_RXD", j2.pin(5), u10.pin("TXDA"))
    b.power("GND", j2.pin(1))
    j2.nc(2, 3, 6)
    b.net("FTDIB_TXD", j11.pin(4), u10.pin("RXDB"))
    b.net("FTDIB_RXD", j11.pin(5), u10.pin("TXDB"))
    b.power("GND", j11.pin(1))
    j11.nc(2, 3, 6)
    for i in range(6):                                             # inputs pulled high (the joystick switches pull them low)
        r = R("10k", "io", near="U10")
        b.net(f"DUART_IP{i}", u10.pin(f"IP{i}"), r.pin(2))
        b.power("VCC", r.pin(1))
    u10.nc(*[f"OP{i}" for i in range(1, 8)])
    # ------------------------------------------------------------------ joystick / paddle port (rev C3, spec "joystick")
    # Switches: 1 k series into IP0..IP4 (up, down, left, right, fire). Paddles: each pot (pins 9, 5)
    # charges a 15 nF capacitor; a 74HC14 gate watches it and pulls the up/down line low through a
    # Schottky diode when it passes the threshold (end of charge); both capacitors are shorted by a
    # dual NPN driven from OP0 (pin high = discharging, the reset state). +5 V through a 200 mA polyfuse.
    for name, jpin, ip in (("JOY_UP", 1, 0), ("JOY_DOWN", 2, 1), ("JOY_LEFT", 3, 2), ("JOY_RIGHT", 4, 3), ("JOY_FIRE", 6, 4)):
        r = R("1k", "io", near="J12")
        b.net(name, j12.pin(jpin), r.pin(1))
        b.net(f"DUART_IP{ip}", r.pin(2))
    for name, jpin, gin, gout, qc, dref, ip in (("JOY_POTA", 9, "1", "2", "C1", "D6", 0), ("JOY_POTB", 5, "3", "4", "C2", "D7", 1)):
        c = C("15nF", "io", near="U14")
        # a BAT54CW (two diodes, anodes on pins 1 and 2, cathode on 3) used as a BAT54W: the
        # symbol's pin 2 is unconnected, and its pad must stay so on the board
        d = b.part(dref, "Diode", "BAT54W", "Package_TO_SOT_SMD:SOT-323_SC-70", "BAT54CW", sheet="io", PcbNear="U14")
        rs = R("1k", "io", near="J12")                   # a pot at its end stop is ~0 ohm: limit the discharge current
        b.net(name, j12.pin(jpin), rs.pin(1))
        b.net(name + "_C", rs.pin(2), c.pin(1), q1.pin(qc), u14.pin(gin))
        b.power("GND", c.pin(2))
        b.net(name + "_END", u14.pin(gout), d.pin("3"))
        b.net(f"DUART_IP{ip}", d.pin("1"))
    for qb in ("B1", "B2"):
        r = R("4.7k", "io", near="Q1")
        b.net("DUART_OP0", u10.pin("OP0"), r.pin(1))
        b.net(f"JOY_DIS_{qb}", r.pin(2), q1.pin(qb))
    b.power("GND", q1.pin("E1"), q1.pin("E2"))
    b.power("GND", u14.pin("5"), u14.pin("9"), u14.pin("11"), u14.pin("13"))     # unused inverter inputs
    u14.nc("6", "8", "10", "12")
    b.power("VCC", u14.pin("14"), f2.pin(1))
    b.power("GND", u14.pin("7"), j12.pin(8), j12.pin("0"))                           # pin "0" = shell / mounting holes
    b.net("JOY_5V", f2.pin(2), j12.pin(7))
    decouple(u14, ["14"], "io")
    b.power("VCC", u10.pin("VCC"))
    b.power("GND", u10.pin("GND"))
    decouple(u10, ["40"], "io")
    # reset supervisor + button -> SYSRESET (10k pull-up)
    r_rst = R("10k", "io", near="U13")
    b.net("SYSRESET", u13.pin("RST"), sw1.pin(1), r_rst.pin(2))
    b.power("VCC", u13.pin("VDD"), r_rst.pin(1))
    b.power("GND", u13.pin("VSS"), sw1.pin(2))
    decouple(u13, ["2"], "io")

    # ------------------------------------------------------------------ power
    b.power("VBUS", j1.pins("VBUS"), f1.pin(1))                    # A4, A9, B4, B9
    b.power("VCC", f1.pin(2))
    b.power("GND", j1.pins("GND"), j1.pin("SHIELD"))               # A1, A12, B1, B12, S1
    j1.nc("SBU1", "SBU2")
    for cc in ("CC1", "CC2"):
        r = R("5.1k", "power", near="J1")
        b.net(cc, j1.pin(cc), r.pin(1))
        b.power("GND", r.pin(2))
    c_bulk = C("100uF", "power", near="J1", fp=CP_RADIAL, symbol="C_Polarized")
    c_bulk2 = C("10uF", "power", near="J1", fp=C0805)
    b.power("VCC", c_bulk.pin(1), c_bulk2.pin(1))
    b.power("GND", c_bulk.pin(2), c_bulk2.pin(2))
    r_pwr = R("1k", "power", near="J1")
    d_pwr = b.part("D5", "Device", "LED", LED0805, "LED red (power)", sheet="power", PcbNear="SW1")   # front edge, placement.json
    b.power("VCC", r_pwr.pin(1))
    b.net("PWRLED_A", r_pwr.pin(2), d_pwr.pin("A"))
    b.power("GND", d_pwr.pin("K"))
    # 3.3 V LDO for the SD card, 4.7 uF ceramic in and out (what its data sheet is specified
    # with); VO is a power_out pin, so no PWR_FLAG.  The RP2354B and its buffers have their
    # own (U28, below)
    b.power("VCC", u12.pin("VI"))
    b.power("GND", u12.pin("GND"))
    b.power("+3V3", u12.pin("VO"), flag=False)
    for net in ("VCC", "+3V3"):
        c = C("4.7uF", "power", near="U12")
        b.power(net, c.pin(1))
        b.power("GND", c.pin(2))
    for h in holes:
        b.power("GND", h.pin(1))


    # ------------------------------------------------------------------ the RP2354B (spec "rp"; docs/rp2350-proposal.md)
    # An I/O device: it listens to the pixel byte and to writes to CPLD2's registers, sends
    # the picture and the sound over HDMI, and is the USB host for the keyboard and the mouse,
    # which it reports to the 68000 through CPLD2's receiver.  It drives nothing on the bus.
    # Which GPIO is which signal is the spec's table (rp.pins); QFN80 below is the data sheet's
    # Table 1674 (GPIO number -> package pin), and each is checked against the library symbol's
    # pin name, so a slip in either shows here.
    u16 = b.part("U16", "MCU_RaspberryPi", "RP2354B", "Package_DFN_QFN:QFN-80-1EP_10x10mm_P0.4mm_EP3.4x3.4mm",
                 "RP2354B", sheet="rp")
    QFN80 = [77, 78, 79, 80, 1, 2, 3, 4, 6, 7, 8, 9, 11, 12, 13, 14, 16, 17, 18, 19, 20, 21, 22, 23, 25, 26, 27, 28,
             36, 37, 38, 39, 40, 42, 43, 44, 45, 46, 47, 48, 49, 52, 53, 54, 55, 56, 57, 58]
    gp = {}                                   # signal name -> the chip's pin
    for e in sp["rp"]["pins"]:
        for i, name in enumerate(e["signals"]):
            g = e["gpio"] + i
            pin = u16.pin(str(QFN80[g]))
            want = f"GPIO{g}"
            if pin.pin.name != want and not pin.pin.name.startswith(want + "/"):
                raise SystemExit(f"U16: pin {QFN80[g]} is {pin.pin.name} in the library, not {want}")
            gp[name] = pin
    if len(gp) != 48:
        raise SystemExit("spec rp.pins does not give each of the 48 GPIOs once")

    def cap(value, sheet, near, net, fp=C0603):
        c = C(value, sheet, near=near, fp=fp)
        b.power(net, c.pin(1))
        b.power("GND", c.pin(2))
        return c

    # -- supplies, as Raspberry Pi's "Hardware design with RP2350" (release 3) and the data
    # sheet's Figure 22 (one 3.3 V supply for the regulator's input and its analog supply).
    # IOVDD x8, USB_OTP_VDD, QSPI_IOVDD and ADC_AVDD on 3.3 V; the core regulator makes DVDD
    # (+1V1) with a 3.3 uH inductor: VREG_VIN with 4.7 uF, VREG_LX -> L1 -> +1V1 with 4.7 uF,
    # VREG_FB on +1V1, VREG_AVDD from 3.3 V through 33 ohms with 4.7 uF.  0402 parts, placed
    # and routed as that document's layout: the regulator's corner first, and L1 the way
    # round its dot says.
    #
    # The 3.3 V is the block's own (decided 2026-12-09): U28, a second AP2114H-3.3 beside the
    # chip, on its own net +3V3_RP, which on the board is an island in the 5 V layer under
    # U16 and the four buffers.  U16 has twelve 3.3 V pins among its signal pins on all four
    # sides, which a plane under the chip reaches by a via each; U12 at the front edge keeps
    # the SD card alone, as on rev C3.  4.7 uF in and out as U12 (made at the end of this
    # description, so that no earlier capacitor's reference changed).
    u28 = b.part("U28", "Regulator_Linear", "AZ1117-3.3", "Package_TO_SOT_SMD:SOT-223-3_TabPin2", "AP2114H-3.3", sheet="rp", PcbNear="U16")
    b.power("VCC", u28.pin("VI"))
    b.power("GND", u28.pin("GND"))
    b.power(V3RP, u28.pin("VO"), flag=False)
    b.power(V3RP, u16.pins("IOVDD"), u16.pin("USB_OTP_VDD"), u16.pin("QSPI_IOVDD"), u16.pin("ADC_AVDD"),
            u16.pin("VREG_VIN"))
    b.power("GND", u16.pin("GND"), u16.pin("VREG_PGND"))
    for _ in range(8):                                             # one a pin: 5, 15, 24, 29, 41, 50, 60, 76
        cap("100nF", "rp", "U16", V3RP, fp=C0402)
    cap("100nF", "rp", "U16", V3RP, fp=C0402)                    # USB_OTP_VDD and QSPI_IOVDD (68, 69) share one
    cap("100nF", "rp", "U16", V3RP, fp=C0402)                    # ADC_AVDD (59)
    cap("4.7uF", "rp", "U16", V3RP, fp=C0402RP)                  # VREG_VIN (64)
    # L1's pad 1 is the end with the dot, which goes to the output capacitor (data sheet
    # Figure 26; pad 1 is +1V1 in Raspberry Pi's own minimal design too)
    l1 = b.part("L1", "Device", "L", "other-m68k:L_Abracon_AOTA-B201610S", "3.3uH", sheet="rp", PcbNear="U16")
    b.net("RP_LX", u16.pin("VREG_LX"), l1.pin(2))
    b.power("+1V1", l1.pin(1), u16.pin("VREG_FB"), u16.pins("DVDD"))
    cap("4.7uF", "rp", "U16", "+1V1", fp=C0402RP)                  # the regulator's output
    for _ in range(3):                                             # DVDD 10, 32, 51
        cap("100nF", "rp", "U16", "+1V1", fp=C0402)
    r_avdd, c_avdd = R("33", "rp", near="U16", fp=R0402), C("4.7uF", "rp", near="U16", fp=C0402)
    b.power(V3RP, r_avdd.pin(1))
    b.power("RP_AVDD", r_avdd.pin(2), c_avdd.pin(1), u16.pin("VREG_AVDD"))
    b.power("GND", c_avdd.pin(2))
    # -- crystal: 12 MHz ABM8-272-T3, 15 pF each side, 1 k between XOUT and the crystal
    y3 = b.part("Y3", "Device", "Crystal_GND24", "Crystal:Crystal_SMD_Abracon_ABM8G-4Pin_3.2x2.5mm", "12MHz", sheet="rp", PcbNear="U16")
    c_xi, c_xo = C("15pF", "rp", near="Y3", fp=C0402), C("15pF", "rp", near="Y3", fp=C0402)
    r_xo = R("1k", "rp", near="Y3", fp=R0402)
    b.net("RP_XIN", u16.pin("XIN"), y3.pin("1"), c_xi.pin(1))
    b.net("RP_XOUT", u16.pin("XOUT"), r_xo.pin(1))
    b.net("RP_XTAL", r_xo.pin(2), y3.pin("3"), c_xo.pin(1))
    b.power("GND", c_xi.pin(2), c_xo.pin(2), y3.pins("G"))
    # -- BOOTSEL: QSPI_SS through 1 k to a button to ground.  The flash is inside the package,
    # so the other QSPI pins go nowhere.
    sw3 = b.part("SW3", "Switch", "SW_Push", "Button_Switch_THT:SW_PUSH_6mm", "BOOTSEL", sheet="rp", PcbNear="U16")
    r_boot = R("1k", "rp", near="U16", fp=R0402)
    b.net("RP_QSPI_SS", u16.pin("75"), r_boot.pin(1))
    b.net("RP_BOOTSEL", r_boot.pin(2), sw3.pin(1))
    b.power("GND", sw3.pin(2))
    u16.nc("QSPI_SD0", "QSPI_SD1", "QSPI_SD2", "QSPI_SD3", "QSPI_SCLK")
    # -- its own USB port: the USB-C socket's data pair (both rows joined), 27 ohms each (0603,
    # the same part as the USB-A sockets' four)
    r_dp, r_dm = R("27", "rp", near="U16"), R("27", "rp", near="U16")
    b.net("USBC_DP", j1.pin("A6"), j1.pin("B6"), r_dp.pin(1))
    b.net("USBC_DM", j1.pin("A7"), j1.pin("B7"), r_dm.pin(1))
    b.net("RP_USB_DP", r_dp.pin(2), u16.pin("USB_DP"))
    b.net("RP_USB_DM", r_dm.pin(2), u16.pin("USB_DM"))
    # -- debug header J18 (not fitted by the assembler): SWD, RUN and the firmware's UART.
    # 1 SWCLK, 2 GND, 3 SWDIO, 4 RUN (low = reset; the chip pulls it up), 5 UART TX, 6 UART RX
    j18 = b.part("J18", "Connector_Generic", "Conn_01x06", "Connector_PinHeader_2.54mm:PinHeader_1x06_P2.54mm_Vertical",
                 "RP debug (SWCLK GND SWDIO RUN TX RX)", sheet="rp", PcbNear="U16")
    b.net("RP_SWCLK", u16.pin("SWCLK"), j18.pin(1))
    b.net("RP_SWDIO", u16.pin("SWDIO"), j18.pin(3))
    b.net("RP_RUN", u16.pin("RUN"), j18.pin(4))
    b.net("RP_UART_TX", gp["UART_TX"], j18.pin(5))
    b.net("RP_UART_RX", gp["UART_RX"], j18.pin(6))
    b.power("GND", j18.pin(2))
    # -- its light: the same green as D3 and D4, from a 3.3 V pin, so about 0.1 mA
    r_led = R("10k", "rp", near="U16")
    d9 = b.part("D9", "Device", "LED", LED0805, "LED green", sheet="rp", PcbNear="U16")
    b.net("RP_LED", gp["LED"], r_led.pin(1))
    b.net("RP_LED_A", r_led.pin(2), d9.pin("A"))
    b.power("GND", d9.pin("K"))
    b.nc(gp["SPARE46"], gp["SPARE47"])
    # -- the link (the pull-ups are with CPLD2 above)
    b.net("LINK_CLK", gp["LINK_CLK"])
    b.net("LINK_DAT", gp["LINK_DAT"])

    # -- the 25 inputs from 5 V logic: four 74LVC541 on 3.3 V (TI SCAS298: inputs to 5.5 V
    # whatever the supply, and no current into them with the supply off, so the order the two
    # rails rise in does not matter).  Drawn with the library's 74LS541 symbol, whose pins are
    # the same (1 and 19 the two enables, 2..9 in, 18..11 out).  Each stands where its inputs
    # are, so that what hangs on the board's nets is a short stub: U17 and U18 at CPLD2 (the
    # pixel pins and the SRAM-side data bus), U19 beside them (address, select, R/W, reset),
    # U20 at CPLD1, which makes the clock and the syncs.  Unused inputs to ground.
    def buffer(ref, near, signals):
        u = b.part(ref, "74xx", "74LS541", "Package_SO:TSSOP-20_4.4x6.5mm_P0.65mm", "74LVC541A", sheet="rp", PcbNear=near)
        b.power(V3RP, u.pin("VCC"))
        b.power("GND", u.pin("GND"), u.pin("G1"), u.pin("G2"))
        cap("100nF", "rp", ref, V3RP)
        for i in range(8):
            if i < len(signals):
                net, sig = signals[i]
                b.net(net, u.pin(f"A{i}"))
                b.net(f"RP_{sig}", u.pin(f"Y{i}"), gp[sig])
            else:
                b.power("GND", u.pin(f"A{i}"))
                u.nc(f"Y{i}")
        return u
    buffer("U17", "U7", [(f"LUMA{i}", f"PIX{i}") for i in range(4)] + [(f"PIX{i}", f"PIX{i}") for i in range(4, 8)])
    buffer("U18", "U7", [(f"MD{i}", f"MD{i}") for i in range(8)])
    buffer("U19", "U7", [("A1", "A1"), ("A2", "A2"), ("A3", "A3"), ("IOCS", "IOCS"), ("RW", "RW"), ("SYSRESET", "RESET")])
    buffer("U20", "U6", [("CPUCLK", "CPUCLK"), ("HSYNC", "HSYNC"), ("VSYNC", "VSYNC")])

    # ------------------------------------------------------------------ HDMI (J15, back edge)
    # HSTX's eight pins, each through 270 ohms (eight single 0603 since 2026-12-07, no 4 x 270
    # array being found at JLCPCB; R<pair>P and R<pair>N belong side by side), to a type A socket: data 0 on pins 7 and 9, the clock on 10 and 12, data 2 on
    # 1 and 3, data 1 on 4 and 6, as rp2350/hdmi-audio-test was wired.  A TPD4E05U06 at the
    # socket on each four wires.  The socket's 5 V (pin 18) comes through an AP2331SA, a 0.2 A
    # switch that limits at 0.4 A and blocks current coming back from a display; it is drawn
    # with the library's MCP1700 symbol, which has the same three pins (1 GND, 2 out, 3 in).
    # CEC, DDC (SCL, SDA), the utility pin and hot plug detect are not connected: the firmware
    # sends the one mode every display accepts and does not ask the display what it is.
    j15 = b.part("J15", "Connector", "HDMI_A", "Connector_Video:HDMI_A_Amphenol_10029449-x01xLF_Horizontal", "HDMI", sheet="sockets")
    esd_h = [b.part(ref, "Power_Protection", "TPD4E05U06DQA", "Package_SON:USON-10_2.5x1.0mm_P0.5mm", "TPD4E05U06", sheet="sockets", PcbNear="J15")
             for ref in ("U24", "U25")]
    hdmi = [("HDMI_D0P", "D0+"), ("HDMI_D0N", "D0-"), ("HDMI_CKP", "CK+"), ("HDMI_CKN", "CK-"),
            ("HDMI_D2P", "D2+"), ("HDMI_D2N", "D2-"), ("HDMI_D1P", "D1+"), ("HDMI_D1N", "D1-")]
    for k, (sig, jpin) in enumerate(hdmi):
        r_h = R("270", "sockets", near="U16")
        b.net(f"RP_{sig}", gp[sig], r_h.pin(1))
        # each wire is on both pads it passes under (1 and 10, 2 and 9, 4 and 7, 5 and 6): the
        # far pads connect to nothing inside (TI SLVSBO7, "NC"), and naming them lets the
        # track run straight through the part from the resistor to the socket
        b.net(sig, r_h.pin(2), j15.pin(jpin), esd_h[k // 4].pin(("1", "2", "4", "5")[k % 4]),
              esd_h[k // 4].pin(("10", "9", "7", "6")[k % 4]))
    for u in esd_h:
        b.power("GND", u.pin("3"), u.pin("8"))
    u23 = b.part("U23", "Regulator_Linear", "MCP1700x-330xxTT", "Package_TO_SOT_SMD:SOT-23", "AP2331SA", sheet="sockets", PcbNear="J15")
    b.power("VCC", u23.pin("3"))
    b.power("GND", u23.pin("1"))
    c_h5 = C("100nF", "sockets", near="U23")
    b.net("HDMI_5V", u23.pin("2"), j15.pin("+5V"), c_h5.pin(1))
    b.power("GND", c_h5.pin(2), j15.pin("D2S"), j15.pin("D1S"), j15.pin("D0S"), j15.pin("CKS"), j15.pin("GND"), j15.pin("SH"))
    cap("100nF", "sockets", "U23", "VCC")
    j15.nc("CEC", "UTILITY", "SCL", "SDA", "HPD")

    # ------------------------------------------------------------------ USB-A (J16, J17, front edge)
    # Two host ports made with PIO on pairs of pins.  Each socket: 5 V through a TPS2051C
    # (rated 0.5 A, limits at 0.85 A typical; enable high, a fault output that pulls low),
    # 220 uF and 100 nF behind it; 27
    # ohms in series with each data wire; 15 k from each data wire to ground (a host holds
    # both low to see an empty socket, and 15 k is USB's figure for it and what the chip's
    # own USB port has; the bench test's 4.7 k to 8.2 k were for the A2 stepping's fault); a
    # SRV05-4 at the socket, drawn with the USBLC6-2SC6's symbol (the same footprint; where that
    # part has one wire on pins 1 and 6 and the other on 3 and 4, this one has a channel on each
    # of the four).  EN has 10 k to ground beside the chip's own pull-down, so
    # the sockets are off until the firmware turns them on; FLT has 10 k to 3.3 V.
    for port, jref, uref, eref in (("A", "J16", "U21", "U26"), ("B", "J17", "U22", "U27")):
        j = b.part(jref, "Connector", "USB_A", "Connector_USB:USB_A_Molex_67643_Horizontal", f"USB-A {port}", sheet="sockets")
        sw = b.part(uref, "Power_Management", "TPS2051CDBV", "Package_TO_SOT_SMD:SOT-23-5", "TPS2051C", sheet="sockets", PcbNear=jref)
        esd = b.part(eref, "Power_Protection", "USBLC6-2SC6", "Package_TO_SOT_SMD:SOT-23-6", "SRV05-4", sheet="sockets", PcbNear=jref)
        vbus = f"USB_{port}_VBUS"
        b.power("VCC", sw.pin("IN"))
        b.power("GND", sw.pin("GND"), j.pin("GND"), j.pin("Shield"), esd.pin("2"))
        cap("100nF", "sockets", uref, "VCC")
        c_bulk_p = C("220uF", "sockets", near=jref, fp=CP_RADIAL, symbol="C_Polarized")
        c_hf = C("100nF", "sockets", near=jref)
        b.net(vbus, sw.pin("OUT"), j.pin("VBUS"), c_bulk_p.pin(1), c_hf.pin(1), esd.pin("5"))
        b.power("GND", c_bulk_p.pin(2), c_hf.pin(2))
        # the fault line's pull-up is to the RP2354B's own 3.3 V and stands with that chip,
        # inside its supply's island
        r_en, r_flt = R("10k", "sockets", near=uref), R("10k", "sockets", near="U16")
        b.net(f"USB_{port}_EN", gp[f"USB_{port}_EN"], sw.pin("EN"), r_en.pin(1))
        b.power("GND", r_en.pin(2))
        b.net(f"USB_{port}_FLT", gp[f"USB_{port}_FLT"], sw.pin("3"), r_flt.pin(2))
        b.power(V3RP, r_flt.pin(1))
        for wire, jpin, e1, e2 in (("DP", "D+", "1", "6"), ("DM", "D-", "3", "4")):
            r_s, r_pd = R("27", "sockets", near="U16"), R("15k", "sockets", near=jref)
            b.net(f"RP_USB_{port}_{wire}", gp[f"USB_{port}_{wire}"], r_s.pin(1))
            b.net(f"USB_{port}_{wire}", r_s.pin(2), j.pin(jpin), r_pd.pin(1), esd.pin(e1), esd.pin(e2))
            b.power("GND", r_pd.pin(2))

    # ------------------------------------------------------------------ test access
    # J9 and J19: two 2x16 sockets, one for each of two of gusmanb's LogicAnalyzer boards of
    # 2024 (the project's "LogicAnalyzerV2": a Pico, six TXU0104 and a right-angle 2x16 pin
    # header J2 on one board).  An analyzer stands on edge in its socket, and socket pin n is
    # the analyzer's header pad n.  From that board's file (github.com/gusmanb/logicanalyzer,
    # Electronics/LogicAnalyzer/LogicAnalyzerV2/designs/jitx-design/kicad/jitx-design.kicad_pcb,
    # read 2026-12-08): pads 1, 2 GND; 3 VRF (to its reference switch); 4 TRG; 5, 6 5V0;
    # 7, 8 3V3; channel c on pad 33 - 2c for c = 1..12 and on pad 2c - 16 for c = 13..24.
    # Placement, which the footprint's numbering needs to be right (kicad/README.md): pin 1
    # toward the front of the board and the odd pins in the column the Pico faces, so that
    # the analyzer's USB socket points to the back.  J9 is the first analyzer (channels 1-24
    # in its program), J19 the second (25-48); the two are chained by three jumper wires
    # between the analyzers, not through this board.  Every channel goes through 470 ohm
    # (4x0603 arrays RN1..RN12; 470 and not rev C3's 100 because JLCPCB mounts that array
    # without a fee, at the cost of edges a few ns later at the analyzer).  Pins 3 to 8 are left open: the analyzer picks its own
    # reference and its supplies and trigger are its business.
    la_a = ["CPUCLK", "AS", "UDS", "LDS", "RW", "DTACK", "BERR", "VPA", "IPL0", "IPL1", "IPL2", "SYSRESET",
            "ROMOE", "RAMOE", "WEL", "WEU", "DUARTCS", "BUFEN", "HSYNC", "VSYNC", "A1", "A2", "A3", "A4"]
    la_b = ["IOCS", "HALT", "LINK_CLK", "LINK_DAT", "A5", "A6", "A7", "A8"] + [f"D{i}" for i in range(16)]
    rn = [b.part(f"RN{i + 1}", "Device", "R_Pack04", "Resistor_SMD:R_Array_Convex_4x0603", "4x470", sheet="cpu",
                 PcbNear="J9" if i < 6 else "J19") for i in range(12)]
    for k, net in enumerate(la_a + la_b):
        pack, elem = rn[k // 4], k % 4 + 1
        sock, c = (j9, j19)[k // 24], k % 24 + 1          # c: the channel printed on the analyzer
        b.net(net, pack.pin(str(elem)))                     # R1.1 = pin 1 .. R4.1 = pin 4
        b.net(f"LA{k + 1}", pack.pin(str(9 - elem)),        # R1.2 = pin 8 .. R4.2 = pin 5
              sock.pin(str(33 - 2 * c if c <= 12 else 2 * c - 16)))
    for sock in (j9, j19):
        b.power("GND", sock.pin("1"), sock.pin("2"))
        sock.nc("3", "4", "5", "6", "7", "8")
    # test pads: composite video at the jack, the two rails and ground
    for ref, net, near in (("TP1", "VIDEO", "J5"), ("TP2", "+3V3", "U12"), ("TP3", "VCC", "J1"), ("TP4", "GND", "J5"),
                           ("TP8", V3RP, "U28")):
        tp = b.part(ref, "Connector", "TestPoint", "TestPoint:TestPoint_Pad_D1.5mm", net, sheet="power", PcbNear=near)
        (b.power if net in ("+3V3", V3RP, "VCC", "GND") else b.net)(net, tp.pin("1"))
    # U28's two capacitors, last so that they take the highest numbers
    for net in ("VCC", V3RP):
        c = C("4.7uF", "rp", near="U28")
        b.power(net, c.pin(1))
        b.power("GND", c.pin(2))
    apply_parts(b)
    return b


def apply_parts(b, path=os.path.join(HERE, "parts.json")):
    """Attach sourcing fields from parts.json to every part: Manufacturer, MPN, LCSC, Desc,
    Note (our sourcing remarks, kept out of the assembler's BOM), Assembly (pcba | customer |
    socket | dnp), and for socketed chips Socket_Manufacturer, Socket_MPN, Socket_Note, Chip_Supply, Socket_Supply.  A part without an entry is an error: the assembly BOM must
    be complete."""
    with open(path, encoding="utf-8") as f:
        db = json.load(f)
    by_value, by_ref = db.get("by_value", {}), db.get("by_ref", {})
    missing = []
    for ref, part in b.parts.items():
        entry = by_ref.get(ref) or by_value.get(f"{part.value}|{part.footprint}") or by_value.get(f"{part.value}|*")
        if entry is None:
            missing.append(f"{ref} ({part.value}, {part.footprint})")
            continue
        fields = {"Manufacturer": entry.get("mfr", ""), "MPN": entry.get("mpn", ""), "LCSC": entry.get("lcsc", ""),
                  "Desc": entry.get("desc", ""), "Note": entry.get("note", ""), "Assembly": entry.get("assembly", "pcba")}
        if entry.get("assembly") == "socket":
            s = entry["socket"]
            fields.update({"Socket_Manufacturer": s.get("mfr", ""), "Socket_MPN": s.get("mpn", ""),
                           "Socket_LCSC": s.get("lcsc", ""), "Socket_Desc": s.get("desc", ""), "Socket_Note": s.get("note", ""),
                           "Chip_Supply": entry.get("chip_supply", "customer"),
                           "Socket_Supply": entry.get("socket_supply", "pcba")})
        if entry.get("assembly") == "dnp":
            part.dnp = True
        part.props.update({k: v for k, v in fields.items() if v})
    if missing:
        raise SystemExit("parts.json has no entry for:\n  " + "\n  ".join(missing))


if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "build", "other-m68k")
    board = build()
    warnings = board.check()
    for w in warnings:
        print("warning:", w)
    for path in board.write(out):
        print("wrote", path)
    print(f"{len(board.parts)} parts, {len(board.nets)} nets, {len(warnings)} warnings")
    if warnings:
        sys.exit(1)
