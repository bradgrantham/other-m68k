# Talking to the monitor {ix="monitor"}

The program that prints `C:/>` and waits for you is called the monitor. It is part of the
BIOS, so it is there from the moment the Griffin Jr. starts. You type a command and press
[Enter]{.key}, the monitor carries it out, and then it prints the prompt again to show
that it is ready for the next one.

This chapter covers the commands you will use every day. Each is short enough to try as
you read, and trying them is the quickest way to learn them.

## Your first commands {ix="`help`; capital and small letters"}

Type `help` and press [Enter]{.key}.

```{.screen session=help}
```

Each line is a group of commands, with the name of the group at the left. There is no need
to learn them now, because this chapter and the ones after it go through the commands a
few at a time.

`help` can tell you more. Follow it with the name of a group and it lists that group with
a few words about each command; follow it with a command and it tells you about that one.

```{.screen session=help_files}
```

In these lines a word in capitals stands for something you supply, such as the name of a
file, and square brackets mark a part you can leave out.

Some commands print more lines than the screen can hold. When that happens the list stops
after each screenful and waits. Press any key to see more, or [ESC]{.key} to stop.

Capital and small letters are the same to the monitor, so `HELP`, `help` and `Help` all
work. The same goes for the names of programs and files.

If you type something the monitor does not know, it says so and nothing else happens.

```{.screen session=unknown}
```

The second line of the answer is a reminder that a word which is not a command may still
be the name of a program or a script, and it lists the three places where the monitor
looked for one. Later sections of this chapter explain both.

You cannot harm the Griffin Jr. by typing. Only three commands can erase what is stored on
a drive or in the ROM, which are `del`, `format` and `flash`, and the last two ask before
they act.

### Lights and sound {ix="`beep`; `led`; `ticks`; frames; lights!switching"}

Now make the machine do something you can see and hear.

```{.screen session=firsts}
```

`beep` plays a short tone through the audio socket.

`led` switches the two green lights: `led 1` lights LED0, `led 2` lights LED1, `led 3`
lights both and `led 0` puts them out.

A television does not show one steady picture. It draws the whole screen again from top
to bottom many times a second, and each complete drawing is called a **frame**. `ticks`
prints a counter that goes up by one for every frame. There are 60 frames a second, which is why the second number above is larger
than the first. Type `ticks`, count ten seconds and type it again, and the two numbers
will be about 600 apart.

::: curious
[]{.ix t="hexadecimal"}**The monitor counts in hexadecimal**

The numbers you give to the monitor's commands are in hexadecimal, or hex for short, and
so are the addresses and bytes it prints. Hex is counting in sixteens. It uses the digits
0 to 9 and then the letters `a` to `f` for ten to fifteen.

| Hex | 1 | 9 | a | f | 10 | 1f | 20 | 64 | ff | 100 |
|---|---|---|---|---|---|---|---|---|---|---|
| Decimal | 1 | 9 | 10 | 15 | 16 | 31 | 32 | 100 | 255 | 256 |

Computers are built from switches that are either on or off. One hex digit stands for
exactly four of those switches and two hex digits stand for one byte of memory, which
makes hex the easiest way to write down what is inside the machine.

It makes no difference for `led`, because 0 to 3 are the same either way. It will matter
later in this chapter, where `20` means thirty-two. Counters meant for people, such as
`ticks` and the file sizes in a listing, are printed in ordinary decimal, and the `date`
and `margin` commands take ordinary decimal numbers too.
:::

[]{.ix t="`cls`; `info`"}Two more commands are useful right away. `cls` clears the screen, and `info` prints the
facts that identify your machine.

```{.screen session=info}
```

The first line gives the version of the BIOS. Each line after it names one thing and says
how it stands: the ROM and the result of the check on it, the memory and how much of it
programs can use, the two drives, the screen and its margins (both are explained later in
this chapter), the clock, serial port A, the keyboard and the mouse. The last line reads
`no wheel` for a mouse that has none, and `none` if no mouse is plugged in.

`info hw` prints a second list instead, of registers and counters. It will mean more once
you have read chapter 11.

## Typing and fixing mistakes {ix="keys!at the prompt; `history`; Tab key; ESC key!at the prompt"}

Nothing happens until you press [Enter]{.key}, so you can change a line as much as you
like before then.

