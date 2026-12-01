#!/bin/sh
# run.sh  -- the paint program in the emulator. Each run starts `paint`, draws with typed
# keys, mouse steps (\<m:..> in --type) or a held joystick, saves to the card and leaves;
# the saved file is then compared with the same picture drawn on the PC by check.c, whose
# cases hold the numbers that go with the steps here. A key and a mouse step that arrive in
# the same frame may be taken in either order (paint.c says why), so a pause (\p) stands
# between them wherever the order matters.
# Prints PASS:/FAIL: lines and ALL TESTS PASSED; exit 1 on any failure.
cd "$(dirname "$0")"
TOP=../..
EMU=$TOP/emu/build/m68k-emu
FLASH=$TOP/fw/build/flash.img
fails=0
pass() { echo "PASS: $1"; }
fail() { echo "FAIL: $1"; fails=$((fails + 1)); }
mkdir -p build
[ -x $EMU ] && [ -f $FLASH ] || { echo "run.sh: build the emulator and 'make flash' first" >&2; exit 1; }

# run KEYS FRAMES [emulator options]: type them at the monitor; the console's text goes to build/screen.txt
run() {
    keys=$1; frames=$2; shift 2
    "$EMU" --rom $FLASH --sd build/sd.img --headless --fast --no-audio --no-stdin --exit-on-berr \
        --frames $frames --type-delay 350 --type "$keys" --text-dump build/screen.txt "$@" > build/last.log 2>&1 \
        || { cat build/last.log; fail "emulator run"; }
}
has() { if sed 's/^ *//' build/screen.txt | grep -qF -- "$1"; then pass "$2"; else cat build/screen.txt; fail "$2"; fi; }
hasnot() { if sed 's/^ *//' build/screen.txt | grep -qF -- "$1"; then cat build/screen.txt; fail "$2"; else pass "$2"; fi; }
# same CASE FILE NAME: the file on the card is the picture check.c draws for the case
# (mcopy -n writes over the copy an earlier run left)
same() {
    mcopy -n -i build/sd.img "::$2" build/got.bmp > /dev/null 2>&1 || { fail "$3 (no file $2 on the card)"; return; }
    if build/check "$1" build/got.bmp > build/check.log 2>&1; then pass "$3"; else cat build/check.log; fail "$3"; fi
}

GFX="gfx_core.c gfx_shape.c gfx_blit.c gfx_text.c gfx_color.c gfx_bmp.c bmp.c"
( cd $TOP/sdk && gcc -std=gnu11 -O1 -Wall -Wextra -Werror -DHOST -I. -I../generated -o ../tests/paint/build/check ../tests/paint/check.c $GFX -lm ) \
    > build/build.log 2>&1 && pass "check builds" || { cat build/build.log; fail "check builds"; }
sh $TOP/fw/test/mkimage.sh build/sd.img 64 run.sh > /dev/null 2>&1 || fail "sd image (needs mkfs.vfat and mcopy)"

W='\p\p\p\p'            # for the program to load and its first message to be read
S='\p\p\p\p\p\p'        # for a file to be written

