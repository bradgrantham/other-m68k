# docs/users-guide/ - the Griffin Jr. user's guide

A manual for the person at the keyboard, in the manner of the home-computer manuals of the
early 1980s. `CLAUDE.md` at the top of the tree has the writing rules (plain language, the
audience, what must be re-run when the firmware or the program list changes).

```
make            # build/griffin-jr-users-guide.pdf
make screens    # capture every screen again, then build
make clean
```

## How it is put together

| file | what |
|---|---|
| `NN-name.md` | one chapter each, in file-name order |
| `sessions.json` | the emulator sessions the chapters show: what is typed, how long to run |
| `screens.py` | runs the sessions in `emu/build/m68k-emu` on `fw/build/flash.img` and writes `build/screens/NAME.txt` (the console text, from the emulator's `--text-dump`) and `build/shots/NAME.png` (the picture, from its `--screenshot`, so the colors are the emulator's: `generated/palette.h`) |
| `card/` | files for the SD card (drive D:) that the sessions use. The `.BAS` listings and `GREET.CMD` also go into the card package (`make card` at the top level); `screens.py` builds its card from that package, the rest of `card/`, and a picture and a sound it makes itself |
| `card/*.BAS` | the BASIC listings of chapter 7: the chapter prints these files and the sessions run them |
| `figures/board.py` | draws the board tour from `kicad/release/other-m68k.kicad_pcb`. That board is revision C3: `main` is revision 2, whose board is not drawn yet, and chapter 1 and the imprint page say so. The tour, the socket positions and the pinouts of chapter 10 wait for it |
| `figures/diagrams.py` | draws the line diagrams (color chart, color byte, screen addresses, memory map, port pinouts, sound pulses); addresses come from `generated/hw.h` and colors from `generated/palette.h` |
| `filter.lua` | pandoc filter: captured screens, the three kinds of box, key caps, picture paths |
| `guide.typ` | the page design, title page and contents (Typst) |

Nothing a reader sees on a screen is typed into a chapter. A chapter names a session:

````
```{.screen session=help}
```
````

and the build puts in what the emulator showed. A screen captured after `mode 640` (any
line longer than 53 characters) is set smaller, white on gray, as an 80-column screen. `make` runs the sessions again whenever
`flash.img`, the emulator, `sessions.json` or `card/` is newer than the last capture, so a
firmware change shows up in the PDF. The words around a screen still have to be read
against it by hand.

Some sessions depend on timing that a firmware or BASIC change can move: the number in
the guessing game, and the moment at which a moving picture is caught whole. Those
sessions carry a `note` saying what to look at, and `expect` (text that must be on the
screen at the end) stops the build when the guessing game no longer ends as the chapter
says. The emulator stops at the end of a frame, so a picture of a program that rubs out
and redraws each frame is the page as it is at that instant, not what the eye would see.

Other chapter markup:

- ```` ```{.listing file=card/NAME.BAS} ```` prints a file as a listing.
- The first appendix starts with a raw Typst block that calls `#appendices()`; the chapters
  after it are lettered.

- `::: curious`, `::: try`, `::: careful` open a box; `:::` closes it.
- `[ESC]{.key}` draws a key cap.
- `![caption](shots/NAME.png){width=62%}` is a captured picture (a session with
  `"shot": true`); `figures/NAME.svg` is a drawn one.
- Index entries (the index is `18-index.md`, which also holds the "see" entries):
  `## The clock {ix="clock; `date`"}` on a heading indexes the page its section starts on,
  and `[]{.ix t="RESET button"}` indexes the page that point lands on. `;` separates
  entries, `main!sub` makes a sub-entry and backticks mark code. A table wrapped in
  `::: {.ixrows kind=monitor}` or `::: {.ixrows kind=basic}` has the command or BASIC word
  at the start of each row indexed without further marking. A new section or program needs
  its entries; a new row in appendix A or B gets one by itself.
- `19-quick-reference.md` is the card on the last leaf, written directly in Typst
  (`qr-side` and `qr-group` in `guide.typ`). It repeats appendices A and B, the editor's
  keys and the programs' command lines in short form, so a change to any of those is made
  there too. Each side must stay on one page: the PDF's page count is even and the card is
  its last two pages.
- A table without column headings starts with an empty heading row (`| | |`). The number of
  dashes under each column sets its share of the width.

## Tools

pandoc 3.x (Markdown to Typst) and Typst 0.13 (Typst to PDF). Neither is an Ubuntu 24.04
package in a usable version; both are single binaries from their GitHub release pages. The
Makefile looks for `~/.local/opt/pandoc-*/bin/pandoc` and `~/.local/opt/typst-*/typst`, then
for `pandoc` and `typst` on the PATH (`make PANDOC=... TYPST=...` overrides). Also needed:
python3 with Pillow and the `pcbnew` module (KiCad 9), `mkfs.vfat` and `mcopy` for the card
image, and the built emulator, flash image and card package (`make emu flash card` at the top level).

Fonts come from the machine: C059 for the text, Nimbus Sans for headings (both in
`fonts-urw-base35`), DejaVu Sans Mono for listings.

For a banner without `-dirty` in the version line, commit before `make screens`.
