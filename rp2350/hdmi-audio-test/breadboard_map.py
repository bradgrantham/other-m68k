#!/usr/bin/env python3
"""Draws breadboard-map.svg: one way to wire a Pico 2 or Pico 2 W to a plain HDMI breakout
on a solderless breadboard, for the HDMI audio test.

The layout is Brad's bench of 2026-12-03: the Pico at rows 1 to 20 with its USB socket at
row 1, and a breakout whose odd pins 19..1 are at rows 35..44 on the left and whose even
pins 18..2 are at rows 36..44 on the right.  A place on the board is written L16 or R36:
the side of the centre channel and the row.  The five holes of a row on one side are one
connection, so the column drawn for a wire end is only a suggestion.

Before it draws anything the script follows every connection from the HDMI socket back to
the Pico and stops if a signal does not reach the right pin through exactly one resistor,
if a ground or the 5 V does not arrive direct, or if two different things meet.

    python3 breadboard_map.py            # writes breadboard-map.svg beside this file
"""
import os
from html import escape

# ------------------------------------------------------------------ what is plugged where

PICO_LEFT = ["GP0", "GP1", "GND", "GP2", "GP3", "GP4", "GP5", "GND", "GP6", "GP7",
             "GP8", "GP9", "GND", "GP10", "GP11", "GP12", "GP13", "GND", "GP14", "GP15"]   # pins 1..20
PICO_RIGHT = ["VBUS", "VSYS", "GND", "3V3_EN", "3V3", "ADC_VREF", "GP28", "AGND", "GP27", "GP26",
              "RUN", "GP22", "GND", "GP21", "GP20", "GP19", "GP18", "GND", "GP17", "GP16"]  # pins 40..21

HDMI = {1: "D2+", 2: "ground (D2 shield)", 3: "D2-", 4: "D1+", 5: "ground (D1 shield)", 6: "D1-",
        7: "D0+", 8: "ground (D0 shield)", 9: "D0-", 10: "CK+", 11: "ground (CK shield)", 12: "CK-",
        13: "CEC: leave", 14: "leave", 15: "SCL: leave", 16: "SDA: leave", 17: "ground",
        18: "+5 V", 19: "hot plug: leave"}
HDMI_NODE = {}                                  # HDMI pin -> (side, row)
for i, pin in enumerate(range(19, 0, -2)):
    HDMI_NODE[pin] = ("L", 35 + i)
for i, pin in enumerate(range(18, 0, -2)):
    HDMI_NODE[pin] = ("R", 36 + i)

# The firmware's pin order (src/main.c: HDMI_CLK_BIT 2, HDMI_LANE_BITS {0, 6, 4}).
SIGNAL_GPIO = {"D0+": "GP12", "D0-": "GP13", "CK+": "GP14", "CK-": "GP15",
               "D2+": "GP16", "D2-": "GP17", "D1+": "GP18", "D1-": "GP19"}

COLOUR = {"D0": "#1f6fd0", "D1": "#1e9e4a", "D2": "#d0312d", "CK": "#8e44ad",
          "GND": "#222222", "5V": "#e67e22", "LED": "#0b8f8f"}

# The two USB sockets of the hdmi_audio_test_usb programs (src/usb_input.h): they are off
# the board, so the map only marks the Pico's pins and lists what goes to them.
USB_PINS = {("L", 4): "USB A  D+", ("L", 5): "USB A  D-", ("L", 9): "USB B  D+", ("L", 10): "USB B  D-",
            ("L", 3): "USB A ground", ("L", 8): "USB B ground"}

# The heartbeat (src/main.c, HEARTBEAT_PIN): GP9, a resistor, an LED, ground.
HEARTBEAT_GPIO = "GP9"
LED_ANODE, LED_CATHODE = "L52", "L53"


def node(s):
    return (s[0], int(s[1:]))


