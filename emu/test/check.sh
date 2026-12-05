#!/bin/sh
# Run the test ROM headless and verify the results it left in RAM.
# usage: check.sh <emulator> <builddir>
set -u
EMU=$1
B=$2
ROM=$B/test.bin
SD=$B/sd.img
RES=0x800
RESLEN=96
HW_H=$(dirname "$0")/../../generated/hw.h

rm -f "$B/serial.txt" "$B/stdout.txt" "$B/stderr.txt" "$B/edges.txt" "$B/audio.wav"
# "ABCDEF" is fed into the DUART's channel A after frame 1, while the ROM
# has the receiver enabled but the interrupt masked: A B C fill the FIFO,
# D and E are lost (overrun), F waits in the shift register.
"$EMU" --rom "$ROM" --sd "$SD" --headless --fast --no-stdin --frames 120 \
    --serial-type ABCDEF --serial-type-delay 1 \
    --serial-log "$B/serial.txt" --dump-mem $RES $RESLEN --dump-regs-on-exit --sd-trace \
    --audio-edge-log "$B/edges.txt" --audio-wav "$B/audio.wav" \
    > "$B/stdout.txt" 2> "$B/stderr.txt"
status=$?

fail=0
pass() { echo "PASS: $1"; }
failf() { echo "FAIL: $1"; fail=1; }
check() { # check <description> <condition...>
    desc=$1; shift
    if "$@"; then pass "$desc"; else failf "$desc"; fi
}

check "emulator exit status 0 (got $status)" [ "$status" -eq 0 ]

# Concatenate the dumped bytes (lines "000800: xx xx ...  |....|") into one hex string.
HEX=$(sed -n 's/^00[0-9A-F]*: \(.*\)  |.*$/\1/p' "$B/stderr.txt" | tr -d ' \n')
# byte offsets are relative to RES
field() { # field <offset> <nbytes> -> hex string
    echo "$HEX" | cut -c $(( $1 * 2 + 1 ))-$(( ($1 + $2) * 2 ))
}
hexval() { printf '%d' "0x$1"; }
# Spec constants from the generated header, as upper-case hex without 0x.
hwconst() { sed -n "s/^#define $1 0x\([0-9A-Fa-f]*\).*/\1/p" "$HW_H" | tr 'a-f' 'A-F'; }
hwdec() { sed -n "s/^#define $1 \([0-9][0-9]*\).*/\1/p" "$HW_H"; }

RAMOK=$(field 0 2);    BERRCNT=$(field 2 2);  BERRADR=$(field 4 4);  VBLANKS=$(field 8 4)
SDFLAGS=$(field 12 2); MARKER=$(field 14 2);  BERRINFO=$(field 16 2); ID=$(field 18 2)
UNEXP=$(field 20 2);   INTSTAT=$(field 22 2); SDR1=$(field 24 4);    OCR=$(field 28 4)
SDDATA=$(field 32 16)
LINES0=$(field 48 2); LINES1=$(field 50 2); LINES2=$(field 52 2)
SRA0=$(field 54 1); SRA1=$(field 55 1); SRARX=$(field 56 1); RXFIRST=$(field 57 1)
RXBUF=$(field 58 4); IRQCNT=$(field 62 2); ISRVAL=$(field 64 1); INTSTAT3=$(field 65 1)
GATED=$(field 66 2); GATEDCNT=$(field 68 2); CTCNT=$(field 70 2); CTPOLL=$(field 72 2)
ISRSTOP=$(field 74 1); ISRTC=$(field 75 1); SRAERR=$(field 76 1); MR1RD=$(field 77 1)
MR2RD=$(field 78 1); IVR=$(field 79 1); CUR=$(field 80 2); WORDRD=$(field 82 2)
LINK=$(field 84 6); LINKST=$(field 90 2); LINKST2=$(field 92 2)

