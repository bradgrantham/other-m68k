#!/usr/bin/env python3
"""measure.py REC.PCM RATE HZ DB FILTER1_HZ FILTER2_HZ [--min-sndr N] [--json]

What a recording of a HZ tone at DB below full scale came out as: its level against what the
input filter should leave of it, and its signal-to-noise ratio from 50 Hz to 7.5 kHz with
distortion counted as noise.  RATE is "num/den" samples a second.  HZ 0: silence, and the
report is how far the samples stray from 128.  Exit 1 if --min-sndr is not met or the level
is more than 1 dB from the expected one."""
import json, math, sys
import numpy as np
args = [a for a in sys.argv[1:] if not a.startswith("--")]
path, rate_s, hz, db, f1, f2 = args[0], args[1], float(args[2]), float(args[3]), float(args[4]), float(args[5])
num, den = rate_s.split("/"); rate = float(num) / float(den)
min_sndr = float(sys.argv[sys.argv.index("--min-sndr") + 1]) if "--min-sndr" in sys.argv else None
y = np.frombuffer(open(path, "rb").read(), dtype=np.uint8).astype(float)
if hz == 0:
    dev = float(np.abs(y - 128).max())
    print("silence: %d samples, none more than %.0f from 128" % (len(y), dev))
    sys.exit(0 if dev <= 1 else 1)
y = y[len(y) // 10:]
y = y - y.mean()
n = len(y); w = np.hanning(n)
Y = np.abs(np.fft.rfft(y * w)) ** 2
f = np.fft.rfftfreq(n, 1 / rate)
sig = np.abs(f - hz) < 6
band = (f >= 50) & (f <= 7500)
s = Y[sig].sum(); rest = Y[band & ~sig].sum()
sndr = 10 * math.log10(s / rest)
amp = math.sqrt(2 * s * 2 / (np.sum(w ** 2) * n))                  # peak, in levels
loss = 10 * math.log10((1 + (hz / f1) ** 2) * (1 + (hz / f2) ** 2))
want = 127 * 10 ** (-(db + loss) / 20)
err = 20 * math.log10(amp / want)
r = dict(hz=hz, db=db, sndr=round(sndr, 1), level_db=round(20 * math.log10(amp / 127), 2), filter_loss_db=round(loss, 2),
         level_error_db=round(err, 2), samples=int(len(y)))
if "--json" in sys.argv: print(json.dumps(r))
else: print("%g Hz at -%g dB: SNDR %.1f dB, level %.2f dB (the filter takes %.2f; off by %+.2f dB)" % (hz, db, sndr, r["level_db"], loss, err))
ok = abs(err) <= 1.0 and (min_sndr is None or sndr >= min_sndr)
sys.exit(0 if ok else 1)
