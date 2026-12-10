# The Griffin Jr. experience: software plan (recorded 2026-11-21)

Part of the reason to build a machine like this is the experience of exploring it: what
tools are there, what can the hardware do. This is the list of programs and systems that
should exist so that the machine rewards that exploration. Nothing here is designed yet;
each item gets its own design discussion before it is built.

Already in place: the monitor (line editor, scripts, drives C: and D:), the SDK examples
(`cat`, `ls`, `bmpview`, `plasma`, `demo`, `paint`, `sdplay`, `sstv`, `term`, `tune`, `joytest`), and BASIC
with graphics and sound, which lives in its own tree (`../polybasic`, `make griffinjr`
builds `BASIC.ELF`) and is therefore not on this list.

## Making things on the machine

1. **Full-screen text editor.** DONE 2026-11-21: `edit` on C: (`sdk/edit.h`, a library with
   modern keys, Shift-select, clipboard, multi-step undo, find; guide chapter 5). Still to
   do: BASIC's `EDIT` command calling the same library (in `../polybasic`). The original
   note: Nothing can be created on the Griffin without one. A small
   vi- or WordStar-style editor for the 53x24 console; makes `AUTOEXEC.CMD`, scripts and
   BASIC programs editable in place.
2. **Forth.** Interactive access to every register in `HARDWARE.md`: type a word, watch the
   LED or the DUART respond.
3. **Native assembler and debugger.** Line assembler, disassembler, breakpoints, single-step
   through the trace bit, register display; the NMI button breaks into it.
4. **Small C compiler or a Pascal.** A Small-C-class compiler emitting 68000 assembly for
   item 3 would make the machine self-hosting.

## Showing what the hardware can do

5. **Paint program.** DONE 2026-12-01: `paint` on C: (`sdk/examples/paint.c` and
   `paint_core.c`; guide chapter 6). The picture is the whole of page 1, 320 x 240 in the
   144 colors or, with `-w`, 640 x 240 in 16 grays; the mouse, the joystick and the keys
   all move the pointer; brush (four sizes), line, rectangle, ellipse and circle, fill,
   pick a color, text; a drawing and a background color, the right button drawing in the
   second; a panel of tools and colors on Tab; one step of undo; BMP files that `bmpview`
   and `sstv` read, and the picture left on page 1. The pointer went into the graphics
   library (`gfx_pointer_*`). Left for later: zoom for work a pixel at a time, cut, copy
   and paste, more than one step of undo. Known and not yet tried on a television: the
   look of a shape while it is dragged (it is rubbed out and drawn again on the page on
   show). The original note: A picker for the screen's hues and luminances, joystick or
   mouse, saves BMPs that `bmpview` and `sstv` already read.
6. **Music tracker or soft-synth.** A 3- or 4-voice wavetable player with a pattern editor
   on the audio stream (one 8-bit sample per video line, about 15.7 kHz). A MOD player is the
   stretch goal.
7. **Graphics library and demo.** DONE 2026-11-29: `sdk/gfx.h` (surfaces on either page or
   a buffer, in the 320-wide color format and the 640-wide gray one; lines with a pen,
   circles, filled polygons, flood fill, copies with a see-through color, sprites, the two
   console fonts at any size, BMP files saved and loaded) and `demo` on C: (six scenes;
   guide chapter 4). Tested on the PC and, the same tests, on the machine in the emulator;
   the times of the calls are in the programmer's guide, 1.5. Left for when a game needs
   them: scrolling and tile maps, and sprites faster than a copy with a key (six of
   16 x 16 keep up with the television today). The paint program and the games build on
   it. The original note: Page-flipped sprites, scrolling, lines and polygons, text over
   graphics, as an SDK library with a showpiece demo.
8. **Paddle and joystick games.** A Breakout-style and a two-player Pong-style game for the
   paddles, plus an original joystick game, with the source on C: as worked examples.
   PART DONE 2026-12-10: the joystick game is `lander` on C: (`sdk/examples/lander.c` and
   `lander_core.c`; user's guide chapter 4): one screen, the Moon, Mars (`-m`) and Titan
   (`-t`) as structs of gravity, engine, air and wind, ground made from a site number, three
   landers with a full tank after each crash, the best five scores of each world in
   `LANDER.DAT`, and `-a`, in which an automatic pilot flies. Decided by Brad on 2026-12-09:
   one screen and no close-up, paddles left off for now, any gravity and ground by design
   with options for Mars and Titan, three landers. The program is on C: (59 KB, which
   leaves 132 KB free there); its source is not, because the two files are another 50 KB
   and C: would then have room for no saved picture. Left for later: a throttle on a
   paddle (`-p`), a close-up near the ground (needs scrolling in the library), and the two
   paddle games.
9. **System inspector.** Live memory map, DUART state, a logic-probe view of the joystick
   and paddle lines, video and audio timing, a benchmark.

Built outside this list (2026-11-29, board revision 2): **`record`**, which records the
audio input to a WAV file on the card, and `sdplay` playing WAV files (`docs/rev2-plan.md`,
"Audio input"; the user's guide, chapter 4).

## Systems and connections

10. **Z-machine interpreter.** Infocom-format story files from the SD card.
11. **Operating systems.** Serial A was released to programs for this. Candidates:
    CP/M-68K (a period software library), FUZIX (a real multitasking Unix-like on the
    68000), or a home-grown preemptive kernel on the HSYNC or DUART timer. More than one
    may be worth doing.
12. **File transfer and a real terminal.** XMODEM/ZMODEM or Kermit over `/dev/ttya`, and
    `term` grown to VT100, so files move without the SD-card shuffle and the Griffin can
    serve as a terminal for other machines.

## The user's guide

13. **A user's guide in the style of the manuals of the time.** Fun, with low-level detail,
    written to connect the reader with every capability of the machine: first power-on,
    the monitor, BASIC, pictures and sound, joysticks and paddles, the serial ports, the
    memory map and registers, and a tour of each program above as it arrives. It
    complements `docs/programmers-guide.md`, which stays the reference.

First draft complete 2026-11-21 (`docs/users-guide/`): ten chapters and five appendices
covering the monitor, the programs on C:, BASIC and the hardware. Each program above adds
its section or chapter when it lands.

An index and a two-sided quick-reference card (the last leaf) were added 2026-11-24. A new
section brings its index entries with it, and the card follows the command, key and BASIC
summaries.

## Releases

The user's guide PDF is a build product and is not checked in. The aim is for GitHub to
build it, the card package (`make card`: `griffin-jr-card.zip`) and the enclosure files,
and publish them as GitHub releases; the checked-in
enclosure STLs go away when that exists. Not started.

## Suggested order

The user's guide first, describing the system and the programs that exist today (monitor,
SDK examples, BASIC). Then the editor, then the graphics library (the paint program, the
games and the demo sit on it), then the inspector and the debugger. Each program adds its
chapter to the guide when it lands. Nearly made the list: an autorun slideshow or attract mode.
