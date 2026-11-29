#!/bin/sh
# run.sh  -- the audio input end to end in the emulator. arec.c (built here with the SDK)
# records two seconds through sdk/audioin.c and sys_audio_rec_start while the emulator plays a
# tone into the jack (--audio-in) and converts it as CPLD2 would; the file it writes to the
# card is measured against the tone. What this proves is the chain: the register's count
# once a line, the BIOS call, the callback's reading and the table. It does not prove the
# analog parts, which the emulator takes at their nominal values.
# Prints PASS:/FAIL: lines and ALL TESTS PASSED; exit 1 on any failure.
cd "$(dirname "$0")"
TOP=../..
B=build
EMU=$TOP/emu/build/m68k-emu
FLASH=$TOP/fw/build/flash.img
XTOOLS=${XTOOLS:-$HOME/x-tools/m68k-unknown-elf/bin}
def() { sed -n "s/^#define $1 *\([0-9]*\).*/\1/p" $TOP/generated/$2; }
RATE=$(def CPU_CLOCK_HZ hw.h)/$(def VIDEO_NTSC_LINE_CLOCKS hw.h)
F1=$(def AUDIO_IN_FILTER1_HZ audio_in.h); F2=$(def AUDIO_IN_FILTER2_HZ audio_in.h)
fails=0
pass() { echo "PASS: $1"; }
fail() { echo "FAIL: $1"; fails=$((fails + 1)); }
mkdir -p $B
[ -x $EMU ] && [ -f $FLASH ] && [ -f $TOP/sdk/build/libsys.a ] || { echo "run.sh: build the emulator, 'make flash' and the SDK first" >&2; exit 1; }

# the recorder, built as the SDK builds its examples
( cd $TOP/sdk && $XTOOLS/m68k-unknown-elf-gcc -m68000 -Os -Wall -Wextra -Werror -ffunction-sections -fdata-sections \
      -Dprintf=iprintf -I../generated -I. -c -o ../tests/audioin/$B/arec.o ../tests/audioin/arec.c &&
  $XTOOLS/m68k-unknown-elf-gcc -m68000 -nostartfiles -T user.ld -Wl,--gc-sections -Wl,-n -Wl,--no-warn-rwx-segments -Lbuild \
      -o ../tests/audioin/$B/AREC.ELF build/crt0.o ../tests/audioin/$B/arec.o -Wl,--start-group -lc -lsys -Wl,--end-group -lgcc ) \
    > $B/build.log 2>&1 && pass "arec builds against the SDK" || { cat $B/build.log; fail "arec builds"; exit 1; }

# record HZ DB MIN_SNDR: two seconds of that tone, measured
record() {
    name=t$1-$2
    python3 tone.py $B/$name.wav $1 $2 3
    sh $TOP/fw/test/mkimage.sh $B/sd.img 64 $B/AREC.ELF > /dev/null 2>&1 || { fail "sd image (needs mkfs.vfat and mcopy)"; return; }
    "$EMU" --rom $FLASH --sd $B/sd.img --audio-in $B/$name.wav --headless --fast --no-audio --no-stdin --exit-on-berr \
        --frames 800 --type-delay 350 --type 'arec 2 D:REC.PCM\n' --text-dump $B/$name.txt > $B/$name.log 2>&1 || { cat $B/$name.log; fail "$name: emulator run"; return; }
    grep -q "samples in D:REC.PCM" $B/$name.txt || { cat $B/$name.txt; fail "$name: arec did not finish"; return; }
    rm -f $B/$name.pcm
    MTOOLS_SKIP_CHECK=1 mcopy -i $B/sd.img ::/REC.PCM $B/$name.pcm 2>/dev/null || { fail "$name: REC.PCM on the card"; return; }
    want=" (at least $3 dB wanted)"; [ "$1" = 0 ] && want=""
    if out=$(python3 measure.py $B/$name.pcm $RATE $1 $2 $F1 $F2 --min-sndr $3); then pass "$out$want"; else fail "$out$want"; fi
}
record 1000 10 33
grep -q "audio in: 3[0-9][0-9][0-9][0-9] conversions" $B/t1000-10.log && pass "the emulator converted once a line ($(sed -n 's/^m68k-emu: audio in: \([0-9]* conversions\)/\1/p' $B/t1000-10.log))" || { cat $B/t1000-10.log; fail "conversions line"; }
[ "$(wc -c < $B/t1000-10.pcm)" = "$(( 2 * ($RATE) ))" ] && pass "two seconds is $(wc -c < $B/t1000-10.pcm) samples" || fail "recording length $(wc -c < $B/t1000-10.pcm)"
record 300 0 38
record 1000 30 13
record 3000 10 30
record 5000 10 27
record 7000 10 24
# silence: nothing plugged in
record 0 0 0

