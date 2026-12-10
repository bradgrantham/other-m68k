# Board revision 2: plan

Started 2026-11-23, after the first rev C3 board booted. This file collects what a second
board has to fix, what it might add, and what it may cost, with the decisions as they were
made. Sections written before a decision still say "nothing decided"; the dated notes in
them are what holds.

## State of `main` (2026-11-28)

**`main` is board revision 2 from this date** (Brad: rev C3 "should be branched and tagged,
so that can go on its own path, probably short, and `main` should become just rev 2"). The
commit where `main` became revision 2 is the tag `rev2-dev` (2026-11-29), so that a version
reads `rev2-dev-N-g...` and no longer `rev-c3-N-g...`. The
last commit of rev C3 on `main` is the tag `rev-c3`; the branch `rev-c3-bringup` starts
there and is where work on the board that exists goes (its open faults, its firmware).
There is one spec and one build; there is no switch between boards.

The conversion goes down the layers in order, and `main` is part-way:

| layer | state |
|---|---|
| `spec/board.json`, `tools/gen.py`, `generated/` | **rev 2**: 28.636 MHz and a 14.318 MHz CPU, the hue/saturation/luminance pixel, the 640-wide mode, a 912-clock line, audio as a pulse of variable width (four periods a line; 2026-11-28), GPIO.MONO and GPIO.HIRES, a serial receiver that holds the sender's clock until its byte is read, no PAL (timing table, soft switches, PALJMP and `VIDEO_STD_PAL` are gone); `generated/palette.h`, the modelled colour of each of the 256 pixel bytes and a table of the nearest byte to a colour (2026-11-28; "Colours" below) **The audio input (2026-11-29):** the `audio_in` section (the parts, by calculation), AUDCTL.REC, AUDIO readable, `sys_audio_rec` (46), and `generated/audio_in.h` (the figures and the count-to-sample table), with checks that the ramp covers a line-level signal at the parts' tolerance. **The link to the RP2354B (2026-12-05; spec revision 14, glue ID 0x6805):** the receiver's register is LINKDATA (INTSTAT.LINKRDY and LINKERR, INTEN.LINK, level 2), GPIO and INTSTAT have no PS/2 bits, the `link` section has the messages (KEY, MOUSE, STATUS; LEDS and STATUS the other way, as writes to LINKDATA) and `generated/link.h` their constants, for the BIOS, the emulator and the RP2354B's firmware; CPLD2's pin list has LINK_CLK, LINK_DAT and PIX4..7. Not in the spec yet: the RP2354B's own pin table, the HDMI and USB sockets as parts. |
| `emu/` | **rev 2**: colours from `generated/palette.h`, a model of an ideal NTSC set that `tools/gen.py` states and works out (the emulator computes no colour of its own, 2026-11-28), MONO, the 640-wide mode in greys, the audio pulse and the wait of a write that arrives during a count, an audio resampler that is exact for a clock that is not a multiple of 48 kHz, `--screenshot`, its tests pass; **the RP2354B as the 68000 sees it (`rp.c`, 2026-12-05, in place of the PS/2 keyboard and mouse of 2026-11-27 and 11-30):** the host's keys and mouse become KEY, MOUSE and STATUS messages clocked into CPLD2's receiver, with the clock held until each byte is read; a keyboard found at 0.5 s and a mouse at 0.7 s; `--mouse wheel|plain|none`, `--keyboard usb|none`, `--rp on|off` (no firmware in it), `--link-bad-parity N`; `\<m:..>` steps and `\<+KEY>` / `\<-KEY>` holds in `--type`; a host test of the model (`test/rptest`). The picture and sound it will send over HDMI are not modelled: the window is that picture. **The audio input (2026-11-29):** `--audio-in FILE` plays a sound file into the jack and `audioin.c` converts it once a line as CPLD2 would, with ideal parts. |
| `fw/` | **boots and passes its tests** (907 host checks, the constructor test, `tests/console`, `tests/mouse`). The console has both widths: `mode 320` and `mode 640` (80 x 24, monochrome), and `sys_video_mode` (2026-11-28). The monitor's commands are one table; `help` is in groups and `info` in two levels, with a pause at each screenful. The audio stream carries samples (idle level 0x80). The console keeps to the part of the page the display shows, which the `margin` command sets (2026-11-28; "What the display shows" below). Console is white on deep blue in the new format; PAL path removed; `delay_us` follows `CPU_CLOCK_HZ`. **The keyboard and the mouse come as messages from the RP2354B (2026-12-05; "The link is built", below):** `link.c` collects them from LINKDATA, `keys.c` turns a key's USB usage number into the key code programs have always read (scan code set 2's), makes the characters and the repeat of a held key (30 frames, then every 3) and keeps Caps Lock and its light, and `mouse.c` is the queue of 64 reports behind `sys_mouse` (50) and `sys_mouse_next` (51), as built on 2026-11-30 ("A mouse", below); the BIOS asks for the RP2354B's status until it answers, waits for a keyboard before the first prompt so that ESC held in the POST still counts, and `info` says what is there. `kbd.c`, the bit-banged sending to a PS/2 keyboard and the start-up of a PS/2 mouse are gone. **`sys_audio_rec` (2026-11-29)** turns the AUDIO register to recording and back; it is refused while a stream is open and a stream's start or the program's end turns it off. **`sys_audio_rec_start` / `sys_audio_rec_count` (2026-11-29)** record into a program's buffer from a handler of their own, 314 clocks a line (796 host checks); `info hw` reports what the input reads. **`sys_video_page_mode` (2026-11-29, a brief from the BASIC session)** says which video mode the picture a program left on page 1 was made for: noted when a program shows page 1 or changes the mode with it on show, and not by the return to the monitor at a program's end or fault; `sstv --page 1` sends a 640-wide page as grays by it. |
| `sdk/` | **builds; colours converted (2026-11-28; "Colours" below).** PAL branches removed, the microsecond division fixed, `sdplay` takes its line rate from the spec. The PDM encoder (`pdm.c`, `pdm.h`) is gone: `tune`, `sdplay`, `sstv` and `abench` hand samples to the stream as they are (2026-11-28). `video_safe_pixels` (`video.h`) gives a program the rectangle the display shows; the editor, `bmpview` and `hello` use it or the console's layout. Programs that draw in colour write hue, saturation and luminance: `bmp.c` dithers a picture straight to the byte, `plasma` makes its colours from hue and luminance, `sstv` sends each byte as the colour `palette.h` gives it, and the editor's selection, cursor and status line are told apart by luminance as well as hue. No RGB332 is left. `tests/sstv` (its test card is drawn in the new byte, and it reads the board's sample rate from `hw.h`, which ended the failure on the target's WAV), `tests/edit` and `tests/sdk-ctors` pass. **`audio_in_start`, `audio_in_count`, `audio_in_stop` (`audioin.c`, 2026-11-29)** record from an audio callback; `tests/audioin` records tones with them in the emulator and measures the result. **`memcpy` and `memmove` are the BIOS's (`fw/memops.S`, in `crt0.o`; 2026-11-29)**, because newlib's `memcpy` copied only the length modulo 65,536 from a pointer off a multiple of 4; `tests/memops` checks both at every alignment. **`record` (2026-11-29)** records the audio input to a WAV on the card and `sdplay` plays WAV files; `audio_in_stream` / `audio_in_take` for a ring. |
| `hdl/` | **rev 2** (2026-11-27): PAL out of CPLD1; the experiment's CPLD2 is `hdl/cpld2_io.v`; the clock net is FCLK; PS/2 parity left to the host; **CPLD1 times the audio periods and the burst, holds a write to AUDIO while the register counts, and spaces the DUART selects (115 of 128, no pin left); CPLD2 makes the audio pulse and has the receiver for the RP2354B's bytes, with the whole pixel byte on pins for it (2026-12-05: 125 of 128, 80 flip-flops, no I/O pin spare; the PS/2 ports, their GPIO bits and the port flag are gone)**; both pin blocks from a free placement (2026-11-27), CPLD2's with the four pixel pins added on 75, 76, 79 and 81 and nothing else moved. The whole-board testbench (18 tests, two sets of CPU delays taken from the manual) checks the luminance, PIXHI and chroma pins, the burst, composite sync, the 640-wide mode, MONO, the link's clock hold against a model of the RP2354B's sender, that a write to LINKDATA changes nothing, DUART cycles in a row, and every audio pulse. Lint, the three simulations, both fits and the pin check pass. Open items in `hdl/STATUS.md` **The audio input is in CPLD2 (2026-11-29), test 10c.** |
| BASIC (`../polybasic`) | **revision 2 build on C:** (done in that tree, 2026-11-28): a colour number is the screen's byte, `HSL()`, sound as samples. It draws only in the 320-wide mode: started from `mode 640`, a drawing statement gives NOT AVAILABLE ERROR (it does not call `sys_video_mode`); 640 in BASIC is to come in that tree |
| documents | `README.md`, `emu/README.md`, `hdl/README.md`, `hdl/STATUS.md`, `docs/architecture.md` and this file are current. **`docs/users-guide/` describes revision 2 (2026-11-28):** colours, sound, the two console widths, margins, BASIC's `HSL`, every screen captured again through the emulator's `--screenshot`; 132 pages with `record`, the audio input, `demo`, the mouse and `paint` in it; and from 2026-12-05 a USB keyboard and mouse and the HDMI socket in place of the PS/2 sockets (what you need, connecting up, `info`, the keys' repeat, the chapter on the sockets, the registers, the glossary), every screen captured again. Its board drawing, socket tables and pinouts, the case, and the chapter on changing the ROM chips still show the rev C3 board, because revision 2's board is not drawn (the imprint and a note under the drawing say so). **`docs/programmers-guide.md`, `fw/README.md` and `sdk/README.md` describe revision 2 (2026-11-29):** gone through from top to bottom against the spec and the sources, every example program built and run in the emulator, the figures measured again there (the guide marks the few kept from rev C3), with the audio input, calls 42 to 46, both console widths and the margins; **and the link (2026-12-05):** the keyboard and mouse sections, the registers and interrupts, with the two example programs that read keys and the mouse run again and the figures that changed measured again. `docs/atf15xx.md` (its examples and counts) still describes rev C3 |
| `kicad/`, `enclosure/` | **the schematic is revision 2 (2026-11-29); the board and the case are rev C3.** `kicad/board.py` describes revision 2's circuit as far as it is drawn (clock, CPU part, the video network and follower, the audio divider, the audio input) with its values read from the spec, and `make -C kicad sch-board` passes ERC and the netlist check (313 nets). **The RP2354B is drawn (2026-12-05):** two sheets with the chip, its crystal and core regulator, four 74LVC541, the HDMI socket, two USB-A sockets with their power switches, and the 16-pin USB-C socket in place of the power-only one; which GPIO is which signal is the spec's `rp` table, from which `generated/rp_pins.h` is made for the chip's firmware (`kicad/README.md`, "The RP2354B's sheets", has what was chosen in drawing it). The PS/2 sockets are out. **Placement has started (2026-12-08):** `kicad/placement.json` is revision 2's, with the connectors and the large parts where Brad agreed to try them and the composite jack's two notches in the outline, and `make -C kicad mock` makes a plate to print and try the parts on; the small parts are not settled, above all the RP2354B's (`kicad/README.md`, "Revision 2: first pass"). **Since 2026-12-09 the board is 190 mm wide**, with what the printed plate showed taken in, the HDMI pairs swapped to the socket's order in the spec, and a second 3.3 V regulator (U28) for the RP2354B on its own net, an island in the 5 V layer; the board passes the design rule check as placed, under the track rules decided that day (0.2 mm tracks, 0.15 mm clearance, 0.5 mm for the routed supplies; rev C3 had 0.2 and 0.2). Not done: the rest of the placement, routing, the footprint faults of section 1 that are a matter of layout, BOM and order files, `enclosure/` |

The SD card's slow mode needs no change after all: it clocks identification at about
25 kHz, so 16% faster is still far under 400 kHz.

### What the display shows (Brad, 2026-11-28; built)

A display hides some of the picture at its edges. Rev C3's bench display hid 18 pixels at
the left and 10 lines at the top, and the rev C3 branch put those numbers in the spec and
the console inside them. Revision 2's line is narrower (320 pixels are 85% of it), which
should end the loss at the sides, but its vertical timing is the same, so the same display
would still hide the top lines. Only the person in front of the display can see how much,
so on `main` it is a setting.

* **One rectangle, kept by the BIOS.** The console is BIOS code and has to obey the
  rectangle, so the BIOS holds it; programs read it. A separate copy for programs (an
  environment variable was considered, with a general `getenv`) would be a second home for
  one fact, wrong after every change of video mode. No environment was added.
* **Units** are those of the 320 x 240 page whatever the mode: 1/320 of the picture's
  width and 1/240 of its height. `sys_video_safe` (42) returns x, y, width and height in
  them. The SDK's `video_safe_pixels()` turns them into pixels of the mode in use, from
  what `sys_video_info` reports, so it needs no change when the 640-wide mode arrives.
* **`sys_set_video_safe` (43)** sets it; `margin left top right bottom` in the monitor is
  the command, as `date` is to the clock, and `margin` alone shows it. Nothing keeps it
  over a reset but a line in `AUTOEXEC.CMD`; the spec's `video.safe_area` is what the BIOS
  starts with (the whole page). Any pixels are accepted that leave 242 x 200.
* **The console takes whole cells, centred** in the rectangle (the first cell on an even
  pixel, because it writes words), and repaints from its copy of the text when the
  rectangle changes. `sys_con_layout` (44) says where cell (0, 0) is and how big a cell
  is, for a program that draws text in the console's place: the editor.
* **Programs that only print** (`printf`, `sys_write`, `sys_con_info`) need to know none
  of this. Programs that write the frame buffer ask.
* Monitor texts were made to fit 50 columns (help, the unknown-command message, the date
  prompt, the fault report), and the two README.TXT files and GREET.CMD were reflowed, as
  on the rev C3 branch.
* The emulator cannot ask the BIOS where the console is, so `--text-dump` tries every place
  a grid of cells can start and takes the one with the most characters on it.
* Revision 2 programs are not required to run on rev C3 (Brad): the calls have the same
  number as rev C3's `sys_video_safe` by coincidence of order, not by promise.
* Not done: the guides and `fw/README.md` (which describe rev C3's fixed safe area on that
  branch and none here).

### Colours: programs write the screen's own byte (Brad, 2026-11-28; built)

Programs convert directly to the hue, saturation and luminance byte, and every
representation and handling of RGB332 is dropped from `main`: no RGB332 macro, no table
from RGB332, no file format in it.

* **One home for what a byte looks like.** `tools/gen.py` ("palette") states the model of
  an ideal NTSC set that `emu/video.c` used to hold, and writes `generated/palette.h`:
  `video_rgb`, the red, green and blue of each of the 256 bytes; `VIDEO_CHROMA_X256`, the
  size of a colour's chroma (0.30 of white); and `video_nearest`, the byte nearest to a
  given red, green and blue. The emulator draws from the table and computes nothing.
  Its picture did not change: screenshots of the console and of a page holding all 256
  bytes, in colour, with MONO and in the 640-wide mode, are byte for byte what they were
  (five PPM files compared before and after).
* **`bmp.c` dithers from the file's 24-bit colour to the byte**: Floyd-Steinberg in red,
  green and blue, the byte read from `video_nearest` with no search, the error taken
  against what `video_rgb` says the byte shows. No floating point. A raw screen file is
  76,800 page bytes. The host build of `bmpview` writes a PPM through the same table, and
  the emulator's screen and that PPM agree pixel for pixel on four pictures.
* **The nearest-colour table** has 19 steps of red, 35 of green and 11 of blue (7,315
  bytes), nearest by squared differences weighted 2 : 4 : 1. Green gets the steps and the
  weight because it is most of the luminance. Measured on three 320 x 240 pictures as the
  error of luminance left after a light blur: equal weights leave 2.2 to 2.3 of 255, these
  weights 1.3 to 1.4, with the error of colour the same (about 5.0); a search of the whole
  palette for every pixel would leave 1.2. The table runs one step past each end of
  0..255. Held to 0..255, a pale blue (224, 224, 255) came out plain grey: the first
  choice was a grey, the blue owed could only be asked for as "more than 255", and the
  table could not see it. With the extra step it comes out right.
* **Into reach first.** A coloured byte is its grey plus a chroma of one size in one of
  eight directions, so mixing bytes cannot give more saturation than the octagon those
  eight span, and a picture's strong colours are far outside. Error diffusion fed such a
  colour gives the nearest byte every time: flat patches of the wrong brightness with hard
  edges where a gradient should be. So each pixel is first moved straight towards its own
  grey until it is on the octagon: luminance and hue are kept, saturation gives way, and a
  colour already inside is not touched. Measured on 729 flat colours spread over the cube
  (host build): with the step the dithered patch has the luminance asked for within 0.4
  of 255 on average and 5 at worst; without it 4.6 and 28, and 65 of the patches are one
  flat byte.
* **Where the octagon is too generous.** The model cuts dark and bright colours off at
  black and white, and there the true reach is smaller. Worked out against the convex
  hull of the 144 distinct colours: over a 17-step grid of the cube, what the step leaves
  is 1 of 255 outside the hull on average and 16 at worst (dark reds near (128, 0, 0),
  pale blue-greens near (144, 255, 255)); those come out a little greyer than asked. The
  dither holds a colour and its error to the table's range, so what cannot be paid is
  dropped and not carried along the row.
* **Speed** (emulator, frames from the page flip to the finished picture, `bmpview` from
  the card; the emulator does not charge the slot wait of RAM cycles, so a board's times
  will be longer):

  | picture | before | after |
  |---|---|---|
  | 320 x 240, 24 bits, a photograph-like picture | 926 frames, 15.5 s | 727 frames, 12.1 s |
  | 320 x 240, 24 bits, a test card that is mostly out of reach | 927, 15.5 s | 758, 12.7 s |
  | 640 x 480, 24 bits, halved | 1983, 33.1 s | 2029, 33.9 s |
  | 200 x 150, 24 bits, enlarged | 818, 13.7 s | 820, 13.7 s |

  With the reach step added and nothing else changed the first picture took 1078 frames.
  The time came back from the dither's loop (one table read holds a value and gives its
  share of the index; 16-bit arithmetic; the loop compiled once for each direction; no
  division for a pixel) and from skipping the scaling passes when the picture is already
  the right width or height, which is why the pictures that are scaled gained nothing.
  Reading the file from the card is part of every figure: a raw screen, a third the size
  of the 320 x 240 pictures, takes 44 frames.
* **`plasma`** steps round the eight hues with three waves of luminance. Its rate is what
  it was: 179 frames in 717 ticks before and after, 4 VBLANKs a frame (5 if built `-Os`;
  the comment's "5" was rev C3's clock). Later the same day the blocks were made 3 lines
  high where they were 4 (Brad: the speed gained from the clock spent on more tiles): 80 x
  80 blocks at 5 VBLANKs a frame, 12 a second. Two lines high measures 6 VBLANKs.
* **`sstv`** builds its per-byte tables from `video_rgb`, so a receiver sees the colours
  the screen shows. Its test card is drawn in the new byte and the decoder's checks pass
  as they stand (bars within 5 of 255 where 40 is allowed).
* **The editor**: text as the console, white on deep blue; selection white on blue-green
  (luminance 6 of 15), cursor black on yellow (15), status line black on grey (10). With
  MONO the four are dark, mid grey, white and light grey.
* **Not known until a board exists.** All of this rests on the model. One thing the model
  cannot show: a pattern of luminance that repeats every two pixels is at the subcarrier
  frequency, and a colour set will show it as colour, as it will the 640-wide mode's
  patterns. Floyd-Steinberg makes such patterns in flat mid-tones. If it is ugly on a
  television the dither is the place to change (coarser patterns, or luminance error kept
  off the two-pixel period); MONO is free of it.
* Not done: `sdk/README.md`, the guides and `fw/README.md` (they still describe RGB332,
  the old colours and `bmpview`'s old times); the figure script
  `docs/users-guide/figures/diagrams.py`, which draws a guide figure from RGB332; BASIC.

### The monitor's `help` and `info` (Brad, 2026-11-28; built)

Both had become flat lists: `help` 22 lines in no order, with the memory commands first
and several commands to a line with no description; `info` ten lines of unrelated facts.

* **One table of commands** (`commands[]` in `fw/monitor.c`) now runs a command, lists it
  in `help` and offers it to Tab completion; there were three lists to keep in step.
* **`help`** prints six groups (Files, Programs, Screen, Machine, Debug, Tests) with the
  names of their commands, everyday ones first. `help GROUP` lists a group, a line for
  each command with its form and a few words; `help NAME` adds what is worth knowing about
  one command. Every line fits 50 columns.
* **`info`** is a label and a value on each line: BIOS version, ROM and its check, memory,
  the two drives (free space on C:), the screen and the margins, the clock, serial port A,
  the keyboard. `info hw` prints the registers and counters that used to be mixed in.
* **A pause at each screenful** for the commands that list things (`dir`, `cat`, `md`,
  `help`, `info`, `history`, `regs`, `sd`): a key goes on, ESC stops. Not in scripts, and
  not for programs.
* Tested by `tests/console/run.sh` (41 checks in all). The guide's chapter 3, appendix A
  and the reference card follow.

### The console in two widths (Brad, 2026-11-26; built 2026-11-28)

* The BIOS console starts 320 wide, in colour: 53 x 24 cells of the 6 x 10 font.
* `mode 640` in the monitor makes it 640 wide: **80 x 24 cells of an 8 x 10 font with
  strokes two pixels wide** (Brad: the 8-pixel font, not 106 columns of the 6-pixel one;
  the font is Schumacher Clean Bold from the X11 distribution, `fw/font8x10.h`, with its
  copyright notice). **640 sets MONO** (Brad), because 640-wide detail on a colour set
  turns to false colour; `mode 640 colour` leaves the burst on, and `mode 320 mono` gives
  sharp 320-wide text. `mode` alone shows the mode. It can go in AUTOEXEC.CMD.
* A program either asks which mode is on and works in it, or sets the one it needs. When
  it ends, the BIOS puts back the mode the `mode` command last set.

How the ten things the two modes complicate were settled:

1. **The same bytes mean different pictures.** The console repaints itself from its copy
   of the text when the mode changes. The copy is 80 columns wide whatever the mode, so
   when a program takes the screen 320 wide and gives it back, what was beyond column 53
   is still there; a line begun again from the left in the meantime loses its old tail.
   A program's own pictures are not converted.
2. **Programs that draw set the mode they draw in:** `plasma` and `bmpview` call
   `sys_video_mode(VIDEO_MODE_320)` (colour); the editor and `sstv` call the SDK's
   `video_use_320()`, which leaves 640 but keeps monochrome as the user set it. The rule
   has to go into the programmer's guide.
3. **The mode lives in the BIOS:** `sys_video_mode` (45) sets it and returns the one that
   was on; a negative argument only asks. A mode is VIDEO_MODE_HIRES and VIDEO_MODE_MONO
   added together. Programs must not write GPIO.HIRES or GPIO.MONO themselves.
4. **`video_info`** reports width 640 and 4 bits a pixel in the 640 mode, with 320 bytes a
   line as before. The structure did not grow: width and bits say which mode is on.
5. **No colour at 640.** The console shows the luminance of its two colours (15 on 1).
   The editor runs 320 wide for now and its highlights are told apart by luminance. The
   fault report prints through the console and so appears in whichever mode is on; that
   has not been tried with a real fault in the 640 mode.
6. **MONO goes with 640**, as above.
7. **Two renderers.** A cell is 6 bytes of the page at 320 and 4 at 640, and ten lines in
   both, so layout, scrolling, the margins and the clear are one piece of code counting in
   bytes and lines; only drawing a glyph differs (a long and a word at 320, two words at
   640). `sys_con_info` and `sys_con_layout` report the size and the cell in the mode in
   use; programs must not keep them across a change. The text copy grew by 648 bytes of
   BIOS RAM.
8. **Everything that reads the screen.** The emulator's `--text-dump` decodes the 640
   console too (it sees GPIO.HIRES). `--screenshot` already showed both modes. `sstv`
   sends the page 320 wide.
9. **BASIC,** and 640 in other programs and a drawing library: in other sessions (Brad).
10. **The guide:** being brought up to date now.

Tested: 18 host checks of the console in the 640 mode (707 in all) and
`tests/console/run.sh`, which drives `mode`, `margin`, `hello` and the editor through the
BIOS in the emulator (18 checks).

Each item says where its details live. The findings themselves stay in those files; this one
is the list.

### One video output: composite, with the color off for fine text (Brad, 2026-11-29)

**2026-12-04:** composite stays as decided here and is no longer the only output: HDMI
from an RP2350 is a second one (`docs/rp2350-proposal.md`). On HDMI the 640-wide mode is
exact, so the advice below about a monochrome monitor applies to composite alone.

Rev 2 has one video jack, composite. The S-video jack (J10) and everything behind it leave
the board, and the user's guide no longer describes one.

* **Why.** Every display the machine is likely to meet takes composite. Fine text is
  handled by the mode, not by a second output: VIDEO_MODE_MONO sends no burst and no
  chroma, so a color set stops decoding color and a monochrome monitor gets clean
  luminance. The display for the 640-wide mode is a monochrome composite monitor on the
  same jack (an Apple IIe monitor is in hand; the IIe's 80 columns have the same 14.318 MHz
  pixel rate).
* **What S-video would have cost:** 13 resistors, two transistors and the mini-DIN, with a
  footprint that was never checked on rev C3 and an output that was never tried.
* **Component (Y, Pb, Pr) was asked about and not taken.** It suits the pixel byte, because
  Pb and Pr are the cosine and sine of the hue as steady levels with no subcarrier, but
  eight hues need five levels on each, which is two three-state pins each: all four of
  CPLD2's spare pins, about 20 more resistors, three transistors and three jacks. These
  are estimates from the composite network; nothing was calculated or fitted. Some flat
  panels do not take a 240-line non-interlaced signal on their component input, and a set
  that mishandles it there usually does on composite too.
* **To see on displays before believing:** the 640-wide console on the monochrome monitor
  and on a color television with the burst off (whether a set widens its luminance
  bandwidth when it sees no burst differs from set to set); and a Commodore 1084S, whose
  "Video" jack is luminance alone when the monitor is switched to its separate
  luminance and chroma inputs, which may make it a sharp monochrome display for this.

## Open before anything else: what a rev 2 is for (raised 2026-11-24)

Rev C3 was a proof that a board can be designed this way. It has done that. A second board
needs a goal of its own, and the RP2350 proposal (rejected on 2026-11-29: "An RP2350 as the
board's peripheral adapter" below) sharpened the question: an RP2350
with external RAM can emulate the whole machine (`emu/` already does on a PC, with the same
68000 core that runs a Macintosh on this chip), on a bought board with DVI, USB host, SD
card and audio, with no board of ours at all. Speed against a real 12 MHz 68000 is not
measured; the chip has 520 KB of RAM of its own, so 1 MB needs the external RAM or a smaller
spec.

Three goals a rev 2 could have. They pull in different directions:

1. **The machine as an experience** (`docs/experience-plan.md`, the user's guide). The body
   does not matter; the cheapest one that anyone can buy is the emulated one. Rev C3 stays
   the reference machine and no rev 2 is needed.
2. **A real 68000 to own and give away.** The CPU, the bus and the chips in sockets are the
   point. Then rev 2 is rev C3 made right, with modern display and keyboard through an
   RP2350 because that is what a desk has today, and the 68000 is there because it is
   wanted there.
3. **A rehearsal for Griffin.** The same board through the hardened flow at the new
   fabricator; success is no bodge wire and in-circuit JTAG that works. New features are
   outside this goal.

Nothing below should be acted on until one of these is chosen. A port of the emulator to
the RP2350 is the cheapest way to find out how goal 1 feels.

**Answered in part (Brad, 2026-11-26):** after some days with the emulator, the machine has
the feel of the first home computers, "but beefier"; with an Apple //e in hand he would have
wished for this computer, and that is enough reason to put more time into a board. The
direction he likes is the one of old chips only ("No encoder chip" under Video): no
last-time-buy part, cheap to assemble, monochrome text, no moving false colour, and he
accepts the faster CPU clock. The goals above are left as written until he restates them.

**The RP2350 is out (Brad, 2026-11-29):** rejected "because of the purpose of the board". The
RP2350 in goal 2, and the port of the emulator to it in the last sentence above, go with it.

**Reopened as a proposal (Brad, 2026-11-30), and decided on 2026-12-04:** an RP2350 on the
board as an I/O device, for a second picture and sound output over HDMI and for a USB
keyboard and mouse, with the 68000, its bus, composite video and the audio jacks left as
they are. Brad: "That is enough for me to commit to the RP2350 as an I/O device for mouse
and keyboard and secondary A/V out and leave composite and mono audio output and mono
audio input on the board. This time everyone wins." It rests on bench tests of 2026-12-03
and 04 (picture and sound on six displays, a keyboard and a mouse on two ports). The
design and what is still open are in `docs/rp2350-proposal.md`, "What is to be built".
What stays rejected is the rest of what was rejected above: an RP2350 on the bus in the
68681's place, as the console, or running the emulator. Nothing below this section had
been changed to follow the decision when it was made: PS/2 in "Fixes rev 2 must have" and the
connectors, the parts list and the cost were as they had been. **2026-12-05:** the keyboard
and mouse path is built (the state table above; "The link is built" under "Room in CPLD2"),
and the places below that it overtakes carry a note with that date. The RP2354B's sheets
of the schematic were drawn the same day. The parts list, the cost and the connectors'
section below still do not have the RP2354B, its sockets or its buffers; `kicad/parts.json`
does.

## Constraints

* **Cost: under $100 for the boards**, counting the parts already in hand as free. The rev
  C3 order was $310.73 for two assembled boards (PCBs $103.27, parts $123.28, assembly
  $88.00; `kicad/ORDER.md`), so this needs real cuts. See "Cost" below. Restated by Brad
  on 2026-12-05: that order came to about $480 with shipping and tariffs, and the aim is
  two boards with their surface-mount parts on for $200.
* **Fabricator: probably JLCPCB.** `kicad/fab_export.py` already writes a JLCPCB BOM and
  placement file (`kicad/release/fab/other-m68k-jlcpcb-*.csv`); they have not been used for
  an order.
* **Every footprint checked against a real part or its drawing before ordering.** One
  footprint on rev C3 was wrong (J5). See "Footprint check".
* **Both CPLDs are nearly full** (CPLD1 111 of 128 macrocells with no pin left, CPLD2 123 of
  128 with six pins left; `hdl/README.md`). Anything that needs new logic or new CPLD pins
  has to make room first.

## 1. Fixes rev 2 must have

| # | item | what is wrong on rev C3 | where the detail is |
|---|---|---|---|
| 1 | J5 composite jack, pads | shell carries the video, centre is ground | `kicad/README.md`, "from video bring-up"; the footprint's pad numbers were swapped 2026-12-08, as the maker's drawing has them; to be checked with a meter on the first board |
| 2 | J5 composite jack, part | the jacks in hand have toes that overhang the board edge; another jack is to be chosen | `enclosure/README.md`, "First assembly" item 2; decided 2026-12-08 (Brad: "Just pick a part"): the same family, RCJ-044 for a yellow one, with the two notches in the board edge that its drawing asks for and rev C3's board lacked (`kicad/README.md`, "Library choices"); the notches are cut at the layout |
| 3 | J3 PS/2 footprint | (2026-12-04: no longer a fix for revision 2, which has no PS/2 socket; kept for the rev C3 board.) Drawn the same way as J5 and never checked; the keyboard does not respond yet. (J10, the S-video jack, was drawn the same way; it leaves the board: "One video output" above) | `kicad/README.md`; `hdl/STATUS.md`, "Open on the first rev C3 board" item 4 |
| 4 | JTAG TCK | in-circuit programming failed once CPLD1 was running; long unterminated trace | `kicad/README.md`, "from CPLD bring-up"; in the schematic 2026-12-08: 100 ohm in series with each JTAG signal, 10 k from TCK to ground, pads for a capacitor at the far chip (`kicad/README.md`, "JTAG header"); the short single run of TCK is for the layout |
| 5 | J7 JTAG header | ByteBlaster pinout does not suit the FT232H; wants GND, TCK, TDI, TDO, TMS in a row | same; done in the schematic 2026-12-08: one row of five in that order, inboard, the adapter standing in it on a right-angle socket |
| 6 | J9 analyzer header | wrong size, mirrored columns and ground on the wrong row for the analyzer in hand | done in the schematic 2026-12-08: two 2x16 sockets with the pins of the analyzer's own board file; "Debug header" below |
| 7 | scope grounds | one ground pad on the whole board; add wire-loop ground points in each area | same |
| 8 | J2 and J11 serial headers | cannot be reached inside the case | `kicad/README.md`, "from the first case assembly"; "Serial" below |
| 9 | J4 microSD | too far from the edge to latch or release a card through the wall | `enclosure/README.md`, "First assembly" item 4 |
| 10 | J6 audio jack | nose passes the board edge; the case opening is closed under it (a case change alone can fix this) | same, item 5 |
| 11 | case joining | lip has no lead-in, round openings trap connectors | same, item 1 (case only) |

Not board faults, but open on rev C3 and likely to shape rev 2 (all in `hdl/STATUS.md`,
"Open on the first rev C3 board"):

* **Cross-colour on text** over composite. See "Video" below.
* **Picture wider than the screen.** On the monitor used, the left edge is lost and the
  right edge shows no black, so it is cut on both sides. See "Video" below.
* **PS/2 keyboard silent.** Not investigated on the board. A likely cause was found on
  2026-11-27 and it is in the firmware, not the board: the keyboard waits for the host to
  answer its power-on code ("The keyboard has to be answered", under "Room in CPLD2").

Two faults found on rev C3 were in the CPLD images, not the board, and are fixed there
(`hdl/STATUS.md`): CPUCLK stopping during reset, and the DTACK enable the fitter built wrong.
Rev 2 needs nothing for them.

## 2. Changes under consideration

### Video

Three separate problems, which may have one answer or three.

* **Cross-colour.** Pixels are 6 MHz, so one-pixel strokes are 3 MHz luminance next to the
  3.58 MHz subcarrier, and the subcarrier is not locked to the line, so the false colour
  crawls. Options, cheapest first:
  1. A wider font or fewer columns for composite (firmware only; works on rev C3).
  2. Use S-video where the display has it (no change; J10 has to be verified first).
     Not taken: rev 2 has no S-video jack ("One video output" above).
  3. A luminance-only mode for text: a switch that feeds the composite jack from the
     AD724's LUMA output instead of COMP. One analog switch and one control line. A CPLD2
     pin is available; a soft switch or register bit has to be found for it.
  4. Suppress the colour burst from CPLD1 by changing the HSYNC width. No board change,
     but unproven: the datasheet does not give the width limits, and the chip's input clamp
     runs during the burst period.
  5. A subcarrier locked to the line rate, which stops the crawl but not the false colour.
     It needs the subcarrier derived from the system clock, so it goes with a new encoder.
* **Picture width.** The active line is 53.3 us and standard is 52.7 us, with nothing to
  spare for overscan. The pixel rate is fixed by the bus slot (two pixels per 333 ns), so
  the line cannot be made narrower without changing the timing contract in
  `docs/architecture.md`. The practical options are a margin in the console (firmware only)
  and, for a small shift, moving slots between the porches in `spec/board.json`.
* **The encoder itself.** The AD724 is on last-time-buy (DigiKey: 2027-07-29, about $25;
  `kicad/ORDER.md`). Alternatives: keep it and add the luma switch (small, known), or
  replace it with a circuit built from parts we control. A discrete encoder has to make the
  subcarrier, the burst and the two modulated colour-difference signals, and the CPLDs have
  almost no room to help, so it is a design project of its own with its own bring-up risk.
  In hand (2026-11-23): two AD724s not yet soldered, three bought in all. That covers two
  more boards, so rev 2 does not have to replace the encoder; whether it should depended on
  the RP2350 proposal (since rejected), which could have made composite the second output
  instead of the only one.

#### No encoder chip: the frame buffer holds hue, saturation and luminance (raised 2026-11-24)

The other direction from the RP2350: a board of old chips only, with the AD724 gone. An RGB
frame buffer needs a matrix and two modulators to become composite, which is what the AD724
is. A frame buffer that stores what composite carries needs almost nothing: luminance is a
resistor DAC, hue is the phase of a 3.58 MHz square wave and saturation is its size. The
Atari 400/800 worked this way (four bits of hue, four of luminance).

**Built and fitted (2026-11-26): the CPLD2 for this board exists and fits, with the 640-wide
mode in.** It was written as an experiment beside the rev C3 source (`hdl/rev2/`) and
became `hdl/cpld2_io.v` on 2026-11-27, when `hdl/` was converted ("State of `main`" above).

| CPLD2 | macrocells of 128 | flip-flops | foldbacks |
|---|---|---|---|
| released (RGB332, AD724) | 123 | 84 | 12 |
| PS/2 holding register removed | 115 | 76 | 11 |
| the same with hue, saturation, luminance, burst and composite sync | 118 | 82 | 31 |
| the same with the 640-wide mode | **121** | 83 | 29 |

Fitted with the Makefile's fitter flags and free pin placement, 58 of 64 pins. The chroma
logic cost three macrocells, not the nine to eleven estimated below. What made it small,
and where it differs from the bullets that follow (they are left as the record of the
reasoning):

* **The eight RGB pins become four luminance, three chroma and composite sync**, so the
  pin count does not change and the spare pins stay spare. The four flip-flops that held
  the top of the RGB byte now hold hue and saturation inside the chip.
* **Three chroma pins, not two**, through resistors of conductance a, b and a+b. Each pin
  either carries the square wave, carries its inverse, or stands still, in combinations
  that all have the same average: no colour is 1, 1, 0 with nothing toggling; burst is
  wave, inverse, wave (size 2a); colour is all three in step (size 2a + 2b). So turning
  colour on and off does not move the brightness, nothing has to be tri-stated or
  capacitor-coupled, and the ratio of colour to burst is chosen with two resistor values
  (a = b gives 2 to 1, about what 75% colour bars have). A fourth combination (size 2b) is
  unused and would be a second saturation level if the byte format gave it a bit.
* **The burst needs no counter of its own.** The audio counter already counts slots from
  the leading edge of HSYNC, and the standard puts the burst 19 subcarrier cycles after
  that edge. One flip-flop marks the first audio step of the line; the burst is that step
  from slot 19 to its end, ten cycles (the standard allows eight to ten). It is left out
  during VSYNC.
* **The burst is hue 0 and needs no multiplexer**, because a pixel is zero outside the
  active line. So hue code n leads the burst by n eighths of a cycle; which colour that is
  on a screen is not known until a television shows it.
* **The byte is H3 S1 L4** in this version. MONO (GPIO bit 2, stored but unused in the
  released chip) removes burst and chroma. HIRES (GPIO bit 5) selects 640 pixels of four
  bits; burst stays under MONO alone, so 640 wide with the burst on is there to try (a
  colour television will turn the grey patterns into false colour, as the Apple II did).
* **The audio step becomes 29 slots**: 228 slots do not divide by eight, and a step of 28
  would rotate the pattern nine times a line. Seven steps of 29 and one of 25.
* **Checked in simulation** (now `hdl/tb/tb_video.v`, CPLD2 alone on a short frame):
  luminance in both widths, the chroma pins against hue and saturation, eight hues an
  eighth of a cycle apart, ten burst cycles on every line but the VSYNC line and none in
  MONO, the chroma average constant, composite sync, eight audio steps a line, and the
  PS/2 clock held from the stop bit until PS2DATA is read. The testbench fails on each of
  four faults put in on purpose.
* **Not done, and what the result does not show:** `spec/board.json`, the emulator, the
  BIOS and the SDK (listed under "What it changes downstream" below); the resistor values;
  a timing report for the chip itself (the fitter gives none; the parts are the 7.5 ns
  grade and the clock period is 34.9 ns); and anything a television will say about
  square-wave chroma. Seven macrocells are left.

**The 28.636 MHz clock across the architecture (checked 2026-11-26).** The bus contract of
`docs/architecture.md` is written in fast-clock edges, so the new clock shortens every
interval by the same 16% and changes no schedule.

* **The whole-board testbench passes at the new clock.** Run from scratch copies with the
  clock period set to 34.92 ns: all 17 tests pass with the released chips, both with the
  CPU delays the testbench has today (55 ns clock to address and strobes, 20 ns DTACK
  setup: slower than a 12 MHz part's limits) and with those of a 16 MHz part. Measured:
  SRAM write pulse 69 ns (45 needed), data to end of write 94 ns (25 needed), flash write
  pulse 99 ns (40 needed), no bus contention, RAM cycles of 4, 5, 6 and 7 clocks by
  alignment as now, ROM cycles of 4 clocks at any alignment.
* **CPLD1 needs three constants, not new logic.** A 228-slot line with HSYNC from slot 180
  to 197 (front porch 20 slots, sync 17, back porch 31, picture centred) fits with the
  frozen pins at 112 of 128 macrocells (111 today); 106 with the PAL table removed. With
  that CPLD1 and the new CPLD2 together at the new clock, 15 of the 17 tests pass, the
  frame test among them. The two that fail are the testbench's own numbers: the audio test
  samples every 24 slots (the step is now 29), and the PAL test meets one short line when
  it switches between a 228-slot and a 192-slot table (PAL goes in rev 2). The burst
  measured there: 10 cycles, starting 5.5 us after the leading edge of HSYNC and ending
  5.2 us before the picture.
* **Margins by arithmetic** (AS6C4008-55, 70 ns flash, 7.5 ns CPLD outputs, 68000 limits
  since confirmed in the manual: "From the data sheets" below): video fetch to CPLD2 37 ns; SRAM off the bus before the
  transceiver drives it, 15 to 23 ns; CPU read of RAM 30 to 35 ns; ROM read 67 ns or
  more, so **the 70 ns flash needs no wait state** (`docs/rev-c.md` called it marginal;
  that is not borne out); DTACK to the CPU 25 ns. The tightest is AS reaching CPLD1 before
  the decision edge E4: 22 ns with a 12.5 MHz part's limit and 32 ns with a 16 MHz
  part's, less the CPLD's set-up time (36 ns today). A cycle that misses is served in the
  next slot, as now.
* **The CPU** runs at 14.318 MHz with a 69.8 ns clock, both halves 34.9 ns. A 12.5 MHz part
  (80 ns minimum) is outside its rating by 15%; the board's bus margins would suit it, but
  its inside speed is its own. Brad has 16 MHz 68HC000s in DIP-64 in hand (seen
  2026-11-26), so the part is not an open item for his boards.
* **The 68681** answers with its own DTACK, so its cycles stretch as they need to; its
  crystal, the baud rates and the paddle timer do not change. Two limits to read in its
  data sheet at the shorter cycle: how soon it lets go of DTACK after chip select ends
  (the 16 MHz CPU allows 110 ns, the 12.5 MHz one 150), and the shortest gap it accepts
  between two selects. **Read on 2026-11-27: see "From the data sheets" below; both are
  tight, and the second needs a change in CPLD1.**
* **From the data sheets (2026-11-27;** `MC68000UM` ninth edition section 10, the MC68681
  sheet of September 1985, the ATF1508AS sheet DS20006682A, all in `~/Downloads`).
  *The 68000 figures used from memory were right.* 16 MHz column: address valid 30 ns
  after clock low (#6), strobes 3 to 30 ns after their edge (#9, #12), write data 30 ns
  (#23), data-in set-up 5 ns (#27), DTACK to be gone within 110 ns of AS (#28), data held
  15 ns after the strobes on a write (#25). Asynchronous set-up (#47) is printed as 5 ns in
  two of the manual's tables and 10 ns in the third; the margins below take 10. The clock:
  the 16 MHz column allows a cycle of 60 to 125 ns and each half 27 to 62.5 ns, so 69.84
  and 34.92 ns are inside; the 12.5 MHz column wants 80 ns and 35 ns, so that part is
  outside on both counts, as said. The manual has no table for the MC68HC000 by name; the
  "16 MHz" column is taken to be it. It says the clock "should not be gated off at any
  time" and shows it running through reset, which is the rule rev C3 broke at first.
  *The CPLDs have room in time.* -7 grade: 6 ns of set-up at a pin, 4.5 ns from clock to
  pin (the fits have fast outputs on, and the macrocells are not in the reduced-power mode
  that would add 10 ns a stage), 8 ns from register to register, about 12 ns through a
  foldback and 15 ns through a foldback and four cascades, against a 34.9 ns clock. The
  speed of the fitted logic is not an open item any more. AS reaching CPLD1 before the
  decision at E4, the tightest path: 69.8 - (4.5 to 7.5) - 30 - 6 = 26 ns or more.
  *The 68681 is the tight one.*
  1. **Gap between two chip selects: 90 ns wanted, about 78 ns given.** AS is high for a
     clock and a half less the spread of its edges: 104.8 - 30 + 3 = 78 ns at worst (the
     68000 promises only 60), and DUARTCS follows AS. It matters only when one DUART
     cycle follows another with no other cycle between: a `bset` or `or.b` on a DUART
     register, `movep`, or a move from one DUART register to another. The BIOS has an
     instruction fetch between its DUART accesses, so it has not been seen. Rev C3 is at
     the edge of the same limit (88 ns by the 12.5 MHz column). **Done in CPLD1
     (2026-11-27):** DUARTCS stays off until four fast clocks have passed since it was last
     on; three flip-flops. With the strobes at their limits the testbench measures selects
     117 and 137 ns apart where AS alone gave 58 and 78. On rev C3 the rule stands: no
     instruction that touches the DUART twice.
  2. **DTACK let go: up to 100 ns after chip select ends** (off the bus by 125), and the
     68000 wants it gone 110 ns after AS. With CPLD1's 7.5 ns between AS and DUARTCS that
     is 2.5 ns to spare by the worst figures; CPLD1 drives DTACK high itself one fast
     clock after AS, which helps. At 12 MHz the allowance was 150 ns.
  3. The sheet gives no time from chip select to DTACK; it comes about one of the 68681's
     own clock periods (271 ns) after the select is seen, as the testbench's stub has it.
  4. Change-of-state detection is on IP0 to IP3 only, and the inputs have no pull-ups of
     their own, as assumed for the audio input (IP5). The receiver samples on the rising
     edge of an external clock.
* **Video timing** becomes 15,700 Hz and 59.92 Hz with 262 lines (15,707 and 59.95 now),
  the same as the Apple II if memory serves. Sync is 4.75 us; the burst starts 19 cycles
  after its leading edge, which is the standard's figure.
* **Audio:** one byte per line still, at 15,700 Hz. (As first converted: eight steps a
  line, seven of 29 slots and one of 25. Since 2026-11-28 the byte is a sample and the pin
  carries a pulse of that width: "Audio: a pulse of variable width" below.)
* **Software that assumes 12 MHz in a number of its own** (the rest follows
  `CPU_CLOCK_HZ` and the line constants from the spec): `delay_loops` and `delay_us`
  (18 clocks a loop, "2/3 of a loop per microsecond"), which would run 16% short; the SD
  card's slow mode, which keeps identification under 400 kHz with a count of 10-clock
  loops; the flash poll limits (30 times over, so safe, but stated for 12 MHz);
  `newlib_shim.c`, which divides `CPU_CLOCK_HZ` by a million for microseconds (exact at
  12 MHz, 2% wrong at 14,318,180 and able to return more than 999,999); the 15,707 in
  `pdm.h`, `tune.c`, `sdplay.c` and `abench.c`; and the emulator's tests. The CPU clock is
  also no longer a whole number of hertz (14,318,181.8).

**Enabling 12 MHz parts (asked 2026-11-26; Brad has 16 MHz 68HC000s and 68010s in hand).**
The constraint underneath: with eight bits a pixel, one video fetch and one CPU access in
every slot, a slot shows two pixels and gives the CPU four clocks. 320 pixels inside a
television's picture need a slot of 294 ns or less, and four clocks in 294 ns is 13.6 MHz.
A 12.5 MHz part (80 ns a clock) cannot have all of that, so one thing has to give. By
arithmetic on the slot edges; none of this is built.

| way | CPU | RAM cycle | what it gives up |
|---|---|---|---|
| as designed, 16 MHz part | 14.318 MHz | 279 ns | the 12 MHz parts |
| a second CPLD1 image that divides by 4 | 7.159 MHz | 559 ns (2 slots) | half the speed; nothing on the board, nothing in the video |
| the same dividing by 3 (already set aside on 2026-11-24; here for completeness) | 9.545 MHz | 559 ns on average | as above, and it buys little: see the note under the table |
| a 21.477 MHz oscillator (6 x subcarrier), divide by 2 | 10.74 MHz | 372 ns | 320 pixels: the picture becomes 256 wide (512 in the wide mode), six hues instead of eight, a phase counter of its own in CPLD2 (the slot is no longer one subcarrier cycle), a 171-slot line |
| a 12 MHz part run at 14.318 MHz | 14.318 MHz | 279 ns | the rating, by 15%. The board's bus margins suit a 12.5 MHz part's strobes (the testbench passes with slower ones); its inside speed is untested |

* **Why dividing by 3 is not worth it** (the conclusion of 2026-11-24, worked through).
  *The clock.* A CPU clock of three fast clocks made on one edge is high for one and low
  for two, or the reverse: 34.92 ns and 69.84 ns. The 12.5 MHz part wants at least 35 ns
  each way (from memory of the data sheet), so the short half is 0.08 ns under. An even
  52.4 ns each way needs a flip-flop on the falling edge as well, which breaks the
  one-clock rule these chips are written to (`docs/atf15xx.md`) and makes the oscillator's
  duty cycle matter. *The RAM cycles.* A bus cycle is at least 4 CPU clocks, 12 fast
  clocks, a slot and a half, and it needs the CPU half of a slot for its data. The data is
  good from about E6.4 to E1.2, and CPU clock edges land on every third fast clock, so
  three of the eight phases work (E7, E0, E1). Following one cycle straight into the next,
  the data edges come 18, 15 and 15 fast clocks apart, over and over: three RAM cycles in
  six slots, two slots each on average, **the same 559 ns as dividing by 4**, bought with
  three DTACK cases in CPLD1 where there is one. *What is faster:* ROM cycles (4 clocks,
  419 ns against 559) and the clocks an instruction spends inside the CPU, some of which
  is then lost waiting for the next slot. Programs run from RAM, so they gain little; the
  BIOS, which runs from ROM, gains more. None of it measured.
* **Dividing by 4 is the one that costs no hardware.** Same board, same oscillator, same
  CPLD2 and video; CPLD1 is programmed to match the CPU that is fitted. The CPU clock has
  to rise at E1 and E5 (not E0 and E4), so that DTACK is taken at E3 and the data at E7,
  where the RAM's CPU half ends as it does now; CPLD1 decides at E2 instead of E4. A cycle
  is then exactly two slots, and the CPU half of the first one goes unused. It is the
  Amiga's arrangement (7.16 MHz from 28.636) and it also admits 8 and 10 MHz parts.
* **What half speed breaks is software written to the line.** A line is 456 CPU clocks
  instead of 912. The audio interrupt takes 242 of them (53%, against 27% at 14.3 MHz and
  32% on rev C3), `pdm.h` promises a program about 450 clocks a sample for synthesis, and
  `sdplay` and `sstv` are sized the same way. So the slow image would run the monitor,
  BASIC and most programs, and not the ones that make sound while doing something else.
  The BIOS also has to learn its speed (time a loop against one frame at boot), because
  `CPU_CLOCK_HZ` is a constant today.
* **Decided (Brad, 2026-11-26):** the board is designed for 14.318 MHz and 16 MHz parts,
  which he has. A divide-by-4 CPLD1 image is made only if 12.5 MHz parts ever have to
  ship in number, which he thinks very unlikely. Dividing by 3 is dropped: the added
  complexity in CPLD1 is not wanted for a weak gain. The 21.477 MHz machine is not
  pursued. Trying a 12 MHz part at full speed on the bench stays a curiosity.
* **A 68010** fits the socket and the bus, but it is different to software: `move sr,` is
  privileged, exception frames carry a format word (the fault screen and any handler that
  walks the frame), and there is a vector base register. The BIOS has not been read for
  these.

**What it changes downstream**, in the order of CLAUDE.md's table. Nothing here is started.

| layer | what has to change |
|---|---|
| `spec/board.json` | oscillator, CPU clock and CPU part; pixel format and description; the encoder entry; NTSC line timing (912 clocks: 640 active, 80 front, 68 sync, 124 back); PAL timing, the PAL soft switch and the PALJMP bit go; GPIO bits MONO and HIRES; PS2DATA (clock held until read); AUDIO (29-slot steps); a system call to set the video mode; revision |
| `tools/gen.py`, `generated/` | whatever names RGB332 or PAL; `HARDWARE.md` |
| `hdl/` | (done 2026-11-27) CPLD1 constants and PAL removal; `rev2/cpld2_io.v` becomes the source, with a pin block for the new board; the whole-board testbench (pixel monitor on luminance and chroma, audio step, PS/2 hold, no PAL test) |
| `emu/` | a table from the hue/saturation/luminance byte to screen colours (from a model of the resistors and an NTSC decoder; the true colours are not known until a television shows them); MONO; the 640-wide mode; the audio step; the hard-coded rates in its tests. Its PS/2 model already waits for the read |
| `fw/` | console colours and the fault screen (RGB332 bytes today); a 640-wide console renderer and the mode switch; the GPIO shadow; the delays and SD slow mode above; the PAL path in `clock.c` and `main.c`; nothing in the PS/2 handler |
| `sdk/` | (colours done 2026-11-28) the colour constants and macros; `bmp.c` (it dithers to RGB332: it needs a nearest-colour table for the new byte); `sstv` (its tables are per RGB332 channel); `plasma`, `bmpview`, `edit_ui`; `pdm` weights and rates; `newlib_shim.c` |
| BASIC (`../polybasic`) | colour numbers and any statement that takes one |
| the user's guide | every captured screen (the colours change), the colour chapter, timings and rates quoted, the board tour and pinouts, the quick-reference card |
| other documents | `docs/architecture.md` (clock, margins, video, emulator model), `docs/programmers-guide.md`, `fw/README.md`, `sdk/README.md`, `emu/README.md`, `hdl/README.md` |
| `kicad/`, `enclosure/` | the audio divider's lower resistor, 2.2 k to 4.7 k; the oscillator; the CPU part; the AD724, its crystal and its RGB resistors out; the luminance, chroma and sync resistors and the output transistor in; the S-video jack J10 and its parts out ("One video output"); the items of section 1; the audio input if it is taken; BOM and order files. (The schematic has all of these but the items of section 1 as of 2026-11-29; the board has none.) |

The order that keeps every step testable: spec and generator, then the emulator (so there
is a screen to look at), then the BIOS console, then the SDK and the programs, then the
guide. The glue logic is ahead of all of them now.

* **It depends on a clock that is a multiple of the subcarrier**, as `docs/rev-c.md`
  ("Clocking") already proposed for other reasons. At 28.636 MHz (8 x Fsc) one bus slot is
  one subcarrier cycle, so the slot phase the CPLDs already count is the subcarrier phase:
  eight hues, 45 degrees apart, from an adder of three bits. Pixels become 7.16 MHz, which
  makes the 320-pixel line 44.7 us (53.3 us now: this ends the overscan problem), and with
  a whole number of cycles per line (228) the false colour on text stands still.
* **Width at 7.16 MHz (asked 2026-11-26).** A pixel is 139.7 ns. The standard active line
  (52.66 us) holds 377 pixels, and standard blanking (10.9 us, 39 slots) leaves at most 189
  of the 228 slots, 378 pixels. A television hides some of that: 90% of the line is 339
  pixels and 80% is 302. 320 pixels is 85%, the width the Atari 400/800 and the Amiga used
  at this same pixel rate. 336 (56 columns of the 6-pixel font) is the widest that should
  show whole on most sets; 352 (58 columns) and 360 (60 columns) fill a modern display but
  lose their edges on some tube sets. Wider costs no CPU time (the video half of every slot
  is reserved already), 240 bytes per pixel of width for each page, and a change in
  everything that assumes 320. **Kept at 320 (Brad, 2026-11-26).**
* **A 640-wide mode for text (2026-11-26; wanted only if it is nearly free).** The pixel
  rates the slot allows are 7.16, 14.3 and 28.6 MHz, so 480 and 512 are not available; 512
  would be a narrower window of 640. The cheap form is 640 x 240 with four bits per pixel:
  the word fetched in each slot is shown as four nibbles on the luminance pins, sixteen
  greys, colour off. The fetch, the addresses and the page size are those of the 320 mode,
  so CPLD1 does not change. Measured on a scratch copy of CPLD2 with the PS/2 holding
  register removed: 115 macrocells become 118, **three** for the mode bit and the nibble
  shift. One bit per pixel is the dearer form (CPLD1 would fetch every fourth slot, and
  two colour registers are eight macrocells). It is in the fitted chip ("Built and
  fitted" above) and still costs three. To see on a display before believing: one-pixel strokes are 7.16 MHz, which a
  monochrome monitor shows and a television's composite
  input blurs (the Apple IIe's 80 columns had this pixel rate and this problem). The
  console needs a second renderer in the BIOS. The display for it is what the IIe's was: a
  monochrome composite monitor on the same jack, with a television for colour. Monitors of
  that kind were ordinary catalogue items by 1983 and were sold on bandwidths well above
  7 MHz (Apple's Monitor II and III, Amdek, Zenith, Sanyo; 15 to 20 MHz is the figure
  remembered, not checked), and they show grey levels as brightness. A monitor found today
  should be tried with a 14.3 MHz pattern before the mode is counted on.
* **The cost of that clock** is the one rev-c.md names: the CPU runs at 14.318 MHz and needs
  a 16 MHz part. (rev-c.md also expected a wait state for the 70 ns flash; the check above
  finds none is needed.) The 12 MHz CPUs in hand are not rated for it. An alternative that keeps them: 21.477 MHz (6 x Fsc), CPU at 10.7 MHz, six
  hues 60 degrees apart, pixels at 5.37 MHz, so the picture has to shrink to about 256
  pixels wide to fit the screen. Both change every timing number in the spec.
* **Dividing 28.636 MHz by 3 for the CPU (9.545 MHz) does not buy what it seems to.** RAM
  and I/O cycles are paced by the slot, and a slot of 8 fast clocks is 2.67 CPU clocks. A
  bus cycle needs at least 4 CPU clocks (1.5 slots) and has to end at the same point of a
  slot each time, so every RAM cycle takes two slots, 559 ns, exactly as it would with the
  clock divided by 4 (7.16 MHz); it is 333 ns today and would be 279 ns at 14.318 MHz. Only
  ROM cycles and the clocks an instruction spends inside the CPU run faster. It also costs
  a divider that uses both clock edges (a plain one gives 34.9 ns pulses against a 35 ns
  minimum for the 12 MHz part, from memory of the datasheet) and three times the DTACK
  cases in CPLD1. Making it pay needs a slot of 6 fast clocks (two CPU clocks, RAM cycle
  419 ns) with video fetching in three slots of every four, which is a new timing contract.
* **The burst** is the chroma square wave at a fixed phase and a fixed small size, switched
  on for nine cycles of the back porch. It belongs on the chroma pins, as a pixel of fixed
  hue that CPLD2 inserts during blanking; the smaller chroma resistor is chosen so that pin
  alone gives the burst's size. CPLD2 sees HSYNC already and needs a four-bit counter from
  its trailing edge for the window. A register bit that holds the window off is the colour
  killer.
* **The resistors and the output stage (2026-11-27, by calculation; not built).** The
  values are in `spec/board.json` (`video.dac`); `tools/gen.py` works the levels out from
  them, checks them, and prints the table in `generated/HARDWARE.md`; the emulator's grey
  scale and saturation come from the same numbers.

  ```
  LUMA3 --3.0k--+
  LUMA2 --6.2k--+                         +5 V
  LUMA1 --12k---+                           |
  LUMA0 --24k---+           +5 V          collector
  CSYNC --3.9k--+             |        |/
  CHROMA0 -10k--+--- node ---4.3k   ---|   NPN (high gain: BC847C)
  CHROMA1 -20k--+     |                |\
  CHROMA2 -6.8k-+    3.6k                emitter ---75---(220 uF)--- jack
                      |                    |
                     GND                  470
                                           |
                                          GND
  ```

  *How it is sized.* Each pin is a resistor into one node, so the node is a weighted
  mean of the pins, of +5 V and of ground. The weights are ratios of what a television
  wants: white 714 mV above blanking, sync 286 mV below, a burst of 40 IRE peak to peak.
  The burst is a square wave and a set keeps only its fundamental, which is 4/pi as
  large, so the square wave is made 31 IRE. The two resistors to +5 V and ground set the
  size (so that white is 714 mV after the 75 ohm series resistor and the 75 ohm load
  have halved it) and lift the node above the transistor's base-emitter drop.

  | at a 75 ohm load | computed | wanted |
  |---|---|---|
  | sync | 297 mV | 286 |
  | white above blanking | 718 mV | 714 |
  | burst | 41 IRE | 40 |
  | colour against burst | 1.49 | a choice: see below |
  | colour switched on moves the luminance | 0.24 IRE | 0 |
  | sync tip, blanking, white | 0.19, 0.49, 1.21 V | |

  *What it rests on.* The CPLD's output-high level. The data sheet promises only 2.4 V at
  4 mA; its curve of source current against voltage (figure 3-7) runs out just under 4 V
  with a 5 V supply, which is what a pull-up that is a source follower does, so 3.9 V is
  assumed. Such an output sags as it sources current, which would bend the grey scale, so
  the resistors are in the kilohms (no pin gives more than 1 mA). **Measure a pin's high
  level on a programmed chip, lightly loaded, before buying resistors:** if it is not 3.9 V
  only the 3.6k and the 4.3k change. The rev C3 notes assumed 5 V and guessed a 5 to 10%
  loss; by this curve, and with the heavier load there, it was 20% or more.
  *The transistor.* The node is 594 ohms, and the follower's base current comes through
  it: with a gain of 100 (2N3904) white is compressed about 5%, with 400 (BC847C) about 1%.
  *Saturation is one resistor.* The ratio of colour to burst is 1 + a/b in conductances
  (10k and 20k give 1.5). A set scales by the burst, so this ratio is the saturation. At
  1.5 a colour on white reaches 131 IRE and a colour on black dips to -31 IRE; the
  standard 100% colour bars reach 131 and -23, so the brightest case is theirs, and a
  colour at luminance 2 or more stays inside the bars' low limit too. With 10k for both
  (ratio 2, what the emulator showed until today) colours are stronger and a colour on
  black reaches the sync tip level, which some sets' sync separators may not forgive.
  The emulator now shows 1.5. Changing CHROMA1 means changing CHROMA2 to the parallel of
  the other two, or the picture's brightness moves with colour.
  *The 220 uF* is for sets that want no DC; the levels are low enough to try without it.
  *Not designed:* a small capacitor at the node if the square edges need softening (27 pF
  gives 10 MHz; the 640-wide mode needs 7). S-video would be the same sums made twice
  (luminance and sync into one node, the three chroma pins into another, a follower
  each), 13 more resistors and two transistors; it is not made ("One video output" above).
  *The risk no calculation covers:* the television. Square-wave chroma, a burst made of a
  square wave, and colour that dips below black are all things sets differ on.
* **What the board carries:** four luminance pins, two chroma pins and composite sync, all
  from CPLD2 (it drives eight RGB pins today, has six spare, and already receives HSYNC and
  VSYNC from CPLD1, which has no pin to spare), about a dozen resistors and a transistor
  for the 75 ohm output. No crystal, no encoder.
* **The format is CPLD logic, not board.** With those pins the byte can be H3 S1 L4, H3 S2 L3
  or H2 S2 L4, chosen by looking at a television. Luminance deserves the bits: a television
  blurs colour over about four pixels, so software can get in-between hues and saturations
  by alternating neighbouring pixels, which it cannot do invisibly with brightness. A
  register bit that drops the burst gives sharp monochrome text for nothing.
* **What is lost:** RGB332 for software (`bmpview`, `sstv` and the emulator need a table;
  BASIC and the guide change), the AD724's filtering (square-wave chroma, more dot pattern
  on fine detail), exact colours (they depend on resistors and the television), and PAL.
* **Room in CPLD2.** The chroma logic, the burst window and composite sync are estimated at
  nine to eleven macrocells; the chip has five free (123 of 128). Measured on 2026-11-24 by
  fitting scratch copies of `hdl/cpld2_io.v` with free pin placement (the unchanged copy
  gives 123, as the real fit does):

  | change | macrocells | saved | what it costs |
  |---|---|---|---|
  | none | 123 | | |
  | PS/2: drop the holding register; read the shifter, and hold the keyboard's clock low while a byte waits (the keyboard's own flow control) | 115 | 8 | nothing on the board; a small driver change |
  | audio: the shifter and its counter go; the pin becomes a write strobe for a 74HC574 latch with a resistor ladder | 107 | 16 | one chip and resistors; reverses the choice of PDM made on 2026-10-22; the SDK's PDM tables go |
  | PS/2 receiver removed entirely | 94 | 29 | the receiver has to live somewhere else: possibly DUART channel B clocked by the keyboard (the frame is 8 data bits, odd parity, one stop bit, which a UART can take; the 68681's external clock input and its sampling edge are to be checked in the datasheet), which uses up the free serial port and moves a joystick line |
  | pixel registers out, to two 74HC574 latches on the data bus | 115 | 8 | two chips; the least return |

  **Picked (2026-11-24), on condition that the keyboard stays reliable: the first row.**
  What is known: holding the clock low is the protocol's own way for the host to make a
  keyboard wait, the keyboard has to keep its bytes until the clock is released, and a hold
  that starts after the falling edge of the eleventh clock (ours does; it cannot start
  earlier) is not an abort. The BIOS reads PS2DATA once per interrupt, and the emulator
  already delivers a byte only when the last one has been read. (This paragraph said the BIOS
  never transmits to the keyboard and so needs no change. That was wrong for Brad's
  keyboard: see "The keyboard has to be answered" below.) It is better than today in one way: a byte that is not read
  within a millisecond is overwritten by the next now (interrupts are masked for about
  100 ms during a flash write), and would wait in the keyboard instead. What is not known:
  whether every keyboard treats a clock still low at the end of the stop bit as complete. One
  that does not would send the byte again, which shows as doubled keys at once. It can be
  tried on rev C3 with a CPLD2 image and no board change, but only after the PS/2 fault on
  that board is found with the present image. If a keyboard misbehaves, the fallback is one
  flip-flop that starts the hold after the clock has risen (seven saved, not eight).

  The first is enough by itself and needs no part. The first two together leave about 29
  free. CPLD1 has 17 free macrocells but no free pin, so it cannot take any of this.
* **The keyboard has to be answered (Brad, 2026-11-27; done in the BIOS and the emulator).**
  His keyboard sends its power-on code, 0xAA, until the host responds, and nothing else
  until then. The Griffin firmware (`../griffin/firmware/rom.cpp`, `process_ps2_inputs`)
  answers every 0xAA with the set-LEDs command and its data byte, 0xED 0x00, through a
  transmitter in its CPLD. This board has no transmitter and no room for one, so the BIOS
  sends the two bytes by driving the lines through GPIO (`fw/kbd.c`; `fw/README.md`,
  "Keyboard"). What that meets in CPLD2: the receiver takes the host's frame for one from
  the keyboard, sets PS2RDY and PS2ERR at the eleventh clock and holds the clock, so the
  sender reads PS2DATA to let it go. Checked three ways: the whole-board testbench runs the
  sequence against CPLD2 (the keyboard model gets the byte, the receiver does what is
  described, the reply arrives after); the emulator's keyboard now behaves like his (0xAA
  every second and no keys until spoken to), so every test that types depends on the
  answer, and with the answer taken out of the BIOS no key arrives; and the BIOS's `info`
  counts answers and failed frames. Not checked: a real keyboard. The cost is interrupts
  masked for 1.2 ms per byte, twice, when a keyboard powers up.
  **This may be why the keyboard is silent on the rev C3 board** (section 1): that BIOS
  never transmits, and this keyboard would send nothing but 0xAA. The driver does not
  depend on the board revision (the rev C3 chip has the same GPIO and INTSTAT bits and no
  clock hold, and reading PS2DATA after the frame is right there too), and it is on the
  branch `rev-c3-bringup` to be tried; the jack's footprint is still unchecked.
* **Parity is checked by the host (Brad, 2026-11-27; done).** CPLD2 no longer checks the
  parity of a PS/2 frame. PS2DATA bit 8 is the parity bit as received, PS2ERR means only
  that the stop bit was not 1, and the BIOS's interrupt handler checks for an odd number
  of ones and drops and counts a frame without it. Fitted with the pins kept: **121 ->
  119 macrocells**. The ID register's revision byte tells the forms apart: 2 is the rev
  C3 chip as built, 3 the rev C3 chip with parity left to the host, 4 this board.
  **Both this and the answer to the keyboard are also on the branch `rev-c3-bringup`**
  (commit 39248b5), so that they can be tried on the board that exists: its CPLD2 becomes
  glue revision 3 with every pin where it was (123 of 128, as before), and its BIOS asks
  the ID register which chip it has, so the BIOS can be changed before the chip or without
  it. Not yet programmed into the board.
* **A second PS/2 port, for a mouse (asked 2026-11-27; nothing decided).** Measured by
  fitting scratch copies of the converted `hdl/cpld2_io.v` (121 macrocells) with free
  placement. None of the two-port logic has been simulated.

  | CPLD2 | result |
  |---|---|
  | as converted (parity still checked in the chip, as in every row but the last) | 121 of 128, worst fan-in 34 of 40 |
  | PS/2 receiver removed | 108: the receiver is 13 macrocells and 20 flip-flops as the fitter counts it now |
  | a second receiver of its own | does not fit ("design is large") |
  | one receiver shared by two ports | does not fit (the fitter cannot group it), in three forms |
  | MA18..17 moved to CPLD1, nothing else | 119 |
  | MA18..17 moved to CPLD1, and the shared receiver | **127 of 128, fan-in 40 of 40**; 125 if software checks parity (the parity bit read in PS2DATA) |

  *The shared receiver:* one shifter and two pairs of pins. The port whose clock falls
  first owns the frame; the other port's clock is held low until the byte has been read,
  and a device stopped that way sends again (the protocol's rule; the PC's 8042 served its
  two ports with one receiver in the same way, from memory). INTSTAT gains a bit that says
  which port the byte came from and the levels of the second port's lines; GPIO gains its
  two drive bits. About eight macrocells.
  *Moving MA18..17 to CPLD1* is what makes it fit at all. CPLD1 takes them with free
  placement at 100 of 128 on the first pass, with two address inputs on its two
  input-only pins, which leaves CPLD1 with no pin of any kind spare.
  *What a mouse needs:* it sends nothing until the host has sent it a command (0xF4). The
  BIOS can transmit now (it has to, for the keyboard: above), so that part exists; with
  two ports the sender would need to know which one it is driving. A mouse then sends
  three bytes up to a hundred times a second, an interrupt each.
  *Measured again on 2026-11-27, after parity went to the host (CPLD2 at 119), looking for
  room.* "Sharing the receive register" is what the shared receiver already does: one
  shift register serves both ports. What helps is a different split between the chips.
  **CPLD1's slot counter can time the audio steps and the burst,** so CPLD2 needs no
  counter of its own: CPLD1 gains two outputs (a pulse in each slot where the audio
  shifter turns, and the burst window) on the pins freed by moving two address inputs to
  its input-only pins, and stays at 106 of 128. That use of CPLD1's last two pins is worth
  more than moving MA18..17 (which stay in CPLD2).

  | CPLD2, free placement | result |
  |---|---|
  | as committed | 119, 82 flip-flops, 36 foldbacks, fan-in 34 |
  | step and burst from CPLD1 | 118, 76 flip-flops, 7 foldbacks, fan-in 33 |
  | that, with the second port | **125, pass 1, 79 flip-flops, 7 foldbacks, fan-in 37** |
  | the same fitted again with its pins fixed, and with another ID value | fits, the same |
  | one more flip-flop (the fallback for the clock hold) with those pins fixed | **does not fit**; fits at 126 with the pins free |
  | without the new split: MA18..17 moved instead, second port | 124 to 125, fan-in 39 to 40, pass 2 |

  The macrocell count hardly moves because the fitter spends what is freed (foldbacks
  become cells), so the count understates the gain; fan-in and foldbacks show it. The
  second port costs about seven cells: two pins, their two output-enable terms, which
  flip-flop owns the frame, and a registered data input.
  *So: it fits, on the first pass and repeatably, and the chip is then nearly frozen.*
  One more flip-flop did not go in without moving pins, and once the board is drawn the
  pins cannot move. If the port is wanted, the clock-hold question (try it on rev C3)
  should be settled first, so that its flip-flop is in the design or known to be unneeded
  before the pins are fixed. None of the two-port logic or the new split has been
  simulated, and the BIOS, the emulator and the spec know nothing of a second port yet.

  **Built on 2026-11-27 (Brad: "commit, step 1, step 2").** The split and the second
  port are in `hdl/` and simulated; `hdl/README.md` has the mechanism and the tests.
  What changed from the scratch versions above:
  * A register bit for the host to hold the other port quiet (GPIO.PS2INH), with
    GPIO.PS2SEL choosing which port the two drive bits act on and INTSTAT shows. Without
    it a byte sent to one device could be cut across by the other. It took the place of
    the hardware's hold of the other port during a frame, which is not needed: a device
    that starts during the other's frame is stopped by the hold that follows it.
  * While the host holds port B, the receiver stays turned to port A. So a byte the BIOS
    sends to the keyboard goes through the receiver whole, as it did with one port, and
    one sent to the mouse with the keyboard held is not seen at all.
  * The clock pins are driven from flip-flops.
  * Final fits: **CPLD1 113 of 128** (pass 1, fan-in 36, every pin used including both
    input-only pins), **CPLD2 126 of 128** (pass 2 with its pins fixed, fan-in 36, four
    I/O spare). CPLD2 is full; the hold fallback would not go in as things are.
  * (The audio shifter this left in CPLD2 became a pulse generator on 2026-11-28, which
    took CPLD2 to 121 and CPLD1 to 115: "Audio: a pulse of variable width".)
  * Not done then: a mouse. The BIOS queued port B's bytes raw, the emulator had nothing
    on port B, and there was no driver and no system call. **Done on 2026-11-30:** "A
    mouse", below.

* **A mouse (Brad, 2026-11-30: "Let's get mouse integrated as first class"; built the same
  day).** What was agreed first, and why:
  * *Built on PS/2 port B now, in two layers.* The RP2350 proposal on the branch
    `claude/sleepy-mendel-qsb3ki` (not decided) would drop PS/2 and deliver the mouse as
    messages of the board's own. So the work is split at the system call: the calls, the
    SDK, a pointer, BASIC, the test program and the guide are the same either way, and
    what is below the call (`fw/mouse.c`'s start-up and report decoding, the emulator's
    PS/2 mouse) is what that proposal would replace, as it would replace `kbd.c`.
  * *A queue of reports, read two ways* (Brad asked whether the hardware layer should
    queue events or keep a current position, noting the value of a finer record for a
    paint program and the risk of overwhelming a 68000). The interrupt queues each report;
    `sys_mouse` adds up and empties the queue, for a program that only wants how far the
    mouse has gone; `sys_mouse_next` takes one report, for a program that wants the path
    and where on it a button changed. It cannot overwhelm anything: the BIOS sets the
    mouse to 60 reports a second, one a frame; the queue is 64 entries and a full one adds
    new reports into its newest entry, so the total movement is never lost; a program that
    does not care pays one call. Sixty and not the mouse's default hundred also because a
    four-byte report holds the shared receiver for about four milliseconds: 24 % of the
    time at 60, 40 % at 100.
  * *No pointer in the BIOS.* Position depends on the video mode and the safe area, and a
    pointer drawn at VBLANK would fight programs that write the frame buffer and flip
    pages. The program keeps the position and draws the pointer, with the graphics
    library's sprite.
  * *The wheel is asked for,* at the cost of a fourth byte a report.
  * *The monitor and the editor do not use the mouse.*

  What was built: `spec/board.json` (calls 50 and 51, `struct mouse`, the `MOUSE_*`
  constants; no register changes and nothing in `hdl/`); `fw/mouse.c`, with `ps2_send`
  taking a port; the emulator's mouse; `sdk/examples/mousetest.c` on C:; `tests/mouse` and
  host checks of the driver; the programmer's guide ("The mouse" in 1.4, "The second port:
  the mouse" in 2.9), the user's guide, the READMEs. Measured in the emulator: a mouse is
  ready 1.2 s after the BIOS starts; a moving one takes 1.7 % of the processor at 50
  four-byte reports a second, and one at rest nothing.

  Not known, for the board: whether mice accept CPLD2's hold of the clock after the stop
  bit; the sign of the wheel (the convention as remembered); and what a button pressed
  during a long stretch with interrupts masked (a flash write is 100 ms) does. A mouse
  held off that long keeps adding up its movement, I think, and can lose only a click, but
  that has not been read in a reference or tried. Rev C3 has one PS/2 port, so none of
  this can be tried before a revision 2 board except by putting a mouse in rev C3's
  keyboard socket with firmware made for the purpose.

  Still to come, in the sessions that own them: a pointer in the graphics library
  (`sdk/gfx.h`), the paint program, and mouse functions in BASIC (`../polybasic`).

  *2026-12-05:* everything from the two calls up stands as written here. What was below
  them is replaced: see the next point. The figures above (1.2 s, 1.7 %) and the three
  unknowns were the PS/2 mouse's and are not true of the machine now.

* **The link is built (2026-12-05), after the decision of 2026-12-04 for an RP2354B
  (`docs/rp2350-proposal.md`).** The keyboard and the mouse are USB devices on the RP2354B,
  and what they do reaches the 68000 as messages through this same receiver, which keeps
  its clock hold and loses everything that was there for PS/2 sockets.
  * *The messages* (Brad agreed to them as proposed, 2026-12-04; `spec/board.json`, `link`):
    a first byte with bit 7 set and the rest with it clear, so that a lost byte costs one
    message; KEY (two bytes: down or up, and the USB usage number), MOUSE (four: nine-bit X
    and Y, a five-bit wheel, three buttons), STATUS (three: keyboard, mouse, wheel, "I
    restarted", the firmware's version). The other way there is no wire: the BIOS writes a
    byte to LINKDATA, which CPLD2 ignores and the RP2354B hears on the bus, for the
    keyboard's lights and to ask for the status.
  * *CPLD2*: port B, the port flag, the four GPIO bits that drove PS/2 lines and INTSTAT's
    three PS/2 bits are out; the data wire is an input; the clock is held only while a
    byte waits; `pix[7:4]` are on pins 75, 76, 79 and 81 beside the luminance pins, for the
    RP2354B to capture. Fitted with every other pin kept: 125 of 128 macrocells as before,
    80 flip-flops against 86, 9 foldbacks against 27, fan-in 38 of 40, and no I/O pin
    spare (the trial of the day before gave 124; the same logic under other names).
  * *The BIOS* keeps the key codes programs read (`sys_key_event`): it makes scan code set
    2's numbers from the USB usage numbers by a table, so the editor, the paint program and
    anything on a card run unchanged. It makes the repeat of a held key itself (Brad,
    2026-12-04: "I think key repeat in the bios"): half a second, then twenty a second.
    Caps Lock was always the BIOS's, and now its light is too. `kbd.c` (the bit-banged
    sending, the answer to a keyboard's power-on code) and the PS/2 mouse's start-up and
    report decoding are gone; `mouse.c` is the queue.
  * *The emulator* models the RP2354B as the 68000 sees it and no longer a PS/2 keyboard
    and mouse.
  * *Measured in the emulator:* the prompt comes 228 frames after reset (225 before), 314
    with no keyboard, since the BIOS then waits a second and a half for one, and 239 with
    an RP2354B that says nothing; a moving mouse takes 1.5 % of the processor at 50 reports
    a second (a counting loop: 52,006 passes in two seconds against 52,773).
  * *Tested:* 884 host checks of the BIOS, 44 checks in `tests/mouse`, the emulator's own
    tests with a host test of its model, the glue logic's three simulations, and every
    other suite of `make check`.
  * *Not known:* anything about a board, since none exists. The RP2354B's firmware for this
    is not written (only the bench test of HDMI and USB, `rp2350/`), so the link has met
    the emulator's model and the testbench's and nothing else; which keyboards and mice its
    USB host will work with, how long they take to be found, and the sign it gives the
    wheel are that firmware's to settle. Two of the PS/2 mouse's unknowns are gone with it
    (the hold after the stop bit is now between two parts of the board's own; a click
    during a long masked stretch waits in the RP2354B).
  * *Not done:* the RP2354B's firmware; the capture of the picture and the sound; the
    board (its sheets of the schematic were drawn later the same day). The user's guide describes the HDMI socket and the USB
    sockets as the design has them, with nothing of them tried on a board; what it says of
    the power the board draws (up to 1 A) is from before the RP2354B and needs the sum.

  *Earlier reading (before parity moved and before the new split):* it fits, at the ceiling. 125 to 127 cells with a block at full fan-in leaves
  nothing for the next change (the one-flip-flop fallback for the clock hold, for one),
  and `docs/atf15xx.md` calls that state not shippable. To have it with room, about eight
  more macrocells would have to leave CPLD2, and the only blocks of that size are the
  audio shifter (16, kept on purpose) and the receiver itself. The serial mouse on DUART
  channel B costs nothing in the CPLDs.

### Serial

**Decided (Brad, 2026-11-29): both ports stay 6-pin headers in the FTDI pinout** ("For the
serial ports I'm happy with the 6-pin header"). No USB-serial bridge goes on J1, which stays
a power-only receptacle, and channel B gets no RS-232 transceiver and no DE-9. What rev 2
changes is how the two headers are reached (fix 8 above):

* **Right-angle pin headers**, pins pointing out of the back edge, so that an FTDI breakout
  with a right-angle socket (Adafruit's FTDI Friend, SparkFun's FTDI Basic) goes in through
  the case opening and lies flat behind the machine. `kicad/board.py` gives J2 and J11 the
  library's horizontal 1x6 footprint, which draws the body and the reach of the pins (10.0 mm
  from the row of holes, 6.0 mm past the plastic); rev C3 had right-angle parts soldered into
  the vertical footprint, so neither the board nor the case generator saw where the pins
  ended.
* **Room for two breakouts side by side.** Both breakouts are 17.9 mm wide (Adafruit gives
  17.89 mm for the FTDI Friend, product 284; SparkFun gives 17.91 mm by caliper for the FTDI
  Basic, DEV-09716) against 15.24 mm for the six pins. On rev C3 the two headers are 18 mm
  apart, center to center (`kicad/placement.json`), which leaves 0.1 mm between two
  breakouts, and each wall notch was sized for a cable's 15.5 mm housing
  (`enclosure/parts.json`). Rule for the placement: each header has 25.4 mm of the back edge
  to itself, centered on it. That puts the two centers at least 25.4 mm apart (7.5 mm between
  two breakouts, room for fingers) and keeps the next jack or case post 3.7 mm clear of a
  breakout's side.
* **To settle at placement, with a breakout in hand and a 1:1 print, not from a photo:**
  * *Which end pin 1 is at,* so that the breakout lies component side up. Turned to point
    out of the back edge, the library footprint has pin 1 (ground) at the left, seen from
    above with the back edge away (its pads run along +y and its pins along +x). **Looked
    up 2026-12-08 and right as drawn for the breakout Brad uses most**, SparkFun's Serial
    Basic: in SparkFun's board files for both versions (github.com/sparkfun,
    `Serial_Basic_Breakout-CH340G` and `-CH340C`, `Hardware/*.brd`) the six-way socket is on
    the bottom of the breakout at the end away from the USB socket, and with the breakout's
    top up and that end toward you the order from the left is DTR, RXI, TXO, VCC, CTS, GND
    ("GRN" to "BLK" on its silkscreen); turned to face the back of this board, that is
    ground at the left, the footprint's pin 1. An earlier note here expected ground at the
    right, from memory; the files say otherwise. Brad's second breakout, DFRobot's, was not
    looked up, and is expected to agree because both plug into the same Arduino header.
    Still to be checked with a breakout and a 1:1 print before ordering. (Griffin's header
    is the other way: `../griffin/griffin.md`, "flip the FTDI (currently 180° /
    upside-down on the 90° header)".)
  * *How far the pins reach.* Either the tips come to about the outer face of the wall, so
    that the breakout's socket seats fully with the breakout's own board outside the case
    and the opening need only pass the socket, or the opening is made 19 mm wide for the
    board. The first also suits a cable.
* **J11 is wired as J2 is (Brad, 2026-11-29: "mouse is now on PS/2 port B. Let's make J11
  the same as J2").** On rev C3, J11's pins 3 and 6 were driven by the board for the
  serial-mouse adapter (`kicad/README.md`, "Serial mouse"): pin 3 carried 5 V through F3 and
  D8, and pin 6 was DUART OP1. An FTDI breakout drives both of those pins itself. On pin 6
  its RTS or DTR output would meet OP1, output against output. On pin 3 the diode kept the
  breakout from feeding the board but not the board from feeding the breakout's supply pin,
  which on the 5 V breakouts is, I believe, the PC's USB supply (not read from their
  schematics). Now both headers connect ground, pin 4 and pin 5 and nothing else; F3 and D8
  are off the board, OP1 is not connected, and the serial mouse and its adapter are not part
  of revision 2. Done in the spec, `kicad/board.py` (171 parts, 208 nets) and both guides.

### Debug header

**Decided 2026-12-08** (Brad: "the two side-by-side (parallel), each with USB to the back
and a set of 3 pin-socket duponts for chaining"; of the signal lists: "sound fine to me"),
and drawn in `kicad/board.py`; `kicad/README.md` ("Analyzer sockets") has the pins, the
placement rule and the lists.

* J9 is replaced by two vertical 2x16 **sockets**, J9 and J19, that two analyzers stand in
  on their own right-angle pin headers: 48 channels with no cable. They need the lid off
  and no opening in the case (Brad: "it's likely to be bring-up only or otherwise okay to
  open the case to get at it"), and no board edge.
* The analyzer in hand is the project's own board of 2024 (its `LogicAnalyzerV2`), so the
  pins come from that board's file and not from a photo or a meter: socket pin n is the
  analyzer's header pad n.
* The two sockets are parallel and not in one line. In line, 65.5 mm apart, the analyzers
  would plug into each other's chain connectors, but the second one's USB socket is then
  fouled by the first (tried by Brad with a cable), and each analyzer needs its own USB cable because
  the chain carries only the trigger. The chain is three jumper wires between the
  analyzers.
* Signals: the first socket has rev C3's 24 in rev C3's order; the second has IOCS, HALT,
  LINK_CLK, LINK_DAT, A5 to A8 and D0 to D15.
* The series resistors are 470 ohm in twelve arrays, where rev C3 had 100 ohm: JLCPCB
  mounts the 470 ohm array without a fee (Brad: "I'll defer to you on the 470ohm arrays";
  `kicad/README.md`, "Assembly package").
* The sockets are 15 mm apart (Brad: "I think 15mm distance can work"). For the layout:
  the scope ground loops of fix 7.

### An RP2350 as the board's peripheral adapter (proposed 2026-11-23, rejected 2026-11-29)

Proposed: one RP2350 microcontroller on the board for the serial console over USB, a USB
keyboard and mouse, and perhaps digital video, either as a converter in front of the
interfaces the 68000 already has or on the bus in the 68681's place.

**Rejected (Brad, 2026-11-29) "because of the purpose of the board."** The purpose is the one
answered on 2026-11-26 above: a machine of old chips only, with the feel of the first home
computers. (That reading of "the purpose" is mine.) The assessment that stood here is in the
git history, in this file before 2026-11-29; none of it was built or tried. The 68681, the
PS/2 ports and composite video stay as they are.

**2026-11-30, decided 2026-12-04:** a different form was proposed in
`docs/rp2350-proposal.md` (on the board, listening to the video pins and the I/O writes
and acting as the keyboard and mouse through CPLD2's receiver; never answering a bus
cycle, not the console) and Brad has committed to it. The 68681 and composite video stay
as they are; the PS/2 ports go, and HDMI and two USB sockets come. That file has the
design. (2026-12-05: this one follows it in its state table and in "The link is built"
under "Room in CPLD2"; its parts list, cost and connectors do not yet.)

### Audio: a pulse of variable width (2026-11-28)

**Why.** On the rev C3 board, sound files played with `sdplay` had noise at every volume
(Brad, 2026-11-28). The implementation was not at fault. The output was eight bits a line
from a first-order sigma-delta encoder, and that scheme's noise in the audio band does not
depend on the signal: measured from the emulator's edge log and from a model, 23 to 25 dB
below full scale on rev C3 between 50 Hz and 7.5 kHz, and 21 dB on revision 2's line,
whose eighth step is shorter than the others. A better encoder on the host does not help
enough (a second-order one gains nothing, because a write lands part-way through the line
and splits the byte; one that knows the layout gains 10 dB below 3 kHz and nothing above).
Rev C3 is left as it is.

**What it is now.** Pulse-width modulation: the pin is high for a time that is the sample.

* The line is four periods of 57 slots: 456 fast clocks each, 62.8 kHz.
* For the first 32 slots of a period, 256 fast clocks, CPLD1 holds AUDSTEP high. While it
  is high CPLD2's AUDIO register counts up on every fast clock, so it goes once round and
  holds the written value again. The pin goes high when the count passes 0xFF and low when
  AUDSTEP falls: (value + 1) fast clocks, a 35 ns step, at the end of the count.
* So the register is its own counter. There is no period counter and no second register
  in CPLD2. Eight bits of resolution come from where the edge is placed, not from how many
  periods there are, which is why four periods a line are enough.
* A write during a count would leave the register wrong for good. Brad's suggestion was
  to make the 68000 wait for the end of a pulse instead of spending macrocells on a holding
  register. The wait is done by CPLD1: it does not service a write to AUDIO (no DTACK)
  while AUDSTEP is high, so the write completes in the 25 slots between two counts. The
  CPU stands still for up to 128 clocks with its bus cycle open; nothing else is affected.
  The first form tried had the level of AUDSTEP in a spare INTSTAT bit for the line
  handler to poll. Holding DTACK costs the same in the fit, needs no polling code (22
  clocks a pass), costs nothing when the write comes between counts, and cannot be got
  wrong by a program that writes AUDIO itself.
* A count begins in the slot where HSYNC begins, so writes go straight through from 128 to
  228 CPU clocks after HSYNC's leading edge. The BIOS's handler reaches its write 128
  clocks after the interrupt is taken. In the emulator 41 writes of 175,569 waited while
  `tune` played (the handler was late behind a long instruction), 4,266 clocks in all.

**Measured.**

| | pulse-density, as it was | pulse width |
|---|---|---|
| CPLD2 macrocells | 126 of 128 | 121 |
| CPLD1 macrocells | 113 of 128 | 115 |
| pins, and wires between the chips | | unchanged (AUDSTEP became a level) |
| noise, 50 Hz to 7.5 kHz, full-scale 1 kHz tone (model) | 21 dB below full scale | 53 dB below |
| the same, tone 20 dB down / 40 dB down | 20 / 28 dB below full scale | 52 / 58 |
| harmonics, full-scale tone / 20 dB down | (under the noise) | 38 / 64 dB below full scale |
| the BIOS and `sdplay` in the emulator, from the edge log | | noise 52 / 53 / 58 dB below full scale at the three levels, harmonics 39 |
| CPU left to `sdplay` playing 8-bit samples | 57% (rev C3, encoding with `pdm_encode`) | 79% (nothing to encode) |

The model is the ideal pin waveform through the 1 k and 33 nF; the noise figures leave
out the harmonics, which are the distortion any pulse placed at one end of its period has
(it falls with level, and a full-scale 1 kHz tone is the worst case tried). `abench` in the
emulator: the BIOS stream costs 240 of the 912 clocks in a line, an assembler callback 392,
a C callback 454.

**What it costs and what is open.**

* The pin is high for at most 256 clocks of 456, so full scale after the filter is 2.8 V
  peak to peak where the shifter gave 5 V. **The divider's lower resistor becomes 4.7 k
  (it is 2.2 k on rev C3) to keep the level at the jack (Brad, 2026-11-28):** 2.8 V through
  10 k : 4.7 k is 0.90 V peak to peak, as 5 V through 10 k : 2.2 k was. The source
  resistance at the jack rises from 1.8 k to 3.2 k. In the spec; `kicad/` is still rev C3
  and takes the value when it is converted.
* A callback installed with `set_audio_cb` has to make its write before its other work,
  or the write misses the stretch between counts and waits about 110 clocks every line.
  `abench`'s callbacks were changed to write the sample worked out on the line before.
* The carrier is 62.8 kHz, the same frequency as the old idle tone, and at about the same
  level after the filter.
* Six periods a line (38 slots, 94 kHz, pulse up to 84% of the period) also divide the
  line and measure the same in the band, and the hold would make them possible. The
  stretch between counts would be 24 CPU clocks, too short to aim the handler at, so most
  writes would wait, 64 clocks on average when they do. Not taken.
* Nothing has run in a chip. AUDSTEP is now sampled by CPLD2 on every fast clock; by the
  data-sheet figures above the path takes 10.5 ns, or about 22 with a foldback, of 34.9.
* Downstream, done: spec, generator, both CPLDs and the testbench (five deliberate faults
  each fail it), emulator and its test, BIOS (samples, idle level 0x80), SDK (`pdm.c` and
  `pdm.h` removed; `tune`, `sdplay`, `sstv`, `abench`), architecture, HDL and emulator
  documents. `sdplay FILE` now plays 8-bit samples at the line rate; `-pcm` is accepted and
  does nothing, so the command lines in the user's guide still work. Not done: the sound
  sections of the programmer's guide, the user's guide (chapter 9 and its figure, the
  `sdplay` table in chapter 4, the quick-reference card), `fw/README.md` and
  `sdk/README.md`, which still describe patterns.

### Audio input ("tape in") (brief of 2026-11-26; a converter timed by CPLD2, decided 2026-11-29)

**Decided and built as far as the emulator (Brad, 2026-11-29: "CPLD2 timing a ramp sounds
good to me").** The input is the single-slope converter described under "A ramp converter
timed by CPLD2" below, and no longer the brief's delta modulator or the tracking converter
that followed it; those parts of this section are kept as the record of how it got here.
What exists:

* **Spec:** `audio_in` (the jack, the series capacitor, two low-pass stages near 10 kHz, the
  bias divider, the ramp's 10 k and 1 nF with 100 ohms to CPLD2's pin, a TLV3201 comparator, all by
  calculation),
  the register bit AUDCTL.REC, AUDIO readable, and `sys_audio_rec`. `tools/gen.py` works
  out what voltage each count stands for and writes `generated/audio_in.h`.
* **CPLD2:** in `hdl/cpld2_io.v`, fitted with the pin block kept: 125 of 128 macrocells,
  AIN_CMP on pin 45 and AIN_RAMP on pin 77, two pins spare. The record bit is AUDCTL bit 4
  because the chip fits only with that bit taken from D3, D4 or D5 (`hdl/README.md`).
  Test 10c of the whole-board bench, and four deliberate faults that each fail it.
* **Emulator:** `--audio-in FILE` plays a sound file into the jack; the conversion is
  modelled with the spec's figures (`emu/audioin.c`).
* **BIOS and SDK:** `sys_audio_rec`, and `audio_in_start` / `audio_in_count` /
  `audio_in_stop` in the library, which take the samples from an audio callback.
* **Measured end to end in the emulator** (`tests/audioin`: a tone into the jack, a
  program that records two seconds with the SDK routines and writes them to the card, the
  file measured; 50 Hz to 7.5 kHz, distortion counted as noise): 44 dB at 300 Hz at full
  level; at 10 dB below it 35 dB at 1 kHz, 33 at 3 kHz, 30 at 5 kHz and 29 at 7 kHz; 14 dB at
  1 kHz 30 dB down; silence is a steady 128. The levels come back within 0.1 dB of what
  the input filter should leave, 0.5 dB at 30 dB down. This is the chain with ideal parts.
  (With the first values, below: 44; 35, 33, 31, 28; 17.)
* **The comparator's data sheet read, and two values changed for it (2026-11-29).** The
  LM311's range and delay had been written from memory: inputs good from 0.5 to 3.5 V on a
  5 V supply. The data sheet (TI SLCS007K) has two rows. The recommended input voltage does
  reach 1.5 V below the supply, but the common-mode range in which the comparison is
  promised is -14.5 to 13 V on supplies of -15 and +15 V, which is 0.5 V above the lower
  supply and 2.0 V below the upper one (typically 0.3 and 1.2): 0.5 to 3.0 V here. The
  signal was 0.82 to 3.18 V. With the supply at 4.75 V, which USB allows, the limit is 2.75 V
  and the ramp at its slowest no longer reached the top of the signal inside the count (261
  of 255). So the bias divider went from 330 k : 220 k to **220 k : 110 k** (1.67 V at rest,
  the signal 0.63 to 2.70 V, a little smaller: 1.04 V peak where it was 1.18) and the
  ramp's resistor from 8.2 k to **10 k** (counts 37 to 221 for line level, to 236 with the
  parts slow). `tools/gen.py` now checks the range and the count at 4.75 and 5.25 V as
  well as at 5 V. The cost is about half a decibel; the figures above are the new ones.
  The delay stays an allowance of 200 ns: the data sheet gives a typical 115 ns for the
  output going high, on those larger supplies with 500 ohms to 5 V, and nothing for a 5 V
  supply alone. *One thing the data sheet does not settle:* the ramp starts at about
  0.15 V, below the comparator's range, and stays below it for the first microsecond. The
  data sheet says the output is still right when one input is above the range and the
  other inside it; it does not say so for an input below the range. The input stage (PNP
  followers into a pair that follows the higher input) suggests it holds, and I think it
  does, but if a part read high there every conversion would end at once. **Try it with a
  real LM311, a resistor, a capacitor and a square wave before the board is ordered.**
  Other figures from the data sheet: input bias current 100 nA typically and 250 nA at
  most, which through the divider's 73 k moves the resting level by 7 to 18 mV (one or two
  counts, a steady offset); the output low is under 0.4 V at 8 mA on a 4.5 V supply, and
  the 1 k pull-up asks 5 mA; pins 5 and 6 are left open.
* **The comparator is a TLV3201, not an LM311 (Brad, 2026-11-29: "I don't really want to
  mess with trying a real LM311").** Rather than try the LM311 where its data sheet is
  silent, the part is one whose data sheet covers every voltage this circuit puts on it.
  The TLV3201 (TI SBOS561C) is specified on a single 5 V supply, its inputs are good from
  0.2 V below ground to 0.2 V above the supply over temperature, the data sheet says the
  output does not invert when an input passes a rail, its delay is 50 ns at most at 5 V,
  its output is push-pull (the 1 k pull-up is gone) and it has 1.2 mV of hysteresis. The
  MCP6561 (Microchip DS20002139E) has the same pins in the same SOT-23-5 package and fits
  as a second source; its offset is up to 10 mV, about a count. No value of the signal path
  changes: the divider and the ramp's parts set for the LM311 suit this part with room to
  spare (with the LM311 at 4.75 V the bottom of the signal was within 0.05 V of its limit).
  The delay allowed is now 100 ns. With it came three smaller things. **A 100 ohm resistor
  between CPLD2's pin and the ramp's capacitor**, so that the pin does not short a charged
  capacitor once a line (30 mA at most, the capacitor down again in a microsecond of the 55
  it has, the ramp starting at 0.10 V); I have not looked up what the pin would stand
  without it. **Layout rules** in the spec (`audio_in.layout_desc`, from the data sheet's
  section 8.4.1) and as placement anchors in `kicad/board.py`. **Test pads** TP5 to TP7 on
  the comparator's inputs and output. `tools/gen.py` checks in addition that the ramp starts
  inside the comparator's range and that the capacitor is down in time. In the emulator
  the recordings measure as before: 44 dB at 300 Hz at full level; 35, 33, 30 and 29 dB at
  1, 3, 5 and 7 kHz 10 dB down; 14 dB at 1 kHz 30 dB down. The paragraph above is kept as
  the record of the LM311; its advice to try a real part no longer applies. What no choice
  of part settles on paper is noise: a count is 8 to 15 mV and the supply and ground are
  the logic's, so a board may record more hiss than the model, which has none.
* **On the schematic (2026-11-29).** `kicad/board.py` was converted to revision 2's
  circuit so that the input could be drawn: the oscillator, the CPU part, the video
  network and its follower, the audio output's divider, the second PS/2 port, and the
  input (J14, nine passive parts, U15). It reads the values from the spec. ERC and the
  netlist check pass; `kicad/README.md` has what was decided there (the ring of the jack
  left open, the comparator's symbol) and what is still rev C3 (placement, routing, the
  order files, the connectors this plan leaves open).
* **A recorder, and the BIOS takes the samples (Brad, 2026-11-29: yes to `record` with a
  7,850 Hz default and `--rate`, and to a recording stream in the BIOS).**
  `sys_audio_rec_start(buf, size, loop)` and `sys_audio_rec_count()` (calls 47 and 48): a
  third level-4 handler, `irq_hsync_rec`, reads the register once a line, looks the count
  up in a table beside it and stores the sample in the program's buffer, which fills and
  stops or goes round as a ring. 314 clocks a line by the book and 315 measured, 34 % of
  the CPU, where the SDK's C callback through the slow handler took 565. The SDK's
  `audio_in_*` routines are on it, with `audio_in_stream` / `audio_in_take` for a ring.
  **`record [--rate 7850|15700] [--time SECONDS] FILE.WAV`** (on C:) writes an 8-bit mono
  WAV to the card a block at a time from a 64 KB ring, with a level bar and a `too loud`
  mark (there is no gain control); 7,850 a second is every other sample after a seven-tap
  half-band filter. **`sdplay` reads WAV** and takes the rate from the file. In the
  emulator (`tests/audioin`): two seconds at each rate with nothing lost while the card is
  written, the 1 kHz tone back at 35 and 36 dB, and `sdplay` playing both files at the
  right speed. `info hw` ends with what the input reads over 32 lines, 128 at rest, as a
  first check of a new board. *Found while building it:* the handler must read between one
  line's conversion and the next, so a stretch of most of a line with interrupts masked
  spoils a sample. The BIOS's own were shortened for it (the first try gave one bad sample
  in 32); a flash write (0.13 s) and a byte sent to the keyboard still do it (2026-12-05: nothing is sent to a keyboard that way any more), which is why
  `record` refuses drive C:. The user's guide has the program (chapter 4), how the input
  works (chapter 9), and the socket in chapter 1's notes, with screens captured while the
  emulator played three notes into the jack.
* **Not done:** the comparator's delay and the pin's low level measured; the filter
  listened to; the board itself (placement, routing, footprints); the input socket in the
  guide's board tour, which waits for that board.


The brief is `docs/tape-in-brief.md`, kept as written. In short: a 3.5 mm input jack, a
capacitor and a few resistors bring line-level audio to a summing node on the DUART's spare
input IP5, together with feedback from the audio output filter. A masked loop reads IP5 and
writes AUDIO = 0xFF or 0x00 so the filtered output follows the input (delta modulation).
Eight decisions per line make each stored byte a playback pattern for the existing audio
stream, at 15.7 KB per second. The brief asks for proof in the emulator before any board
change. It suits the board of old chips: no CPLD pin, no macrocell, and the same idea as the
Apple II's cassette input.

**The brief was written for the pulse-density output, which `main` no longer has
(2026-11-28).** "With the pulse-width output" at the end of this section says what the
idea becomes. The points below are kept as they were found; those about the jack, IP5, the
threshold, the paddles and the monitor still hold, and those about loop timing, quality
and the form inside CPLD2 describe the old output.

What has been checked so far, against the brief's questions:

* **IP5 (question 1).** Free on rev C3. It has a 10 k pull-up to 5 V and nothing else, and
  it reaches no header: the only access is pin 38 of the 68681 socket. The filter node
  (`AUDIO_LP`) has no test point either; it is at the pads of the 1 k and the 33 nF by J6.
  A trial on rev C3 is loose wires at those two places. The 68681 can report a change of
  level on IP0 to IP3 only (from memory of the datasheet), so IP5 has to be polled, as the
  brief assumes.
* **Threshold (question 2).** Not measured. The datasheet gives TTL limits (0.8 V and 2.0 V)
  and no switching point, so a divider trimmed against one chip may not suit the next. A
  comparator with an open-collector output (half an LM393, a part of the 1970s) can use the
  10 k pull-up already on IP5 as its load. The spare gates of U14 are Schmitt inverters and
  are the wrong thing here, as the brief says.
* **Loop timing (question 4), counted and not measured.** One decision is a read of the
  DUART, a test, a write to AUDIO and the loop's bookkeeping: 50 to 60 CPU clocks of the 96
  between rotations at 12 MHz, so eight per line looks possible with interrupts masked. Two
  things to deal with. The line is 764 clocks and eight steps are 768, so CPLD2 cuts the
  last step of each line 4 clocks short (it rotates at HSYNC and every 24 slots after).
  And the 68681 times its DTACK from its own clock, so a DUART read does not always take
  the same number of slots (from memory of the datasheet; to measure). The loop therefore
  has to find HSYNC again on every line (the flag in INTSTAT) and cannot simply count
  clocks. With interrupts masked for the whole recording, the clock, the keyboard, the
  serial port and the paddles stop; the loop can count lines to repair the clock.
* **Quality (question 5), from a numerical model** of an ideal comparator and the 1 k and
  33 nF as the only integrator, 5 V swing, eight decisions per line (the model is a few
  lines of Python and is not in the repo; the emulator is to repeat it):
  * Each decision moves the feedback by 0.54 V near mid-scale. A signal smaller than about
    0.3 V peak never changes a decision and **is not recorded at all**. At 0.45 V peak the
    signal-to-noise ratio is 8 to 23 dB; at full line level (1.41 V peak) it is 24 to 30 dB
    between 300 Hz and 3 kHz. The useful range of levels is about 10 dB.
  * Four decisions per line give 13 to 20 dB at full level and nothing below it. One per
    line gives nothing.
  * A separate, slower integrator for the feedback (the AUDIO pin through its own resistor
    to a capacitor at the summing node) makes the step smaller: with 100 us, 0.19 V and 34
    to 37 dB at full level below 1 kHz; with 330 us, 0.06 V and 48 dB at 300 Hz. The price
    is a slope limit (2.8 kHz and 0.86 kHz at full level) and that the stored bytes are no
    longer playback patterns: played through the 4.8 kHz output filter they are too bright,
    so they have to be converted by a program first.
  * Noise added at the comparator (dither, the brief's second fallback) lets small signals
    through but costs 5 dB at full level in the one case tried. A real comparator's own
    noise will do some of this unasked.
  * **Conversion is needed for samples in any case (Brad, 2026-11-26).** The stored bits
    are not samples in either form: to get 8-bit PCM (to save, edit or analyse) a program
    runs them through a model of the feedback integrator. The slower integrator uses the
    same routine with another constant, and its output goes to the SDK's `pdm_encode` for
    playback. The integrator is linear, so a whole stored byte is one step: new level =
    old level x a constant + a 256-entry table value, giving one sample per line. The
    samples take the room the bits did (one byte per line), so a recording can be
    converted where it lies. By count that is well under a line's worth of CPU time per
    byte, so faster than real time; not measured. What the brief's form keeps over this is
    only playback with no conversion at all.
  So the form in the brief records loud material at about the quality of a noisy
  telephone and loses quiet passages. That is still much more than zero crossings. Whether
  playback patterns "for nothing" are worth that, or a second capacitor and a conversion
  step are, is the choice to make after the emulator model.
* **Paddles and playback (question 6).** No conflict in the hardware: paddle timing uses
  IP0, IP1 and the counter. They cannot run during a recording because interrupts are
  masked.
* **The output jack (question 7).** It carries the feedback, which is the input inverted
  plus the 63 kHz ripple, at the usual output level. That is a monitor of the recording
  more than a nuisance; no mute is proposed.
* **A form inside CPLD2, measured and set aside.** A record mode in which the shifter takes
  the comparator bit at each rotation, and the CPU reads one finished byte per line from
  the HSYNC callback, needs no masked loop and has exact timing. On a scratch fit it costs
  **six macrocells** and a pin (118 to 124 with the PS/2 change and the 640 mode in). That
  does not fit beside the chroma logic unless the room comes from somewhere else.
* **What it depends on in rev 2.** (Written 2026-11-26:) the PDM output has to stay; if
  the shifter were traded for something that takes a level, "this becomes a tracking
  converter through an 8-bit DAC, which is better and is different software". That trade
  has now been made, for the sake of the output.

**With the pulse-width output (2026-11-28).** The parts on the board are the same: the
jack, the capacitor, the input and feedback resistors to a summing node, the comparator
into IP5, feedback taken from the output filter node. Three things the brief relied on
are gone. AUDIO takes a level, not a bit. A write acts at the next pulse, of which there
are four a line, where the shifter obeyed at once and allowed eight decisions a line. And
the stored bytes are not playback patterns.

* **What it becomes.** A tracking converter. The comparator says whether the input is
  above or below the filter node, the loop moves the 8-bit level to follow, and the levels
  it wrote are the recording.
* **Better: the recording is samples.** One byte a line, unsigned, 128 for silence, which
  is what the audio stream plays and what `sdplay` reads. The conversion step of
  2026-11-26, needed "in any case", is gone, and so is the difference between the two
  forms of integrator. A recording can be saved, edited and played with nothing between.
* **Better: the range of levels.** The old form recorded nothing below 0.3 V peak. A
  loop that moves a level in small steps follows small signals too (figures below).
* **Better: the timing looks after itself.** Because CPLD1 holds a write to AUDIO until
  the register has finished counting, a loop that makes one write per period is in step
  with the pulses without counting clocks or looking for HSYNC, and its read of the
  comparator falls at the same point of every period, give or take the 68681's own DTACK
  timing (about four CPU clocks, from memory of its data sheet; to measure). The 228-slot line that would not divide by eight is no
  longer a question: it divides by four.
* **Levels.** Full scale at the filter node is 2.8 V peak to peak. With equal input and
  feedback resistors a line-level input of 1.41 V peak just fills it.
* **Harder: the filter is now a lag in the loop** and not the loop's integrator. Its time
  constant is 33 us and a period is 15.9 us, so the node has moved only 38% of the way to
  a new level when the next decision is due, and it carries about 0.5 V peak to peak of
  ripple at 62.8 kHz. A loop that only steps the level up or down hunts: in a model its
  signal-to-noise ratio is 20 dB at best (1 kHz, 20 dB down), and one level a period is
  too slow for a full-level tone above about 80 Hz. The loop
  has to carry a model of the node (each period: the old value times 5/8, which is two
  shifts and an add, plus a table entry for the pulse just written) and choose the level
  that puts the node where it believes the input is. Whether that fits in the 228 CPU
  clocks of a period, with the DUART read and the write, has been neither counted nor
  tried.
* **Quality, from a model** (ideal comparator; the filter and the pulses exact; the read
  of the comparator uncertain by 8 fast clocks either way; a step that doubles after two
  decisions the same way and halves on a change, 0.5 to 24 levels; one sample a line as
  the mean of the four estimates; the script is a few lines of Python and not in the
  repo). Signal-to-noise ratio, 50 Hz to 7.5 kHz, distortion counted as noise:

  | input level | 300 Hz | 1 kHz | 3 kHz |
  |---|---|---|---|
  | full (1.26 V peak) | 32 dB | 21 dB | 14 dB |
  | 10 dB down | 29 | 21 | 10 |
  | 20 dB down | 23 | 19 | 9 |
  | 30 dB down | 14 | 13 | 9 |
  | 40 dB down | 4 | 4 | 3 |

  With the resistor and capacitor 10% off the values the loop assumes, the same within
  3 dB. For comparison, the brief's form at eight decisions a line: 24 to 30 dB at full
  level, 8 to 23 dB at 10 dB down, nothing below that. So about the same at full level up
  to 1 kHz, worse above it (four decisions a line limit how fast the level can move), and
  a useful range of 30 dB of level where there was 10. The floor under small signals, 44 dB
  below full scale, is the uncertain moment of the read working on the ripple: with 4 fast
  clocks either way it is 49 dB, with an exact read 58 dB. Above 20 dB down the read makes
  little difference (19 to 22 dB at 1 kHz); there the limit is the four decisions a line.
* **What the change opens.** CPLD2 has seven macrocells and four pins free where it had
  two cells. The comparator could come to a CPLD2 pin and be read as an INTSTAT bit, at an
  exact clock and without a DUART cycle. The chip could also do the tracking itself: add
  or subtract a step at the end of each count according to the comparator, with the CPU
  reading the level once a line from the HSYNC callback and no masked loop at all; that
  needs the register to be readable and a pin. Neither has been tried in a fit. The
  record mode measured on 2026-11-24 (six macrocells) was for the shifter and does not
  carry over.

**A ramp converter timed by CPLD2 (2026-11-29; modeled and test-fitted that day, then decided: see the head of this section).**
Brad asked whether the input could have fidelity "more like 8 kHz", and for a test fit of a
form inside CPLD2. The tracking converter cannot get there: it takes one bit from each of
four periods a line, and a one-bit loop at 62.8 kHz is slope-limited well below the top of
the band (14 dB at 3 kHz above). What gets there is a different converter, which measures
time and not direction.

* **What it is.** A single-slope converter. Once a line, in the audio period that begins
  with HSYNC, CPLD2 lets go of a capacitor that charges through a resistor from +5 V. A
  comparator trips when that ramp passes the input. The AUDIO register counts fast clocks
  in that period anyway, and in record mode it counts only from the release of the ramp to
  the trip, so it advances by the conversion's count once a line. The BIOS's line handler
  reads it, subtracts the last reading (modulo 256) and looks the count up in a 256-entry
  table that undoes the curve of the ramp. One 35 ns clock is 7 to 18 mV of input.
* **What it does not need:** the masked loop (interrupts stay on, and the handler's work is
  a read, a subtraction and a table look-up), the feedback from the output filter, the
  DUART's IP5, and a model of anything in the software. A recording could go to the card
  while it is made, as `sdplay` reads one while it plays; that has not been tried.
* **What it costs in CPLD2, measured:** 121 of 128 macrocells become **125**, 60 of 64 I/O
  pins become 62, with the pin block kept (pass 2, as the chip fits today; worst fan-in 39
  of 40). Three flip-flops (the mode bit, the comparator synchronised, and "a conversion is
  running", which is also the ramp pin's output enable) and one cell of logic. The fitter
  put the comparator on pin 45 and the ramp on pin 77. In the scratch copy the mode bit is
  bit 4 of INTEN, a placeholder (in the chip as built it is AUDCTL bit 4, and the bit's
  place on the data bus turned out to decide whether the chip fits). The changes to
  `hdl/cpld2_io.v`, in full:

  ```verilog
  input  wire cmp_in;                  // comparator: 1 = the ramp has passed the input
  inout  wire ramp;                    // ramp capacitor: held low except while a conversion runs
  reg rec, cmp_s, run;
  assign ramp = run ? 1'bz : run;
  sel_audio: rd_data[7:0] = aud_sh;    // the register becomes readable
  if (sel_inten) rec <= d[4];          // placeholder for the mode bit
  cmp_s <= cmp_in;
  run   <= rec & audstep & ~cmp_s & (run | hs_rise);
  if (audstep & (~rec | run)) aud_sh <= aud_sh + 8'd1;
  if (!audstep | rec)       aud_pin <= 1'b0;      // the output is silent while recording
  ```

  Simulated in a bench of its own: with the mode off the register and the pin behave as
  before; with it on the register advances by the comparator's delay in clocks plus two,
  once a line, and by 255 when the comparator never trips. (That bench's comparator changed
  half a clock after the count it was given; stated exactly, the count is the clocks from
  the release to the comparator's edge, rounded up, plus one.) The whole-board bench and the
  video bench pass with the scratch chip in place of the real one. CPLD1 does not change:
  the count is over 128 CPU clocks after HSYNC, which is where the line handler's access
  to AUDIO already falls.
* **Parts:** the jack, a series capacitor, two resistors to bias the input at the middle
  of the ramp, a resistor and a capacitor for the ramp (8.2 k and 1 nF in the model), a
  comparator and its pull-up, and a filter ahead of it (below). The comparator has to be
  quicker than an LM393: an LM311 is the old part of that kind, and its inputs want to stay
  between 0.5 and 3.5 V on a 5 V supply, which is where the model puts the signal. (That
  range was from memory and is 0.5 to 3.0 V by the data sheet; the bias and the ramp's
  resistor were changed for it: "The comparator's data sheet read", above.)
* **Quality, from a model** (the ramp and the input exact; a comparator delay of 200 ns
  with 5 ns of jitter and 1 mV of noise at its input, which are assumptions; one flip-flop
  of synchronising; full level 1.30 V peak; the script is not in the repo).
  Signal-to-noise ratio, 50 Hz to 7.5 kHz, distortion counted as noise:

  | input level | 300 Hz | 1 kHz | 3 kHz | 5 kHz | 7 kHz |
  |---|---|---|---|---|---|
  | full | 45 dB | 38 | 29 | 25 | 22 |
  | 10 dB down | 37 | 37 | 35 | 33 | 31 |
  | 20 dB down | 27 | 27 | 27 | 27 | 27 |
  | 30 dB down | 18 | 18 | 18 | 18 | 18 |
  | 40 dB down | 9 | 9 | 9 | 9 | 9 |

  The noise is that of eight bits, 47 dB below full level at every frequency, where the
  tracking converter's was 14 to 32 dB below the signal and fell with frequency. What
  spoils the top row is that a sample is taken when the ramp reaches the input, so loud
  samples are taken up to 9 us later than quiet ones; a correction from the neighboring
  samples gives 47, 47, 41, 30 and 23 dB. With the ramp's resistor and capacitor 10% off
  and the comparator's delay unknown to the table, and full level set at 1.10 V peak to
  leave room for that, the top row is 37 to 39 dB up to 1 kHz and the row below 34 to 36.
  A comparator with 700 ns of delay and 20 ns of jitter (a guess at an LM393) costs 6 dB of
  noise.
* **What it needs that the tracking converter did not:** a filter ahead of the comparator.
  The tracking loop could not follow anything fast; this takes one clean sample a line, so
  whatever the source has above 7.8 kHz comes back folded into the band. One resistor and
  capacitor do little there. Not designed.
* **Not looked at:** how the ramp and the comparator behave beside the video pins (the
  conversion runs during HSYNC, when they are quiet), the real comparator, and whether
  three free macrocells and two free pins are too few to leave.

The test fit Brad asked for was of "the CPLD2 version" in the sense above of the chip
doing the tracking by itself. That form was not fitted: adding or subtracting one level a
period cannot follow a full-level tone above about 80 Hz, a larger or adaptive step needs
an adder and state, and without the model of the filter node the loop does no better than
20 dB. The ramp converter does the job that form was wanted for, in four macrocells.

What is done and what is not is at the head of this section. The board would gain a jack, a capacitor, three or four resistors and
possibly one 8-pin comparator.

### Smaller things worth doing while the board is open

* Test points for the nets that were probed during bring-up: RESET, HALT, DTACK, DUARTCS,
  the DUART crystal, FIN.
* Silkscreen pin-1 and signal names on every header.
* A meter-checkable pinout note in `kicad/README.md` for each connector, written when the
  footprint is verified.

## 3. Footprint check

Method for each row: compare the footprint with the manufacturer's land pattern, print the
board 1:1 and lay the part on it, and for connectors check each pin number against the
netlist with a meter on a real part. Record the result here.

"Works" below means the first rev C3 board works with that part fitted, which proves the
pads and the pin numbering but not the fit in the case.

| refs | part | footprint | state |
|---|---|---|---|
| J5 | RCJ-041 RCA | project: `RCA_CUI_RCJ-041_Horizontal` | **wrong** on rev C3: pads swapped, and no notches in the board edge for the jack's toes. Rev 2 (2026-12-08): pad numbers swapped in the footprint, the part kept (RCJ-044), the notches cut in the outline. **The fit is checked on the printed plate (Brad, 2026-12-09: "The RCA jack footprint is great, the toes fit perfectly")**; the pad numbers still want a meter on the first board |
| J3 | MD-60SM mini-DIN 6 | project: `MiniDIN-6_CUI_MD-60SM_Horizontal` | unchecked; keyboard not working |
| J10 | MD-40SM mini-DIN 4 | project: `MiniDIN-4_CUI_MD-40SM_Horizontal` | unchecked; S-video not tried. Not on rev 2 |
| J4 | DM3AT-SF-PEJM5 microSD | KiCad library | untested; position wrong for the case. Rev 2, on the printed plate (Brad, 2026-12-09): 1 mm nearer the front edge "so that the socket sits flush with the edge"; moved (y 116) |
| J6 | SJ1-3523N audio jack | KiCad library | untested; nose passes the edge |
| J12 | L717SDE09PA4CH4F DE-9 | KiCad library | untested. Rev 2, on the printed plate (Brad, 2026-12-09): the plugs in hand are 12.5 mm deep and the socket "can be scooted forward 3.5mm"; moved (y 122.0), which puts the front of the footprint's 12.45 mm body at the board edge |
| J1 | USB4125-GF-A-0190 USB-C | KiCad library | works (power only, as it stays) |
| J2 | 1x6 header | KiCad library | works (serial A) in the vertical footprint; rev 2 uses the horizontal one, unchecked ("Serial") |
| J11 | 1x6 header | KiCad library | untested; as J2 |
| J7, J9 | 2x5, 2x15 headers | KiCad library | work; both to be replaced. Rev 2's J7 (1x5 between the CPLD sockets) and J9, J19 (2x16 sockets 15 mm apart) tried on the printed plate with the FT232H and both analyzers (Brad, 2026-12-09: "the JTAG connector and parallel analyzer spacing seems fine") |
| U1 | DIP-64 socket | KiCad library | works |
| U2-U5 | DIP-32 sockets | KiCad library | work |
| U6, U7 | PLCC-84 sockets | KiCad library | work |
| U10 | DIP-40 socket | KiCad library | works |
| U8, U9 | SN74AHCT245DW, SOIC-20W | KiCad library | work |
| U11 | AD724JRZ, SOIC-16W | KiCad library | works |
| U12, U13 | AP2112K (SOT-23-5), MCP130T (SOT-23) | KiCad library | work (3.3 V present, reset works). Rev 2's U12 is an AP2114H-3.3 in SOT-223 (2026-12-05), a footprint this board has not had; U28 is a second one for the RP2354B (2026-12-09) |
| U14, Q1, D6, D7 | 74HC14, MMDT3904, BAT54W (a BAT54CW on the same pads on rev 2) | KiCad library | untested (paddle circuit); D8 (serial B) is not on rev 2 |
| X1, Y1, Y2 | oscillator, two HC-49 crystals | KiCad library | work |
| C37-C39, C51 | 6.3 mm radial electrolytics | KiCad library | C37 works (composite); others untested |
| SW1, SW2 | B3F-1000 | KiCad library | SW1 works; SW2 untested |
| passives, LEDs, fuses, arrays | 0603, 0805, 1206, 4x0603 | KiCad library | assembled by the fabricator; no faults seen |

Every part new in rev 2 (the right-angle serial headers, the analyzer sockets, the new RCA
jack, the audio input's comparator and jack; and since 2026-12-04, in place of the second PS/2 jack, the RP2354B, its four buffers, the HDMI socket, two USB-A sockets with their power switches and the 16-pin USB-C socket) gets a row before the
board is ordered.

## 4. Cost

What rev C3 cost is in `kicad/ORDER.md`. What rev 2 will cost has to be quoted; of the
figures here only the following are a quote.

**The bare boards, from JLCPCB's instant quote (Brad, 2026-12-08), with no files:** five
boards of 180 x 125 mm, four layers, 1.6 mm, are $44.50 with lead-free HASL and $58.10 with
ENIG (the "web price"; the page showed a lower one for JLCPCB's desktop program). Shipping
for the HASL boards alone: $29.88 by UPS Express Saver, marked DDP, or $15.39 by "Global
Standard Direct Line", or $2 to use the buyer's own carrier account. So the boards arrive
for about $60 to $88, before any tariff that the DDP price does not already include, which
was not read.

**Assembly, from JLCPCB's quote form the same day (Brad),** given rev C3's Gerbers as a
stand-in board of the same size and layers, revision 2's parts list as it stood (212 parts
in 61 kinds, 16 of them extended) and a placement file with the parts on a grid: Economic
assembly was offered, for 2 of the 5 boards. Boards $38.90 (engineering fee $25.00, boards
$13.90). Assembly $96.45: setup $8.24, stencil $1.55, components $33.03 for the two boards,
extended components fee $49.44 (16 kinds at $3.09), SMT assembly $3.27, special components
$0.06, nitrogen reflow $0.86. Merchandise $135.35, shipping estimated at $36.20, **subtotal
$171.55 against the aim of $200.** Not in it: ENIG in place of lead-free HASL (about $14
more by the bare-board quote; Brad the same day: "I'll probably request ENIG", which makes
it about $185), any tariff charged after that page (no such line was
shown), and the through-hole parts and chips fitted by hand. It is a price for that day's
stock and for a board that is not laid out yet; whether any part was short was not
reported.

The levers, largest first as far as I can judge:

* **Assembly scope.** Rev C3 had the fabricator fit the sockets, connectors and all
  through-hole parts. Fitting only the surface-mount passives and small ICs, and soldering
  sockets, headers, jacks and electrolytics by hand, removes most of the assembly charge and
  the dear connector lines (three connectors were quoted at about $9 each against $2 to $4
  at a distributor). Decided 2026-12-05: JLCPCB mounts the surface-mount parts and
  everything through-hole is soldered by hand, with the two SOIC-20; `kicad/README.md`
  ("Assembly package") has the line and its reasons.
* **Board size and layers.** 200 x 140 mm on four layers. It was 180 x 125 until
  2026-12-09, when Brad allowed up to 10 mm more width for room between the sockets and
  said "Yes" to 5 mm more depth between the RP2354B and the CPLD sockets, for placing the
  RP2354B's small parts by hand; on 2026-12-10 he chose 200 x 140 to give the routing room
  ("I am in favor of adding more depth, ballooning parts apart"), at $62.10 for five bare
  boards with ENIG by his quote, $4 more than the size before. `kicad/README.md` says where
  the room went. The assembly quotes below were for 180 x 125. Fabricators price small boards
  much lower, and the usual step is at 100 x 100 mm, which this board cannot reach with DIP
  sockets and a DIP-64. Two layers would be cheaper but give up the ground and power planes
  under a 24 MHz bus; not recommended without a reason.
* **Parts the assembler stocks.** At JLCPCB, parts from its basic list avoid a per-part
  loading fee. Choosing the new parts and re-choosing the
  existing small ones from that list is worth a pass. Done 2026-12-05 for the resistors,
  capacitors and diodes: `kicad/parts.json` has each part's class. 26 kinds were left that
  carry the fee, 20 since 2026-12-06 (basic lights, one size of 27 ohm resistor,
  JLCPCB's preferred MMDT3904, X7R for the audio input's two filter capacitors) and 17
  since 2026-12-07 (single 270 ohm resistors for the HDMI wires' arrays, a preferred
  BAT54CW and SRV05-4), and 16 since 2026-12-08 (470 ohm arrays at the analyzer sockets).
* **Quantity.** The minimum order is usually five bare boards, with assembly on two or
  more. One assembled board and four bare ones may not be the cheapest combination.
* **Parts in hand.** To be listed: which of the socketed chips, crystals, connectors and
  sockets are already here for a second board, and how many AD724s.

## 5. Order of work

1. Finish bring-up on rev C3 (keyboard, SD card, audio, joystick), because each stage can
   add a row to the fixes.
2. Verify J3 by meter (J10 is not on rev 2, and since 2026-12-04 neither is J3: this is for
   rev C3 only); fill in the footprint table.
3. Done: the video question is decided (no encoder chip; "Video" above), the RP2350
   proposal is rejected and serial is decided (both 2026-11-29).
4. Done 2026-12-08: the debug header is two sockets with 48 signals ("Debug header").
5. Get a JLCPCB quote for the unchanged rev C3 files, hand-fitted parts excluded, as the
   cost baseline.
6. Only then: `spec/board.json`, `kicad/board.py`, the enclosure, and the guide's board
   tour and pinouts.
