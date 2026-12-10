# other-m68k Programmer's Guide

This guide describes **board revision 2, spec revision 13** (`"revision": 13` in
`spec/board.json`, `BOARD_REVISION` in `generated/hw.h`) of the Griffin Jr., and the
BIOS/monitor in `fw/` as it stands in this repository. Revision 2 is planned and has not been
built: everything here was tried in the emulator and against the testbench of the glue logic,
and none of it on a board. The board that was built, rev C3 (a 12 MHz CPU, RGB332 pixels, an
AD724 video encoder, audio as bit patterns), is the git tag `rev-c3`; this guide as it stands
at that tag describes that board and the revisions before it.

What revision 2 changes for a program written for rev C3:

* **The clock.** A 28.636 MHz oscillator, 8 times the NTSC color subcarrier, and a 14.318 MHz
  CPU. A video line is 912 CPU clocks and a frame 238,944, so the line rate is 15,700 Hz and
  the frame rate 59.92 Hz. There is no PAL any more: one timing table, no NTSC/PAL soft
  switches, no `VIDEO_STD_PAL`.
* **The pixel.** A byte is hue, saturation and luminance (`HSL(h, s, l)` in `hw.h`), which
  CPLD2 and a few resistors turn into composite video without an encoder chip. Nothing is
  RGB332 ([1.5](#15-graphics-the-easy-way), [2.4](#24-the-framebuffer)). A second video mode
  shows 640 x 240 pixels in 16 grays from the same memory (`sys_video_mode`, call 45), and the
  console has a width for each: 53 or 80 columns. The BIOS remembers which mode the picture
  left on page 1 was made for (`sys_video_page_mode`, call 49).
* **The edges of the screen.** How much of the page the display in use shows is a setting
  (the monitor's `margin`; `sys_video_safe`, `sys_set_video_safe`, `sys_con_layout`, calls
  42 to 44), and the console keeps inside it.
* **Sound.** The `AUDIO` register sets the width of a pulse, so the byte written to it is a
  sample. The audio stream carries unsigned 8-bit samples (128 is silence) as they are, and
  the SDK's pattern encoder (`pdm.h`) is gone ([1.8](#18-sound-the-easy-way),
  [2.8](#28-audio)).
* **An audio input.** A line-level jack, converted once a video line by the same register:
  `AUDCTL`, `sys_audio_rec`, `sys_audio_rec_start` and `sys_audio_rec_count` (calls 46 to 48),
  the SDK's `audio_in_start` and `audio_in_stream`, and the program `record`
  ([1.8](#recording), [2.8](#the-audio-input)).
* **A mouse.** The BIOS queues its reports and gives them to a program whole (`sys_mouse`,
  call 50) or one at a time (`sys_mouse_next`, call 51); the program `mousetest` shows them
  ([1.4](#the-mouse), [2.9](#the-mouse-on-the-link)).
* **A USB keyboard and mouse, and a second picture.** Decided on 2026-12-04: an RP2354B on
  the board is the USB host for a keyboard and a mouse and sends what they do to the 68000
  as messages through CPLD2's receiver (the link: `LINKDATA`, [2.9](#29-keyboard-and-mouse));
  the PS/2 sockets are gone. It also listens to the pixels and the sound and sends them
  over HDMI, beside composite video, which needs nothing from a program. Programs see no
  difference: the calls, the characters and the key codes of `sys_key_event` are as they
  were. The repeat of a held key, which a PS/2 keyboard made by itself, is now made by the
  BIOS and can be set (`sys_key_repeat`, call 52, and the program `keyrate`;
  [1.4](#the-repeat-of-a-held-key)). Of the RP2354B's own firmware only a bench test exists (`rp2350/`,
  `docs/rp2350-proposal.md`); everything about it here has been run against the emulator's
  model of it and nothing else.

Every address, bit and syscall name below comes from `spec/board.json` or from the headers generated from it
(`generated/hw.h`, `generated/syscalls.h`, `generated/hw.inc`); `generated/HARDWARE.md` is the
same information as one document. Where the spec, the firmware and
the other documents disagree, the text says so; the list is collected in
[Known discrepancies](#known-discrepancies) at the end.

## Preface

### The machine

| | |
|---|---|
| CPU | MC68HC000 at 14.318 MHz (a 28.636 MHz oscillator divided by 2 in CPLD1) |
| RAM | 1 MB SRAM at 0x000000 (2x AS6C4008, word wide), shared with the video fetch |
| ROM | 1 MB flash window at 0xE00000 (2x SST39SF040); the BIOS image is the first 256 KB, the other 768 KB hold a FAT12 volume, drive C: |
| Video | 320x240, one byte per pixel (hue, saturation, luminance), or 640x240 in 16 grays from the same bytes; two pages in RAM; composite out, NTSC, made by CPLD2 and a resistor network |
| Glue | two ATF1508AS CPLDs: CPLD1 = decode, DTACK, SRAM address mux, video timing, soft switches; CPLD2 = I/O registers, the video outputs, interrupt encoder, the receiver for the RP2354B's bytes, the whole pixel byte on pins for it, the audio pulse and the audio input's counter, SD/GPIO pins |
| I/O | 68681 DUART (channel A on the serial A FTDI header, 38400 8N1: the POST report and the banner, then free for programs as `/dev/ttya`; channel B on the identical serial B header), a USB keyboard and mouse on an RP2354B that reports them through CPLD2 ([2.9](#29-keyboard-and-mouse)), Atari joystick/paddle port on the DUART's input and output pins, bit-banged microSD (native 4-bit SD bus, about 120 KB/s read; drive D:, FAT via FatFs in the BIOS), 8-bit audio out (one sample per video line, 15.7 kHz, played by CPLD2 as a pulse of that width; the BIOS streams samples from buffers the program fills) and in (a line-level jack, one conversion per video line), two LEDs, NMI button |
| Interrupts | autovectored, vector = 24 + level: VBLANK 1, the link (keyboard and mouse) 2, DUART 3, HSYNC 4, NMI button 7 |

Programs are ELF files on drive C: (the flash) or D: (the SD card). The monitor loads one into
the user region of RAM (0x008000 upward) and starts it **in user mode**; the program reaches the BIOS through
`TRAP #15` system calls (`sys_*` functions in `generated/syscall_stubs.S`, prototypes in
`generated/syscalls.h`). The SDK links programs against newlib, so ordinary C with
`printf`, `malloc` and `fopen` works.

### Getting a program onto the machine

1. Build it with the SDK: drop `foo.c` into `sdk/examples/`, add `foo` to `EXAMPLES` in
   `sdk/Makefile`, run `make -C sdk`. The result is `sdk/build/foo.elf`.
2. Copy it to a FAT32 (or FAT16) card as `FOO.ELF`, or `foo.elf`: long names work, and case
   does not matter.
3. At the monitor prompt type `foo`: a word that is not a monitor command
   is looked up as `FOO`, `FOO.ELF` and `FOO.CMD` in the current directory, then in `C:/`, then
   in `D:/`, and run with the rest of the line as arguments. `run D:/foo.elf args` names the
   file exactly. `copy D:FOO.ELF C:` puts it in the flash, where it stays without the card.
4. Or skip the card: build an image with `fw/test/mkimage.sh` and run the emulator with
   `--sd image`, then type `foo` in its window.

### Which part to read

* **Part 1, Writing applications**, is for a C programmer who wants to write a program
  quickly and does not want to know how the hardware works: build, console, joystick and
  serial port, graphics, files, sound, timing, and a reference table of every system call.
* **Part 2, Programming the hardware directly**, is for someone writing a game engine, an
  interpreter, a demo or bare-metal code who wants every cycle: memory map, bus timing,
  every register bit, interrupts and their cost, the SD card, link, DUART, joystick and flash protocols, and
  how to take the machine over from the BIOS.

### A note on measurements

Cycle counts marked *measured* were taken with the emulator (`emu/`), which charges the
68000's nominal instruction timings and does **not** model the slot-alignment penalty of RAM
and I/O accesses (Part 2, [The bus](#23-the-bus-and-video-time-slicing)). On the board, code and
data in RAM run up to roughly 10-25 % slower than in the emulator. Revision 2 has not been
built, so nothing here was measured on it; the figures were taken again for this revision in
the emulator, at its clock and with its firmware, except the few the text marks as rev C3's.
Counts in clocks did not change with the clock, but everything in milliseconds, in frames or
as a share of a line did.

---

# Part 1: Writing applications

## 1.1 Toolchain and build

The cross compiler is crosstool-NG GCC 15 for `m68k-unknown-elf` with newlib, configured
`--with-cpu=68000`, installed in `~/x-tools/m68k-unknown-elf` (override with
`XTOOLS=/path/to/bin`). From the top of the repository:

```
make            # gen + fw + emu + sdk
make -C sdk     # just the SDK: sdk/build/libsys.a, crt0.o, and every example as .elf and .srec
```

`make -C sdk` compiles each program with
`-m68000 -Os -Wall -Wextra -ffunction-sections -fdata-sections -I../generated -I.` (and the
integer-only `printf` of [1.3](#the-c-library)) and links it with

```
-m68000 -nostartfiles -T user.ld -Wl,--gc-sections -Wl,-n   crt0.o prog.o   -Wl,--start-group -lc -lsys -Wl,--end-group -lgcc
```

`libsys.a` holds the syscall stubs, `newlib_shim.c` (the `read`/`write`/`sbrk`/`open`...
layer newlib calls), `video.c` (`sdk/video.h`: the part of the screen that shows, see
[1.5](#the-part-of-the-screen-that-shows)), the graphics library `gfx_*.c` (`sdk/gfx.h`, see
[1.5](#the-graphics-library)), the BMP reader and scaler `bmp.c` (`sdk/bmp.h`),
the SSTV encoder `sstv_enc.c`/`sstv_play.c` (`sdk/sstv.h`, see
[1.8](#slow-scan-television)), the text editor (`sdk/edit.h`) and the recorder for the audio
input, `audioin.c` (`sdk/audioin.h`, see [1.8](#recording)). `user.ld` places everything in
one load region at `USER_BASE` (0x008000), entry point `_start`.

**Adding a program.** Put `foo.c` (or `foo.cpp`) in `sdk/examples/`, add `foo` to the `EXAMPLES` line in
`sdk/Makefile`, and run `make -C sdk`. You get `sdk/build/foo.elf` (what the monitor loads)
and `sdk/build/foo.srec` (for upload over the serial port). File names may be long (up to 63
characters with the `.ELF`), but a program named like a monitor command (`ls`, `cat`, `dir`,
`copy`...) has to be typed with its extension, `ls.elf`, because the command wins.

**Building outside the tree.** The same thing by hand, with `R` the repository and the SDK
already built:

```
X=~/x-tools/m68k-unknown-elf/bin/m68k-unknown-elf-
${X}gcc -m68000 -Os -Wall -I$R/generated -I$R/sdk -nostartfiles -T $R/sdk/user.ld \
    -L$R/sdk -L$R/sdk/build -Wl,--gc-sections -Wl,--no-warn-rwx-segments -o foo.elf \
    $R/sdk/build/crt0.o foo.c -Wl,--start-group -lc -lsys -Wl,--end-group -lgcc
```

(`-L$R/sdk` lets the linker find `../generated/user.ld`, which `user.ld` includes; `-I$R/sdk`
finds the SDK's own headers, `video.h`, `bmp.h`, `audioin.h` and the rest. This line links
newlib's full `printf`; the SDK's Makefile adds the `INT_PRINTF` definitions of
[1.3](#the-c-library).)

The SDK Makefile has no rule for assembler sources in `examples/`; put small assembler
routines in a C file with a top-level `__asm__("...")` block (Part 2 has an example) or add a
rule.

## 1.2 Running a program

### In the emulator

The emulator is the quickest way to test. Make a FAT32 image holding the program and start
the emulator with it:

```
make                                                      # also fw/build/flash.img and emu/build/m68k-emu
mkdir -p /tmp/card
cp sdk/build/foo.elf /tmp/card/FOO.ELF
sh fw/test/mkimage.sh /tmp/card/sd.img 64 /tmp/card/FOO.ELF   # 64 MB FAT32 (needs dosfstools, mtools)
make run EMUFLAGS="--sd /tmp/card/sd.img"
```

The ROM the emulator boots is `fw/build/flash.img`, the whole 1 MB flash window: the BIOS
image followed by the C: volume, which `make flash` (part of `make`; it needs dosfstools and
mtools too) builds from `flashfs/` and the SDK's example programs. `make run` is
`emu/build/m68k-emu --rom fw/build/flash.img --rom-save fw/build/flash.img $(EMUFLAGS)`:
`--rom-save` writes the window back at exit if the machine changed it, so what a session
writes to C: is still there next time. Rebuilding the BIOS or one of the volume's programs
makes `make` build a fresh `flash.img`, and C: starts over. (`fw/build/rom.bin`, the 256 KB
BIOS image alone, still boots with `--rom`, with an unformatted C:.)

The window shows the video output and is the keyboard, where monitor commands are
typed. Serial port A is the emulator's stdin/stdout: it shows the POST report and the banner,
and after that only what a program sends to `/dev/ttya`. The POST takes about 3.7 s (the RAM
test; the prompt is there 228 frames after reset, *measured*); then `C:/AUTOEXEC.CMD` prints a line and the `C:/> ` prompt appears. Type `foo`: the
monitor finds `FOO.ELF` on D:, through the search path. Keys typed during the POST are not
lost, they wait as type-ahead for the first prompt (an ESC among them skips `AUTOEXEC.CMD`
and throws the rest away). With no keyboard (`--keyboard none`) the first prompt waits a
second and a half for one to be found and comes at frame 314; with `--rp off`, an RP2354B
with no firmware in it, at frame 239 (*measured*). F12 (or Pause) is the NMI button, F11 the reset button.

Headless, for scripted tests and CI (without `--rom-save`, so a test leaves `flash.img` as it
was):

```
emu/build/m68k-emu --rom fw/build/flash.img --sd /tmp/card/sd.img --headless --frames 1500 \
    --type "foo arg1 arg2\n" --type-delay 350 --no-audio --no-stdin --text-dump /tmp/run.txt
```

`--type` types on the keyboard after `--type-delay` frames: monitor commands and a
program's keyboard input both go this way. Since keys typed during the POST are kept, the
delay need not wait for it; the examples here keep 350, which falls after it. `--serial-type`
(after `--serial-type-delay` frames; `\n` is sent as CR) feeds the serial port instead, which
only a program reading `/dev/ttya` or the monitor's `srec` command listens to. The console is
on the screen only, so `--text-dump FILE` (`-` for stdout) is how a headless run reads what
was printed: at exit it writes the console text (53x24, or 80x24 in the 640-wide mode),
decoded from framebuffer page 0 by matching each cell against the BIOS font (a cell that
matches no character, graphics for instance, shows as `?`). Only what is still on the screen
at exit is there, and a line longer than the console is wide is on two rows. stdout and
`--serial-log FILE` carry the POST report, the banner and whatever the program sends to
`/dev/ttya`. `--frames N` stops after N frames (59.92 per second). Useful debugging options:
`--exit-on-berr`, `--break ADDR`, `--trace`, `--io-trace` (every register access with a cycle stamp),
`--dump-mem ADDR LEN`, `--screenshot FILE` (the last frame as a PPM picture, 640x240),
`--audio-wav FILE` (the audio output rendered to a 48 kHz mono WAV from
cycle 0; works headless and with `--fast`, so you can check sound without a sound card),
`--audio-edge-log FILE` (every edge of the audio pin, stamped in fast clocks, two to a CPU
clock) and `--audio-in FILE.wav` (a sound file played into the audio input jack,
[1.8](#recording)). `--joy` and
`--paddle` put a joystick or paddles on the Atari port ([1.4](#joystick-and-paddles)), and
`--mouse` and the `\<m:..>` steps of `--type` are the mouse ([1.4](#the-mouse)).
`\<+KEY>` and `\<-KEY>` in `--type` hold a key down and let it go, `--keyboard none` is no
keyboard and `--rp off` an RP2354B with no firmware ([2.9](#29-keyboard-and-mouse)). See
`emu/README.md` for the full list.

Make images and cards 64 MB or larger for FAT32 (a FAT32 volume needs at least 65,525
clusters); smaller ones come out as FAT16, which also works.

### On the board

With the board switched off, copy `FOO.ELF` to the card and insert it, then type `foo` at the
prompt (or `run D:/foo.elf`); `dir D:` lists the card. The socket has no card-detect switch, so
the BIOS treats the card as fixed: change it only with the power off (see
[1.7](#17-files-and-directories)). `copy D:FOO.ELF C:` keeps the program in the flash, where
it runs from any drive and without a card; the flash already holds the SDK's example
programs (`hello`, `plasma`, `bmpview`, `tune`, `edit`, ...), BASIC and `README.TXT`. At reset the monitor runs
`C:/AUTOEXEC.CMD`, a script of monitor commands (hold ESC during the POST to skip it): a
`date` line there, for instance, asks for the time at every power-on. Without a card, type `srec` at the prompt, then send `sdk/build/foo.srec` over
the serial port (38400 8N1, `cat foo.srec > /dev/ttyUSB0`); the monitor reads the records
straight from the port, prints a summary, and `go` starts the program (with `argc` = 0). ESC, on
the keyboard or from the port, abandons the upload; other keys are ignored until it ends. In the
emulator, `--type "srec\n"` with `--serial-type "$(cat sdk/build/foo.srec)"` and a
`--serial-type-delay` that falls after the `srec` prompt does the same (at 38400 baud the
40 KB `hello.srec` takes 10.4 s, 625 frames). Piping the file into stdin from the start does
not work: it arrives during the POST, and `srec` throws away whatever was already waiting.

### What the monitor does with the command line

`run foo.elf a b c` and the shorthand `foo a b c` both call `main(argc, argv)` with
`argv[0]` = the path of the file, then the remaining words split on blanks (at most 32
arguments, 511 bytes). Double quotes group a word (`foo "two words"` gives one argument), and
an unquoted argument containing `*` or `?` is expanded by the monitor against the directory it
names before the program starts, one argument per match in directory order, quoted if the name
has a blank (`cat *.TXT` gives `cat` every text file; `foo "*.TXT"` and a pattern that matches
nothing arrive as typed). Too many matches to fit is an error, not a truncation. For `run` the path is as typed (`"foo.elf"`, relative to the current
directory, no search). For the shorthand it is where the search found the file, as an absolute
path built from the word as typed: `"C:/foo.ELF"` if it is in the current directory `C:/`,
`"D:/foo.ELF"` if it was found on the card. The search tries `WORD`, `WORD.ELF` and
`WORD.CMD` in the current directory, then in `C:/`, then in `D:/`; a word that contains a
drive or a directory (`D:foo`, `games/foo`) is tried only there. So after `D:` (switch to the
card), `bmpview foo.bmp` runs `C:/BMPVIEW.ELF` on the card's `FOO.BMP`: the program is found
on the search path, its argument is relative to the current directory. A `.CMD` file found this
way is a script ([1.10](#110-exiting-and-chaining)). Monitor commands win over programs: `ls`
is the monitor's directory listing, so the example program `LS.ELF` has to be typed as `ls.elf`.

The monitor's file commands, for reference: `C:` and `D:` switch the current drive (each
drive keeps its own current directory, and the prompt shows the current one: `C:/> `,
`D:/GAMES> `, or `D:?> ` when the drive is not mounted, no card or no FAT volume); `cd [path]`;
`dir [path or pattern]` (also `ls`; long names, sizes and `yy-mm-dd hh:mm` stamps; ESC stops
it); `cat file` (also `type`); `copy src dst` (also `cp`; `src` may contain `*` and `?`, `dst`
is a file, a directory or a drive, the copy keeps the source's stamp, ESC stops between files,
and a copy that fails, on a full volume say, leaves no partial file); `del file` (also `rm`;
wildcards allowed); `ren old new` (also `mv`; it moves within a volume); `mkdir dir`;
`rmdir dir` (empty directories only); `format C:` (asks y/N); `date [YYYY-MM-DD [HH:MM[:SS]]]`
(without an argument it shows the clock and asks for a new value, Enter keeps it); `echo
text`. Names with blanks are typed in double quotes.

The commands that set up the screen and describe the machine: `mode [320|640] [mono|color]`
chooses the console's width, 53 columns in color or 80 columns in 16 grays
([1.4](#14-the-console)); `margin [L T R B]` tells the BIOS how many pixels the display in use
hides at each edge ([1.5](#the-part-of-the-screen-that-shows)); `info` lists the firmware
version, the ROM and its checksum, RAM, both drives with their free space, the screen mode,
the margins, the clock, the serial port and the keyboard, and `info hw` the registers and
counters instead (the ID register, the BIOS's INTEN and GPIO shadows, serial overruns, the RP2354B's
version and the link's and the mouse's counters, how many erase sectors of C: have been written since reset, and what the audio input
reads: [2.8](#the-audio-input)). `help` lists the commands
in six groups, `help GROUP` and `help NAME` say more. A command that lists things (`dir`,
`cat`, `help`, `info`, `history`, `md`, `regs`, `sd`) pauses when it has filled the screen: a
key goes on, ESC stops it. The pause is for a person at the prompt only; there is none in a
script or while a program runs.

The prompt has a line editor: Left/Right, Home/End, Backspace and Delete anywhere, Ctrl-K/U/W
kills, Up/Down through the last 32 lines (`history` lists them), and Tab completion: the first
word completes against the monitor's commands and the programs and scripts on the search path,
later words against file and directory names in the directory typed so far; one Tab inserts the
only match or the longest common prefix, a second Tab lists the choices.

## 1.3 The runtime model

### Memory

```
0x000000  vector table (1 KB)                 \  BIOS: do not touch
0x000400  BIOS data, supervisor stack to 0x8000 /
0x008000  your program: .text .rodata .data .bss  <- ELF loaded here, entry _start
          heap (malloc/sbrk) grows up from the end of .bss
          ...
0x0D6800  top of heap (user_end - 16 KB)
          user stack, 16 KB reserve, grows down; argv strings at the very top
0x0DA800  framebuffer page 1 (75 KB) - free RAM if you do not double buffer
0x0ED400  framebuffer page 0 (75 KB) - the text console, shown after reset
0x100000  end of RAM
```

The program, its `.bss` and its heap share 842 KB (0x008000-0x0DA7FF). `sbrk` stops 16 KB
below the top of that region; the stack is not checked, so deep recursion past 16 KB runs
into the heap silently. Page 1 (0x0DA800-0x0ED3FF) is ordinary RAM when you do not use it for
graphics; the loader will not put ELF segments there, but you can point at it:
`sys_mem_info()` reports `user_end_without_fb1` = 0x0ED400.

### The C library

* `printf`, `puts`, `putchar`, `fprintf(stderr, ...)`: go to the console, the text screen on
  video page 0 (not to the serial port, [1.4](#14-the-console)). **The SDK Makefile builds
  with the integer-only printf** (`-Dprintf=iprintf` and so on, `INT_PRINTF`), which saves
  about 21 KB a program: `%d`, `%u`, `%x`, `%s`, `%c` and their widths work, `%f`/`%e`/`%g` do
  not. Add the program's name to `FLOAT_PRINTF` in `sdk/Makefile` to get newlib's full
  `printf`; `float` and `double` arithmetic works either way. `stdout` is line buffered;
  call `fflush(stdout)` before waiting for input after a prompt that has no newline.
* `fgets(buf, n, stdin)`, `scanf`, `getchar()`: read the keyboard through a small line
  editor (echo on the screen, Backspace) in the shim; the line ends with Enter.
* `malloc`/`free`/`realloc`/`calloc`: newlib's allocator on top of `sbrk`.
* `fopen`/`fread`/`fwrite`/`fseek`/`fclose`, `open`/`read`/`write`/`lseek`/`close`,
  `stat`/`fstat`, `remove`/`unlink`, `mkdir`, `rmdir`, `chdir`, `getcwd`: files and directories
  on C: and D: (see [Files](#17-files-and-directories)), and the serial port as `/dev/ttya`
  ([1.4](#serial-port-a-is-yours-devttya)), and `rename`.
* `clock()`, `times()`: count from boot, derived from the VBLANK tick counter and the real
  frame length (912 x 262 clocks, 59.92 Hz). They count milliseconds, matching newlib's
  `CLOCKS_PER_SEC` of 1000, so `clock() / CLOCKS_PER_SEC` is seconds. They advance in whole
  frames (16.7 ms steps), so for game timing `sys_ticks()` is just as good and cheaper.
* `time()`, `gettimeofday()`: the BIOS clock ([1.6](#16-timing)), seconds since 1970, once
  the monitor's `date` command or a program has set it; until then they count from boot as
  `clock()` does. `tv_usec` comes from the frame counter, in whole frames, and is not in step
  with the clock's seconds, so the pair can step back by up to a second: time intervals with
  `clock()` or `sys_ticks()`. `settimeofday()` sets the clock. `localtime()`, `gmtime()`, `mktime()` and
  `strftime()` work on top of them; there is no time zone (newlib's `TZ` is not set), so treat
  the clock as local time and use `gmtime()`, which does no zone arithmetic.
* Floating point works but is **software emulated** (libgcc soft-float): *measured* about
  3,100 clocks (0.22 ms) for a single-precision multiply-add and about 6,900 clocks (0.48 ms)
  for double precision (1.5 x 2.25 + 0.5; the time depends on the operands). Use fixed point
  in anything that has to be fast. `printf("%f")` (in a program built with the full `printf`,
  above) and `libm` work.
* **`memcpy` and `memmove` are the SDK's, not newlib's.** `crt0.o` carries the BIOS's
  routines (`fw/memops.S`), which move long words when the two pointers are both even or
  both odd and bytes otherwise, at any length. A page of 76,800 bytes takes 1.8 frames the
  first way and 7 frames the second (*measured*), so give a page-sized buffer an even
  address: an array of `uint32_t`, or `__attribute__((aligned(2)))`. They are there
  because newlib's `memcpy` for the 68000 is wrong for long copies: it copies bytes when
  either pointer is off a multiple of 4 and counts them with a 16-bit `dbf`, so such a copy
  of 65,536 bytes or more moved only the length modulo 65,536 (11,264 of a page's 76,800,
  *measured*). A program linked as in [1.1](#11-toolchain-and-build), with `crt0.o` first, gets
  the SDK's; `tests/memops` checks them at every alignment. `memset` is newlib's and is
  right.
* Not available: `fork`/`exec*` (use `sys_exec`), signals, environment variables.
* Static constructors and destructors run: `__attribute__((constructor))` functions and the
  constructors of C++ static objects before `main` (those with a priority first, lowest
  number first, then the rest in link order), and at `exit()` or on return from `main` the
  `atexit` handlers and the objects' destructors in the reverse order of their registration,
  then the `__attribute__((destructor))` functions. They run in user mode like the rest of
  the program, so they may print and open files. `sys_exit()` and `_exit()` skip the
  destructors. `sdk/examples/ctors.cpp` prints the order.
* C++ works without its library: put `foo.cpp` in `sdk/examples/` and it is compiled with
  `-fno-exceptions -fno-rtti -fno-threadsafe-statics` and linked like a C program. Classes,
  templates, virtual functions and static objects are fine; `new`/`delete` and the standard
  library need `-lstdc++` added in front of `-lc` on the link line, and there are no
  exceptions. See `sdk/README.md`.

### User mode

The program runs in the 68000's user mode. It cannot change the interrupt mask or execute
privileged instructions (`move` to SR, `andi/ori/eori` to SR, `rte`, `stop`, `reset`,
`move` to/from USP); trying gives a privilege-violation exception, and the BIOS prints the
registers and returns to the monitor. Reading SR (`move sr,dn`) and writing the condition
codes are allowed. Everything else about the machine is *not* protected: the hardware does not
look at the 68000's function codes, so a user program can read and write all of RAM, the I/O
registers and even the flash. Part 1 sticks to system calls; Part 2 explains how to use the
hardware directly and what to watch out for.

### Crashes

A bus error (any access outside the mapped regions), an address error (a word or long access
at an odd address, for example through a cast `uint16_t *` pointing at an odd byte), an
illegal instruction or a privilege violation stops the program: the BIOS prints the exception
name, PC, SR and all registers, and the monitor prompt comes back. `regs` prints them again.
The NMI button does the same at any time (that is how you break out of a hung program).

## 1.4 The console

The console is a text screen drawn on framebuffer page 0, and the keyboard. It has two
widths, which the monitor's `mode` command or a program (`sys_video_mode`,
[1.5](#the-two-video-modes)) chooses:

| mode | cells | font | colors |
|---|---|---|---|
| 320 (after reset) | 53 x 24 | 6x10, the public-domain X11 misc-fixed `6x10` | white on deep blue |
| 640 | 80 x 24 | 8x10, Schumacher Clean Bold from the same X11 collection | 16 grays: luminance 15 on 1 |

With a margin set ([1.5](#the-part-of-the-screen-that-shows)) there are fewer cells: the
console takes as many whole cells as fit in the part of the page that shows, down to 40 x 20.
So ask, do not assume: `sys_con_info` gives the columns and rows in force.

The serial port is not part of the console: the
BIOS sends its POST report and banner to serial port A as well as to the screen and then lets
go of the port, so the monitor, crash reports, `[exit n]` and everything a program prints
appear on the screen only, and console input comes from the keyboard only. The port is the
program's ([below](#serial-port-a-is-yours-devttya)). Characters the screen understands:
printable ASCII, `\n` (new line), `\r`, `\b` (cursor left, not destructive), `\t` (to the
next multiple of 8 columns). Other control characters are dropped, so ANSI escape sequences
are *not* interpreted. At the bottom the screen scrolls (a 74 KB move, about 34 ms).

Printing costs about 3,200 clocks a character in a string (`sys_write`, `sys_puts`,
`printf`) and 3,600 one at a time through `sys_putchar` (*measured*: 3,900 characters, 39 to a
line, in 53 and 59 frames; 51 and 57 in the 640-wide mode), about 4,000-4,500 characters per
second, plus 34 ms for each scroll (*measured* 100 scrolls in 205 frames). A full screen of
text takes about 0.3 s at 53 columns and 0.4 s at 80. For fast text
in a game, draw your own glyphs into the framebuffer.

| call | what it does |
|---|---|
| `sys_putchar(c)` / `sys_puts(s)` | print a character / NUL-terminated string (no newline added) |
| `sys_con_clear()` | clear page 0, cursor to 0,0 |
| `sys_con_set_cursor(x, y)` | move the cursor; `x` and `y` inside the columns and rows in force (0..52 and 0..23 after reset), otherwise `E_INVAL` |
| `sys_con_info(&ci)` | `ci.cols`, `ci.rows` (53 and 24 after reset, 80 and 24 in the 640-wide mode, fewer with a margin), `ci.cursor_x`, `ci.cursor_y` |
| `sys_con_layout(&cl)` | where the cells are on the page: `cl.x`, `cl.y` of the top left pixel of cell (0, 0) and `cl.cell_width`, `cl.cell_height`, in pixels of the mode in use (6 x 10 or 8 x 10) |

The text colors cannot be changed through the ABI, and the block cursor is hidden while a
program runs. The BIOS keeps a copy of the console's text, 80 columns wide, and repaints the
page from it when the mode or the margins change, so what a program printed survives a change
of width (a line longer than the new width is cut off at the right on the screen). What a
program drew on page 0 itself does not survive it. `sys_con_layout` is for a program that
draws text of its own in the console's place, as the editor does.

### Keyboard input as characters

Console input is the keyboard only. Bytes that arrive on the serial port wait in a ring
of their own for a program that reads `/dev/ttya` or calls `sys_serial_getc`.

* `sys_getchar()` waits for a character; `sys_pollchar()` returns -1 if there is none.
* The keyboard is decoded with a US layout, Shift, Caps Lock and Ctrl. Enter gives `'\r'`,
  Backspace 0x08, Tab, Esc 0x1B, Ctrl+letter 0x01-0x1A. The keypad types digits whatever
  Num Lock says.
* A key held down repeats: again after half a second, then twenty times a second, unless
  the two times have been changed (`keyrate` at the prompt, or `sys_key_repeat`,
  [below](#the-repeat-of-a-held-key)). The BIOS does this, not the keyboard
  ([2.9](#the-bios-decoder)).
* Cursor and function keys arrive as VT100/xterm escape sequences: arrows `ESC [ A/B/C/D`
  (up, down, right, left), Home/End `ESC [ H` / `ESC [ F`, Insert/Delete/PgUp/PgDn
  `ESC [ 2~` `3~` `5~` `6~`, F1-F4 `ESC O P`..`S`, F5-F12 `ESC [ 15~ 17~ 18~ 19~ 20~ 21~ 23~ 24~`.
* Through stdio (`fgets(stdin)`, `getchar()`), input is line edited and echoed on the screen.

### Keyboard input as key events (for games)

`sys_key_event()` returns the next raw keyboard event, or -1. Bits 7..0 are the key's code,
bit 8 (`KEY_RELEASE`, 256) is set for a release, and bit 9 (`KEY_EXTENDED`, 512) for the keys
of the second group (arrows, right Ctrl/Alt, Insert/Delete/Home/End/PgUp/PgDn, keypad Enter
and /, the GUI and Menu keys, PrtSc). The codes are those of PS/2 scan code set 2, where the
second group had an `E0` byte before it: the machine's first keyboards sent them, and the
BIOS now makes the same codes from the USB keyboard's key numbers, so a program written for
them needs no change ([2.9](#the-bios-decoder) has how, and `fw/keys.c` the whole table).
Holding a key down repeats its press event without releases, after 30 frames and then every
3 unless the setting has been changed ([below](#the-repeat-of-a-held-key)); Shift, Ctrl,
Alt, the GUI keys and the three lock keys do not repeat. Pause has no code.

| key | event | key | event |
|---|---|---|---|
| Esc | 0x076 | Enter | 0x05A |
| Space | 0x029 | Backspace | 0x066 |
| Left Shift / Right Shift | 0x012 / 0x059 | Left Ctrl / Right Ctrl | 0x014 / 0x214 |
| Up / Down | 0x275 / 0x272 | Left / Right | 0x26B / 0x274 |
| W A S D | 0x01D 0x01C 0x01B 0x023 | Z X | 0x01A 0x022 |
| F1 F2 F3 F4 | 0x005 0x006 0x004 0x00C | 1 2 3 | 0x016 0x01E 0x026 |

(Add 0x100 for the release.) The character queue and the event queue are filled from the same
keystrokes independently: a game that only reads events leaves characters behind, and the
monitor would read them as a command after the program exits. Drain them before exiting with
`while (sys_pollchar() >= 0) ;`. The event queue holds 64 events and drops new ones when full;
the character queue holds 256 bytes.

```c
/* keys.c: show raw key events until Esc is released. */
#include <stdio.h>
#include "syscalls.h"

int main(void)
{
    printf("press keys, Esc quits\n");
    while (sys_key_event() >= 0) ;             /* drop stale events */
    for (;;) {
        int ev = sys_key_event();
        if (ev < 0) continue;                   /* nothing yet: poll again */
        printf("%s%s %02x\n",
               (ev & KEY_RELEASE) ? "up  " : "down",
               (ev & KEY_EXTENDED) ? " E0" : "   ",
               ev & 0xFF);
        if (ev == (KEY_RELEASE | 0x76)) break;  /* Esc released */
    }
    while (sys_pollchar() >= 0) ;               /* keep typed chars out of the monitor */
    return 0;
}
```

Typed `a`, the up arrow, and Z held for a second, it prints `down    1c`, `up      1c`,
`down E0 75`, `up   E0 75`, then `down    1a` twelve times (the press and eleven repeats)
and `up      1a` (*measured*, with `\<+z>\p\p\<-z>` in the emulator's `--type` and the
repeat as the machine starts with it).

For "is this key held" in a game loop, keep a table: `held[ev & 0x2FF] = !(ev & KEY_RELEASE)`
for every event read (masking with 0x2FF drops the release bit and keeps the `E0` bit), with
`held` sized 0x300.

### The repeat of a held key

The repeat has two times, both in frames (sixtieths of a second): how long a key is held
before it first repeats, and how long from one repeat to the next. They are
`KEY_REPEAT_DELAY` (30) and `KEY_REPEAT_EVERY` (3) after a reset, and one call reads and
sets them:

| call | what it does |
|---|---|
| `sys_key_repeat(delay, every)` | set both: `delay` 1 to `KEY_REPEAT_MAX` (255), or 0 for no repeat at all; `every` 1 to 255. Returns the setting from before as `delay * 256 + every` |
| `sys_key_repeat(-1, -1)` | only read it: a negative value leaves that one as it is |

A value above 255, or an `every` of 0, gives `E_INVAL` and changes nothing. A key that is
repeating when the call is made takes a new interval after its next repeat, and stops if
the repeat was turned off.

The setting is the machine's, not the program's: it is not put back when the program ends,
and the monitor and every program after it have it until the reset button or the power
switch. That is what the program `keyrate` (`sdk/examples/keyrate.c`, on C:) relies on:
`keyrate 250 30` at the prompt, or as a line of `AUTOEXEC.CMD`, sets a quarter of a second
and thirty a second, `keyrate off` no repeat, `keyrate default` the reset values, and
`keyrate` alone prints the setting. It takes thousandths of a second and repeats a second,
rounds each to whole frames and prints what the machine will do. A program should
therefore not assume half a second and twenty a second, and one that changes the setting
for its own use puts the old one back before it ends:

```c
/* norepeat.c: count key presses with the repeat off, and put the setting back. */
#include <stdio.h>
#include "syscalls.h"

int main(void)
{
    int old = sys_key_repeat(0, -1);            /* no repeat; the interval stays */
    int n = 0;
    printf("hold a key down, Esc quits\n");
    while (sys_key_event() >= 0) ;              /* drop stale events */
    for (;;) {
        int ev = sys_key_event();
        if (ev < 0) continue;
        if (ev == (KEY_RELEASE | 0x76)) break;  /* Esc released */
        if (!(ev & KEY_RELEASE)) printf("press %d\n", ++n);
    }
    if (old >= 0) sys_key_repeat(old >> 8, old & 0xFF);     /* as it was */
    while (sys_pollchar() >= 0) ;
    return 0;
}
```

Run after `keyrate 250 30`, with Z and then X each held for a second and then Esc, it
prints `press 1`, `press 2` and `press 3` (the third is Esc), and `keyrate` afterwards
says `Keys repeat after 0.25 s, then 30 times a second.` (*measured*). The test of `old`
is for a BIOS from before the call, which answers `E_NOSYS`. A program that leaves by a
fault or by the NMI button does not get to put the setting back; `keyrate default` does.

### Joystick and paddles

The board has an Atari-style DE-9 port, J12. It takes a joystick (four
direction switches and a fire button) or a pair of paddles (a pot and a button each), and two
system calls read it:

| call | what it does |
|---|---|
| `sys_joystick()` | the switches as a mask, a bit set while its switch is closed: `JOY_UP` 1, `JOY_DOWN` 2, `JOY_LEFT` 4, `JOY_RIGHT` 8, `JOY_FIRE` 16 |
| `sys_paddles(&p)` | the paddle positions measured in the last complete frame, into a `struct paddles`; switches measuring on the first time. 0, or `E_FAULT` |
| `sys_paddles(NULL)` | switch measuring off; 0 |

`sys_joystick` is one read of the DUART's input port, inverted and masked: nothing to switch
on, no queue and no events. Read it once a frame, after `sys_wait_vblank()`, and compare
with the previous frame's mask to find presses (`now & ~before`).

`struct paddles` is four `uint32_t`: `a` and `b`, the positions 0..`PADDLE_FULL` (1023);
`valid`, with `PADDLE_A_VALID` (1) and `PADDLE_B_VALID` (2) set for the paddles whose
measurement ended within the frame; and `frame`, the `sys_ticks()` value when that frame's
measurement was collected. Measuring is off until the first `sys_paddles` call, which switches
it on and returns `valid` 0 (with `a` and `b` 1023); from then on the BIOS measures both
paddles once a frame from the VBLANK interrupt, so real values appear one or two frames later.
Each further call only copies the latest result. A position is the time the paddle's
capacitor takes to charge, with 1023 at the nominal full scale of 12 ms
(`PADDLE_FULL_SCALE_US`); a longer time reads 1023, and a paddle whose capacitor has not
charged by the next VBLANK (one at the end of its travel, or none plugged in) reads 1023 with
its valid bit clear. The range a real paddle covers depends on its pot and on the gate's
threshold, so scale from the smallest and largest values seen rather than trusting 0 and
1023 (in the emulator, `--paddle 0,1023` reads 5 and 1023, *measured*). `sys_paddles(NULL)`
switches measuring off, and so does the end of the program (`sys_exit`, `sys_exec`, or a
crash).

**The lines are shared.** Besides its two pot pins the port has five signal lines, so the
paddles reuse two of them: paddle A's end of charge pulls the up line low, paddle B's the down
line; paddle A's button is the right switch (pin 4) and paddle B's the left (pin 3). A
joystick has no pots and a
paddle has no up or down switch, so each works on its own, but:

* With paddles plugged in, `JOY_UP` and `JOY_DOWN` mean nothing (while measuring they show
  whether each capacitor has charged yet in this frame); use `JOY_LEFT` and `JOY_RIGHT`, the
  buttons.
* With a joystick plugged in and measuring on, pushing it up or down is taken for a paddle: the
  switch closing ends a "charge" at that moment and gives one reading, and a switch held closed
  reads as no paddle (`--joy up` gives `a` 1023 with `PADDLE_A_VALID` clear, *measured*).
  `sys_joystick` still reports the directions correctly.
* While measuring is on, the BIOS owns the DUART's counter/timer and ACR, and needs `IMR_IPC`
  ([2.11](#the-input-and-output-ports)): a program that uses the counter/timer itself must not
  use the paddles.

Measuring costs about 430 clocks a frame with nothing plugged in and 3,500 with two paddles,
0.2 % and 1.5 % of the CPU (*measured* in the emulator on rev C3; the code is unchanged): the VBLANK pass, and with paddles
three level-3 interrupts a frame, one for the discharge and one for each paddle's end of
charge. A program that accepts either controller calls `sys_paddles`
for a few frames and counts the frames with a `valid` bit: paddles set one every frame (unless
both are at the end of their travel), a joystick at most once each time it is pushed up or
down. If none turn up, `sys_paddles(NULL)` gives the timer and the time back:

```c
/* stick.c: report what is on the Atari port until a key is pressed. */
#include <stdio.h>
#include "syscalls.h"

int main(void)
{
    struct paddles p;
    int seen = 0;
    sys_paddles(&p);                            /* switch measuring on (this result is valid 0) */
    for (int i = 0; i < 8; i++) {               /* paddles report every frame; a joystick */
        sys_wait_vblank();                      /* pushed up or down, once at most */
        sys_paddles(&p);
        if (p.valid) seen++;
    }
    int paddles = seen >= 4;
    if (!paddles) sys_paddles(NULL);            /* a joystick: give the timer and the CPU back */
    printf("%s (any key quits)\n", paddles ? "paddles" : "joystick");
    int last_j = -1, last_a = -100;
    while (sys_pollchar() < 0) {
        sys_wait_vblank();
        int j = sys_joystick();
        if (!paddles) {
            if (j != last_j)
                printf("%s%s%s%s%s\n", (j & JOY_UP) ? " up" : "", (j & JOY_DOWN) ? " down" : "",
                       (j & JOY_LEFT) ? " left" : "", (j & JOY_RIGHT) ? " right" : "",
                       (j & JOY_FIRE) ? " fire" : "");
        } else {
            sys_paddles(&p);
            j &= JOY_LEFT | JOY_RIGHT;          /* the paddle buttons; up and down carry the pots */
            int a = (int)p.a;
            if (j != last_j || a > last_a + 4 || a < last_a - 4) {
                printf("A %4d B %4lu%s%s\n", a, (unsigned long)p.b,
                       (j & JOY_LEFT) ? " left" : "", (j & JOY_RIGHT) ? " right" : "");
                last_a = a;
            }
        }
        last_j = j;
    }
    while (sys_pollchar() >= 0) ;
    return 0;                                   /* exit switches measuring off */
}
```

In the emulator, `--joy LIST` holds switches (`up`, `down`, `left`, `right`, `fire`, comma
separated), `--paddle A,B` plugs in paddles at those positions (0..1023), `--paddle pad` takes
the positions from a game controller's triggers, and with a window the first game controller
drives the switches (d-pad or left stick, any face button for fire). The emulator looks at the
lines once per video line, so its paddles resolve 64 us, 0.5 % of full scale (a reading
moves by a count from one frame to the next). `stick` prints
`paddles` and `A  304 B  706 left` with `--joy fire,left --paddle 300,700`, and `joystick` and
` up fire` with `--joy up,fire` (*measured*). `sdk/examples/joytest.c` (`joytest` at the
prompt; `joytest -j` reads the joystick only and leaves measuring off) prints the mask and
both paddles six times a second: `--L-F   A  303  B  705` with the first options.

### The mouse

A USB mouse goes in either of the two USB sockets. The RP2354B finds it, tells the BIOS it
is there, and from then on sends what it does ([2.9](#the-mouse-on-the-link)); the BIOS
keeps a queue of those reports. Two calls read the queue, into the same structure:

| call | what it does |
|---|---|
| `sys_mouse(&m)` | everything the mouse has done since the last call, added up. Returns the number of reports that went into the sum, 0 if the mouse has not moved |
| `sys_mouse_next(&m)` | the oldest report still waiting, by itself. Returns 1, or 0 when there is none |

Both return `E_NODEV`, with the structure zeroed, while there is no mouse, and `E_FAULT`
for a bad pointer. `struct mouse` is eight 32-bit fields:

| field | |
|---|---|
| `dx`, `dy` | counts moved, signed: right and down are positive. How far a count is on the desk depends on the mouse: `MOUSE_COUNTS_PER_MM` (4) to the millimeter for one of 100 counts to the inch, the old standard, and several times finer for most mice sold now |
| `wheel` | notches the wheel turned, signed: toward the user is positive (the direction that scrolls a page down) |
| `buttons` | `MOUSE_LEFT` 1, `MOUSE_RIGHT` 2, `MOUSE_MIDDLE` 4: the buttons held down after the report, or now if there was none |
| `pressed`, `released` | the buttons that went down, and that came up, in what was taken |
| `tick` | the `sys_ticks` value when the report arrived (the newest, for `sys_mouse`), or the present one if there was none |
| `flags` | `MOUSE_WHEEL` 1: the mouse has a wheel. `MOUSE_OVERRUN` 2: see below |

**A report** is what reaches the BIOS when something has changed: how far the mouse moved
since the last report, the buttons, and the wheel. The RP2354B adds up what the mouse tells
it and sends at most `MOUSE_RATE` (60) reports a second, one a frame, and none for a mouse
at rest. There is no pointer in the BIOS and
nothing is drawn: a program keeps a position of its own, adds `dx` and `dy` to it, and
keeps it on the screen. One count to a pixel suits the 320-wide mode, down and across; in
the 640-wide mode a pixel is half as wide, so use two pixels a count across. The graphics
library has this ready made: `gfx_pointer_mouse` takes a report, moves a pointer it keeps
inside a surface's clip rectangle, and draws it as a sprite
([The graphics library](#the-graphics-library), "A pointer"). `sdk/examples/mousetest.c`
does the same by hand in a page of code, which is the place to look for how it works.

**Which call.** A program that only wants to know where the pointer is now, once a frame,
calls `sys_mouse` and uses the sum. `pressed` and `released` are there so that a click
shorter than the program's loop is not missed: a button that went down and came up between
two calls shows in both. A program that draws, or that cares where on the screen a button
changed, takes the reports one at a time with `sys_mouse_next` until it returns 0. It then
gets a point for every report, in order, with each press and release at the position the
pointer had when it happened, even when a pass of its loop took several frames:

```c
/* point.c: follow the mouse and say where the left button went down and came up.
 * Any key quits. */
#include <stdio.h>
#include "syscalls.h"

int main(void)
{
    struct mouse m;
    int x = 160, y = 120;                           /* a pointer of our own, on a 320 x 240 page */
    if (sys_mouse(&m) == E_NODEV) { printf("no mouse\n"); return 1; }
    printf("press the left button; any key quits\n");
    while (sys_pollchar() < 0) {
        sys_wait_vblank();
        while (sys_mouse_next(&m) == 1) {           /* every report since last frame, oldest first */
            x += m.dx; if (x < 0) x = 0; if (x > 319) x = 319;
            y += m.dy; if (y < 0) y = 0; if (y > 239) y = 239;
            if (m.pressed & MOUSE_LEFT) printf("down at %d, %d\n", x, y);
            if (m.released & MOUSE_LEFT) printf("up at %d, %d\n", x, y);
        }
    }
    return 0;
}
```

Moved 60 left and 20 up, pressed, moved 60 right and 20 down in two steps and let go, it
prints `down at 100, 100` and `up at 160, 120` (*measured*). The two calls take from the
same queue and may be mixed.

**The queue** holds `MOUSE_QUEUE` (64) reports, a second of steady movement. When it is full
the BIOS adds each new report into the newest entry and marks that entry `MOUSE_OVERRUN`:
the total movement and the buttons that changed are still right, and what is lost is the
shape of the path within that one entry. A program more than a second behind the mouse
therefore draws a straight line where the hand drew a curve, and loses nothing else. The
BIOS empties the queue when a program starts, so nothing the mouse did at the prompt is
seen; `buttons` is right from the first call all the same, since it is the buttons as they
are.

**No mouse.** `E_NODEV` means the RP2354B has not said there is one: none is plugged in, or
it has not been found yet, which for a USB device can take a second after it gets power. A
mouse plugged in while a program runs is found by itself, so a program that needs one can
go on asking. A mouse pulled out is reported too, and the calls return `E_NODEV` again; if
a button was down, the queue first gets a report that lets it go, so a program is not left
in the middle of a drag. (In the emulator the keyboard is found 0.5 s and the mouse 0.7 s
after power-on, both during the POST, so a program run from `AUTOEXEC.CMD` has its mouse.
How long a real mouse takes is not known: no board exists.)

**What it costs.** A report is a message of four bytes, each an interrupt at level 2. A
mouse in steady motion took 1.5 % of the processor in the emulator, at 50 reports a second
(*measured*: a counting loop ran 52,006 times in two seconds against 52,773 with the mouse
at rest, the same with and without a wheel), and a mouse at rest takes nothing.

In the emulator the mouse is the host's: click in the window to give it to the board and
press Ctrl+Alt+G to take it back. `--mouse plain` is a mouse without a wheel and `--mouse
none` is no mouse. For a run without a window, `--type` takes steps of the mouse among
its keys: `\<m:DX,DY>` moves it by counts, `\<m:+l>` and `\<m:-l>` press and let go of the
left button (`r` and `m` are the others), and `\<m:wN>` turns the wheel N notches. Each step
takes 20 ms, so each is a report of its own (a move of more than 255 counts is two). `mousetest` at the prompt prints a line when
something changes, `x 170 y 115  L--  wheel 0  reports 2` after `\<m:10,-5>\<m:+l>`
(*measured*), and `mousetest -p` shows a pointer that draws while the left button is held.

### Serial port A is yours: `/dev/ttya`

After the banner nothing in the BIOS reads or writes serial port A (the 6-pin FTDI header,
38400 8N1) except the monitor's `srec` command while it runs, and nothing gives the port back
to the console. A program can use it as it likes: to talk to a host, as a second terminal, or
as the console of an operating-system personality (a CP/M-68K-style system, say, whose
programs expect a terminal of their own), while the BIOS's own console stays on the
screen. The receive interrupt runs all the time, so input is not lost while the program is
busy: bytes wait in a 512-byte ring, and the newest are dropped once 511 are waiting. The ring
is not emptied between programs; `while (sys_serial_getc() >= 0) ;` discards old input.

The port is a device file: `fopen("/dev/ttya", ...)`, `open()` or `sys_open(O_RDWR,
"/dev/ttya")` opens it, with or without a card.

* `O_RDONLY`, `O_WRONLY` and `O_RDWR` are honored (`E_BADF` for the wrong direction);
  `O_CREAT`, `O_TRUNC` and `O_APPEND` are ignored, so `"w"` and `"r+"` both work.
* `read` waits for the first byte, then returns whatever else is already in the ring, up to
  `len`: the same shape as fd 0.
* `write` sends the bytes raw, without turning `\n` into CR LF (send `"\r\n"` yourself), and
  waits for the transmitter: 260 us a byte, so a 40-character line takes 10 ms.
* There is no echo, no line editing and no flow control (CTS and RTS are not connected).
  `lseek`, and so `fseek`, is `E_INVAL`.
* The descriptor takes one of the 8 slots shared with files, stays open through the card
  errors that close files, and is closed at exit.

Through stdio, a `/dev/ttya` stream is **line buffered**: the SDK's `fstat` reports a device
descriptor as a character device and `isatty` says yes, so newlib sends each line when the
`\n` is written (*measured*: a `"\r\n"` line reaches the port without a flush, text after it
waits). Call `fflush` after a prompt that has no newline. Use one stream for each direction, as
below: a single `"r+"` stream needs an `fseek` between reading and
writing, which a device cannot do. Without a descriptor, `sys_serial_putc` sends one raw byte
and `sys_serial_getc` takes the next byte from the ring, or -1 at once if there is none, which
is the way to poll the port.

```c
/* ttyecho.c: a line service on serial port A through stdio. */
#include <stdio.h>
#include <string.h>

int main(void)
{
    FILE *in = fopen("/dev/ttya", "r");         /* one stream each way: no fseek needed */
    FILE *out = fopen("/dev/ttya", "w");        /* between reading and writing */
    if (!in || !out) { perror("/dev/ttya"); return 1; }
    printf("serial A: send \"bye\" to stop\n");
    fprintf(out, "\r\nother-m68k: type a line\r\n> ");
    char line[64];
    unsigned n = 0;
    for (;;) {
        fflush(out);                            /* the prompt and the echo have no newline */
        int c = fgetc(in);                      /* waits for the next byte; no echo, no editing */
        if (c == EOF) break;
        if (c == '\n') continue;                /* Enter sends CR, or CR LF */
        if (c == '\r') {
            line[n] = 0;
            n = 0;
            printf("remote: %s\n", line);       /* to the screen */
            if (!strcmp(line, "bye")) break;
            fprintf(out, "\r\n%u characters\r\n> ", (unsigned)strlen(line));
        } else if ((c == 0x08 || c == 0x7F) && n > 0) {
            n--;
            fputs("\b \b", out);                /* rub out on the terminal */
        } else if (c >= ' ' && c < 0x7F && n < sizeof line - 1) {
            line[n++] = (char)c;
            fputc(c, out);                      /* echo: the port does none */
        }
    }
    fprintf(out, "\r\nbye\r\n");
    fclose(out);
    fclose(in);
    return 0;
}
```

The screen shows `remote:` and each line received; the terminal at the other end gets the
prompt, its own typing echoed and the length of each line. In the emulator, the headless
command of [1.2](#in-the-emulator) with `--type "ttyecho\n" --type-delay 350 --serial-type
"hello\nbye\n" --serial-type-delay 600 --frames 900 --text-dump -` prints `remote: hello`
and `remote: bye` from the screen, and stdout before them has the other side of the
conversation (`5 characters`); in a window, the shell that started the emulator is the
terminal. On the board, any terminal program on the FTDI port does
(`picocom -b 38400 /dev/ttyUSB0`).

`sdk/examples/term.c` (`term` at the prompt, `TERM.ELF` on C:) uses the raw calls: it
opens `/dev/ttya` with `sys_open`, sends a greeting, then copies keys (`sys_pollchar`) to the
port and bytes from the port (`sys_serial_getc`) to the screen until ESC is pressed, which makes
the board a small terminal for whatever is at the other end. An operating-system personality
works the other way round: it opens `/dev/ttya` once at start-up and uses it as its console,
reading its commands from the port and writing its output there, and leaves the BIOS console
on the screen.

## 1.5 Graphics the easy way

The screen is 320x240 pixels, **one byte per pixel**, row after row, 320 bytes per row,
no padding. A byte is a hue, a saturation bit and a luminance:

```
bit  7 6 5   4   3 2 1 0
     h h h   s   l l l l
```

`HSL(h, s, l)` in `hw.h` packs them: `h` 0..7 is the hue, `s` 1 switches the color on and 0
leaves a gray, `l` 0..15 is the luminance. `HSL(0, 0, 0)` = 0x00 is black, `HSL(0, 0, 15)` =
0x0F white, `HSL(0, 0, 8)` a mid gray; with `s` = 0 the hue bits do nothing. The hues, as an
ideal NTSC set would show them (the model is `generated/palette.h`; no board exists to look
at):

| hue | | hue | |
|---|---|---|---|
| 0 | yellow-green | 4 | violet-blue |
| 1 | green | 5 | purple |
| 2 | blue-green | 6 | rose |
| 3 | sky blue | 7 | orange |

That is 16 grays and 16 shades of each of 8 hues, 144 colors. A color is a gray with a fixed,
modest amount of hue laid over it (the chroma is 0.30 of white at every luminance), so the
colors are pale: there is a rose and an orange but no strong red, and the darkest and
brightest shades of a hue are close to black and white. `palette.h` has the red, green and
blue the model gives each of the 256 bytes (`video_rgb`) and the nearest byte to a color
(`video_nearest`), for a program that starts from RGB; `bmp.c` and the SSTV encoder use
them. Pixel (x, y) of a page is at `page + y * 320 + x`.

There are two pages. Page 0 (0x0ED400) is the text console and is shown after reset; page 1
(0x0DA800) is free. `sys_video_info(&vi)` fills in:

| field | value |
|---|---|
| `width`, `height`, `bpp`, `bytes_per_line` | 320, 240, 8, 320; in the 640-wide mode 640, 240, 4, 320 ([below](#the-two-video-modes)) |
| `page_addr[0]`, `page_addr[1]` | 0x0ED400, 0x0DA800 |
| `current_page` | the page last selected with `sys_video_set_page` |
| `standard` | `VIDEO_STD_NTSC` (0), always |

`sys_video_set_page(p)` selects the page that is displayed; the switch happens at the start of
the next frame, never in the middle of one. `sys_wait_vblank()` waits for the next vertical
blanking interrupt (once per frame, 59.92 Hz; it fires 3 lines after the last visible line, and
the next frame starts 19 lines, about 1.2 ms, later).

**Double buffering** without tearing: draw into the page that is not shown, select it,
wait for VBLANK, then the old page is yours to draw the next frame into. The flip itself always
takes effect at a frame boundary; waiting for VBLANK guarantees the previous page is no longer
being displayed before you overwrite it.

Writing to page 0 draws over the console, and console output (`printf`) keeps drawing on page
0 even while page 1 is displayed. When you exit, the BIOS selects page 0 again; call
`sys_con_clear()` first if you drew on it.

A complete example: a box bouncing over bands of color.

```c
/* bounce.c: a box bouncing over bands of color, double buffered. Any key exits. */
#include <stdint.h>
#include <string.h>
#include "hw.h"
#include "syscalls.h"

#define W 320
#define H 240
#define BOX 24

static uint32_t bg_longs[W * H / 4];            /* the background, drawn once; an array of longs, so */
#define bg ((uint8_t *)bg_longs)                /* that memcpy moves it in long words (see 1.3)      */

static void fill_rect(uint8_t *fb, int x, int y, int w, int h, uint8_t c)
{
    for (int j = 0; j < h; j++)
        memset(fb + (y + j) * W + x, c, w);
}

int main(void)
{
    struct video_info vi;
    sys_video_mode(VIDEO_MODE_320);             /* a byte a pixel, in color; the BIOS puts the console's mode back */
    sys_video_info(&vi);
    uint8_t *page[2] = { (uint8_t *)vi.page_addr[0], (uint8_t *)vi.page_addr[1] };

    for (int y = 0; y < H; y++)                 /* eight hues across, brighter toward the bottom */
        for (int x = 0; x < W; x++)
            bg[y * W + x] = HSL(x * 8 / W, 1, 2 + y * 12 / H);
    memcpy(page[0], bg, W * H);
    memcpy(page[1], bg, W * H);

    int x = 10, y = 10, dx = 2, dy = 1;
    int oldx[2] = { x, x }, oldy[2] = { y, y };
    int back = 1;                               /* page 0 is on screen */
    while (sys_pollchar() < 0) {
        uint8_t *fb = page[back];
        /* erase where the box was the last time this page was drawn */
        for (int j = 0; j < BOX; j++)
            memcpy(fb + (oldy[back] + j) * W + oldx[back], bg + (oldy[back] + j) * W + oldx[back], BOX);
        fill_rect(fb, x, y, BOX, BOX, HSL(0, 0, 15));   /* white */
        oldx[back] = x; oldy[back] = y;

        sys_video_set_page(back);               /* shown from the next frame on */
        sys_wait_vblank();                      /* after this the old page is ours */
        back ^= 1;

        x += dx; y += dy;
        if (x < 0 || x > W - BOX) { dx = -dx; x += 2 * dx; }
        if (y < 0 || y > H - BOX) { dy = -dy; y += 2 * dy; }
    }
    sys_video_set_page(0);
    sys_con_clear();                            /* page 0 is the console */
    return 0;
}
```

How much can you draw per frame? A frame is 238,944 CPU clocks. `memcpy` of a whole
page takes about 1.8 frames (*measured* 36 frames for 20 copies), so full-screen redraws run at
15-30 frames per second at best; redraw only what changes, as above. `sdk/examples/plasma.c`
is another complete example: 80 x 80 blocks of 4 pixels by 3 lines, each row of a block
written as one long. It also shows where the time goes in such a loop. Computed directly it
would be four sine terms for each of 6,400 blocks. Each term depends on x, x+y or x-y alone,
so the program tabulates them once a frame, keeps the 256 colors as ready-made 4-byte words,
scales the tables by 4 so that the masked sum is the byte offset into that word table, and
makes the line stride a constant so the stores are displacement-addressed. The inner loop is
then three reads, two adds, a lookup and three stores, and a frame takes 5 VBLANKs at `-O2`,
12 frames a second (*measured*: 120 frames in 601 ticks). With blocks 4 lines high it is 4
VBLANKs, with 2 lines 6. (On rev C3 the same program with 4 x 4 blocks took 12 VBLANKs a
frame at `-Os` before the tables, 6 after, and 5 at `-O2`: the data layout was worth far more
than the compiler's optimization level.)

Composite color needs room. A pixel is half a cycle of the color subcarrier, so a single
colored pixel, or an upright colored line one pixel wide, does not show its true hue: make
colored things two pixels wide or more, as `plasma` does with its blocks of four. The grays
have no such limit. Large areas of color and high-contrast luminance edges look best.

### The two video modes

`sys_video_mode(mode)` sets the video mode and returns the one that was on; a negative
argument only asks. A mode is two bits added together:

| constant | value | |
|---|---|---|
| `VIDEO_MODE_320` | 0 | 320 pixels a line, a byte each, in color: the mode after reset |
| `VIDEO_MODE_HIRES` | 1 | 640 pixels a line: a byte is two pixels of four bits, luminance only, the high nibble on the left |
| `VIDEO_MODE_MONO` | 2 | no color burst and no chroma: the picture is in grays |
| `VIDEO_MODE_640` | 3 | both: 640 wide and monochrome |

The page is the same 76,800 bytes in every mode; only what a byte means changes. In the
640-wide mode pixel x of a row is the high nibble (x even) or the low nibble (x odd) of byte
x / 2, and `sys_video_info` reports width 640 and 4 bits a pixel. `VIDEO_MODE_640` includes
MONO because detail 640 pixels wide turns to false color on a color set; HIRES without MONO
is allowed for a display that does better. `VIDEO_MODE_MONO` alone gives the 320-wide page
without color, which sharpens text on a color set (the bytes' hue and saturation bits are
then ignored).

The machine can be in either mode when a program starts, since the person at the prompt
chooses with `mode`. So a program that writes the framebuffer does one of two things: it sets
the mode it draws in (`sys_video_mode(VIDEO_MODE_320)` at the top of `main`, as `bounce`
does), or it reads `sys_video_info` and draws in what it finds. `video_use_320()` in the
SDK's `video.h` is for a program that draws a byte a pixel but has no need of color: it
leaves the 640-wide mode if it is on and keeps monochrome as it was set. The contents of the
pages are not converted by a change of mode, so clear or redraw afterwards; the console
repaints its own text ([1.4](#14-the-console)). When the program ends the BIOS puts back the
mode the monitor's `mode` command last set. Do not write `GPIO_HIRES` or `GPIO_MONO`
yourself: the register is write-only and shared, and the BIOS keeps the mode.

**What another program left on page 1.** When a program ends, the bytes it put on page 1
stay there, and the mode goes back to the monitor's, so the mode in use says nothing about
them. `sys_video_page_mode(1)` returns the mode that picture was made for, as a
`VIDEO_MODE_*` value: with `VIDEO_MODE_HIRES` in it the page is 640 pixels of luminance a
line, without it 320 bytes of hue, saturation and luminance.

```c
int made = sys_video_page_mode(1);
int wide = made > 0 && (made & VIDEO_MODE_HIRES);   /* a negative answer is an older BIOS: take it as 320 */
```

The BIOS notes the mode in use at the last moment a program had page 1 on show: when
`sys_video_set_page(1)` is called, and when `sys_video_mode` is called while page 1 is on
show. Its own return to page 0 and to the monitor's mode when a program ends or faults does
not touch the note, and neither do the monitor's `page` and `mode` commands, so looking at
page 1 from the prompt does not relabel it. The note is `VIDEO_MODE_320` from start-up
until a program shows page 1. A program that draws on page 1 and never shows it leaves no
note, and the page is then taken for what the last shown picture was.
`sys_video_page_mode(0)` is the mode in use, because page 0 is the console's and the
console repaints it for every mode. The `sstv` program uses the call to send a 640-wide
page 1 as grays.

### The part of the screen that shows

A display hides some of the picture at its edges, and only the person in front of it can see
how much. So it is a setting: the monitor's `margin L T R B` command (usually a line of
`AUTOEXEC.CMD`), which calls `sys_set_video_safe`. The console lays itself out inside the
rectangle that shows. A program that draws should keep what matters inside it too:

```c
#include "video.h"

struct video_safe r;
video_safe_pixels(&r);          /* draw inside r.x, r.y, r.width, r.height */
```

`sys_video_safe(&r)` gives the rectangle in units of the 320 x 240 page whatever the video
mode; `video_safe_pixels` (in `libsys.a`) gives it in pixels of the mode in use, which is
what a program that writes the framebuffer wants. Read it when the program starts, and again
after changing the mode. After reset it is the whole page, and a setting must leave at least
242 x 200 (`VIDEO_SAFE_MIN_WIDTH`, `VIDEO_SAFE_MIN_HEIGHT`: 40 columns and 20 rows of text).
A program that only prints needs none of this. `bmpview` fits its picture into the rectangle,
and `hello` prints it.

### The graphics library

`sdk/gfx.h` (in `libsys.a`) draws on either page, and on buffers of the program's own, in
both video modes: runs, rectangles, lines, circles and ellipses, filled polygons, flood
fill, copies with a see-through color, sprites, a pointer for the mouse, the BIOS's two
sets of letters at any position and size, and BMP files written and read back. A program
carries only the parts it calls. `examples/demo.c` (`demo` on C:) uses most of it, and the
paint program (`examples/paint.c`, `paint` on C:) is a whole application built on it, and the
lander game (`examples/lander.c`, `lander` on C:) is a short one to read first: a sprite over a
scene that is drawn once on both pages, shown by flipping them, with sound from the audio
stream ([1.8](#18-sound-the-easy-way)) mixed a frame at a time.

```c
#include "gfx.h"

struct gfx_surface s;
gfx_back(&s);                                  /* the page that is not on show */
gfx_clear(&s, HSL(3, 1, 4));
gfx_fcircle(&s, 160, 120, 50, HSL(7, 1, 12));
gfx_text(&s, 10, 10, "Hello", HSL(0, 0, 15), GFX_CLEAR);
gfx_flip();                                    /* show it at the next frame */
```

**Surfaces.** Every call draws into a `struct gfx_surface`: memory that holds a picture, its
size, its format and a clip rectangle. `gfx_screen(&s, page)` makes one of a page in the
video mode in use, `gfx_back(&s)` of the page that is not on show, and
`gfx_buffer(&s, mem, w, h, format)` of memory of the program's (`h` lines of
`gfx_stride(w, format)` bytes). Nothing is written outside the clip rectangle, so a shape may
hang off any edge and coordinates may be anything an `int16_t` holds. A page starts clipped
to the part of the screen that shows (above); `gfx_clip` narrows the rectangle and
`gfx_unclip` makes it the whole surface.

The format is `GFX_COLOR` (a byte a pixel, 320 to a line) or `GFX_WIDE` (a byte is two
pixels of 16 grays, 640 to a line), the formats of [the two video modes](#the-two-video-modes),
and every call works on both. A color is the pixel's value: a byte made with `HSL()`, or
0..15 on a wide surface. `gfx_mode(VIDEO_MODE_640)` is `sys_video_mode`; surfaces made of
the pages before a change of mode are stale, so make them again. Copies go only between
surfaces of one format.

**Pages.** `gfx_flip()` shows the other page at the next frame and waits for it, so a
picture drawn on `gfx_back`'s page never shows half done. `gfx_done()` puts back the page
that was on show when the library was first used. `gfx_page_format(page)` is
`sys_video_page_mode` as a format.

| call | what it draws |
|---|---|
| `gfx_clear(s, c)` | the clip rectangle, filled |
| `gfx_pixel(s, x, y, c)`, `gfx_get(s, x, y)` | one pixel written; one read (-1 outside the surface) |
| `gfx_hline(s, x, y, n, c)`, `gfx_vline(s, x, y, n, c)` | `n` pixels to the right, or down |
| `gfx_frect(s, x, y, w, h, c)` | a filled rectangle |
| `gfx_dot(s, x, y, c)` | the pen, once |
| `gfx_line(s, x0, y0, x1, y1, c)` | a line with the pen, both ends included, the same pixels whichever end comes first |
| `gfx_rect(s, x, y, w, h, c)` | the outline of what `gfx_frect` fills, its sides drawn inward |
| `gfx_circle(s, x, y, r, c)`, `gfx_fcircle` | a circle round on the screen, `r` in lines (see the shape of a pixel) |
| `gfx_ellipse(s, x, y, rx, ry, c)`, `gfx_fellipse` | an ellipse with its radii in pixels, as given |
| `gfx_poly(s, pts, n, c)` | a closed outline through `n` points |
| `gfx_fpoly(s, pts, n, c)` | a filled polygon of 3 to 32 corners, any shape, by the even-odd rule |
| `gfx_ftri(s, x0, y0, x1, y1, x2, y2, c)` | a filled triangle: the same pixels as `gfx_fpoly` of three corners, faster |
| `gfx_flood(s, x, y, c)` | the area of one color around a point, filled; `GFX_E_FULL` if it was too tangled to finish in one go |
| `gfx_blit(dst, dx, dy, src, sx, sy, w, h)` | a rectangle copied; the two may overlap |
| `gfx_blit_key(..., key)` | the same, leaving out pixels of `src` that hold the color `key` |
| `gfx_text(s, x, y, str, fg, bg)` | a string; `bg` a color, or `GFX_CLEAR` to leave the picture between the strokes |

A filled polygon covers the lines `top <= y < bottom` of each edge and, on a line, from each
odd crossing up to and not including the next even one. Shapes that share an edge therefore
share no pixel and leave none out, which is what a solid made of triangles needs.

**The pen.** `gfx_dot`, `gfx_line` and the outlines stamp a rectangle, the pen, at each of
their points; it reaches right and down from the point. It starts 1 x 1 and
`gfx_pen(&s, w, h)` sets it (up to 16 x 16). Erasing is drawing again in the background color
with the same pen. `gfx_pixel`, the runs, the filled shapes, copies and text do not use it.

**Thin colored lines.** The library draws what it is told, and on a television a colored
mark one pixel wide comes out with the right brightness and little or none of its hue. The
reason is in [2.4](#the-framebuffer): a pixel lasts half a cycle of the color subcarrier,
and a hue is the phase of a whole cycle. Two pixels side by side are the least that carry
one, so a program that wants thin colored lines sets a pen two wide (`gfx_pen(&s, 2, 1)`)
and makes its smallest colored details two pixels across. Grays are not affected, and
neither is anything at 640 a line, which has no color. The emulator shows a thin colored
line in full color; `demo 5` draws both pens side by side for looking at on a television.
Letters have strokes one pixel wide, so colored text keeps its hue only when enlarged.

**The shape of a pixel.** Pixels are not square. By the clock, 320 pixels take 44.7 us of
a line whose visible part is about 52.7 us, on a picture four units wide and three high,
which makes a color pixel about 6/7 as wide as it is high and a wide one 3/7
(`gfx_aspect(&s, &num, &den)`). No board has been measured against a television. Only
`gfx_circle` and `gfx_fcircle` allow for it: they are `r` lines high and 7/6 or 7/3 as many
pixels across. Everything else is in pixels, so that a line or a copy lands where its
numbers say; a program that wants a square square multiplies by `den / num` itself. The
emulator's window shows pixels square, so a circle looks wide there. BASIC's `CIRCLE` is
not corrected.

**Text.** `gfx_text_font(&s, GFX_FONT_6X10)` or `GFX_FONT_8X10` chooses between the letters
of the 53-column and the 80-column console (a surface starts with its mode's), and
`gfx_text_scale(&s, kx, ky)` enlarges them by whole numbers. A newline goes to the start
of the next line of text. `gfx_text_width` and `gfx_text_height` give the room a string
takes. On a wide surface the 6 x 10 letters fit 106 to a line.

**Sprites.** A `struct gfx_sprite` is a picture (a buffer surface), a see-through color,
and room to remember what it was drawn over on each of two surfaces:

```c
gfx_sprite_init(&sp, &image, HSL(0, 0, 0));    /* malloc: 0 or GFX_E_NOMEM */
...
int page = gfx_back(&s);
gfx_sprite_erase(&sp, page);                   /* what was drawn on this page two frames ago */
gfx_sprite_draw(&sp, page, &s, x, y);
gfx_flip();
```

With several, draw them in one order and erase them in the opposite order.

**A pointer.** The BIOS queues what the mouse reports and keeps no position
([The mouse](#the-mouse)). A `struct gfx_pointer` is the position, kept inside the clip
rectangle of a surface, and a picture drawn there as a sprite, so that what is under it
comes back when it moves:

```c
/* dots.c: a pointer that follows the mouse; the left button leaves a square, any key ends. */
#include <stddef.h>
#include "syscalls.h"
#include "hw.h"
#include "gfx.h"

int main(void)
{
    struct gfx_surface scr;
    struct gfx_pointer ptr;
    struct gfx_pointer_event ev;
    gfx_screen(&scr, 0);                        /* the page on show, in the mode in use */
    gfx_clear(&scr, HSL(3, 1, 3));
    if (gfx_pointer_init(&ptr, &scr, NULL, 0, 0, 0) != 0) return 1;     /* NULL: the library's cross-hair */
    gfx_pointer_show(&ptr);
    while (sys_pollchar() < 0) {
        gfx_wait_frame();
        while (gfx_pointer_mouse(&ptr, &ev) == 1) {
            if (ev.pressed & MOUSE_LEFT) {
                gfx_pointer_hide(&ptr);         /* off the picture while it changes */
                gfx_frect(&scr, ev.x - 3, ev.y - 3, 7, 7, HSL(7, 1, 12));
                gfx_pointer_show(&ptr);
            }
        }
    }
    gfx_pointer_free(&ptr);
    sys_con_clear();
    return 0;
}
```

| call | what it does |
|---|---|
| `gfx_pointer_init(&p, &s, image, key, hot_x, hot_y)` | a pointer on `s`, in the middle of its clip rectangle and not yet shown. `image` is a buffer surface with see-through color `key`, and (`hot_x`, `hot_y`) the pixel of it that points; with `image` `NULL` it is the library's cross-hair, whose middle is open so that the pixel pointed at can be seen. 0 or `GFX_E_NOMEM` |
| `gfx_pointer_show(&p)`, `gfx_pointer_hide(&p)` | draw it, keeping what is under it; put that back |
| `gfx_pointer_set(&p, x, y)` | put it at a pixel |
| `gfx_pointer_move(&p, dx, dy)` | move it by counts of the mouse: a count is one pixel, and two across on a wide surface, so that the hand covers the same part of the screen in both modes |
| `gfx_pointer_mouse(&p, &ev)` | take the oldest report from the BIOS (`sys_mouse_next`), move the pointer by it, and fill in `ev`: `x`, `y`, the pixels moved `dx`, `dy`, `wheel`, and `buttons`, `pressed`, `released` as `MOUSE_LEFT`, `MOUSE_RIGHT`, `MOUSE_MIDDLE`. 1 with a report, 0 with none, `E_NODEV` while no mouse answers |
| `gfx_pointer_free(&p)` | hide it and give its memory back |

While it is shown the pointer is part of the surface's picture. Hide it before drawing
where it is, before reading pixels back (`gfx_get`, a flood fill, a copy) and before saving
the picture, and show it again afterward; moving it does both. Call `gfx_pointer_mouse`
until it does not return 1 and act on each report in turn, and a line drawn from point to
point follows the path the hand took. `E_NODEV` need not end the program: a mouse plugged
in later starts by itself. A joystick or keys can move the same pointer with
`gfx_pointer_set`, as `paint` does, which also shows two things to watch for in a program
of that size: it keeps the pointer hidden while a stroke is drawn under it, and it takes
the mouse's queue before the keys', because nothing says which of a key and a click came
first when both are waiting.

**Pictures in files.** `gfx_save_bmp(&s, path)` writes a surface as a BMP: 8 bits a pixel
with the color table of `generated/palette.h` for a color surface, 4 bits and 16 grays for
a wide one. `gfx_load_bmp(&s, path)` reads such a file back byte for byte when the formats
match, and puts any other BMP that `bmp.h` reads onto a color surface, fitted and dithered.
The file's resolution fields record the shape of the pixels, and `bmp_fit_file` (which
`bmpview` and `sstv` use) heeds them when they say the pixels are not square, so a 640-wide
picture keeps its proportions when it is shown at 320. Most programs on a PC ignore those
fields and show a 640 x 240 file stretched sideways.

#### How fast it is

Measured in the emulator, which counts the bus's alignment waits
([2.3](#the-alignment-penalty)), by `examples/gfxbench.c` at `-O2`, in frames (a frame is
1/60 s, about 239,000 clocks). The 640 column draws the same part of the screen, so twice
as many pixels across.

| call | 320 | 640 |
|---|---|---|
| `gfx_clear` of a page | 0.91 | 0.91 |
| `gfx_blit` of a page onto the other | 2.40 | 2.54 |
| `gfx_frect`, 32 x 32 at 320 | 0.057 | 0.077 |
| `gfx_pixel` | 0.0021 | 0.0024 |
| `gfx_hline`, 100 pixels at 320 | 0.006 | 0.008 |
| `gfx_vline`, 100 lines | 0.018 | 0.065 |
| `gfx_line`, 100 pixels long, inside the clip | 0.035 | 0.117 |
| the same with a 2 x 1 pen | 0.17 | 1.3 |
| `gfx_circle`, r 20 | 0.27 | 0.28 |
| `gfx_fcircle`, r 20 | 0.19 | 0.26 |
| `gfx_fcircle`, r 100 | 1.46 | 1.79 |
| `gfx_ftri` over a tenth of the page | 0.62 | 0.81 |
| `gfx_fpoly`, 6 corners, about a tenth of the page | 1.25 | 1.30 |
| `gfx_text`, 20 letters with a background | 0.25 | 0.32 |
| the same over the picture (`GFX_CLEAR`) | 0.20 | 0.29 |
| the same at twice the size | 1.9 | 2.2 |
| `gfx_blit`, 16 x 16 at 320 | 0.041 | 0.067 |
| `gfx_blit_key`, the same | 0.077 | 0.14 |
| `gfx_blit_key` between an odd and an even x | | 0.42 |
| a sprite that size, drawn and erased | 0.14 | 0.21 |
| `gfx_flood` of an empty page | 8.7 | 22.7 |

What follows from the figures:

* **A call costs about 250 clocks** before it draws anything (arguments on the stack,
  registers saved, the clip tested), which is a thousandth of a frame and as much as
  filling 40 pixels. Plot many separate pixels through `gfx_pixel` only when there is no
  shape that says the same thing.
* **Six sprites of 16 x 16 move at 60 pictures a second** on two pages (`demo 2` does); a
  dozen take two frames. Clearing a whole page is nearly a frame by itself and copying one
  is two and a half, so a program that moves things restores what it disturbed (sprites,
  or a rectangle round the thing) and neither clears nor copies.
* **Long fills are quick, short ones are not.** A rectangle of whole lines, or one 160
  pixels or more across on a color surface, is filled 52 bytes to an instruction (the
  `movem` of [2.4](#filling-fast)) at under 3 clocks a byte. Shorter runs, and the runs of
  circles, triangles and polygons whatever their length, go a long word at a time at about
  6, after some 250 clocks of preparation for each line of the shape.
* **A wide surface is slower wherever a pixel is half a byte:** at the ends of every run,
  and in lines, pens and copies that do not line up. Text is quickest starting on an even
  pixel, and a sprite at an even x.
* **Enlarged text and wide pens are drawn as rectangles** and cost several times what the
  plain forms do. They are for titles and brushes.
* A filled ellipse with `rx * ry` of 32,768 or more (a circle of radius 181) does its sums
  in 64 bits and is about a quarter slower a line.

The library is C but for that one fill. Sprites compiled to code, or kept with a mask and
drawn a long word at a time, would be several times quicker than the copy with a key, and
are the next thing to do if a game needs more of them.

**Testing.** `make -C sdk test` builds the library for the PC and checks each call, on
both formats, against the same thing done the slow and obvious way or against the shape's
definition, with random clip rectangles and guard bytes round the memory (36,500 checks).
`examples/gfxtest.c` is the same tests in fewer repetitions as a program for the machine
itself; run it in the emulator with a card (`d:gfxtest`) after changing the library or the
compiler. It has found one fault the PC build could not: gcc 15.2 for the 68000 at `-O2`
left out a store in `gfx_flood` as first written (the note is in `gfx_shape.c`).

## 1.6 Timing

| call | |
|---|---|
| `sys_ticks()` | frames since boot: incremented by the VBLANK interrupt, 59.92 per second |
| `sys_wait_vblank()` | wait until `sys_ticks()` changes |
| `sys_sleep_ms(ms)` | busy-wait about `ms` milliseconds: whole frames by the tick counter, the rest with a calibrated loop |
| `sys_time()` | the BIOS clock: seconds since 1970-01-01 00:00 local time, 0 until it has been set |
| `sys_set_time(secs)` | set the clock |

`sys_sleep_ms(ms)` waits `ms * 60 / 1000` whole frames, rounded
down, then the remaining fraction of a frame with the loop: `sys_sleep_ms(1000)` waits 60
frames, 1.0013 s (the nominal 60 Hz against the real 59.92 Hz is the only error).
For game timing, count frames with `sys_ticks()` or `sys_wait_vblank()`; for elapsed seconds
divide ticks by 60. Everything keeps running during these calls: interrupts are
enabled, and your interrupt hooks are called.

**The clock.** The BIOS keeps a wall clock as seconds since 1970-01-01 00:00, advanced by the
VBLANK interrupt with the exact frame length (238,944 CPU clocks, so
it keeps the oscillator's accuracy, where dividing ticks by 60 would lose 0.13 %). There is
no battery: after power-on or reset it reads 0 until the monitor's `date` command (in
`C:/AUTOEXEC.CMD`, say) or `sys_set_time` sets it, and while it is 0 it does not run. It has
no time zone; treat it as local time. It stamps the files the BIOS writes; files written
while it is not set get 2026-01-01 00:00. Through the C library it is `time()` and
`gettimeofday()` ([1.3](#the-c-library)). While the BIOS writes a sector of the flash
volume, interrupts are masked for about 0.13 s; the routine counts the frames that pass
meanwhile, so `sys_ticks()` and the clock do not lose them ([2.12](#writing-the-c-volume)).

## 1.7 Files and directories

There are two drives, named as in DOS:

* **C:** is a 768 KB FAT12 volume in the flash ROM, after the BIOS image. It is always
  present, keeps its contents without power, and survives a BIOS update with the monitor's
  `flash` command. As `make flash` builds it, it holds `AUTOEXEC.CMD`, `README.TXT`, nine of
  the SDK's example programs (15-36 KB each, stripped) and, when it has been built in its own
  tree, BASIC (162 KB): 372 KB in all, 396 KB free. Reading it is
  fast; writing it is slow and stops interrupts for a moment ([below](#writing-to-c)).
* **D:** is the SD card's FAT32 (or FAT16/FAT12) volume.

Each drive has its own current directory, and one of them is the current drive: C: after
reset. The BIOS mounts a volume the first time a call needs it and keeps it mounted; after a
card error it re-initializes the card on the next call that uses D:. The socket has no
card-detect switch, so the card is treated as fixed media: change it with the power off.
Removing it while the machine runs is not supported: a file open for writing loses its data and
the card's FAT can be left inconsistent. (The monitor's `sd` command re-initializes the card
and drops the old mount: a way back after a card error, not a way to change cards.)

Rules:

* **Paths** are `[X:][/]dir/.../name`. Without a drive letter a path is on the current drive;
  without a leading `/` it is relative to that drive's current directory (`..` works). `X:`
  alone is drive X's current directory, so `D:SCORES.DAT` is a file in it. `\` works as a
  separator too. A path must be shorter than 128 bytes, otherwise the call fails with
  `E_FAULT`.
* **Names** are long (VFAT) names of up to 63 characters, ASCII, stored with their case and
  matched without regard to it: `High scores.dat` is also `HIGH SCORES.DAT`, and its 8.3 alias
  (`HIGHSC~1.DAT`) works as well. A longer or malformed name (one with `"*:<>?|` or a control
  character in it) gives `E_NAMETOOLONG`.
* **The current directory** belongs to the machine, not to the program. `chdir("D:/GAMES")`
  sets D:'s directory without making D: current, as in DOS; `chdir("D:")` makes D: current,
  and `getcwd` then gives `"D:/GAMES"`. The setting is still in force at the monitor prompt
  after the program exits, so a program that moves about should save `getcwd` at the start
  and put both the directory and the drive back at the end, or use absolute paths.
* **Create, delete, rename and mkdir** work on both drives, in subdirectories too.
  `remove`/`unlink` deletes a file or an empty directory (`E_EXIST` if it is not empty,
  `E_ACCES` if it is read-only); `rmdir` is the same call. `sys_rename(oldpath, newpath)` renames or
  moves within one volume and fails with `E_EXIST` if `newpath` exists. `newpath` is an ordinary path,
  resolved like any other: a bare name lands in the current directory of the volume, not in
  `oldpath`'s directory, and a drive letter in `newpath` is ignored, so the file never changes
  volume. To move a file to the other drive, copy it and delete the original. (newlib's
  `rename()` calls this.)
* At most 8 files and 4 directories open at once (an open `/dev/ttya` counts as a file).
  Files are closed for you when the program exits. Nothing stops a file from being opened
  twice; do not write a file that is open on another descriptor.
* Paths that start with `/dev/` name devices, not files. The only one is `/dev/ttya`, serial
  port A ([1.4](#serial-port-a-is-yours-devttya)); any other `/dev/` name gives `E_NOENT`.
* There is no `stat` system call. The SDK's `stat()` opens the file (or the directory) to
  find its size and type; the modification time is only reported by `sys_readdir`.

With stdio, everything works as usual:

```c
FILE *f = fopen("C:/Scores/High scores.dat", "wb");    /* "w" creates or truncates, "a" appends */
fwrite(table, sizeof table, 1, f);
fclose(f);
```

The POSIX layer (`open`, `read`, `write`, `lseek`, `close`, `fstat`, `stat`, `unlink`,
`mkdir`, `rmdir`, `chdir`, `getcwd`) also works and translates newlib's
`O_CREAT`/`O_TRUNC`/`O_APPEND` into the ABI's values. The raw calls
`sys_open(flags, path)` (note the argument order), `sys_read(fd, len, buf)`,
`sys_write(fd, len, buf)`, `sys_lseek(fd, offset, whence)`, `sys_close(fd)`, `sys_unlink`,
`sys_rename`, `sys_mkdir`, `sys_chdir` and `sys_getcwd(len, buf)` return the ABI's negative
`E_*` codes instead of setting `errno`. Use the `O_*` constants from `syscalls.h` with the raw
calls; they differ from newlib's `<fcntl.h>`, so do not include both headers in one source
file. Descriptors 0, 1, 2 are the console; files and devices get 3..10.

Directories are read with the raw calls; `struct dirent` has `name[64]` (the long name, or the
8.3 name if the entry has no long one), `size`, `attr` (`ATTR_DIR`, `ATTR_READONLY`,
`ATTR_HIDDEN`) and `mtime`, the modification time in seconds since 1970-01-01 00:00 local
time (0 if the entry has none). The BIOS stamps what it writes from its clock
([1.6](#16-timing)), or with 2026-01-01 00:00 while the clock is not set.

```c
/* files.c: a directory and a long file name on C:, saved, renamed, read back and listed. */
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <time.h>
#include <sys/stat.h>
#include "syscalls.h"

struct score { char name[4]; unsigned long points; };

int main(void)
{
    struct score table[3] = { { "BRD", 9000 }, { "ABC", 4200 }, { "XYZ", 100 } };

    if (mkdir("C:/Scores", 0) < 0 && errno != EEXIST) { printf("mkdir: %s\n", strerror(errno)); return 1; }
    FILE *f = fopen("C:/Scores/High scores.new", "wb");    /* long name, spaces allowed */
    if (!f) { printf("create: %s\n", strerror(errno)); return 1; }
    fwrite(table, sizeof table, 1, f);
    fclose(f);                                  /* C: is written now */
    remove("C:/Scores/High scores.dat");        /* the previous table, if there is one */
    int r = sys_rename("C:/Scores/High scores.new", "C:/Scores/High scores.dat");
    if (r < 0) { printf("rename: error %d\n", r); return 1; }

    memset(table, 0, sizeof table);
    f = fopen("c:/scores/HIGH SCORES.DAT", "rb");          /* names match in any case */
    if (!f || fread(table, sizeof table, 1, f) != 1) { printf("read back failed\n"); return 1; }
    fclose(f);
    for (int i = 0; i < 3; i++) printf("%d. %s %lu\n", i + 1, table[i].name, table[i].points);

    struct dirent e;
    char stamp[20];
    int h = sys_opendir("C:/Scores");
    if (h < 0) { printf("opendir: %d\n", h); return 1; }
    while (sys_readdir(h, &e) > 0) {
        time_t t = (time_t)e.mtime;             /* local time: gmtime, not localtime */
        strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M", gmtime(&t));
        printf("%-16s %5lu %s\n", e.name, (unsigned long)e.size, e.mtime ? stamp : "");
    }
    sys_closedir(h);
    return 0;
}
```

It prints the table and `High scores.dat     24 2026-01-01 00:00` while the clock is not set;
after `date 2026-10-21 14:30` at the prompt the stamp is the time of the run. Afterwards
`dir C:/Scores` at the prompt shows the file too. `sdk/examples/ls.c` (`ls.elf` at the
prompt, since `ls` is the monitor's own command) lists any directory the same way.

**Speed.** C: is read straight from the ROM window, which needs no card protocol at all:
*measured*, a 200 KB file read in 8 KB pieces takes 7 frames (0.12 s, about 1.7 MB/s) from C:
and 104 frames (1.7 s) from D:. The card is bit-banged, so expect about 120 KB/s for raw block
reads and about 115 KB/s through the filesystem in pieces that size (*measured*: 4.3 ms per
block with `sys_sd_read_block`). Card writes are slower, about 11 ms per block plus the card's
own programming time.
Read into a buffer in big chunks rather than byte by byte through `fgetc`. Buffers passed to
system calls must lie in user RAM (0x008000-0x0FFFFF, both framebuffer pages included, so you
can read a picture straight into a page); otherwise the call fails with `E_FAULT`.

### Writing to C:

Flash is erased in 8 KB sectors, and a sector must be erased before it is programmed, so the
BIOS writes C: through a cache of one erase sector in its RAM. A 512-byte write loads the
enclosing 8 KB into the cache and patches it there (if the data differ: a sector written with
what it already holds changes nothing). The cache, if it holds changes, goes back to the flash, erased and
reprogrammed as a whole, when a write lands in another erase sector, when a file on C: is
closed, after every delete, rename and mkdir, when a program exits, and before every monitor
prompt. Each such cycle runs from RAM with **interrupts masked**, about 0.13 s for a full
sector (*measured* 130.5 ms in the emulator; erased words are skipped, so a sector that is
mostly empty is quicker). Meanwhile:

* serial bytes beyond the 3 the DUART's receive FIFO holds are lost (at 38400 baud a cycle
  is about 500 byte times);
* the audio stream repeats its last sample: an audible gap, and a recording loses the lines;
* keys and mouse reports are late, not lost: CPLD2 holds the link's clock while a byte
  waits to be read, and the RP2354B keeps what it has to send;
* interrupt hooks and the audio callback are not called. The tick counter and the clock
  are corrected afterwards (the routine counts the frames that passed).

What it costs, *measured* in the emulator: writing a 200 KB file to the C: that `make flash`
builds, from D: in 8 KB pieces, takes 29 cycles and 6.1 s; a 34-byte copy
into the root takes 4 cycles, a `mkdir` 3, the `files.c` example above 8. So write C: in big pieces, keep a file open rather
than closing and reopening it, and do not write it while sound plays or serial data arrives.
The chips are rated for 100,000 erase cycles per sector: plenty for saving a game's state or
installing programs, but a program that rewrote a small log file every second would wear out
the sectors holding the FAT and the root directory in about a day. Data that changes all the time
belongs on D:. `format C:` at the monitor prompt recreates an empty C:.

`errno`: the SDK shim maps every ABI error to the newlib `errno` of the same name, so a bad
name gives `ENAMETOOLONG`, a buffer outside user RAM `EFAULT`, an existing name `EEXIST`, a
read-only entry `EACCES`, no card or no FAT volume `ENODEV`, a card or flash error `EIO`, and
`strerror(errno)` says which.

Raw blocks: `sys_sd_read_block(lba, buf)` and `sys_sd_write_block(lba, buf)` transfer one
512-byte block at an absolute card address. They bypass the filesystem; do not write blocks
that belong to the FAT volume while files are in use. C: has no raw calls: read it in the ROM
window, and leave writing it to the BIOS ([2.12](#212-the-flash-rom)).

## 1.8 Sound the easy way

The board plays **one 8-bit sample per video line**: 15,700 a second (14,318,182 / 912 clocks
per line; 15,699.76 to be exact). A sample is **unsigned**: 128 is silence, the resting
level, 0 and 255 the extremes. The program hands samples to the BIOS in buffers, and the
BIOS's line (HSYNC) interrupt writes one to the hardware each line, which plays it as a pulse
of that width ([2.8](#28-audio)). There is nothing to encode. Nothing above about 7.8 kHz
(half the sample rate) can be reproduced.

The stream (system calls 30-32):

* `uint8_t *b = sys_audio_start(n)` opens it and returns the first buffer to fill. The BIOS
  owns `AUDIO_NBUF` = 3 buffers of `AUDIO_BUF_MAX` = 512 bytes; `n` (1..512) is how many bytes
  of each you fill and the hardware plays: 256 bytes are 16 ms, 512 are 33 ms. It returns
  NULL if `n` is out of range or an audio callback (below) is installed. Nothing plays yet.
* `b = sys_audio_next(b, 1)` hands the filled buffer in (the sound starts with the first) and
  returns the next buffer to fill. When none is free it **waits** until the one being played
  has finished, so a loop of synthesize, `sys_audio_next` runs at exactly the
  audio rate without any timing code of its own. With `block` = 0 it returns NULL instead of
  waiting; the buffer you handed in still plays, and you ask for the next one later with
  `sys_audio_next(NULL, 0)`, which hands nothing in.
* `sys_audio_last(b, 1)` hands in the final buffer (or `NULL` if you have nothing more) and
  waits until everything has played; with `block` = 0 it returns at once and the sound
  finishes on its own. The output then goes back to the silence level and the BIOS switches
  its line interrupt off, so **silence costs no CPU**.
* Buffers play in the order handed in. Fill a buffer completely before handing it in and do
  not touch it afterwards: only the pointer you got back last is yours. The buffers are in
  the BIOS's data area below 0x008000, not in your program. Synthesize straight into the
  buffer, or `memcpy` samples in, or let `sys_read` fill it from a file
  (`sdk/examples/sdplay.c`).
* While you fill one buffer the other two are playing or queued, so you have about two
  buffers' time for each one. If the program is later than that (an underrun), the last
  sample repeats until the next buffer arrives: a gap, heard as a click, but nothing
  breaks. A `printf` is the usual cause: a 40-character line takes about 9 ms to draw and a
  scroll at the bottom of the screen about 34 ms, a third as long again while the stream's
  interrupt takes its quarter of the CPU. That is why `tune.c` below uses 512-byte buffers: two
  of them, 65 ms, cover a scroll, two 256-byte ones do not.
* While sound plays the line interrupt takes **about a quarter of the CPU** (242 of the 912
  clocks in every line; `abench` measures 240.4, with 73.7 % left), so about 670 clocks per
  sample are left for making the samples. Synthesize with integer arithmetic (soft float costs
  thousands of clocks per operation), or keep sounds as arrays of samples and copy
  those into the buffers when they are needed.
* Exiting (or `sys_exec`) stops the stream at once and drops what is still queued. Call
  `sys_audio_last(NULL, 1)` first, as below, if the end of the sound matters.

```c
/* arp.c: a C major arpeggio, up and down twice, streamed through the BIOS audio buffers. */
#include <stdint.h>
#include <stdio.h>
#include "hw.h"
#include "syscalls.h"

#define BUFSIZE 256                             /* samples per buffer: 16 ms */

int main(void)
{
    uint32_t rate = CPU_CLOCK_HZ / VIDEO_NTSC_LINE_CLOCKS;      /* one sample a video line */
    static const uint16_t hz[] = { 262, 330, 392, 523, 659, 523, 392, 330 };

    printf("arpeggio at %lu samples/s\n", (unsigned long)rate);
    uint8_t *buf = sys_audio_start(BUFSIZE);    /* the first of the BIOS's three buffers */
    if (!buf) { printf("sys_audio_start failed\n"); return 1; }
    for (unsigned rep = 0; rep < 2; rep++) {
        for (unsigned i = 0; i < 8; i++) {
            uint16_t phase = 0, step = (uint16_t)(hz[i] * 65536UL / rate);
            for (int c = 0; c < 10; c++) {      /* 10 buffers per note: 0.16 s */
                int amp = 100 - 9 * c;          /* decay, a step per buffer */
                for (unsigned k = 0; k < BUFSIZE; k++) {
                    phase += step;              /* square wave, straight into the BIOS's buffer */
                    buf[k] = (uint8_t)(128 + ((phase & 0x8000) ? amp : -amp));
                }
                buf = sys_audio_next(buf, 1);   /* hand it in, wait for a free one */
            }
        }
    }
    sys_audio_last(NULL, 1);                    /* no more; wait until everything has played */
    printf("done\n");
    return 0;
}
```

Build it like any other program (1.1) and try it in the emulator without a sound card by
writing the output to a WAV file:

```
cp sdk/build/arp.elf /tmp/card/ARP.ELF                  # after adding arp to EXAMPLES
sh fw/test/mkimage.sh /tmp/card/sd.img 64 /tmp/card/ARP.ELF
emu/build/m68k-emu --rom fw/build/flash.img --sd /tmp/card/sd.img --headless --frames 700 \
    --type "arp\n" --type-delay 350 --no-stdin --audio-wav /tmp/card/arp.wav --text-dump -
```

It prints `arpeggio at 15699 samples/s`, then, 2.6 s later (16 notes of 2,560 samples),
`done`, all on the screen, which
`--text-dump -` copies to stdout at the end; `arp.wav` holds the notes at their pitches (262
to 659 Hz). With `--io-trace` added you can see that the line interrupt
was switched on once and off once, with exactly 40,960 stream writes to AUDIO in between and
never more than 1,038 clocks between two of them (a line is 912; the rest is interrupt
latency), so no buffer arrived late. In a window (without `--headless`) you hear it.
`sdk/examples/tune.c` (`tune` at the prompt) is a longer example: "Ode to Joy" in two voices,
a square-wave melody with a decaying envelope over a triangle bass, synthesized at the line
rate straight into 512-byte buffers while it prints the notes. `sdplay FILE.PCM` plays a file
of samples from a drive (`sdplay -half` one recorded at half the rate, 7,850 Hz, each sample
for two lines), and `sdplay FILE.WAV` a WAV of 8-bit mono samples at either rate, which is
what `record` writes: the file's header says which.

What to expect: tones, chip music, speech and sampled sound, band-limited to about 7.8 kHz,
with 8-bit resolution. By a model of the pulse and the output filter, the noise is about
52 dB below full scale. Part 2 ([2.8](#28-audio)) explains why.

For per-line code of your own there is still `sys_set_audio_cb(fn)`: the BIOS calls
`void fn(void)` from the line interrupt (supervisor mode, level 4, so keyboard, serial and
VBLANK interrupts wait while it runs) and the callback writes the audio register itself; the
stream is not played while a callback is installed (and `sys_audio_start` fails), and
`sys_set_audio_cb(NULL)` (or exiting) removes it. It costs more than the stream (an empty
callback already costs 272 clocks per line, 30 % of the CPU), and the write has a rule of its
own: make it the callback's first act and work out the next sample afterwards; see
[2.8](#28-audio) before using it.

### Recording

The board has an audio input: a 3.5 mm jack for line level (1 V rms), converted once a video
line to a sample of the same kind the stream plays: unsigned 8 bits, 128 for silence, line
level full scale, 15,700 a second. The BIOS takes the samples in its line interrupt and
stores them in a buffer of yours (`sys_audio_rec_start`), so the program is free meanwhile.
The SDK's `audioin.h` (in `libsys.a`) wraps that:

| call | what it does |
|---|---|
| `audio_in_start(buf, n)` | begin recording `n` samples into `buf`. 0, or a negative `E_*` code from the BIOS (`E_INVAL` while the audio stream is open or an audio callback is installed, `E_FAULT` for a buffer outside the program's memory). It returns when the first sample is due, a few video lines later |
| `audio_in_count()` | samples recorded so far. Recording stops by itself when the buffer is full, but the input stays switched on until `audio_in_stop` |
| `audio_in_stop()` | end the recording and return the number of samples recorded |
| `audio_in_stream(ring, size)` | begin recording into `ring` as a ring of `size` bytes, for as long as you like: the program takes the samples out as they come |
| `audio_in_avail()` | samples waiting in the ring |
| `audio_in_take(dst, max)` | copy up to `max` waiting samples to `dst`, the oldest first, and return how many |
| `audio_in_lost()` | samples that were overwritten before they were taken. When that happens everything waiting is dropped and the taking begins again with the newest |

The first three record a fixed length into memory:

```c
/* parrot.c: record a second from the audio input, then play it back. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "syscalls.h"
#include "audioin.h"

#define N 15700                                 /* one second: a sample a video line */

static uint8_t take[N];

int main(void)
{
    printf("recording\n");
    int rc = audio_in_start(take, N);
    if (rc < 0) { printf("audio_in_start: error %d\n", rc); return 1; }
    while (audio_in_count() < N) sys_wait_vblank();     /* the line interrupt fills the buffer */
    audio_in_stop();                            /* the AUDIO register plays again */

    printf("playing\n");
    uint8_t *buf = sys_audio_start(AUDIO_BUF_MAX);
    if (!buf) { printf("sys_audio_start failed\n"); return 1; }
    for (uint32_t i = 0; i + AUDIO_BUF_MAX <= N; i += AUDIO_BUF_MAX) {
        memcpy(buf, take + i, AUDIO_BUF_MAX);
        buf = sys_audio_next(buf, 1);           /* hand it in, wait for a free one */
    }
    sys_audio_last(NULL, 1);
    printf("done\n");
    return 0;
}
```

The other four are for a recording of no fixed length, which has to leave memory as it
arrives. The ring only has to hold what comes in while the program is busy elsewhere, at
15,700 bytes a second:

```c
static uint8_t ring[32768], block[512];         /* the ring holds two seconds */

if (audio_in_stream(ring, sizeof ring) < 0) return 1;
while (sys_pollchar() < 0) {                    /* until a key */
    uint32_t n = audio_in_take(block, sizeof block);
    if (n) sys_write(fd, n, block);             /* n samples, the oldest first */
    else sys_wait_vblank();
}
audio_in_stop();
if (audio_in_lost()) printf("the card was too slow\n");
```

`sdk/examples/record.c` (`record` on C:) is the whole of such a program: it writes a WAV
file to the card a block at a time, at 15,700 samples a second or at half that after a
seven-tap half-band filter, shows a level bar, and stops at a key or after a given time.
In the emulator it writes two seconds at the full rate to the card and loses nothing
(*measured*, `tests/audioin`).

The audio output is silent while the input is on (one register serves both, [2.8](#the-audio-input)),
and a recording cannot run beside the audio stream or an audio callback. While it records,
the line interrupt takes 314 of the 912 clocks in a line, 34 % of the CPU (*measured* 315:
[2.7](#what-an-interrupt-costs)). The handler has to read the register between one line's
conversion and the next, so **nothing may keep interrupts masked for most of a line while a
recording runs**, or a sample comes out as the sum of two. A flash write to C: masks them
for 0.13 s, so write a recording to D:, or to C: after `audio_in_stop`; the BIOS's own
masked stretches are short, except that sending a byte to the keyboard (a change of its
lights) spoils a sample or two. A recording written to a file as it is plays with `sdplay`.

In the emulator `--audio-in FILE.wav` is the sound at the jack: a PCM WAV of 8 or 16 bits at
any rate, full scale standing for line level, which starts when the program turns recording
on. With a 1 kHz tone as the file and `--audio-wav` for the output, `parrot` prints its three
lines and the output file has the tone again for the second it plays (*measured*). The
emulator converts with the parts at their nominal values and no noise, and the count-to-sample
table undoes exactly those values, so this shows the arithmetic and the software, not what a
board will sound like. `tests/audioin` records tones this way and measures them;
`generated/HARDWARE.md` ("Audio input") has the circuit and what was computed for it, and
`docs/rev2-plan.md` the measurements.

### Slow-scan television

`sdk/sstv.h` sends a framebuffer page as SSTV audio, the amateur-radio picture format that
phone apps such as Robot36 decode from a microphone: Robot 36 (36 s), Robot 72 and Martin M1.
From a program it is one call:

```c
static uint8_t snap[FB_SIZE];
int rc = sstv_send((const uint8_t *)vi.page_addr[0], snap, SSTV_ROBOT36, progress, ctx);
```

It copies the page into `snap` (so the program may draw on afterwards), opens the BIOS
stream with 512-byte buffers, and blocks until the picture has played: a 500 ms 1900 Hz
lead-in, the VIS header, the lines, 500 ms of silence. `progress(line, total, ctx)` is called
as each line starts and may return nonzero to abort. A framebuffer byte is sent as the red,
green and blue that `palette.h` says it shows in the 320-wide color mode, whatever the video
mode is, so a page made in the 640-wide mode has to be turned into a byte a pixel first: the
`sstv` program asks `sys_video_page_mode` and averages each byte's two luminances into one
gray. The pure part of the encoder,
`sstv_encoder_init` and `sstv_encoder_next_pcm`, produces 8-bit PCM at any rate and has no
BIOS dependencies (the `sstv` program's `--wav` option and `tests/sstv` use it). Two details
matter for a clean picture. The sample rate is passed as a fraction, `CPU_CLOCK_HZ` over
`VIDEO_NTSC_LINE_CLOCKS`, because the board's line rate is 15699.761 Hz and
an integer 15700 would slant a Robot 36 picture by two pixels.
And segment lengths come out of one 32.32 fixed-point accumulator, so 30 ms VIS bits and
146.432 ms Martin scans never round against each other. The per-sample work is an NCO step
lookup, a phase add and a sine table read. `sstv` draws
its progress bar straight into the other page rather than printing: a console scroll is
34 ms, enough to underrun the stream and smear a few lines.

### The text editor as a library

`sdk/edit.h` (in `libsys.a`) is the editor behind `EDIT.ELF`, callable from any program
that wants its user to edit a block of text:

```c
#include "edit.h"

struct edit_session s = { 0 };
s.cap = len + 4096;
s.text = malloc(s.cap);                 /* LF line ends; the editor may realloc the block */
memcpy(s.text, source, len);
s.len = len;
s.title = "BASIC program";              /* shown on the status line */
s.start_line = 120;                     /* open with the cursor on this line (0 = the top) */
int rc = edit_run(&s);                  /* EDIT_KEEP, EDIT_DISCARD, or a negative E_* code */
if (rc == EDIT_KEEP) use(s.text, s.len);
free(s.text);
```

With `s.save` left NULL, Ctrl-S ends the session with `EDIT_KEEP`, and Ctrl-Q with unsaved
changes asks "Keep changes?". With a `save(ctx, text, len)` callback, Ctrl-S calls it and the
editor carries on (this is how `examples/edit.c` writes the file), and Ctrl-Q asks "Save?".
The editor draws on framebuffer page 1 and shows it, in the 320-wide mode (it leaves the
640-wide mode with `video_use_320`; the BIOS puts the console's mode back when the program
ends) and in the console's cells (`sys_con_info`, `sys_con_layout`: up to 53 x 24 of them,
inside the margins), so the console on page 0 is
untouched and is shown again on return; whatever the program had on page 1 is overwritten.
It reads the keyboard through `sys_key_event` and empties both keyboard queues before it
returns. It needs about 32 KB of heap for the undo log besides the text. `edit_strip_cr` and
`edit_add_cr` convert CR LF files on the way in and out.

## 1.9 Interrupt hooks

`sys_set_irq_handler(level, fn)` installs `void fn(void)` to be called from the BIOS's
interrupt routine for that level, after the BIOS has done its own work; it returns the previous
hook, and `NULL` removes it. Hooks are removed when the program exits.

| level | interrupt | rate | BIOS work before the hook |
|---|---|---|---|
| 1 | VBLANK | once per frame | acknowledge, `ticks++`, advance the clock; while paddles are measured, collect the frame's result and short the paddle capacitors, or release them if nothing charged in the frame (about 430 clocks, *measured* on rev C3); the repeat of a held key, when one is due ([2.9](#the-bios-decoder)); once a second, until the RP2354B has answered, a request for its status |
| 2 | a byte from the RP2354B | two bytes for a key going down or coming up, four for a report of the mouse | read the byte; when it completes a message, decode a key into the character and key-event queues, or put a mouse report in its queue |
| 3 | DUART | per serial event; three times a frame while two paddles are measured | drain the serial receive FIFO; while paddles are measured, read IPCR, release the capacitors once the discharge is seen, and time the paddle lines |
| 4 | HSYNC | 15.7 kHz | acknowledge, play one sample of the audio stream (or call the audio callback instead); installing a level-4 hook also turns the interrupt on and keeps it on while no stream plays, and switches the BIOS to its slower level-4 handler ([2.7](#what-the-bios-installs)) |

Any other level gives `E_INVAL` (returned as the pointer value). The hook runs in
supervisor mode on the BIOS's stack, with the processor's interrupt mask at the hook's level:
higher levels can still interrupt it (a VBLANK hook can be interrupted by the keyboard, the
serial port and HSYNC), lower levels wait. Rules for hooks: keep them short, use `volatile`
variables to share data with the program, do not call `sys_*` functions (the BIOS is not
re-entrant), and do not use much stack (the supervisor stack is under 7 KB, shared with the
BIOS).

```c
/* vbl.c: a VBLANK hook that counts frames and moves a raster bar. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "hw.h"
#include "syscalls.h"

static volatile uint32_t frames;
static volatile int bar_y;

static void on_vblank(void)                     /* supervisor mode, level 1 */
{
    frames++;
    bar_y = (bar_y + 1) % 240;
}

int main(void)
{
    struct video_info vi;
    sys_video_mode(VIDEO_MODE_320);             /* a byte a pixel, in color */
    sys_video_info(&vi);
    uint8_t *fb = (uint8_t *)vi.page_addr[1];
    memset(fb, 0, 320 * 240);

    sys_set_irq_handler(1, on_vblank);
    sys_video_set_page(1);
    int drawn = -1;
    while (sys_pollchar() < 0) {
        int y = bar_y;                          /* read once: the hook may change it */
        if (y == drawn) continue;
        if (drawn >= 0)
            memset(fb + drawn * 320, 0x00, 320);
        memset(fb + y * 320, HSL(7, 1, 10), 320);       /* orange */
        drawn = y;
    }
    sys_set_irq_handler(1, NULL);
    sys_video_set_page(0);
    printf("%lu frames\n", (unsigned long)frames);
    return 0;
}
```

A program cannot mask interrupts, so data shared with a hook must be safe to read at any
moment: a 16- or 32-bit variable read or written by one instruction is atomic with respect to
interrupts (the 68000 takes interrupts between instructions); a read-modify-write on both sides,
or a structure of several fields, is not. A variable that only one side writes, as `bar_y`
above, avoids the problem.

## 1.10 Exiting and chaining

* Returning from `main(argc, argv)` or calling `exit(n)` runs the `atexit` handlers and
  static destructors, flushes stdio and calls `sys_exit(n)`. The BIOS closes the program's files (and `/dev/ttya`), stops the audio
  stream at once (buffers still queued are dropped; call `sys_audio_last(NULL, 1)` before
  exiting if the end of the sound matters), turns recording off and puts the audio output back to the silence level, removes its hooks and
  audio callback, restores its
  interrupt enables, turns off the LEDs, selects page 0, puts back the video mode the
  monitor's `mode` command last set, prints
  `[exit n]` if n is not 0 and returns to the monitor prompt. It leaves the repeat of a
  held key as the program set it (`sys_key_repeat`), with the margins and the clock: those
  are the machine's settings.
* `sys_exec(path, args)` loads another ELF in place of the running program and starts it with
  `argv[0]` = `path` and `args` split on blanks, double quotes grouping a word (at most 32
  words with `argv[0]`, 511 bytes; `NULL` for none; no wildcard expansion).
  `path` is an ordinary path, with the full name (`"C:/HELLO.ELF"`): there is no search path
  and no `.ELF` is added.
  It returns only on failure, and only if the failure is found before anything is overwritten:
  `E_NOENT` (no such file), `E_NOEXEC` (not a loadable 68000 ELF), `E_NOMEM` (does not fit the
  user region), `E_NAMETOOLONG`, `E_FAULT`, `E_NODEV`/`E_IO` (card problems). The caller's open
  files and hooks are released first. When the new program exits, control goes to the monitor,
  not back to the caller; a menu program that wants to come back must be `sys_exec`'d again.
  Flush stdio before calling it (`fflush(stdout)`), since the caller's buffers vanish.
* A program loaded with `run` and restarted with `go` finds its `.data` as the first run left
  it (newlib's stdio state included), so use `run` again.
* The current drive and directories stay as the program left them ([1.7](#17-files-and-directories)).

**Scripts.** A `.CMD` file is a monitor script: its lines are executed as if typed (they are not
echoed), up to 127 characters each. A line whose first word starts with `#` or `;`, or is
`rem`, is a comment; `echo text` prints; `exit` ends the script early. A line that runs a
program does not end the script: the BIOS keeps the script's path and the offset of the next
line, and when the program ends, by exiting or by a crash, the monitor carries on with that
line. So a script can chain programs, which a program cannot do with `sys_exec` (there is no
way back to the caller). A script runs another by naming it, up to 4 deep. ESC aborts all
scripts between lines (an ESC typed while a program runs, and not read by it, counts) and
empties the keyboard queue; without an ESC, keys typed while a script runs stay in the queue
for the next program or the prompt. `name` at the prompt
runs `NAME.CMD` through the search path ([1.2](#what-the-monitor-does-with-the-command-line)),
and `C:/AUTOEXEC.CMD` runs at reset unless ESC is pressed during the POST. The one in
`flashfs/AUTOEXEC.CMD`, which `make flash` puts on C:, only prints a line; `date` (ask for the
time), `D:` (start on the card) and program names are typical additions.

## 1.11 System call reference

All calls are `TRAP #15` with the number in D0.W, integer arguments in D1, D2, D3, pointer
arguments in A0, A1 (in the order listed), the result in D0.L; all other registers are
preserved. The `sys_*` C functions in `libsys.a` do the register shuffling. A trivial call such
as `sys_ticks()` costs about 450 clocks (*measured*), so do not make system calls in inner
loops. Errors are negative `E_*` values from `syscalls.h`. Every pointer argument (buffers,
structures, strings) must point into user RAM, 0x008000-0x0FFFFF, and a buffer must fit there
entirely, otherwise `E_FAULT`; a path must also end within 128 bytes. Paths follow
[1.7](#17-files-and-directories): an optional drive `C:` or `D:`, otherwise the current drive,
and relative to the drive's current directory without a leading `/`. The exception is the audio stream (30-32): its buffers belong
to the BIOS, `sys_audio_next` and `sys_audio_last` accept only the buffer the BIOS last
handed out, and `sys_read` accepts that buffer as its destination while the stream is open,
so a file of samples can stream straight into it (`sdk/examples/sdplay.c` does this).

| # | prototype | description, results and errors |
|---|---|---|
| 0 | `void sys_exit(int code)` | End the program: close its files, switch paddle measuring off, stop the audio stream (queued buffers are dropped), turn recording off, drop hooks and audio callback, restore interrupt enables, audio to the silence level, LEDs off, select page 0, put back the video mode the monitor's `mode` last set, print `[exit code]` if the code is not 0, return to the monitor. Does not return. |
| 1 | `int sys_putchar(int c)` | Write a character to the video console (page 0). Returns `c & 0xFF`. |
| 2 | `int sys_getchar(void)` | Wait for a character from the keyboard; returns it (0..255). |
| 3 | `int sys_pollchar(void)` | Next keyboard character, or -1 if none. |
| 4 | `int sys_puts(const char *s)` | Write a NUL-terminated string to the video console, no newline added. Returns the number of characters, or `E_FAULT` if `s` does not start in user RAM (an unterminated string stops at the end of RAM). |
| 5 | `int sys_serial_putc(int c)` | Write a raw byte to serial port A (no `\n` translation), waiting for the transmitter (260 us a byte). The port is free for programs after the POST; see also `/dev/ttya`. Returns `c & 0xFF`. |
| 6 | `int sys_serial_getc(void)` | Next byte from serial port A's receive ring (512 bytes, filled by interrupt; reads of `/dev/ttya` drain the same ring), or -1 if none. Does not wait. |
| 7 | `uint32_t sys_ticks(void)` | Frames since boot (VBLANK count; 59.92 Hz). |
| 8 | `void sys_wait_vblank(void)` | Wait until the tick count changes (the next VBLANK interrupt, at the start of vertical sync). |
| 9 | `int sys_video_info(struct video_info *info)` | Fill in width, height, bpp, bytes per line, both page addresses, the current page and the video standard, for the video mode in use: 320, 240, 8, 320, or in the 640-wide mode 640, 240, 4, 320. `standard` is always `VIDEO_STD_NTSC`. 0, or `E_FAULT` if the structure is not in user RAM (`NULL` included). |
| 10 | `int sys_video_set_page(int page)` | Display page 0 or 1 from the next frame on. 0, or `E_INVAL`. |
| 11 | `int sys_open(int flags, const char *path)` | Open a file on C: or D:. `flags`: `O_RDONLY`, `O_WRONLY` or `O_RDWR`, plus `O_CREAT` (create if missing), `O_TRUNC`, `O_APPEND` (every write goes to the end); the last three need write access, else `E_INVAL`. Returns a descriptor 3..10, or `E_NOENT` (no such file or directory on the way, or the path names a directory), `E_NAMETOOLONG` (a name longer than 63 characters or malformed), `E_NFILE` (8 open), `E_NOSPC` (directory full, or the file is read-only), `E_NODEV` (no card / no FAT volume), `E_INVAL` (bad flags, or a drive other than C: and D:), `E_IO`, `E_FAULT`. A path starting with `/dev/` opens a device instead: `/dev/ttya` (serial port A) needs no card, honors the access mode and ignores `O_CREAT`/`O_TRUNC`/`O_APPEND`; any other `/dev/` name is `E_NOENT`. |
| 12 | `int sys_close(int fd)` | Close a file or device; 0 (also for 0..2), or `E_BADF`. Closing a file written on C: writes the flash (about 0.15 s with interrupts masked, [1.7](#writing-to-c)). |
| 13 | `int sys_read(int fd, unsigned len, void *buf)` | Read up to `len` bytes; returns the count (0 at end of file) or `E_BADF`, `E_IO`, `E_FAULT`. On fd 0 (the keyboard), waits for one character and returns whatever else is already queued (no echo, no line editing); a `/dev/ttya` descriptor does the same on the serial receive ring. `E_BADF` on fd 1, 2. `buf` must be in user RAM, or inside the BIOS audio buffers while an audio stream is open (spec rev 8). |
| 14 | `int sys_write(int fd, unsigned len, const void *buf)` | Write `len` bytes; returns `len`, or `E_NOSPC` (volume full), `E_BADF`, `E_IO`, `E_FAULT`. On fd 1, 2: to the video console. On a `/dev/ttya` descriptor: raw bytes to serial port A, waiting for the transmitter. `E_BADF` on fd 0. On C:, a write that crosses into another 8 KB erase sector writes the previous one to the flash first. |
| 15 | `int sys_lseek(int fd, int offset, int whence)` | `SEEK_SET`/`SEEK_CUR`/`SEEK_END`; returns the new offset, or `E_INVAL` (negative result, bad `whence`, console fds, devices), `E_BADF`. Seeking past the end of a writable file extends it. |
| 16 | `int sys_opendir(const char *path)` | Open a directory (`""` or `"."` for the current one, `"/"` for the root of the current drive, `"D:"` for D:'s current directory, `"D:/"` for its root); returns a handle 0..3, or `E_NOENT`, `E_NAMETOOLONG`, `E_NFILE` (4 open), `E_NODEV`, `E_INVAL`, `E_IO`, `E_FAULT`. |
| 17 | `int sys_readdir(int handle, struct dirent *ent)` | Next entry: 1 and `*ent` filled, 0 at the end, or `E_BADF`, `E_IO`, `E_FAULT`. `name` is the long name (the 8.3 name if the entry has no long one), `mtime` the modification time in seconds since 1970 (0 if none). FatFs leaves out the `.` and `..` entries of subdirectories. |
| 18 | `int sys_closedir(int handle)` | Close a directory handle; 0 or `E_BADF`. |
| 19 | `int sys_sd_read_block(uint32_t lba, void *buf)` | Read one 512-byte block at absolute card address `lba` (initializes the card if needed). 0, or `E_INVAL` (beyond the card), `E_IO`, `E_FAULT`. |
| 20 | `int sys_sd_write_block(uint32_t lba, const void *buf)` | Write one 512-byte block. Same results. Bypasses the filesystem. |
| 21 | `void *sys_set_irq_handler(int level, void *handler)` | Install `void handler(void)` for level 1..4, called from the BIOS interrupt routine in supervisor mode; returns the previous handler; `NULL` removes it. Level 4 also enables the HSYNC interrupt. `(void *)E_INVAL` for another level. |
| 22 | `int sys_mem_info(struct mem_info *info)` | `user_start` 0x008000, `user_end` 0x0DA800, `user_end_without_fb1` 0x0ED400. 0, or `E_FAULT` (structure not in user RAM). |
| 23 | `int sys_con_set_cursor(int x, int y)` | Move the console cursor; 0, or `E_INVAL` outside the columns and rows `sys_con_info` reports. |
| 24 | `int sys_con_clear(void)` | Clear the console (page 0); 0. |
| 25 | `int sys_con_info(struct con_info *info)` | Columns, rows, cursor position: 53 x 24 after reset, 80 x 24 in the 640-wide mode, fewer with a margin set. 0, or `E_FAULT` (structure not in user RAM). |
| 26 | `int sys_exec(const char *path, const char *args)` | Replace the program with another ELF (see 1.10). `path` as for `sys_open`, with no search path. Returns only on failure: `E_NOENT`, `E_NOEXEC`, `E_NOMEM`, `E_NAMETOOLONG`, `E_NODEV`, `E_IO`, `E_FAULT`, `E_INVAL`. |
| 27 | `int sys_key_event(void)` | Next raw key event (bits 7..0 the key's code, which is its PS/2 set-2 scan code; `KEY_RELEASE` bit 8; `KEY_EXTENDED` bit 9), or -1. A held key comes again as presses, as `sys_key_repeat` has set. |
| 28 | `void sys_sleep_ms(uint32_t ms)` | Busy-wait `ms` milliseconds: `ms * 60 / 1000` whole frames, then a calibrated loop for the rest. |
| 29 | `int sys_set_audio_cb(void *cb)` | Install `void cb(void)` to be called once per video line (15.7 kHz) from the HSYNC interrupt, in supervisor mode at level 4. The callback owns `IO_AUDIO` (it should write one sample per call, as its first act: a write that arrives while the hardware counts out a pulse waits up to 128 clocks, and the callback is entered between two counts); the audio stream is not played while it is installed, and `sys_audio_start` fails. `NULL` removes it. Returns 0. |
| 30 | `uint8_t *sys_audio_start(unsigned bufsize)` | Open the audio stream: unsigned 8-bit samples (128 = silence) played one per video line (15,700 Hz) from the BIOS's `AUDIO_NBUF` = 3 buffers of `AUDIO_BUF_MAX` = 512 bytes, of which the program fills `bufsize` (1..512) each. Drops anything queued, turns recording off if it was on, sets the output to the idle level 0x80 and returns the first buffer to fill; nothing plays until it is handed in. Non-blocking. NULL if `bufsize` is out of range or an audio callback is installed. The buffer is BIOS RAM below `USER_BASE`; `sys_read` may still fill it while the stream is open. |
| 31 | `uint8_t *sys_audio_next(const uint8_t *filled, int block)` | Queue the filled buffer (the one last returned) for playing and return the next free buffer. If none is free: `block` != 0 waits, with interrupts running, until the playing buffer finishes (this paces the program to the audio rate); `block` = 0 returns NULL, and the handed buffer is still queued. `filled` = NULL hands nothing in and only asks for a free buffer. NULL also if the stream is not open or `filled` is not the buffer the program holds. Turns the line interrupt on when a buffer is queued with nothing playing. |
| 32 | `int sys_audio_last(const uint8_t *filled, int block)` | Queue the final buffer (`filled` may be NULL) and close the stream; `block` != 0 waits until everything queued has played. After the last byte the BIOS writes the idle level 0x80 and switches the line interrupt off. 0, or `E_INVAL` if the stream is not open. |
| 33 | `int sys_unlink(const char *path)` | Delete a file or an empty directory. 0, or `E_NOENT`, `E_EXIST` (directory not empty), `E_ACCES` (read-only entry), `E_NAMETOOLONG`, `E_NODEV`, `E_INVAL`, `E_IO`, `E_FAULT`. |
| 34 | `int sys_rename(const char *oldpath, const char *newpath)` | Rename or move a file or directory within `oldpath`'s volume. `newpath` is resolved as a path on that volume, against its current directory (a bare name does not stay in `oldpath`'s directory), and a drive letter in it is ignored. 0, or `E_NOENT`, `E_EXIST` (`newpath` exists), `E_NAMETOOLONG`, `E_NODEV`, `E_INVAL`, `E_IO`, `E_FAULT`. |
| 35 | `int sys_mkdir(const char *path)` | Create a directory. 0, or `E_EXIST` (the name is taken), `E_NOENT` (no parent), `E_NOSPC`, `E_NAMETOOLONG`, `E_NODEV`, `E_INVAL`, `E_IO`, `E_FAULT`. |
| 36 | `int sys_chdir(const char *path)` | Set the current directory of the path's volume; `"X:"` alone makes X the current drive instead. `chdir("D:/GAMES")` sets D:'s directory without switching to D:. The setting is global: it outlives the program. 0, or `E_NOENT`, `E_NAMETOOLONG`, `E_NODEV`, `E_INVAL`, `E_IO`, `E_FAULT`. |
| 37 | `int sys_getcwd(unsigned len, char *buf)` | The current drive and directory as `"X:/dir/sub"` into `buf` (`len` bytes, NUL included). Returns the length, or `E_INVAL` (does not fit), `E_NODEV` (the current volume is not mounted), `E_FAULT` (also for `len` 0). |
| 38 | `uint32_t sys_time(void)` | The BIOS clock: seconds since 1970-01-01 00:00, local time; 0 if it has not been set since reset ([1.6](#16-timing)). |
| 39 | `int sys_set_time(uint32_t secs)` | Set the clock (the monitor's `date` command uses it). 0 stops it again ("not set"). Returns 0. |
| 40 | `int sys_joystick(void)` | The Atari port's switches as a mask, 1 = closed: `JOY_UP`, `JOY_DOWN`, `JOY_LEFT`, `JOY_RIGHT`, `JOY_FIRE` (one read of the DUART input port; nothing to set up). With paddles plugged in, left and right are the paddle buttons and up and down are the paddles' charge lines, meaningless as switches ([1.4](#joystick-and-paddles)). |
| 41 | `int sys_paddles(struct paddles *p)` | Copy the last complete paddle measurement into `*p`: `a`, `b` 0..`PADDLE_FULL` (1023 = 12 ms, the nominal full scale; longer reads 1023), `valid` with `PADDLE_A_VALID`/`PADDLE_B_VALID` for the lines that fell during the frame (clear: no paddle, or at the end of its travel; the value is then 1023), `frame` the tick count of the measurement. The first call switches measuring on and returns `valid` 0; results follow one or two frames later. While it is on the BIOS owns the DUART's counter/timer and ACR and needs `IMR_IPC` set. `p` = NULL switches measuring off (capacitors shorted, ACR and IMR back to the serial values); so does program exit. 0, or `E_FAULT`. |
| 42 | `int sys_video_safe(struct video_safe *safe)` | The part of the page the display shows, as last set: `x`, `y` of its top left corner, `width`, `height`, in units of the 320 x 240 page whatever the video mode (the SDK's `video_safe_pixels` gives pixels of the mode in use). The whole page after reset. 0, or `E_FAULT`. |
| 43 | `int sys_set_video_safe(const struct video_safe *safe)` | Set that rectangle (what the monitor's `margin` calls). The console is laid out again inside it in whole cells, centered, and repainted from its copy of the text; lines that no longer fit are cut off at the right and dropped from the top. The setting lasts until reset. 0, or `E_INVAL`, with nothing changed, if the rectangle leaves the page or is smaller than 242 x 200; `E_FAULT`. |
| 44 | `int sys_con_layout(struct con_layout *layout)` | Where the console's cells are on the page: `x`, `y` of the top left pixel of cell (0, 0) and `cell_width`, `cell_height`, in pixels of the video mode in use (6 x 10 in the 320-wide mode, 8 x 10 in the 640-wide). `x` is even. 0, or `E_FAULT`. |
| 45 | `int sys_video_mode(int mode)` | Set the video mode and return the one that was on; a negative `mode` only asks. `VIDEO_MODE_HIRES` (640 pixels a line of four bits, luminance only) and `VIDEO_MODE_MONO` (no color burst, no chroma) added together: `VIDEO_MODE_320` is 0, `VIDEO_MODE_640` both. The console lays itself out for the mode and repaints its text; the pages are not converted. The mode goes back to the monitor's when the program ends. `E_INVAL` for a mode with other bits. |
| 46 | `int sys_audio_rec(int on)` | Turn the `AUDIO` register to recording (1) or back to playing (0) and return what it was; a negative argument only asks. While it records the audio output is silent and the register advances once a video line by the count of one conversion of the audio input ([2.8](#the-audio-input)); with this call alone the program takes the samples itself, from an audio callback; `sys_audio_rec_start` has the BIOS take them. Turning it off also ends a recording begun with `sys_audio_rec_start`. `E_INVAL`, with nothing changed, while an audio stream is open. Opening a stream and the end of the program turn recording off. |
| 47 | `int sys_audio_rec_start(uint8_t *buf, uint32_t size, int loop)` | Record from the audio input into `buf`: recording is turned on and the line interrupt stores one sample a video line, an unsigned byte with 128 for silence, as the stream plays them. `loop` 0: it stops by itself when `size` bytes are stored. `loop` not 0: `buf` is a ring, and the program must take the samples out before they are overwritten. It returns when the first sample is due, a few lines later. End it with `sys_audio_rec(0)`. `E_INVAL` for a size of 0, while an audio stream is open or while an audio callback is installed; `E_FAULT` if the buffer is not in the program's memory. The SDK's `audio_in_start` and `audio_in_stream` wrap it ([1.8](#recording)) |
| 48 | `uint32_t sys_audio_rec_count(void)` | Samples stored since `sys_audio_rec_start` (it goes on past `size` for a ring: the newest is at (count - 1) modulo `size`). It stays readable after the recording is ended, until the next begins or the program ends |
| 49 | `int sys_video_page_mode(int page)` | The video mode (`VIDEO_MODE_*`) the picture on a page was made for. Page 0, the console's: the mode in use. Page 1: the mode in use when a program last had it on show (noted by `sys_video_set_page(1)`, and by `sys_video_mode` while page 1 is on show; not by the BIOS's return to the monitor when a program ends or faults, nor by the monitor's `page` and `mode`); `VIDEO_MODE_320` until then. `E_INVAL` for another page |
| 50 | `int sys_mouse(struct mouse *m)` | Everything the mouse has done since the last call, added up: `dx`, `dy` (counts, right and down positive), `wheel` (notches, toward the user positive), `buttons` now, `pressed` and `released` among what was taken, `tick`, `flags` (`MOUSE_WHEEL`, `MOUSE_OVERRUN`). Returns the number of reports in the sum (0: nothing new), `E_NODEV` if there is no mouse, `E_FAULT`. ([The mouse](#the-mouse)) |
| 51 | `int sys_mouse_next(struct mouse *m)` | The oldest report in the mouse's queue, by itself, in the same structure. 1, or 0 if none is waiting; `E_NODEV`, `E_FAULT`. The queue holds `MOUSE_QUEUE` (64); a full one adds new reports into its newest entry and marks it `MOUSE_OVERRUN`. |
| 52 | `int sys_key_repeat(int delay, int every)` | Set the repeat of a held key, in frames: `delay` before the first repeat (1 to `KEY_REPEAT_MAX` = 255; 0 = no repeat), `every` from one repeat to the next (1 to 255); a negative value leaves that one alone. Returns the setting from before as `delay * 256 + every` (`KEY_REPEAT_DELAY` = 30 and `KEY_REPEAT_EVERY` = 3 after a reset), or `E_INVAL` with nothing changed. The setting stays when the program ends. ([The repeat of a held key](#the-repeat-of-a-held-key)) |

Any other number returns `E_NOSYS`. The constants and structures (`O_*`, `SEEK_*`, `ATTR_*`,
`VIDEO_STD_NTSC`, `VIDEO_MODE_*`, `KEY_*`, `AUDIO_BUF_MAX`, `AUDIO_NBUF`, `JOY_*`, `PADDLE_FULL`, `PADDLE_A_VALID`,
`PADDLE_B_VALID`, `E_*`, `struct video_info`, `struct mem_info`, `struct video_safe`,
`struct con_layout`, `struct con_info`,
`struct dirent`, `struct paddles`) are in `generated/syscalls.h`. The hardware constants of the
port (`JOY_IP_*`, `JOY_OP_DISCHARGE`, `PADDLE_FULL_SCALE_US`, `JOY_ACR_PADDLES`) are in
`generated/hw.h`.

| code | value | meaning here |
|---|---|---|
| `E_NOENT` | -2 | no such file or directory, or no such `/dev/` device |
| `E_IO` | -5 | card error (after a failed file call, the next call re-initializes the card), or a flash erase/program failure on C: |
| `E_NOEXEC` | -8 | not a loadable ELF |
| `E_BADF` | -9 | bad descriptor or wrong direction |
| `E_NOMEM` | -12 | ELF does not fit the user region |
| `E_ACCES` | -13 | `sys_unlink` of a read-only entry |
| `E_FAULT` | -14 | pointer outside user RAM, or a path not ended within 128 bytes |
| `E_EXIST` | -17 | the name exists (`sys_rename`, `sys_mkdir`), or the directory is not empty (`sys_unlink`) |
| `E_NODEV` | -19 | no card, or no FAT volume on it (or an unformatted C:) |
| `E_INVAL` | -22 | bad argument, a drive letter other than C: and D:, or `sys_audio_rec` or `sys_audio_rec_start` while a stream is open |
| `E_NFILE` | -23 | too many open files or directories |
| `E_NOSPC` | -28 | volume or directory full |
| `E_NAMETOOLONG` | -36 | a name longer than 63 characters, or malformed |
| `E_NOSYS` | -38 | no such system call |

`E_NOTDIR`, `E_ISDIR` and `E_ROFS` are defined by the ABI but the current BIOS does not
return them from system calls (`E_NOSPC` also stands for FatFs's "access denied", which
includes opening a read-only file for writing).

---

# Part 2: Programming the hardware directly

## 2.1 Ground rules

### Nothing is protected

The glue logic never looks at the 68000's function-code pins (CPLD1's inputs are A1..A23, AS,
UDS, LDS and R/W), so supervisor and user mode see exactly the same address space. A program
started by the monitor runs in user mode, but it can read and write every RAM location
(including the exception vectors at 0x000000 and the BIOS's data), every I/O register, the
soft switches, the DUART and the flash. User mode only takes away the privileged
instructions: the program cannot change the interrupt mask, cannot `stop`, `reset` or `rte`,
and cannot touch USP.

### Getting into supervisor mode

The vector table lives in RAM (the BIOS copies it there from the ROM after the RAM test), so
a program can install its own TRAP handler and call it. This is the clean way to run code with
interrupts masked:

```c
/* uint32_t super_call(uint32_t (*fn)(uint32_t), uint32_t arg): fn(arg) in supervisor
 * mode at IPL 7, through TRAP #0. The C callee saves what it uses (d2-d7/a2-a6). */
#define TRAP0_VECTOR_ADDR 0x080UL               /* vector 32 */
void trap0_handler(void);
uint32_t super_call(uint32_t (*fn)(uint32_t), uint32_t arg);
__asm__(
    "	.text\n"
    "	.globl	super_call\n"
    "super_call:\n"
    "	movea.l	4(%sp),%a0\n"
    "	move.l	8(%sp),%d1\n"
    "	trap	#0\n"
    "	rts\n"
    "	.globl	trap0_handler\n"
    "trap0_handler:\n"
    "	ori.w	#0x0700,%sr\n"        /* mask levels 1..6 */
    "	move.l	%d1,-(%sp)\n"
    "	jsr	(%a0)\n"
    "	addq.l	#4,%sp\n"
    "	rte\n");                     /* back to user mode, caller's mask */

/* install:  void (*volatile *vec)(void) = (void (*volatile *)(void))TRAP0_VECTOR_ADDR;
 *           old = *vec; *vec = trap0_handler;      ... and put `old` back before exiting */
```

`fn` runs on the BIOS's supervisor stack (under 7 KB below 0x008000), so keep it small. GCC
warns ("array subscript 0 is outside array bounds") about pointers to addresses this close to
zero; `--param=min-pagesize=0` in `CFLAGS` silences it.

### Write-only registers and the BIOS's shadows

INTEN, GPIO and AUDCTL cannot be read back (they read as 0: the CPLD had no room for the read
path). SDIO can: a read returns the levels of the six SD lines, so it needs no shadow. AUDIO
reads back too, since revision 2, because the audio input is read from it
([2.8](#the-audio-input)). The
BIOS keeps private copies of INTEN and GPIO (`inten_shadow`, `gpio_shadow` in `fw/`; they are
not part of the ABI) and rewrites the registers from them:

| register | when the BIOS writes it while your program runs | value |
|---|---|---|
| INTEN | `sys_set_irq_handler`, `sys_set_audio_cb`, `sys_audio_start`, `sys_audio_next`/`sys_audio_last` (when they queue a buffer while none is playing), `sys_exit`, `sys_exec`; and the level-4 handler itself when the stream runs out of buffers | `INTEN_VBLANK \| INTEN_LINK \| INTEN_DUART` (0x000D), plus `INTEN_HSYNC` while an audio callback or level-4 hook is installed or an audio buffer is playing or queued; the level-4 handler writes `inten_shadow` without `INTEN_HSYNC` |
| GPIO | `sys_video_mode` (and the monitor's `mode`); the VBLANK handler when the RP2354B says it has restarted, which writes the same value again for it to hear ([2.9](#talking-to-the-rp2354b)); `sys_exit`/`sys_exec` (and the monitor's `led`) | its shadow: 0, plus `GPIO_HIRES` and `GPIO_MONO` as the video mode has them (0x0024 in the 640-wide mode); the LED bits cleared at exit |
| AUDIO | the level-4 handler once per line while a stream buffer is playing; `sys_audio_start`, `sys_audio_last` (with nothing queued), `sys_audio_rec(0)`, `sys_exit`/`sys_exec` (and the monitor's `beep`) | the next sample of the playing buffer; the idle level 0x80 at `sys_audio_start`, at the end of the stream, when recording is turned off and at exit (after an underrun the last sample stays). No shadow is kept |
| AUDCTL | `sys_audio_rec`, `sys_audio_rec_start`; `sys_audio_start` and `sys_exit`/`sys_exec` if recording was on; the monitor's `info hw`, for 32 lines | `AUDCTL_REC` or 0; the BIOS remembers which |
| SDIO | every card access (file, directory, raw block and exec calls on D:) | 0x3F between transfers (every line released, CLK high); no shadow, the driver writes precomputed words |

So: keep your own copy of anything you write, always write the whole register, assume the
BIOS's next write replaces yours, and restore INTEN through the BIOS when you are done (any
`sys_set_irq_handler` call recomputes and rewrites it). In GPIO write
`GPIO_MONO` and `GPIO_HIRES` as the video mode has them (the RP2354B takes the mode for the
picture it sends over HDMI from the writes to this register, so a write the BIOS did not
make changes that picture as it changes the composite one): `sys_video_mode(-1)` returns the
mode, whose two bits are those two.

The level-4 handler's INTEN write deserves care: it rebuilds the register from the BIOS's
shadow, so if you have written INTEN directly (to mask the keyboard during a transfer, say)
while a stream is playing, the end of the stream (or an underrun) silently undoes your
write. Conversely, if you clear `INTEN_HSYNC` yourself while buffers are queued, the BIOS
still believes it is on: the stream stalls on its last sample, and a blocking
`sys_audio_next` or `sys_audio_last` waits for ever, until something recomputes INTEN.
Change INTEN through the BIOS, or only while no stream is open.

Every time the BIOS recomputes INTEN (the calls in the INTEN row above, all but the
handler's own write) it also looks at **vector 28** at 0x000070: if it points at one of the
BIOS's two level-4 handlers, it is pointed at whichever fits ([2.7](#what-the-bios-installs));
if it points anywhere else, the BIOS assumes the program replaced it and leaves it alone.
`sys_exit` puts a BIOS handler back unconditionally.

### What `sys_exit` restores, and what it does not

`sys_exit` (and `sys_exec`, before loading) closes files, switches paddle measuring off if it
is on (which writes IMR = `IMR_RXRDYA` and ACR = `SERIAL_ACR_VALUE`, stops the counter/timer and
shorts the paddle capacitors), stops the audio stream (dropping
queued buffers), turns recording off (AUDCTL = 0) and writes the idle level 0x80 to AUDIO,
removes hooks and the audio
callback, points vector 28 back at its own level-4 handler and rewrites INTEN, selects
display page 0, puts back the video mode the monitor's `mode` last set (repainting the
console if that changes it), and clears the LEDs. It does **not**
restore: the other exception vectors you replaced, DUART registers you wrote yourself (IMR,
ACR, the counter/timer, OPR, channel B: the paddle switch-off above happens only if
`sys_paddles` switched measuring on), GPIO bits you wrote behind the BIOS's shadow until its next write of that register, SDIO (or the card's state, if you talked to it yourself), or
the flash. A replaced vector that points into your
program becomes a pointer into whatever is loaded next; a DUART interrupt source you enabled
without the BIOS knowing how to clear it will hang the machine at level 3. Put everything back
before exiting, and remember that a crash (exception report) or the NMI button goes straight to
the monitor without running your cleanup: the reset button is the only full recovery.

## 2.2 Memory map

The 68000 has a 24-bit address bus; addresses wrap modulo 16 MB.

| range | region | access | timing | notes |
|---|---|---|---|---|
| 0x000000-0x0FFFFF | RAM (`RAM_BASE`, 1 MB) | r/w, byte/word/long | slot aligned: 4 or 6 clocks | 2x 512Kx8 SRAM, word wide, shared with the video fetch. At reset the ROM is overlaid here (see below). |
| 0x100000-0xDFFFFF | unmapped | | | bus error |
| 0xE00000-0xEFFFFF | ROM (`ROM_BASE`, 1 MB flash window) | read; writes go to the flash chips | 4 clocks, any alignment | 2x SST39SF040, even bytes in U4 (D15..D8), odd in U5 (D7..D0). BIOS image 0xE00000-0xE3FFFF (`ROM_IMAGE_SIZE` 256 KB, word sum zero); 0xE40000-0xEFFFFF (`FLASH_VOL_OFFSET`, `FLASH_VOL_SIZE` 768 KB) the FAT12 volume C:. |
| 0xF00000-0xF0FFFF | IO (`IO_BASE`): CPLD2 registers | **word** access | slot aligned: 4 or 6 clocks | eight 16-bit registers at offsets 0..0x0E, mirrored every 16 bytes |
| 0xF10000-0xF1FFFF | SWITCHES (`SWITCHES_BASE`): CPLD1 soft switches | write (any value) | 4 clocks | offsets 0 and 2; reads return garbage |
| 0xF20000-0xF2FFFF | DUART (`DUART_BASE`): 68681 | **odd-address byte** access | DTACK from the 68681 (0.5-0.8 us, by its data sheet) | registers at 0xF20001..0xF2001F (odd), mirrored every 32 bytes |
| 0xF30000-0xFFFFEF | unmapped | | | bus error |
| 0xFFFFF0-0xFFFFFF | interrupt acknowledge | | | A23..A4 all ones: CPLD1 answers with VPA (autovector) instead of BERR; do not access it as memory |

**Unmapped addresses** assert BERR combinationally: the access ends in a bus-error exception
(vector 2), which the BIOS reports with the fault address, read/write and function code before
returning to the monitor.

**ROM overlay.** A flip-flop set by the reset circuit makes the RAM region read as ROM, so the
68000 fetches its reset vectors from the flash. It clears at the end of the first access to the
real ROM region (the first instruction fetch, since the reset PC points into 0xE0xxxx). Writes
to RAM while the overlay is set are dropped. The `RESET` instruction does not reset the glue,
so software cannot bring the overlay back.

**RAM layout** (`ram_layout` in the spec; `*_BASE`/`*_SIZE`/`*_END` in `hw.h`):

| range | name | contents |
|---|---|---|
| 0x000000-0x0003FF | `VECTORS` | exception vectors, copied from ROM at boot |
| 0x000400-0x007FFF | `SYSDATA` | BIOS `.data`/`.bss` (0x643C bytes, to 0x00683C: the file tables of both volumes, the 8 KB erase-sector cache of C:, the RAM-resident flash routine, the script stack, the console's copy of its text, the three 512-byte audio buffers and the monitor's command history), supervisor stack (the 5.9 KB left) down from `SYS_STACK_TOP` 0x008000 |
| 0x008000-0x0DA7FF | `USER` | program load region (842 KB); user stack down from `USER_STACK_TOP` 0x0DA800 |
| 0x0DA800-0x0ED3FF | `FB1` | framebuffer page 1 (75 KB), free RAM if unused |
| 0x0ED400-0x0FFFFF | `FB0` | framebuffer page 0, the console |

Both pages sit in the top 256 KB quarter of the RAM because CPLD2 supplies the fixed address
bits 19..18 of every video fetch; the page addresses are wired into the CPLDs and cannot be
moved by software.

**Access width rules.** CPLD2 ignores UDS/LDS, so every access to an I/O register is a word
access: use `uint16_t` (the `IO_*` macros do). A byte access to the IO region is undefined. A
long access is two word cycles to consecutive registers (`move.l` to INTSTAT also writes INTEN).
The DUART is on D7..D0 only: use byte accesses at the odd addresses (the `DUART_*` macros);
an even-byte or word access still selects the chip and returns undefined data (a read can pop
the receive FIFO into the wrong lane), and offsets 5 and 21 (CRA, CRB) must never be read.
Words and longs in RAM must be at even addresses (the 68000 raises an address error
otherwise).

## 2.3 The bus and video time-slicing

### The slot

CPLD1 divides the 28.636 MHz oscillator by two for the CPU and runs everything else on the
fast clock's edges E0..E7: eight fast clocks make one **slot** of 4 CPU clocks (279 ns),
which is also exactly one cycle of the NTSC color subcarrier, and that is where the color
comes from ([2.4](#24-the-framebuffer)). Every slot does the same thing:

| edge | SRAM side (`docs/architecture.md` section 2) |
|---|---|
| E1 | video address on the SRAM (CPLD1 drives MA16..MA0, CPLD2 MA18..MA17) |
| E2 | SRAM output enable, if this slot fetches video |
| E4 | CPLD2 latches the video word; the CPU's address goes on the SRAM; **decision**: if AS is low for a RAM or IO address that has not been serviced, service it in this slot (DTACK on) |
| E5 | transceivers on (RAM), IOCS (I/O) |
| E6 | write strobe for a RAM write |
| E0 | everything off; the CPU cycle ends |

The first half of every slot belongs to the video, the second half to the CPU. During the
160 active slots of each visible line the video half reads one word (two pixels); in blanking
it reads nothing; either way the CPU half is always there. **The video never takes a bus cycle
away from the CPU.** The CPU's peak RAM bandwidth is one word per slot, 3.58 M accesses/s, which
is also the fastest a 68000 bus cycle can go (4 clocks).

### The alignment penalty

A RAM or I/O cycle is serviced in the first slot whose E4 already sees AS low:

| CPU bus cycle starts (S0) at | serviced | length |
|---|---|---|
| E0 (slot boundary) | this slot | 4 clocks |
| E4 (mid-slot) | next slot | 6 clocks |
| E2 or E6 (odd phase) | | 7 or 5 clocks; only right after reset |

Every serviced cycle ends at E0, and 68000 internal operations come in 2-clock units, so in
steady state each RAM or I/O access costs **4 clocks if it starts on a slot boundary and 6 if
it starts half way**. In practice: with code and data in RAM, the gap of internal (non-bus)
clocks before each bus cycle is rounded up to a multiple of 4. Instructions that are pure bus
cycles or have internal time in multiples of 4 run at book speed; the others gain 2 clocks:

| instruction | book | from RAM |
|---|---|---|
| `move.l (a0)+,(a1)+` | 20 | 20 |
| `movem.l d1-d7/a1-a6,-(a0)` (13 regs) | 112 | 112 |
| `addq.l #1,d0` | 8 | 8 |
| `dbf d0,loop` (taken) | 10 | 12 |
| `bra.s`, `bcc.s` taken | 10 | 12 |
| `lsl.w #2,d0` | 10 | 12 |
| `move.w (a0),d0` | 8 | 8 |

ROM and SWITCHES cycles get an immediate DTACK and take 4 clocks at any phase, so **code
fetched from the flash never pays the penalty** for its fetches, only for its RAM and I/O data
accesses (this is why the BIOS's inner loops are fast). `docs/architecture.md` estimates
roughly 10 % loss for code in ROM with data in RAM, 15-25 % for code in RAM, compared with an
unshared bus. The emulator charges book timings only (it does not model the penalty), so
programs tuned in the emulator run correspondingly slower on the board. Flash reads are also
the cheapest data source: a lookup table in the free flash area costs 4 clocks per access with
no alignment rule (see [Flash](#212-the-flash-rom)).

DUART cycles are not slot aligned: CPLD1 releases DTACK and the 68681 answers about 2-3 of
its 3.6864 MHz clocks after chip select (0.5-0.8 us), so each DUART register access costs
several times a RAM access. Two DUART cycles in a row (`bset`, `or.b`, a move between two of
its registers) cost a little more still: the 68681 wants its chip select high for 90 ns
between cycles, which the 68000 at this clock does not leave, so CPLD1 holds the second
select back until four fast clocks (105 to 140 ns) after the first ended
(`docs/architecture.md` section 3). The one write that can wait longer than any of these is a
write to AUDIO that arrives while the register counts ([2.8](#28-audio)).

**Do not use `TAS`** on RAM or I/O: its read-modify-write cycle holds AS low across both
halves and the slot logic will not service the write half. GCC does not generate it.

## 2.4 The framebuffer

* 320x240 pixels, 8 bits per pixel (`VIDEO_BPP`): bits 7..5 hue, bit 4 saturation, bits
  3..0 luminance (`HSL(h, s, l)` packs them). No palette and no encoder chip: CPLD2 puts the
  luminance bits on four pins into a resistor DAC, makes the chroma on three more pins as a
  square wave at the subcarrier frequency, and adds composite sync; resistors sum the eight
  pins and an emitter follower drives the jack (`docs/architecture.md` section 4;
  `generated/HARDWARE.md`, "Video output network", has the resistors and the levels computed
  from them).
* **Hue is phase.** A slot is one subcarrier cycle, and the chroma square wave of hue n
  leads the color burst by n eighths of a cycle, 45 degrees a step. The saturation bit
  switches the square wave on or off; its amplitude is the same at every luminance, about
  1.5 times the burst's, which is why the colors are pale. A line is exactly 228 subcarrier
  cycles, so the pattern does not crawl from line to line or frame to frame.
* **The 640-wide mode** (`GPIO_HIRES`, set through `sys_video_mode`) shows each byte as two
  pixels of four bits, luminance only, the high nibble on the left: `VIDEO_HIRES_WIDTH` =
  640 pixels of `VIDEO_HIRES_BPP` = 4 bits in the same 320 bytes a line. `GPIO_MONO` removes
  the burst and the chroma, in either width.
* Rows are `VIDEO_BYTES_PER_LINE` = 320 bytes, contiguous; a page is `FB_SIZE` = 76,800 bytes
  (0x12C00). Pixel (x, y) is at `page + 320*y + x`. Both page addresses and 320 are multiples
  of 4, so every row is long aligned.
* `FB_PAGE0_ADDR` = 0x0ED400 (`FB0_BASE`, shown after reset, the console) and `FB_PAGE1_ADDR`
  = 0x0DA800 (`FB1_BASE`).
* The video reads one word per slot: the byte at the even address is the left pixel. Each
  pixel lasts 2 CPU clocks (140 ns, 7.16 MHz; a pixel of the 640-wide mode half that); a
  visible line is 640 clocks, 44.7 us, about 85 % of the standard active line, so the
  picture has borders left and right on a display that shows the whole line.
* What an ideal NTSC set makes of each of the 256 bytes is modeled in `generated/palette.h`
  (`video_rgb`, and `video_nearest` for the way back). It is a model, computed by
  `tools/gen.py` from the resistors in the spec, not a measurement; the emulator draws with
  it.

### Selecting the displayed page

Writing any value to `SW_PAGE0` (0xF10000) or `SW_PAGE1` (0xF10002) sets CPLD1's page
flip-flop (`SW_PAGE0_SET()`, `SW_PAGE1_SET()` in `hw.h`). The video address counter reloads
from it at the start of line 0, the first visible line, so the switch **always takes effect at
the start of the next frame**, whenever it is written: a write during the visible lines does
not disturb the frame being displayed. `sys_video_set_page` does exactly this write and also
records the page for `sys_video_info`; if you write the switch yourself, `current_page` from
`sys_video_info` is stale. `sys_exit` selects page 0.

Tear-free double buffering therefore needs only one rule: do not draw into a page while it is
being displayed. After writing the switch for page B during frame N, page A is displayed until
the end of frame N's line 239; it is free from line 240 on. The VBLANK interrupt (line 243) is a
convenient, slightly late signal for that. Single-buffered drawing is possible if you update
only during the vertical blank (22 lines = 20,064 clocks from line 240; 19 lines =
17,328 clocks after the VBLANK interrupt) or only in rows the beam has already passed (racing
the beam, [2.5](#25-video-timing-and-finding-the-beam)).

### Filling fast

`memset` of a page takes about 1.75 frames (*measured* 35 frames for 20). `movem.l` moves 13 registers (52 bytes)
per instruction with no internal cycles, so it runs at book speed even from RAM; this fill
takes 0.75 frames per page (*measured* 45 frames for 60 fills):

```c
/* void fill_page(void *page, uint32_t value): FB_SIZE bytes; 76800 = 1476 * 52 + 48 */
void fill_page(void *page, uint32_t value);
__asm__(
    "	.text\n"
    "	.globl	fill_page\n"
    "fill_page:\n"
    "	movem.l	%d2-%d7/%a2-%a6,-(%sp)\n"
    "	movea.l	48(%sp),%a0\n"             /* page */
    "	move.l	52(%sp),%d0\n"             /* value */
    "	adda.l	#76800,%a0\n"              /* fill downwards from the end */
    "	move.l	%d0,%d1\n	move.l	%d0,%d2\n	move.l	%d0,%d3\n"
    "	move.l	%d0,%d4\n	move.l	%d0,%d5\n	move.l	%d0,%d6\n"
    "	move.l	%d0,%d7\n	movea.l	%d0,%a1\n	movea.l	%d0,%a2\n"
    "	movea.l	%d0,%a3\n	movea.l	%d0,%a4\n	movea.l	%d0,%a5\n"
    "	move.w	#1476-1,%a6\n"
    "	exg	%d0,%a6\n"                 /* d0 = count, a6 = value */
    "1:	movem.l	%d1-%d7/%a1-%a6,-(%a0)\n"  /* 13 longs = 52 bytes */
    "	dbf	%d0,1b\n"
    "	movem.l	%d1-%d7/%a1-%a5,-(%a0)\n"  /* the last 48 bytes */
    "	movem.l	(%sp)+,%d2-%d7/%a2-%a6\n"
    "	rts\n");
```

The loop is 112 + 12 clocks per 52 bytes, about 183,000 clocks per page: 77 % of a frame.

### Page 1 as RAM

A program that does not double buffer can use 0x0DA800-0x0ED3FF as 75 KB of ordinary RAM
(`mem_info.user_end_without_fb1`). The ELF loader will not place segments there; use a
pointer.

## 2.5 Video timing and finding the beam

All horizontal quantities are CPU clocks (14.318 MHz) and multiples of the 4-clock slot. The
spec's origin is the first visible pixel; the V counter advances at the start of horizontal
sync, so a line as the counters see it runs sync, back porch, visible, front porch. There is
one timing table:

| | |
|---|---|
| clocks per line (`VIDEO_NTSC_LINE_CLOCKS`) | 912 (228 slots, 228 subcarrier cycles) |
| visible (`H_ACTIVE`) | 640 clocks, 160 slots, 320 pixels |
| front porch / sync / back porch | 80 / 68 / 124 |
| color burst | 10 cycles, starting 19 slots (76 clocks) after the leading edge of sync |
| line rate | 15,699.8 Hz (63.70 us) |
| lines per frame (`LINES`) | 262 |
| visible lines | 0-239 |
| bottom border (`V_BOTTOM`) | 240-242 |
| vertical sync (`V_SYNC`) | 243-245 |
| top border (`V_TOP`) | 246-261 |
| clocks per frame (`VIDEO_NTSC_FRAME_CLOCKS`) | 238,944 (16.69 ms, 59.92 Hz) |

Progressive ("240p"): every frame is the same field.

**Flags and live pins in INTSTAT:**

* `INTSTAT_HSYNC` (flag): set at the leading edge of every horizontal sync, 262 times per
  frame including the blanking lines. W1C.
* `INTSTAT_VBLANK` (flag): set at the leading edge of vertical sync, i.e. at the start of line
  243, **not** at the end of the visible area. W1C. The BIOS's level-1
  handler clears it immediately, so a program polling it will rarely see it; poll
  `INTSTAT_VSYNCPIN` instead.
* `INTSTAT_HSYNCPIN`, `INTSTAT_VSYNCPIN`: live levels, 1 during the 68-clock sync and during
  the three sync lines.
* `INTSTAT_DEPIN`: live display enable, 1 during the fetch slots of visible lines (the fetch
  leads the pixel on the pins by about a slot).

There is **no line-counter register**. To know where the beam is, count HSYNC flags from a
known point. The falling edge of VSYNCPIN is the start of line 246, `V_TOP` = 16 lines
before line 0. With the HSYNC interrupt off (the BIOS enables it only while an audio callback or
level-4 hook is installed or an audio buffer is playing or queued), a program can poll:

```c
/* raster.c: find the beam with INTSTAT polling. Needs INTEN.HSYNC off (the BIOS leaves it
 * off unless an audio callback or level-4 hook is installed or sound is playing). */
#include <stdint.h>
#include <stdio.h>
#include "hw.h"
#include "syscalls.h"

static void wait_vsync_end(void)                /* returns at the start of line 246 */
{
    while (!(IO_INTSTAT & INTSTAT_VSYNCPIN)) ;
    while (IO_INTSTAT & INTSTAT_VSYNCPIN) ;
    IO_INTSTAT = INTSTAT_HSYNC;                 /* W1C: start counting from here */
}

static void wait_lines(unsigned n)              /* n line starts (HSYNC leading edges) */
{
    while (n--) {
        while (!(IO_INTSTAT & INTSTAT_HSYNC)) ;
        IO_INTSTAT = INTSTAT_HSYNC;
    }
}

/* Return at the HSYNC that begins line `line` (0..239): 192 clocks before its first pixel. */
static void wait_line(unsigned line, unsigned v_top)
{
    wait_vsync_end();
    wait_lines(v_top + line);
}

int main(void)
{
    unsigned lines = 0;
    wait_vsync_end();
    while (!(IO_INTSTAT & INTSTAT_VSYNCPIN)) {          /* count to the next vsync */
        if (IO_INTSTAT & INTSTAT_HSYNC) { IO_INTSTAT = INTSTAT_HSYNC; lines++; }
    }
    while (IO_INTSTAT & INTSTAT_VSYNCPIN)
        if (IO_INTSTAT & INTSTAT_HSYNC) { IO_INTSTAT = INTSTAT_HSYNC; lines++; }
    printf("%u lines per frame\n", lines);

    uint32_t t = sys_ticks();
    wait_line(120, VIDEO_NTSC_V_TOP);
    int de = (IO_INTSTAT & INTSTAT_DEPIN) != 0;
    printf("at line 120: DEPIN %d (ticks moved %lu)\n", de, (unsigned long)(sys_ticks() - t));
    return 0;
}
```

It prints `262 lines per frame` and `at line 120: DEPIN 0 (ticks moved 1)` in the emulator
(the display enable comes on 192 clocks after the HSYNC edge the program has just seen). The
flags are sticky, so a VBLANK or keyboard
interrupt that delays the loop by less than a line costs no count. (Interrupts that pile up
can take longer: with keys for the next command typed ahead while it counted, it once printed
261.) From the HSYNC that starts
line L, the first pixel of line L appears 68 + 124 = 192 clocks later and the line's last pixel
832 clocks later; that is the budget for "racing the beam" tricks.

## 2.6 The I/O registers

### CPLD2 registers (`IO_BASE` 0xF00000)

Eight 16-bit registers selected by A1..A3; A4..A15 are not decoded, so the block repeats every
16 bytes through 0xF0FFFF. Word access only.

| offset | address | name | access | reset | |
|---|---|---|---|---|---|
| 0x0 | 0xF00000 | `IO_INTSTAT` | read; write 1 to clear flags | flags 0 | interrupt flags and live pin levels |
| 0x2 | 0xF00002 | `IO_INTEN` | write only (reads 0) | 0x0000 | interrupt enables |
| 0x4 | 0xF00004 | `IO_SDIO` | read/write (reads the line levels) | 0x003F | SD card lines |
| 0x6 | 0xF00006 | `IO_GPIO` | write only (reads 0) | 0x0000 | LEDs, video mode |
| 0x8 | 0xF00008 | `IO_LINKDATA` | read; a write is a command to the RP2354B | 0x0000 | the last byte from the RP2354B and its parity bit |
| 0xA | 0xF0000A | `IO_AUDIO` | read/write | 0x0000 | the audio sample (a pulse width); the conversion count while recording |
| 0xC | 0xF0000C | `IO_AUDCTL` | write only (reads 0) | 0x0000 | audio control: one bit, playing or recording |
| 0xE | 0xF0000E | `IO_ID` | read | 0x6805 | identification |

**INTSTAT** (0xF00000). Bits not listed read 0.

| bit | name | kind | meaning |
|---|---|---|---|
| 0 | `INTSTAT_VBLANK` | flag, W1C | set at the leading edge of vertical sync (line 243); level 1 when enabled |
| 1 | `INTSTAT_HSYNC` | flag, W1C | set at the leading edge of every horizontal sync; level 4 when enabled |
| 2 | `INTSTAT_LINKRDY` | flag | a byte from the RP2354B is in LINKDATA; cleared by reading LINKDATA (writing 1 does nothing); level 2 when enabled |
| 3 | `INTSTAT_DUARTIRQ` | live | the 68681's IRQ output, inverted (1 = requesting); level 3 when enabled; cleared only by removing the cause in the DUART |
| 5 | `INTSTAT_LINKERR` | flag, W1C | the stop bit of the last frame from the RP2354B was not 1 (rewritten at the end of every frame); parity is not checked by the hardware, see LINKDATA |
| 7 | `INTSTAT_NMIBTN` | live | 1 while the NMI button is pressed |
| 13 | `INTSTAT_VSYNCPIN` | live | 1 during the vertical sync lines |
| 14 | `INTSTAT_DEPIN` | live | 1 during visible fetch slots |
| 15 | `INTSTAT_HSYNCPIN` | live | 1 during horizontal sync |

Writing INTSTAT clears exactly the W1C flags written as 1
(VBLANK, HSYNC, LINKERR); other bits are ignored. If an event sets a flag in the same clock as
a write clears it, the set wins.

**INTEN** (0xF00002), write only, reset 0x0000. A flag whose enable is set drives the 68000's
IPL lines at the flag's level; the CPLD encodes the highest such level.

| bit | name | level |
|---|---|---|
| 0 | `INTEN_VBLANK` | 1 |
| 1 | `INTEN_HSYNC` | 4 |
| 2 | `INTEN_LINK` | 2 |
| 3 | `INTEN_DUART` | 3 |

**SDIO** (0xF00004), read/write, reset 0x003F (every line released, so the bus idles with CLK
high). Six open-drain drivers for the native SD bus: writing 0 to a bit drives that line low,
writing 1 releases it to its 10 k pull-up to 3.3 V. Reading returns the **level** of each line
in the same bit position, which is the AND of what the CPU and the card drive: the card's
responses on CMD and its data on DAT0..3 are read here. Bits 15..6 read 0 and are ignored on
write. Protocol and timing in [2.10](#210-sd-card).

| bit | name | line |
|---|---|---|
| 0 | `SDIO_DAT3` | DAT3 (the pin that was CS in SPI mode), data bit 3 of each nibble |
| 1 | `SDIO_CLK` | card clock, host driven; idle high |
| 2 | `SDIO_CMD` | command line: host commands out, card responses back |
| 3 | `SDIO_DAT0` | DAT0, data bit 0; the only data line in 1-bit mode; busy after a write |
| 4 | `SDIO_DAT1` | DAT1, data bit 1 |
| 5 | `SDIO_DAT2` | DAT2, data bit 2 |

**GPIO** (0xF00006), write only, reset 0x0000.

| bit | name | |
|---|---|---|
| 2 | `GPIO_MONO` | 1 = no color burst and no chroma: a monochrome picture |
| 3 | `GPIO_LED0` | LED 0, 1 = on |
| 4 | `GPIO_LED1` | LED 1, 1 = on |
| 5 | `GPIO_HIRES` | 1 = 640 pixels a line, four bits each, luminance only |

Bits 2 and 5 are the video mode, which the BIOS keeps: set them through `sys_video_mode`, not
here ([1.5](#the-two-video-modes)). `GPIO_HIRES` turns the chroma of the picture off but
leaves the burst to `GPIO_MONO`. Bits 0, 1, 6 and 7 are not stored: until glue revision 5
they drove the lines of the PS/2 sockets. The RP2354B listens to writes of this register for
the mode, and a reset, which clears the register without a write, reaches it by the reset
line.

**LINKDATA** (0xF00008). Read: bits 7..0 (`LINKDATA_DATA_MASK`) are the last byte received
from the RP2354B and bit 8 (`LINKDATA_PARITY`) is the parity bit that came with it. The
hardware does not check parity: a good frame has an odd number of ones in bits 8..0, and
whoever reads the register checks that (the BIOS does). Reading clears `INTSTAT_LINKRDY` and
releases the link's clock, which CPLD2 holds low from the stop bit until then
([2.9](#the-receiver)). Write: CPLD2 stores nothing. The RP2354B hears the write on the bus
and takes the low byte as a command ([2.9](#talking-to-the-rp2354b)); nothing acknowledges
it.

**AUDIO** (0xF0000A), read/write, reset 0x0000. Bits 7..0 (`AUDIO_SAMPLE_MASK`) are an
unsigned sample, 0x80 for silence; bits 15..8 are ignored. The audio pin is high for
(value + 1) fast clocks in every period of 456, four periods to a video line, so the value
sets the width of a pulse and, after the output filter, a level. The register is its own
counter, and a write that arrives while it counts is made to wait, up to 128 CPU clocks. A
read returns the register as it stands: outside a count, the value written. With
`AUDCTL_REC` set it holds the running count of the audio input's conversions instead. All of
it is in [2.8](#28-audio).

**AUDCTL** (0xF0000C), write only, reset 0x0000. One bit, `AUDCTL_REC` (bit 4): 1 turns the
AUDIO register from playing to recording, 0 back. The BIOS writes it (`sys_audio_rec`) and
remembers what it wrote. It is bit 4 and not bit 0 because of where the data bus reaches
inside CPLD2: with the bit taken from D3, D4 or D5 the chip fits with its pins where they
are, and from the others it does not. (The offset was `USERIO` on the first boards and unused
after that.)

**ID** (0xF0000E), read: `ID_MAGIC` 0x68 in bits 15..8, `ID_REV` (CPLD2 logic revision) in
bits 7..0; 0x6805 on board revision 2 (2 and 3 were the two glue revisions of rev C3, and 4
was revision 2 while it had two PS/2 sockets, which was never built).

### Soft switches (`SWITCHES_BASE` 0xF10000)

Write-only actions in CPLD1: any write (any value, word access) to the address performs it;
4-clock cycles; reads return garbage. `hw.h` provides `SW_PAGE0_SET()` and `SW_PAGE1_SET()`.
The NTSC/PAL switches of earlier boards are gone with the PAL timing table.

| address | name | action |
|---|---|---|
| 0xF10000 | `SW_PAGE0` | display page 0 (0x0ED400) from the next frame |
| 0xF10002 | `SW_PAGE1` | display page 1 (0x0DA800) from the next frame |

## 2.7 Interrupts

| level | source | vector | vector address | enable | acknowledge |
|---|---|---|---|---|---|
| 1 | VBLANK flag | 25 | 0x064 (`IRQ_VBLANK_VECTOR_ADDR`) | `INTEN_VBLANK` | write `INTSTAT_VBLANK` to INTSTAT |
| 2 | a byte from the RP2354B (LINKRDY) | 26 | 0x068 (`IRQ_LINK_VECTOR_ADDR`) | `INTEN_LINK` | read `IO_LINKDATA` |
| 3 | DUART IRQ pin | 27 | 0x06C | `INTEN_DUART` | remove the cause in the 68681 (read RBx, read IPCR, stop the counter, mask in IMR, ...) |
| 4 | HSYNC flag | 28 | 0x070 | `INTEN_HSYNC` | write `INTSTAT_HSYNC` to INTSTAT |
| 7 | NMI button | 31 | 0x07C | always | edge triggered by the 68000; nothing to clear |

Levels 5 and 6 have no source. All interrupts are **autovectored**: CPLD1 asserts VPA for
every interrupt-acknowledge cycle (the 68681's IACK pin is tied inactive and its IVR is unused),
so the 68000 takes vector 24 + level. CPLD2 holds the IPL lines at the highest level whose flag
and enable are both set, so a handler that returns without clearing its flag is entered again
immediately after its `rte`.

### What the BIOS installs

At boot the BIOS copies its vector table from the ROM to 0x000000. Vectors 25-28 point at the
BIOS handlers in ROM, vector 47 (TRAP #15, `SYSCALL_VECTOR`) at the system-call dispatcher,
and every other vector at a stub that reports the exception and enters the monitor. INTEN is
`INTEN_VBLANK | INTEN_LINK | INTEN_DUART`; HSYNC is enabled only while an audio callback or a
level-4 hook is installed or an audio buffer is playing or queued. The handlers:

| level | BIOS handler |
|---|---|
| 1 | clear VBLANK, `ticks++`, advance the clock; while paddles are measured, store the frame's paddle result and short the capacitors, or, if no line rose after the last short, note the counter/timer and release them ([2.11](#the-input-and-output-ports)); make the repeat of a held key if one is due ([2.9](#the-bios-decoder)); ask the RP2354B for its status once a second until it has answered, and after it says it restarted write GPIO again and send the keyboard's lights ([2.9](#talking-to-the-rp2354b)); call the level-1 hook |
| 2 | read INTSTAT and LINKDATA; on LINKERR clear it and count an error; on wrong parity (bits 8..0 of LINKDATA) count an error, and in both cases give up the message the byte belonged to; else add the byte to the message being received and, when it is complete, decode a key into the character and key-event queues, queue a report of the mouse, or note the RP2354B's status ([2.9](#the-messages)); call the level-2 hook |
| 3 | read the DUART ISR; if RXRDYA, pop RBA into the 512-byte serial ring while SRA.RXRDY (counting overruns, clearing OE); if IPC (enabled only while paddles are measured), read IPCR, which clears it, and the counter/timer; after a short, a rising line means the discharge has been seen, and the handler notes the count and releases the capacitors; after the release, it records the paddle whose line fell; call the level-3 hook. The ring is what `sys_serial_getc` and `/dev/ttya` read; it fills whether or not a program reads it |
| 4 | `irq_hsync.S`, assembler, two handlers. `irq_hsync_fast` (no callback, no level-4 hook): clear HSYNC, write the next sample of the playing stream buffer to AUDIO; at the end of a buffer release it and take the next queued one, or, with none queued, clear `INTEN_HSYNC` (through `inten_shadow`), writing the idle level 0x80 first if the stream was closed with `sys_audio_last`. `irq_hsync_slow`: clear HSYNC, call the audio callback if one is installed, otherwise run the same stream step in C (leaving the interrupt on while a hook is installed), then call the level-4 hook |
| 7 | through the exception path: print registers, enter the monitor |

The BIOS points vector 28 at one handler or the other: whenever it recomputes INTEN
(`audio_update_mode()`, called from `irq_update_inten()`), the RAM vector at 0x000070 gets
`irq_hsync_slow` if an audio callback or a level-4 hook is installed and `irq_hsync_fast`
otherwise, so the fast handler carries no test for either. It only does this while the
vector still points at one of those two handlers; a vector the program has replaced is left
untouched until `sys_exit` (`audio_reset_vector()`). The fast handler is the
stream player and is hand-counted in the source: 44 for the exception entry, 24 for
`movem.l d0/a0,-(sp)`, 20 for the W1C, 20 + 8 for loading and testing the play pointer, 4 + 8
for fetching the byte, 16 for the AUDIO write, 20 for storing the pointer, 22 + 8 for
comparing it with the buffer end, 28 for the `movem` back and 20 for `rte`: **242 clocks per
912-clock line**, 27 % of the CPU; `sdk/examples/abench.c` measures 240.4 in the emulator
(73.7 % left). The end-of-buffer exit, taken once per buffer, costs about 100 more. The
order of those steps is not free: the move to AUDIO begins 128 clocks after the interrupt is
taken, which is where the register's count ends, so the write does not wait
([2.8](#writes-wait-for-the-count)). Because
the handler switches its own interrupt off when it runs out of buffers and `sys_audio_next`
switches it back on, a program that is not making sound pays nothing for audio. The slow
handler saves two more registers and makes C-ABI calls, so a callback or a level-4 hook costs
more (see [What an interrupt costs](#what-an-interrupt-costs)).

User code (main program) always runs at mask 0, so any enabled interrupt is taken between its
instructions; system calls also run at the caller's mask, so interrupts continue during file
I/O and waits.

### Three ways to use an interrupt

1. **A hook** (`sys_set_irq_handler`, Part 1): simplest; the BIOS acknowledges and you pay its
   overhead.
2. **Replace the vector.** Write your handler's address into the RAM vector. You must
   acknowledge the source yourself, preserve every register, end with `rte`, keep the enable
   bit set, and put the old vector back before the program exits. Replacing level 1 stops
   `sys_ticks`, `sys_wait_vblank`, `sys_sleep_ms` and the paddle measurement (chain to the old
   handler or count ticks yourself, and the BIOS no longer starts a mouse); replacing level 2 starves the BIOS's keyboard queues and the mouse's, and
   level 3 its serial ring (`sys_serial_getc`, `/dev/ttya`) and the paddles, and at level 3
   your handler must drain the receiver (or clear RXRDYA from IMR), and read IPCR while paddles
   are measured, or the level-sensitive DUART request never goes away.
3. **Poll the flag** with the interrupt disabled, as in [2.5](#25-video-timing-and-finding-the-beam).

For HSYNC, the tidy way to get the enable bit set and kept consistent with the BIOS is a
dummy level-4 hook plus your own vector, in either order: installing the hook makes the BIOS
set `INTEN_HSYNC`, and once your vector is in, the BIOS never calls the hook, because your
vector bypasses its handler, and it leaves your vector alone when it recomputes INTEN.
Removing the hook clears the enable again. Put the BIOS vector back yourself before you
exit (or let `sys_exit` do it), and do not mix this with a BIOS audio stream.

The BIOS's fast handler is itself a lean stream player, so taking over the vector for audio
saves little: about 14 clocks per line for the C handler below, 45 for the assembler one. It
is worth it for a different data format (one long sound with no buffer
hand-off, several channels mixed in the handler) or to combine the sample write with other
per-line work. The example plays a triangle wave from an array of words, a sample in the low
byte of each.

```c
/* lean.c: take over the HSYNC autovector with a C interrupt handler that plays samples
 * from memory; measure what is left of the CPU. */
#include <stdint.h>
#include <stdio.h>
#include "hw.h"
#include "syscalls.h"

#define NWORDS 32768                            /* about 2 s at 15.7 kHz */

static uint16_t snd[NWORDS];                    /* a sample in the low byte of each word */
static const uint16_t *volatile snd_ptr;
static const uint16_t *snd_end;

__attribute__((interrupt_handler)) static void hsync_isr(void)
{
    const uint16_t *p = snd_ptr;
    IO_INTSTAT = INTSTAT_HSYNC;                 /* acknowledge first (W1C) */
    if (p != snd_end) {
        IO_AUDIO = *p++;                        /* the sample; the write may be held (2.8) */
        snd_ptr = p;
    }
}

static void ignore(void) {}

static volatile uint32_t frames;
static void vbl(void) { frames++; }

static uint32_t spin_one_second(void)
{
    uint32_t n = 0, f = frames;
    while (frames == f) ;
    f = frames;
    while (frames - f < 60) n++;
    return n;
}

int main(void)
{
    static const uint8_t tri[32] = { 128, 144, 160, 176, 192, 208, 224, 240, 255, 240, 224, 208,
        192, 176, 160, 144, 128, 112, 96, 80, 64, 48, 32, 16, 1, 16, 32, 48, 64, 80, 96, 112 };
    for (unsigned i = 0; i < NWORDS; i++)     /* 491 Hz triangle */
        snd[i] = tri[i & 31];
    sys_set_irq_handler(1, vbl);
    uint32_t idle = spin_one_second();

    void (*volatile *vec)(void) = (void (*volatile *)(void))IRQ_HSYNC_VECTOR_ADDR;
    void (*bios_isr)(void) = *vec;
    snd_end = snd + NWORDS;
    snd_ptr = snd;
    sys_set_irq_handler(4, ignore);             /* the BIOS sets INTEN.HSYNC */
    *vec = hsync_isr;                           /* our handler on vector 28 (the BIOS leaves it alone) */
    uint32_t busy = spin_one_second();
    sys_set_irq_handler(4, NULL);               /* the BIOS clears INTEN.HSYNC */
    *vec = bios_isr;                            /* put the BIOS handler back */
    IO_AUDIO = 0x80;                            /* back to the idle level */

    printf("CPU left: %lu%% (%lu clocks per line)\n", (unsigned long)(busy * 100 / idle),
           (unsigned long)((idle - busy) * VIDEO_NTSC_LINE_CLOCKS / idle));
    return 0;
}
```

GCC's `interrupt_handler` attribute saves exactly the registers the function uses and returns
with `rte`. This one prints `CPU left: 75% (226 clocks per
line)` in the emulator, where `--audio-wav` shows one second of a 491 Hz triangle (the
second the measurement runs), and it does the same with the hook installed after the vector
instead of before. (Build it with `--param=min-pagesize=0`, [2.1](#getting-into-supervisor-mode),
or GCC warns about the pointer to the vector.) The same job written in assembler, keeping the
pointer in memory and using one register:

```asm
hsync_isr:
        move.w  #INTSTAT_HSYNC_MASK,IO_INTSTAT_ADDR   | acknowledge
        move.l  %a0,-(%sp)
        movea.l snd_ptr,%a0
        move.w  (%a0)+,IO_AUDIO_ADDR
        move.l  %a0,snd_ptr
        movea.l (%sp)+,%a0
        rte
```

costs 196 clocks per line including entry and `rte` (*measured*; it has no end check, so the
buffer must be a ring the main program keeps ahead of it, or long enough). By the book it is
168: the other 28 are its write to AUDIO waiting. It reaches that write about 100
clocks after the HSYNC edge, while the register is still counting out the line's first
pulse, and CPLD1 holds the write until the count ends at 128
([2.8](#writes-wait-for-the-count)). A handler cannot get a sample out sooner than that, so
below about 200 clocks a line there is nothing left to save in this order; the way to use the
wait is to do other work before the write.

### What an interrupt costs

| | clocks | of a 912-clock line |
|---|---|---|
| exception entry (autovector), book timing | 44 | |
| `rte` | 20 | |
| minimal handler: acknowledge + `rte`, *measured* | 84 | 9 % |
| assembler sample player above, *measured* (168 by the book, plus the write's wait) | 196 | 21 % |
| C `interrupt_handler` sample player above, *measured* | 226 | 25 % |
| BIOS fast level-4 handler: the stream player (hand count 242; *measured* by `abench` 240.4) | 242 | 27 % |
| BIOS slow handler + empty audio callback, *measured* | 272 | 30 % |
| BIOS slow handler + assembler callback writing a sample and taking the next from a ring, *measured* | 390 | 43 % |
| BIOS slow handler + C callback doing the same, *measured* | 454 | 50 % |
| BIOS recording handler: `sys_audio_rec_start` (hand count 314, `irq_hsync.S`; *measured* 315) | 314 | 34 % |

The stream and callback rows are `sdk/examples/abench.c` (`abench` at the prompt), which counts
iterations of a fixed loop with each audio path active (12 frames for the callbacks, 5 for
the stream, inside the 1,536 lines of three queued 512-byte buffers) and prints the CPU left:
70.2 %, 50.3 %, 57.3 % and 73.7 %. Its callbacks write the sample they fetched on the line
before as their first act and fetch the next afterwards, for the reason in
[2.8](#writes-wait-for-the-count). A program that streams sound
continuously spends those 240 clocks of every line on audio, plus one
`sys_audio_next` per buffer, which is negligible per sample, and keeps about
670 for computing the samples.

Every clock in a per-line handler is spent 15,700 times a second. On the board, add to these:
the entry's interrupt-acknowledge cycle is a 68000 "VPA" (6800-style) cycle that waits for the
E clock (CPU clock / 10), so it takes roughly 10-20 clocks instead of the 4 the book figure
assumes, depending on E's phase; and the stack pushes, the vector fetch (the table is in RAM)
and every RAM or I/O access in the handler pay the slot-alignment penalty. Neither is modeled
by the emulator.

Advice for lean handlers:

* Acknowledge first (W1C), so an event during the handler is not lost.
* Do the minimum: one prepared value out, one pointer bumped. Precompute in the main loop.
* Save only what you use; `move.l an,-(sp)` (12 clocks) beats `movem` for one or two
  registers. No `jsr` (16 + 16 clocks for the call and return).
* Do not call the BIOS. The supervisor stack is shared and under 7 KB.
* Keep a level-4 handler well under 912 clocks, or lines merge (the flag is sticky, so a late
  handler sees one event for two lines) and the lower levels starve.
* Worst-case latency is the longest instruction (a `divs` can take about 160 clocks), plus any
  higher-level handler that is running, plus time spent at a raised mask.

## 2.8 Audio

### The pulse

The audio pin is a pulse whose width the `AUDIO` register sets (`IO_AUDIO`, 0xF0000A, word
access, the sample in bits 7..0, reset 0x0000). A video line is divided into four periods of
57 slots, 456 fast clocks each (a fast clock is half a CPU clock, 35 ns), so the pulses come
at 62.8 kHz. In each period the pin is high for (value + 1) fast clocks: the level the
output filter makes of it is (value + 1) / 456 of 5 V, from 0.2 % for 0x00 to 56 % for 0xFF,
and the byte is an unsigned sample with 0x80 as silence.

There is no counter beside the register; CPLD2 had no room for one. CPLD1 holds a signal,
AUDSTEP, high for 32 slots (256 fast clocks) of each period, and while it is high the
register itself counts up, once a fast clock. After 256 counts it holds the written value
again. The pin goes high when the count passes 0xFF and low when AUDSTEP falls, so the pulse
is at the end of the count and its trailing edge is fixed. The first count of a line begins
in the slot where HSYNC begins, and the periods follow from there:

| CPU clocks after the leading edge of HSYNC | |
|---|---|
| 0-128, 228-356, 456-584, 684-812 | the register counts; the pulse is at the end of each stretch |
| 128-228, 356-456, 584-684, 812-912 | the register rests and holds the sample |

* **Repeat.** A value keeps playing until the next write. A constant level needs one write,
  ever.
* **Reads.** A read returns the register as it stands: the value written, outside a count.
  (Until revision 2 the register read as 0.)
* **Levels.** All 256 values are distinct levels, evenly spaced. The BIOS's idle level is
  0x80 (`AUDIO_IDLE_SAMPLE` in `fw/audio.h`), so starting and stopping sound does not click.

### Writes wait for the count

A write must not land while the register counts, so CPLD1 makes one wait: it does not answer
a write to AUDIO (no DTACK) until AUDSTEP is low, at most 32 slots, 128 CPU clocks, later.
In the other 25 slots of each period a write takes the usual time. The program sees nothing
of this but the time.

For code that writes once a line from the HSYNC interrupt, the stretch that matters is the
first rest of the line, 128 to 228 clocks after the HSYNC edge. The BIOS's fast handler is
arranged so that its move to AUDIO begins 128 clocks after the interrupt is taken, and lands
there: over the 40,960 lines of `arp.c` in [1.8](#18-sound-the-easy-way) the write came 128
to 140 clocks after the edge on all but 13 lines (*measured* with `--io-trace`; on those 13
the interrupt was taken late and the write waited for the next rest). On the board the
interrupt acknowledge and the slot penalties will move it some clocks later, into a rest that
is 100 clocks long. An audio callback is entered a little after that point, in the same rest. So
the rule for a callback or a handler of your own:

* **write first, then compute.** Write the sample you worked out on the previous line as
  the first act, and work out the next one afterwards. A write made after 100 clocks of work
  misses the rest and waits for the next, up to 128 clocks spent doing nothing.
* A handler faster than the BIOS's gains nothing by writing sooner: a write before clock 128
  waits until 128 ([2.7](#three-ways-to-use-an-interrupt)).

The emulator models the wait and reports at exit how many writes waited and for how long
(`audio: N writes, M waited for a count to end`).

### Writing samples directly

Because the register repeats its value, many sounds need no per-line interrupt at all:

* **Fixed levels.** One write sets a level that stays.
* **Beeps with a volume.** Writing two values alternately at twice the tone frequency makes a
  square wave whose amplitude is their difference: 0xFF and 0x00 is full volume (the
  monitor's `beep` does exactly this, 0xFF and 0x00 every 500 us for 200 ms, then 0x80),
  0xC0 and 0x40 half. The writes can come from the main
  loop, a VBLANK hook (tones of 30 Hz down) or the 68681 timer
  ([2.11](#211-serial-the-68681-duart)), at any point in the line; a write shows in the next
  pulse, at most a quarter of a line (16 us) later. Interrupts lengthen software delays; for
  steady pitch use a timer interrupt.
* **Per-line samples.** One sample per line gives sampled sound at the line rate.
  The BIOS stream (below) is the cheapest way; your own HSYNC code (a `sys_set_audio_cb`
  callback, or your own vector as in [2.7](#three-ways-to-use-an-interrupt)) is the
  alternative when the samples must be computed in the interrupt. While you write AUDIO
  yourself, do not also
  run a BIOS stream: its handler writes the register every line while a buffer plays, and the
  idle level at the end.

### The BIOS's audio stream

The stream calls of [1.8](#18-sound-the-easy-way) move samples from buffers to the register:
the BIOS does no per-sample work outside its interrupt handler. Its side, in `fw/audio.c` and
`fw/irq_hsync.S`:

* **Buffers.** `AUDIO_NBUF` = 3 buffers of `AUDIO_BUF_MAX` = 512 bytes in the BIOS data area,
  of which the first `bufsize` (from `sys_audio_start`) are played. The program holds at most
  one; the others are free, queued or playing. Queued buffers wait in a 4-slot FIFO of buffer
  indices: the system calls append at its tail, the handler plays the head and advances it
  when a buffer is finished, which is what frees the buffer. The two sides share no lock and
  nothing runs with interrupts masked for more than a few instructions.
* **Start.** A buffer handed in while nothing plays starts at once: the call sets the play
  pointer and turns `INTEN_HSYNC` on, and the next HSYNC writes its first byte. From then on
  the fast handler writes one byte per line.
* **Joins.** At the end of a buffer the handler moves to the next queued one in the same
  interrupt, so consecutive buffers join without a missed line. A blocking `sys_audio_next`
  spins in the system call (interrupts running) until that release, so it returns within
  a line of a buffer coming free.
* **Underrun.** If nothing is queued when a buffer ends, the handler clears the play pointer
  and switches `INTEN_HSYNC` off. The register keeps the last sample, a constant
  level, so the gap is heard as a click or a short dropout, not as
  noise. The stream stays open and the next `sys_audio_next` with a buffer restarts it at
  once.
* **End.** After `sys_audio_last` the handler plays out what is queued, writes the idle
  level 0x80 and switches the interrupt off; the stream is then closed (`sys_audio_next`
  returns NULL) until the next `sys_audio_start`. `sys_audio_start` on an open stream drops
  everything and starts again; so does `sys_exit`, without starting again.
* **Latency.** A buffer handed in is heard after the ones ahead of it: up to two buffers, 65 ms
  with 512 bytes, 33 ms with 256. Smaller buffers react sooner but leave less slack for a slow
  moment in the program; on average the program must hand in one buffer per buffer time
  either way.
* **Hooks and callbacks.** While a level-4 hook is installed the slow handler plays the stream
  (the same steps in C, so it costs more per line) and keeps the interrupt on between buffers.
  While an audio callback is installed the stream is not played at all, and `sys_audio_start`
  refuses to open one.

Since the bytes go to the register as they are, a sound can be kept in memory or in a file in
exactly the form it is played: an array of samples copied into the buffers with `memcpy`, or
a file read straight into them (`sdplay`).

### The audio input

The same register is the board's audio input. A jack takes line level; the signal is
filtered, biased and brought to one input of a comparator, and the other input is a ramp, a
capacitor that charges through a resistor and that a pin of CPLD2 holds at ground. With
`AUDCTL_REC` set (`IO_AUDCTL`, 0xF0000C, bit 4, write only), two things change:

* the audio pin stays low: no sound comes out while the input is on;
* the register counts only in the first of the line's four stretches, the one that begins
  with HSYNC, and only from the clock after CPLD2 lets the ramp go until the comparator
  reports that the ramp has passed the input, or to the end of the 256 clocks if it never
  does.

So once a line the register advances by the count of one conversion, 0 to 255: the later
the ramp passes the input, the higher the input. The register is not cleared between
conversions. Read it once a line, no sooner than 128 CPU clocks after the leading edge of
HSYNC (an audio callback and the BIOS's line handler are both later than that), subtract the
last reading modulo 256, and look the difference up in `audio_in_sample[]`
(`generated/audio_in.h`), which gives the unsigned sample for each count: 128 for no signal,
line level as full scale. The ramp is a curve, not a line, and the table, which
`tools/gen.py` works out from the ramp's parts, takes the curve out. A count of 255 means
the comparator never tripped (the input was above the ramp's reach) and the lowest counts
mean the input was below the bottom of line level; the table gives 255 and 0 for them.

The BIOS does this for a program that calls `sys_audio_rec_start`, in a third level-4
handler of its own, `irq_hsync_rec` (`fw/irq_hsync.S`), which `audio_update_mode` puts on
vector 28 while a recording runs and no callback or hook is installed. It is the mirror of
the playing handler:

```
irq_hsync_rec:
        movem.l %d0-%d1/%a0,-(%sp)
        move.w  #INTSTAT_HSYNC_MASK,IO_INTSTAT_ADDR     /* W1C */
        move.l  audio_rec_state+REC_PTR,%d0             /* where the next sample goes */
        beq.s   rec_off
        move.l  %d0,%a0
        move.b  audio_rec_state+REC_LAST,%d1
        move.w  IO_AUDIO_ADDR,%d0                       /* the register in the low byte */
        move.b  %d0,audio_rec_state+REC_LAST
        sub.b   %d1,%d0                                 /* this line's count */
        and.w   #0xFF,%d0
        move.b  audio_in_sample(%pc,%d0.w),(%a0)+       /* the table, beside the handler */
        cmpa.l  audio_rec_state+REC_END,%a0
        bne.s   rec_store
        ...                                             /* the end of the buffer: round again, or stop */
rec_store:
        move.l  %a0,audio_rec_state+REC_PTR
        movem.l (%sp)+,%d0-%d1/%a0
        rte
```

It takes 314 clocks a line by the book and 315 *measured* (a loop counted with and without
a recording running). The read of `IO_AUDIO` is the instruction that begins 144 clocks
after the interrupt is taken, which is past the end of the count, so a reading never falls
inside the conversion it belongs to; and it must come before the next line's conversion
begins, which is why nothing may hold the interrupt off for most of a line
([1.8](#recording)). The first reading after recording is turned on has no reading before
it and may fall inside a conversion (the interrupt that brings it can be one left pending),
so `audio_rec_start` (`fw/audio.c`) lets the handler run two lines into a scratch ring
before it points it at the program's buffer. `sys_audio_rec_count` is the laps of the ring
times its size plus where the handler is in it.

`sys_audio_rec` alone (`audio_rec` in `fw/audio.c`) writes AUDCTL, remembers the bit,
refuses to turn recording on while a stream is open (the stream's handler writes AUDIO
every line), and writes the idle level to AUDIO when recording is turned off, because the
register is left holding a count. A program that wants the raw counts, or its own handling
of them, turns recording on with it and reads `IO_AUDIO` from an audio callback or a handler
on its own vector; while a callback is installed the BIOS writes nothing to AUDIO. A write
to AUDIO while recording sets the register and is otherwise without effect.

The monitor's `info hw` ends with a line `Audio in`, which is 32 samples taken this way
(`audio_in_probe`): their lowest and highest, 128 alone with nothing at the jack, `255 (no
answer)` if the comparator never trips and `0 (answers at once)` if it is high from the
start. It is the first thing to look at on a new board.

What to know before relying on it:

* **It is not built.** The circuit's values are calculated, the comparator's figures come
  from its data sheet, and the emulator converts a sound file (`--audio-in`) with the parts
  at their nominal values and no noise, with the same figures the table is made from. In the
  emulator the two agree exactly; on a board they will not, and the table or the parts will
  want trimming. `generated/HARDWARE.md` ("Audio input") has the circuit, the counts that
  line level covers and the size of a count; `docs/rev2-plan.md` has the reasoning and what
  the recordings of `tests/audioin` measure.
* **The filter is a compromise.** Two passive stages ahead of the comparator leave some of
  what a source has above half the sample rate, and that folds back into the band. A source
  that is band-limited already (speech, a cassette) is the kind this is for.
* **The sample is taken when the ramp reaches the input**, a few microseconds into the line
  and later for a higher input, not at a fixed moment. For loud high notes that is a small
  distortion.
* **It costs CPU.** The BIOS's recording handler takes 314 clocks of each 912-clock line
  ([2.7](#what-an-interrupt-costs)). Until 2026-11-29 the SDK took the samples from a C
  callback through the slow handler, which cost 565.
* **Interrupts must stay on.** See [1.8](#recording): a masked stretch of most of a line
  spoils a sample.

### The analog chain and what to expect

The pin is a 5 V CMOS output of CPLD2. The output chain (spec `audio`; sheet "audio" of the schematic that `kicad/board.py`
generates) is:

```
AUDIO pin ---[1k]---+---[10k]---+---[10 uF]---> 3.5 mm jack, tip and ring (mono on both)
                    |           |
                 [33 nF]      [4.7k]
                    |           |
                   GND         GND
```

The 1 kΩ/33 nF low-pass has its corner at about 4.8 kHz and removes the 62.8 kHz of the
pulses; full scale is 2.8 V peak to peak after it, the divider scales that to about 0.9 V,
and the capacitor removes the DC. Feed it to an amplifier or a line input rather than
headphones.

* Nothing above about 7.8 kHz (half the 15.7 kHz sample rate) can be reproduced, and the
  first-order filter is already about 1 dB down at 2.5 kHz and 5.6 dB at 7.8 kHz.
* Samples have 8 bits. A model of the pulse on this clock and filter (spec `audio`) gives
  noise 52 dB below full scale and harmonics 38 dB below it on a full-scale 1 kHz tone, 64 dB
  below at a tenth of that level. These are calculations; nothing has been measured on a
  board. In the emulator, which applies the same RC to the pin's waveform before it samples
  the result at 48 kHz, what `--audio-wav` writes has the shape of what the jack would carry.
* The pulse's leading edge moves with the sample while its trailing edge stays, so a loud
  signal shifts the pulse in time as well as widening it, which is probably where most of
  the harmonics in the model come from.
* Tones, chip music, speech and sampled sound all work from the same 256 levels.

**Other sample rates.** A value written at any moment plays from the next pulse, so the
68681's counter/timer can drive playback at another rate on level 3
([2.11](#211-serial-the-68681-duart)), within a quarter of a line of jitter. The line rate
is the natural one, and half of it costs nothing: play each sample for two lines, as
`sdplay -half` does.

## 2.9 Keyboard and mouse

The keyboard and the mouse are USB devices, and the 68000 has no USB. An RP2354B on the
board is their host. It tells the 68000 what they do in short messages of the board's own,
sent a byte at a time into a serial receiver in CPLD2: the link. The receiver, its register
and its interrupt are the ones PS/2 keyboards used on earlier boards, and a byte on the wire
still has the eleven bits of a PS/2 frame; what the bytes mean is new (`spec/board.json`,
`link`; constants in `generated/link.h`, which a program can include).

**What has been tried.** No board exists, and the RP2354B's firmware for this does not exist
either: a bench test of its HDMI output and its USB host ports does (`rp2350/`). Everything
in this section has been run against the emulator's model of the RP2354B (`emu/rp.c`) and
the glue logic's testbench, and nothing else.

### The receiver

Two wires run from the RP2354B to CPLD2, clock and data, each pulled up to 3.3 V. The
RP2354B makes the clock, at 20 kHz (`LINK_CLOCK_HZ`), and changes the data while the clock
is high. CPLD2 synchronizes the clock to its own and on each falling edge shifts in a start
bit (0), 8 data bits LSB first, the parity bit and a stop bit (1): 11 bits, 0.55 ms a byte.
At the stop bit it sets `INTSTAT_LINKRDY`, and sets `INTSTAT_LINKERR` if the stop bit was
not 1 (cleared otherwise). It does not check parity: `IO_LINKDATA` shows the parity bit
beside the byte and the reader checks it. If the clock stops for about three HSYNC periods
(~190 us) in the middle of a frame, the receiver abandons it, so a glitch cannot leave it
out of step.

There is no holding register. `IO_LINKDATA` reads the receiver's shift register, and from
the stop bit until the register is read CPLD2 holds the clock wire low. The RP2354B starts
no frame while the wire is low, so it keeps its next byte: nothing is overwritten, however
late the read, and a program that masks interrupts for a long time gets its keys late and
whole. Reading LINKDATA clears LINKRDY and lets the clock go. The byte stays readable only
until the RP2354B starts its next frame, which it may do as soon as it sees the wire
released, so a level-2 hook, which runs after the BIOS's handler, should not count on
reading the same byte again.

### The messages

The first byte of a message has bit 7 set and says what the message is; the bytes after it
have bit 7 clear. A byte with bit 7 set therefore always starts a message, and a byte that
is lost or arrives damaged costs the message it was in and no more.

| message | bytes | layout | |
|---|---|---|---|
| KEY | 2 | `1000 00DU`, `0uuu uuuu` | a key went down (D = 1) or came up (D = 0). `U uuuuuuu` is its number in the USB keyboard usage table: 0x04 is A, 0x28 Enter, 0xE0 to 0xE7 the left and right Ctrl, Shift, Alt and GUI keys, which are keys like any other. Each change is sent once; a held key is not sent again |
| MOUSE | 4 | `11YX 0MRL`, `0xxx xxxx`, `0yyy yyyy`, `0xyw wwww` | movement as two nine-bit two's complement counts: X is bit 4 of the first byte (the sign), bit 6 of the fourth and the second byte, right positive; Y is bit 5 of the first, bit 5 of the fourth and the third byte, down the screen positive. M, R, L: the middle, right and left buttons as they now are. `wwwww`: the wheel, five bits two's complement, toward the user positive. At most `MOUSE_RATE` (60) a second, none while nothing changes; a movement too large for one message goes in the next |
| STATUS | 3 | `1010 0000`, `0000 rwmk`, `0vvv vvvv` | k: there is a keyboard; m: a mouse; w: that mouse has a wheel; r: the RP2354B has started since it last sent a STATUS. `vvvvvvv` is the version of its firmware. Sent when it starts, when something is plugged in or pulled out, and when the BIOS asks |

The names are `LINK_KEY`, `LINK_MOUSE`, `LINK_STATUS` and their fields in `generated/link.h`.
A first byte of any other kind is skipped with the bytes that follow it, which leaves room
for more kinds (game controllers, for one).

### The BIOS decoder

The level-2 handler (`irq_link` in `fw/irq.c`) reads INTSTAT and LINKDATA, drops a byte with
LINKERR or with wrong parity together with the message it was part of, and gives the rest to
`fw/link.c`, which collects a message and acts on it when its last byte arrives. `info hw`
shows the counts: `Link      18 messages, 0 dropped, 0 errors` after a start with nothing
typed but `info hw` itself, two STATUS messages and two for each of the eight keys
(*measured*).

**Keys** (`fw/keys.c`). A KEY message carries a USB usage number. The BIOS turns it into the
machine's own code for the key by a table: the number PS/2 scan code set 2 has for it, with
`KEY_EXTENDED` for the keys that had an `E0` byte before theirs. Those are the codes
`sys_key_event` has always returned, so they did not change when the keyboard did. Usage
numbers 0x04 to 0x65 and 0xE0 to 0xE7 have codes; Pause and anything else have none and are
ignored. Every key that has a code produces a raw event; presses of printable and control
keys also produce ASCII or an escape sequence (Part 1, 1.4) with Shift, Caps Lock and Ctrl
applied. Either Shift key and either Ctrl key counts, each tracked by itself; Alt is tracked
but not used.

**The repeat.** A USB keyboard says once that a key is down, so the BIOS makes the repeat,
from the VBLANK interrupt: the key pressed last, while it stays down, comes again as a press
after a delay and then at an interval, as a character and as a raw event both. The two
times are bytes of the BIOS's, counted in frames: `KEY_REPEAT_DELAY` (30, half a second)
and `KEY_REPEAT_EVERY` (3, twenty a second) from the spec after a reset, and whatever
`sys_key_repeat` last set after that, up to `KEY_REPEAT_MAX` (255) each, with a delay of 0
for no repeat ([1.4](#the-repeat-of-a-held-key)). Nothing puts them back when a program
ends. Shift, Ctrl, Alt, the GUI keys and the three lock keys do not repeat, and
pressing one does not stop the repeat of another key. The level-2 interrupt is masked while
a repeat is made, because both fill the same queues.

**The lights.** Caps Lock is kept in the BIOS, so the BIOS sets its light, with a command to
the RP2354B each time it changes ([below](#talking-to-the-rp2354b)). Num Lock is always lit,
because the keypad always types digits.

**Status.** The newest STATUS message says whether there is a keyboard and a mouse; `info`
shows it (`Keyboard  USB`, `Mouse     with a wheel`) and `info hw` the version
(`RP2354B   version 1` for the emulator's model). When the keyboard goes away, or the
RP2354B says it has restarted, the BIOS lets go of every key it thought was down and stops
a repeat, since nothing will say that they came up. Until the first STATUS has come the
BIOS asks for one, once a second from the VBLANK interrupt; a board whose RP2354B has no
firmware therefore costs one register write a second, boots, shows its picture on composite
video and cannot be typed at, and `info` would say `Keyboard  no answer from the RP2354B`.

**The first prompt.** A USB keyboard can take a second to be found after power-on, and the
keys held on it are sent when it is. So that ESC held during the POST still skips
`AUTOEXEC.CMD`, the monitor waits before its first prompt until a keyboard has been
reported and three frames more: no wait to speak of when the keyboard was found during the
POST, as in the emulator; up to 90 frames when the RP2354B answers and has no keyboard; 15
frames when it says nothing at all (`link_wait_keyboard`; the three cases are frames 228,
314 and 239 in the emulator, *measured*). After the reset button the BIOS's request for the
status is answered with a KEY message for each key that is down, so a key held through a
reset is seen too.

### The mouse on the link

A MOUSE message is one report of the mouse, and `fw/mouse.c` is only the queue of them
behind `sys_mouse` and `sys_mouse_next` ([1.4](#the-mouse)): `MOUSE_QUEUE` (64) entries, a
full queue adding each new report into its newest entry. The RP2354B does the rest. It
finds the mouse, learns whether it has a wheel, adds up what the mouse reports and sends the
sum at most once a frame, turned so that right, down and a wheel toward the user are
positive. When the STATUS message says the mouse has gone and a button was down, the BIOS
queues a report that lets the button go.

Nothing has to find the start of a report by counting bytes, as a PS/2 mouse driver must:
the first byte is marked. A damaged byte costs one message: the emulator's
`--link-bad-parity N` gives the Nth byte the RP2354B sends a wrong parity bit, and with it
in the second byte of a mouse message that report is missing, the next is right, and
`info hw` shows `1 dropped, 1 errors` (`tests/mouse`).

**Not known.** How long a real mouse or keyboard takes to be found, which mice and keyboards
the RP2354B's USB host will work with (hubs, wireless receivers, anything without the boot
protocol), and the sign of the wheel: a USB mouse reports its wheel in its own convention,
and turning it so that toward the user is positive is the job of firmware that is not
written yet.

To read the mouse yourself, take the level-2 interrupt as for the keyboard (below) and
decode the messages: with vector 26 replaced the BIOS's queues stay empty.

### Owning the keyboard

* Read events with `sys_key_event` (cheapest).
* Or replace vector 26 and read `IO_LINKDATA` yourself; you then get every message, the
  mouse's and the status too, and the BIOS queues stay empty (`sys_getchar` and stdin wait
  for ever: the console has no other input). The BIOS's repeat stops with them.
* Or turn `INTEN_LINK` off and poll `INTSTAT_LINKRDY`. Nothing is lost while you do not
  look: each byte waits for its read.

### Talking to the RP2354B

There is no wire back. The 68000 writes a byte to `IO_LINKDATA`; CPLD2 stores nothing, and
the RP2354B, which listens to every write in the I/O region (that is how it knows the video
mode and hears the sound), takes the low byte as a command:

| command | byte | |
|---|---|---|
| `LINK_CMD_LEDS` | `0001 0scn` | set the keyboard's lights: n Num Lock (`LINK_LED_NUM`), c Caps Lock, s Scroll Lock. The RP2354B keeps them and sets them on a keyboard plugged in later |
| `LINK_CMD_STATUS` | `0010 0000` | send a STATUS message now, and after it a KEY message for each key that is down |

Nothing acknowledges a write, and one made while the RP2354B is not running is lost. The
BIOS covers the two cases that matter: it repeats its first request for the status until
an answer comes, and when a STATUS says the RP2354B has restarted, it writes GPIO again
from its shadow, so that the RP2354B has the video mode it missed, and sends the lights
again.

A program may write these commands too:
`IO_LINKDATA = LINK_CMD_LEDS | LINK_LED_NUM | LINK_LED_SCROLL;` lights Scroll Lock and keeps
Num Lock lit (the command sets all three; *measured* in the emulator, whose `--io-trace`
shows the lights). The BIOS sets the lights again, to its own idea of them, when Caps Lock
is pressed and after a restart of the RP2354B, and it does not see a STATUS that a program
asked for as anything special. `--io-trace` prints each byte on the link in either
direction.

## 2.10 SD card

### Wiring

The card is on its **native SD bus, 4 bits wide**, not in SPI mode. All six lines, CLK, CMD and DAT0..3, run straight from CPLD2 to the microSD socket,
each with a 10 k pull-up to the card's own 3.3 V regulator. CPLD2 drives them open drain: a 0
in `SDIO` pulls the line low, a 1 releases it and the pull-up (or the card) sets the level, so
the 5 V CPLD never drives the 3.3 V card high and no level dividers are needed. Reading `SDIO`
returns all six levels in the same bit positions ([2.6](#26-the-io-registers)). There is no
card-detect or write-protect switch: "no card" shows up as no answer to CMD55 during
initialization.

### Bit banging

The card samples CMD and DAT on the rising edge of CLK and changes its own outputs after the
falling edge. One clock is therefore three register accesses: write the drive word with CLK
low (CMD/DAT bits as you want them, 1 for every line you are not driving), read `SDIO` (the
card's bits are now valid), write the same word with CLK high.

```c
#define LO (IO_SDIO_RESET & ~SDIO_CLK)          /* 0x3D: every line released, CLK low */

static unsigned clk(unsigned drive)             /* one clock; returns the levels seen with CLK low */
{
    IO_SDIO = drive;                            /* falling edge: the card changes CMD/DAT */
    unsigned v = IO_SDIO;                       /* sample */
    IO_SDIO = drive | SDIO_CLK;                 /* rising edge: the card samples CMD/DAT */
    return v;
}
```

Everything released is 0x3F, the reset value; the bus idles with CLK high. To send, clear the
bits of the lines that carry a 0 (`LO & ~SDIO_CMD` puts a 0 on CMD); to receive, write `LO` so
every data line is released and read the card's bits. Because the register reads back levels,
the drive words can be precomputed and the read value used directly as a table index: bits
15..6 read 0, so `IO_SDIO` is an index 0..63.

The card does not care how slowly or unevenly it is clocked (the SD bus is static: the host
may stop the clock at any point), so interrupts can stay enabled and a transfer can be
paused for as long as you like. It does care about the maximum: 400 kHz until the card has an
address (identification), 25 MHz after that. The second is out of the 68000's reach; the
first is not quite: the BIOS's tightest loop, the 4-bit read, clocks the card at about
330 kHz and plain C as above at about 95 kHz, but an unrolled idle-clock loop of two `move.w`
per clock (16 CPU clocks) would run at 895 kHz, so do not use one before CMD3.

On the board a released line rises through its 10 k pull-up instead of being driven, CLK
included. With a few tens of pF on a line (an estimate, not a measurement) that is a few
hundred nanoseconds, against the 8 clocks (559 ns) that separate two `move.w` accesses to
`SDIO`. That margin is smaller than it was at 12 MHz and is the first thing to look at if a
card misbehaves on a board. The emulator does
not model edge rates.

### The protocol

What follows is the subset of the SD Physical Layer Simplified Specification (chapter 4 and
the timing diagrams in 4.12) that the BIOS uses. All of it is MSB first.

**Commands** are 48-bit frames on CMD, driven by the host:

| bits | content |
|---|---|
| 47 | start bit, 0 |
| 46 | transmission bit, 1 = host to card |
| 45..40 | command index |
| 39..8 | argument |
| 7..1 | CRC7 of bits 47..8: polynomial x^7 + x^3 + 1, initial value 0 |
| 0 | end bit, 1 |

In native mode the card always checks the CRC (SPI mode can switch it off, the native bus
cannot); a frame with a bad CRC gets no response. Two frames to remember: CMD0 is
`40 00 00 00 00 95`, CMD8 with argument 0x1AA is `48 00 00 01 AA 87`. A C version of the CRC,
returning the last byte as sent:

```c
static uint8_t crc7(const uint8_t *p, int n)    /* x^7 + x^3 + 1, as sent: (crc << 1) | 1 */
{
    uint8_t c = 0;
    while (n--) {
        c ^= *p++;
        for (int b = 0; b < 8; b++) c = (c & 0x80) ? (uint8_t)((c << 1) ^ 0x12) : (uint8_t)(c << 1);
    }
    return c | 1;
}
```

**Responses** come back on CMD, driven by the card: start bit 0, transmission bit 0, then

| type | length | after the two leading bits | used for |
|---|---|---|---|
| R1 | 48 | index (6), card status (32), CRC7, end bit | most commands |
| R2 | 136 | `111111`, then the 128-bit CID or CSD, whose last byte is its own CRC7 and end bit | CMD2 (CID), CMD9 (CSD) |
| R3 | 48 | `111111`, OCR (32), `1111111` instead of a CRC, end bit | ACMD41 |
| R6 | 48 | index 3, new RCA (16), condensed status (16), CRC7, end bit | CMD3 |
| R7 | 48 | index 8, reserved, voltage accepted (4) and the echoed check pattern (8) in the low 12 bits, CRC7, end bit | CMD8 |

The response's start bit comes Ncr = 2 to 64 clocks after the command's end bit; between a
response and the next command the host must give at least 8 clocks (Nrc), and as many between
two commands when the first has no response (Ncc). CMD0 has no response at all.

The **card status** in R1 has the error bits OUT_OF_RANGE (31), ADDRESS_ERROR (30),
BLOCK_LEN_ERROR (29), COM_CRC_ERROR (23), ILLEGAL_COMMAND (22), CARD_ECC_FAILED (21), CC_ERROR
(20) and ERROR (19), the CURRENT_STATE field in bits 12..9 (0 idle, 1 ready, 2 ident, 3 stby, 4
tran, 5 data, 6 rcv, 7 prg, 8 dis), READY_FOR_DATA (8) and APP_CMD (5, set when the card has
accepted CMD55 and takes the next command as an application command). A command with a bad CRC
or one that is illegal in the current state is not answered; the error shows in the status of
the next response.

**Initialization** walks the card from idle to transfer state:

| step | command | response | what for |
|---|---|---|---|
| 1 | at least 74 clocks with everything released | | power-up |
| 2 | CMD0, argument 0 | none | reset to idle state |
| 3 | CMD8, argument 0x1AA | R7, echoes 0x1AA | 2.7-3.6 V accepted; only v2 cards (SDHC/SDXC and newer SDSC) answer |
| 4 | CMD55 (RCA 0), then ACMD41 with 0x00FF8000, plus HCS (bit 30) for a v2 card | R1, then R3 | repeat until OCR bit 31 (power-up done) is set; allow 1 s. OCR bit 30 (CCS) = 1: SDHC/SDXC, block addressed |
| 5 | CMD2 | R2: CID | identification |
| 6 | CMD3 | R6: RCA | the card's relative address, used in the argument (bits 31..16) of CMD7, CMD9, CMD13 and CMD55 from now on; identification ends, full clock speed allowed |
| 7 | CMD9 with RCA | R2: CSD | capacity (CSD version 2: (C_SIZE + 1) x 512 KB) |
| 8 | CMD7 with RCA | R1 | select: stand-by to transfer state |
| 9 | CMD55 with RCA, then ACMD6, argument 2 | R1, R1 | 4-bit data bus (argument 0 = back to 1 bit) |
| 10 | CMD16, argument 512 (byte-addressed cards only) | R1 | block length |

**Data blocks** run on DAT3..0. A read block (CMD17, address = block number on SDHC/SDXC, byte
offset on SDSC) starts Nac clocks after the response with a start bit, all four lines low for
one clock, then 1024 nibbles, byte 0's high nibble first, DAT3 carrying bit 3 of each nibble
and DAT0 bit 0. Then come 16 clocks of CRC: each line carries its own CRC16-CCITT
(polynomial x^16 + x^12 + x^5 + 1 = 0x1021, initial value 0) over the 1024 bits that line
carried, MSB first, and finally an end bit (all lines high). Nac is a read access time: up to
100 ms on an SDHC card. Before ACMD6 a block is 4096 bits on DAT0 alone with one CRC16.

A write (CMD24) is the same block sent by the host, starting at least Nwr = 2 clocks after the
response's end bit. The card then answers on DAT0 with a **CRC status token**: start bit 0, three
bits (`010` accepted, `101` CRC error, `110` write error), end bit 1. After an accepted block it
holds DAT0 low (busy) while it programs, which on SDHC may legitimately take up to 250 ms; keep
clocking and wait for DAT0 to go high before the next command. A block with a wrong CRC is
discarded; there is no way to switch the write CRC off.

### The BIOS's driver (`fw/sd4.S`, `fw/sd.c`)

`fw/sd4.S` does the bit banging: `sd4_cmd` (frame out, up to 128 clocks of Ncr wait, 48 or
136 response bits in), `sd4_clocks`, `sd4_read512`, `sd4_write512` and `sd_crc16x4` (the four
CRC16s of a block). `fw/sd.c` does the framing, the checks and the waits:

* `sd_init`: the table above (80 clocks; CMD8 silence means a v1 card; up to about 1 s of
  ACMD41; a card that never answers CMD55 is "no card"). Until CMD3 it inserts a delay loop
  around every edge (`sd_slow`), which slows identification to about 25 kHz; data phases
  always run at full speed. CMD9's CSD gives the capacity for both CSD versions.
* Every command carries a correct CRC7, and the CRC7 and the index of every R1, R2, R6 and R7
  are checked (`SD_ERR_CRC`); R1's error bits are checked too (out of range and address errors
  are `SD_ERR_RANGE`, COM_CRC_ERROR `SD_ERR_CRC`, the rest `SD_ERR_CMD`).
* Read: CMD17, wait up to about 200 ms for the start bit on DAT0, 1024 nibbles through two
  64-byte tables (`SDIO` value to high nibble, to low nibble), CRC16s clocked past but not
  checked, 8 idle clocks.
* Write: CMD24, the four CRC16s computed first in assembler (6.9 ms), 2 clocks, start bit,
  data, CRCs, end bit; the CRC status token (anything but `010` is `SD_ERR_TOKEN`) and the busy
  wait (up to about 400 ms).
* Single-block commands only; byte-addressed (SDSC) cards take `lba * 512` and are limited to
  2 GB. Interrupts stay enabled throughout, and the driver also works with them masked (it
  polls). The monitor's `sd` command re-initializes the card and prints the type, bus width,
  RCA, capacity, CID and CSD.

What it costs, by the 68000 timing tables and *measured* in the emulator:

| operation | clocks | time |
|---|---|---|
| 4-bit read loop, per byte (3 accesses per nibble, two table lookups, a store) | 86.5 | 6.0 us |
| 512-byte block, data phase only | 44,300 | 3.1 ms |
| a command with a 48-bit response (frame, Ncr, response) | about 9,000 | 0.63 ms |
| `sys_sd_read_block`, *measured* (300 reads in 77 frames) | about 61,300 | 4.3 ms (120 KB/s) |
| write loop, per byte | 112 | 7.8 us |
| CRC16s of a block (`sd_crc16x4`) | 83,000 | 5.8 ms |
| `sys_sd_write_block`, *measured* (60 writes in 40 frames; emulated card busy 16 clocks) | about 159,000 | 11.1 ms, plus the card's own programming time |

At 4.3 ms a block the card keeps up
with the audio stream at the full line rate: `sdk/examples/sdplay.c` reads 8-bit samples from a
file straight into the BIOS's buffers and spends 80 % of its time waiting in `sys_audio_next`
(*measured*).
On the board the I/O alignment penalty ([2.3](#23-the-bus-and-video-time-slicing)) makes the
loops somewhat slower.

### Writing your own driver

A program can talk to the card itself, from user mode, with or without the BIOS's driver
having initialized it first. The C below is a complete minimal driver (it reuses `clk`, `LO`
and `crc7` from above): 4-bit initialization, block read and block write, with the error
checks a real card needs and the CRC16s computed bit-serially. *Measured* in the emulator,
built with the SDK's `-Os`: initialization within one frame (the emulated card is ready on the
second ACMD41), 32 block reads in 23 frames (12 ms a block, a third of the BIOS's speed),
8 block writes in 40 frames (83 ms a block, most of it the bit-serial CRC), and the BIOS's
`sys_sd_read_block` keeps working on the card afterwards; the same with `--sd-sdsc`.

```c
/* sdmin.c: a minimal native-bus SD driver in plain C: 4-bit init, block read, block write. */
#include <stdint.h>
#include "hw.h"
/* LO, clk() and crc7() as above */

/* 8 idle clocks (Ncc/Nrc), the 48-bit frame, then a response of nbits (48 or 136; 0 = none)
 * into r, MSB first, start bit in bit 7 of r[0]. 0, or -1 if the card did not answer. */
static int cmd(uint8_t idx, uint32_t arg, uint8_t *r, int nbits)
{
    uint8_t f[6] = { 0x40 | idx, arg >> 24, arg >> 16, arg >> 8, arg };
    f[5] = crc7(f, 5);
    for (int i = 0; i < 8; i++) clk(LO);
    for (int i = 0; i < 48; i++)
        clk((f[i >> 3] << (i & 7)) & 0x80 ? LO : LO & ~SDIO_CMD);
    if (!nbits) return 0;
    for (int n = 0; clk(LO) & SDIO_CMD; )      /* start bit: Ncr is 2..64 clocks */
        if (++n == 128) return -1;
    for (int i = 0; i < nbits / 8; i++) r[i] = 0;
    for (int i = 1; i < nbits; i++)
        r[i >> 3] = (uint8_t)(r[i >> 3] << 1 | (clk(LO) >> SDIO_CMD_BIT & 1));
    return 0;
}

#define WORD(r) ((uint32_t)(r)[1] << 24 | (uint32_t)(r)[2] << 16 | (r)[3] << 8 | (r)[4])
#define R1_ERRORS 0xFDF98008u                   /* card status error bits */

static uint16_t rca;
static int block_addr;                          /* 1: SDHC/SDXC, addresses are block numbers */

int sdmin_init(void)
{
    uint8_t r[17];
    for (int i = 0; i < 80; i++) clk(LO);      /* >= 74 clocks after power-up */
    cmd(0, 0, r, 0);                            /* GO_IDLE_STATE */
    int v2 = cmd(8, 0x1AA, r, 48) == 0;         /* R7 echoes 0x1AA; v1 cards stay silent */
    for (int n = 0; ; n++) {                    /* ACMD41 until power-up is done (< 1 s) */
        if (n == 10000 || cmd(55, 0, r, 48) || cmd(41, (v2 ? 0x40000000u : 0) | 0xFF8000, r, 48))
            return -1;
        if (r[1] & 0x80) break;                 /* OCR bit 31 */
    }
    block_addr = r[1] >> 6 & 1;                 /* OCR bit 30, CCS */
    if (cmd(2, 0, r, 136) || cmd(3, 0, r, 48)) return -1;      /* CID, then R6: the RCA */
    rca = (uint16_t)(r[1] << 8 | r[2]);
    if (cmd(7, (uint32_t)rca << 16, r, 48) || (WORD(r) & R1_ERRORS)) return -1;   /* select */
    if (cmd(55, (uint32_t)rca << 16, r, 48) || cmd(6, 2, r, 48) || (WORD(r) & R1_ERRORS))
        return -1;                              /* ACMD6 2: 4-bit bus */
    if (!block_addr && (cmd(16, 512, r, 48) || (WORD(r) & R1_ERRORS))) return -1;
    return 0;
}

#define NIB(v) (((v) & SDIO_DAT3 ? 8 : 0) | ((v) & SDIO_DAT2 ? 4 : 0) | \
                ((v) & SDIO_DAT1 ? 2 : 0) | ((v) & SDIO_DAT0 ? 1 : 0))

int sdmin_read(uint32_t lba, uint8_t *buf)
{
    uint8_t r[6];
    if (cmd(17, block_addr ? lba : lba * 512, r, 48) || (WORD(r) & R1_ERRORS)) return -1;
    for (long n = 0; clk(LO) & SDIO_DAT0; )    /* start bit: all four lines low */
        if (++n == 100000) return -1;
    for (int i = 0; i < 512; i++) {
        unsigned hi = clk(LO), lo = clk(LO);   /* high nibble first */
        buf[i] = (uint8_t)(NIB(hi) << 4 | NIB(lo));
    }
    for (int i = 0; i < 17; i++) clk(LO);      /* 16 CRC16 clocks (not checked), end bit */
    return 0;
}

static unsigned drive(unsigned nib)             /* CLK-low drive word putting nib on DAT3..0 */
{
    return LO & ~(nib & 8 ? 0 : SDIO_DAT3) & ~(nib & 4 ? 0 : SDIO_DAT2)
              & ~(nib & 2 ? 0 : SDIO_DAT1) & ~(nib & 1 ? 0 : SDIO_DAT0);
}

int sdmin_write(uint32_t lba, const uint8_t *buf)
{
    uint8_t r[6];
    uint16_t crc[4] = { 0, 0, 0, 0 };           /* CRC16-CCITT per line, polynomial 0x1021, init 0 */
    if (cmd(24, block_addr ? lba : lba * 512, r, 48) || (WORD(r) & R1_ERRORS)) return -1;
    clk(LO); clk(LO);                           /* Nwr >= 2 */
    clk(drive(0));                              /* start bit on all four lines */
    for (int i = 0; i < 1024; i++) {
        unsigned nib = i & 1 ? buf[i >> 1] & 15 : buf[i >> 1] >> 4;
        for (int l = 0; l < 4; l++)
            crc[l] = (uint16_t)(crc[l] << 1) ^ (((crc[l] >> 15) ^ (nib >> l)) & 1 ? 0x1021 : 0);
        clk(drive(nib));
    }
    for (int b = 15; b >= 0; b--)               /* the four CRCs side by side, MSB first */
        clk(drive((crc[3] >> b & 1) << 3 | (crc[2] >> b & 1) << 2 | (crc[1] >> b & 1) << 1 | (crc[0] >> b & 1)));
    clk(LO);                                    /* end bit: released = 1 */
    for (int n = 0; clk(LO) & SDIO_DAT0; )     /* CRC status token on DAT0: start bit ... */
        if (++n == 1000) return -1;
    unsigned tok = 0;
    for (int i = 0; i < 3; i++) tok = tok << 1 | (clk(LO) >> SDIO_DAT0_BIT & 1);
    clk(LO);                                    /* ... 3 status bits, end bit */
    if (tok != 2) return -1;                    /* 010 accepted, 101 CRC error, 110 write error */
    for (long n = 0; !(clk(LO) & SDIO_DAT0); ) /* busy (DAT0 low) while the card programs */
        if (++n == 200000) return -1;
    return 0;
}
```

To go faster, do what `sd4.S` does: keep `IO_SDIO_ADDR` and the two drive words (`LO`, 0x3F)
in registers, unroll, turn the levels into nibbles with a 64-byte table indexed by the raw
`SDIO` value (one for the high nibble, pre-shifted, one for the low), and compute the write
CRCs a byte at a time with tables (`sd_crc16x4` spreads each data byte into four lanes, one
per line, and runs a 256-entry CRC16 table on each). Multi-block transfers (CMD18 read,
CMD25 write, both ended with CMD12) save a command and an access time per block; the BIOS does
not use them, the emulator's card supports them.

Real cards differ from the emulator's in ways a driver must allow for (the BIOS's limits in
brackets): the response start can come anywhere from 2 to 64 clocks after a command (128), the
read start bit up to 100 ms after the response (about 200 ms), the busy time after a write up
to 250 ms (about 400 ms); ACMD41 may need many polls over up to 1 s; the RCA is the card's
choice; v1 and byte-addressed cards exist. Identification must stay under 400 kHz. A driver
tested only against the emulator, which answers everything after a fixed handful of clocks,
is most likely to fail on a real card by not waiting long enough. (The BIOS's driver itself
has so far run only in the emulator and against its card model in the host tests.)

### The emulator's card

`emu/sdcard.c` models a card on the native bus, clocked by the writes to `SDIO.CLK`: it samples
CMD and DAT on the rising edge and changes its outputs after the falling edge, and every line
reads as the AND of both sides. By default it is an SDHC card the size of the `--sd` image
(block addressed, CSD version 2); `--sd-sdsc` makes it a byte-addressed SDSC card with a
version 1 CSD. It checks the CRC7 of every command (a bad one gets no response and
COM_CRC_ERROR in the next status; an unknown command, or one illegal in the current state,
gets no response and ILLEGAL_COMMAND), keeps the card state machine and status bits, and
supports CMD0, 2, 3, 7, 8, 9, 10, 12, 13, 16 (512 only), 17, 18, 24, 25, 55, ACMD6 (1 or 4
bits), ACMD41 (an SDHC card insists on CMD8 first and HCS set) and ACMD51. Its timing is fixed:
Ncr 8 clocks, Nac 8 clocks, the CRC status token 2 clocks after a written block's end bit,
then 16 clocks of busy; ACMD41 reports ready on the second poll; the RCA is always 0x1234. It
verifies the four CRC16s of every written block: only a block with all four right (token
`010`) reaches the image, anything else gets `101`. `--sd-trace` logs every command, state
change and block transfer to stderr, which is the quickest way to see why a driver of your own
gets no answer.

### The filesystem

FatFs R0.15 (`fw/fatfs/`) with `FF_USE_LFN 1` and `FF_MAX_LFN 63` (long names in a static
buffer), `FF_FS_RPATH 2` (current directories, `f_getcwd`), two volumes with the names
`"C"` and `"D"` (`FF_STR_VOLUME_ID 1`; physical drive 0 is the flash, `fw/flashdisk.c`, drive
1 the card), `FF_FS_TINY` (one 512-byte sector window per volume), code page 437, timestamps
from the BIOS clock (`get_fattime` in `fw/clock.c`), `f_mkfs` for `format C:`, no file
locking. Both volumes are mounted on first use; a card error drops D:'s mount and closes the
files open on it, so the next call re-initializes the card. 8 files (descriptors 3..10) and 4
directory handles, shared by both drives. FAT32 needs a volume of at least 65,525 clusters
(64 MB with `mkimage.sh`); FAT12/16 cards work too. C:'s side is in [2.12](#212-the-flash-rom).

### Coexisting with the BIOS

The BIOS keeps no copy of `SDIO` (it writes whole precomputed words), but it does remember the
card: that it is initialized, block or byte addressed, on the 4-bit bus, in transfer state,
with 512-byte blocks. If you drive the card yourself, finish every transaction (data block,
CRC token, busy) and leave `SDIO` at 0x3F, everything released. If you reinitialize the card,
bring it back to the same state (CMD7, ACMD6 2, CMD16 512 on SDSC) and the BIOS carries on
unaware, as the example above shows; the RCA may change, the BIOS uses it only during
initialization. If you leave the card in another state (idle after a CMD0, 1-bit bus), the
BIOS's calls fail with `E_IO`: a failing file call drops the mount and marks the card
uninitialized, so the call after it starts over, but a failing raw block call does not, and
`sys_sd_read_block` keeps failing until a file call fails or the monitor's `sd` command runs.
FatFs caches a sector (and
the FAT's location) in memory: raw block writes into the FAT volume while files are open, or
between file calls, can be overwritten by that cache or make it stale. Use raw blocks only for
areas the filesystem does not own (a separate partition, or a card used without a filesystem).
Raw `lba` values are absolute card addresses: on a partitioned card, block 0 is the MBR.

## 2.11 Serial: the 68681 DUART

### Registers

The 68681 sits on the CPU's low data byte at `DUART_BASE` 0xF20000, register select from
A1..A4, so its 16 registers are at the odd addresses 0xF20001-0xF2001F (repeating every 32
bytes). Byte access at odd addresses only. Read and write names differ at some addresses.

| address | read | write |
|---|---|---|
| 0xF20001 | `DUART_MRA` (MR1A, then MR2A) | `DUART_MRA` (MR1A, then MR2A) |
| 0xF20003 | `DUART_SRA` status A | `DUART_CSRA` clock select A |
| 0xF20005 | **do not read** | `DUART_CRA` command A |
| 0xF20007 | `DUART_RBA` receive A (pops the FIFO) | `DUART_TBA` transmit A |
| 0xF20009 | `DUART_IPCR` input port change | `DUART_ACR` auxiliary control |
| 0xF2000B | `DUART_ISR` interrupt status | `DUART_IMR` interrupt mask |
| 0xF2000D | `DUART_CUR` counter upper | `DUART_CTUR` counter/timer upper preset |
| 0xF2000F | `DUART_CLR` counter lower | `DUART_CTLR` counter/timer lower preset |
| 0xF20011 | `DUART_MRB` | `DUART_MRB` |
| 0xF20013 | `DUART_SRB` status B | `DUART_CSRB` clock select B |
| 0xF20015 | **do not read** | `DUART_CRB` command B |
| 0xF20017 | `DUART_RBB` receive B | `DUART_TBB` transmit B |
| 0xF20019 | `DUART_IVR` (unused) | `DUART_IVR` |
| 0xF2001B | `DUART_IP` input port | `DUART_OPCR` output port configuration |
| 0xF2001D | `DUART_START_CTR` (read starts the counter/timer) | `DUART_OPR_SET` |
| 0xF2001F | `DUART_STOP_CTR` (read stops it / clears CTR) | `DUART_OPR_RESET` |

Status register bits (`SRA_*`, `SRB_*`): 0 RXRDY, 1 FFULL (3-byte FIFO full), 2 TXRDY,
3 TXEMT, 4 OE (overrun), 5 PE, 6 FE, 7 RB (break). ISR and IMR bits (`ISR_*`, `IMR_*`):
0 TXRDYA, 1 RXRDYA, 2 DBA, 3 CTR (counter/timer ready), 4 TXRDYB, 5 RXRDYB, 6 DBB, 7 IPC.
Command register: bits 1..0 receiver (01 enable, 10 disable), 3..2 transmitter, 7..4 misc:
`DUART_CR_RESET_MR` 0x10, `DUART_CR_RESET_RX` 0x20, `DUART_CR_RESET_TX` 0x30,
`DUART_CR_RESET_ERR` 0x40, `DUART_CR_RESET_BRK` 0x50; `DUART_CR_ENABLE` 0x05 enables both.

### How the BIOS sets up channel A

Before the POST (`duart_reset_init` in `fw/duart.S`): IMR = 0; CRA = reset MR pointer, reset
RX, reset TX, reset error status; ACR = `SERIAL_ACR_VALUE` 0x00 (baud-rate set 1, counter/timer
unused, no input-port interrupts); MR1A = `SERIAL_MR1_VALUE` 0x13 (8 bits, no parity, RxRDY
interrupt select); MR2A = `SERIAL_MR2_VALUE` 0x07 (1 stop bit, normal mode, no CTS/RTS);
CSRA = `SERIAL_CSR_VALUE` 0xCC (38,400 receive and transmit); CRA = 0x05. After the POST it
drains the receiver, resets error status and sets IMR = `IMR_RXRDYA`, and INTEN.DUART routes the
IRQ to level 3. Channel B and the counter/timer are left at their hardware-reset state
(disabled), and so is the output port (OPR 0, every OP pin high, which keeps the paddle
capacitors shorted). The BIOS writes ACR and IMR again only to start and stop paddle
measuring ([below](#the-input-and-output-ports)).

The POST report and the banner go out on channel A (and on the screen); then the BIOS releases
the port (spec `serial.console`, `console_serial` in `fw/main.c`). From the banner on, console
output goes to the screen only and console input comes from the keyboard only. The BIOS
writes channel A again only when a program asks (`sys_serial_putc`, a write to `/dev/ttya`),
and takes bytes out of the receive ring only for a program (`sys_serial_getc`, a read of
`/dev/ttya`) or for the monitor's `srec` command, which reads the records from the port itself
while it runs. The receive interrupt stays on the whole time. (The `flash` command's RAM
routine also prints its progress on the port, [2.12](#the-monitor-commands).) Nothing puts the
console back on the serial port: no system call, no monitor command.

38,400 baud is the top of the 68681's fixed table: CSR code 0xC is 38.4k in set 1 (ACR bit 7
= 0); other set-1 codes include 0xB = 9600 and 0x8 = 2400. In set 2 (ACR bit 7 = 1) code 0xC
means 19.2k, so **keep ACR bit 7 at 0** whenever you write ACR (it is write-only; the BIOS's
value is 0x00).

**Transmit** is polled: `serial_putc` waits for `SRA_TXRDY` and writes TBA, with interrupts
enabled. `sys_serial_putc` and writes to `/dev/ttya` send raw bytes this way, 260 us each at
38400 baud; only the POST and banner output adds `\r` before `\n`. You can write TBA yourself
(poll TXRDY first).

**Receive** is interrupt driven: the level-3 handler moves bytes from the 3-byte FIFO into a
512-byte ring, which `sys_serial_getc` and reads of `/dev/ttya` drain (`sys_getchar` does not
look at it). The ring holds 511 bytes; while it is full, further bytes are dropped without
being counted (only `SRA.OE`, a FIFO overrun, is counted, and `info` shows it). It is not
emptied between programs, so a program can find bytes that arrived before it started. Polling
SRA/RBA yourself races with that handler; to own the receiver, write IMR without
`IMR_RXRDYA` and put `IMR_RXRDYA` back before exiting (IMR is write-only and `sys_exit` does
not restore it).

### Channel B

Channel B's TXDB and RXDB are on the serial B header J11 (the FTDI pinout GND 1,
TXD 4, RXD 5, 5 V TTL levels). The header is wired as J2 is: pins 2, 3 and 6 are not
connected, so an FTDI cable or breakout goes into either. (On rev C3, J11's pin 3 carried 5 V
and pin 6 was the DUART's OP1, for a serial-mouse adapter. Revision 2's mouse is a USB one on the RP2354B.) Nothing in the BIOS uses channel B. Setting it up and sending (tested in the emulator with
`--duart-b-log`):

```c
static void duartb_init(void)
{
    DUART_CRB = DUART_CR_RESET_MR;
    DUART_CRB = DUART_CR_RESET_RX;
    DUART_CRB = DUART_CR_RESET_TX;
    DUART_CRB = DUART_CR_RESET_ERR;
    DUART_MRB = SERIAL_MR1_VALUE;               /* MR1B: 8 bits, no parity */
    DUART_MRB = SERIAL_MR2_VALUE;               /* MR2B: 1 stop bit */
    DUART_CSRB = 0xCC;                          /* 38400 RX and TX (ACR[7] = 0, set by the BIOS) */
    DUART_CRB = DUART_CR_ENABLE;
}

static void duartb_putc(uint8_t c)
{
    while (!(DUART_SRB & SRB_TXRDY)) ;
    DUART_TBB = c;
}
```

Receive by polling `SRB_RXRDY` and reading `DUART_RBB`, or enable `IMR_RXRDYB` (together
with `IMR_RXRDYA`) and drain channel B from a level-3 hook: the BIOS's level-3 handler only
drains channel A, and the interrupt is level sensitive, so the hook must empty channel B's FIFO
or the machine stays in the interrupt.

### The input and output ports

The 68681's six inputs IP0..IP5 and eight outputs OP0..OP7 serve the Atari joystick port J12
and its paddle circuit (the wiring is in [2.13](#213-leds-user-pins-and-headers)):

| pin | `hw.h` | use |
|---|---|---|
| IP0 | `JOY_IP_UP` | joystick up; paddle A end of charge |
| IP1 | `JOY_IP_DOWN` | joystick down; paddle B end of charge |
| IP2 | `JOY_IP_LEFT` | joystick left; paddle B's button |
| IP3 | `JOY_IP_RIGHT` | joystick right; paddle A's button |
| IP4 | `JOY_IP_FIRE` | joystick fire |
| IP5 | `JOY_IP_SPARE` | spare: pulled up, reads 1 |
| OP0 | `JOY_OP_DISCHARGE` | shorts both paddle capacitors while the pin is high |
| OP1..OP7 | | not connected |

**Reading.** `DUART_IP` returns the levels of IP0..IP5 in bits 0..5, unlatched (bits 6 and 7
read 1). Every input has a 10 k pull-up and a closed switch pulls it low, so
`~DUART_IP & 0x1F` is the switch mask, already in the bit order of the `JOY_*` constants:
that is all `sys_joystick` does.

**Change detection.** `DUART_IPCR` bits 3..0 are the levels of IP3..IP0, and bits 7..4
(`IPCR_DIP0`..`IPCR_DIP3`) are set when that input has changed since IPCR was last read;
reading IPCR clears them. ACR bits 3..0 (`ACR_IPC0_EN`..`ACR_IPC3_EN`) let a change on that
input set ISR.IPC, which with `IMR_IPC` set holds the level-3 request until IPCR is read. IP4
and IP5 have no change detector. The 68681 samples its inputs at 38.4 kHz, so a change is
detected 26..52 us after it happens; the emulator compares the lines once per video line and at
every DUART access. The BIOS's level-3 handler reads IPCR whenever
ISR.IPC is set, before it calls the level-3 hook, so a hook finds the change bits already
cleared: for input-change interrupts of your own, replace vector 27.

**Outputs.** The OP pins carry the complement of the output port register: `DUART_OPR_SET`
sets the register bits written as 1, which drives those pins low; `DUART_OPR_RESET` clears
them, which drives the pins high. The register is write-only and resets to 0, every pin high;
the BIOS never writes OPCR, so it stays at its reset value 0 and every pin follows the
register. With OPR bit 0 clear (the reset state) OP0 is high and the transistors short both
paddle capacitors; `DUART_OPR_SET = JOY_OP_DISCHARGE` releases them to charge.

**How the BIOS times the paddles** (`fw/joy.c`). The first `sys_paddles` call shorts the
capacitors, presets the counter/timer to 0xFFFF, writes ACR = `JOY_ACR_PADDLES` 0x33 (bit 7 =
0 keeps baud-rate set 1; bits 6..4 = 011, counter mode from X1/16, 230.4 kHz or 4.34 us a count,
so the 16-bit count, which rolls over and keeps counting, comes round every 284 ms; it is
counter mode because the data sheet says the count should not be read in timer mode; bits 1..0 enable change interrupts on IP0
and IP1), starts the counter/timer, reads IPCR to drop stale changes and writes IMR =
`IMR_RXRDYA | IMR_IPC`; the capacitors stay shorted until the next VBLANK. Every VBLANK
interrupt then

1. turns the counts collected in the frame that just ended into the `struct paddles` that
   `sys_paddles` copies out (2,764 counts, 12 ms, scale to 1023; longer clamps to 1023; a line
   that did not fall gives 1023 and a clear valid bit);
2. if the capacitors were released, shorts them (`OPR_RESET`). The lines that had fallen rise
   again, and when the DUART reports that rise (26..52 us later, so the discharge has
   certainly been sampled), the level-3 handler notes the count (CUR, CLR, then CUR again until
   the two upper bytes agree, so a borrow between the reads cannot tear the value) and
   releases the capacitors (`OPR_SET`). There is no timed wait.
3. if they were still shorted because no line rose (no paddle had charged, or none is plugged
   in), notes the count and releases them at once. A frame in which neither paddle charged is
   therefore followed by a frame spent shorted, and with nothing plugged in the capacitors are
   released every other frame.

When a capacitor passes the 74HC14's threshold, the gate pulls its line low; the level-3
handler sees ISR.IPC, reads IPCR (which clears it) and the count, and stores start - now (the
counter counts down) for each line that fell, keeping only the first fall of a frame. With two
paddles the handler runs three times a frame: the rise after the short (one interrupt for both
lines) and the two falls (*measured* in the emulator: 360 interrupts in 120 frames; 240 when
both lines fall together). The counter resolves 4.34 us, a third of a step of the 0..1023 scale (11.7 us); what limits a
reading is the detector's 26..52 us delay, which varies with the sampling phase, and the delay
before the handler reads the count, which waits behind the level-4 line handler: about 8 bits.

**Sharing.** While paddles are measured, ACR and the counter/timer belong to the BIOS, and
`IMR_IPC` must stay set. The BIOS writes ACR and IMR whole only when measuring starts
(`JOY_ACR_PADDLES`, `IMR_RXRDYA | IMR_IPC`) and when it stops (`SERIAL_ACR_VALUE`,
`IMR_RXRDYA`), so a program that adds `IMR_RXRDYB` for channel B writes IMR after its first
`sys_paddles` call (`IMR_RXRDYA | IMR_IPC | IMR_RXRDYB`) and again after `sys_paddles(NULL)`.
The counter/timer cannot be shared: a program uses it ([below](#the-countertimer-as-a-second-timer))
or the paddles, not both.

### The counter/timer as a second timer

The 68681's 16-bit counter/timer, clocked from the 3.6864 MHz crystal (or crystal/16), can
interrupt at level 3 at a rate of your choosing. It is free unless the program measures
paddles: from the first `sys_paddles` call until `sys_paddles(NULL)` or the end of the program
it is the BIOS's paddle timer ([above](#the-input-and-output-ports)), and a program that uses
it as below must not call `sys_paddles`. In timer mode the CTR bit sets once every
2N source clocks (N = the preset), and reading `STOP_CTR` clears it while the timer keeps
running:

```c
/* ctimer.c: the 68681 counter/timer as a second periodic interrupt (level 3). */
#include <stdint.h>
#include <stdio.h>
#include "hw.h"
#include "syscalls.h"

#define ACR_TIMER_X1 0x60       /* ACR[6:4] = 110: timer mode, X1 clock; ACR[7] = 0 keeps 38400 */
static volatile uint32_t count;

static void duart_hook(void)    /* level 3, after the BIOS has drained the RX FIFO */
{
    if (DUART_ISR & ISR_CTR) {
        (void)DUART_STOP_CTR;   /* timer mode: clears CTR, the timer keeps running */
        count++;
    }
}

int main(void)
{
    unsigned rate = 8000;
    unsigned n = (unsigned)(DUART_XTAL_HZ / (2UL * rate));     /* period = 2N X1 clocks */
    sys_set_irq_handler(3, duart_hook);
    DUART_CTUR = (uint8_t)(n >> 8);
    DUART_CTLR = (uint8_t)n;
    DUART_ACR = ACR_TIMER_X1;
    (void)DUART_START_CTR;
    DUART_IMR = IMR_RXRDYA | IMR_CTR;           /* keep the BIOS's serial receive interrupt */
    uint32_t t0 = sys_ticks(); while (sys_ticks() == t0) ;
    uint32_t c0 = count; t0 = sys_ticks();
    while (sys_ticks() - t0 < 60) ;
    uint32_t c = count - c0;
    DUART_IMR = IMR_RXRDYA;                     /* the BIOS's value */
    DUART_ACR = SERIAL_ACR_VALUE;
    (void)DUART_STOP_CTR;
    sys_set_irq_handler(3, NULL);
    printf("N=%u: %lu interrupts in 60 frames\n", n, (unsigned long)c);
    return 0;
}
```

In the emulator it counts 8,024 interrupts in 60 frames (8,014 Hz expected, and 60 frames are 1.0013 s). The cleanup
at the end matters: with CTR left enabled in IMR after the program exits, nothing clears it and
the machine hangs in the level-3 interrupt. The values it writes back, ACR =
`SERIAL_ACR_VALUE` and IMR = `IMR_RXRDYA`, are also what `sys_paddles(NULL)` and the end of a
paddle-measuring program leave. (The ACR fields, `ACR_CT_MODE0`..`2` for the mode and source
included, are in the spec and `hw.h`, from the MC68681 data sheet.)

### Access cost

A DUART access waits for the 68681's own DTACK, 2-3 of its clocks after chip select. That is
irrelevant at 38,400 baud (one character every 260 us, 3,730 clocks) but makes the DUART a poor
place to poll in a tight loop.

## 2.12 The flash ROM

### Layout and reading

The 1 MB window at 0xE00000 is two SST39SF040 chips side by side: U4 holds the even bytes
(D15..D8), U5 the odd bytes (D7..D0); chip byte address N is CPU word address `ROM_BASE + 2N`.
Reads take 4 clocks at any alignment and never wait for a slot, so the flash is the fastest
memory on the board for code and read-only data. The window is two parts:

| range | sectors | contents |
|---|---|---|
| 0xE00000-0xE3FFFF | 0-31 | the BIOS image, `ROM_IMAGE_SIZE` = 256 KB: vectors, code, data, padded with 0xFF, its last word set so that the 16-bit sum of all words is 0 (`fw/mkrom.py`; the POST checks it). About 76,000 bytes are used. |
| 0xE40000-0xEFFFFF | 32-127 | drive C: (`FLASH_VOL_OFFSET`, `FLASH_VOL_SIZE` = 768 KB): a FAT12 volume without a partition table, 1536 sectors of 512 bytes, 4 KB clusters, two FATs, 224 root entries |

The volume's layout is chosen for the flash: the boot sector, the two FATs and the root
directory (14 sectors) take volume sectors 0-31, the volume's first two erase sectors (window
sectors 32 and 33), and the data area starts at volume sector 32, so each 4 KB cluster lies
inside one 8 KB erase sector. `format C:` at the monitor prompt (FatFs
`f_mkfs`, with the erase sector as its alignment) uses 2 reserved sectors and pads the FATs to
8 sectors each to get there;
`tools/mkflashvol.sh` on the host uses 16 reserved sectors and one-sector FATs instead
(`mkfs.vfat -F 12 -s 8 -f 2 -r 224 -R 16`, on an image filled with 0xFF beforehand, so that
the unused clusters are erased flash rather than zeros that would have to be erased before
use). Either way the data area starts at the same place. `make flash` builds
`fw/build/c.img` with it from `flashfs/` (`AUTOEXEC.CMD`, `README.TXT`) and the SDK's
example programs, stripped (the loader needs only the program headers and the segments, and
symbols would double the size), and `fw/mkrom.py --split` puts the BIOS image and the volume together as
`fw/build/flash.img`, the whole window, and splits that into `rom_even.bin` (U4) and
`rom_odd.bin` (U5) for the TL866 programmer. Programming the chips from those installs both;
the monitor's `flash` command ([below](#the-monitor-commands)) rewrites only the BIOS image
and leaves C: alone.

### Programming

Commands are JEDEC sequences, issued as **word writes with the byte repeated in both halves**
so that both chips see them at once (`flash` section of the spec; constants in `hw.h`):

| operation | sequence |
|---|---|
| program a word | 0xAAAA -> `FLASH_CMD1` (0xE0AAAA), 0x5555 -> `FLASH_CMD2` (0xE05554), 0xA0A0 -> `FLASH_CMD1`, data -> address; poll until a read of the address returns the data (at most `FLASH_T_BYTE_PROGRAM_US` = 20 us) |
| erase the 8 KB sector containing X | 0xAAAA -> CMD1, 0x5555 -> CMD2, 0x8080 -> CMD1, 0xAAAA -> CMD1, 0x5555 -> CMD2, 0x3030 -> X; poll until X reads 0xFFFF (at most `FLASH_T_SECTOR_ERASE_MS` = 25 ms) |
| read IDs | 0xAAAA -> CMD1, 0x5555 -> CMD2, 0x9090 -> CMD1; `ROM_BASE` reads 0xBFBF (`FLASH_MFR_ID` in both bytes), `ROM_BASE + 2` reads 0xB7B7 (`FLASH_DEV_ID`); 0xF0F0 anywhere returns to read mode |

A sector is 4 KB per chip, `FLASH_SECTOR_BYTES` = 8 KB in the CPU's view, so the window has 128
sectors; the BIOS image is sectors 0-31, C: sectors 32-127. Programming can only clear bits: erase first. While a
chip programs or erases, every read from it returns status (DQ7 inverted, DQ6 toggling)
instead of data. There is no write protection besides the unlock sequence: any write to the ROM
region reaches the chips (CPLD1 pulses ROMWE and gives DTACK), so stray writes are harmless
unless they happen to form a command.

**Why from RAM with interrupts masked.** During a program or erase, nothing can be fetched from
the flash: not the BIOS's code, not its interrupt handlers (the vector table is in RAM but
points into the ROM), not the system-call dispatcher. So the routine that issues commands and
polls must run from RAM, and no interrupt may be taken until the chip is back in read mode.
User programs already run from RAM; they need supervisor mode to mask interrupts, for example
with `super_call` from [2.1](#getting-into-supervisor-mode):

```c
static volatile uint16_t prog_data;
static uint32_t flash_program_word(uint32_t addr)   /* run with super_call: IPL 7 */
{
    volatile uint16_t *cmd1 = (volatile uint16_t *)FLASH_CMD1;
    volatile uint16_t *cmd2 = (volatile uint16_t *)FLASH_CMD2;
    volatile uint16_t *dst = (volatile uint16_t *)addr;
    uint16_t v = prog_data;
    *cmd1 = 0xAAAA;
    *cmd2 = 0x5555;
    *cmd1 = 0xA0A0;
    *dst = v;
    for (uint32_t n = 0; n < 1000; n++)         /* data sheet: <= 20 us */
        if (*dst == v) return 0;
    return 1;
}

/* prog_data = 0x1234; super_call(flash_program_word, ROM_BASE + 0xFFFFE); */
```

In the emulator the word at 0xEFFFFE, the last word of the window, changes from 0xFFFF to
0x1234. It lies in C:'s last cluster, which is free on the volume `make flash` builds (and the
BIOS rewrites a free cluster's whole erase sector before it uses it); on a fuller C: the same
write would damage a file. There is no unused flash any more: everything outside the BIOS
image belongs to C:, so a program that wants its own data in the flash should keep it in a
file and let the BIOS write it. The NMI button must not be pressed while a command is in
progress (its handler is in the flash). Never erase or program sectors 0-31 from a program: a
damaged BIOS image means reprogramming the chips in an external programmer; erasing a sector
of 32-127 destroys part of C: (`format C:` is the way back).

### Writing the C: volume

The BIOS's block driver for C: is `fw/flashdisk.c`. Reads copy 512-byte sectors straight out
of the window (from the cache instead, if it holds a newer copy). Writes go through one 8 KB
cache in BIOS RAM ([1.7](#writing-to-c) has the consequences):

1. A sector write whose erase sector is not in the cache first writes the cache back if it is
   dirty, then copies the new erase sector (16 volume sectors) from the flash into it.
2. The 512 bytes are compared with the cached copy; only if they differ are they copied in
   and the cache marked dirty. FatFs rewrites FAT and directory sectors often with the same
   contents, and those writes cost nothing.
3. Writing back (`flashdisk_flush`) happens when the cache has to move, on FatFs's
   `CTRL_SYNC` (every `f_close`/`f_sync`, and at the end of every delete, rename, mkdir and
   `f_utime`), when a program exits, and before every monitor prompt. It calls
   `flash_write_sector`, which runs operation 2 of `flash_ram_op` (`fw/flashram.S`, assembled
   into `.data`, so it runs from BIOS RAM) with interrupts masked: erase the sector, program
   the 4096 words, skipping those that are 0xFFFF, and verify. The data sheet's figures give
   about 100 ms (erase up to 25 ms, a word program up to 20 us); the routine's own loop,
   which polls the chip and between polls watches `INTSTAT.VBLANK`, makes it about 130 ms for a
   full sector (*measured* in the emulator, whose chips finish after a few status reads:
   1,868,664 clocks). Each
   VBLANK flag the routine sees it clears and counts; afterwards the C side adds the count to
   the tick counter and the clock, as if the interrupts had been taken.
4. A timeout or a verify mismatch drops the cache and fails the FatFs call with a disk error,
   `E_IO`.

`info hw` at the monitor prompt shows how many erase/program cycles C: has had since reset, and
whether the cache is dirty.

**In the emulator** the window is the `--rom` file, read whole at start (padded with 0xFF to
1 MB), and the chips are modeled down to the command sequences and status reads.
`--rom-save FILE` writes the window to `FILE` at exit if a program or erase changed it, which
is how `make run` keeps C: from one run to the next (it saves to the image it boots,
`fw/build/flash.img`). Without `--rom-save`, whatever the machine wrote is gone at exit.

### The monitor commands

* `flashid` prints the two ID words (`bfbf/b7b7` = two SST39SF040s).
* `flash FILE` reads a 256 KB BIOS image (`fw/build/rom.bin`, from either drive) into RAM at
  `USER_BASE` (0x008000-0x047FFF, clobbering user RAM), checks its size and zero word sum, asks
  `y/N`, then hands over to a routine in RAM (`fw/flashram.S`, operation 1) which, with
  interrupts masked, erases, programs and verifies the 32 sectors of the BIOS image (a `.` per
  sector on the serial port) and jumps through the new image's reset vectors. C:, in sectors
  32-127, is not touched, so the files on it survive a BIOS update. On a timeout or verify mismatch it prints the
  sector and stops the CPU. All of that output goes to serial port A only (the routine cannot
  call the BIOS's screen code, which is in the flash it is rewriting), so attach a terminal to
  follow it; the screen only says that programming has started. Do not press NMI or reset while
  it runs.
* `reboot` jumps through the reset vectors at `ROM_BASE` (SSP and PC) without resetting the
  glue: the way to start a ROM image that was just written.

## 2.13 LEDs, user pins and headers

* `GPIO_LED0`, `GPIO_LED1`: the BIOS uses them as POST codes (LED0 = POST started, both = RAM
  test, LED1 = C initialization, alternating = RAM failure) and leaves both off; `sys_exit`
  turns them off; the monitor's `led n` sets them.
* There are no general-purpose user pins. The DUART's pins serve the joystick port (below):
  IP5 is the only spare DUART input, pulled up and not on any connector; OP1..OP7 are not
  connected. CPLD2 has two pins and three macrocells
  left.
* The board of revision 2 is not drawn yet. What follows is the wiring of the rev C3 board,
  which revision 2 keeps where the plan (`docs/rev2-plan.md`) does not say otherwise; the
  positions and the bench headers are the ones most likely to change.
* The joystick port J12 (spec `joystick`) is a DE-9 male, on rev C3 on the front edge between
  the microSD socket and the buttons, with the Atari pinout: 1 up, 2 down, 3 left, 4 right,
  5 paddle B pot, 6 fire, 7 +5 V (through F2, a 200 mA polyfuse), 8 GND, 9 paddle A pot; the
  shell is grounded. The five switch lines go through 1 k series resistors to IP0..IP4 (up,
  down, left, right, fire), which have 10 k pull-ups, so a closed switch reads 0; an Atari
  paddle's button is on the right line (paddle A) or the left (paddle B). Each pot (1 M in an
  Atari paddle) charges a 15 nF capacitor from +5 V through a 1 k series resistor, which limits
  the discharge transistor's current when the pot is at its end stop (about 0 ohm) and is
  negligible for the timing; a 74HC14 Schmitt inverter (U14)
  watches each capacitor and, once it passes the threshold, pulls the up line (paddle A) or the
  down line (paddle B) low through a Schottky diode (D6, D7). A dual NPN (Q1, MMDT3904), its
  bases driven from OP0 through 4.7 k each, shorts both capacitors while OP0 is high
  ([2.11](#the-input-and-output-ports)). A joystick has no pots, so the gates never pull its
  up and down lines; paddles have no up or down switches.
* Headers for the bench on rev C3: J7 JTAG (ByteBlaster pinout, the two CPLDs in a chain) and J9, a 2x15
  header with gusmanb's LogicAnalyzer pinout carrying the bus control signals and A1-A4 through
  100 ohm (see kicad/README.md). Revision 2 has two 2x16 sockets in J9's place (J9 and J19) that
  two such analyzers stand in, with 48 signals: rev C3's 24, then IOCS, HALT, the link's two wires,
  A5-A8 and D0-D15; and J7 is one row of five pins, GND, TCK, TDI, TDO, TMS, the order of an FT232H
  adapter's GND and D0-D3, with 100 ohm in series with each signal.

## 2.14 Running without the BIOS

### What the BIOS leaves when your program starts

* Vectors at 0x000000-0x0003FF as described in 2.7 (vector 28 on the BIOS's fast level-4
  handler); BIOS data at 0x000400-0x00683B; supervisor stack below 0x008000.
* C:'s write cache clean (the monitor writes it back before starting a program); the current
  drive and directories as the last command or program left them.
* INTEN = 0x000D (VBLANK, the link, DUART); GPIO = 0 plus the video mode's bits (0x0024
  after `mode 640`); AUDIO = 0x80 (the idle level; no
  audio stream open) and AUDCTL = 0 (playing); SDIO = 0x3F (every line released, CLK high); the SD card initialized
  and in transfer state on the 4-bit bus if anything has used D: since reset (a program loaded
  from C: may find the card untouched; one loaded from D:, or found by a search that reached
  `D:/`, does not).
* DUART channel A at 38400 8N1 with IMR = RXRDYA, released: the BIOS writes it only when the
  program asks, and its receive ring may already hold bytes. ACR = 0x00; channel B and the
  counter/timer idle; paddle measuring off and OPR 0 (the paddle capacitors shorted).
* Page 0 displayed with the console on it, in the video mode the monitor's `mode` command
  last set (320 wide in color after reset).
* The CPU in user mode with SR = 0x0000, USP pointing at `{return address, argc, argv}` just
  below the argument strings, D0-D7 and A1-A6 cleared (A0 holds the entry address).

### Taking the machine over

A program can take as much as it wants:

1. Enter supervisor mode through a TRAP vector of its own (`super_call`, or a handler that
   sets the S bit in the stacked SR before `rte` to continue in supervisor mode).
2. `ori.w #0x0700,%sr` while reconfiguring; load SSP with a stack of your own if you will run
   long in supervisor mode.
3. Install your own vectors for the interrupts you use, and for the bus error, address error,
   illegal instruction and TRAP vectors if you want your own crash handling.
4. Program INTEN, GPIO, SDIO, the soft switches and the DUART to your needs, keeping your own
   shadows of INTEN and GPIO (SDIO reads back).
5. Lower the mask to the level you want.

What depends on what, if you still want parts of the BIOS:

| BIOS service | needs |
|---|---|
| any system call | vector 47 intact, BIOS data 0x000400-0x007FFF intact, room on the supervisor stack |
| files, raw blocks, `sys_exec` | the above; works with interrupts masked (the SD driver polls, and C:'s flash routine masks them anyway) |
| console output | the above; page 0 is drawn on (the DUART is not touched) |
| `sys_getchar`, `sys_pollchar`, `sys_key_event`, stdin, `sys_mouse`, `sys_mouse_next` | the level-2 BIOS handler (vector 26, `INTEN_LINK`, mask below 2); the repeat of a held key also needs the level-1 handler |
| `sys_serial_getc`, reads of `/dev/ttya` | the level-3 BIOS handler (vector 27, `INTEN_DUART`, `IMR_RXRDYA`, mask below 3); a `/dev/ttya` read waits for ever otherwise |
| `sys_serial_putc`, writes to `/dev/ttya` | channel A's transmitter as the BIOS set it up; works with interrupts masked (it polls) |
| `sys_joystick` | nothing but the DUART's input port; works with interrupts masked |
| `sys_paddles` | the level-1 and level-3 BIOS handlers (vectors 25 and 27, `INTEN_VBLANK` and `INTEN_DUART`, mask 0) and the DUART's ACR, IMR, counter/timer and OPR as the BIOS writes them; otherwise the results stop changing |
| `sys_ticks`, `sys_wait_vblank`, `sys_sleep_ms` | the level-1 handler (vector 25, enable on, mask 0); the waits spin forever otherwise |
| `sys_audio_start`, `sys_audio_next`, `sys_audio_last`, an audio callback, `audio_in_start` | the level-4 handler (vector 28 as the BIOS sets it, mask below 4), INTEN written only through the BIOS, and the BIOS data area, which holds the buffers; otherwise nothing plays and a blocking `sys_audio_next` or `sys_audio_last` waits for ever |
| `sys_exit` | returns to the monitor with a fresh supervisor stack and mask 0: vectors and DUART state you changed stay changed |

What you lose by taking it all: the console, keyboard decoding, the serial receive ring, the
tick counter, FAT file access (unless you keep the BIOS data area and call it), and the crash
reports. What you gain: the whole 1 MB of RAM except what you choose to keep (even
0x000400-0x007FFF if you will never call the BIOS again), all interrupt levels, and no
per-interrupt overhead you did not write.

There is no clean way back from a full takeover other than the reset button (the POST takes
about 3.7 s). A program that wants to return to the monitor must restore the vectors, INTEN, GPIO
(the mode bits as the BIOS had them), AUDCTL, the DUART's IMR, ACR,
counter/timer and OPR, and page 0, leave
the BIOS data area intact, and then call `sys_exit`.

### Other ways in

* **S-records**: type `srec` at the monitor prompt and send an S-record file over the serial
  port ([1.2](#on-the-board)); data is accepted only for 0x008000-0x0FFFFF; `go [addr]` starts
  it in user mode with `argc` 0. This needs no SD card.
* **A different ROM**: the reset vectors always come from `ROM_BASE`, so code that must run
  before the BIOS has to replace the BIOS image (`flash`, or an external programmer with the
  even/odd split images). A broken image can only be recovered with the external programmer.
  The rest of the flash is drive C:, so code and data for a program to call or read in place
  belong in a file there.
* **A script**: `C:/AUTOEXEC.CMD` can start a program at every reset (a line with its name),
  which is the nearest thing to a ROM-resident application without replacing the BIOS.

---

## Appendix A: Cycle budget

One CPU clock = 69.8 ns (14,318,182 a second).

| quantity | clocks | time |
|---|---|---|
| slot (one video word or one CPU RAM access; one color subcarrier cycle) | 4 | 279 ns |
| pixel (320 wide) | 2 | 140 ns |
| line (`VIDEO_NTSC_LINE_CLOCKS`) | 912 | 63.70 us |
| visible part of a line | 640 | 44.7 us |
| horizontal blanking (front porch + sync + back porch) | 272 | 19.0 us |
| frame (`VIDEO_NTSC_FRAME_CLOCKS`) | 238,944 | 16.69 ms |
| visible lines (240) | 218,880 | |
| vertical blank, line 240 to line 0 | 20,064, 22 lines | 1.40 ms |
| VBLANK interrupt (line 243) to line 0 | 17,328, 19 lines | 1.21 ms |
| HSYNC to first pixel of the line | 192 | 13.4 us |
| HSYNC to the first stretch in which a write to AUDIO does not wait | 128 to 228 | 8.9 to 15.9 us |

| memory and I/O access | clocks |
|---|---|
| RAM or CPLD2 register, cycle starting on a slot boundary | 4 |
| RAM or CPLD2 register, cycle starting mid-slot | 6 |
| ROM (flash) read, soft-switch write | 4, any alignment |
| 68681 register | 4 + the 68681's DTACK delay (0.5-0.8 us); a second DUART cycle in a row a little more |
| write to AUDIO while the register counts | up to 128 more |
| peak RAM accesses | 3,579,545 per second (one per slot) |

| operation | clocks |
|---|---|
| interrupt entry (autovector), book / plus VPA IACK on the board | 44 / roughly 50-60 |
| `rte` | 20 |
| `trap #n` entry | 34 |
| trivial system call (`sys_ticks`), *measured* | about 450 |
| BIOS HSYNC handler playing the audio stream (fast handler), hand count / *measured* | 242 / 240.4 per line, 27 % of the CPU (73.7 % left) |
| BIOS slow handler + empty audio callback, *measured* | 272 per line, 30 % (70.2 % left) |
| BIOS slow handler + C / assembler callback writing a sample and taking the next from a ring, *measured* | 454 / 390 per line, 50 % / 43 % |
| BIOS recording handler (`sys_audio_rec_start`), *measured* | 315 per line, 34 % |
| BIOS HSYNC interrupt while no stream plays and no callback or hook is installed | 0 (the interrupt is off) |
| own HSYNC vector, C `interrupt_handler` / assembler, *measured* | 226 / 196 per line |
| `memcpy` of a page, both pointers even or both odd, *measured* | about 430,000 (1.8 frames) |
| `memcpy` of a page, one pointer even and one odd, *measured* | about 1,680,000 (7 frames) |
| `memset` of a page, *measured* | about 418,000 (1.75 frames) |
| `movem.l` fill of a page (2.4), *measured* | about 179,000 (0.75 frame) |
| console character, in a string / through `sys_putchar`, *measured* | about 3,200 / 3,600 |
| console scroll, *measured* | about 490,000 (34 ms) |
| serial byte at 38400 baud (`sys_serial_putc`, `/dev/ttya`) | 3,730 (260 us) |
| paddle measuring, per frame, nothing plugged in / two paddles, *measured* on rev C3 | about 430 / 3,500 (0.2 % / 1.5 % of the CPU) |
| SD 4-bit read loop (BIOS, `sd4_read512`), per byte | 86.5 |
| SD block read, data phase / `sys_sd_read_block`, *measured* | 44,300 / about 61,300 (3.1 ms / 4.3 ms, 120 KB/s) |
| SD block write, `sys_sd_write_block`, *measured* (emulated card busy 16 clocks) | about 159,000 (11.1 ms, of which 5.8 ms CRC16s), plus the card's programming time |
| C: read, 200 KB in 8 KB `sys_read`s, *measured* | 7 frames (0.12 s, about 1.7 MB/s) |
| C: erase/program cycle of a full 8 KB sector, interrupts masked, *measured* (emulated chips) | about 1,870,000 (130 ms); data sheet worst case about 100 ms of chip time |
| single-precision soft-float multiply-add, *measured* | about 3,100 |

At 14,318,182 clocks per second: 15,700 lines and 59.92 frames per second.

## Known discrepancies

Places where the repository disagrees with itself, found while writing this guide. The guide
follows the code. The passes for spec revisions 4 to 11 (the boards up to rev C3) found some
thirty, all fixed at the time; their list is in this guide as it stands at the git tag
`rev-c3`.

The revision 13 pass (board revision 2, 2026-11-29) found these, which are open:

* **`sys_exec`'s limits.** This guide said 16 words and 255 bytes; the code takes
  32 words and 511 bytes (`ARGS_MAX_WORDS`, `ARGS_MAX_BYTES`). The guide now says so.
* **The supervisor stack is under 6 KB.** The BIOS's data has grown to 0x643C bytes; older
  text here and in `fw/README.md` promised 8 or 13 KB.
