#!/bin/sh
# run.sh  -- the mouse on PS/2 port B, through the BIOS in the emulator: the BIOS starts a
# mouse with a wheel, one without, and finds an empty socket empty; `mousetest` follows it;
# the queue gives a program (mpath.c, built here) every report in order with each button
# change in its place, the sum of them, nothing from before the program started, and the
# whole movement when more reports came than it holds; a damaged byte costs one report; the
# keyboard goes on working on the shared receiver. The emulator's mouse is moved by \<m:..>
# steps in --type; the screen is read with --text-dump.
# Prints PASS:/FAIL: lines and ALL TESTS PASSED; exit 1 on any failure.
cd "$(dirname "$0")"
TOP=../..
B=build
EMU=$TOP/emu/build/m68k-emu
FLASH=$TOP/fw/build/flash.img
fails=0
pass() { echo "PASS: $1"; }
fail() { echo "FAIL: $1"; fails=$((fails + 1)); }
mkdir -p $B
[ -x $EMU ] && [ -f $FLASH ] || { echo "run.sh: build the emulator and 'make flash' first" >&2; exit 1; }

# run KEYS FRAMES [emulator options]: type them at the monitor; the screen goes to $B/screen.txt
run() {
    keys=$1; frames=$2; shift 2
    "$EMU" --rom $FLASH --sd $B/sd.img --headless --fast --no-audio --no-stdin --exit-on-berr \
        --frames $frames --type-delay 350 --type "$keys" --text-dump $B/screen.txt "$@" > $B/last.log 2>&1 \
        || { cat $B/last.log; fail "emulator run"; }
}
# has TEXT NAME: some line of the screen is exactly TEXT, leading spaces aside
has() { if sed 's/^ *//' $B/screen.txt | grep -qxF -- "$1"; then pass "$2"; else cat $B/screen.txt; fail "$2"; fi; }
hasnot() { if sed 's/^ *//' $B/screen.txt | grep -qF -- "$1"; then cat $B/screen.txt; fail "$2"; else pass "$2"; fi; }

# mpath.c is built here as the SDK builds its examples
XTOOLS=${XTOOLS:-$HOME/x-tools/m68k-unknown-elf/bin}
( cd $TOP/sdk && $XTOOLS/m68k-unknown-elf-gcc -m68000 -Os -Wall -Wextra -Werror -ffunction-sections -fdata-sections \
      -I../generated -I. -c -o ../tests/mouse/$B/mpath.o ../tests/mouse/mpath.c &&
  $XTOOLS/m68k-unknown-elf-gcc -m68000 -nostartfiles -T user.ld -Wl,--gc-sections -Wl,-n -Wl,--no-warn-rwx-segments -Lbuild \
      -o ../tests/mouse/$B/MPATH.ELF build/crt0.o ../tests/mouse/$B/mpath.o -Wl,--start-group -lc -lsys -Wl,--end-group -lgcc ) \
    > $B/build.log 2>&1 && pass "mpath builds against the SDK" || { cat $B/build.log; fail "mpath builds"; }
sh $TOP/fw/test/mkimage.sh $B/sd.img 64 $B/MPATH.ELF > /dev/null 2>&1 || fail "sd image (needs mkfs.vfat and mcopy)"

# ---- what the BIOS finds on port B ----
run 'info\ninfo hw\n' 600
has "Mouse     with a wheel" "a mouse with a wheel is started"
has "Mouse     started 1, 0 failed sends" "once, and every byte to it was acknowledged"
has "0 reports, 0 resyncs, 0 overruns" "a mouse at rest sends nothing"
has "PS/2      0 errors" "no byte from either port arrived damaged"
has "Keyboard  answered 1, 0 failed sends" "the keyboard was answered as before"
run 'info\ninfo hw\n' 600 --mouse plain
has "Mouse     no wheel" "a mouse without a wheel is started as one"
run 'info\ninfo hw\n' 600 --mouse none
has "Mouse     none" "an empty socket: no mouse"
has "Mouse     started 0, 2 failed sends" "the reset was tried twice and no more"
has "Keyboard  answered 1, 0 failed sends" "and the keyboard is not disturbed"

