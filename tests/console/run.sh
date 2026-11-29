#!/bin/sh
# run.sh  -- the console and the monitor through the BIOS in the emulator: the two video
# modes (`mode`), the margins (`margin`), a program that needs the other mode, `help`, `info`,
# the pause in a long listing, and what the BIOS tells programs (hello prints sys_video_info, video_safe_pixels and sys_con_info). The screen is
# read with --text-dump. Prints PASS:/FAIL: lines and ALL TESTS PASSED; exit 1 on any failure.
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

# run KEYS [FRAMES]: type them at the monitor (\p waits half a second); the screen goes to $B/screen.txt
run() {
    "$EMU" --rom $FLASH --headless --fast --no-audio --no-stdin --exit-on-berr \
        --frames ${2:-700} --type-delay 350 --type "$1" --text-dump $B/screen.txt > $B/last.log 2>&1 \
        || { cat $B/last.log; fail "emulator run"; }
}
# has TEXT NAME: some line of the screen is exactly TEXT, leading spaces aside
has() { if sed 's/^ *//' $B/screen.txt | grep -qxF -- "$1"; then pass "$2"; else cat $B/screen.txt; fail "$2"; fi; }
# begins TEXT NAME: some line begins with TEXT
begins() { if sed 's/^ *//' $B/screen.txt | grep -qF -- "$1" && sed 's/^ *//' $B/screen.txt | grep -q "^$1"; then pass "$2"; else cat $B/screen.txt; fail "$2"; fi; }

D8=0123456789
L70=$D8$D8$D8$D8$D8$D8$D8

run "echo $L70\nmode\n"
has "mode 320 color: text 53x24" "starts 320 wide in colour, 53 x 24"
has "01234567890123456789012345678901234567890123456789012" "a 70-character line wraps at 53"
has "34567890123456789" "and goes on in the next row"

run "mode 640\necho $L70\nhello\n\p\p \p"
has "mode 640 mono: text 80x24" "mode 640: monochrome, 80 x 24"
has "$L70" "the 70-character line is on one row"
has "video 640x240 4bpp stride 320" "sys_video_info reports 640 wide, 4 bits"
begins "console 80x24 cursor 0," "sys_con_info reports 80 x 24"
has "shown 640x240 at 0,0" "video_safe_pixels: the whole screen in 640 pixels"

run "mode 640\nmargin 18 10 0 0\nhello\n\p\p \p"
has "margin 18 10 0 0: shows 302x230, text 75x23" "a margin in the 640 mode: 75 x 23"
has "shown 604x230 at 36,10" "the rectangle in pixels of the mode"

run "margin 19 7 0 0\nmargin\nmode 640\nmode 320\n"
has "margin 19 7 0 0: shows 301x233, text 50x23" "odd margins are taken, 50 x 23"
has "mode 640 mono: text 75x23" "and kept across a change of mode"
has "mode 320 color: text 50x23" "and back"

run "margin 60 0 60 0\nmargin 0 0 0 50\nmode 512\nmode 640 color\n"
has "margin: that leaves less than 242x200" "a margin that leaves too little is refused"
has "usage: mode [320|640] [mono|color]" "mode with a wrong word"
has "mode 640 color: text 80x24" "640 with the burst left on, when asked"

# a program that needs the 320 mode, started from the 640 console: it sets the mode, and
# the console is 80 wide again when it ends, with what was on it
run "mode 640\necho $L70\nedit C:README.TXT\n\p\p\p\p\^q\p\pmode\n" 900
has "$L70" "after the editor the 640 console has its text back"
has "mode 640 mono: text 80x24" "and its mode"

# help in groups, help for a group and for a command; nothing over 50 columns, so that it
# reads the same with a margin set
narrow() { if sed 's/^ *//' $B/screen.txt | awk 'length($0) > 50 { bad = 1 } END { exit bad }'; then pass "$1"; else cat $B/screen.txt; fail "$1"; fi; }
run "help\n"
has "Files     dir cd copy del ren mkdir rmdir cat format" "help: the groups"
has "help WORD says more about a command or a group." "help: how to ask for more"
run "margin 18 10 0 0\nhelp\n"
has "Files     dir cd copy del ren mkdir rmdir cat" "help wraps a group at the console's width"
narrow "help fits 50 columns when the console is 50 wide"
run "help files\nhelp screen\nhelp programs\n"
has "copy FROM TO         copy files; * and ? allowed" "help files: a line a command"
has "NAME [ARGS]          run NAME.ELF or NAME.CMD" "help programs: how a program is run"
narrow "the groups fit 50 columns"
run "help machine\nhelp debug\nhelp tests\n"
has "Numbers are hexadecimal." "help debug says its numbers are hexadecimal"
narrow "the other groups fit 50 columns"
run "help copy\nhelp LS\nhelp d:\nhelp nosuch\n"
has "Also: cp" "help copy: the command explained"
has "dir [PATH|PATTERN]   list files" "help for another name of a command (LS) finds the command"
has "C:  D:               change drive" "help d:"
has "help: no command or group called 'nosuch'" "help for a word that is neither"
narrow "help for a command fits 50 columns"

# info: a label and a value on each line; info hw for the registers
run "info\n"
has "RAM       1024K, 842K for programs" "info: memory"
begins "Drive C:  768K, " "info: drive C: and its free space"
has "Screen    320 color, 53x24" "info: the screen"
has "Margins   0 0 0 0" "info: the margins"
narrow "info fits 50 columns"
run "info hw\ninfo x\n"
has "ID        6804" "info hw: the glue's ID"
has "Audio in  128" "info hw: the audio input at rest reads 128"
has "usage: info [hw]" "info with a wrong word"

# a listing longer than the screen stops and asks; a key goes on, ESC ends it
run "md 8000 400\n\p\p"
has "-- more: a key goes on, ESC stops --" "a long listing pauses at a screenful"
run "md 8000 400\n\p\p \p\p\e\p\pticks\n"
has "C:/> ticks" "ESC at the pause ends the listing and the prompt is back"
if grep -q -- "-- more" $B/screen.txt; then cat $B/screen.txt; fail "the pause's line is gone"; else pass "the pause's line is gone"; fi

echo
[ $fails = 0 ] && echo "ALL TESTS PASSED" || echo "$fails FAILED"
exit $((fails != 0))
