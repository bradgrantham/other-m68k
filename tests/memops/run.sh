#!/bin/sh
# run.sh -- memcpy and memmove as an SDK program gets them. memtest.c (built here as the
# SDK builds its examples) copies at every alignment of the two pointers and at lengths on
# both sides of 65,536, and moves overlapping blocks both ways, checking each byte itself.
# It is the test of fw/memops.S too: the SDK's start-up object carries the BIOS's routines.
# Prints PASS:/FAIL: lines and ALL TESTS PASSED; exit 1 on any failure.
cd "$(dirname "$0")"
TOP=../..
B=build
EMU=$TOP/emu/build/m68k-emu
FLASH=$TOP/fw/build/flash.img
XTOOLS=${XTOOLS:-$HOME/x-tools/m68k-unknown-elf/bin}
fails=0
pass() { echo "PASS: $1"; }
fail() { echo "FAIL: $1"; fails=$((fails + 1)); }
mkdir -p $B
[ -x $EMU ] && [ -f $FLASH ] && [ -f $TOP/sdk/build/libsys.a ] || { echo "run.sh: build the emulator, 'make flash' and the SDK first" >&2; exit 1; }

( cd $TOP/sdk && $XTOOLS/m68k-unknown-elf-gcc -m68000 -Os -Wall -Wextra -Werror -ffunction-sections -fdata-sections \
      -Dprintf=iprintf -I../generated -I. -c -o ../tests/memops/$B/memtest.o ../tests/memops/memtest.c &&
  $XTOOLS/m68k-unknown-elf-gcc -m68000 -nostartfiles -T user.ld -Wl,--gc-sections -Wl,-n -Wl,--no-warn-rwx-segments -Lbuild \
      -Wl,-Map=../tests/memops/$B/memtest.map \
      -o ../tests/memops/$B/MEMTEST.ELF build/crt0.o ../tests/memops/$B/memtest.o -Wl,--start-group -lc -lsys -Wl,--end-group -lgcc ) \
    > $B/build.log 2>&1 && pass "memtest builds against the SDK" || { cat $B/build.log; fail "memtest builds"; exit 1; }

# the routines are the start-up object's, not newlib's
for f in memcpy memmove; do
    awk -v f=$f '$1 == ".text" && $4 ~ /crt0\.o$/ { on = 1; next } $1 ~ /^\.text/ { on = 0 } on && $2 == f { found = 1 } END { exit !found }' $B/memtest.map &&
        pass "$f comes from crt0.o" || fail "$f does not come from crt0.o (see $B/memtest.map)"
done

sh $TOP/fw/test/mkimage.sh $B/sd.img 64 $B/MEMTEST.ELF > /dev/null 2>&1 || { fail "sd image (needs mkfs.vfat and mcopy)"; echo "$fails FAILED"; exit 1; }
"$EMU" --rom $FLASH --sd $B/sd.img --headless --fast --no-audio --no-stdin --exit-on-berr \
    --frames 4000 --type-delay 350 --type 'memtest\n' --text-dump $B/screen.txt > $B/emu.log 2>&1 || { cat $B/emu.log; fail "emulator run"; }
for line in "memcpy: [0-9]* cases, 0 wrong" "memmove: [0-9]* cases, 0 wrong" "memtest: all right"; do
    got=$(grep -o "$line" $B/screen.txt)
    [ -n "$got" ] && pass "$got" || { fail "no line '$line'"; bad=1; }
done
[ -n "$bad" ] && cat $B/screen.txt
grep -o "20 pages: .*frames" $B/screen.txt | sed 's|^|      (a page of 76,800 bytes; pointers 0 and 0, 2 and 2, 1 and 0 past a multiple of 4: |; s|$|)|'

[ $fails = 0 ] && echo "ALL TESTS PASSED" || echo "$fails FAILED"
exit $((fails != 0))
