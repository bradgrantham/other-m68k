# other-m68k emulator

`m68k-emu` runs the board's ROM on a Musashi 68000 core with a model of the two CPLDs and the
peripherals: 1 MB RAM, the 1 MB ROM window (two SST39SF040 flash chips, in-system
programmable) with the reset overlay, the CPLD2 registers, the soft
switches, the framebuffer in an SDL2 window (320x240 hue/saturation/luminance bytes, or 640x240 in 16 greys; see "Video" below), the 68681 DUART (channel A is the
host's stdin/stdout: the BIOS's POST and banner, then whatever a program sends to `/dev/ttya`), the USB keyboard and mouse as the RP2354B reports them (board revision 2 from spec revision 14; the window stands for the display on its HDMI output), an SDHC card on the native 4-bit SD bus (spec rev 7), the audio pulse (the AUDIO register, board revision 2)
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
  --type STR          type STR on the keyboard: \n Enter, \e Esc, \t Tab, \b Backspace,
                      \^s Ctrl-S, \<up> \<S-right> \<C-home> \<C-S-end> \<pgdn> \<del> \<f3> named
                      keys (C- and S- hold Ctrl and Shift), \p waits half a second     --type-delay N   ... starting after N frames (default 120)
                      \<+KEY> presses a key and leaves it down, \<-KEY> lets it go: \<+a>\p\p\<-a> holds A for a
                      second.  KEY is a character (the key that types it) or a name: those above and esc,
                      enter, space, tab, bksp, shift, ctrl, alt, caps
                      the mouse, in its place among the keys: \<m:DX,DY> moves it by counts (right and
                      down positive), \<m:+l> \<m:-l> press and let go of a button (l, r or m),
                      \<m:wN> turns the wheel N notches (toward the user positive); 20 ms each
  --mouse KIND        the USB mouse: wheel (the default), plain (no wheel) or none (not plugged in)
  --keyboard KIND     the USB keyboard: usb (the default) or none (not plugged in)
  --rp on|off         off: the RP2354B has no firmware, so it sends nothing and hears nothing (no keyboard, no mouse)
  --serial-type STR   feed STR into the serial port (\n = CR)         --serial-type-delay N  ... after N frames (default 120)
  --joy LIST          hold joystick switches: up,down,left,right,fire       --paddle A,B|pad  paddles at A,B (0..1023) or from a game controller's triggers
  --sd-trace          log SD commands to stderr                      --exit-on-berr   exit with status 2 on the first bus error
  --sd-sdsc           emulate a byte-addressed SDSC card (CSD v1)
  --io-trace          log CPLD2 and DUART register accesses, soft switches and serial RX arrivals with cycle stamps
  --link-bad-parity N the Nth byte the RP2354B sends (keys, mouse and status alike) has a wrong parity bit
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
board's keyboard as a KEY message with its USB usage number, which is what SDL calls a scancode
(so every key of a USB keyboard gets through; what the BIOS makes of each is its business). The
host's key repeat is dropped: the BIOS makes its own. F11/F12 never reach the keyboard. Window title shows the standard and LED0/LED1.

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
  pending-and-enabled sources (VBLANK 1, LINK 2, DUART 3, HSYNC 4), 7 while the NMI button is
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
  continuously, CTR every 2*N source clocks, START restarts the phase, STOP only clears CTR;
  CUR/CLR return the preload, a value that does not move, with a warning, because the data
  sheet says the count should not be read in timer mode and the first board read paddles
  timed that way as 0)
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
* **The RP2354B: keyboard and mouse** (`rp.c`). On the board an RP2354B is the USB host for
  a keyboard and a mouse and tells the 68000 what they do in the messages of the spec's
  `link` section (`generated/link.h`): KEY, MOUSE and STATUS, a first byte with bit 7 set
  and one to three more with it clear. The model clocks them into CPLD2's receiver as
  eleven-bit frames at `LINK_CLOCK_HZ`, so a byte arrives 0.55 ms after it starts (the
  emulator looks once a video line, so 0.55 to 0.64 ms), with its parity bit in bit 8 of
  LINKDATA, which the BIOS checks. No frame starts while INTSTAT.LINKRDY is set (CPLD2
  holds the clock until LINKDATA is read), and a message goes out whole before the next
  begins. A write to LINKDATA is a command the RP2354B hears on the bus (the low byte; a
  byte write to the even address is not one): `LINK_CMD_STATUS` is answered with a STATUS
  message, `LINK_CMD_LEDS` sets the keyboard's lights, anything else is ignored.
  `--io-trace` prints each byte in either direction and the lights when they are set.
  * **Start-up.** Time is counted from the emulator's start. The RP2354B runs from the
    first instant and answers commands at once; it finds the keyboard at 0.5 s and the
    mouse at 0.7 s and sends a STATUS at each. The first STATUS that gets through has
    `LINK_STATUS_RESTART` set, and the version byte is 1. The reset button (F11) does not
    restart it: what it was sending and what waited is dropped, as CPLD2's receiver forgets
    its frame, and it sends nothing by itself afterwards, so a BIOS asks with
    `LINK_CMD_STATUS` when it starts. The keys that are down are not forgotten.
  * **Keys.** Each change is sent once, as the usage number. Keys already down when the
    keyboard is found are sent as presses then, so a key held from power-on is seen. The
    same presses follow every STATUS the BIOS asks for with `LINK_CMD_STATUS`, so a BIOS
    that asks as it starts learns of a key held through the reset button (Esc, to skip
    AUTOEXEC.CMD). A key the BIOS already knows is down comes again then, which it reads
    as it reads its own repeats.
  * **The mouse.** Movement, wheel and buttons gather and go out at most `LINK_MOUSE_RATE`
    times a second, and not at all while nothing has changed. Movement beyond nine bits
    (-256 to 255) or a wheel beyond five (-16 to 15) is carried to the next message. Every
    change of the buttons has a message of its own, in order, and movement stays on the
    side of the change it happened on, so a press and a release between two messages are
    still two messages. `--mouse plain` has no wheel and says so in STATUS; `--mouse none`
    and `--keyboard none` are sockets with nothing in them. With a window, click in it to
    give the host's mouse to the board (SDL's relative mode: the host's pointer disappears)
    and press Ctrl+Alt+G to take it back; the click that takes it is not passed on. One
    count is one unit of the host's mouse movement.
  * **`--type`** is taken in order once the keyboard has been found: a key event every
    1.5 ms (so a character takes 3 ms, as it did on the PS/2 keyboard), and never before
    the bytes of the one before have been read, so typing goes no faster than the BIOS
    takes it. `\p` waits half a second and a `\<m:..>` step of the mouse takes 20 ms, which
    makes each a message of its own. With `--keyboard none` the keys are dropped and the
    pauses and mouse steps still happen. `\<+KEY>` and `\<-KEY>` are one key event each,
    a press without its release and the release, for holding a key while other steps
    happen (the BIOS's key repeat, a key held with the mouse). A key that is already down
    is not pressed again, so typing a held key's character lets it go. The reset button
    drops the steps that were left, and a key they were holding stays down.
  * **`--rp off`** is the board with the RP2354B's firmware missing: no byte is ever sent
    and commands are lost. The 68000 side still boots; it cannot be typed at.
  * Not modelled: the picture and sound the RP2354B sends over HDMI (the window and the
    audio output are those), its hearing of GPIO, AUDCTL and AUDIO, a frame cut short on
    the wire, and USB itself (hubs, devices that come and go while running).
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
`test/check.sh` verifies (60 checks of the ROM run, plus `test/sdtest`, a host-side unit test of the card model: CRC7 and CRC16, 1-bit and 4-bit reads and writes, the CRC status token and busy, bad-CRC and illegal commands, out-of-range and CMD18/CMD12; 50 checks; plus `test/rptest`, a host-side unit test of the RP2354B model: what it sends and when at start-up, for keys, for the mouse with large moves and clicks between two messages, for commands, for `--type` and its held keys, for a status request while keys are down, with a slow reader, after a reset with a key held through it, and with `--keyboard none`, `--rp off` and `--link-bad-parity`; 58 checks in six runs): RAM pattern, ID register, the gradient fill runs, the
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
| `rp.c/h` | the RP2354B as the 68000 sees it: the USB keyboard and mouse as KEY, MOUSE and STATUS messages on the link, commands from LINKDATA; `--type` |
| `sdcard.c/h` | native-bus SD card (1- and 4-bit data, CRC7/CRC16, state machine) |
| `audio.c/h` | audio pin renderer: edges -> 48 kHz, SDL queue, `--audio-wav`, `--audio-edge-log` |
| `audioin.c/h` | the audio input: the `--audio-in` file through the input filter, and one conversion (ramp, comparator, count) a line while AUDCTL.REC is set |
| `m68kconf.h` | Musashi configuration (68000 only, INT_ACK, FC macro) |
| `musashi/` | vendored Musashi core (+ `musashi-berr-frame.patch`) |
| `test/` | self-test ROM, linker script, `check.sh` |
