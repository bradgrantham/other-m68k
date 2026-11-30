# other-m68k emulator

`m68k-emu` runs the board's ROM on a Musashi 68000 core with a model of the two CPLDs and the
peripherals: 1 MB RAM, the 1 MB ROM window (two SST39SF040 flash chips, in-system
programmable) with the reset overlay, the CPLD2 registers, the soft
switches, the framebuffer in an SDL2 window (320x240 hue/saturation/luminance bytes, or 640x240 in 16 greys; see "Video" below), the 68681 DUART (channel A is the
host's stdin/stdout: the BIOS's POST and banner, then whatever a program sends to `/dev/ttya`), the PS/2 keyboard, an SDHC card on the native 4-bit SD bus (spec rev 7), the audio pulse (the AUDIO register, board revision 2)
and the NMI/reset buttons.
Addresses, bits and timing constants come from `generated/hw.h` / `generated/emu_map.h`, and the
colour of every pixel byte from `generated/palette.h`; nothing is hard-coded that the spec defines.

## Building and running

```
make -C emu            # emu/build/m68k-emu  (needs sdl2-config, host cc)
make -C emu test       # build emu/test/test.S with the m68k cross toolchain and run it headless
make -C emu clean
make emu / make run    # from the top level
```

```
m68k-emu --rom fw/build/flash.img [options]      # or --rom fw/build/rom.bin: BIOS only, C: unformatted

  --rom FILE          ROM window image (<= 1 MB, padded with 0xFF): flash.img = BIOS + C: volume    --sd FILE        SD card image, any multiple of 512 bytes (read/write)
  --rom-save FILE     write the flash contents to FILE at exit if a program/erase changed them (`make run` passes flash.img itself, so C: persists)
  --scale N           window scale (default 3, nearest-neighbour)
  --fast              no real-time pacing (audio off)                --headless       no window, no audio (works without a display)
  --frames N          exit after N frames                            --trace          disassemble each instruction to stderr
  --trace-from ADDR   start tracing when PC first reaches ADDR       --break ADDR     dump registers and exit when PC reaches ADDR
  --serial-log FILE   copy of the serial (DUART channel A) output     --duart-b-log FILE  DUART channel B output (dropped otherwise)
  --type STR          type STR on the PS/2 keyboard: \n Enter, \e Esc, \t Tab, \b Backspace,
                      \^s Ctrl-S, \<up> \<S-right> \<C-home> \<C-S-end> \<pgdn> \<del> \<f3> named
                      keys (C- and S- hold Ctrl and Shift), \p waits half a second     --type-delay N   ... starting after N frames (default 120)
                      the mouse, in its place among the keys: \<m:DX,DY> moves it by counts (right and
                      down positive), \<m:+l> \<m:-l> press and let go of a button (l, r or m),
                      \<m:wN> turns the wheel N notches (toward the user positive); 20 ms each
  --mouse KIND        the mouse on PS/2 port B: wheel (the default), plain (no wheel) or none (an empty socket)
  --serial-type STR   feed STR into the serial port (\n = CR)         --serial-type-delay N  ... after N frames (default 120)
  --joy LIST          hold joystick switches: up,down,left,right,fire       --paddle A,B|pad  paddles at A,B (0..1023) or from a game controller's triggers
  --sd-trace          log SD commands to stderr                      --exit-on-berr   exit with status 2 on the first bus error
  --sd-sdsc           emulate a byte-addressed SDSC card (CSD v1)
  --io-trace          log CPLD2 and DUART register accesses, soft switches and serial RX arrivals with cycle stamps
  --ps2-bad-parity N  the Nth byte the keyboard sends has a wrong parity bit      --mouse-bad-parity N  the same for the mouse
  --dump-regs-on-exit                                                --dump-mem ADDR LEN   hex dump at exit (repeatable)
  --text-dump FILE    the console text decoded from page 0 at exit (- = stdout; 53x24, 80x24 in the 640-wide mode, or the page's cells on the console's grid when a margin is set); the BIOS console is video only after the POST
  --screenshot FILE   the last frame as a PPM picture at exit, 640x240 (the window shows it at twice that height)
  --no-audio          disable audio                                  --no-stdin       do not read serial RX from stdin
  --audio-wav FILE    write the rendered audio to a 48 kHz 16-bit mono WAV (also with --headless / --fast)
  --audio-edge-log FILE  log every audio pin edge as 'time level', the time in fast clocks, two to a CPU clock (timing checks)
  --audio-in FILE     the sound that plays into the audio input jack: a PCM WAV, 8 or 16 bits, any rate, full scale = line level; it starts when a program turns recording on
```

