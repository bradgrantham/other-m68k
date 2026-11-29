#!/usr/bin/env python3
"""check_page.py gray|color PICTURE.png: what `sstv --page 1` sent of p1test's pictures.

gray:  four bands 80 pixels wide of luminance 0, 8, 10 and 15 (generated/palette.h), with no
       color in them: a 640-wide page halved and sent as grays.
color: eight bars 40 pixels wide, of which at least six have color: a 320-wide page sent
       as it is.
Prints PASS/FAIL lines; exit status 1 if a check fails."""
import sys, re
import numpy as np
from PIL import Image

kind, path = sys.argv[1], sys.argv[2]
img = np.asarray(Image.open(path).convert("RGB")).astype(float)
pal = [int(x) for x in re.findall(r"\{\s*(\d+),\s*\d+,\s*\d+\s*\}", open("../../generated/palette.h").read())][:16]
bad = 0
def check(name, ok, detail):
    global bad
    bad += not ok
    print(f"{'PASS' if ok else 'FAIL'}: {name} ({detail})")

if kind == "gray":
    for b, lum in enumerate((0, 8, 10, 15)):
        m = img[20:220, b * 80 + 10:b * 80 + 70].mean(axis=(0, 1))
        check(f"band {b} is gray {pal[lum]}", abs(m - pal[lum]).max() < 30 and m.max() - m.min() < 30,
              "red %.0f green %.0f blue %.0f" % tuple(m))
else:
    colored = 0
    for h in range(8):
        m = img[20:220, h * 40 + 6:h * 40 + 34].mean(axis=(0, 1))
        colored += m.max() - m.min() > 60
    check("color bars arrive in color", colored >= 6, f"{colored} of 8 bars")
sys.exit(1 if bad else 0)
