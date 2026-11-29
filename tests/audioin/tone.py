#!/usr/bin/env python3
"""tone.py OUT.wav HZ DB [SECONDS]: a sine at DB decibels below full scale (0 = line level
at the jack), 16-bit mono at 96 kHz.  HZ 0 writes silence."""
import math, struct, sys, wave
out, hz, db = sys.argv[1], float(sys.argv[2]), float(sys.argv[3])
secs = float(sys.argv[4]) if len(sys.argv) > 4 else 3.0
rate = 96000
amp = 32767 * 10 ** (-db / 20) if hz else 0
w = wave.open(out, "wb"); w.setnchannels(1); w.setsampwidth(2); w.setframerate(rate)
w.writeframes(b"".join(struct.pack("<h", int(round(amp * math.sin(2 * math.pi * hz * i / rate))))
                       for i in range(int(secs * rate))))
w.close()