| Key | What it does |
|----------|--------------------|
| [←]{.key} [→]{.key} | Move the cursor along the line |
| [Home]{.key} [End]{.key} | Jump to the start or the end of the line |
| [Backspace]{.key} | Rub out the character before the cursor |
| [Delete]{.key} | Rub out the character under the cursor |
| [Ctrl]{.key} + [U]{.key} | Rub out the whole line |
| [Ctrl]{.key} + [K]{.key} | Rub out from the cursor to the end |
| [Ctrl]{.key} + [W]{.key} | Rub out the word before the cursor |
| [↑]{.key} [↓]{.key} | Bring back lines you typed earlier |
| [Tab]{.key} | Finish the word for you |
| [ESC]{.key} | Stop a long listing or a file copy. At a pause in a listing, any other key goes on |

[]{.ix t="keys!repeating; Caps Lock key"}A key you hold down repeats, here and everywhere else on the machine: after half a second
it starts again and goes on twenty times a second until you let go. If you would like it
sooner or faster, the `keyrate` program in chapter 4 changes both. [Caps Lock]{.key}
works as it does on any keyboard, and the keyboard's own light shows when it is on.

The monitor remembers the last 32 lines you typed. Press [↑]{.key} to step back through
them, change one if you like, and press [Enter]{.key} to use it again. If you want to see
them all at once, the `history` command lists them.

```{.screen session=history}
```

[Tab]{.key} saves typing. Type the first few letters of a command, a program or a file
name and press [Tab]{.key}. If only one name starts that way, the monitor fills in the
rest. If several do, it fills in as much as they have in common, and pressing
[Tab]{.key} a second time shows you the choices.

::: try
Type `pl` and press [Tab]{.key}. The monitor completes it to `PLASMA`, the name of a
program on drive C:. Press [Enter]{.key} to run it, and press any key when you have seen
enough.
:::

## Drives, files and directories {ix="files; drives; drive C:; drive D:"}

A **file** is a named piece of stored information, such as a program, a picture or a page
of text. A **drive** is a place that holds files, and the Griffin Jr. has two of them.

**Drive C:** is inside the ROM chips, so it is always there. It holds 768 KB, and the
programs that come with the Griffin Jr. live on it.

**Drive D:** is the microSD card. It holds far more than C:, and you can take it out and
carry it to another computer.

### Listing files {ix="`dir`; files!listing; ELF file (`.ELF`)"}

`dir` lists the files in the place where you are.

```{.screen session=dir}
```

Each line gives a file's name, its size in bytes, and the date and time it was last
changed, with the date written as year, month and day. The last line counts the files and
adds up their sizes.

The three letters after the dot tell you what kind of file it is. Files ending in `.ELF`
are programs, files ending in `.CMD` are lists of monitor commands, and `.TXT` is plain
text.

### Reading a file {ix="`cat`; files!reading"}

`cat` prints a text file on the screen.

```{.screen session=cat}
```

A file longer than the screen scrolls by faster than you can read it, and pressing
[ESC]{.key} stops it.

### Changing drives {ix="drives!changing; prompt!question mark in"}

To go to a drive, type its name. The prompt changes to show where you are now.

```{.screen session=drives}
```

You can also name a drive without going there. From drive C:, for example, `dir D:` lists
the card and leaves you where you were.

The card in these pictures holds a few files that were made for this guide, so your own
card will show something different.

If the prompt shows a question mark, as in `D:?>`, the Griffin Jr. cannot read that drive.
For D: this means that there is no card in the socket, or that the card is not formatted
as FAT32.

### Directories {ix="directories; `mkdir`; `cd`; `rmdir`; file names"}

A **directory** is a named group of files inside a drive, and it is what other computers
call a folder. A card can hold thousands of files, and directories keep them tidy.

`mkdir` makes a directory, `cd` moves into one, and `rmdir` removes one once it is empty.
`cd ..` moves back out, and `cd` by itself prints where you are.

```{.screen session=cd}
```

The full name of a file gives its drive, then its directories, then its name, with slashes
between them: `D:/GAMES/PONG.ELF`. You can use a full name anywhere a file name is wanted.
If you leave out the drive or the directory, the monitor uses the ones shown in the
prompt.

Names can be up to 63 characters long. A name with a space in it must go in double quotes,
as in `cat "My notes.txt"`, so that the monitor does not take it for two names.

### Copying, renaming and deleting {ix="`copy`; `ren`; `del`; files!copying; files!renaming; files!deleting"}