echo "results: RAMOK=$RAMOK BERRCNT=$BERRCNT BERRADR=$BERRADR BERRINFO=$BERRINFO VBLANKS=$VBLANKS"
echo "         SD=$SDFLAGS R1s=$SDR1 OCR=$OCR MARKER=$MARKER ID=$ID UNEXP=$UNEXP INTSTAT=$INTSTAT"
echo "         block0=$SDDATA lines/frame $LINES0 $LINES1 $LINES2"
echo "duart:   IVR=$IVR MR1=$MR1RD MR2=$MR2RD SRA0=$SRA0 SRA1=$SRA1 WORDRD=$WORDRD SRARX=$SRARX first=$RXFIRST"
echo "         isr-buf=$RXBUF irqs=$IRQCNT ISR=$ISRVAL INTSTAT.lo=$INTSTAT3 gated=$GATED/$GATEDCNT SRAERR=$SRAERR"
echo "         counter: polls=$CTPOLL ISR tc/stop=$ISRTC/$ISRSTOP CUR:CLR=$CUR  timer irqs=$CTCNT"
echo "link:    answer=$LINK INTSTAT waiting/after=$LINKST/$LINKST2"
echo "serial:  $(tr '\n' ' ' < "$B/serial.txt" 2>/dev/null)"
grep 'duart: channel A enabled' "$B/stderr.txt" | sed 's/^/note:    /'

check "result block dumped" [ "${#HEX}" -eq $(( RESLEN * 2 )) ]
check "test ROM ran to completion (marker BEEF)" [ "$MARKER" = "BEEF" ]
check "no unexpected exception" [ "$UNEXP" = "0000" ]
check "RAM pattern" [ "$RAMOK" = "0001" ]
check "ID register reads IO_ID_RESET ($(hwconst IO_ID_RESET))" [ "$ID" = "$(hwconst IO_ID_RESET)" ]
check "serial output is exactly HELLO" [ "$(cat "$B/serial.txt")" = "HELLO" ]
check "stdout carries the same bytes" cmp -s "$B/serial.txt" "$B/stdout.txt"
check "exactly one bus error" [ "$BERRCNT" = "0001" ]
check "fault address 00400000 in the frame" [ "$BERRADR" = "00400000" ]
check "access info: read, FC=5 (got $BERRINFO)" [ $(( $(hexval "$BERRINFO") & 0x17 )) -eq $(( 0x15 )) ]
check "bus error logged on stderr" grep -q "bus error: read 400000" "$B/stderr.txt"
check "VBLANK interrupts counted (>= 50)" [ "$(hexval "$VBLANKS")" -ge 50 ]
check "VBLANK interrupts counted (<= 120)" [ "$(hexval "$VBLANKS")" -le 120 ]
check "INTSTAT in handler: VBLANK flag + VSYNCPIN, no DEPIN" \
    [ $(( $(hexval "$INTSTAT") & 0x6001 )) -eq $(( 0x2001 )) ]
# SD, native bus: CMD0 (no response), CMD8 R7, CMD55/ACMD41 until ready, CMD2, CMD3, CMD7, CMD17 (1-bit)
check "SD: CMD0/CMD8/ACMD41/CMD2+3/CMD7/CMD17 data all OK (flags $SDFLAGS)" [ "$SDFLAGS" = "003F" ]
check "SD: R7 index, 2 ACMD41 polls, CMD7 and CMD17 R1 indexes (got $SDR1)" [ "$SDR1" = "08020711" ]
check "SD: OCR ready with CCS" [ "$(echo "$OCR" | cut -c1-2)" = "C0" ]
check "SD: block 0 contents" [ "$SDDATA" = "$(printf 'M68K-SD-TEST-BLO' | od -An -tx1 | tr -d ' \n' | tr 'a-f' 'A-F')" ]
check "SD trace lists the 10 commands and the block read" [ "$(grep -c 'm68k-emu: sd: ' "$B/stderr.txt")" -eq 11 ]
# The link to the RP2354B: LINK_CMD_STATUS written to LINKDATA, the answer read back from it
check "link: STATUS answered A0 08 01, parity bit beside each byte (got $LINK)" [ "$LINK" = "01A000080001" ]
check "link: INTSTAT.LINKRDY set while a byte waits ($LINKST)" [ $(( $(hexval "$LINKST") & 4 )) -eq 4 ]
check "link: INTSTAT.LINKRDY clear once all three are read ($LINKST2)" [ $(( $(hexval "$LINKST2") & 4 )) -eq 0 ]
# host-side unit test of the card model (CRC7/CRC16, 1- and 4-bit reads and writes, errors)
"$B/sdtest" > "$B/sdtest.txt" 2>&1; sdstatus=$?
cat "$B/sdtest.txt"
if [ $sdstatus -ne 0 ] || grep -q '^FAIL' "$B/sdtest.txt"; then fail=1; fi

# the RP2354B model (keyboard and mouse messages on the link), one run for each set of options
for mode in main early held parity nokbd off; do
    "$B/rptest" $mode > "$B/rptest.txt" 2>&1; rpstatus=$?
    cat "$B/rptest.txt"
    if [ $rpstatus -ne 0 ] || grep -q '^FAIL' "$B/rptest.txt"; then fail=1; fi
