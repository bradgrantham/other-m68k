# sdk/ -- other-m68k user programs

Programs are C or C++ with newlib, linked at `USER_BASE` (0x8000) and started by the BIOS
monitor in user mode: by name (`prog [args]`, found on the search path: the current
directory, then C:, then D:), `run prog.elf [args]`, `go` after an S-record upload, or
`sys_exec` from another program. Output goes to the video console; input comes from the
keyboard; files live on drive C: (the 768 KB FAT12 volume in the flash) and drive D:
(the SD card). Serial port A is free after the POST: open `/dev/ttya` (or use
`sys_serial_putc`/`sys_serial_getc`) to talk to it.

This is the SDK for **board revision 2**, which is planned and not built: the programs here
run in the emulator and have run on no board. (Rev C3, the board that was built, is the git
tag `rev-c3`.) `docs/programmers-guide.md` is the full account; this file is the map.

```
make -C sdk      # build/libsys.a, build/crt0.o, build/{hello,plasma,demo,ls,cat,fstest,bmpview,tune,abench,sdplay,term,joytest,mousetest,keyrate,sstv,ctors,edit,record,gfxbench,gfxtest,paint,lander}.elf + .srec
make -C sdk test # the graphics library, the paint program's tools and the lander game's flight checked on the PC (test/gfx_test.c, test/paint_test.c, test/lander_test.c)
```

The `.elf` files are what `run` loads (ELF32 big-endian m68k, one `PT_LOAD` segment at
0x8000, entry `_start` = 0x8000); copy them onto the card or onto C: (`HELLO.ELF`, so that
`hello` finds it). The top-level `make flash` puts the examples (all but `ctors`) on C:, stripped
(15-36 KB each; the loader reads only the program headers), except `sstv`, `fstest`, `ls` and `cat`, which
go into the card package (`make card`).

Two things in the `Makefile` keep the programs small. **`printf` is integer-only**: the
printf family is mapped onto newlib's `iprintf` twins (`INT_PRINTF`), because newlib's float
formatting costs every program about 21 KB (`hello`: 13 KB of text instead of 34 KB). With it,
`%f`, `%e` and `%g` print nothing useful. A program that needs them adds its name to
`FLOAT_PRINTF` and gets the full `printf` back; floating-point arithmetic itself is not
affected. **No page padding**: `-Wl,-n` drops the 8 KB of alignment the linker otherwise puts
before the load segment. The `.srec` files are for the
serial upload path.

## What is here

