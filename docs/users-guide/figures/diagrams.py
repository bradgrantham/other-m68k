#!/usr/bin/env python3
"""Draw the guide's line diagrams as SVG.   usage: diagrams.py OUTDIR

  colors.svg    the 144 colors with their hex numbers (from generated/palette.h)
  byte.svg       how the eight bits of a color byte are shared out
  screenmem.svg  the screen with the addresses of its corners
  memmap.svg     the memory map
  joyport.svg    the joystick port, looking into the socket on the board
  serial.svg     a serial header
  pulse.svg      samples as pulses of different widths, and the levels they give

Addresses come from generated/hw.h where it has them and colors from generated/palette.h,
so the pictures follow the spec.
"""
import os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
HW = open(os.path.join(HERE, "..", "..", "..", "generated", "hw.h")).read()
SPOT, INK, PAPER = "#c2410c", "#1a1a1a", "#fbf7ef"
SANS = "Nimbus Sans, DejaVu Sans, sans-serif"
MONO = "DejaVu Sans Mono, monospace"


def hw(name):
    m = re.search(r"#define\s+%s\s+(0x[0-9A-Fa-f]+)" % name, HW)
    if not m:
        sys.exit("diagrams.py: %s is not in generated/hw.h" % name)
    return int(m.group(1), 16)


def svg(w, h, body):
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %g %g" font-family="%s">\n%s\n</svg>\n'
            % (w, h, SANS, "\n".join(body)))


def text(x, y, s, size=4, anchor="middle", fill=INK, weight="normal", font=None):
    return ('<text x="%g" y="%g" font-size="%g" text-anchor="%s" fill="%s" font-weight="%s"%s '
            'dominant-baseline="central">%s</text>'
            % (x, y, size, anchor, fill, weight, ' font-family="%s"' % font if font else "", s))


def rect(x, y, w, h, fill="white", stroke=INK, sw=0.4, rx=0):
    return ('<rect x="%g" y="%g" width="%g" height="%g" rx="%g" fill="%s" stroke="%s" stroke-width="%g"/>'
            % (x, y, w, h, rx, fill, stroke, sw))


def palette():
    """generated/palette.h: the modeled red, green and blue of each of the 256 bytes."""
    src = open(os.path.join(HERE, "..", "..", "..", "generated", "palette.h")).read()
    m = re.search(r"video_rgb\[256\]\[3\]\s*=\s*\{(.*?)\};", src, re.S)
    rows = re.findall(r"\{\s*(\d+),\s*(\d+),\s*(\d+)\s*\}", m.group(1)) if m else []
    if len(rows) != 256:
        sys.exit("diagrams.py: video_rgb is not in generated/palette.h")
    return [tuple(int(v) for v in r) for r in rows]


PAL = palette()
HUES = ("yellow-green", "green", "blue-green", "sky blue", "violet-blue", "purple", "rose", "orange")


def hexrgb(b):
    return "#%02x%02x%02x" % PAL[b]


def colors():
    """Nine rows of sixteen: the grays, then each hue.  The row is the byte's first hex digit
    and the column its second.  (The even first digits 2 to e are the grays again.)"""
    c, x0, y0, out = 9.6, 12, 10, []
    rows = [(0, "grays")] + [(2 * h + 1, HUES[h]) for h in range(8)]
    for i in range(16):
        out.append(text(x0 + i * c + c / 2, 5, "%x" % i, 3.6, font=MONO, fill=SPOT, weight="bold"))
    for j, (digit, name) in enumerate(rows):
        y = y0 + j * c
        out.append(text(5, y + c / 2, "%x" % digit, 3.6, font=MONO, fill=SPOT, weight="bold"))
        out.append(text(x0 + 16 * c + 2.5, y + c / 2, name, 3.9, "start"))
        for lum in range(16):
            b = digit << 4 | lum
            r, g, bl = PAL[b]
            x = x0 + lum * c
            out.append(rect(x, y, c, c, hexrgb(b), "none", 0))
            light = 0.3 * r + 0.59 * g + 0.11 * bl > 128
            out.append(text(x + c / 2, y + c / 2, "%02x" % b, 3.1, font=MONO,
                            fill="black" if light else "white"))
    out.append(rect(x0, y0, 16 * c, 9 * c, "none", INK, 0.4))
    return svg(196, y0 + 9 * c + 2, out)