# ---- the recorder a person runs (sdk/examples/record.c, on drive C:) and sdplay reading what it wrote
# run NAME TYPED [emulator options]: boots with the tone at the jack and the card, types, leaves
# the screen in $B/NAME.txt
run() {
    name=$1; typed=$2; shift 2
    "$EMU" --rom $FLASH --sd $B/sd.img --audio-in $B/t1000-10.wav --headless --fast --no-audio --no-stdin --exit-on-berr \
        --frames 900 --type-delay 350 --type "$typed" --text-dump $B/$name.txt "$@" > $B/$name.log 2>&1 || { cat $B/$name.log; fail "$name: emulator run"; }
}
# wav NAME FILE RATE SECONDS MIN_SNDR: the file on the card is a WAV of that rate and length, and the tone in it measures
wav() {
    rm -f $B/$1.wav $B/$1.pcm
    MTOOLS_SKIP_CHECK=1 mcopy -i $B/sd.img ::/$2 $B/$1.wav 2>/dev/null || { fail "$1: $2 on the card"; return; }
    if out=$(python3 - $B/$1.wav $B/$1.pcm $3 $4 <<'END'
import sys, wave
w = wave.open(sys.argv[1]); rate, secs = int(sys.argv[3]), float(sys.argv[4])
p = (w.getnchannels(), w.getsampwidth(), w.getframerate())
n = w.getnframes(); open(sys.argv[2], "wb").write(w.readframes(n))
import os
size = os.path.getsize(sys.argv[1])
ok = p == (1, 1, rate) and abs(n - rate * secs) <= rate * 0.3 and size == 44 + n + (n & 1)
print("a WAV of 8-bit mono at %d a second, %d samples, %d bytes" % (p[2], n, size))
sys.exit(0 if ok else 1)
END
    ); then pass "$1: $out"; else fail "$1: $out (wanted $3 a second, about $4 seconds)"; return; fi
    if out=$(python3 measure.py $B/$1.pcm $3/1 1000 10 $F1 $F2 --min-sndr $5); then pass "$1: $out (at least $5 dB wanted)"; else fail "$1: $out"; fi
}
sh $TOP/fw/test/mkimage.sh $B/sd.img 64 > /dev/null 2>&1 || fail "sd image"
run rec7850 'record --time 2 D:R1.WAV\n'
grep -q "^Recording D:R1.WAV at 7850 samples a second" $B/rec7850.txt && grep -q "^2.0 seconds in D:R1.WAV (15744 bytes)" $B/rec7850.txt &&
    ! grep -q "lost\|too loud\|stopped" $B/rec7850.txt && pass "record --time 2: 7850 a second by default, 2.0 seconds, nothing lost" || { cat $B/rec7850.txt; fail "record at the default rate"; }
wav rec7850 R1.WAV 7850 2 30
run rec15700 'record --rate 15700 --time 2 D:R2.WAV\n'
grep -q "^2.0 seconds in D:R2.WAV (31444 bytes)" $B/rec15700.txt && ! grep -q "lost\|too loud\|stopped" $B/rec15700.txt &&
    pass "record --rate 15700 --time 2: 2.0 seconds, nothing lost while the card was written" || { cat $B/rec15700.txt; fail "record at the full rate"; }
wav rec15700 R2.WAV 15700 2 33
# until a key: started, left for a second and a half, a key pressed
run reckey 'record D:R3.WAV\n\p\p\p \p'
grep -q "^Press a key to stop.$" $B/reckey.txt && grep -q "^[0-9.]* seconds in D:R3.WAV" $B/reckey.txt && pass "record stops at a key ($(grep -o '^[0-9.]* seconds' $B/reckey.txt))" || { cat $B/reckey.txt; fail "record until a key"; }
wav reckey R3.WAV 7850 1.6 30
# a tone at full level touches the top and the bottom at its peaks: the last line says so
python3 tone.py $B/loud.wav 300 0 3
"$EMU" --rom $FLASH --sd $B/sd.img --audio-in $B/loud.wav --headless --fast --no-audio --no-stdin --exit-on-berr --frames 700 --type-delay 350 \
    --type 'record --time 1 D:R4.WAV\n' --text-dump $B/recloud.txt > $B/recloud.log 2>&1