| file | contents |
|---|---|
| `crt0.S` | `_start` at 0x8000: clears `.bss`, registers newlib's `__libc_fini_array` with `atexit`, runs the static constructors (`__libc_init_array`), reads `argc`/`argv` from the stack the BIOS built, calls `main(argc, argv)`, then newlib `exit()` (atexit handlers and static destructors, flushes stdio) and `sys_exit`; defines `__dso_handle`; includes `../fw/memops.S` for `memcpy` and `memmove`, so that they are found before newlib's |
| `user.ld` | one load region from `../generated/user.ld`; the `.preinit_array`/`.init_array`/`.fini_array` tables; `__bss_start/__bss_end/_end/__heap_start` |
| `newlib_shim.c` | the libgloss-style functions this newlib calls (`write read sbrk open close lseek fstat isatty kill getpid _exit stat link unlink rename mkdir rmdir chdir getcwd times gettimeofday settimeofday`, no leading underscore) mapped onto TRAP #15; translates newlib's `O_CREAT/O_TRUNC/O_APPEND` values to the ABI's. `environ` is newlib's own (time functions pull in `getenv` for `TZ`, and with it newlib's `environ.o`) |
| `../generated/syscall_stubs.S` | `sys_*` functions (`#include "syscalls.h"`); compiled into `build/libsys.a` |
| `video.c`, `video.h` | the part of the screen a program may draw on: `video_safe_pixels(&r)` gives the rectangle the display shows (the monitor's `margin`) in pixels of the video mode in use; `video_use_320()` leaves the 640-wide mode for a program that draws a byte a pixel |
| `gfx.h`, `gfx_core.c`, `gfx_shape.c`, `gfx_blit.c`, `gfx_text.c`, `gfx_color.c`, `gfx_screen.c`, `gfx_bmp.c`, `gfx_pointer.c` (`gfx_impl.h` is theirs alone) | the graphics library: surfaces (a page or a buffer, in the 320-wide color format or the 640-wide gray one) with a clip rectangle; runs, rectangles, lines with a pen, circles round on the screen, ellipses, filled polygons and triangles, flood fill; copies with a see-through color and sprites that remember what was under them; a pointer for the mouse (a position kept inside the clip rectangle, drawn as a sprite, moved by the BIOS's reports); the BIOS's two fonts at any position and whole-number size; page flipping; BMP files written and read back exactly. Programmer's guide 1.5 has the calls and the measured times |
| `test/gfx_test.c` | the graphics library's tests: every call on both formats against a slow, obvious version of itself or the shape's definition, with random clips and guard bytes. `make test` runs them on the PC with the compiler's address and undefined-behavior checks; `examples/gfxtest.c` is the same file as a program for the machine |
| `bmp.c`, `bmp.h` | BMP reader, streaming separable box scaler and Floyd-Steinberg dither to the board's pixel byte (hue, saturation, luminance; the colors each byte shows come from `../generated/palette.h`) (`bmp_open`, `bmp_fit`, `bmp_show` into a `struct bmp_target`, `bmp_show_raw`); in `build/libsys.a`, used by `bmpview` and `sstv`, builds on the host with `-DHOST` |
| `edit.h`, `edit_core.c`, `edit_ui.c` | the full-screen text editor as a library: `edit_run(&session)` edits a malloc'd block of text on page 1 (in the 320-wide mode and the console's cells, up to 53x24 and inside the margins; the BIOS font, raw key events) and returns `EDIT_KEEP` or `EDIT_DISCARD`. `edit_core.c` (gap buffer, selection, clipboard, undo log) has no BIOS calls and is tested on the host; `edit_ui.c` is the screen and keyboard. `examples/edit.c` is the file editor on top of it; another program (BASIC) can call the same function on its own text. Tests: `tests/edit` |
| `sstv.h`, `sstv_enc.c`, `sstv_play.c` | slow-scan television encoder (see below): `sstv_encoder_init/next_pcm` is pure C99 (8-bit PCM at any rate given as a fraction, no BIOS calls; `tests/sstv` builds it on the host), `sstv_encoder_next` fills a buffer of the BIOS stream, `sstv_send(fb, scratch, mode, progress, ctx)` snapshots a page and plays it through the stream; a framebuffer byte is sent as the color `palette.h` gives it |
| `audioin.c`, `audioin.h` | recording from the audio input: `audio_in_start(buf, n)`, `audio_in_count()`, `audio_in_stop()` record a fixed length into memory, and `audio_in_stream(ring, size)`, `audio_in_avail()`, `audio_in_take(dst, max)`, `audio_in_lost()` record without end into a ring that the program empties; one unsigned 8-bit sample a video line (128 = silence, line level = full scale), taken by the BIOS's line interrupt (`sys_audio_rec_start`, `sys_audio_rec_count`); `tests/audioin` records tones with them in the emulator (`--audio-in`) |
| `examples/hello.c` | printf, `sys_video_info`, `video_safe_pixels`, `sys_mem_info`, `sys_con_info`, wait for a key |
| `examples/plasma.c` | double-buffered color effect in 80 x 80 blocks of 4 pixels by 3 lines, the colors made from hue and luminance (`HSL()`), page flip + `sys_wait_vblank`, any key exits; the sine terms are tabulated per frame and the colors kept as 4-byte words (5 VBLANKs a frame at `-O2`, see the programmer's guide) |
| `examples/demo.c` | the graphics library and both video modes, a scene at a time: the 144 colors, six sprites on two pages at 60 pictures a second, a turning cube of filled triangles, text over a moving picture, thin colored lines with a pen one and two pixels wide, and the 640-wide mode. Space or the joystick button moves on, ESC ends; `demo N` starts at scene N |
| `examples/paint.c`, `examples/paint_core.c`, `examples/paint.h` | the paint program (`paint`, `paint -w` for the 640-wide mode; user's guide chapter 6). `paint_core.c` is the tools, with no BIOS calls: brush, line, rectangle, ellipse, fill, pick and text drawn on a surface with the library, a second copy of the picture that is both the one step of undo and what a shape being dragged is rubbed out from. `paint.c` is the program around them: the pointer moved by the mouse, the joystick and the keys at once, the panel of tools and colors, the line of messages, files. The picture is page 1, on show, and stays there when the program ends |
| `test/paint_test.c` | the tools and `gfx_pointer` on the PC, driven with presses, moves and releases as the program drives them, each result compared with the same picture drawn by calling the library directly, on both formats (`make test`). `tests/paint` at the top level runs the whole program in the emulator |
| `examples/lander.c`, `examples/lander_core.c`, `examples/lander.h` | the lander game (`lander`, `-m` Mars, `-t` Titan, `-a` flies itself; user's guide chapter 4), a worked example of a game: one sprite over a scene drawn once on both pages and shown by flipping them, numbers redrawn only when they change, the flight stepped once for every frame that has gone by, held keys from `sys_key_event` with the joystick, and four sounds mixed into the audio stream a frame at a time. `lander_core.c` is the game without its screen (ground made from a site number, the flight in 16.16 fixed point, the landing rules, an automatic pilot), with no BIOS calls; a world is a struct of gravity, engine, air and colors |
| `test/lander_test.c` | the core on the PC: a fall against the formula, the engine at each tilt, turning, drag and wind, every landing rule on both sides of its limit, the score and the fuel, 60 sites of each world (pads flat, inside the site, no cliff at their edges), and the pilot landing on 40 sites of each world (91 checks) |
| `examples/gfxbench.c` | times the graphics library's calls on page 1 (`gfxbench`, `gfxbench 640`); the source of the table in the programmer's guide. Not on C: or the card |
| `examples/gfxtest.c` | `test/gfx_test.c` built for the machine, a twentieth of the repetitions: checks the library as the 68000 compiler built it. Writes and deletes `D:GFXTEST.BMP`; some hours of the machine's time (between one and three million frames), a quarter of an hour or so in the emulator with `--fast`. Not on C: or the card |
| `examples/ls.c` | `sys_opendir`/`sys_readdir`/`sys_closedir`, prints `argv` and `sys_getcwd`; lists the current directory by default (`ls.elf [path]`; plain `ls` is the monitor's built-in) with long names, sizes and stamps (`strftime`/`gmtime` of `dirent.mtime`) |
| `examples/cat.c` | stdio `fopen`/`fread` on files (-> `sys_open`/`sys_read`); `cat.elf FILE...` (plain `cat` is the monitor's) |
| `examples/fstest.c` | writes `TEST.TXT` with stdio (`O_CREAT`, `O_APPEND`), reads it back with the raw calls, reports OK/FAIL; `run fstest.elf exec ls.elf` then chains with `sys_exec` |
| `examples/tune.c` | plays "Ode to Joy" (two synthesized voices, square + triangle): 512-sample buffers written straight into the BIOS's buffers and handed in with a blocking `sys_audio_next`, printing the notes; any key stops; `tune` at the prompt |
| `examples/abench.c` | measures the CPU left to a program with each audio path active (BIOS stream, empty/C/asm `sys_set_audio_cb` callbacks) in clocks per video line: 240, 272, 454 and 390 of the 912 in the emulator; `abench` at the prompt |
| `examples/record.c` | records the audio input to a WAV file on the card: `record [--rate 7850\|15700] [--time SECONDS] FILE.WAV`; 7,850 samples a second unless told otherwise (every other sample kept, after a seven-tap half-band filter), until a key or the time given; a ring of 64 KB filled by the BIOS and emptied a card block at a time, a level bar with a `too loud` mark, and a count of samples lost if the card was ever too slow; refuses drive C: (a flash write masks interrupts) |
| `examples/sdplay.c` | streams a sound file from a drive: `sdplay FILE.WAV` plays a WAV of 8-bit mono samples at 15,700 or 7,850 a second, as its header says (what `record` writes); `sdplay FILE.PCM` plays unsigned 8-bit PCM with no header at the line rate (15,700 Hz), read straight into the BIOS's buffers; `sdplay -half FILE.PCM` plays 8-bit PCM at half the line rate (7,850 Hz), each sample for two lines (`-pcm` is accepted and does nothing); reports the elapsed time against the ideal and the share of time spent blocked in `sys_audio_next` (the CPU left over): 80 % at the full rate from the card, 76 % at half, in the emulator |
| `examples/joytest.c` | shows the Atari port live: the joystick mask every frame and, unless started with `-j`, the two paddle positions and their valid bits (`sys_joystick`, `sys_paddles`); any key quits; `joytest` at the prompt (in the emulator: `--joy up,fire --paddle 300,700`) |
| `examples/mousetest.c` | shows the mouse: `mousetest` prints a line whenever something changes (where a pointer kept by the program would be, the buttons, the wheel, the reports so far), from the sum `sys_mouse` gives once a frame; `mousetest -p` puts a pointer on the screen (a sprite of the graphics library) and takes the reports one at a time with `sys_mouse_next`: the left button draws along the path the mouse took, the right one wipes the screen, the wheel or the middle button changes the color; any key quits (in the emulator: click in the window, or `--type '\<m:10,-5>\<m:+l>'`); `tests/mouse` runs it |
| `examples/keyrate.c` | sets the repeat of a held key with `sys_key_repeat`: `keyrate` prints the setting, `keyrate DELAY RATE` takes thousandths of a second before the first repeat (17 to 4250) and repeats a second after it (1 to 60), rounds each to whole frames and prints what the machine will do (`keyrate 300 25` gives 0.30 s and 30 a second), `keyrate off` is no repeat and `keyrate default` the reset values; the setting is the BIOS's and stays after the program, until a reset; on C:, so a line of `AUTOEXEC.CMD` can make it; `tests/mouse` runs it |
| `examples/bmpview.c` | BMP viewer on the page the console is not using (the pipeline is `bmp.c`), fitted into the part of the screen that shows; also shows raw screen files (76,800 bytes, a page as it lies in memory); `make host-bmpview` builds it for the host (see below) |
| `examples/term.c` | a small terminal on serial port A: opens `/dev/ttya`, copies keys to the port and bytes from the port to the screen until ESC; `term` at the prompt |
| `examples/edit.c` | the file editor on top of `edit.h`: `edit FILE` (Ctrl-S saves, Ctrl-Q quits, Ctrl-Z undoes, Shift with the cursor keys selects, Ctrl-X/C/V, Ctrl-F and F3 find, Ctrl-G goes to a line) |
| `examples/ctors.cpp` | C++: static objects, `__attribute__((constructor))`/`((destructor))` functions with and without priorities, a `.preinit_array` entry and an `atexit` handler, each printing a numbered line, so the output is the order the start-up and exit code ran them (`tests/sdk-ctors` checks it in the emulator); not on C: |
| `examples/sstv.c` | sends a screen page or a BMP as SSTV audio (Robot 36/72, Martin M1), progress on the other page, ESC aborts, `--wav` writes the PCM to D: instead; `sstv` at the prompt (see below) |

Link line (see the Makefile): `-m68000 -nostartfiles -T user.ld crt0.o prog.o
--start-group -lc -lsys --end-group -lgcc`. Add a program by dropping `foo.c` or `foo.cpp`
into `examples/` and adding `foo` to `EXAMPLES`.

## Runtime model

* `main(argc, argv)`: under `run file args...` and `sys_exec(path, args)`, `argv[0]` is the
  path as typed and the rest of the line is split on blanks, double quotes grouping a word
  (32 words at most, 511 bytes); under `go`, `argc` is
  0 and `argv[0]` is `NULL`. The BIOS places the strings and the array just below the stack
  top; they are the program's to keep.
* fd 0 = console input (`read()` is a small line editor with echo), fd 1/2 = console
  output. `stdout` is line buffered (isatty); call `fflush(stdout)` before waiting for input
  without a newline.
* Files: `fopen`/`open`/`read`/`write`/`lseek`/`close`/`fstat`/`stat`, `unlink`,
  `rename`, `mkdir`, `rmdir`, `chdir` and `getcwd` work on both drives through `sys_open`
  etc. (8 files open at once). Paths are `[X:][/]dir/name`: `C:` is the flash volume, `D:`
  the card; without a drive letter a path is on the current drive, without a leading `/`
  relative to that drive's current directory. Each drive has its own current directory and
  there is a current drive (C: after reset); `chdir("D:")` switches drives,
  `chdir("D:/GAMES")` sets D:'s directory without switching, and the setting outlives the
  program. Names are long names up to 63 characters, case kept, matched case-insensitively.
  Writes to C: are cached per 8 KB erase sector and programmed when the file is closed or
  synced (or the cache must move): each program cycle masks interrupts for about 130 ms
  (audio holds its last sample, a recording loses the lines, serial input beyond the DUART's
  3-byte FIFO is lost; `sys_ticks`
  and the clock are corrected afterwards), so close the files you write to C:.
  Directories are read with `sys_opendir`/`sys_readdir`(`struct dirent`: `name[64]` (the
  long name), `size`, `attr` with `ATTR_DIR`/`ATTR_READONLY`/`ATTR_HIDDEN`, `mtime` in
  seconds since 1970, 0 if none)/`sys_closedir` directly, see `examples/ls.c`. Errors come
  back as `errno` (`ENOENT`, `ENAMETOOLONG` for a name over 63 characters or malformed,
  `EEXIST`, `EACCES` for a read-only entry, `EFAULT` for a pointer outside user RAM,
  `ENODEV` for no card / no FAT volume, `EIO` for a card or flash error, `ENFILE`,
  `ENOSPC`, `EBADF`; the shim maps every `E_*` of the ABI to the newlib `errno` of the same
  name; `getcwd` gives `ERANGE` when the buffer is too small). The SD card is fixed media:
  do not pull it while the machine is on.
  `sys_exec(path, args)` replaces the running program (`path` is a file path; no search
  path); it returns a negative error only if the file could not be opened or is not a
  loadable ELF.
* `syscalls.h` defines `O_RDONLY`...`O_APPEND` and `SEEK_*` with the ABI's values, which
  differ from newlib's `<fcntl.h>`; do not include both in one file (the shim does the
  translation for `open()`).
* Heap: `sbrk` hands out `__heap_start` .. `mem_info.user_end - 16 KB`; the top 16 KB of the
  user region is the stack (USP starts at 0xDA7FC; the user region is 0x8000-0xDA7FF, 842 KB).
  Framebuffer page 1 (0xDA800-0xED3FF) is free RAM if you do not double buffer.
* The program runs in user mode: it cannot change SR or use privileged instructions.
  Interrupt hooks are installed with `sys_set_irq_handler(level, fn)` (levels 1-4; the hook
  is a plain `void fn(void)` called from the BIOS ISR in supervisor mode, at the interrupt's
  own level, so higher levels can still interrupt it) and
  `sys_set_audio_cb(fn)` (once per video line from HSYNC; the callback owns `IO_AUDIO`).
* The mouse: `sys_mouse(&m)` adds up everything the mouse has done since the
  last call into `struct mouse` {`dx`, `dy` counts, right and down positive; `wheel`;
  `buttons` (`MOUSE_LEFT`, `MOUSE_RIGHT`, `MOUSE_MIDDLE`); `pressed`, `released`; `tick`;
  `flags`} and returns the number of reports in the sum; `sys_mouse_next(&m)` gives the
  oldest report by itself (1, or 0 when none waits), for a program that wants the path and
  where on it each button changed. `E_NODEV` while there is no mouse. The BIOS queues 64
  reports, at most 60 a second, and holds no pointer: the program keeps a position and draws
  its own (`gfx_pointer` in `gfx.h` does both; `examples/mousetest.c` does it by hand).
* The repeat of a held key is made by the BIOS and is a setting of the machine:
  `sys_key_repeat(delay, every)` sets the frames before the first repeat (0 = none) and
  from one repeat to the next, a negative value leaving that one alone, and returns the old
  setting as delay * 256 + every. It is not put back when the program ends, so a program
  that changes it for itself restores it (`examples/keyrate.c` is the program that sets it
  for good).
  Programmer's guide, "The mouse".
* Joystick and paddles: `sys_joystick()` returns the `JOY_UP`,
  `JOY_DOWN`, `JOY_LEFT`, `JOY_RIGHT`, `JOY_FIRE` bits of the Atari port, read straight from the
  DUART input port, no setup. `sys_paddles(&p)` fills `struct paddles` {`a`, `b` 0..`PADDLE_FULL`
  (1023 = 12 ms), `valid` with `PADDLE_A_VALID`/`PADDLE_B_VALID` for the lines that fell this
  frame, `frame` = the ticks value}; the first call starts the BIOS measuring (it returns
  `valid` 0, data follows a frame later), `sys_paddles(NULL)` stops it, exit stops it too. With
  paddles plugged in, left/right are the paddle buttons. Both calls are cheap enough for every
  frame; measuring costs the CPU under 2 %.
* Video: a pixel is a byte of hue (0..7), saturation (0 or 1) and luminance (0..15),
  `HSL(h, s, l)` in `hw.h`; there is no RGB332. `sys_video_mode(VIDEO_MODE_320)` at the top
  of `main` gives a program that draws the 320-wide color mode whatever the monitor's `mode`
  was (the other mode is 640 x 240 in 16 grays, two pixels to a byte; `sys_video_info`
  reports what is on), and the BIOS puts the console's mode back at exit. Draw inside the
  rectangle `video_safe_pixels` gives (`video.h`): the edges outside it are hidden on the
  display in use. The console is 53 or 80 columns wide, fewer with a margin: ask
  `sys_con_info`.
* Sound: the BIOS streams unsigned 8-bit samples (128 = silence) to the audio register, one
  per video line (15,700 Hz), from buffers you fill; there is nothing to encode.
  `b = sys_audio_start(n)` (n up to `AUDIO_BUF_MAX` = 512)
  returns the first buffer; fill it and `b = sys_audio_next(b, 1)` hands it in and blocks
  until the next
  of the `AUDIO_NBUF` = 3 buffers is free, so the loop runs at the audio rate; `block == 0`
  returns NULL instead when none is free (the handed buffer still plays). `sys_audio_last(b,
  1)` hands in the last one and waits for the end. Streaming costs the program about a quarter
  of the CPU (242 of the 912 clocks in each line go to the interrupt); silence costs nothing.
  See `examples/tune.c`. A callback of `sys_set_audio_cb` that writes `IO_AUDIO` itself
  should make the write its first act and work out the next sample afterwards: a write that
  arrives while the hardware counts out a pulse waits up to 128 clocks.
* Recording: `audio_in_start(buf, n)` (`audioin.h`) records `n` samples from the audio input
  jack into `buf`, one a video line, in the same format the stream plays;
  `audio_in_count()` says how far it is and `audio_in_stop()` ends it. The audio output is
  silent meanwhile, the stream cannot be open, and the line interrupt takes 34 % of the CPU
  while it records. `audio_in_stream` and `audio_in_take` do the same into a ring for a
  recording of any length; `examples/record.c` writes one to the card. Keep interrupts on
  while it runs, and write to D:, not C:.
* `memcpy` and `memmove` are the BIOS's routines (`fw/memops.S`), which `crt0.o` carries:
  long moves when the two pointers are both even or both odd, at any length. newlib's own
  `memcpy` copied only the length modulo 65,536 from a pointer off a multiple of 4, which
  a framebuffer page (76,800 bytes) is long enough to meet. `tests/memops` checks them.
* Returning from `main` or calling `exit()` ends in `sys_exit`, which returns to the monitor
  (printing `[exit N]` first when N is not 0). Page 0 is the console; a program that draws on it should
  `sys_con_clear()` before exiting.
* Time: `clock()` and `times()` count milliseconds since boot (newlib's `CLOCKS_PER_SEC` is
  1000), derived from `sys_ticks()` and the frame length (912 x 262 clocks, 59.92 Hz), so
  they advance in whole frames (16.7 ms steps). `gettimeofday()` (and so `time()`,
  `localtime()`, `strftime`) returns the BIOS clock (`sys_time`: seconds since 1970-01-01
  00:00 local time, no time zone, set with the monitor's `date` or `settimeofday()` /
  `sys_set_time`) once it is set and the uptime before that; `tv_usec` comes from the frame
  counter. Files written while the clock is unset get the stamp 2026-01-01 00:00.
  `sys_sleep_ms(ms)` waits `ms * 60 / 1000` whole frames (nominal 60 per
  second) plus a calibrated loop for the rest of a frame.
* Static constructors and destructors run. Before `main`, `crt0.S` calls newlib's
  `__libc_init_array`: the `.preinit_array` entries, then `.init_array`, where the compiler
  puts `__attribute__((constructor))` functions and the constructors of C++ static objects
  (entries with a priority first, lowest number first, then the rest in link order). `exit()`
  and returning from `main` undo them in reverse: `atexit` handlers and the destructors of
  C++ static objects in the reverse order of their registration, then the
  `__attribute__((destructor))` functions (`.fini_array`, walked backwards). `sys_exit()` and
  `_exit()` skip all of that. Constructors run in user mode with the whole SDK usable
  (`printf`, files, system calls). `examples/ctors.cpp` prints the order. It costs every
  program about 300 bytes of code and 400 of `.bss`.
* C++: a `.cpp` in `examples/` is compiled with `$(CXXFLAGS)`, which is `$(CFLAGS)` plus
  `-fno-exceptions -fno-rtti -fno-threadsafe-statics`, and linked like a C program, so
  without the C++ library: classes, templates, virtual functions and static objects work,
  `new`/`delete` and the standard library do not link. Putting `-lstdc++` in front of
  `-lc` inside the `--start-group` brings them in (a small program using `new`, `delete`
  and a virtual destructor grows from 36 KB to 56 KB and runs); exceptions stay off the
  table because `user.ld` discards `.eh_frame`. `syscalls.h`, `video.h`, `audioin.h`, `bmp.h`,
  `sstv.h`, `gfx.h` and `edit.h` declare their functions `extern "C"`, so a C++ source includes them as they are.

## bmpview: pictures from the card

`bmpview PHOTO.BMP` fits the picture into the part of the screen the display shows (aspect
kept, letterboxed; `-s` stretches) and shows it on the framebuffer page the console is not
using, in the 320-wide color mode; any key
returns. The reader and scaler are `bmp.c` in libsys (`sstv` uses them too). Uncompressed BMP with 1/4/8-bit palette, 16-bit (555 or bit fields), 24-bit and
32-bit (xRGB or bit fields) pixels, bottom-up or top-down, up to 4096x4096. The file is
read one row at a time; each row is box-filtered horizontally, then rows are box-filtered
vertically, with 8.8 fixed-point weight plans computed once per image (exact box filter
up to rounding, any ratio up or down), and every finished screen row is brought inside the
colors the screen can show and Floyd-Steinberg
dithered (serpentine, 7/16 3/16 5/16 1/16) to the board's bytes, with `palette.h` saying what
each byte looks like.

Speed, measured in the emulator: a 320x240 24-bit BMP (230 KB) from the card is on the screen
in about 13 s, most of it scaling and dithering; a raw screen in about a second. The card
reads at about 115 KB/s through the filesystem, so a larger picture adds its size at that
rate to the same scaling and dithering work, and anything much larger than the screen is
better converted on the host first. The host build
runs the identical pipeline and writes either a viewable PPM or a raw screen:

```
make -C sdk host-bmpview
sdk/build/host/bmpview photo.bmp photo.ppm            # look at it (320x240 PPM, as palette.h models the colors)
sdk/build/host/bmpview photo.bmp photo.raw 320 240    # a raw screen for the card: 76,800 bytes (the name must end in .raw)
```

`bmpview PHOTO.RAW` recognizes a raw screen by its size (exactly width*height bytes,
row-major, top-down) and just copies it in. Any name works (long names are fine).

## sstv: the screen as slow-scan television

```
sstv [--page 0|1] [--mode r36|r72|m1] [--loop] [--wav PATH] [--no-ui] [FILE.BMP]
```

Sends framebuffer page 0 (the console; `--page 1` the other page) or a BMP file as SSTV
audio on the AUDIO jack: Robot 36 (36 s, the default), Robot 72 (72 s) or Martin M1
(114 s, 256 lines of which the last 16 are black). Hold a phone running the Robot36 app (or
any SSTV decoder: MMSSTV, QSSTV, slowrx) near the speaker, or cable the jack to its
microphone input. The page is snapshotted first, so while page 0 is being sent the display
shows page 1 with a progress bar, and while page 1 is sent the console keeps a status
line; `--no-ui` leaves the display alone. A BMP is fitted into 320x240 (letterboxed, black
borders), shown on page 1 and sent. `--loop` repeats until ESC; ESC on the keyboard or on
serial port A aborts (exit status 2). `--wav D:NAME.WAV` writes the 8-bit mono PCM at the
line rate (15,700 Hz) to the card instead of playing it (Robot 36 is 566 KB, so the
flash volume is refused). It prints the time taken when done. Page 0 is the console, which
`sstv` first lays out 320 wide, and it is sent in the colors its bytes show in the 320-wide
color mode. Page 1 is what a program left there: `sstv` asks the BIOS which mode that
picture was made for (`sys_video_page_mode`), sends a 320-wide page the same way, and
sends a 640-wide one as grays, each byte's two pixels averaged to one. The encoder's
work for each sample comes on top of the line interrupt's 242 clocks of 912.

The encoder (`sstv.h`) is a library: `sstv_send(page, scratch, SSTV_ROBOT36, progress, ctx)`
does the whole job from a program, and `sstv_encoder_init` / `sstv_encoder_next_pcm` give
the PCM to anything else (a WAV writer, the host tests). Timings are the Dayton 2000 paper's
(VIS codes 8, 12, 44; 1500..2300 Hz pixels; Robot modes send Y, R-Y, B-Y in the BT.601 studio
range, Martin sends G, B, R). Segment lengths accumulate in 32.32 fixed point so the picture
does not drift, and the sample rate is a fraction (`CPU_CLOCK_HZ / VIDEO_NTSC_LINE_CLOCKS`),
because the board's 15699.76 Hz rounded to 15700 would slant a Robot 36 picture by two pixels. If a
received picture is smeared, the CPU stalled (an interrupt storm or a flash write) and the
audio skipped; if it is slanted, the receiver's idea of the rate is off. `make -C tests/sstv
check` encodes a test card on the host at the board's rate, at 15,625 Hz and at 48 kHz, decodes it with
`tests/sstv/decode.py` (numpy), then runs `sstv` in the emulator (through the board's RC
filter model) and decodes that too. Its last part is about page 1: a program of the test's
own (`p1test.c`) leaves a 640-wide picture and a 320-wide one there, through an ordinary
end and through a fault, and `sstv --page 1` has to send the first as grays and the second
in color.

## Running

From C:: `make flash` (top level) puts the examples on the C: volume; type `hello` at the
`C:/> ` prompt (`dir` lists the drive). `make run` boots the emulator on that image.
SD card: copy the `.elf` to a FAT card and type `D:` then `hello` (or `D:hello`, or
`copy D:HELLO.ELF C:` to keep it on C:). Emulator: build an image with
`fw/test/mkimage.sh` (see `fw/README.md`) and pass it with `--sd`.

Serial: type `srec` at the prompt (on the keyboard), then send `build/hello.srec`
(e.g. `cat build/hello.srec > /dev/ttyUSB0`, 38400 8N1). The monitor prints a summary and
`go` runs the program. Emulator: `--type "srec\n"` and a delayed `--serial-type "$(cat
build/hello.srec)" --serial-type-delay 450` (bytes sent before `srec` runs are discarded).
