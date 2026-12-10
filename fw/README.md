# fw/ -- other-m68k BIOS / monitor ROM

256 KB ROM image (the first 256 KB of the 1 MB window of the two SST39SF040 flash chips; the
other 768 KB are drive C:): power-on self test, 68681 DUART serial (38400 8N1), a video
console in two widths (53x24 in color, 80x24 in 16 grays) that keeps to the part of the
screen the display shows, a USB keyboard and mouse by way of the RP2354B's messages, exception reporting, a wall clock, machine monitor
with S-record upload, scripts and file commands, two FAT volumes through FatFs R0.15 with
long names and directories (C:, the FAT12 volume in the flash, and D:, the SD card on the
native 4-bit bus, bit-banged), an ELF loader (`run`, `sys_exec`, a DOS-like search path), the
audio stream and the switch to the audio input, and the TRAP #15 system call interface used
by user programs (see `../sdk/`).

This is the firmware of **board revision 2**, which is planned and not built: it boots and
passes its tests in the emulator and has run on no board. The firmware of the board that was
built, rev C3, is on the branch `rev-c3-bringup` (tag `rev-c3`). A revision 2 image must not
be programmed into a rev C3 board.

## Build

```
make -C fw            # build/rom.elf, rom.bin (262144 bytes: what `flash` programs), rom.lst, rom.map
make flash            # (top level, part of `make all`) fw/build/c.img: the C: volume image;
                      # fw/build/flash.img: the 1 MB window, rom.bin + c.img at 256 KB;
                      # fw/build/rom_even.bin (U4, D15..D8) and rom_odd.bin (U5, D7..D0): its
                      # byte lanes, the two 512 KB chip images for the TL866
make run              # (top level) the emulator on flash.img, --rom-save flash.img: C: persists
make -C fw test       # host unit tests (907 checks): printf, queue, srec, the keys, console (both
                      # widths, margins), hexdump, the joystick, the link's messages, the key repeat and
                      # its setting, and the mouse's queue (test/test_link.c), the audio stream, sys_audio_rec and
                      # the recording into a program's buffer,
                      # the SD driver against the emulator's card model, ELF parser
                      # (+ ../sdk/build/hello.elf), the clock's calendar arithmetic, FatFs + fd
                      # table on both drives: D: a FAT32 image, C: a FAT12 image in a simulated
                      # flash array (images made with mkfs.vfat/mcopy; skipped if those are missing)
make -C fw test-ctors # static constructors: build/test/rom_ctors.bin (the BIOS + test/ctors.c and
                      # test/ctors_cxx.cpp) booted in ../emu/build/m68k-emu, 24 checks
make -C fw clean      # removes fw/build, flash.img and any firmware zip in it included
```

The top-level `make check` runs these and the tests that need the whole machine in the
emulator: `tests/console` (the console's two widths, margins, `help`, `info`, the pause),
`tests/edit`, `tests/sdk-ctors`, `tests/sstv`, `tests/audioin`, `tests/memops` (`memcpy` and
`memmove`, which the SDK's start-up object takes from `memops.S` here), `tests/mouse` (the
keyboard and the mouse as the RP2354B delivers them: what `info` finds, `mousetest`, the queue
through a program of the test's own, a damaged byte, the key repeat and `keyrate`'s
setting of it, the Caps Lock light)
`tests/paint` (the paint program driven by the mouse, the keys and the joystick, its
saved files compared with the same pictures drawn on the PC)
and `tests/lander` (the lander game flying itself on each world, its score compared with the
same flights made on the PC; left alone; with the engine held on by a key and by the joystick).

Toolchain: `~/x-tools/m68k-unknown-elf` (override `XTOOLS=/path/to/bin`). The BIOS is
freestanding (`-ffreestanding -nostdlib`, own string/printf), `-m68000 -Os -Wall -Wextra`,
linked with `-lgcc` only. All addresses, register bits, syscall numbers and the dispatcher
come from `../generated/` (`hw.h`, `hw.inc`, `syscalls.h`, `bios_syscalls.h`,
`syscall_dispatch.inc`, `memory.ld`); nothing is duplicated here. `fatfs/` is vendored
FatFs R0.15 (ff.c/ff.h/ffunicode.c/diskio.h unmodified, `ffconf.h` configured, `LICENSE.txt` kept).

`mkrom.py rom.bin` pads the image to `ROM_IMAGE_SIZE` (256 KB) and sets its last word so that
the 16-bit big-endian sum of all 131072 words is zero. The POST sums the image (a long
counter of `ROM_IMAGE_SIZE / 2` words) and expects 0; the C: volume above it is not part of
the sum. `mkrom.py --split flash.img rom_even.bin rom_odd.bin rom.bin c.img` builds the 1 MB
window (rom.bin, 0xFF, the volume image at `FLASH_VOL_OFFSET`) and splits it into the two
`FLASH_CHIP_SIZE` byte-lane images (sizes from `generated/hw.h`).

`tools/mkflashvol.sh IMAGE file...` makes the C: image the way `format C:` lays out the
volume: an 0xFF-filled 768 KB file (erased flash), `mkfs.vfat -F 12 -s 8 -f 2 -r 224 -R 16`
(4 KB clusters, two FATs, 224 root entries, 16 reserved sectors so the data area starts on
an 8 KB erase sector), then `mcopy` of the files, upper-cased. The top-level `make flash`
puts `flashfs/AUTOEXEC.CMD`, `flashfs/README.TXT` and the programs in `FLASHFS_PROGRAMS`
on it, each stripped with `m68k-unknown-elf-strip` into `fw/build/cfiles/NAME.ELF` (15-36 KB
each, `demo` 50 KB, `lander` 59 KB and `paint` 80 KB: the SDK links them with the integer-only printf and without page padding, see
`../sdk/README.md`). When `../polybasic` has been built (`make griffinjr` there;
`POLYBASIC=` names another place) its `BASIC.ELF` goes on too, 162 KB. Together they
take 589 KB of the 768 KB, which leaves 132 KB free once the files are rounded up to whole 4 KB clusters (the editor, `edit`, is one of them, and `keyrate`, which sets
the key repeat). The optional programs in `CARD_PROGRAMS` (`sstv`, `fstest`, and `ls` and `cat`, which
duplicate monitor commands)
are not on C:; `make card` puts them, the user's guide's BASIC listings and `cardfs/README.TXT`
into `build/card/` and `build/griffin-jr-card.zip`, to be copied onto an SD card. A volume
that does not fit fails the build with mcopy's "Disk full".

## Programming the ROM

* **First time, or after a failed update**: TL866 (minipro) with device `SST39SF040`,
  `fw/build/rom_even.bin` into U4 (even bytes, D15..D8) and `rom_odd.bin` into U5 (odd bytes,
  D7..D0). They hold the whole window, so this installs the BIOS and the initial C: volume.
* **Afterwards, in system**: copy `rom.bin` to the SD card (or C:), then in the monitor
  `flashid` shows the chip IDs (`bfbf/b7b7` = two SST39SF040) and `flash D:ROM.BIN` reads the
  image into RAM, checks its size and word sum, asks `y/N`, and hands over to the routine in
  BIOS RAM (`flashram.S`, linked into `.data`, so crt0 copies it there at boot) that erases,
  programs and verifies the thirty-two 8 KB sectors of the image (one `.` per sector on the
  serial port) and jumps through the new image's reset vectors: the new ROM's POST banner
  is the confirmation. Only the first `ROM_IMAGE_SIZE` bytes are rewritten: C: survives a
  BIOS update. `reboot` does that jump on its own (SP and PC from `ROM_BASE`).
  Interrupts are masked during the update and nothing runs from the flash, because the running
  ROM is being replaced under its own feet; **do not press the NMI button** during a flash (the
  vectors point into the ROM being rewritten). On an erase/program timeout or a verify mismatch
  the routine prints which sector failed and stops the CPU: reset and retry `flash` if the
  monitor still boots, otherwise program the chips in the TL866. `flash` stages the image at
  `USER_BASE` (256 KB, 0x8000-0x47FFF, inside the user region below both framebuffer pages),
  so it clobbers user RAM. The same `rom.bin` serves `flash` and, inside `flash.img`, the
  emulator and the TL866.

  Tested in the emulator (again on revision 2, 2026-11-29): `--rom flash.img --sd sd.img --type "flashid\nflash D:ROM.BIN\ny" --rom-save out.img`
  with `ROM.BIN` copied onto the card image: 32 dots and "image verified" on the serial port,
  the new banner, and `out.img` identical to `flash.img` byte for byte (the BIOS image rewritten
  with the same contents, the C: volume untouched).

Run in the emulator:

```
make run                                                        # window + keyboard, C: kept
emu/build/m68k-emu --rom fw/build/flash.img --headless --frames 500 --type "help\n"
```

`--rom fw/build/flash.img` without `--rom-save` starts from the built C: every time;
`--rom fw/build/rom.bin` alone boots with C: unformatted (all 0xFF: `C:?> `, `format C:`).

The serial port is the emulator's stdin/stdout (`--serial-log FILE` keeps a copy;
`--serial-type "text\n"` injects serial input, `--type` types on the keyboard). Only
the POST and the banner reach serial: after that the console is video only, so headless
runs read the screen with `--text-dump FILE` (the 53x24 text, or 80x24 in the 640-wide mode,
decoded from page 0 at exit) and `--screenshot FILE` (the last frame as a picture).

