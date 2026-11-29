#!/usr/bin/env python3
"""board.py - the other-m68k single-board computer as a gen_sch.Board.

    python3 board.py [outdir]      writes outdir/other-m68k*.kicad_sch, .kicad_pro, lib tables

This is board revision 2 as far as its circuit is decided (2026-11-29): the clock, the CPU
part, video from resistors, the audio pulse's divider, the second PS/2 port and the audio
input.  It makes a schematic that passes ERC and the netlist check.  It does not make a board:
placement.json, the routed board in release/ and the order files are still rev C3's, and the
connectors that docs/rev2-plan.md leaves open (JTAG J7, the analyzer header J9, the serial
headers J2 and J11) are drawn as rev C3 had them.

Sources of truth (read these before changing anything here):
  spec/board.json, generated/HARDWARE.md       what the board does; every resistor and
                                                capacitor of the video network (video.dac),
                                                the audio output (audio) and the audio input
                                                (audio_in) is read from the spec below
  docs/architecture.md                          buses, DTACK sharing, reset (section 6)
  docs/rev2-plan.md                             the video output stage, the audio input
  hdl/pins_cpld1_mmu.json, hdl/pins_cpld2_io.json  CPLD signal -> PLCC84 pin (loaded below)
  data sheets                                   every pin number below was checked against
                                                MC68000UM (DIP-64), MC68681 Table 2-1,
                                                ATF1508AS pinout tables, SN74AHCT245,
                                                TLV3201 (TI SBOS561C, DBV package) and
                                                MCP6561 (Microchip DS20002139E, SOT-23-5)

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
  * Second PS/2 port J13: wired as J3 is, with its own two 4.7 k pull-ups.
  * 68681 inputs IP0..IP5: 10 k to VCC each; IP0..IP4 carry the joystick port switches (rev C3), IP5 is spare.
    Crystal: 15 pF on X1 to GND, 0-5 pF on X2 marked DNP (data sheet section 2.2/2.3).
  * ATF1508 dedicated inputs OE1 (84) and OE2/GCLK2 (2): signal inputs where the pin map
    uses them (CPLD1 takes A3 and A14 there, CPLD2 A19 on pin 2), tied to GND where it does not.
  * JTAG header: 1 TCK, 2 GND, 3 TDO, 4 VCC, 5 TMS, 6 GND, 7 n/c, 8 GND, 9 TDI, 10 GND.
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
C0603 = "Capacitor_SMD:C_0603_1608Metric"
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
    b = Board("other-m68k", title="Griffin Jr.: 68000 SBC with 68681 DUART, framebuffer, PS/2, SD, audio",
              rev="2 (draft, spec rev %d)" % sp["board"]["revision"])
    for name, title in (("cpu", "68000 CPU"), ("memory", "SRAM, flash, bus transceivers"),
                        ("cpld1", "CPLD1 MMU, clock, JTAG"), ("cpld2", "CPLD2 I/O, PS/2, SD, LEDs"),
                        ("video", "Composite video from resistors"), ("audio", "Audio out and in"),
                        ("io", "DUART, serial, headers, reset"), ("power", "USB-C power, 3.3 V LDO")):
        b.sheet(name, title)

    newR, newC, newD = Counter("R"), Counter("C"), Counter("D")

    def R(value, sheet, near=None):
        return b.part(newR(), "Device", "R", R0603, value, sheet=sheet, **({"PcbNear": near} if near else {}))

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
    u12 = b.part("U12", "Regulator_Linear", "AP2112K-3.3", "Package_TO_SOT_SMD:SOT-23-5", "AP2112K-3.3", sheet="power")
    u13 = b.part("U13", "Power_Supervisor", "MCP130-xxxxTT", "Package_TO_SOT_SMD:SOT-23", "MCP130T-450I/TT", sheet="io")
    x1 = b.part("X1", "Oscillator", "CXO_DIP8", "Oscillator:Oscillator_DIP-8", "%.5gMHz" % (sp["board"]["osc_hz"] / 1e6), sheet="cpld1")
    y1 = b.part("Y1", "Device", "Crystal", "Crystal:Crystal_HC49-U_Vertical", "3.6864MHz", sheet="io")
    j1 = b.part("J1", "Connector", "USB_C_Receptacle_PowerOnly_6P",
                "Connector_USB:USB_C_Receptacle_GCT_USB4125-xx-x_6P_TopMnt_Horizontal", "USB-C power", sheet="power")
    # J2, J11: right-angle headers, pins out of the back edge, so that an FTDI breakout with a
    # right-angle socket goes in through the case wall; each has 25.4 mm of the edge to itself
    # (the breakouts are 17.9 mm wide). Pin 1's end and the pins' reach are to be checked with a
    # breakout on a 1:1 print (docs/rev2-plan.md, "Serial").
    j2 = b.part("J2", "Connector_Generic", "Conn_01x06", "Connector_PinHeader_2.54mm:PinHeader_1x06_P2.54mm_Horizontal",
                "FTDI (GND CTS VCC TXD RXD RTS)", sheet="io")
    j3 = b.part("J3", "other-m68k", "Mini-DIN-6_Shield", "other-m68k:MiniDIN-6_CUI_MD-60SM_Horizontal", "PS/2", sheet="cpld2")
    j4 = b.part("J4", "Connector", "Micro_SD_Card_Det_Hirose_DM3AT", "Connector_Card:microSD_HC_Hirose_DM3AT-SF-PEJM5",
                "microSD DM3AT-SF-PEJM5", sheet="cpld2")
    j5 = b.part("J5", "Connector", "Conn_Coaxial", "other-m68k:RCA_CUI_RCJ-041_Horizontal", "RCA composite", sheet="video")
    j6 = b.part("J6", "Connector_Audio", "AudioJack3", "Connector_Audio:Jack_3.5mm_CUI_SJ1-3523N_Horizontal",
                "3.5mm audio", sheet="audio")
    j14 = b.part("J14", "Connector_Audio", "AudioJack3", "Connector_Audio:Jack_3.5mm_CUI_SJ1-3523N_Horizontal",
                 "3.5mm audio in", sheet="audio")
    u15 = b.part("U15", "Comparator", "MCP6561-OT", "Package_TO_SOT_SMD:SOT-23-5", sp["audio_in"]["comparator"], sheet="audio", PcbNear="U7")
    j13 = b.part("J13", "other-m68k", "Mini-DIN-6_Shield", "other-m68k:MiniDIN-6_CUI_MD-60SM_Horizontal", "PS/2 B", sheet="cpld2")
    q2 = b.part("Q2", "Transistor_BJT", "BC847", "Package_TO_SOT_SMD:SOT-23", "BC847C", sheet="video", PcbNear="J5")
    j7 = b.part("J7", "Connector_Generic", "Conn_02x05_Odd_Even", "Connector_PinHeader_2.54mm:PinHeader_2x05_P2.54mm_Vertical",
                "JTAG (ByteBlaster)", sheet="cpld1")
    j11 = b.part("J11", "Connector_Generic", "Conn_01x06", "Connector_PinHeader_2.54mm:PinHeader_1x06_P2.54mm_Horizontal",
                 "FTDI B (GND CTS VCC TXD RXD RTS)", sheet="io")
    j12 = b.part("J12", "Connector", "DE9_Pins_MountingHoles",
                 "Connector_Dsub:DSUB-9_Pins_Horizontal_P2.77x2.84mm_EdgePinOffset7.70mm_Housed_MountingHolesOffset9.12mm",
                 "Joystick (Atari DE-9)", sheet="io")
    u14 = b.part("U14", "74xx", "74HC14", "Package_SO:SOIC-14_3.9x8.7mm_P1.27mm", "74HC14", sheet="io")
    q1 = b.part("Q1", "Transistor_BJT", "MMDT3904", "Package_TO_SOT_SMD:SOT-363_SC-70-6", "MMDT3904", sheet="io", PcbNear="U14")
    f2 = b.part("F2", "Device", "Polyfuse", "Fuse:Fuse_1206_3216Metric", "200mA", sheet="io", PcbNear="J12")
    j9 = b.part("J9", "Connector_Generic", "Conn_02x15_Odd_Even", "Connector_PinHeader_2.54mm:PinHeader_2x15_P2.54mm_Vertical",
                "Logic analyzer (gusmanb 2x15)", sheet="cpu")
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
    r_tms, r_tdi1, r_tdi2 = R("10k", "cpld1", near="U6"), R("10k", "cpld1", near="U6"), R("10k", "cpld2", near="U7")
    b.net("JTAG_TCK", j7.pin(1), u6.pin("62"), u7.pin("62"))
    b.net("JTAG_TMS", j7.pin(5), u6.pin("23"), u7.pin("23"), r_tms.pin(2))
    b.net("JTAG_TDI", j7.pin(9), u6.pin("14"), r_tdi1.pin(2))
    b.net("JTAG_TDO1", u6.pin("71"), u7.pin("14"), r_tdi2.pin(2))
    b.net("JTAG_TDO", u7.pin("71"), j7.pin(3))
    b.power("VCC", r_tms.pin(1), r_tdi1.pin(1), r_tdi2.pin(1), j7.pin(4))
    b.power("GND", j7.pin(2), j7.pin(6), j7.pin(8), j7.pin(10))
    j7.nc(7)

    # ------------------------------------------------------------------ CPLD2 peripherals
    # PS/2 (mini-DIN 6: 1 DATA, 3 GND, 4 VCC, 5 CLK; 2 and 6 unused)
    for name, pin in (("PS2_DAT", 1), ("PS2_CLK", 5)):
        r = R("4.7k", "cpld2", near="J3")
        b.net(name, u7.pin(p2[name]), j3.pin(pin), r.pin(2))
        b.power("VCC", r.pin(1))
    b.power("VCC", j3.pin(4))
    b.power("GND", j3.pin(3), j3.pin("SH"))
    j3.nc(2, 6)
    # second PS/2 port (revision 2; CPLD2 serves both with one receiver): the same wiring
    for name, pin in (("PS2B_DAT", 1), ("PS2B_CLK", 5)):
        r = R("4.7k", "cpld2", near="J13")
        b.net(name, u7.pin(p2[name]), j13.pin(pin), r.pin(2))
        b.power("VCC", r.pin(1))
    b.power("VCC", j13.pin(4))
    b.power("GND", j13.pin(3), j13.pin("SH"))
    j13.nc(2, 6)
    # NMI button: active high, 10k pull-down, 100 nF debounce
    r = R("10k", "cpld2", near="SW2")
    c = C("100nF", "cpld2", near="SW2")
    b.net("NMIBTN", u7.pin(p2["NMIBTN"]), sw2.pin(2), r.pin(1), c.pin(1))
    b.power("GND", r.pin(2), c.pin(2))
    b.power("VCC", sw2.pin(1))
    # LEDs
    for name, dref in (("LED0", "D3"), ("LED1", "D4")):
        r = R("1k", "cpld2", near="U7")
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
    r_f1, c_f1 = R(ohms(ai["filter_r1_ohm"]), "audio", near="U15"), C(farads_nf(ai["filter_c1_nf"]) + " C0G", "audio", near="U15")
    r_f2, c_f2 = R(ohms(ai["filter_r2_ohm"]), "audio", near="U15"), C(farads_nf(ai["filter_c2_nf"]) + " C0G", "audio", near="U15")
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
    # signals and the rails after spec rev 7). TTL levels, 5 V; CTS/RTS/VCC not connected.
    b.net("FTDI_TXD", j2.pin(4), u10.pin("RXDA"))
    b.net("FTDI_RXD", j2.pin(5), u10.pin("TXDA"))
    b.power("GND", j2.pin(1))
    j2.nc(2, 3, 6)
    b.net("FTDIB_TXD", j11.pin(4), u10.pin("RXDB"))
    b.net("FTDIB_RXD", j11.pin(5), u10.pin("TXDB"))
    b.power("GND", j11.pin(1))
    # rev C3: serial B powers its device (the serial-mouse MAX232 adapter): 5 V on pin 3 through a
    # 200 mA polyfuse and a Schottky diode (a 5 V FTDI cable plugged in here cannot back-feed the
    # board); DUART OP1 on pin 6 (RTS) lets firmware switch the mouse's RTS/DTR power to detect it
    f3 = b.part("F3", "Device", "Polyfuse", "Fuse:Fuse_1206_3216Metric", "200mA", sheet="io", PcbNear="J11")
    d8 = b.part("D8", "Diode", "BAT54W", "Package_TO_SOT_SMD:SOT-323_SC-70", "BAT54W", sheet="io", PcbNear="J11")
    b.power("VCC", f3.pin(1))
    b.net("SERB_5V_FUSED", f3.pin(2), d8.pin("1"))                 # BAT54W: 1 = A, 3 = K
    b.net("SERB_VCC", d8.pin("3"), j11.pin(3))
    b.net("DUART_OP1", u10.pin("OP1"), j11.pin(6))
    j11.nc(2)
    for i in range(6):                                             # inputs pulled high (the joystick switches pull them low)
        r = R("10k", "io", near="U10")
        b.net(f"DUART_IP{i}", u10.pin(f"IP{i}"), r.pin(2))
        b.power("VCC", r.pin(1))
    u10.nc(*[f"OP{i}" for i in range(2, 8)])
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
        d = b.part(dref, "Diode", "BAT54W", "Package_TO_SOT_SMD:SOT-323_SC-70", "BAT54W", sheet="io", PcbNear="U14")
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
    b.power("VBUS", j1.pins("VBUS"), f1.pin(1))                    # A9 + hidden B9
    b.power("VCC", f1.pin(2))
    b.power("GND", j1.pins("GND"), j1.pin("SHIELD"))               # A12 + hidden B12, S1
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
    # 3.3 V LDO for the SD card, 1 uF in and out; VOUT is a power_out pin, so no PWR_FLAG
    b.power("VCC", u12.pin("VIN"), u12.pin("EN"))
    b.power("GND", u12.pin("GND"))
    b.power("+3V3", u12.pin("VOUT"), flag=False)
    for net in ("VCC", "+3V3"):
        c = C("1uF", "power", near="U12")
        b.power(net, c.pin(1))
        b.power("GND", c.pin(2))
    for h in holes:
        b.power("GND", h.pin(1))

    # ------------------------------------------------------------------ test access
    # J9: 2x15 header with the pinout of gusmanb's LogicAnalyzer channel header (pin 1 = CH0,
    # pin 2 = CH23, odd pins CH0..CH11, even pins CH23..CH12, 25/26 GND, 27/29 EXT_T, 28 3V3,
    # 30 5V/VRef).  Every channel goes through 100 ohm (4x0603 arrays RN1..RN6) so a slipped
    # probe cannot short a bus line.  27-30 are left open: the analyzer's shifter keeps its own
    # 5 V reference and the trigger pins are its business.
    la = ["CPUCLK", "AS", "UDS", "LDS", "RW", "DTACK", "BERR", "VPA", "IPL0", "IPL1", "IPL2", "SYSRESET",
          "ROMOE", "RAMOE", "WEL", "WEU", "DUARTCS", "BUFEN", "HSYNC", "VSYNC", "A1", "A2", "A3", "A4"]
    rn = [b.part(f"RN{i + 1}", "Device", "R_Pack04", "Resistor_SMD:R_Array_Convex_4x0603", "4x100", sheet="cpu", PcbNear="J9")
          for i in range(6)]
    for k, net in enumerate(la):
        pack, elem = rn[k // 4], k % 4 + 1
        b.net(net, pack.pin(str(elem)))                     # R1.1 = pin 1 .. R4.1 = pin 4
        j9pin = 2 * k + 1 if k <= 11 else 2 * (23 - k) + 2
        b.net(f"LA{k}", pack.pin(str(9 - elem)), j9.pin(str(j9pin)))   # R1.2 = pin 8 .. R4.2 = pin 5
    b.power("GND", j9.pin("25"), j9.pin("26"))
    j9.nc("27", "28", "29", "30")
    # test pads: composite video at the jack, the two rails and ground
    for ref, net, near in (("TP1", "VIDEO", "J5"), ("TP2", "+3V3", "U12"), ("TP3", "VCC", "J1"), ("TP4", "GND", "J5")):
        tp = b.part(ref, "Connector", "TestPoint", "TestPoint:TestPoint_Pad_D1.5mm", net, sheet="power", PcbNear=near)
        (b.power if net in ("+3V3", "VCC", "GND") else b.net)(net, tp.pin("1"))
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