def byte():
    out, w = [], 16
    groups = (("HUE", 0, 3, SPOT, "0 to 7"), ("COLOR", 3, 1, "#2456d6", "0 or 1"),
              ("BRIGHTNESS", 4, 4, "#444444", "0 to 15"))
    weights = (4, 2, 1, 1, 8, 4, 2, 1)
    for i in range(8):
        col = [g for g in groups if g[1] <= i < g[1] + g[2]][0][3]
        out.append(rect(6 + i * w, 16, w, w, "white", col, 0.9))
        out.append(text(6 + i * w + w / 2, 16 + w / 2, str(weights[i]), 6, fill=col, weight="bold"))
        out.append(text(6 + i * w + w / 2, 11, "bit %d" % (7 - i), 3.2))
    for name, start, n, col, span in groups:
        x0, x1 = 6 + start * w + 1.5, 6 + (start + n) * w - 1.5
        out.append('<path d="M%g 36 v3 H%g v-3" fill="none" stroke="%s" stroke-width="0.7"/>' % (x0, x1, col))
        out.append(text((x0 + x1) / 2, 45, name, 3.6 if n == 1 else 4.2, fill=col, weight="bold"))
        out.append(text((x0 + x1) / 2, 50.5, span, 3.4))
    return svg(140, 55, out)


def screenmem():
    p0 = hw("FB_PAGE0_ADDR")
    out = [rect(30, 10, 128, 96, hexrgb(0x91), INK, 0.6, 2)]      # the console's background byte
    corners = ((30, 10, p0, "end", -2, -4), (158, 10, p0 + 319, "start", 2, -4),
               (30, 106, p0 + 239 * 320, "end", -2, 4), (158, 106, p0 + 240 * 320 - 1, "start", 2, 4))
    for x, y, a, anchor, dx, dy in corners:
        out.append('<circle cx="%g" cy="%g" r="1.3" fill="%s"/>' % (x, y, SPOT))
        out.append(text(x + dx, y + dy, "%x" % a, 4, anchor, font=MONO, fill=SPOT, weight="bold"))
    out.append(text(94, 50, "320 pixels across", 4.5, fill="white"))
    out.append(text(94, 58, "240 rows down", 4.5, fill="white"))
    out.append(text(94, 70, "each row is hex 140 bytes", 3.6, fill="#aab"))
    return svg(188, 116, out)


def memmap():
    rows = (   # (start, end, name, note, color); a None start draws a gap
        (hw("RAM_BASE"), 0x400, "Vectors", "the processor's table of addresses", "#e9e4d6"),
        (0x400, hw("USER_BASE"), "BIOS working memory", "", "#e9e4d6"),
        (hw("USER_BASE"), hw("FB_PAGE1_ADDR"), "Your programs", "842 KB", "#ffffff"),
        (hw("FB_PAGE1_ADDR"), hw("FB_PAGE0_ADDR"), "Picture, page 1", "", "#c9d7f5"),
        (hw("FB_PAGE0_ADDR"), 0x100000, "Picture, page 0", "the page you normally see", "#c9d7f5"),
        (None, None, "nothing here", "", None),
        (hw("ROM_BASE"), hw("ROM_BASE") + hw("FLASH_VOL_OFFSET"), "ROM: the BIOS", "256 KB", "#f6d9c9"),
        (hw("ROM_BASE") + hw("FLASH_VOL_OFFSET"), hw("ROM_BASE") + 0x100000, "ROM: drive C:", "768 KB", "#f6d9c9"),
        (hw("IO_BASE"), hw("IO_BASE") + 0x10000, "Keyboard, SD card, lights, sound", "CPLD 2", "#d8ecd5"),
        (hw("SW_BASE"), hw("SW_BASE") + 0x10000, "Picture switches", "CPLD 1", "#d8ecd5"),
        (hw("DUART_BASE"), hw("DUART_BASE") + 0x10000, "Serial ports and joystick", "the 68681", "#d8ecd5"),
        (None, None, "nothing here", "", None),
    )
    out, y, h = [], 4, 11
    for start, end, name, note, col in rows:
        if start is None:
            out.append('<path d="M40 %g l5 2.5 l-5 2.5 M110 %g l-5 2.5 l5 2.5" fill="none" stroke="%s" stroke-width="0.4"/>'
                       % (y, y, INK))
            out.append(text(75, y + 2.6, name, 3.2, fill="#777"))
            y += 6
            continue
        out.append(rect(40, y, 70, h, col))
        out.append(text(75, y + h / 2, name, 3.8, weight="bold"))
        out.append(text(37, y + 2.4, "%06x" % start, 3.4, "end", font=MONO, fill=SPOT, weight="bold"))
        out.append(text(37, y + h - 2.2, "%06x" % (end - 1), 3.0, "end", font=MONO, fill="#777"))
        if note:
            out.append(text(113, y + h / 2, note, 3.3, "start"))
        y += h
    return svg(196, y + 4, out)