| Command | What it does |
|----------|--------------------|
| `copy FROM TO` | Makes a copy of a file. `TO` can be a new name, a directory or a drive |
| `ren OLD NEW` | Gives a file a new name, or moves it to another directory on the same drive |
| `del NAME` | Deletes a file for good |

Here a file is copied from the card to drive C:, renamed, listed and then deleted.

```{.screen session=files}
```

::: careful
`del` does not ask first, and there is no way to get a deleted file back.
:::

### Many files at once {ix="wildcards (`*` and `?`)"}

Two special characters can stand in for parts of a name. A star `*` matches any run of
characters, and a question mark `?` matches any one character.

```{.screen session=wild}
```

These work with `copy` and `del` as well. `copy D:*.ELF C:` copies every program on the
card to drive C: in one go. `del *.TXT` deletes every text file in the current directory
just as quickly, so read that one twice before you press [Enter]{.key}.

::: curious
[]{.ix t="drive C:!in the flash chips; flash memory!wear"}**Where is drive C:?**

The two ROM chips hold 1 megabyte between them. The BIOS takes the first 256 KB, and the
rest is laid out like a small disk. That is drive C:.

Flash memory can only be erased a block at a time. On the Griffin Jr. a block is 8 KB, and
erasing and rewriting one takes about a tenth of a second, during which the machine can do
nothing else. That is why writing a file to C: is slower than reading one, and why sound
that is playing at that moment will stutter.

Each block can be erased about 100,000 times before it wears out. Ordinary use will never
come near that, but a program that rewrites a file over and over should keep it on the SD
card instead.
:::

## Running programs {ix="programs!running; arguments"}

To run a program, type its name without the `.ELF`.

```{.screen session=hello}
```

`hello` prints some facts about the machine and then waits for a key. When a program ends,
the prompt comes back.

The monitor looks for a program in three places: first the directory you are in, then
drive C:, then drive D:. This is why the programs on C: work wherever you happen to be.

Many programs need to be told what to work on. You put that after the program's name with
a space between, as in `bmpview D:PHOTO.BMP`, and the words after the name are called
**arguments**. Chapter 4 describes each program and the arguments it takes.

If a program gets stuck and will not give the prompt back, press the NMI button.

## The clock {ix="clock; `date`; date and time"}

The Griffin Jr. keeps the date and time and stamps them on every file it writes. It has
no battery, though, so the clock starts unset each time you plug in the power.

```{.screen session=date}
```

`date` by itself shows the clock and offers to change it, and pressing [Enter]{.key}
leaves it alone. `date` followed by a date and a time sets the clock in one step. The time
uses the 24-hour clock, so half past two in the afternoon is `14:30`.

If you never set the clock, the machine still works, but every file it writes is stamped
January 1, 2026.

## Setting up the screen {ix="screen!setting up; television!fitting the picture to"}

Two commands fit the screen to your television and to your taste. One changes the size of
the text, and the other keeps the text away from the edges of the picture that your set
hides. Both settings are forgotten at a reset, but the section on `AUTOEXEC.CMD` later in
this chapter shows how to have them made again every time the machine starts.

### Wide text {ix="`mode`; 80 columns; columns of text; text!53 or 80 columns; screen!640 wide; colors!switching off"}

The screen you have used so far holds 53 characters on a line, in white on blue. The
command `mode 640` changes it to 80 characters on a line, and `mode 320` changes it back.

```{.screen session=mode}
```

![The wide screen after `mode 640`, `help`, `help files` and `dir`.](shots/mode640.png){width=86%}

In the wide mode the Griffin Jr. draws 640 pixels across the screen where it normally draws
320, so there is room for 80 narrower letters. The price is color. A television cannot
show color in detail that fine, so the wide screen is black, white and grays. When you
change from one mode to the other, everything on the screen is drawn again in the new
size and nothing is lost.

Eighty columns want a sharp picture. A screen on the HDMI socket shows them exactly, and so
does a monochrome monitor, the one-color kind that chapter 10 describes. An ordinary
television on the yellow video socket may blur the narrow letters into one another, and
there 53 columns is the better choice.

`mode` takes a second word when you want something other than the usual pairing:

| Command | What you get |
|----------|--------------------|
| `mode 320` | 53 columns in color. This is how the machine starts |
| `mode 640` | 80 columns in black and white |
| `mode 320 mono` | 53 columns in black and white. With the color switched off, a television stops putting colored fringes on the letters, and the text looks sharper |
| `mode 640 color` | 80 columns with the color left on. A color television turns letters this fine into bands of false color |
| `mode` | Shows which mode is on |