# ---- every tool, with the mouse ----
K="paint\n$W"
K="$K"'\<m:-100,-60>\<m:+l>\<m:40,30>\<m:40,-30>\<m:-l>\p'                # the brush
K="$K"'l]]====\p\<m:20,20>\<m:+l>\<m:60,40>\<m:-l>\p'                       # a line, in a hue made brightest
K="$K"'rr]\p\<m:-150,60>\<m:+l>\<m:50,40>\<m:-l>\p'                         # r twice: a filled rectangle
K="$K"'e4[[[\p\<m:130,-40>\<m:+l>\<m:40,25>\<m:-l>\p'                       # an ellipse, brush 8
K="$K"'f]]]]]\p\<m:-40,-25>\<m:+l>\<m:-l>\p'                                # fill it
K="$K"'t1[\p\<m:-230,-150>\<m:+l>\<m:-l>\pGriffin Jx\br.\n\p'              # text, with a letter taken back
K="$K"'b3\p\<m:0,170>\<m:+r>\<m:100,0>\<m:100,0>\<m:80,0>\<m:-r>\p'         # the right button rubs out
K="$K"'p\p\<m:-100,10>\<m:-100,0>\<m:+l>\<m:-l>\p'                          # pick the rectangle's color
K="$K"'\<m:0,-90>\<m:0,-90>\<m:+l>\<m:100,0>\<m:-l>\p'                      # and draw with it: the brush is back
K="$K"'l\p\<m:+l>\<m:50,50>\<m:-l>\p\^z\p\^z\p\^z\p'                        # a line, undone, put back, undone
K="$K"'\<m:+l>\<m:30,30>\p\e\p\<m:-l>\p'                                    # a line given up with Esc
K="$K"'\^sd:one\n'"$S"'\^q\pecho left\n'
run "$K" 3200
same tools ONE.BMP "every tool with the mouse, saved, is the expected picture"
has "left" "Ctrl+Q leaves a saved picture without a question"
hasnot "Exception" "no fault"

# ---- the keyboard alone, on the file just saved ----
K="paint d:one\n$W"' \p\e\pn\p\<S-right>\<S-down> \p\^s\b\b\b\b\b\b\bTWO\n'"$S"'\e\pecho left\n'
run "$K" 2200 --mouse none
same two TWO.BMP "a file opened by name, two dots from Space and the arrow keys, saved under another name"
same tools ONE.BMP "the first file is as it was"
has "left" "Esc: no to the question stays, and after saving Esc leaves"

# ---- leaving without saving ----
run "paint\n$W"' \p\e\pn\pecho stay\n\p\^q\py\pecho gone\n' 1500
hasnot "stay" "answering no keeps the program"
has "gone" "answering yes leaves"

# ---- the joystick ----
run "paint\n$W$W$W"'\^sd:joy\n'"$S"'\^q\pecho left\n' 2200 --joy right,fire
same joy JOY.BMP "the joystick held right with the button down draws to the edge"
has "left" "and the keys still work"

# ---- 640 wide ----
K="paint -w\n$W"'\<m:-50,-40>\<m:+l>\<m:30,0>\<m:-l>\p[[[[rr\p\<m:0,20>\<m:+l>\<m:40,30>\<m:-l>\p'
K="$K"'t1\p\<m:-100,60>\<m:+l>\<m:-l>\p640 wide\n\p\^sd:wide\n'"$S"'\^q\pecho left\n'
run "$K" 2200
same wide WIDE.BMP "paint -w: a brush stroke, a gray rectangle and text in the 640-wide mode"
has "left" "and it leaves"

# ---- margins: the pointer keeps inside, the picture is the whole page, the panel is not in the file ----
K='margin 16 10 24 12\n'"paint\n$W"'\<m:-100,-100>\<m:-100,-100>\<m:+l>\<m:100,100>\<m:100,100>\<m:100,100>\<m:-l>\p'
K="$K"'f]\p\<m:-100,0>\<m:+l>\<m:-l>\p\p\t\p\^sd:marg\n'"$S"'\^q\pecho left\n'
run "$K" 2200
same marg MARG.BMP "with margins the stroke stops at them, a fill goes to the page's edge, and the open panel is not saved"

# ---- a name that is not on the card yet ----
run "paint d:fresh\n$W"' \p\^s\n'"$S"'\^q\pecho left\n' 1800
same dot FRESH.BMP "paint NAME with no such file: a new picture saved under the name"
run 'paint -x\n\p' 600
has "usage: paint [-w] [FILE]" "an option it does not know"

echo
[ $fails = 0 ] && echo "ALL TESTS PASSED" || echo "$fails FAILED"
exit $((fails != 0))