Numbers accept `0x` prefixes. Exit status: 0 normal (frame count reached, window closed,
breakpoint, Ctrl-C), 1 usage/file error, 2 `--exit-on-berr`, 3 CPU halted by a double bus fault
in headless mode.

**stdout carries only the serial output** (unbuffered), so `m68k-emu ... | tee log` or a
terminal program can be attached to it. Everything else (bus errors, SD trace, breakpoints,
dumps, the end-of-run summary) goes to stderr.

Keys in the window: **F11** = reset button (CPU and glue, overlay re-armed), **F12** or
**Pause** = NMI button (INTSTAT.NMIBTN while held, level 7 edge), every other key goes to the
PS/2 keyboard as scan code set 2 (letters, digits, punctuation, space, Enter, Backspace, Tab,
Escape, Shift/Ctrl/Alt/GUI, Caps Lock, arrows, F1-F10, Home/End/PgUp/PgDn/Insert/Delete, keypad).
F11/F12 never reach the keyboard. Window title shows the standard and LED0/LED1.

Serial RX comes from stdin (and from `--serial-type`): when stdin is a tty it is switched to a
raw-ish mode (no echo, no line editing, Ctrl-C still works) for the duration and restored at
exit; a pipe or file works too. Bytes arrive on the DUART's channel A at the console rate
(`SERIAL_BAUD`, one byte per ten bit times) whatever the firmware programmed, so, as on the real
board, bytes that arrive while the receiver is disabled are lost and a burst longer than the
3-byte FIFO plus the shift register sets OE. Piping input in at start-up therefore loses most of
it during the firmware's POST; `--io-trace` shows each arrival. If channel A is enabled at a
rate other than `SERIAL_BAUD` the emulator says so once on stderr (data still flows).

## Video

The board has no encoder chip: a framebuffer byte is hue (bits 7..5), saturation (bit 4) and
luminance (bits 3..0), and CPLD2 turns it into composite video. What a television makes of
that is not known until a board exists, so the colours here are a **model** of an ideal
NTSC set. The model is stated in `tools/gen.py` ("palette"), which writes the red, green and
blue of all 256 bytes to `generated/palette.h`; `video.c` draws from that table and computes
no colour itself, and the SDK converts pictures with the same table, so the emulator and the
programs cannot disagree. The model: the 16 luminance steps and the size of the chroma against
the burst as the resistors in the spec's `video.dac` give them (nearly even steps; chroma 1.5
times the burst with the proposed values, 0.30 of white), hue code n at 180 + 45 n degrees,
and red, green and blue clipped where a colour asks for more than there is. It gives every
pixel its full colour, which a real set cannot do for a single pixel (one pixel is half a
subcarrier cycle).

GPIO.MONO shows luminance only. GPIO.HIRES shows each byte as two pixels of four bits, in
greys, 640 to a line; on a colour set with the burst on those patterns would come out as
false colour, which is not modelled. The mode bits are read once a frame. The picture is
always 640 wide (a 320 pixel is two columns) and the window shows it at twice its height.

## Timing model

* One Musashi slice per scanline: `line_clocks` CPU clocks (912). The slice
  begins at the HSYNC leading edge, where CPLD1's V counter advances: INTSTAT.HSYNC is set
  there, and INTSTAT.VBLANK at the start of line `v_active + v_bottom` (243),
  the leading edge of VSYNC. The instruction that overruns the budget is charged to the next
  line, so a frame is exactly 912*262 = 238,944 clocks and
  the cycle counter stays exact over any interval.
* Live pins in INTSTAT are computed from the position inside the slice: HSYNCPIN during the
  first `h_sync` clocks, DEPIN during `[h_sync + h_back, + h_active)` on active lines,
  VSYNCPIN on the `v_sync` lines.
* The soft switches (PAGE0/1) are latched at the start of line 0 of the next frame, as CPLD1
  reloads VA. There is one timing table (NTSC).