Programs that draw in color, such as `plasma` and `bmpview`, need the 320-pixel screen.
They switch to it by themselves, and when they end the Griffin Jr. puts back the mode you
chose. The one exception is BASIC, which chapter 7 explains.

### Margins {ix="`margin`; margins; television!edges of the picture; screen!edges cut off"}

A television does not show quite all of the picture it is sent. A little at each edge
falls outside the visible part of the screen, and some sets lose more than others. If the
first letters of every line are missing, or the top line is out of sight, tell the Griffin
Jr. how much your set hides and it will keep its text inside what you can see.

```{.screen session=margin}
```

`margin` takes four numbers: how many pixels to stay clear of at the left, the top, the
right and the bottom. They are ordinary decimal numbers, and they count pixels of the 320
by 240 picture whichever mode is on. The reply tells you how much of the picture is left
and how many columns and lines of text fit into it. The wide screen gives up columns to
the same margins, and with these it has 74.

![The screen after `margin 18 10 6 8` and `dir`. On a television that needs these margins, the blue border is the part you cannot see.](shots/margin_dir.png){width=62%}

To find the numbers for your set, start with a guess and correct it. A character is 6
pixels wide and a line of text is 10 pixels high, so if three letters are missing from the
start of each line, the left margin wants to be about 18. Type `dir` or `help` to put text
right across and down the screen, and adjust the four numbers until all of it shows. The
text is drawn again in its new place each time, so nothing is lost while you experiment.

`margin` by itself shows the setting, and `margin 0 0 0 0` goes back to using the whole
picture. The monitor refuses margins so large that fewer than 40 columns and 20 lines of
text would be left.

The editor and `bmpview` keep inside the margins as well. A program that fills the screen
from edge to edge, such as `plasma` or a drawing made in BASIC, still fills it, and loses
its edges as any television picture does.

## Scripts {ix="scripts; CMD file (`.CMD`); `echo`"}

A **script** is a text file of monitor commands with a name ending in `.CMD`. When you
type its name, the monitor carries out each line as if you had typed it yourself.

Here is one from the guide's card, followed by what happens when it runs.

```{.screen session=script}
```

Lines that start with `#` or `;` are notes for people, and the monitor skips them. `echo`
prints the rest of its line on the screen. A script can run programs and it can run other
scripts, and you can stop one between lines by pressing [ESC]{.key}.

### AUTOEXEC.CMD {ix="`AUTOEXEC.CMD`"}

One script is special. If drive C: has a file named `AUTOEXEC.CMD`, the Griffin Jr. runs
it every time it starts. This is the one that comes with the machine.

```{.screen session=autoexec}
```

Everything but the last line is a note. The last line prints the message you saw on the
opening screen.

Here are some things you might put in your own:

- `date`, so that the Griffin Jr. asks you for the date and time whenever it starts.
- `D:`, so that you start on the SD card.
- A `margin` line with the numbers that suit your television, or `mode 640` if you prefer
  the wide screen, so that the screen is set up the same way every time.
- A `keyrate` line such as `keyrate 250 30`, if you have found a key repeat that suits you
  better than the one the machine starts with (chapter 4).
- The name of a program, so that it runs at once. A Griffin Jr. that starts straight into
  a game or a slide show is one line away.

To write a script, or to change this one, use the editor: `edit C:AUTOEXEC.CMD`. Chapter 5
describes it. You can also write a script on another computer, save it to the SD card as
plain text, and copy it across:

```
copy D:AUTOEXEC.CMD C:
```

If your new `AUTOEXEC.CMD` turns out to be a mistake, remember that holding [ESC]{.key}
during the memory test skips it.

## Looking into memory {ix="memory!looking at and changing; addresses; `md`; `mb`"}

Everything the Griffin Jr. knows is a number stored at an **address**, and the monitor
lets you look at any address and change what is there. Chapter 11 has the full map of what
lives where. This is a first look.

```{.screen session=md}
```

`md` stands for memory dump. The command `md e00000 20` shows hex 20 bytes, which is 32,
starting at address `e00000`. Each line begins with an address and then shows eight bytes
in hex. At the end of the line are the same eight bytes again as characters, with a dot
for any byte that is not a letter, a digit or a sign.

Address `e00000` is where the ROM starts, so the first command shows the opening bytes of
the BIOS.