# ---- mousetest, and keys typed while the mouse reports ----
run 'mousetest\n\p\<m:10,-5>\p\<m:+l>\p\<m:300,2>\p\<m:-l>\p\<m:w-2>\p\<m:+r>\<m:-r>\p\<m:-400,200>\p\px' 900
has "mouse with a wheel (any key quits)" "mousetest finds it"
has "x 160 y 120  ---  wheel 0  reports 0" "the pointer starts in the middle"
has "x 170 y 115  ---  wheel 0  reports 1" "10 right and 5 up"
has "x 170 y 115  L--  wheel 0  reports 2" "the left button"
has "x 319 y 117  L--  wheel 0  reports 4" "300 right: two reports, stopped at the edge"
has "x 319 y 117  ---  wheel -2  reports 6" "the wheel, two notches away"
has "x 319 y 117  --R  wheel -2  reports 8" "a click of the right button between two lines is shown"
has "x   0 y 239  ---  wheel -2  reports 10" "400 left and 200 down: the other corner"
run 'echo \<m:3,3>hello\<m:3,3>there\ninfo hw\n' 600
has "hellothere" "keys typed while the mouse reports arrive whole"
has "2 reports, 0 resyncs, 0 overruns" "and the reports sent meanwhile were counted"
has "PS/2      0 errors" "with no damaged byte"

# ---- the queue ----
STEPS='\<m:5,0>\<m:+l>\<m:0,7>\<m:6,-2>\<m:-l>\<m:-3,-3>\<m:w1>'
run "D:\n\<m:50,50>\pmpath\n\p\p$STEPS\px" 1000
has "ready 0" "a program starts with nothing the mouse did before it"
has "1: 5 0 0 b0 p0 r0 f1" "the reports come oldest first"
has "2: 0 0 0 b1 p1 r0 f1" "the press is a report of its own, where it happened"
has "3: 0 7 0 b1 p0 r0 f1" "movement with the button held"
has "4: 6 -2 0 b1 p0 r0 f1" "and more"
has "5: 0 0 0 b0 p0 r1 f1" "the release in its place"
has "6: -3 -3 0 b0 p0 r0 f1" "movement after it"
has "7: 0 0 1 b0 p0 r0 f1" "the wheel"
has "end 0 b0" "then none"
run "D:\nmpath -s\n\p\p$STEPS\px" 1000
has "sum 7: 8 2 1 b0 p1 r1 f1" "sys_mouse: the same reports as one sum, the click in both pressed and released"

# more reports than the queue holds: 70, with a click in the part that is added together
MANY=
i=0; while [ $i -lt 66 ]; do MANY="$MANY\\<m:2,1>"; i=$((i + 1)); done
run "D:\nmpath -c\n\p\p$MANY\<m:+m>\<m:-m>\<m:2,1>\<m:2,1>\px\pinfo hw\n" 1300
has "count 64: 136 68 p4 r4 last f3" "a full queue: 64 entries, all the movement, the click, the last marked"
has "70 reports, 0 resyncs, 6 overruns" "six reports were added into the newest entry"

# ---- a damaged byte ----
# the mouse's 18th byte is the second of its first report (17 go by in starting it)
run "D:\nmpath\n\p\p\<m:5,5>\p\<m:9,9>\px\pinfo hw\n" 1100 --mouse-bad-parity 18
has "1: 9 9 0 b0 p0 r0 f1" "the report with the damaged byte is dropped whole and the next is right"
has "end 0 b0" "and it is the only one"
has "PS/2      1 errors" "the damaged byte was counted"
has "1 reports, 1 resyncs, 0 overruns" "and the count of bytes put right once"
hasnot "Exception" "no fault in any of it"

echo
[ $fails = 0 ] && echo "ALL TESTS PASSED" || echo "$fails FAILED"
exit $((fails != 0))