* Interrupt priority is recomputed after every flag or enable change: the highest level among
  pending-and-enabled sources (VBLANK 1, PS2 2, DUART 3, HSYNC 4), 7 while the NMI button is
  held. The DUART source is level sensitive: level 3 is requested while the DUART's IRQ output
  ((ISR & IMR) != 0) is asserted and INTEN.DUART is set. All vectors are autovectors (CPLD1 asserts VPA on IACK). Musashi samples IPL only at
  the start of a slice and on SR writes, so a memory handler that changes the level ends the
  slice and the CPU sees it after the current instruction.
* The framebuffer is converted from the displayed page at the end of the last active line (239)
  and presented at the end of the frame, paced to 59.92 Hz unless
  `--fast`. `--headless` runs flat out with no SDL at all.
* Memory accesses cost Musashi's nominal cycle counts. The slot alignment penalty of RAM
  accesses on the real board (0 or 2 extra clocks, see `docs/architecture.md` section 2) is not
  modelled, so RAM-heavy code runs 10-25% faster in emulation than on hardware.

## Memory and bus behaviour

* RAM at `RAM_BASE`, ROM at `ROM_BASE` (padded to the 1 MB window with 0xFF; images larger than
  the window are rejected). The window is two SST39SF040 flash chips (`bus.c`, "flash"): a write
  in the ROM region (ROMWE) is fed to a per-byte-lane JEDEC command decoder: unlock
  (AA@5555, 55@2AAA in chip byte addresses, i.e. `FLASH_CMD1`/`FLASH_CMD2` as word writes), byte
  program (A0; bits can only be cleared), sector erase (80 AA 55, 30@sector; 4 KB per chip =
  `FLASH_SECTOR_BYTES` in the CPU view), chip erase (.. 10), software ID (90: `FLASH_MFR_ID`,
  `FLASH_DEV_ID` at chip addresses 0/1) and F0 (exit ID mode). Writes outside a sequence are
  ignored. After a program or erase the lane answers the next few reads with the status bits
  (DQ7 inverted, DQ6 toggling) and then the array data, so the firmware's polling is exercised;
  code fetched from a busy chip is garbage, as on hardware. `--rom-save FILE` writes the window
  back at exit when it was changed (the firmware's `flash` command is tested this way, see
  `fw/README.md`).
* Overlay: set at reset; while set, reads in the RAM region return ROM and writes are dropped.
  It clears at the end of any access whose address is in the ROM region, so the fetch of the
  first instruction at the reset PC clears it.