Address `8000` is in RAM, at the place where your programs go. Nothing has run there yet,
and the pattern `55 aa` is what the memory test left behind.

`mb` stands for modify bytes. It writes the bytes you give it into memory, starting at the
address. The second `md` shows them in place, and the characters at the end of the line
spell out what was written.

### Painting with numbers {ix="`fill`; pixels"}

The picture on the screen is made of tiny squares called pixels, and it is stored in RAM
with one byte for each pixel. If you change a byte, a pixel changes color. The `fill` command writes the same byte to a whole range of
addresses, which makes it a paintbrush.

::: try
Type `cls`, then these two lines:

```
fill f5100 1900 fa
fill f6a00 1900 38
```

An orange stripe and a green stripe appear across the middle of the screen.
:::

![Two `fill` commands, writing straight into the picture.](shots/paint.png){width=62%}

The first number is the address to start at, the second is how many bytes to fill and the
third is the byte to write. Hex `1900` bytes is 6,400 pixels, which is 20 rows of 320. The
byte `fa` is a bright orange and `38` is green. Try `7a` for sky blue and `0f` for white.
Chapter 8 explains how a byte becomes a color, and `cls` wipes the stripes away when you
have finished.

::: careful
`md` only looks, but `mb` and `fill` change memory, and the monitor will not stop you from
writing over its own working memory below address `8000`. If the Griffin Jr. starts
behaving strangely after an experiment, press RESET. No harm is done.
:::

## When something goes wrong {ix="bus error; fault report; registers!of the processor; `regs`"}

Sometimes the processor is asked to do something impossible. A program might ask for an
address where there is nothing, or try to carry out a byte that is not an instruction.
The Griffin Jr. catches these and tells you what happened, and since nothing lives at
address `800000`, you can cause one yourself.

```{.screen session=fault}
```

The first line names the problem. A **bus error** means that the processor asked for an
address and nothing answered.

The lines after it are a picture of the processor at that moment.

| | |
|-----|--------------------------|
| `PC` | The program counter: the address of the instruction that was running |
| `SR` | The status register: the processor's own switches and flags |
| `fault` | The address that caused the trouble, and whether it was being read or written |
| `D0` to `D7` | The eight data registers, where the processor holds numbers it is working on |
| `A0` to `A7` | The eight address registers, which hold the addresses it is working with |
| `SSP`, `USP` | The two stack pointers, one for the BIOS and one for your program |

After the report the prompt comes back and you can carry on as before. If the report has
scrolled away, `regs` prints it again.

[]{.ix t="NMI button"}Pressing the NMI button prints the same kind of report with `Exception 31` on its first
line. Nothing has gone wrong in that case. The report is there so that the `PC` value can
tell you where the program was when you stopped it.

## The everyday commands {ix="commands!everyday; `reset`"}

| Command | What it does |
|----------|--------------------|
| `help` | Lists the commands in groups. `help files` lists one group, `help copy` explains one command |
| `cls` | Clears the screen |
| `C:` `D:` | Goes to that drive |
| `dir` | Lists files. `dir D:` lists another place, `dir *.TXT` lists matching names |
| `cd NAME` | Moves into a directory. `cd ..` moves out, `cd` shows where you are |
| `mkdir NAME` `rmdir NAME` | Makes a directory, or removes an empty one |
| `cat NAME` | Prints a text file |
| `copy FROM TO` | Copies files |
| `ren OLD NEW` | Renames or moves a file |
| `del NAME` | Deletes files |
| `date` | Shows or sets the clock |
| `mode 320` `mode 640` | Chooses 53 columns in color or 80 in black and white |
| `margin L T R B` | Keeps the text clear of the edges your television hides |
| `NAME` | Runs the program `NAME.ELF` or the script `NAME.CMD` |
| `history` | Lists the lines you have typed |
| `beep` | Plays a short tone |
| `led N` | Switches the green lights, `0` to `3` |
| `ticks` | Prints the frame counter |
| `info` | Prints what the machine is and how it is set up |
| `md ADDRESS LENGTH` | Shows memory |
| `mb ADDRESS BYTES` | Changes memory |
| `fill ADDRESS LENGTH BYTE` | Fills memory with one byte |
| `regs` | Prints the last fault report again |
| `reset` | The same as pressing RESET |

The commands not covered here deal with the SD card, the serial port and the ROM itself.
They come up in chapters 10 and 11, and the appendix lists every command in full.
