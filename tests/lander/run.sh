#!/bin/sh
# run.sh  -- the lander game in the emulator, from C:. The console's text after each run is
# in build/screen.txt; the game prints one line as it leaves:
#     lander: the Moon, 2 landings, 0 crashes, 1130 points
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

# run KEYS FRAMES [emulator options]
run() {
    keys=$1; frames=$2; shift 2
    "$EMU" --rom $FLASH --headless --fast --no-audio --no-stdin --exit-on-berr \
        --frames $frames --type-delay 350 --type "$keys" --text-dump build/screen.txt "$@" > build/last.log 2>&1 \
        || { cat build/last.log; fail "emulator run"; }
}
line() { sed 's/^ *//; s/ *$//' build/screen.txt | grep '^lander: ' | tail -1; }
has() { if sed 's/^ *//' build/screen.txt | grep -qF -- "$1"; then pass "$2"; else cat build/screen.txt; fail "$2"; fi; }

gcc -std=gnu11 -O1 -Wall -Wextra -Werror -DHOST -I$TOP/sdk/examples -I$TOP/generated -o build/check check.c $TOP/sdk/examples/lander_core.c \
    > build/build.log 2>&1 && pass "check builds" || { cat build/build.log; fail "check builds"; }

# pauses: \p is half a second
p10='\p\p\p\p\p\p\p\p\p\p'; p60="$p10$p10$p10$p10$p10$p10"

# flown NAME WORLD SITE: the line the game left says so many landings and no crash, and the
# score is the one the same flights make on the PC
flown() {
    got=$(line)
    n=$(echo "$got" | sed -n "s/^lander: $1, \([0-9]*\) landings*, 0 crash.*/\1/p")
    score=$(echo "$got" | sed -n 's/.* \([0-9]*\) points$/\1/p')
    if [ -z "$n" ] || [ "$n" -lt 1 ]; then cat build/screen.txt; fail "$4: it landed at least once without a crash (\"$got\")"; return; fi
    pass "$4: $n landings and no crash"
    want=$(build/check $2 $3 $n)
    if [ "$score" = "$want" ]; then pass "$4: the score, $score, is the one the same flights make on the PC"
    else fail "$4: the score is $score and the PC's flights make $want"; fi
}

# ---- it flies itself: the Moon, with sound; a key ends it ----
run 'lander -a\n'"$p60$p60$p10"'x\pecho left\n' 5000
flown "the Moon" 0 1 "lander -a"
has "left" "a key ends it"

# ---- Mars from site 3, and Titan, without sound ----
run 'lander -m -a -q 3\n'"$p60$p60"'\e' 4600
flown "Mars" 1 3 "lander -m -a -q 3"
run 'lander -t -q -a\n'"$p60$p60$p60"'\e' 6400
flown "Titan" 2 1 "lander -t -q -a"

# ---- nothing pressed: three crashes and the game is over; Esc leaves ----
run 'lander\n'"$p60$p60$p10"'\e\pecho left\n' 5000
[ "$(line)" = "lander: the Moon, 0 landings, 3 crashes, 0 points" ] && pass "left alone it crashes three times and the game ends" \
    || { cat build/screen.txt; fail "left alone it crashes three times and the game ends (\"$(line)\")"; }
has "left" "Esc leaves the table of scores"

# ---- the engine: held on, the lander has not come down in the time three crashes take ----
run 'lander -q\n\p\p\p\p\<+space>'"$p60$p10"'\<-space>\e' 3000
[ "$(line)" = "lander: the Moon, 0 landings, 0 crashes, 0 points" ] && pass "Space held: the engine keeps it up" \
    || { cat build/screen.txt; fail "Space held: the engine keeps it up (\"$(line)\")"; }
run 'lander -q\n'"$p60$p10"'\e' 3000 --joy fire
[ "$(line)" = "lander: the Moon, 0 landings, 0 crashes, 0 points" ] && pass "the joystick's button held: the same" \
    || { cat build/screen.txt; fail "the joystick's button held: the same (\"$(line)\")"; }
run 'lander -q\n'"$p60$p10"'\e' 3000
[ "$(line)" = "lander: the Moon, 0 landings, 2 crashes, 0 points" ] && pass "and with nothing held it has crashed twice by then" \
    || { cat build/screen.txt; fail "and with nothing held it has crashed twice by then (\"$(line)\")"; }

# ---- pause, the site again, and leaving in the middle ----
run 'lander -q 7\n\p\p\p\p\p\pp'"$p60$p10"'p\pr\p\e' 3600
[ "$(line)" = "lander: the Moon, 0 landings, 0 crashes, 0 points" ] && pass "P stops the flight for as long as it likes, and R starts the site again" \
    || { cat build/screen.txt; fail "P stops the flight, R starts the site again (\"$(line)\")"; }

# ---- the command line ----
run 'lander -x\n\p' 600
has "usage: lander [-m | -t] [-a] [-q] [SITE]" "an option it does not know"
run 'lander 0\n\p' 600
has "usage: lander" "site 0"

echo
[ $fails = 0 ] && echo "ALL TESTS PASSED" || echo "$fails FAILED"
exit $((fails != 0))