* IO region: the eight 16-bit registers repeat every 16 bytes (A1..A3 select). CPLD2 has no
  UDS/LDS, so byte accesses are undefined on hardware; here a byte read returns its half of
  the word (with the register's read side effects) and a byte write updates only that half of
  the emulator's shadow. INTEN, GPIO and AUDCTL are write-only and read as 0; AUDIO reads back. SDIO (spec rev 7)
  stores six open-drain drive bits for the card lines (1 = released) and reads back the line
  levels, the AND of the host's drive and the card's; offset 12 (the old USERIO) has no
  register (reads 0, writes ignored); ID reads `IO_ID_RESET`.
  32-bit accesses are two word accesses, high word first.
* SWITCHES region: a write at offsets 0/2 performs PAGE0/PAGE1; reads return
  0xFFFF.
* DUART region: the 68681 is on D0..D7 with RS4..RS1 = A4..A1, so its registers are the odd
  bytes 0xF20001, 0xF20003, ... 0xF2001F, mirrored every 32 bytes through the region. Byte
  accesses at odd addresses are the real thing. A word access completes (DTACK comes from the
  chip) and behaves as the odd byte with 0xFF in the upper half; an even-byte access completes,
  reads 0xFF and reaches no register. Both are reported once on stderr (what the chip makes of
  them on hardware is undefined).
* Anything else raises BERR with the 68000's 7-word group-0 frame: access info word
  (R/W bit 4 = 1 for read, I/N bit 3, FC bits 2..0), fault address, IR, SR, PC. The emulator
  logs `bus error: read 400000 at PC=E00500 (FC=5, ...)` to stderr, at most 10 lines per
  emulated second. Addresses 0xFFFFF0..0xFFFFFF (the IACK pattern) never BERR. A bus error
  while the frame is being written halts the CPU (double fault); headless runs exit with
  status 3, a windowed run says so and waits for F11.
* The RESET instruction does not reset the glue (architecture.md section 6).

### Musashi patch

Stock Musashi always pushes the 68010 format-8 frame on a bus error. `musashi-berr-frame.patch`
(applied to `musashi/m68kcpu.h`) makes `m68ki_exception_bus_error()` push the 68000 frame via
`m68ki_stack_frame_buserr()` when the CPU type is 68000; `bus.c` fills `m68ki_aerr_address`,
`m68ki_aerr_write_mode` and `m68ki_aerr_fc` before calling `m68k_pulse_bus_error()`. The
function code comes from the zero-cost `M68K_SET_FC_CALLBACK` macro in `m68kconf.h`
(`emu_fc`). If Musashi is ever re-vendored, re-apply the patch.

## Peripherals

* **DUART** (`duart.c`): register-level MC68681. Per channel: MR1/MR2 behind the mode-register
  pointer (reset by the CR command), CSR, CR (enable/disable RX and TX, reset MR pointer, reset
  RX, reset TX, reset error status; break commands accepted and ignored), SR (RXRDY, FFULL,
  TXRDY, TXEMT, OE; PE/FE/RB always 0), a 3-byte receive FIFO with the shift register behind
  it (a fourth byte waits there, a fifth sets OE and replaces it), transmit holding + shift
  registers. Shared: ISR (TXRDYA/B, RXRDYA/B or FFULLA/B per MR1[6], CTR, IPC from the
  input-change detector; DBA/DBB always 0), IMR, IVR (stored, reset 0x0F), ACR, IP (the joystick
  port, see below), IPCR (delta bits per ACR[3:0], cleared by the read), OPCR, OPR set/reset
  (OP0 drives the paddle discharge). The
  counter/timer works in counter mode (START loads the preload and counts, terminal count sets
  CTR and rolls over, STOP stops and clears CTR, CUR/CLR read the count) and timer mode (runs
  continuously, CTR every 2*N source clocks, START restarts the phase, STOP only clears CTR)
  from the crystal (X1) or X1/16; the IP2 sources never tick; TxCA/TxCB 1X sources count at
  the channel's bit rate. Bit times come from the data-sheet CSR table (set 1 with ACR[7] = 0,
  set 2 with ACR[7] = 1; code 0xD from the timer; 0xE/0xF external = console rate) and the
  frame length from MR1/MR2, converted to CPU clocks. A byte written to TBA goes straight into
  the shift register if that is idle (TXRDY stays set, TXEMT clears) or waits in the holding
  register (TXRDY clears); it reaches stdout/`--serial-log` when its stop bit ends, and
  back-to-back bytes keep the line busy. Channel B transmits into `--duart-b-log` (or nowhere)
  and never receives. IRQ = (ISR & IMR) != 0 feeds INTSTAT.DUARTIRQ and the level-3 request.
  Reset per the data sheet: both channels disabled, IMR/ISR/OPR/OPCR 0, MR pointers at MR1.
  Not modelled: parity/framing/break detection, CTS/RTS, loopback and multidrop modes,
  1X/16X clock outputs on OP pins, the "do not access" test
  registers (they read 0xFF with a one-time warning).
* **Serial** (`serial.c`): the host side of channel A (stdout, `--serial-log`, stdin raw
  mode, `--serial-type` injection) and channel B's log file; no timing of its own. The BIOS
  mirrors only the POST and banner there, so `--text-dump` (video.c) decodes the 53x24
  console text from page 0 by matching 6x10 cells against the BIOS font.