# Resistors: letter, signal, the end towards the Pico, the end towards the socket, the two
# columns it is drawn in.  Two pairs stay on their own side of the board and their
# resistors stand along it, four rows apart (0.4 inch, the usual bend).  The other two
# pairs change sides, and their resistors lie across the centre channel and do the crossing.
RESISTORS = [
    ("A", "D0+", "L22", "L26", "c", "c"),
    ("B", "D0-", "L23", "L27", "e", "e"),
    ("C", "CK+", "L29", "R29", "d", "g"),
    ("D", "CK-", "L30", "R30", "d", "g"),
    ("E", "D2-", "R31", "L31", "g", "d"),
    ("F", "D2+", "R32", "L32", "g", "d"),
    ("G", "D1-", "R22", "R26", "h", "h"),
    ("H", "D1+", "R23", "R27", "f", "f"),
    ("J", "LED", "L48", "L52", "c", "c"),
]

# Wires: what it carries, from, to, lane (the track it is drawn in beside the board; None
# for a short link drawn straight down a column), columns of its two ends.
WIRES = [
    ("D0+", "L16", "L22", 0, "a", "a"),
    ("D0-", "L17", "L23", 1, "a", "a"),
    ("CK+", "L19", "L29", 3, "a", "a"),
    ("CK-", "L20", "L30", 4, "a", "a"),
    ("D2+", "R20", "R32", 3, "j", "j"),
    ("D2-", "R19", "R31", 2, "j", "j"),
    ("D1+", "R17", "R23", 1, "j", "j"),
    ("D1-", "R16", "R22", 0, "j", "j"),
    ("D0+", "L26", "L41", 0, "a", "a"),
    ("D0-", "L27", "L40", 1, "a", "a"),
    ("CK+", "R29", "R40", 4, "j", "j"),
    ("CK-", "R30", "R39", 5, "j", "j"),
    ("D2+", "L32", "L44", 4, "a", "a"),
    ("D2-", "L31", "L43", 3, "a", "a"),
    ("D1+", "R27", "R43", 1, "j", "j"),
    ("D1-", "R26", "R42", 0, "j", "j"),
    ("GND", "L18", "L36", 2, "a", "a"),
    ("GND", "L36", "L39", None, "b", "b"),
    ("GND", "L39", "L42", None, "c", "c"),
    ("GND", "R18", "R41", 6, "j", "j"),
    ("GND", "R41", "R44", None, "i", "i"),
    ("5V", "R1", "R36", 7, "j", "j"),
    ("LED", "L12", "L48", 5, "a", "a"),
    ("GND", "L53", "L42", None, "b", "b"),
]


def check():
    """Follow the connections and stop if the map is wrong."""
    parent = {}

    def find(a):
        parent.setdefault(a, a)
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a

    for _, a, b, *_ in WIRES:
        parent[find(node(a))] = find(node(b))
    pico = {}
    for i in range(20):
        pico[("L", i + 1)] = PICO_LEFT[i]
        pico[("R", i + 1)] = PICO_RIGHT[i]
    hdmi_at = {v: k for k, v in HDMI_NODE.items()}

    def members(n):
        root = find(n)
        return sorted(m for m in list(parent) if find(m) == root)

    def what(n):
        """The plugged things that a group of joined places holds."""
        out = set()
        for m in members(n):
            if m in pico:
                out.add("Pico " + pico[m])
            if m in hdmi_at:
                out.add("HDMI %d" % hdmi_at[m])
        return out

    # each signal: socket pin, alone on its side of one resistor; the right GPIO, alone on the other
    used_resistor_ends = {}
    for letter, sig, a, b, *_ in RESISTORS:
        for end in (a, b):
            assert node(end) not in used_resistor_ends, "two resistors share %s" % end
            used_resistor_ends[node(end)] = letter
        if sig == "LED":
            # the heartbeat: its GPIO alone on one side; the LED's long leg alone on the
            # other; the short leg on ground
            assert what(node(a)) == {"Pico " + HEARTBEAT_GPIO}, what(node(a))
            assert node(b) == node(LED_ANODE) and what(node(b)) == set(), what(node(b))
            assert "Pico GND" in what(node(LED_CATHODE)) and node(LED_CATHODE) not in used_resistor_ends
            continue
        pin = [p for p, name in HDMI.items() if name == sig][0]
        assert what(node(a)) == {"Pico " + SIGNAL_GPIO[sig]}, (letter, sig, what(node(a)))
        assert what(node(b)) == {"HDMI %d" % pin}, (letter, sig, what(node(b)))
    assert len(RESISTORS) == 9
    # every resistor end is a place a wire reaches, and holds one resistor only
    for n in used_resistor_ends:
        assert len(members(n)) >= 2 or n == node(LED_ANODE), "nothing but a resistor at %s%d" % n
    # grounds and 5 V arrive without a resistor
    for pin in (2, 5, 8, 11, 17):
        w = what(HDMI_NODE[pin])
        assert "Pico GND" in w and all(x == "Pico GND" or HDMI[int(x.split()[1])].startswith("ground") for x in w), (pin, w)
        assert HDMI_NODE[pin] not in used_resistor_ends
    assert what(HDMI_NODE[18]) == {"Pico VBUS", "HDMI 18"}
    # the pins to leave alone are left alone
    for pin in (13, 14, 15, 16, 19):
        assert find(HDMI_NODE[pin]) == HDMI_NODE[pin] and HDMI_NODE[pin] not in used_resistor_ends, pin
    # no wire lands on a Pico pin it should not: every Pico pin touched is one of ours
    wanted = set(SIGNAL_GPIO.values()) | {"GND", "VBUS", HEARTBEAT_GPIO}
    for n in list(parent):
        if n in pico:
            assert pico[n] in wanted, "a wire on Pico %s at %s%d" % (pico[n], n[0], n[1])
    # at most five things in the five holes of a place (a plugged pin, wire ends, resistor ends)
    load = {}
    for _, a, b, *_ in WIRES:
        for e in (a, b):
            load[node(e)] = load.get(node(e), 0) + 1
    for n in used_resistor_ends:
        load[n] = load.get(n, 0) + 1
    for n, k in load.items():
        k += (n in pico) + (n in hdmi_at)
        assert k <= 3, "%s%d is crowded: %d" % (n[0], n[1], k)


