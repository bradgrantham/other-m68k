#!/bin/sh
# run.sh  -- the audio input end to end in the emulator. arec.c (built here with the SDK)
# records two seconds through sdk/audioin.c and sys_audio_rec while the emulator plays a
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

[ $fails = 0 ] && echo "ALL TESTS PASSED" || echo "$fails FAILED"
exit $((fails != 0))