grep -q "^Too loud at times: turn the source down.$" $B/recloud.txt && pass "a signal that reaches full level is reported as too loud" || { cat $B/recloud.txt; fail "the too-loud report"; }
# what it refuses
run recbad 'record\nrecord --rate 8000 D:X.WAV\nrecord C:X.WAV\nrecord X.WAV\n'
grep -q "^usage: record \[--rate N\] \[--time SECONDS\] FILE.WAV$" $B/recbad.txt && ! awk 'length($0) > 50 { bad = 1 } END { exit !bad }' $B/recbad.txt && grep -q "^record: the rate is 7850 or 15700 samples a second" $B/recbad.txt &&
    [ "$(grep -c 'record to the card, drive D:' $B/recbad.txt)" = 2 ] && pass "record: usage, a rate it has not, drive C: named and as the current drive, all inside 50 columns" || { cat $B/recbad.txt; fail "record's refusals"; }

# sdplay plays both files at the right speed: the tone comes out of the jack at 1 kHz either way
played() {
    run $1 "sdplay D:$2\n" --audio-wav $B/$1-out.wav
    if out=$(python3 - $B/$1-out.wav <<'END'
import sys, wave
import numpy as np
w = wave.open(sys.argv[1]); y = np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).astype(float)
r = w.getframerate(); k = r // 20                             # twentieths of a second that hold steady sound
rms = np.array([y[i:i + k].std() for i in range(0, len(y) - k, k)]); on = np.flatnonzero(rms > 1000)
y = y[on[0] * k:(on[-1] + 1) * k] if len(on) else y[:k]
Y = np.abs(np.fft.rfft((y - y.mean()) * np.hanning(len(y)))); f = np.fft.rfftfreq(len(y), 1 / r)
peak = f[np.argmax(Y)]
print("%.1f seconds of sound, loudest at %.0f Hz" % (len(on) / 20, peak))
sys.exit(0 if abs(peak - 1000) < 15 and 1.7 < len(on) / 20 < 2.2 else 1)
END
    ); then pass "sdplay $2: $out"; else cat $B/$1.txt; fail "sdplay $2: $out"; fi
}
played play7850 R1.WAV
played play15700 R2.WAV
# a WAV as other programs write them: a longer format chunk and a chunk of text, of odd length,
# ahead of the samples (ffmpeg puts a LIST chunk there)
python3 - $B/rec15700.wav $B/list.wav <<'END'
import struct, sys
d = open(sys.argv[1], "rb").read()
fmt, data = d[20:36], d[44:]
note = b"INFOISFT\x05\x00\x00\x00Lavf\x00\x00LIST"[:17]                    # 17 bytes: padded to 18
body = b"WAVE" + b"fmt " + struct.pack("<I", 18) + fmt + b"\x00\x00" + b"LIST" + struct.pack("<I", len(note)) + note + b"\x00" \
     + b"data" + struct.pack("<I", len(data)) + data
open(sys.argv[2], "wb").write(b"RIFF" + struct.pack("<I", len(body)) + body)
END
MTOOLS_SKIP_CHECK=1 mcopy -o -i $B/sd.img $B/list.wav ::/R5.WAV
played playlist R5.WAV
# and says so of a WAV it cannot play
python3 -c "
import wave
w = wave.open('$B/cd.wav', 'wb'); w.setnchannels(1); w.setsampwidth(1); w.setframerate(44100); w.writeframes(bytes([128]) * 1000); w.close()
w = wave.open('$B/st.wav', 'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(15700); w.writeframes(bytes(4000)); w.close()"
MTOOLS_SKIP_CHECK=1 mcopy -o -i $B/sd.img $B/cd.wav ::/CD.WAV && MTOOLS_SKIP_CHECK=1 mcopy -o -i $B/sd.img $B/st.wav ::/ST.WAV
run playbad 'sdplay D:CD.WAV\nsdplay D:ST.WAV\n'
grep -q "^sdplay: D:CD.WAV is at 44100 samples a second$" $B/playbad.txt && grep -q "^sdplay: it plays 15700 and 7850$" $B/playbad.txt && grep -q "^sdplay: D:ST.WAV: only 8-bit mono WAV files play" $B/playbad.txt &&
    pass "sdplay refuses a WAV at another rate and one that is not 8-bit mono" || { cat $B/playbad.txt; fail "sdplay's refusals"; }

[ $fails = 0 ] && echo "ALL TESTS PASSED" || echo "$fails FAILED"
exit $((fails != 0))