# ------------------------------------------------------------------ drawing

P = 24                                   # one hole pitch
ROWS = 54
Y0 = 96
COLS = "abcdefghij"
XA = 246
X = {c: XA + i * P + (3 * P - P if i >= 5 else 0) for i, c in enumerate(COLS)}   # the channel is 0.3 inch
LANE_L = lambda k: 224 - 8 * k
LANE_R = lambda k: 532 + 8 * k
W, H = 1350, 1440
SHIFT = 48                               # room on the left for the longest label


def y(row):
    return Y0 + (row - 1) * P


def group(sig):
    return sig[:2] if sig[0] in "DC" else sig


def led(o):
    """The LED, across two rows in one column: long leg up."""
    (_, ra), (_, rb) = node(LED_ANODE), node(LED_CATHODE)
    xx = X["c"]
    o.append('<path d="M %g %g L %g %g" stroke="#777" stroke-width="2"/>' % (xx, y(ra), xx, y(rb)))
    o.append('<circle cx="%g" cy="%g" r="10" fill="#ff5a4d" stroke="#a11d14" stroke-width="2"/>' % (xx, (y(ra) + y(rb)) / 2))
    for r in (ra, rb):
        o.append('<circle cx="%g" cy="%g" r="3.5" fill="#777"/>' % (xx, y(r)))
    o.append('<rect x="%g" y="%g" width="128" height="38" rx="3" fill="#ffffff" fill-opacity="0.94" stroke="#bbb" stroke-width="0.8"/>' % (
        xx + 16, y(ra) - 9))
    o.append(text(xx + 22, y(ra) + 5, "LED: long leg, row %d" % ra, 11, fill="#222"))
    o.append(text(xx + 22, y(rb) + 1, "short leg, row %d" % rb, 11, fill="#222"))


def text(x, yy, s, size=12, anchor="start", fill="#222", weight="normal", extra=""):
    return '<text x="%g" y="%g" font-size="%d" text-anchor="%s" fill="%s" font-weight="%s" %s>%s</text>' % (
        x, yy, size, anchor, fill, weight, extra, escape(s))