done
check "lines per frame: 262" [ "$(hexval "$LINES0")" -eq 262 ]
check "lines per frame: 262 again" [ "$(hexval "$LINES1")" -eq 262 ]
check "lines per frame: 262 a third time" [ "$(hexval "$LINES2")" -eq 262 ]
# Total cycles must be exactly 120 frames of 262 lines of 912 CPU clocks (228 slots).
LINE=912                                 # CPU clocks in a line
CYCLES=$(sed -n 's/^m68k-emu: 120 frames, \([0-9]*\) cycles.*/\1/p' "$B/stderr.txt")
check "cycle count is 120 whole frames ($CYCLES)" [ "$CYCLES" -eq $(( 120 * LINE * 262 )) ]

# DUART
check "DUART: IVR reads 0F after reset" [ "$IVR" = "0F" ]
check "DUART: MR1A/MR2A read back after reset-MR-pointer" \
    [ "$MR1RD" = "$(hwconst SERIAL_MR1_VALUE)" ] && [ "$MR2RD" = "$(hwconst SERIAL_MR2_VALUE)" ]
check "DUART: SRA = TXRDY+TXEMT (0C) right after enable" [ "$SRA0" = "0C" ]
check "DUART: SRA = 00 with a byte shifting and one in the holding register" [ "$SRA1" = "00" ]
check "DUART: word read of SRA gives FF in the upper byte (got $WORDRD)" [ "$WORDRD" = "FF0C" ]
check "DUART: word access warned once on stderr" [ "$(grep -c 'word read of F20002' "$B/stderr.txt")" -eq 1 ]
check "DUART: 6 bytes unread -> SRA RXRDY+FFULL+OE with the transmitter idle (1F)" [ "$SRARX" = "1F" ]
check "DUART: first byte popped is A" [ "$RXFIRST" = "41" ]
check "DUART: IRQ pin visible in INTSTAT.DUARTIRQ while INTEN.DUART is clear" \
    [ $(( $(hexval "$GATED") & 0x8 )) -ne 0 ]
check "DUART: no interrupt taken while gated" [ "$GATEDCNT" = "0000" ]
check "DUART: exactly one level-3 interrupt once INTEN.DUART is set" [ "$IRQCNT" = "0001" ]
check "DUART: ISR in the handler shows RXRDYA" [ $(( $(hexval "$ISRVAL") & 0x2 )) -ne 0 ]
check "DUART: INTSTAT in the handler shows DUARTIRQ" [ $(( $(hexval "$INTSTAT3") & 0x8 )) -ne 0 ]
check "DUART: handler drained B C F (shift register refilled the FIFO)" [ "$RXBUF" = "42434600" ]
check "DUART: reset-error-status clears OE (SRA 0C)" [ "$SRAERR" = "0C" ]
check "DUART: counter mode reached terminal count (ISR.CTR after $(hexval "$CTPOLL") polls)" \
    [ $(( $(hexval "$ISRTC") & 0x8 )) -ne 0 ] && [ "$(hexval "$CTPOLL")" -gt 10 ] && [ "$(hexval "$CTPOLL")" -lt 32767 ]
check "DUART: STOP_CTR clears ISR.CTR (ISR $ISRSTOP)" [ $(( $(hexval "$ISRSTOP") & 0x8 )) -eq 0 ]
check "DUART: stopped counter rolled past 0 (CUR = FF)" [ "$(echo "$CUR" | cut -c1-2)" = "FF" ]
check "DUART: timer mode interrupts during ~2.5 frames (40..100, got $(hexval "$CTCNT"))" \
    [ "$(hexval "$CTCNT")" -ge 40 ] && [ "$(hexval "$CTCNT")" -le 100 ]
check "summary counts 2 overruns and nothing lost" grep -q "6 in (2 overruns, 0 lost)" "$B/stderr.txt"

