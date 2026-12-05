#!/bin/sh
# run.sh  -- the keyboard and the mouse as the RP2354B delivers them, through the BIOS in the
# emulator: what `info` says of a mouse with a wheel, one without and none, of no keyboard
# and of an RP2354B with no firmware; `mousetest` follows the mouse; the queue gives a program
# (mpath.c, built here) every report in order with each button change in its place, the sum
# of them, nothing from before the program started, and the whole movement when more reports
# came than it holds; a damaged byte costs one message; keys typed while the mouse moves
# arrive whole; a held key repeats, as `keyrate` set it; Caps Lock sets the keyboard's light. The emulator's mouse
# is moved by \<m:..> steps in --type and a key is held by \<+KEY>; the screen is read with
# --text-dump.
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
# like PATTERN NAME: some line of the screen matches the extended regular expression
like() { if sed 's/^ *//' $B/screen.txt | grep -qE -- "$1"; then pass "$2"; else cat $B/screen.txt; fail "$2"; fi; }
hasnot() { if sed 's/^ *//' $B/screen.txt | grep -qF -- "$1"; then cat $B/screen.txt; fail "$2"; else pass "$2"; fi; }

# mpath.c is built here as the SDK builds its examples
XTOOLS=${XTOOLS:-$HOME/x-tools/m68k-unknown-elf/bin}
( cd $TOP/sdk && $XTOOLS/m68k-unknown-elf-gcc -m68000 -Os -Wall -Wextra -Werror -ffunction-sections -fdata-sections \
      -I../generated -I. -c -o ../tests/mouse/$B/mpath.o ../tests/mouse/mpath.c &&
  $XTOOLS/m68k-unknown-elf-gcc -m68000 -nostartfiles -T user.ld -Wl,--gc-sections -Wl,-n -Wl,--no-warn-rwx-segments -Lbuild \
      -o ../tests/mouse/$B/MPATH.ELF build/crt0.o ../tests/mouse/$B/mpath.o -Wl,--start-group -lc -lsys -Wl,--end-group -lgcc ) \
    > $B/build.log 2>&1 && pass "mpath builds against the SDK" || { cat $B/build.log; fail "mpath builds"; }
sh $TOP/fw/test/mkimage.sh $B/sd.img 64 $B/MPATH.ELF > /dev/null 2>&1 || fail "sd image (needs mkfs.vfat and mcopy)"

# ---- what the BIOS hears from the RP2354B ----
run 'info\ninfo hw\n' 600
has "Keyboard  USB" "a keyboard is found"
has "Mouse     with a wheel" "and a mouse with a wheel"
has "RP2354B   version 1" "the RP2354B's version is shown"
has "Mouse     0 reports, 0 overruns" "a mouse at rest sends nothing"
like "^Link      [0-9]+ messages, 0 dropped, 0 errors$" "no byte arrived damaged and no message was cut short"
run 'info\n' 600 --mouse plain
has "Mouse     no wheel" "a mouse without a wheel"
run 'info\n' 600 --mouse none
has "Mouse     none" "no mouse"
has "Keyboard  USB" "and the keyboard is not disturbed"
# nothing can be typed in these two, so the screen is read as the BIOS leaves it
run '' 400 --keyboard none
has "C:/>" "no keyboard: the prompt comes, after the wait for one"
run '' 400 --rp off
has "C:/>" "an RP2354B with no firmware: the machine starts all the same"
hasnot "Exception" "and nothing faults"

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
has "Mouse     2 reports, 0 overruns" "and the reports sent meanwhile were counted"
like "^Link      [0-9]+ messages, 0 dropped, 0 errors$" "with no damaged byte"

# ---- the keyboard: the BIOS repeats a held key, and keeps Caps Lock and its light ----
# held for a second: the key itself, the first repeat after half a second, then twenty a second
run 'echo \<+z>\p\p\<-z>\n' 600
like "^zzzzzzzzzz+$" "a key held for a second repeats"
hasnot "zzzzzzzzzzzzzzzz" "at about twenty a second after half a second"
run 'echo a\<caps>b\<+shift>c\<-shift>\<caps>d\n' 600 --io-trace
has "aBcd" "Caps Lock is kept by the BIOS, and Shift undoes it"
if grep -q "keyboard lights: .*caps" $B/last.log; then pass "the Caps Lock light is sent to the keyboard"; else tail -5 $B/last.log; fail "the Caps Lock light"; fi

# ---- keyrate: the two times of the repeat, set by a program and kept after it has ended ----
# (the pauses let the program end before the key goes down: a key waits in the RP2354B while
# the 68000 is busy, and would be held for less than the second)
run 'keyrate\nkeyrate 250 30\n\p\pecho \<+z>\p\p\<-z>\n' 900
has "Keys repeat after 0.50 s, then 20 times a second." "keyrate shows the setting the machine starts with"
has "Keys repeat after 0.25 s, then 30 times a second." "and sets another"
like "^z{22,26}$" "which the monitor's next line has: a quarter of a second, then thirty a second"
run 'keyrate off\n\p\pecho \<+q>\p\p\<-q>\n\pkeyrate default\nkeyrate 1000 7\nkeyrate 4250 1\n' 1200
has "Keys do not repeat." "keyrate off"
has "q" "and a held key is one key"
has "Keys repeat after 0.50 s, then 20 times a second." "keyrate default puts the first setting back"
has "Keys repeat after 1.00 s, then 6.7 times a second." "a rate that is not a whole number of frames is shown as it will be"
has "Keys repeat after 4.25 s, then once a second." "the slowest setting"
run 'keyrate 5 20\nkeyrate 500 99\nkeyrate fast\nkeyrate\n' 900
has "keyrate: the delay is 17 to 4250" "a delay out of range is refused"
has "keyrate: the rate is 1 to 60" "and a rate"
like "^usage: keyrate" "and words it does not know"
has "Keys repeat after 0.50 s, then 20 times a second." "with the setting left as it was"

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
has "Mouse     70 reports, 6 overruns" "six reports were added into the newest entry"

# ---- a damaged byte ----
# --link-bad-parity counts every byte the RP2354B sends. Before the first mouse message go
# two STATUS messages (it sends one as it finds the keyboard and one as it finds the mouse,
# both during the POST, so the BIOS has its answer before it would ask: 6 bytes) and the
# keys of "D:" Enter "mpath" Enter (two shifted characters at four KEY messages each and
# seven plain ones at two: 44 bytes), so byte 52 is the second byte of the mouse's first
# message.
run "D:\nmpath\n\p\p\<m:5,5>\p\<m:9,9>\px\pinfo hw\n" 1100 --link-bad-parity 52
has "1: 9 9 0 b0 p0 r0 f1" "the message with the damaged byte is dropped whole and the next is right"
has "end 0 b0" "and it is the only one"
like "^Link      [0-9]+ messages, 1 dropped, 1 errors$" "the damaged byte and the message it cost were counted"
has "Mouse     1 reports, 0 overruns" "and one report reached the queue"
hasnot "Exception" "no fault in any of it"

echo
[ $fails = 0 ] && echo "ALL TESTS PASSED" || echo "$fails FAILED"
exit $((fails != 0))
