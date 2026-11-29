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


echo "== page 1's mode (sys_video_page_mode) and sstv --page 1"
# p1test.c is built here as the SDK builds its examples. One session: the checks (which end with
# a 640-wide picture on show), the note read after the BIOS has put the monitor's mode back, a
# 320-wide picture, the 640-wide one again ended by a fault, and sstv sending what is left.
XTOOLS=${XTOOLS:-$HOME/x-tools/m68k-unknown-elf/bin}
( cd $TOP/sdk && $XTOOLS/m68k-unknown-elf-gcc -m68000 -Os -Wall -Wextra -Werror -ffunction-sections -fdata-sections \
      -I../generated -I. -c -o ../tests/sstv/$B/p1test.o ../tests/sstv/p1test.c &&
  $XTOOLS/m68k-unknown-elf-gcc -m68000 -nostartfiles -T user.ld -Wl,--gc-sections -Wl,-n -Wl,--no-warn-rwx-segments -Lbuild \
      -o ../tests/sstv/$B/P1TEST.ELF build/crt0.o ../tests/sstv/$B/p1test.o -Wl,--start-group -lc -lsys -Wl,--end-group -lgcc ) \
    > $B/p1build.log 2>&1 && pass "p1test builds against the SDK" || { cat $B/p1build.log; fail "p1test builds"; }
sh $TOP/fw/test/mkimage.sh $B/sd.img 64 $B/SSTV.ELF $B/P1TEST.ELF > /dev/null 2>&1 || fail "sd image"
step "$EMU" --rom $FLASH --sd $B/sd.img --headless --fast --no-stdin --frames 4200 --no-audio --type-delay 350 \
    --type 'D:\np1test\n\pp1test -q\n\pp1test -c\n\pp1test -q\n\pp1test -f\n\pp1test -q\n\psstv --page 1 --no-ui --wav D:P1.WAV\n' --text-dump $B/emu-p1.txt
rm -f $B/p1.log $B/p1.wav
MTOOLS_SKIP_CHECK=1 mcopy -i $B/sd.img ::/P1.LOG $B/p1.log 2>/dev/null || fail "P1.LOG on the card"
MTOOLS_SKIP_CHECK=1 mcopy -i $B/sd.img ::/P1.WAV $B/p1.wav 2>/dev/null || fail "P1.WAV on the card"
want="checks 15 wrong 0, shell 0 start 0
note 3
bars shown, note 0
note 0
bands shown, note 3, now a fault
note 3"
if [ "$(tr -d '\r' < $B/p1.log 2>/dev/null)" = "$want" ]; then
    pass "the note: 15 checks in the program; kept when a program ends (3) and when one faults (3) with page 1 on show at 640 and the monitor at 320"
else cat $B/p1.log $B/emu-p1.txt 2>/dev/null; fail "the note of page 1's mode (P1.LOG)"; fi
grep -q "Exception 4" $B/emu-p1.txt && pass "the fault was a fault" || fail "no fault report on the screen"
if [ -f $B/p1.wav ] && python3 decode.py $B/p1.wav $B/p1.png --rate $BOARD_RATE > $B/decode-p1.log 2>&1 && python3 check_page.py gray $B/p1.png > $B/check-p1.log 2>&1
then pass "a 640-wide page 1 is sent as grays ($(grep -c '^PASS' $B/check-p1.log) bands)"
else cat $B/decode-p1.log $B/check-p1.log 2>/dev/null; fail "a 640-wide page 1 sent as grays"; fi
# and a 320-wide one still goes out in color
step "$EMU" --rom $FLASH --sd $B/sd.img --headless --fast --no-stdin --frames 3600 --no-audio --type-delay 350 \
    --type 'D:\np1test -c\n\psstv --page 1 --no-ui --wav D:P1C.WAV\n' --text-dump $B/emu-p1c.txt
rm -f $B/p1c.wav
MTOOLS_SKIP_CHECK=1 mcopy -i $B/sd.img ::/P1C.WAV $B/p1c.wav 2>/dev/null || fail "P1C.WAV on the card"
if [ -f $B/p1c.wav ] && python3 decode.py $B/p1c.wav $B/p1c.png --rate $BOARD_RATE > $B/decode-p1c.log 2>&1 && python3 check_page.py color $B/p1c.png > $B/check-p1c.log 2>&1
then pass "a 320-wide page 1 is sent in color ($(sed -n 's/.*(\(.*\))/\1/p' $B/check-p1c.log))"
else cat $B/decode-p1c.log $B/check-p1c.log 2>/dev/null; fail "a 320-wide page 1 sent in color"; fi

[ $fails = 0 ] && echo "ALL TESTS PASSED" || echo "$fails FAILED"
exit $((fails != 0))
