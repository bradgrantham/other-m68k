#!/bin/sh
# run.sh [host]  -- SSTV encoder tests. Host part: host_test.c (sample budgets, 9 WAVs) and
# decode.py on three of them. Emulator part: SSTV.ELF on the card sends the console in Robot 36 to
# --audio-wav (the audio pulse + the board's RC filter model) and writes a WAV to D:; both are decoded.
# The board's sample rate is its line rate, read from generated/hw.h.
# Prints PASS:/FAIL: lines and ALL TESTS PASSED; exit 1 on any failure.
cd "$(dirname "$0")"
MODE=$1
TOP=../..
B=build
EMU=$TOP/emu/build/m68k-emu
FLASH=$TOP/fw/build/flash.img
BOARD_RATE=$(sed -n 's/^#define CPU_CLOCK_HZ \([0-9]*\)UL$/\1/p' $TOP/generated/hw.h)/$(sed -n 's/^#define VIDEO_NTSC_LINE_CLOCKS \([0-9]*\)$/\1/p' $TOP/generated/hw.h)
fails=0
pass() { echo "PASS: $1"; }
fail() { echo "FAIL: $1"; fails=$((fails + 1)); }
step() { if "$@" > "$B/last.log" 2>&1; then return 0; else cat "$B/last.log"; return 1; fi; }

mkdir -p $B
echo "== host encoder"
gcc -std=gnu11 -O2 -Wall -Wextra -I$TOP/sdk -I$TOP/fw -I$TOP/generated -o $B/host_test host_test.c || { fail "host_test builds"; exit 1; }
if ./$B/host_test $B > $B/host_test.log 2>&1; then pass "host_test ($(tail -1 $B/host_test.log))"; else cat $B/host_test.log; fail "host_test"; fi
for t in "r36-board $BOARD_RATE" "r72-15625 15625/1" "m1-48k 48000/1"; do
    set -- $t
    if python3 decode.py $B/$1.wav $B/$1.png --rate $2 --ref $B/card.ppm > $B/decode-$1.log 2>&1; then pass "decode $1 ($(grep -c '^PASS' $B/decode-$1.log) checks)"
    else cat $B/decode-$1.log; fail "decode $1"; fi
done
[ "$MODE" = host ] && { echo "host part only"; [ $fails = 0 ] && echo "ALL TESTS PASSED"; exit $((fails != 0)); }

echo "== emulator"
[ -x $EMU ] && [ -f $FLASH ] || { echo "run.sh: build the emulator and 'make flash' first" >&2; exit 1; }
# Robot 36 from the console (38 s of audio): about 2300 frames after the 350-frame boot delay
# sstv is a card program (make card), not on C:: the card image carries it
cp $TOP/sdk/build/sstv.elf $B/SSTV.ELF
sh $TOP/fw/test/mkimage.sh $B/sd.img 64 $B/SSTV.ELF > /dev/null 2>&1 || fail "sd image (needs mkfs.vfat and mcopy)"
step "$EMU" --rom $FLASH --sd $B/sd.img --headless --no-stdin --exit-on-berr --frames 2900 \
    --type 'sstv --no-ui\n' --type-delay 350 --audio-wav $B/emu-r36.wav --text-dump $B/emu-r36.txt
grep -q "240 lines," $B/emu-r36.txt && pass "sstv ran: $(grep '240 lines,' $B/emu-r36.txt)" || { cat $B/emu-r36.txt; fail "sstv summary line"; }
if python3 decode.py $B/emu-r36.wav $B/emu-r36.png --rate 48000/1 > $B/decode-emu.log 2>&1; then pass "decode emulator audio ($(grep -c '^PASS' $B/decode-emu.log) checks)"
else cat $B/decode-emu.log; fail "decode emulator audio"; fi
# --wav onto D:
step "$EMU" --rom $FLASH --sd $B/sd.img --headless --fast --no-stdin --exit-on-berr --frames 3000 \
    --type 'sstv --no-ui --wav D:OUT.WAV\n' --type-delay 350 --no-audio --text-dump $B/emu-wav.txt
grep -q "OUT.WAV in" $B/emu-wav.txt && pass "wav written: $(grep 'OUT.WAV in' $B/emu-wav.txt)" || { cat $B/emu-wav.txt; fail "sstv --wav summary line"; }
rm -f $B/target.wav
MTOOLS_SKIP_CHECK=1 mcopy -i $B/sd.img ::/OUT.WAV $B/target.wav 2>/dev/null || fail "OUT.WAV on the card"
if [ -f $B/target.wav ] && python3 decode.py $B/target.wav $B/target.png --rate $BOARD_RATE > $B/decode-target.log 2>&1; then pass "decode target WAV ($(grep -c '^PASS' $B/decode-target.log) checks)"
else [ -f $B/target.wav ] && cat $B/decode-target.log; fail "decode target WAV"; fi
# the flash volume is refused
step "$EMU" --rom $FLASH --sd $B/sd.img --headless --fast --no-stdin --frames 500 \
    --type 'sstv --no-ui --wav C:OUT.WAV\n' --type-delay 350 --no-audio --text-dump $B/emu-cwav.txt
grep -q "too small" $B/emu-cwav.txt && pass "C: refused for --wav" || { cat $B/emu-cwav.txt; fail "C: refused for --wav"; }

[ $fails = 0 ] && echo "ALL TESTS PASSED" || echo "$fails FAILED"
exit $((fails != 0))
