# Meet the Griffin Jr.

The Griffin Jr. is a small computer built around the Motorola 68000, the processor that
ran the first Macintosh, the Amiga and the Atari ST. It is a much simpler machine than any
of those. The whole computer is about a dozen chips on one board, and each chip has a job
you can name.

That simplicity is the point. This is a computer you can learn all the way down: you can
type a command and watch a light come on, or change one number in memory and see one pixel
change color on the screen. This guide starts with plugging things in, and by the last
chapter it has given you the address of every part of the machine.

## The machine at a glance {ix="specifications"}

| | |
|------|----------------|
| Processor | Motorola 68000 running at 14.3 MHz |
| Memory | 1 megabyte of RAM. Your programs get 842 KB of it |
| Built-in storage | Drive C:, 768 KB, kept in the ROM chips. It keeps its files with the power off |
| Card storage | Drive D:, a microSD card |
| Picture | 320 pixels across and 240 down, each pixel any of 144 colors. Or 640 across and 240 down in 16 grays |
| Text | 53 characters across and 24 lines down in color, or 80 across in black and white |
| Video output | Composite video, for an NTSC television or monitor, and HDMI, for a modern display |
| Sound | One channel, 8-bit samples, 15,700 samples a second, from the audio socket and through HDMI |
| Sound input | A socket for recording, at the same 8 bits and up to the same rate |
| Keyboard | USB |
| Mouse | USB. You can do without one |
| Controllers | One Atari-style port for a joystick or a pair of paddles |
| Serial | Two ports, A and B |
| Power | 5 volts through a USB-C socket |

## What you need {ix="keyboard; television; HDMI; power supply; SD card!choosing"}

- **The Griffin Jr.** itself, as a bare board or in its case.
- **A USB-C power supply and cable.** The board needs 5 volts, and with a keyboard, a
  mouse and an HDMI screen plugged in it can draw more than 1 amp, so use a charger
  marked 2 amps (2 A) or more. A USB port on a computer gives less than that and is not
  enough.
- **A USB keyboard.** A plain one with a wire is the kind to choose. A keyboard with extra
  USB sockets of its own, or a wireless one with a small receiver, may not be recognized.
- **A screen**, which can be either of two kinds. One is a television or monitor with a
  composite video input (the yellow socket), which must accept NTSC, the color system used
  in North America, and a video cable with an RCA plug at each end. The other is a
  television or monitor with an HDMI input, and an HDMI cable. Chapter 10 says how the two
  differ, and you can connect both at once.

You can start without the things below, but you will want them before long:

- **Speakers or headphones** with a 3.5 mm plug, or a cable from the audio socket to the
  television's audio input. An HDMI screen with speakers plays the sound by itself.
- **A cable with a 3.5 mm plug at each end**, to record sound from a phone or a radio
  through the audio input.
- **A microSD card** for your own files. It must be formatted as FAT32, which is how cards
  of 32 GB and smaller are sold. A larger card can be reformatted on another computer.
- **An Atari-style joystick or paddles** with a nine-pin plug.
- **A USB mouse**, again a plain one with a wire.
- **A USB serial cable** of the "FTDI" kind with a six-pin socket, to connect the Griffin
  Jr. to another computer.

## A tour of the board {ix="board, tour of the"}

Set the board down with the two push buttons nearest you. The edge by your hands is then
the front, and the edge with the power socket is the back.

![The Griffin Jr. board seen from above.](figures/board.svg){width=100%}

The drawing is of the first Griffin Jr. board, revision C3. The machine this guide
describes is revision 2, whose board has not been drawn yet, so the places of things may
change. The notes below say where the two are known to differ. Revision 2 also has
sockets that are not in the drawing: an audio input, a 3.5 mm socket like the audio
socket, for recording sound; an HDMI socket on the back edge; and two USB sockets on the
front edge, for the keyboard and the mouse, where the drawing has one round socket.

### The back edge {ix="sockets"}

| | | |
|--|------|------------------------|
| 1 | Power | USB-C socket. It powers the board |
| 2 | Serial A | Six pins for a USB serial cable. The start-up report is sent here |
| 3 | Serial B | A second serial port, wired the same way. Nothing built in uses it |
| 4 | Video | Composite video. Use this for most televisions |
| 5 | S-video | On the first board only. Revision 2 has an HDMI socket on this edge |

### The front edge {ix="sockets"}

| | | |
|--|------|------------------------|
| 6 | Keyboard | A round socket on the first board. Revision 2 has two USB sockets here, and the keyboard and the mouse go in either |
| 7 | Audio | 3.5 mm socket. Both ears get the same sound |
| 8 | SD card | microSD socket. The card is drive D: |
| 9 | Joystick | Nine-pin Atari-style port |
| 10 | Lights | A red power light, then two green lights named LED0 and LED1 |
| 11 | RESET | Starts the computer again from the beginning |
| 12 | NMI | Stops a program that will not stop and returns you to the prompt |