# Audio: the ROM writes 0xB1 to AUDIO.  Every audio period (57 slots = 456 fast clocks, four
# to a line) then has one pulse of 0xB2 = 178 fast clocks, so the edge log, whose times are
# in fast clocks, alternates gaps of exactly 178 (pin high) and 278 (pin low), two edges a
# period.  The ROM makes the write eight times running, which takes longer than the 25 slots
# between two counts, so at least one write has to wait for a count to end.
PERIOD=$(( $(hwdec AUDIO_PWM_PERIOD_SLOTS) * 8 )); HIGH=$(( 0xB1 + 1 ))
NEDGES=$(wc -l < "$B/edges.txt")
# (before the ROM's write the register holds its reset value, 0: pulses of one fast clock)
BADGAP=$(awk -v h=$HIGH -v p=$PERIOD 'NR > 1 { d = $1 - prev; if (d != (pl == 1 ? h : p - h) && d != (pl == 1 ? 1 : p - 1)) n++ } { prev = $1; pl = $2 } END { print n + 0 }' "$B/edges.txt")
RESETP=$(awk 'NR > 1 && pl == 1 && $1 - prev == 1 { n++ } { prev = $1; pl = $2 } END { print n + 0 }' "$B/edges.txt")
FIRSTLVL=$(awk 'NR == 1 { print $2 }' "$B/edges.txt")
ALTERN=$(awk 'NR > 1 && $2 == prev { bad++ } { prev = $2 } END { print bad + 0 }' "$B/edges.txt")
LINES_TOTAL=$(( 120 * 262 ))
PERIODS=$(hwdec AUDIO_PWM_PERIODS)
AUDW=$(sed -n 's/^m68k-emu: audio: \([0-9]*\) writes, \([0-9]*\) waited.*(\([0-9]*\) clocks.*/\1 \2 \3/p' "$B/stderr.txt")
check "audio: edge log written ($NEDGES edges)" [ "$NEDGES" -gt 100000 ]
check "audio: first edge is a rising one" [ "$FIRSTLVL" = "1" ]
check "audio: edges alternate level" [ "$ALTERN" = "0" ]
check "audio: $(( PERIODS * 2 )) edges per line ($NEDGES for $LINES_TOTAL lines)" \
    [ "$NEDGES" -ge $(( LINES_TOTAL * PERIODS * 2 - 16 )) ] && [ "$NEDGES" -le $(( LINES_TOTAL * PERIODS * 2 )) ]
check "audio: every pulse after the write is $HIGH fast clocks in a period of $PERIOD (wrong gaps: $BADGAP; $RESETP pulses before the write)" \
    [ "$BADGAP" = "0" ] && [ "$RESETP" -lt 200 ]
set -- $AUDW
check "audio: 8 writes, of which some waited for a count to end ($AUDW)" \
    [ "${1:-0}" -eq 8 ] && [ "${2:-0}" -ge 1 ] && [ "${2:-0}" -le 7 ] && [ "${3:-0}" -ge 1 ] && [ "${3:-0}" -le $(( 128 * 7 )) ]
# WAV: RIFF header, sizes consistent with the file, 48000 samples per second of CPU clocks, non-silent
WAVLEN=$(wc -c < "$B/audio.wav")
RIFF=$(head -c 4 "$B/audio.wav"); WAVE=$(dd if="$B/audio.wav" bs=1 skip=8 count=4 2>/dev/null)
le32() { od -An -tu4 -j "$1" -N 4 "$B/audio.wav" | tr -d ' '; }
RIFFSZ=$(le32 4); RATE=$(le32 24); DATASZ=$(le32 40)
check "WAV: RIFF/WAVE header" [ "$RIFF" = "RIFF" ] && [ "$WAVE" = "WAVE" ]
check "WAV: 48000 Hz" [ "$RATE" = "48000" ]
check "WAV: sizes match the file ($WAVLEN bytes)" [ "$RIFFSZ" -eq $(( WAVLEN - 8 )) ] && [ "$DATASZ" -eq $(( WAVLEN - 44 )) ]
CPUHZ=$(sed -n 's/^#define CPU_CLOCK_HZ \([0-9]*\)UL.*/\1/p' ../../generated/hw.h)
check "WAV: 48000 samples per $CPUHZ clocks ($(( DATASZ / 2 )) samples for $CYCLES cycles)" \
    [ $(( DATASZ / 2 )) -ge $(( CYCLES * 48000 / CPUHZ - 1 )) ] && [ $(( DATASZ / 2 )) -le $(( CYCLES * 48000 / CPUHZ + 1 )) ]
check "WAV: not silent" [ "$(od -An -tx1 -j 44 "$B/audio.wav" | tr -d ' \n' | tr -d 0 | head -c 1 | wc -c)" -eq 1 ]

if [ $fail -eq 0 ]; then
    echo "ALL TESTS PASSED"
else
    echo "---- stderr ----"; cat "$B/stderr.txt"
    exit 1
fi