def joyport():
    # male DE-9 on the board, looking into it: pins 1..5 on top from left, 6..9 below
    out = ['<path d="M14 8 H96 Q102 8 100.5 14 L95 36 Q93.5 42 87 42 H23 Q16.5 42 15 36 L9.5 14 Q8 8 14 8 Z" '
           'fill="%s" stroke="%s" stroke-width="0.7"/>' % (PAPER, INK)]
    for i in range(5):
        x = 23 + i * 16
        out.append('<circle cx="%g" cy="19" r="3.2" fill="white" stroke="%s" stroke-width="0.5"/>' % (x, INK))
        out.append(text(x, 19, str(i + 1), 3.6, weight="bold"))
    for i in range(4):
        x = 31 + i * 16
        out.append('<circle cx="%g" cy="32" r="3.2" fill="white" stroke="%s" stroke-width="0.5"/>' % (x, INK))
        out.append(text(x, 32, str(i + 6), 3.6, weight="bold"))
    return svg(110, 50, out)


def serial():
    names = ("GND", "CTS", "5 V", "TXD", "RXD", "RTS")
    out = [rect(8, 14, 6 * 14 + 4, 14, PAPER, INK, 0.6, 1.5)]
    for i, n in enumerate(names):
        x = 17 + i * 14
        out.append(rect(x - 2.2, 18.8, 4.4, 4.4, "#d4a017", INK, 0.4))
        out.append(text(x, 9, str(i + 1), 3.6, weight="bold", fill=SPOT))
        out.append(text(x, 34, n, 3.6))
    return svg(100, 40, out)


def pulse():
    """Five samples as the pulses CPLD 2 makes of them.  A period is 456 ticks of the fast
    clock (spec: audio); the wire is high for the last (sample + 1) of its first 256."""
    period, window = 456, 256
    rows = ((0, "1 tick"), (64, "65 ticks"), (128, "129 ticks"), (192, "193 ticks"), (255, "256 ticks"))
    out, y, x0, sx = [], 6, 22, 0.105
    for v, ticks in rows:
        out.append(text(4, y + 6, str(v), 4.2, "start", font=MONO, fill=SPOT, weight="bold"))
        lo, hi = y + 10, y + 2
        d = "M%g %g" % (x0, lo)
        for rep in range(2):
            p = x0 + rep * period * sx
            d += " H%g V%g H%g V%g" % (p + (window - v - 1) * sx, hi, p + window * sx, lo)
        d += " H%g" % (x0 + 2 * period * sx)
        out.append('<path d="%s" fill="none" stroke="%s" stroke-width="0.6"/>' % (d, INK))
        out.append('<line x1="%g" y1="%g" x2="%g" y2="%g" stroke="#999" stroke-width="0.3" stroke-dasharray="1 1"/>'
                   % (x0 + period * sx, y, x0 + period * sx, y + 12))
        out.append(rect(126, y + 1, 30, 10, "white", "#999", 0.3))
        out.append(rect(126, y + 1, 30 * v / 255, 10, SPOT, "none", 0))
        out.append(text(160, y + 6, ticks, 4, "start"))
        y += 16
    out.append(text(4, y + 2, "sample", 3.8, "start"))
    out.append(text(x0 + period * sx / 2, y + 2, "one pulse", 3.8))
    out.append(text(x0 + period * sx * 1.5, y + 2, "the next", 3.8))
    out.append(text(141, y + 2, "level", 3.8))
    out.append(text(160, y + 2, "wire on for", 3.8, "start"))
    return svg(196, y + 7, out)


def main():
    outdir = sys.argv[1]
    os.makedirs(outdir, exist_ok=True)
    for name, fn in (("colors", colors), ("byte", byte), ("screenmem", screenmem), ("memmap", memmap),
                     ("joyport", joyport), ("serial", serial), ("pulse", pulse)):
        open(os.path.join(outdir, name + ".svg"), "w").write(fn())


if __name__ == "__main__":
    main()