* **PS/2** (`ps2.c`): make/break sequences queued and delivered one byte per 1 ms of emulated
  time, only while PS2RDY is clear (CPLD2 holds the keyboard's clock until the byte is read).
  The keyboard is modelled on the one the board was built around: it sends 0xAA half a second
  after power-on and again every second, **and sends no keys, until the host has sent it a
  byte**; keys typed before that wait. It takes bytes the host clocks out through
  GPIO.PS2CLK/PS2DAT (a request is the clock held low 100 us and then data low with the clock
  released; it clocks at 12.5 kHz and acknowledges), and answers the usual commands: 0xED and
  0xF3 with their data byte, 0xF2, 0xF4, 0xF5, 0xEE, 0xFF (reset, then 0xAA again), anything
  else with 0xFE. INTSTAT.PS2CLK/PS2DAT show the lines as the host, CPLD2 and the keyboard
  together drive them. Every byte reaches PS2DATA with its parity bit in bit 8, which the BIOS
  checks. CPLD2's view of a host frame is delivered as on the board: a
  meaningless byte with PS2RDY and PS2ERR at the eleventh clock. `--io-trace` prints each
  byte in either direction. The reset button (F11) does not power the keyboard down. The
  keyboard is on PS/2 port A. GPIO.PS2SEL and PS2INH and INTSTAT.PS2PORT behave as in CPLD2.
* **The mouse** (`ps2.c`) is on PS/2 port B: a standard PS/2 mouse with three buttons and,
  unless `--mouse plain`, a wheel, which it turns on when the host sets the sample rate to
  200, 100 and 80 in a row (it then answers 0xF2 with 0x03 and sends four bytes a report).
  It sends 0xAA 0x00 half a second after power-on and after a reset command, takes bytes
  from the host exactly as the keyboard does, and understands 0xFF, 0xF2, 0xF3 and 0xE8
  with their data byte, 0xF4, 0xF5, 0xF6, 0xE6, 0xE7, 0xEA, 0xE9 and 0xEB. Once enabled it
  reports at its sample rate, and only when something has changed. A count too large for a
  report (255 either way, 7 notches) is carried into the next one, where a real mouse sets
  its overflow bit and loses the rest. With a window, click in it to give the host's mouse
  to the board (SDL's relative mode: the host's pointer disappears) and press Ctrl+Alt+G
  to take it back; the click that takes it is not passed on. One count is one unit of the
  host's mouse movement. Without a window, or for a test, the `\<m:..>` steps of `--type`
  move it. `--mouse none` leaves the socket empty: nothing clocks the host's bytes in.
* **Two devices, one receiver.** A byte from either port is handed to CPLD2 whole, not
  edge by edge, when its device may send: its clock is not held, no byte is waiting to be
  read (which holds both ports), and a millisecond has passed since the last byte on
  either port. On the board two devices that start together both run their clocks and the
  loser sends again; here the second waits, which comes to the same for the host. CPLD2's
  receiver hears a frame the host sends to port A always, and one to port B only if the
  host is not holding port A's clock (the BIOS holds it, so nothing is heard).
* **SD card** (`sdcard.c`): a card on the native SD bus (not SPI), clocked by the host's
  writes to SDIO.CLK: it samples CMD and DAT0..3 on the rising edge and changes its own outputs
  after the falling edge, so a host that lowers CLK, reads SDIO, then raises CLK sees the card's
  bits at the right time. Every line is open drain: the card drives 0 or releases, and SDIO reads
  the AND of both sides. Commands are 48-bit frames with CRC7, which the card checks (bad CRC: no
  response, COM_CRC_ERROR in the next one; unknown command or wrong state: no response,
  ILLEGAL_COMMAND in the next one). Supported: CMD0 (no response), CMD2 (CID), CMD3 (RCA 0x1234,
  R6), CMD7, CMD8 (R7 echo), CMD9 (CSD v2 sized from the image, v1 with `--sd-sdsc`), CMD10,
  CMD12, CMD13, CMD16 (512 only), CMD17, CMD18, CMD24, CMD25, CMD55, ACMD6 (bus width 1 or 4),
  ACMD41 (busy on the first poll, ready on the second; an SDHC card needs CMD8 first and HCS set,
  as real cards do; OCR then has CCS), ACMD51 (SCR). Timing: response start bit 8 clocks after
  the command's end bit (Ncr), read data start bit 8 clocks after the response (Nac), CRC status
  token 2 clocks after a written block's end bit, then DAT0 busy for 16 clocks. Data blocks are
  512 bytes: 1 bit per clock on DAT0, or after ACMD6 a nibble per clock on DAT3..0 (DAT3 = MSB,
  high nibble of a byte first), each line followed by its own CRC16-CCITT and an end bit; a write
  reaches the image only when every CRC is right (token 010), otherwise token 101. Block
  addressing (SDHC) by default; `--sd-sdsc` makes a byte-addressed SDSC card. `--sd-trace` logs
  every command, state change and block transfer.
* **Audio** (`io.c`, `audio.c`): the AUDIO register (byte offset 10) sets the
  width of the pulse on the audio pin, as CPLD2 does: four audio periods of 57 slots to a
  line, and in each the pin is high for the last (value + 1) fast clocks of the first 32 slots
  ("the count"). The periods are placed by `AUDIO_PWM_FIRST_SLOT`: a count begins at the
  leading edge of HSYNC, which is where the emulator's lines begin. A write that arrives
  during a count waits for its end, as on the board, where CPLD1 holds DTACK: the CPU is
  charged the clocks it waits (up to 128) and the value sets the next pulse. The write is
  taken to arrive when its instruction begins, which is 8 or 12 clocks early for the usual
  `move.w` to an absolute address. At the end of a headless run a line on stderr says how
  many writes there were and how many waited ("audio: 175569 writes, 41 waited for a
  count to end (4266 clocks in all)" is `tune` for 900 frames). The pulses are worked out
  lazily in time order (up to each write and the end of each frame) and go to the renderer
  as edges stamped in fast clocks, of which a CPU clock is two, because a pulse can be an
  odd number of them. The renderer runs the board's RC low-pass
  (`AUDIO_LP_R_OHM` / `AUDIO_LP_C_NF` from the spec, 1 k / 33 nF = 4.8 kHz) over the pin waveform
  exactly, integrates its output over 240 kHz sub-samples (119 or 120 fast clocks each, placed so that the
  rate is exact although the clock is not a multiple of it), low-passes at 20 kHz with a 95-tap
  windowed-sinc FIR (the anti-alias filter of the sound card the jack would feed) and decimates
  to 48 kHz mono, then a one-pole high-pass stands in for the DC-blocking capacitor. The pin
  is high for at most 256 fast clocks in 456, so the filtered level covers 0 to 0.56 of the
  supply; the renderer's gain puts that on most of the 16-bit range. The result is
  queued to SDL (not with `--headless`) and/or written to `--audio-wav FILE`, which works in every mode and receives
  every sample from cycle 0. Measured from the edge log with the BIOS and `sdplay` playing
  a 1 kHz tone (50 Hz to 7.5 kHz, after the RC): noise 52 dB below full scale at full level
  and 58 dB below at a hundredth of it, harmonics 39 dB below full scale at full level;
  silence is a steady pulse train with nothing in the band.
* **Audio input** (`audioin.c`; spec `audio_in`). `--audio-in FILE` is what is plugged into the jack. The file is
  filtered and scaled once into the voltage at the comparator (two low-pass stages, the bias divider's load and resting
  level). While AUDCTL.REC is set the audio pin gives no pulses, and at each HSYNC the model solves for the moment the
  ramp passes the input (the input moves while the ramp rises), adds the comparator's delay and counts as CPLD2 does;
  a read of AUDIO returns the register with what the conversion in hand has counted so far, so a program that reads
  too early gets a wrong sample here as it would on the board. Every figure comes from `generated/audio_in.h`, the
  same ones the sample table is made from, so the emulator is the chain with ideal parts: part tolerance, noise and
  the comparator's real behaviour are not modelled. `tests/audioin` records tones through it with the SDK's
  `audio_in_start` and with the program `record`, and measures them: 35 dB at 1 kHz and 29 dB at 7 kHz, 10 dB below full level; 44 dB at 300 Hz at
  full level; silence is a steady 128.

* **Joystick port** (spec rev 11): `joy.c` models the Atari port on the DUART's IP/OP pins.
  `--joy` holds switches (active low on IP0..IP4); a game controller, if SDL finds one when a
  window is open, drives them live (d-pad or left stick, any face button = fire). `--paddle A,B`
  puts paddles on the port: once the BIOS releases the discharge (OPR bit 0 set = OP0 low) the
  up and down lines fall A/1023 and B/1023 of `PADDLE_FULL_SCALE_US` (12 ms) later, and rise as
  soon as the capacitors are shorted again; `--paddle pad` takes the positions from the
  controller's triggers. The DUART model gained the input-change detector: the lines are
  compared on every tick (once per video line, so the emulated paddle resolution is about 64 us)
  and on every port read, `IPCR` returns the delta bits and clears them, `ISR.IPC` follows the
  ACR enables, and `OPR_SET`/`OPR_RESET` drive the discharge. Without `--paddle` the lines never
  fall, as with a real joystick.

## Test

`make -C emu test` assembles `test/test.S` (vectors with SSP = SYS_STACK_TOP and PC in ROM),
runs it with `--headless --fast --frames 120 --serial-type ABCDEF --serial-type-delay 1
--serial-log ... --dump-mem 0x800 96` plus an SD image whose block 0 carries a signature, and
`test/check.sh` verifies (57 checks of the ROM run, plus `test/sdtest`, a host-side unit test of the card model: CRC7 and CRC16, 1-bit and 4-bit reads and writes, the CRC status token and busy, bad-CRC and illegal commands, out-of-range and CMD18/CMD12; 50 checks): RAM pattern, ID register, the gradient fill runs, the
DUART init sequence from the spec (IVR 0x0F at reset, MR1A/MR2A read back through the pointer,
SRA = TXRDY+TXEMT after enable), "HELLO\n" sent by polling TXRDY appears on stdout and in the
serial log (and SRA reads 0 while a byte shifts with another in the holding register), a word
read of SRA gives 0xFF in the upper byte and one warning, six bytes injected while the interrupt
is masked leave SRA = RXRDY+FFULL+OE with A B C in the FIFO and F in the shift register (D and E
overrun), the IRQ pin shows in INTSTAT.DUARTIRQ but no interrupt is taken until INTEN.DUART is
set, then exactly one level-3 autovector interrupt drains B C F, reset-error-status clears OE,
counter mode (X1/16, preload 64) reaches terminal count under polling and STOP_CTR clears CTR
and leaves a rolled-over count, timer mode (preload 72, 625 us) delivers 40..100 CTR interrupts
during the three-frame VBLANK wait, VBLANK autovector interrupts are counted (and INTSTAT inside
the handler shows VSYNCPIN without DEPIN), lines per frame measured by counting HSYNC flags
between VBLANKs are 262 three times running, a read of 0x400000 produces exactly
one bus error whose frame carries fault address 0x400000 and access info 0x0015 (read,
supervisor data), the SD card (native bus, 1-bit) gives CMD0 no response, answers CMD8 with the R7 echo, ACMD41
twice (ready with CCS on the second poll), CMD2, CMD3 (RCA 0x1234), CMD7 and CMD17, and block 0
matches, stdout equals the serial log, the end-of-run summary counts 6 bytes
in with 2 overruns, and the total cycle count is a whole number of frames. The audio pulse is
checked from `--audio-edge-log`: after the write of 0xB1 every line produces 8 edges, alternating,
with the pin high for exactly 178 fast clocks in every 456, and of the eight writes the ROM
makes one after another some wait for a count to end; the `--audio-wav` file has a consistent RIFF header,
48 kHz, 48000 samples per second of CPU clocks, and is not silent.

## Layout

| file | contents |
|---|---|
| `main.c` | options, Musashi setup, per-line loop, pacing, SDL events, dumps |
| `bus.c/h` | decode, RAM/ROM, overlay, BERR frame, side-effect-free peeks, hex dump |
| `io.c/h` | CPLD2 registers, W1C flags, write-only shadows, the audio pulse and the wait of a write during a count, IPL, soft-switch latches, `--io-trace` |
| `video.c/h` | video timing, live pins, the pixel byte -> ARGB8888 in the three modes (colours from `generated/palette.h`), SDL window, `--screenshot` |
| `duart.c/h` | MC68681 model: channels, FIFOs, ISR/IMR, counter/timer, bit timing |
| `serial.c/h` | DUART channel A host side: stdout, logs, stdin raw mode, `--serial-type` |
| `ps2.c/h` | the two PS/2 devices: the scan code set 2 keyboard and the mouse; `--type` |
| `sdcard.c/h` | native-bus SD card (1- and 4-bit data, CRC7/CRC16, state machine) |
| `audio.c/h` | audio pin renderer: edges -> 48 kHz, SDL queue, `--audio-wav`, `--audio-edge-log` |
| `audioin.c/h` | the audio input: the `--audio-in` file through the input filter, and one conversion (ramp, comparator, count) a line while AUDCTL.REC is set |
| `m68kconf.h` | Musashi configuration (68000 only, INT_ACK, FC macro) |
| `musashi/` | vendored Musashi core (+ `musashi-berr-frame.patch`) |
| `test/` | self-test ROM, linker script, `check.sh` |