With an SD card image as D: (see "SD card" below for making one):

```
make flash
S=/tmp/sdimg; mkdir -p $S
for p in hello plasma ls cat fstest; do cp sdk/build/$p.elf $S/$(echo $p | tr a-z A-Z).ELF; done
sh fw/test/mkimage.sh $S/sd.img 64 $S/*.ELF fw/test/data/README.TXT     # mkfs.vfat + mcopy
./emu/build/m68k-emu --rom fw/build/flash.img --sd $S/sd.img --headless --frames 1500 \
    --text-dump $S/screen.txt --type "sd\nD:\ndir\nrun hello.elf\nx\n" --type-delay 350 \
    --no-audio --no-stdin
```

`--type-delay 350` leaves the POST (about 225 frames: the 1 MB RAM test) time to finish before typing starts; the
trailing `x` is the key `hello` waits for. Expected log (abridged; the stamps are the host
files' times, which mcopy keeps):

```
C:/> sd
SDHC/SDXC (block addressed), 4-bit bus,
RCA 1234
131072 blocks = 64 MB
CID mid 01 oid EM pnm M68K0 rev 1.0
sn 00006800 mdt 2024/10
CSD v2 400e00325b590000007f7f800a400051
C:/> D:
D:/> dir
CAT.ELF            26416 26-11-29 11:12
FSTEST.ELF         26880 26-11-29 11:12
...
README.TXT            34 26-11-29 11:12
6 entries, 137690 bytes
D:/> run hello.elf
Griffin Jr. says hello from newlib
video 320x240 8bpp stride 320
 page0 0ed400 page1 0da800 cur 0 NTSC
 shown 320x240 at 0,0
...
press a key: got 0x78
D:/>
```

Without the `D:` and `run`, plain `hello` finds `C:/hello.ELF` on the search path. A program
that exits with a nonzero status gets an `[exit N]` line; `run -v` prints the load range and
entry point.

Other things verified the same way: `run ls.elf /` (argv), `run cat.elf README.TXT nope.txt`
(newlib `fopen` -> `sys_open`, `ENOENT` for the missing file), `run fstest.elf exec ls.elf`
(creates and appends to `TEST.TXT` through stdio, reads it back with the raw calls, then
`sys_exec` chains into `ls.elf` with `argv = {"ls.elf", "from", "fstest"}`), `cat README.TXT`,
`sd rd 0`, `run plasma.elf`,
and the error paths (`run nope.elf`, `run README.TXT`, `dir /x`).

## Boot sequence and LED codes

| LEDs | meaning |
|---|---|
| LED0 on | reset reached `_start`; DUART programmed; ROM checksum running |
| LED0 + LED1 on | RAM test running (about 3.5 s for 1 MB) |
| LED1 on | RAM passed; C initialization (vectors, .data/.bss, static constructors, console, interrupts) |
| both off | monitor idle / running normally |
| LED0 / LED1 alternating at ~2 Hz forever | RAM test failed (details on serial) |

`_start` masks interrupts, writes INTEN = 0 and the GPIO idle value (0, with
LED0 on), then programs DUART channel A from registers (`duart_reset_init` in `duart.S`):
IMR = 0; CRA = reset MR pointer, reset RX, reset TX, reset error status; ACR = 0x00 (baud
set 1, in which CSR code 0xC is 38.4k); MR1A = 0x13 (8 bits, no parity); MR2A = 0x07 (1 stop bit); CSRA = 0xCC (38400 RX and
TX); CRA = 0x05 (enable TX + RX). The data sheet requires the RX/TX reset commands before
ACR[7] is changed, and the pointer reset makes the first MRA write hit MR1A even on a warm
restart (`reset` command) where the DUART may not have seen a hardware reset. Only byte
accesses at the odd addresses in `hw.inc` are used.

Nothing in the POST uses RAM: the ROM checksum, the RAM test and the serial output run
from registers only (`post.S`, `duart.S`; `post_putc` polls SRA.TXRDY and writes TBA),
returning through address registers. Do not press the NMI button during the POST: the
vectors live in RAM, which is being tested.

After the POST `post_return` (`crt0.S`) copies the vectors to RAM, copies `.data`, clears
`.bss` and runs the static constructors, then calls `bios_main`. The constructors are the
function pointers the compiler leaves in `.preinit_array` and `.init_array` (C++ objects
with constructors, `__attribute__((constructor))`); `rom.ld` collects them into two tables
in the ROM, entries with a priority first (lowest number first), then the rest in link
order, and `crt0.S` walks them itself (the BIOS has no newlib and so no
`__libc_init_array`). They run once per reset, the monitor's `reset` included, in
supervisor mode with interrupts masked, and before every driver: no console, no serial RX
queue, no filesystem, so a constructor sets up its object and leaves the I/O to code called
from `bios_main`. Nothing runs destructors because the BIOS never exits: `rom.ld` discards
`.fini_array`, and `__cxa_atexit` (where a C++ constructor registers its object's
destructor) is a stub that records nothing. The BIOS has no constructors of its own yet, so
the tables are empty in `rom.bin`. A C++ source goes into `CXXSRCS` in the Makefile and is
built with `$(CXXFLAGS)` (`-fno-exceptions -fno-rtti -fno-threadsafe-statics`; no
`new`/`delete` or other C++ runtime is provided). It includes `bios.h` and the other BIOS
headers as a C source does: each header that declares functions or variables wraps them in
`extern "C"`, the generated `syscalls.h` and `bios_syscalls.h` included, and `tools/gen.py`
refuses a spec in which a syscall, argument, structure or field name is a C++ keyword.

POST serial output, 38400 8N1 (`SERIAL_BAUD`):

```
Griffin Jr. POST
ROM OK                   <- 16-bit word sum of the 256 KB BIOS image is 0 (else "ROM BAD sum xxxx")
RAM ... OK               <- one dot per pass: address-in-address, inverted address, byte lanes
```

A RAM failure prints `RAM FAIL @aaaaaaaa exp xxxxxxxx got yyyyyyyy` and blinks forever.
Pass 1 writes every long's address into it (address-line and aliasing faults), pass 2 the
inverted address (with pass 1 every cell has held both states of every bit), pass 3 writes
0x55 to even (D15..D8) and 0xAA to odd (D7..D0) bytes with byte moves and verifies as longs.
The 68000 drives a byte on both halves of the data bus, so a stuck WEU/WEL lets the first
write of a pair clobber the other byte and the second repair it: the lower half of RAM
writes even then odd (catches WEU stuck), the upper half odd then even (catches WEL stuck);
either shows up as `exp 55AA55AA got ...`. The three sweeps take about 50 M clocks, 3.5 s at
14.318 MHz; the prompt is there 225 frames (3.7 s) after reset in the emulator.

After the POST the banner is two lines: the board name, and the RAM a program can have
(`842K RAM available`, the USER region). A ROM image whose word sum is not zero adds a third,
`ROM BAD: type info`. The identifying data is in the monitor's `info`, a list of labels and
values that fits the narrow console:

```
C:/> info
Griffin Jr. BIOS rev2-dev-41-gd8c4886
ROM       256K, checksum ok
RAM       1024K, 842K for programs
Drive C:  768K, 192K free
Drive D:  no card read yet
Screen    320 color, 53x24
Margins   0 0 0 0
Clock     not set
Serial A  38400 8N1
Keyboard  USB
Mouse     with a wheel
```

`info hw` prints the registers and counters instead: the ID register (0x6805 on revision 2),
the stored checksum word, the user RAM range and the `go` default, the page addresses, the
tick count, INTSTAT and the INTEN and GPIO shadows, DUART SRA and the receive overruns, the
RP2354B's version (or `no answer`), the link's counters (messages taken, messages dropped,
damaged bytes; see "Keyboard"), the mouse's (reports and overruns; see "Mouse"), and the
erase/program cycles of C: since reset.
The `Keyboard` line of `info` is `USB`, `none`, or `no answer from the RP2354B` (which only a
reader of the frame buffer will ever see, since nothing can be typed then); the `Mouse` line
is `none`, `no wheel` or `with a wheel`. The version on the first line is
`git describe` at build time (`FW_VERSION`). At the first prompt after reset the monitor runs
`C:/AUTOEXEC.CMD` (see "Scripts") unless an ESC is waiting in the keyboard queue: hold or
press ESC during the POST to skip it. A USB keyboard may not have been found yet when the
POST ends, so the monitor waits for one first (`link_wait_keyboard`, see "Keyboard").

## Memory use

| range | use |
|---|---|
| 0x000000-0x0003FF | vector table, copied from ROM after the RAM test (programs may hook vectors) |
| 0x000400-0x00683C | BIOS `.data` + `.bss`: the flash RAM routine (0.9 KB, `.data`), the 8 KB C: erase-sector cache, two FATFS objects (C: and D:, with their 512-byte windows), file table, input rings 512+256+128+64 B, the mouse's queue (64 entries, 768 B), the console's copy of its text (80 x 24, 1920 B), the line editor's history (32 lines, 4 KB), exception record, the script stack, two 512 B block buffers, three 512 B audio buffers |
| 0x00683C-0x008000 | supervisor stack (5.9 KB), grows down from `SYS_STACK_TOP` (0x8000) |
| 0x008000-0x0DA7FF | user program (842 KB); USP starts at 0x0DA7FC |
| 0x0DA800-0x0ED3FF | framebuffer page 1 (user programs may use it as RAM if they do not double buffer) |
| 0x0ED400-0x0FFFFF | framebuffer page 0 = the console |

ROM use: about 78 KB of 256 KB (`make` prints the sizes: text 76.8 KB, data 0.9 KB, bss
24.1 KB; `mkrom` prints the bytes used), of which FatFs with the long-name and code-page
437 tables is roughly 16 KB. BIOS `.data`+`.bss` is 0x643C bytes in SYSDATA (31 KB,
0x400-0x7FFF; it ends at 0x683C; the 8 KB erase-sector cache, the history, the console's
text, the three 512-byte audio buffers, the two FATFS objects, the flash routine, the script
stack, 8 `FIL` and 4 `DIR` slots and the monitor's block buffers are the largest items),
leaving 5.9 KB of supervisor stack. That is under half of what rev C3 had: the next large static
buffer wants a look at the stack first.

## Vectors and the overlay

The first 1 KB of ROM is the 256-entry vector table. Vector 0 = `SYS_STACK_TOP`, vector 1 =
`_start` in ROM (0xE0xxxx), so the very first instruction fetch clears the ROM overlay at
address 0. Autovectors 25-28 (VBLANK, the link, DUART, HSYNC) and TRAP #15 (47) point at their
handlers; every other vector points at a 10-byte stub that pushes its number and jumps to
`exception_common`. The table is copied to RAM at 0 once RAM has passed; `go` programs can
install their own handlers by writing RAM vectors (they run in supervisor mode).

## Interrupts

| level | source | handler |
|---|---|---|
| 1 | VBLANK | `ticks++`, the wall clock (`clock_tick`, see "Clock"), the paddles, the repeat of a held key (`keys_service`, see "Keyboard"), the request for the RP2354B's status until it answers and the mode and lights again after it restarts (`link_service`), user hook (`sys_set_irq_handler(1, fn)`) |
| 2 | a byte from the RP2354B (`irq_link`) | the parity check (the glue leaves it to the BIOS: LINKDATA bit 8 is the parity bit; a bad byte is dropped with the message it was in and counted with the framing errors); a good byte goes to `link_byte`, which collects a message: a KEY to `key_usage` (USB usage number to key code, then ASCII / escape sequences and the raw event queue), a MOUSE to `mouse_report` (the mouse's queue), a STATUS to the flags `info` shows; user hook |
| 3 | DUART IRQ pin (RXRDYA unmasked) | drains the RX FIFO into a 512-byte ring (overruns counted, `info hw` shows them), user hook |
| 4 | HSYNC (15.7 kHz) | `irq_hsync.S`: the audio stream (see Audio); enabled while a buffer is playing or queued or an audio callback or level-4 hook is installed |
| 7 | NMI button | prints the registers and enters the monitor | With paddles being measured, IMR.IPC is also set and the level-3 handler feeds `joy_ipc`; the VBLANK handler calls `joy_vblank` every frame (a few register writes while paddles are on, nothing otherwise).

One exception to "interrupts stay enabled": each erase-sector write to C: (see "Drive C:")
runs with all interrupts masked for about 130 ms in the emulator (100 ms by the data sheet's
figures). The routine counts the `INTSTAT.VBLANK`
flags it sees and clears them, and `ticks` and the clock are advanced by that count
afterwards; serial receive bytes beyond the DUART's 3-byte FIFO are lost meanwhile,
audio repeats its last sample and a recording loses the lines.

## Audio

The audio pin is a pulse whose width the `IO_AUDIO` register (offset 10) sets: high for
(value + 1) fast clocks in each of four periods a video line, the register serving as its
own counter (spec `audio`, and the AUDIO register's description). The byte is an unsigned
sample, 0x80 for silence, and a value plays until it is replaced. The BIOS streams samples,
one per video line (15,700 a second), from buffers the program fills; it does no
per-sample work outside the interrupt, and there is nothing to encode.

* The BIOS owns `AUDIO_NBUF` = 3 buffers of `AUDIO_BUF_MAX` = 512 bytes (`audio.c`).
  `audio_start(bufsize)` (TRAP #15 number 30) opens the stream and returns the first buffer;
  `audio_next(filled, block)` (31) hands a filled buffer in and returns the next free one,
  blocking if asked until the handler has finished the one it is playing (which paces the
  program to the line rate; `block == 0` returns NULL instead and the handed buffer stays
  queued); `audio_last(filled, block)` (32) hands in the final buffer and, if asked, waits
  for the end. Buffers play in hand-in order through a 4-slot FIFO of indices; the producer
  writes `tail`, the handler writes `head`, and `INTEN.HSYNC` is on while a buffer is
  playing or queued.
* Three level-4 handlers in `irq_hsync.S` (playing, recording, and the slow one);
  `audio_update_mode()` points autovector 28 (RAM
  copy at 0x70) at one of them, so the common case has no mode test. The fast handler writes
  the next byte of the playing buffer to `IO_AUDIO`: 242 clocks of the 912 in a line (27 % of
  the CPU while sound plays; hand count in the source, `abench` measures 240.4). At the end
  of a buffer it releases it and takes the next queued one, or, with nothing queued, switches
  `INTEN.HSYNC` off through `inten_shadow`; an underrun holds the last sample, the end of
  the stream (`audio_last`) writes the idle level 0x80 and closes it. The slow handler runs
  while `set_audio_cb` or a level-4 hook is installed: the callback, if any, owns `IO_AUDIO`
  and replaces the stream; otherwise `audio_isr_service()` (the C twin of the two fast paths)
  runs, then the hook.
* **The write's place in the handler is deliberate.** A write to AUDIO that arrives while
  the register counts out a pulse is held by CPLD1 for up to 128 clocks. The first count of a
  line runs for 128 clocks from the leading edge of HSYNC, and the fast handler's move to
  AUDIO begins 128 clocks after the interrupt is taken, so it lands in the 100 clocks before
  the next count. In the emulator the write came 128 to 140 clocks after the edge on all but
  13 of 40,960 lines. Keep the path to the write this long, or move the counts with it
  (`audio.pwm_first_slot` in the spec); the comment in `irq_hsync.S` has the count.
* `audio_rec(on)` (number 46, `sys_audio_rec`) turns the AUDIO register to recording for the
  audio input and back, by AUDCTL.REC; the BIOS remembers the bit, since AUDCTL is
  write-only. It refuses while a stream is open, and `audio_stop` (a stream's start, the
  program's end) turns recording off. With this call alone the program reads the register
  itself, from an audio callback. Turning recording off writes the idle level, because the
  register is left holding a count.
* `audio_rec_start(buf, size, loop)` (number 47, `sys_audio_rec_start`) has the BIOS take
  the samples: it turns recording on and points vector 28 at `irq_hsync_rec`, which once a
  line reads `IO_AUDIO`, subtracts its last reading, looks the count up in
  `audio_in_sample[]` (`../generated/audio_in.inc`, assembled beside the handler so that it
  is indexed from the program counter) and stores the byte in the program's buffer: 314
  clocks of the 912 in a line (34 %; 315 measured). The buffer either fills and the
  recording stops, or it is a ring and goes round. `audio_rec_count` (number 48) is how many
  samples have been stored. The read of `IO_AUDIO` sits 144 clocks after the interrupt is
  taken, past the end of the count, and has to come before the next line's conversion
  begins: **while a recording runs nothing may keep interrupts masked for most of a line**
  (a flash write does, for 0.13 s). For the same reason
  `audio_rec_count` multiplies outside its masked part, and `audio_rec_start` first lets
  the handler run two lines into a scratch ring: the first reading has none before it and
  can fall inside a conversion. `../sdk/audioin.c` wraps the two calls and
  `../sdk/examples/record.c` is the program that uses them.
* `audio_in_probe` takes 32 samples that way for the last line of `info hw` (`Audio in`):
  their lowest and highest, `128` alone with nothing at the jack. The audio output drops
  to its low level for those two milliseconds, which a speaker gives as a tick.
* The monitor's `beep` writes 0xFF and 0x00 alternately at 1 kHz for 200 ms (a square wave
  at full level), then the idle level.
  `audio_init` (boot) and `sys_exit` leave the register at the idle level; `sys_exit` also
  drops queued buffers.

## Serial port

Channel A of the MC68681 DUART at `DUART_BASE`, 38400 8N1, byte registers at odd
addresses (`generated/hw.h`: `DUART_SRA`, `DUART_TBA`, ...). Transmit is polled:
`serial_putc` waits for `SRA.TXRDY` (transmit holding register empty) and writes `TBA`;
nothing masks interrupts, so audio callbacks and the keyboard are unaffected by printing.
Receive is interrupt driven: `IMR = RXRDYA` (set in `serial_init`), the DUART's IRQ pin is
gated by `INTEN.DUART` to level 3, and `irq_duart` reads the DUART `ISR`, then pops `RBA`
while `SRA.RXRDY`, counting `SRA.OE` as an overrun (and issuing the "reset error status"
command 0x40 to clear it). The interrupt is level sensitive, so draining the 3-byte FIFO
is what releases it. `INTSTAT.DUARTIRQ` shows the live pin. Channel B is not used by the BIOS.

The BIOS uses channel A only for the POST report and the banner (`console_serial` in
`main.c`). After the banner the port is released (spec `serial.console`): `putchar_both`
writes video only, `input_pollchar` reads the keyboard only, and nothing in the BIOS
touches the port again except the monitor's `srec` command while it runs and the `flash`
command's RAM routine, which prints its progress dots and result on serial because the ROM
holding the console code is being rewritten. The RX interrupt
keeps filling the 512-byte ring, which `sys_serial_getc` and reads of `/dev/ttya` drain.
A program claims the port by `sys_open`ing `/dev/ttya` (no card needed; `fs.c` gives it a
descriptor slot): `read` blocks for one byte and returns what else is queued, `write`
sends raw bytes, `lseek` is `E_INVAL`. An operating system personality that wants a
serial terminal (CP/M-68K style) opens that and keeps the BIOS console on the screen.

INTEN, GPIO and AUDCTL are write-only in CPLD2 (they read as 0); the BIOS keeps
`inten_shadow` and `gpio_shadow` and every write goes through `irq_update_inten` /
`gpio_write/set/clear`. The GPIO shadow also carries the video mode's two bits (MONO,
HIRES), which `video_set_mode` changes. SDIO reads back the six card lines, so the SD driver
needs no shadow, and AUDIO reads back since revision 2.

## SD card

The card sits on the native SD bus (not SPI), bit-banged through SDIO. The
six lines DAT3 (bit 0), CLK (1), CMD (2), DAT0 (3), DAT1 (4), DAT2 (5) are open-drain outputs
of CPLD2 with 10 k pull-ups to 3.3 V: writing 0 drives a line low, 1 releases it, and a read
returns the level of every line (host AND card), so the driver keeps no shadow. One clock is
three register accesses: the drive word with CLK low (the card changes CMD/DAT after the
falling edge), a read, the same word with CLK high (the card samples on the rising edge).

`sd4.S` holds the bit-banging: `sd4_cmd` (48-bit frame with CRC7, wait up to 128 clocks for
the response start bit, read 48 or 136 bits), `sd4_clocks`, `sd4_read512` (1024 nibbles on
DAT3..0 through two 64-byte lookup tables: 86.5 clocks per byte, 3.1 ms per block),
`sd4_write512` (112 clocks per byte) and `sd_crc16x4` (the
four per-line CRC16s of a block, 83,000 clocks, 5.8 ms). `sd.c` does the framing, the state machine and the
waits. `sd_slow` (set during identification) inserts a delay around every edge in the command
paths to stay under the 400 kHz the spec requires until the card has an RCA; data phases run
at full speed. Interrupts stay enabled throughout: the card tolerates clock pauses.

`sd_init`: 80 idle clocks, CMD0 (no response), CMD8 0x1AA (R7; v1 cards do not answer),
CMD55 + ACMD41 with the voltage window and HCS for v2 until OCR bit 31 is set (~1 s limit;
a card that never answers CMD55 is "no card"), CCS from the OCR (SDHC = block addressing),
CMD2 (CID, R2), CMD3 (R6: RCA), then full speed, CMD9 (CSD, capacity for both CSD versions),
CMD7 (select), CMD55 + ACMD6 2 (4-bit bus), CMD16 512 for byte-addressed cards. Every
command carries a correct CRC7 and every R1/R2/R6/R7 CRC7 is checked (`SD_ERR_CRC`). Reads:
CMD17, wait for the DAT0 start bit (up to ~200 ms), 1024 nibbles, CRCs ignored. Writes:
CMD24, the four CRC16s, start bit, data, CRCs, end bit, then the CRC status token on DAT0
(010 accepted, 101 rejected = `SD_ERR_TOKEN`) and the busy wait (up to ~400 ms). Card status
error bits (OUT_OF_RANGE, ADDRESS_ERROR, ILLEGAL_COMMAND, COM_CRC_ERROR ...) map to
`SD_ERR_RANGE/CMD/CRC`. Errors are `SD_ERR_*` (`sd_strerror`), mapped to `E_IO`/`E_NODEV`/
`E_INVAL` at the syscall boundary. The `sd` monitor command re-initializes the card (dropping
D:'s mount and its open files and directories) and prints type, bus width, RCA, capacity,
CID and CSD; `sd rd <lba>` hex-dumps a block. Multi-block commands are not used.

The socket has no card-detect line, so the card is treated as fixed media: removing it
while powered is unsupported (open files lose their data, the FAT may be left
inconsistent). `sd` still re-initializes the card on request.

Measured in the emulator (300 reads and 60 writes through the syscalls): 4.3 ms per
block read (120 KB/s), 11.1 ms per block write (the emulated card is busy for only 16 clocks;
real cards add their programming
time). `sdplay` streaming 8-bit samples at the line rate from the card spends 80 % of its
time waiting for a free buffer.

## Filesystem

Spec rev 9 (`filesystem` in `spec/board.json`): two volumes with DOS drive letters. C: is
the 768 KB FAT12 volume in the flash (FatFs physical drive 0, `flashdisk.c`, see "Drive
C:"), D: the SD card (drive 1, `sd.c`); `diskio.c` routes between them. FatFs R0.15
(`fatfs/`, `ffconf.h`): read/write, `FF_USE_LFN 1` with `FF_MAX_LFN 63` (static name
buffer; `ffunicode.c`, code page 437), `FF_FS_RPATH 2` (current directory, `f_chdir`,
`f_chdrive`, `f_getcwd`), `FF_VOLUMES 2` with `FF_STR_VOLUME_ID 1` and `FF_VOLUME_STRS
"C","D"`, `FF_USE_CHMOD 1` (for `f_utime`), `FF_USE_MKFS 1` (`format C:`), `FF_FS_NORTC 0`
with `get_fattime()` from the clock, `FF_FS_TINY 1` (all partial-sector traffic goes through
each volume's 512-byte window). The monitor's wildcards are its own case-insensitive glob,
not `f_findfirst`.

Paths are `[X:][/]dir/.../name`: without a drive letter they refer to the current drive,
without a leading slash to that drive's current directory, and `X:` alone names that
drive's current directory. Each volume keeps its own current directory and there is a
current drive, C: after reset. Names are long names of up to 63 characters (case kept,
matched case-insensitively), 8.3 aliases included; a longer or malformed name is
`E_NAMETOOLONG` ("bad name (max 63 chars)"). `/dev/ttya` is unchanged (see "Serial port").

`fs.c` registers both volumes in `fs_init`; each is mounted lazily on first use. It keeps a
table of 8 files (fd 3..10) and 4 directory handles (0..3) shared by both drives, maps
`FRESULT` to the ABI's `E_*` codes and implements `O_CREAT` (open-always), `O_CREAT|O_TRUNC`
(create-always), `O_TRUNC` alone (`f_truncate`) and `O_APPEND` (seek to the end before every
write). Besides open/close/read/write/lseek/size and opendir/readdir/closedir it has
`fs_stat`, `fs_unlink` (file or empty directory; `E_ACCES` for read-only, `E_EXIST` for a
non-empty directory), `fs_rename` (also moves within a volume), `fs_mkdir`, `fs_chdir` (a
bare `X:` switches the current drive), `fs_getcwd` (`X:/dir`), `fs_copy` (keeps the
source's stamp with `f_utime`; a failed copy deletes the partial destination), `fs_mkfs`
(C: only), `fs_sync` (writes back the C: cache) and `fs_close_all` (a program ended: closes
every slot and flushes the cache; `user_cleanup` calls it). `readdir`'s `struct dirent`
carries the long name in `name[64]`, `size`, `attr` and `mtime` (seconds since 1970 from
the FAT stamp, 0 if none). A disk error on D: or `sd` calls `fs_invalidate`, which forgets
the card state and drops only D:'s open files and directories; the next call re-initializes
and remounts. C: and `/dev/ttya` descriptors are not affected.

System calls 33-39 (spec rev 9) expose the rest: `unlink`, `rename`, `mkdir`, `chdir`,
`getcwd(len, buf)`, `time` and `set_time` (see `generated/syscalls.h`). `exec` takes an
explicit path (no search path; relative paths use the current directory).

## Drive C: (flash volume)

FAT12, 512-byte sectors, 1536 of them, 4 KB clusters, two FATs, 224 root entries, the data
area aligned to the 8 KB erase sector (`format C:` and `tools/mkflashvol.sh` make the same
layout), at `ROM_BASE + FLASH_VOL_OFFSET` (0xE40000). `flashdisk.c` reads sectors straight
from the ROM window. Writes go through one 8 KB erase-sector cache: a write loads the
enclosing erase sector into RAM and patches the 512-byte sector there (a sector that
compares equal does not dirty the cache); reads of a sector in the dirty cache come from
it. The cache is flushed when a write lands in another erase sector, on `CTRL_SYNC`
(`f_sync`, `f_close`), before every monitor prompt and before a program starts. FatFs
writes a file's data in order (16 sectors per erase sector, one cycle) and rewrites FAT and
directory sectors with mostly identical contents, so the cache coalesces well: copying
a 200 KB file from D: to the C: that `make flash` builds took 29 cycles and 6.1 s in the
emulator. `flashdisk_programs` counts the cycles (`info hw` shows it).

A flush is `flash_write_sector` (`flash.c`): op 2 of `flashram.S`, which runs from BIOS RAM
with interrupts masked, erases the 8 KB sector, programs its 4096 words (0xFFFF words
skipped) and verifies them; about 100 ms by the data sheet (erase up to 25 ms, each word
program up to 20 us), 130 ms in the emulator, which is the routine's own polling loop. While it polls it counts and clears the `INTSTAT.VBLANK` flags (`op->vblanks`);
`flash.c` adds them to `ticks` and the clock afterwards. Serial RX bytes beyond the DUART's
3-byte FIFO are lost during a flush and audio repeats its last sample. The volume lives in
its own erase sectors above `ROM_IMAGE_SIZE`, so `flash` never touches it; the emulator's
`--rom-save` keeps it across runs.

## Clock

`clock.c`: seconds since 1970-01-01 00:00 local time (no zone), 0 until set (`date`,
`sys_set_time`; there is no battery, so typically from `AUTOEXEC.CMD`). The VBLANK ISR
calls `clock_tick`, which adds the exact frame length in CPU clocks (912 x 262 = 238,944)
to an accumulator and counts a second each time it passes
`CPU_CLOCK_HZ` (14,318,182), so the clock does not drift with the 59.92 Hz frame rate. Calendar
conversion is H. Hinnant's days-from-civil / civil-from-days (1970-2106), plus FAT stamp
conversion both ways and parse/format of `YYYY-MM-DD HH:MM[:SS]`. `get_fattime()` stamps
files FatFs writes; with the clock unset they get 2026-01-01 00:00. Host-tested
(`test_clock` in `test/test_main.c`).

## Joystick and paddles

`joy.c`. The Atari port J12 hangs off the DUART's I/O pins: the five switches pull IP0..IP4
low (up, down, left, right, fire) against the 10 k pull-ups, so `joy_read` (`sys_joystick`)
is one register read, inverted and masked. The paddles are timed: each pot charges a 15 nF
capacitor, a 74HC14 gate pulls the up (A) or down (B) line low through a diode when it passes
the threshold, and a dual transistor on OP0 shorts both capacitors (OP0 high, the reset state
= shorted). `joy_paddles_set(1)` (the first `sys_paddles` call) runs the counter/timer in
counter mode from X1/16 (230.4 kHz; the data sheet says the count should not be read in timer
mode, and the first board read every paddle as 0 that way), enables change-of-state interrupts on IP0/IP1 (ACR 0x33,
IMR.IPC) and lets `irq_vblank` drive a measurement every frame: short the capacitors; the lines of the paddles that had
charged rise, the DUART reports the rise through the change interrupt once its 38.4 kHz
sampler has seen it, and that handler releases the capacitors and notes the count (if nothing
rose during a frame the next VBLANK releases directly). So the release follows the DUART's
own view of the discharge and the fall is always a change it can detect. When a line falls the level-3 handler
reads IPCR (which clears ISR.IPC) and the count; `joy_ipc` stores start - now for that paddle.
At the next VBLANK the results become the `struct paddles` a program reads: 0..1023 with 1023
= 12 ms (2764 counts), a valid bit per line that fell, the frame's tick. Off again at program
exit (`user_cleanup`), which also puts ACR and IMR back to the serial defaults; a program that
uses the counter/timer itself (guide 2.11) must leave the paddles alone. Cost (*measured* in the emulator on rev C3): about 430 clocks a frame with no paddle (0.2 %), about
3,500 with two paddles (1.5 % of a revision 2 frame: the rise and the two falls each cost a level-3 interrupt and
its DUART accesses); the DUART samples its inputs at 38.4 kHz (26..52 us to notice a fall) and the interrupt
latency behind the level-4 line handler adds up to ~20 us, so the resolution is about 8 bits.
Verified in the emulator (`--joy`, `--paddle`): `joytest` shows the held switches and the
paddle values within 0.5 % of the settings.

## ELF loader

`elf.c` parses ELF32 big-endian `ET_EXEC` for `EM_68K` with 32-byte program headers;
`exec.c` reads the headers (`exec_prepare`: every `PT_LOAD` must fit in
`[USER_BASE, USER_END)`, else `E_NOMEM`; a bad header is `E_NOEXEC`; the entry point must
lie in a loaded segment), then copies the file parts into place and zeroes `memsz - filesz`
(`exec_load`). Nothing is written to RAM until all headers have passed, so `sys_exec` can
report a bad file to the caller; an I/O error during the copy ends in the monitor.

Launch convention (`user_launch`, shared with `sdk/crt0.S`): the argument strings and the
NULL-terminated `argv` array are placed just below `USER_STACK_TOP`, then the user stack is
set up as for a call `_start(argc, argv)`: `USP -> {return address = user_exit_stub, argc,
argv}`. `argv[0]` is the path given to `run`/`sys_exec` (for a command found on the search
path, the path it was found under, e.g. `C:/hello.ELF`), the remaining words of the argument
string are split on blanks, double quotes grouping a word (at most 32 words with `argv[0]`,
511 bytes). `go` uses the same path with `argc = 0`
and `argv[0] == NULL`. The return address makes a bare `rts` from the entry point a
`sys_exit(0)`. `run` sets the `go` default to the new entry point, but a newlib program
re-run with `go` finds its `.data` (stdio state) as the first run left it, so use `run`
again rather than `go` to restart a loaded program.

## Console

Page 0, in one of two widths (`console.c`). In the 320-wide mode: 53 columns x 24 rows of
6x10 cells (the public-domain X11 misc-fixed `6x10`, vendored as `font6x10.h` by `mkfont.py`),
white on deep blue. In the 640-wide mode: 80 x 24 cells of 8x10 (Schumacher Clean Bold from
the same collection, `font8x10.h`), in grays, luminance 15 on 1. The monitor's `mode`
command and `sys_video_mode` choose; `video_set_mode` writes the two GPIO bits and
`con_set_hires` lays the console out again. The console keeps to the part of the page the
display shows (`margin`, `sys_set_video_safe`): it takes as many whole cells as fit in the
rectangle, centered, and fills the rest of the page with its background, so with a margin
there are fewer than 53 or 80 columns. It keeps a copy of its text, 80 columns wide, and
repaints the page from it when the width or the margins change. Handles `\n` (CR+LF), `\r`,
`\b` (non-destructive), `\t`
(8 columns); scrolls at the bottom (a scroll is a 74 KB move, about 34 ms). Everything printed
on the console during the POST and the banner is also sent to the serial port with `\n`
-> `\r\n`; after the banner the console is video only (see "Serial"). Input is the
keyboard (ASCII); `sys_key_event` reads raw key events (see "Keyboard"). `sys_con_info` gives a program the
columns and rows in force and `sys_con_layout` where the cells are. When a program ends the
BIOS puts back the mode the `mode` command last set (`video_mode_shell`).

Page 1 keeps whatever a program left on it, and `video_page1_mode` says which mode that
picture was made for (`sys_video_page_mode`): the system calls `bios_video_set_page(1)` and
`bios_video_mode` (while page 1 is on show) store the mode in use there. The BIOS's own
changes go through `video_show_page` and `video_set_mode`, which do not: the return to page
0 and the monitor's mode in `user_cleanup` (a program's end, and a fault, which comes the
same way), and the monitor's `page` and `mode` commands. `tests/sstv` checks this with a
program of its own, through an exit and a fault.

## Keyboard

The keyboard is a USB one on the RP2354B, which is its host and sends the 68000 messages
through CPLD2's receiver (spec `link`; `../generated/link.h`; the programmer's guide, 2.9,
has the wire and the messages in full). Three files:

* **`link.c`** takes the bytes `irq_link` reads from LINKDATA and collects messages. The
  first byte of a message has bit 7 set, so a byte that is lost or damaged
  (`link_rx_error`) costs one message; a first byte of an unknown kind is skipped with its
  tail. KEY goes to `key_usage`, MOUSE to `mouse_report`, STATUS to the flags behind
  `link_keyboard`, `mouse_present` and `link_version`. The other way is a write to LINKDATA
  that the RP2354B hears on the bus (`link_send`, in `irq.c`): the keyboard's lights
  (`link_leds`) and "send your STATUS". Nothing acknowledges a write, so `link_service`
  (VBLANK) asks for the STATUS once a second until one has come, and when a STATUS says the
  RP2354B has restarted it writes GPIO again from its shadow (the RP2354B takes the video
  mode from that register's writes) and sends the lights again. Counters for `info hw`:
  `link_messages`, `link_dropped`, `link_errors`.
* **`keys.c`** turns a key's USB usage number into the machine's key code, which is the
  number PS/2 scan code set 2 had for the key, with `KEY_EXTENDED` where an E0 went before
  it: the codes `sys_key_event` has always returned. From the code it makes the raw event
  and the character: US layout, either Shift, Caps Lock, either Ctrl. Arrows -> `ESC [
  A/B/C/D`, Home/End -> `ESC [ H/F`, Ins/Del/PgUp/PgDn -> `ESC [ 2~/3~/5~/6~`, F1-F4 ->
  `ESC O P..S`, F5-F12 -> `ESC [ 15~ 17~ 18~ 19~ 20~ 21~ 23~ 24~`. It also makes the repeat
  (`keys_service`, VBLANK, with the link's interrupt masked by `irq_block_link` while it
  pushes): the key pressed last, while it is down, again after `rep_delay` frames and then
  every `rep_every`. The two are `KEY_REPEAT_DELAY` (30) and `KEY_REPEAT_EVERY` (3), the
  spec's, from `keys_init` at a reset until `sys_key_repeat` (call 52, `keys_repeat`) sets
  others: 1 to `KEY_REPEAT_MAX` (255) frames each, a delay of 0 for no repeat, a negative
  value to leave one alone, the old setting returned as delay * 256 + every. Nothing puts
  them back when a program ends (`user_cleanup` leaves them), which is how the program
  `keyrate` on C: sets the repeat for the monitor and everything after it; a line of
  `AUTOEXEC.CMD` such as `keyrate 250 30` keeps a setting across resets. A key repeating
  when the call is made takes the new interval after its next repeat and stops if the
  repeat was turned off. Modifiers and the lock keys do not repeat. Caps Lock is kept here, so its light is sent
  from here; Num Lock is always lit, since the keypad always types digits. When the
  keyboard goes away, or the RP2354B says it restarted, every key is let go
  (`keys_release_all`).
* **`input.c`** holds the two queues `keys.c` fills: characters (256 bytes) and raw events.

`link_wait_keyboard` runs before the first prompt, so that ESC held during the POST skips
`AUTOEXEC.CMD` even on a keyboard that is found late: it waits until a keyboard has been
reported, at most 90 frames if the RP2354B has answered and 15 if it has said nothing, and
then three frames for the keys held on it. In the emulator the keyboard is found during the
POST and the wait is those three frames (the prompt is at frame 228; 314 with `--keyboard
none`, 239 with `--rp off`). The BIOS's request for the STATUS is answered with a KEY
message for every key that is down, which is how a key held through the reset button
arrives.

A board whose RP2354B has no firmware boots, shows its picture on composite video and
cannot be typed at. **Not verified: any of this on hardware.** No board exists, and of the
RP2354B's firmware only a bench test of HDMI and USB does (`../rp2350/`); the BIOS has met
the emulator's model of it (`../emu/rp.c`) and the host checks of `test/test_link.c`.

## Mouse

`mouse.c` is the queue of the mouse's reports and nothing else; the mouse is a USB one on
the RP2354B, like the keyboard, and each MOUSE message is one report: counts moved (right
and down positive), the wheel (toward the user positive), the three buttons as they now are.

* **The queue** is `MOUSE_QUEUE` (64) entries of 12 bytes: counts, wheel, the buttons after
  the report, those it pressed and released, flags and the tick. A report that finds it
  full is added into the newest entry, marked `MOUSE_OVERRUN`. `mouse_take` empties it for
  `sys_mouse` (all of it, summed) and `sys_mouse_next` (the oldest), an entry at a time with
  interrupts masked for one copy. `user_launch` empties it (`mouse_flush`) as a program
  starts. Nothing in the BIOS reads it: the monitor and the editor do not use the mouse.
* **Present or not** comes from the STATUS message (`mouse_attach`), with whether it has a
  wheel. A mouse that goes away with a button down first gets a report that lets the button
  go. With no mouse the two calls return `E_NODEV`.
* **Counters** (`info hw`): reports received, and reports added into a full queue.

Verified in the emulator (`tests/mouse`, 56 checks) and by host checks
(`fw/test/test_link.c`): a mouse with a wheel, one without and none; no keyboard, and an
RP2354B that says nothing; `mousetest`; each report in order with the button changes in
their places; the sum; an empty queue at a program's start; 70 reports into 64 entries with
the movement whole; a damaged byte, which costs one message; keys typed while the mouse
reports; the key repeat, at the reset setting and as `keyrate` set it (24 presses from a
key held for a second at `keyrate 250 30`, one at `keyrate off`), and the Caps Lock light.
A moving mouse took 1.5 % of the processor
at 50 reports a second (a counting loop, 52,006 passes in two seconds against 52,773).
**Not verified: a real mouse**, for the same reason as the keyboard; and the sign of the
wheel is whatever the RP2354B's firmware, not yet written, makes of the mouse's own.

## Exceptions

Any unexpected exception prints the vector number and name, PC, SR, D0-D7, A0-A7, SSP and
USP, and for bus/address errors the fault address, read/write and function code, then
restarts the monitor on a fresh stack. `regs` prints the record again. A crashing user
program therefore drops you back in the monitor with its registers on the screen.

## Monitor

All numbers are hex (`0x` optional). Built-in commands are matched without regard to case
(`HELP`, `Dir`), like file and program names. The line editor (`lineedit.c`) takes lines up to 127
characters: Left/Right, Home/End (also ^A/^E) move the cursor, Backspace and Delete (^D) edit
anywhere in the line, ^K kills to the end, ^U/^C the whole line, ^W the word before the cursor,
and a line may wrap over several screen rows. Up/Down browse the last 32 typed lines (a line
equal to the previous one is not stored twice; script lines are not recorded); `history`
lists them. Tab completes the word under the cursor: the first word against the built-in
commands and the `NAME.ELF`/`NAME.CMD` files on the search path (a name an earlier directory
also has is shown once), later words against the files in the directory the word names. One
Tab inserts the only match (a directory with a trailing `/`, a file with a trailing blank) or
the longest common prefix; when nothing more can be added, Tab lists the matches and redraws the
line. Arguments are split on blanks, and double quotes group a word (`copy "A long name.txt"
C:`); completion quotes a name that needs it. When a program is launched (`run` or the search
path), its unquoted arguments containing `*` or `?` are expanded against the directory they
name, each match becoming one word (quoted if it has a blank; a pattern with no match stays as
typed), up to 32 words in 511 bytes (`args.c`); the built-in commands handle their own
patterns. The prompt is the current drive and directory (`C:/> `, `D:/GAMES> `), or
`X:?> ` when the current drive cannot be mounted (no card, unformatted C:). Before every
prompt the monitor writes back the C: cache.

The commands live in one table in `monitor.c` (`commands[]`) that drives dispatch, `help` and
Tab completion, so a command cannot be in one and missing from another. `help` prints them in
six groups, `help GROUP` lists a group with a line for each command, and `help NAME` says
more; every line fits 50 columns.

| command | action |
|---|---|
| **Files** | |
| `dir [path\|pattern]` (`ls`) | list a directory, or the entries matching `*`/`?` in the last component (`dir D:*.BMP`): long name (a name over 16 characters gets its own line), size or `<DIR>`, stamp `yy-mm-dd hh:mm`, then entries and bytes; ESC stops |
| `cd [path]` | no argument: print the current drive and directory; else change a directory (`cd D:/GAMES` sets D:'s without switching drives, `cd D:` switches) |
| `C:` / `D:` | make that drive current |
| `copy src dst` (`cp`) | copy files; `src` may hold `*`/`?` in its last component (then `dst` must be a directory or a drive); `dst` is a file, a directory or a drive (`copy D:*.ELF C:`). Stamps are kept; a failed copy (full volume) leaves no partial file; ESC stops between files |
| `del file` (`rm`) | delete files (wildcards ok; not directories) |
| `ren old new` (`mv`) | rename, or move to another directory on the same drive |
| `mkdir dir` / `rmdir dir` | create / remove an empty directory |
| `cat file` (`type`) | print a file (CRs dropped; ESC stops) |
| `format C:` | after `y/N`, recreate C: as an empty FAT12 volume (D: is not supported) |
| **Programs** | |
| `name [args...]` | any word that is not a built-in command is looked up as `NAME`, `NAME.ELF`, `NAME.CMD` in the current directory (taken as an absolute path), then in `C:/`, then `D:/`; a word with a drive or directory in it is tried only there. An ELF runs with the rest of the line as arguments (`bmpview adobe2.bmp` is `run C:/bmpview.ELF adobe2.bmp` when the program lives on C:), a `.CMD` file runs as a script. Only a missing file gives "unknown command"; other loader errors are reported as by `run`. Built-ins win: `ls` is the monitor's directory listing, `ls.elf` or `run ls.elf` the program. |
| `run [-v] file [args...]` | load an ELF into user RAM and run it with `argv` (see "ELF loader"); `-v` prints the load range and entry point |
| `exit` | end the innermost script |
| `history` | the last 32 typed lines, numbered (Up/Down recall them at the prompt) |
| `echo text` | print the text (for scripts) |
| `rem text` | a comment in a script (so is a line that begins with `#` or `;`) |
| **Screen** | |
| `mode [320\|640] [mono\|color]` | the console's width: `mode 320` is 53 columns in color, `mode 640` is 80 columns in 16 grays; `mono` and `color` take the color signal off or keep it; alone it shows the setting. The mode set here is the one the BIOS puts back when a program ends |
| `margin [L T R B]` | how many pixels the display hides at the left, top, right and bottom; the console then keeps inside them (`sys_set_video_safe`); alone it shows the setting. Put it in `AUTOEXEC.CMD` to keep it |
| `cls` | clear the console |
| **Machine** | |
| `info [hw]` | the list shown under "Boot sequence": version, ROM and its checksum, RAM, both drives with their free space, screen mode, margins, clock, serial port, keyboard, mouse. `info hw`: ID register, stored checksum word, user RAM range and `go` default, page addresses, tick count, INTSTAT, INTEN and GPIO shadows, DUART SRA, RX overruns, the RP2354B's version or `no answer`, the link (messages, dropped, errors), the mouse (reports, overruns), C: erase/program cycles since boot (and whether the cache is dirty), and what the audio input reads over 32 lines (128 is silence; `(no answer)` when the comparator never trips) |
| `date [YYYY-MM-DD [HH:MM[:SS]]]` | set the clock; no argument: show it and prompt for a new value (Enter keeps it) |
| `beep` | 1 kHz for 200 ms (0xFF and 0x00 alternately to `IO_AUDIO`) |
| `flash file`, `reboot` | see "Programming the ROM" |
| `help [word]` (`?`) | the groups; a group; or more about one command |
| **Debug** | |
| `md [addr] [len]` | dump memory, 8 bytes per line (continues from the last address) |
| `mb addr v...` / `mw addr v...` / `ml addr v...` | write bytes / words / longs |
| `fill addr len v` | fill bytes |
| `go [addr]` | run a program in user mode (default: the last S-record or `run` entry point, else 0x8000) |
| `regs` | registers of the last exception |
| `srec` | receive S-records on serial port A (ESC on the keyboard or the port aborts) |
| **Tests** | |
| `ramtest` | destructive test of 0x8000-0xFFFFF (user RAM and both framebuffers) |
| `flashid` | the flash chips' ID words (see "Programming the ROM") |
| `sd` | re-initialize the card; print type, bus width, RCA, capacity, CID, CSD (also drops D:'s mount and open files) |
| `sd rd lba` | hex dump of one 512-byte block |
| `led n` | LEDs (bit 0 = LED0, bit 1 = LED1) |
| `page n` | display framebuffer page 0 or 1 |
| `ticks` | VBLANK counter |
| `reset` | RESET instruction, then the reset path |

A command that lists things (`dir`, `cat`, `help`, `info`, `history`, `md`, `regs`, `sd`)
pauses when it has filled the screen (`-- more: a key goes on, ESC stops --`); the pause is
for a person at the prompt only, and there is none in a script or while a program runs.
Long-running output (`cat`, `dir`, `copy`) also stops on ESC between lines or files and
leaves other typed-ahead keys in the queue for the next command (`input_has_esc` looks into
the keyboard queue without draining it; `input_flush` drains it after an ESC).

### Scripts

A `.CMD` file found on the search path is a script: its lines are executed as if typed but
not echoed (the screen is narrow); lines starting with `#` or `;`, or the word `rem`,
are comments; `echo` prints. A line that runs a program resumes the script after the
program exits: `user_launch` never returns (the exit lands in `monitor_restart`), so a
script's state is its path and byte offset in static data and the file is reopened for each
line. Scripts nest 4 deep (a script line naming another `.CMD`); `exit` ends the innermost
one, ESC between lines aborts all of them. `C:/AUTOEXEC.CMD` runs at the first prompt after
reset unless ESC was pressed during the POST; the one `make flash` installs comes from
`flashfs/AUTOEXEC.CMD`.

### S-record upload

Type `srec` in the monitor (on the keyboard: serial is not console input), then send the
`.srec` produced by the SDK (`objcopy -O srec`) over the serial port, for example
`cat prog.srec > /dev/ttyUSB0`. The monitor reads serial port A directly without echoing
(at 38400 baud a record arrives every ~11 ms and echoing one would take longer, so the
512-byte ring would overflow), stores S1/S2/S3 data (only into 0x8000-0xFFFFF; records
outside that are counted and dropped), and finishes at the S7/S8/S9 record or at the first
non-record line, printing `srec: N records, M bytes, start-end, entry E`. Then `go` runs
it. In the emulator, type `srec` with `--type` and send the file with a delayed
`--serial-type "$(cat prog.srec)" --serial-type-delay 450`: bytes that arrive before `srec`
is typed (a pipe into stdin from start-up) land during the POST and are discarded.

### Running programs

`run`/`go` enter user mode with the stack described under "ELF loader" (`argc`/`argv` and a
return address that performs `sys_exit(0)`, so a program may simply `rts`). Programs cannot touch SR; they use TRAP #15 (see
`generated/HARDWARE.md`, "System calls") and `sys_set_irq_handler` for interrupt hooks,
which are called from the BIOS ISRs in supervisor mode at the interrupt's own level (higher
levels can still interrupt them). `sys_exit` closes the program's
files (flushing the C: cache), restores the BIOS interrupt enables, drops user hooks, the audio callback and any
queued audio buffers, turns recording off, selects page 0, puts back the video mode the `mode` command last set
and prints `[exit N]` when N is not 0. `sys_exec(path, args)` loads another ELF over the
current program and starts it (`argv[0] = path`, `args` split on blanks); it returns only
on failure, before anything was overwritten.

System calls check user pointers: buffers and strings must lie in RAM above the BIOS area
(`USER_BASE`..`RAM_END`, which includes both framebuffer pages so a file can be read
straight into one); otherwise `E_FAULT`. Strings must also be NUL-terminated inside that
range (`sys_puts` prints at most up to `RAM_END`). fd 0/1/2 are the
console; `read`/`write` on them from the file calls return `E_BADF` for the wrong
direction and `lseek` on them `E_INVAL`.

## Files

| file | contents |
|---|---|
| `crt0.S` | vector table, stubs, `_start` (GPIO idle, DUART init, POST), `post_return` (vectors, .data/.bss, static constructors), `__cxa_atexit` stub, `exception_common`, `trap15_handler`, `run_user`, `monitor_restart` |
| `post.S` | ROM checksum and RAM test, registers only |
| `duart.S`, `duart.h` | `duart_reset_init` (stack-less DUART bring-up), `post_putc/puts/puthex` (poll TXRDY), `delay_loops`; MR/CR/ACR values with data-sheet references |
| `memops.S`, `string.c` | memcpy/memmove/memset, str* |
| `main.c` | `bios_main`, the power-on banner, `print_ident` for `info`, `putchar_both` |
| `console.c`, `font6x10.h`, `font8x10.h`, `mkfont.py` | video console in both widths, the safe rectangle, the copy of the text; the two fonts and the script that makes them from the X11 PCF files |
| `audio.c`, `audio.h`, `irq_hsync.S` | the audio stream (buffers, hand-off), recording (`audio_rec`, `audio_rec_start`, `audio_in_probe`) and the three level-4 handlers |
| `serial.c`, `input.c`, `queue.c`, `irq.c` | GPIO shadow, polled DUART TX, input rings, ISRs (the link's bytes, DUART RX drain) |
| `link.c` | the messages from the RP2354B (keyboard, mouse, status) and the commands to it; the wait for a keyboard before the first prompt |
| `keys.c` | USB usage number to key code, key code to characters and raw events; the repeat of a held key; Caps Lock and the lights |
| `mouse.c` | the queue of the mouse's reports behind `sys_mouse` and `sys_mouse_next` |
| `exception.c`, `syscall.c`, `monitor.c`, `srec.c`, `hexdump.c`, `printf.c` | as named; `syscall.c` holds the user pointer checks, the fs/SD/exec call wrappers, the video mode and what a program's end puts back (`user_cleanup`); `monitor.c` the command table and the pause |
| `sd.c`, `sd.h`, `sd4.S` | SD driver on the native 4-bit bus (init, CMD17/CMD24, CSD/CID); asm command, idle-clock, read, write and CRC16 paths |
| `fatfs/` | FatFs R0.15 (`ff.c`, `ff.h`, `ffunicode.c`, `diskio.h`, configured `ffconf.h`, `LICENSE.txt`) |
| `diskio.c` | FatFs media layer: drive 0 (C:) on `flashdisk.c`, drive 1 (D:) on `sd.c` |
| `flashdisk.c`, `flashdisk.h` | C: block layer: reads from the ROM window, writes through the 8 KB erase-sector cache |
| `flash.c`, `flash.h`, `flash_layout.h`, `flashram.S` | `flashid`, `flash` (image update) and `flash_write_sector` (one 8 KB sector for C:); the RAM-resident routine (in `.data`) and the `struct flash_op` offsets it shares with C |
| `clock.c`, `clock.h` | wall clock, calendar and FAT stamp conversions, `get_fattime` |
| `joy.c`, `joy.h` | Atari joystick switches from the DUART input port; paddle timing with the counter/timer and the input-change interrupt |
| `args.c`, `args.h` | command-line words: quote-aware split, `*`/`?` matching, expansion of program arguments against the filesystem |
| `lineedit.c`, `lineedit.h` | the monitor's line editor: cursor keys, 32-line history, Tab completion through a callback |
| `fs.c`, `fs.h` | two volumes, fd table, `O_*` to FatFs mode mapping, `FRESULT` to `E_*`, `struct dirent`, unlink/rename/mkdir/chdir/getcwd/copy/mkfs |
| `elf.c`, `elf.h`, `exec.c`, `exec.h` | ELF32 parsing, `exec_prepare`/`exec_load`, `user_launch` (argv convention) |
| `test/test_main.c`, `test_sd.c`, `test_elf.c`, `test_fs.c`, `test_audio.c`, `test_link.c`, `test.h` | host unit tests (`make test`, including `test_clock`); `test/mkimage.sh` builds the FAT32 image (D:), `../tools/mkflashvol.sh` the FAT12 image (C:) that `test_fs.c` loads into a RAM array with a simulated `flash_write_sector` (erase to 0xFF, programming clears bits, cycles counted); `test/data/` their files |
| `test/ctors.c`, `ctors_cxx.cpp`, `ctors.h`, `ctors.py` | static-constructor test (`make test-ctors`): C and C++ constructors that record their order and what they saw in a 56-byte record in BIOS RAM; the C++ file includes every BIOS header and calls `ksnprintf`, which is the check that the headers work from C++; `ctors.py` boots the ROM in the emulator (cold, then the monitor's `reset`) and reads the record from `--dump-mem` |
| `rom.ld`, `mkrom.py`, `Makefile` | link (with the `.preinit_array`/`.init_array` tables), checksum, window image and chip split, build |
| `../tools/mkflashvol.sh`, `../flashfs/` | the C: volume image and the files the top-level `make flash` puts on it besides the programs |