### The left edge {ix="JTAG; logic analyzer"}

| | | |
|--|------|------------------------|
| 13 | Logic analyzer | Brings out the main signals for test equipment |
| 14 | JTAG | For loading the two CPLD chips. Used when the board is built |

These two are for building and testing the board, and you will not need either of them to
use the computer.

### The chips {ix="chips"}

[]{.ix t="68000 processor"}**The 68000 processor** is the long chip across the middle, and it does all the computing.
It reads instructions from memory one after another and carries them out, about a million
of them each second.

[]{.ix t="RAM"}**The two RAM chips** hold 1 megabyte between them. RAM is the working memory: programs
run from it, and the picture on the screen is stored in it. It forgets everything when the
power goes off.

[]{.ix t="ROM; flash memory; BIOS"}**The two ROM chips** hold the built-in software, called the BIOS, and also drive C:. They
are flash memory, which keeps its contents without power but can still be rewritten by the
computer when you ask.

[]{.ix t="CPLD"}**CPLD 1 and CPLD 2** are the two square chips. A CPLD is a chip full of simple logic that
is arranged by loading a design into it, and between them these two do the work of several
dozen smaller chips. CPLD 1 decides which chip answers when the processor asks for an
address, and it keeps the picture in step with the television. CPLD 2 looks after the
SD card, the lights, the sound and the pixels of the picture, and it takes in the keys you
press. Between them
they also make the video signal itself, with the help of nothing more than a few
resistors and one transistor.

[]{.ix t="68681"}**The 68681** is the tall chip on the left. It runs the two serial ports, and its spare
pins are put to work reading the joystick.

[]{.ix t="RP2354B; USB; HDMI"}**The RP2354B** is on revision 2 only, so it is not in the drawing. It is a
microcontroller, a small computer in one chip, and it has two jobs at the edge of the
machine. It runs the two USB sockets and tells CPLD 2 about each key you press and each
move of the mouse. It also watches the picture and the sound that the rest of the board
makes and sends a copy of them out of the HDMI socket. It takes no part in the computing:
the 68000 never asks it for anything, and the programs in this guide cannot tell that it
is there.

[]{.ix t="video encoder"}**The video encoder** (15) is on the first board only. It is a chip that turns red, green
and blue signals into a signal a television understands. Revision 2 has no such chip,
because the two CPLDs do that job themselves, and chapter 10 says how.

[]{.ix t="bus buffers"}**The two bus buffers** (16) pass data between the processor and the RAM. The picture and
the processor both need the RAM several times in every millionth of a second, and the buffers
let them take turns without getting in each other's way.

[]{.ix t="oscillator"}**The oscillator** is the clock, and every chip on the board takes its timing from it.
It ticks 28.6 million times a second, a rate chosen because the color signal of a
television is built on exactly one eighth of it. The processor runs at half the
oscillator's rate, which is its 14.3 MHz. (The drawing shows the first board's
oscillator, which ran at 24 MHz.)

::: curious
[]{.ix t="EVEN and ODD sockets; words (16 bits)"}**Why are there two RAM chips and two ROM chips?**

The 68000 moves data 16 bits at a time, but each of these memory chips stores only 8 bits
at each address. So the board uses them in pairs, with one chip holding the upper 8 bits
of every 16-bit word and its partner holding the lower 8 bits.

The 68000 counts its addresses in 8-bit bytes, which gives the upper half of each word an
even address and the lower half the odd address after it. That is why the two ROM sockets
are marked EVEN and ODD on the board.
:::

## Connecting it up {ix="connecting up; switching on and off"}

The Griffin Jr. has no power switch: it starts the moment you plug in the power cable. So
connect everything else first and leave the power until last.

1. Plug the keyboard into one of the two USB sockets. It does not matter which.
2. If you have a mouse, plug it into the other.
3. Connect the screen: the video socket to a television's yellow video input, or the HDMI
   socket to an HDMI input.
4. Connect the audio socket to speakers, headphones or the television's audio input. A
   screen on the HDMI socket gets the sound through the same cable.
5. If you have a microSD card, push it into the card socket until it clicks.
6. Switch the television on and choose the input you used.
7. Plug in the power cable.

To switch off, unplug the power cable. There is nothing to shut down first, as long as no
program is in the middle of writing a file.

::: careful
[]{.ix t="SD card!putting in and taking out"}**Put the SD card in before you connect the power, and leave it there.** The Griffin Jr.
cannot tell when a card is removed, so if you pull the card out while the power is on,
files that were being written can be damaged.

The keyboard and the mouse are not so particular. Either can be plugged in or pulled out
with the power on, and the Griffin Jr. finds it again within a second or so.
:::

::: careful
[]{.ix t="static electricity"}**Static electricity can damage the chips.** If you have a bare board, touch something
metal that is grounded before you pick the board up, and then hold it by its edges.
:::