def draw():
    o = []
    o.append('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %d %d" width="%d" height="%d" '
             'font-family="Helvetica, Arial, sans-serif">' % (W, H, W, H))
    o.append('<rect width="%d" height="%d" fill="#ffffff"/>' % (W, H))
    o.append(text(20, 34, "Breadboard map: Pico 2 W to a plain HDMI breakout, for rp2350/hdmi-audio-test", 20, weight="bold"))
    o.append(text(20, 56, "Seen from above, the Pico at the far end. L and R are your left and right; the number is the row. "
                          "L16 = any free hole of row 16 on the left of the centre channel.", 13, fill="#444"))

    # the board
    o.append('<g transform="translate(%d,0)">' % SHIFT)
    o.append('<rect x="%g" y="%g" width="%g" height="%g" rx="6" fill="#f6f4ee" stroke="#cfcab8"/>' % (
        X["a"] - 16, y(1) - 16, X["j"] - X["a"] + 32, y(ROWS) - y(1) + 32))
    o.append('<rect x="%g" y="%g" width="%g" height="%g" fill="#e9e5d8"/>' % (
        X["e"] + 14, y(1) - 16, X["f"] - X["e"] - 28, y(ROWS) - y(1) + 32))
    for r in range(1, ROWS + 1):
        for c in COLS:
            o.append('<circle cx="%g" cy="%g" r="2.6" fill="#b9b4a3"/>' % (X[c], y(r)))
    for c in COLS:
        o.append(text(X[c], y(1) - 22, c, 11, "middle", "#888"))
        o.append(text(X[c], y(ROWS) + 30, c, 11, "middle", "#888"))
    o.append(text((X["a"] + X["j"]) / 2, y(ROWS) + 48, "rows 55 to 64 are not used; nor are the power rails, unless you ground them (README)", 11, "middle", "#888"))

    # row numbers and what is plugged in each place
    hdmi_at = {v: k for k, v in HDMI_NODE.items()}
    used = set()
    for _, a, b, *_ in WIRES:
        used.add(node(a)), used.add(node(b))
    for r in range(1, ROWS + 1):
        o.append(text(180, y(r) + 4, str(r), 11, "end", "#777"))
        o.append(text(600, y(r) + 4, str(r), 11, "start", "#777"))
        for side, xx, anchor in (("L", 150, "end"), ("R", 628, "start")):
            label, strong = None, (side, r) in used
            if r <= 20:
                name = PICO_LEFT[r - 1] if side == "L" else PICO_RIGHT[r - 1]
                pin = r if side == "L" else 41 - r
                label = "%s  (pin %d)" % (name, pin)
                if (side, r) in USB_PINS:
                    label = "%s:  %s" % (USB_PINS[(side, r)], label)
                    strong = True
            elif (side, r) in hdmi_at:
                pin = hdmi_at[(side, r)]
                label = "HDMI %d  %s" % (pin, HDMI[pin])
            if label:
                o.append(text(xx, y(r) + 4, label, 12, anchor, "#111" if strong else "#999", "bold" if strong else "normal"))

    # the Pico
    px0, px1 = X["c"] - 13, X["h"] + 13
    o.append('<rect x="%g" y="%g" width="%g" height="%g" rx="4" fill="#2f7d4f" stroke="#1d5234"/>' % (
        px0, y(1) - 13, px1 - px0, y(20) - y(1) + 26))
    o.append('<rect x="%g" y="%g" width="54" height="26" rx="3" fill="#c9c9c9" stroke="#888"/>' % ((px0 + px1) / 2 - 27, y(1) - 30))
    o.append(text((px0 + px1) / 2, y(1) - 13, "USB", 11, "middle", "#333", "bold"))
    o.append(text((px0 + px1) / 2, y(8), "Pico 2 W", 17, "middle", "#fff", "bold"))
    o.append(text((px0 + px1) / 2, y(9), "USB socket at row 1", 12, "middle", "#dff3e6"))
    o.append(text((px0 + px1) / 2, y(10), "pin 1 at the far left", 12, "middle", "#dff3e6"))
    for r in range(1, 21):
        for c in "ch":
            o.append('<rect x="%g" y="%g" width="9" height="9" fill="#e8c860" stroke="#8a6d1b" stroke-width="0.8"/>' % (X[c] - 4.5, y(r) - 4.5))

    # the breakout
    bx0, bx1 = X["a"] - 13, X["f"] + 13
    o.append('<rect x="%g" y="%g" width="%g" height="%g" rx="4" fill="#3b8f5a" fill-opacity="0.13" stroke="#2f7d4f" '
             'stroke-dasharray="7 4" stroke-width="1.6"/>' % (bx0, y(35) - 13, bx1 - bx0, y(44) - y(35) + 26))
    for pin, (side, r) in HDMI_NODE.items():
        c = "e" if side == "L" else "f"
        o.append('<rect x="%g" y="%g" width="10" height="10" fill="#333"/>' % (X[c] - 5, y(r) - 5))
    o.append('<rect x="%g" y="%g" width="%g" height="34" rx="3" fill="#ffffff" fill-opacity="0.92" stroke="#2f7d4f" stroke-width="0.8"/>' % (
        X["a"] - 13, y(45) - 5, bx1 - bx0))
    o.append(text((bx0 + bx1) / 2, y(45) + 8, "HDMI breakout on its sockets", 11, "middle", "#1d5234", "bold"))
    o.append(text((bx0 + bx1) / 2, y(45) + 22, "(dashed; connector hangs to the left)", 11, "middle", "#1d5234"))

    # wires in their lanes
    ends = []                                   # (x, y, number, colour)
    for n, (sig, a, b, lane, ca, cb) in enumerate(WIRES, 1):
        (sa, ra), (sb, rb) = node(a), node(b)
        col = COLOUR[group(sig)]
        dash = ' stroke-dasharray="7 4"' if sig.endswith("-") else ""
        if lane is None:
            d = "M %g %g L %g %g" % (X[ca], y(ra), X[cb], y(rb))
        else:
            lx = LANE_L(lane) if sa == "L" else LANE_R(lane)
            d = "M %g %g H %g V %g H %g" % (X[ca], y(ra), lx, y(rb), X[cb])
        o.append('<path d="%s" fill="none" stroke="%s" stroke-width="3" stroke-linejoin="round"%s/>' % (d, col, dash))
        ends.append((X[ca], y(ra), n, col))
        ends.append((X[cb], y(rb), n, col))

    # resistors
    for letter, sig, a, b, ca, cb in RESISTORS:
        (sa, ra), (sb, rb) = node(a), node(b)
        x1, y1, x2, y2 = X[ca], y(ra), X[cb], y(rb)
        col = COLOUR[group(sig)]
        o.append('<path d="M %g %g L %g %g" stroke="#777" stroke-width="2"/>' % (x1, y1, x2, y2))
        cx, cy = (x1 + x2) / 2, (y1 + y2) / 2
        if x1 == x2:
            o.append('<rect x="%g" y="%g" width="16" height="58" rx="5" fill="#e3c48f" stroke="%s" stroke-width="2"/>' % (cx - 8, cy - 29, col))
        else:
            o.append('<rect x="%g" y="%g" width="70" height="16" rx="5" fill="#e3c48f" stroke="%s" stroke-width="2"/>' % (cx - 35, cy - 8, col))
        o.append(text(cx, cy + 4, letter, 12, "middle", "#222", "bold"))
        for xx, yy in ((x1, y1), (x2, y2)):
            o.append('<circle cx="%g" cy="%g" r="3.5" fill="#777"/>' % (xx, yy))

    led(o)

    for xx, yy, n, col in ends:
        o.append('<circle cx="%g" cy="%g" r="8.5" fill="%s" stroke="#fff" stroke-width="1.5"/>' % (xx, yy, col))
        o.append(text(xx, yy + 3.4, str(n), 9, "middle", "#fff", "bold"))

    o.append('</g>')

    # ---------------------------------------------------------------- the lists
    px = 890
    yy = 92

    def head(s):
        nonlocal yy
        o.append(text(px, yy, s, 15, weight="bold"))
        o.append('<line x1="%d" y1="%g" x2="%d" y2="%g" stroke="#bbb"/>' % (px, yy + 5, W - 20, yy + 5))
        yy += 24

    def line(s, size=12.5, fill="#222", dy=17):
        nonlocal yy
        o.append(text(px, yy, s, int(size), fill=fill))
        yy += dy

    head("Read first")
    for s in ("The Pico's USB socket is at row 1, so pin 1 (GP0) is at L1 and",
              "VBUS (pin 40) at R1. If yours is the other way round, stop.",
              "The five holes of a row on one side are one connection: use",
              "any free one. The columns drawn are only a suggestion.",
              "Only insulated wire goes under the breakout. The resistors",
              "sit in the open, between rows 22 and 32.",
              "A numbered dot is a wire end. Both ends of a wire have the",
              "same number. A dashed line is the minus wire of a pair."):
        line(s)
    yy += 8

    head("Resistors: 8 x 220 ohm, and one for the LED")
    o.append(text(px, yy, "", 12))
    for letter, sig, a, b, ca, cb in RESISTORS:
        how = "along the %s side" % ("left" if a[0] == "L" else "right") if a[0] == b[0] else "across the channel"
        if sig == "LED":
            how = "330 ohm, or 220; to the LED"
        col = COLOUR[group(sig)]
        o.append('<rect x="%d" y="%g" width="16" height="13" rx="3" fill="#e3c48f" stroke="%s" stroke-width="2"/>' % (px, yy - 11, col))
        o.append(text(px + 8, yy, letter, 11, "middle", "#222", "bold"))
        o.append(text(px + 28, yy, sig, 12.5, weight="bold"))
        o.append(text(px + 70, yy, "%s to %s" % (a, b), 12.5))
        o.append(text(px + 170, yy, how, 12.5, fill="#555"))
        yy += 17
    yy += 8

    head("Wires: 24")
    parts = {}
    for letter, sig, a, b, *_ in RESISTORS:
        parts[a] = "resistor " + letter
        parts[b] = "resistor " + letter

    def place(n):
        s, r = node(n)
        if n in parts:
            return parts[n]
        if r <= 20:
            return (PICO_LEFT[r - 1] if s == "L" else PICO_RIGHT[r - 1])
        if (s, r) == node(LED_CATHODE):
            return "LED short leg"
        return "HDMI %d" % hdmi_at[(s, r)]

    for n, (sig, a, b, lane, ca, cb) in enumerate(WIRES, 1):
        col = COLOUR[group(sig)]
        o.append('<circle cx="%d" cy="%g" r="8.5" fill="%s"/>' % (px + 9, yy - 4, col))
        o.append(text(px + 9, yy - 0.6, str(n), 9, "middle", "#fff", "bold"))
        o.append(text(px + 28, yy, {"GND": "ground", "5V": "+5 V", "LED": "LED"}.get(sig, sig), 12.5, weight="bold"))
        o.append(text(px + 84, yy, "%s to %s" % (a, b), 12.5))
        o.append(text(px + 180, yy, "%s to %s" % (place(a), place(b)), 12.5, fill="#555"))
        yy += 17
        if n in (8, 16, 22):
            yy += 5
    line("If it is too cramped under the connector, leave out 18 and 19.", fill="#555")
    line("23 and 24 are the heartbeat LED: GP9, resistor J, the LED, ground.", fill="#555")
    yy += 8

    head("Order of work")
    for s in ("1. Pico, and the two socket strips for the breakout.",
              "2. Wires 9 to 22: they end under the breakout.",
              "3. Resistors A to H, then wires 1 to 8.  The LED when you like.",
              "4. Tape over the breakout's underside, then seat it."):
        line(s)
    yy += 8

    head("With a meter, before any power (no USB, no HDMI cable)")
    for s in ("Each signal, HDMI pin to its GPIO pin on the Pico: about 220 ohms.",
              "HDMI 2, 5, 8, 11, 17 to a Pico GND pin: 0 ohms.",
              "HDMI 18 to VBUS: 0 ohms.  HDMI 18 to ground: not 0.",
              "Each signal pin to its neighbours and to ground: open, or megohms.",
              "HDMI 13, 14, 15, 16, 19 to everything: open.",
              "Running: the LED changes once a second. Eight times a second",
              "means core 0 is alive and no frames are going out."):
        line(s)

    yy += 8
    head("USB sockets, for the _usb programs (not on the board)")
    for s in ("Socket A: D+ to L4 (GP2), D- to L5 (GP3).  B: D+ to L9 (GP6), D- to L10 (GP7).",
              "Each socket: pin 1 (VBUS) to the Pico's VBUS, pin 4 to ground (L3, L8).",
              "Each D+ and each D-: a resistor of 4.7k to 8.2k to ground, four in all.",
              "A socket's pins run VBUS, D-, D+, ground: find which end is VBUS",
              "before a device goes in."):
        line(s)

    o.append("</svg>")
    return "\n".join(o)


if __name__ == "__main__":
    check()
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "breadboard-map.svg")
    with open(out, "w") as f:
        f.write(draw())
    print("checked; wrote", out)
