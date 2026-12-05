# The outside world

This chapter goes around the edge of the board and looks at each socket in turn: what
plugs into it, what the pins carry, and which commands and programs use it.

## The SD card {ix="SD card; `sd`; FAT32; drive D:"}

The microSD card is drive D:, and for most purposes that is all you need to know about it.
You use it with the file commands from chapter 3.

The card must be formatted as FAT32, or as the older FAT16 that small cards use. Cards of
32 GB and under are sold as FAT32. Larger cards are sold in a format called exFAT, which
the Griffin Jr. cannot read, so a large card has to be reformatted as FAT32 on another
computer before you use it.

Put the card in before you connect the power and leave it there until you have
disconnected it. The socket has no way to tell the Griffin Jr. that a card has gone.

The `sd` command asks the card to describe itself.

```{.screen session=sdinfo}
```

The first two lines are the useful ones: the kind of card and how much it holds. The rest
are the card's own records of who made it and when. If a card is giving trouble, `sd` is
the first thing to try, because it starts the card again from the beginning. If `sd`
cannot find the card at all, check that it is pushed fully in.

::: curious
[]{.ix t="SD card!speed"}**Why the card is slower here than in a camera**

An SD card expects to be driven by a chip built for the purpose, which can move millions
of bytes a second. The Griffin Jr. has no such chip. The card's six wires go to CPLD 2,
and the 68000 works them one at a time by program, raising and lowering the clock wire
itself for every four bits that cross.

Done that way, a block of 512 bytes takes about a two-hundredth of a second to read, and
the card moves about 100 KB a second. That is why a picture of 230 KB needs more than two
seconds just to be read.
:::

## The joystick port {ix="joystick; paddles; joystick port; controllers"}

The nine-pin port takes the controllers made for the Atari 2600 and for the Atari,
Commodore and Amiga home computers, which all use the same plug and the same pins.

![The joystick port, looking into the socket on the board.](figures/joyport.svg){width=55%}

| Pin | Joystick | Paddles |
|----|----------|--------------------|
| 1 | Up | |
| 2 | Down | |
| 3 | Left | Button of paddle B |
| 4 | Right | Button of paddle A |
| 5 | | Knob of paddle B |
| 6 | Fire button | |
| 7 | 5 volts | 5 volts |
| 8 | Ground | Ground |
| 9 | | Knob of paddle A |

A joystick is five switches. Each one connects its pin to ground when it is pressed, and
the Griffin Jr. reads the five pins directly.

A pair of paddles is two knobs and two buttons on one plug. The buttons arrive on the
pins a joystick uses for left and right, which is why `joytest` shows them as `L` and `R`.

Pin 7 supplies 5 volts for controllers that need it, through a fuse that resets itself and
limits the current to 200 milliamps. If you build a controller of your own, the five
switch pins are the easy place to start: anything that connects a pin to ground counts as
a press.

Use `joytest` from chapter 4 to check a controller, and `JOY` and `PADDLE` from chapter 7
to use one in a program.

## The keyboard and the mouse {ix="keyboard!sockets; mouse; mouse!sockets; USB; USB!keyboard and mouse"}

The two USB sockets on the front edge are for a keyboard and a mouse. They are alike, so
either device goes in either socket. Both can be plugged in and pulled out with the power
on: the Griffin Jr. notices within a second or so, and the last two lines of `info` say
what it has found. The `Keyboard` line reads `USB` or `none`, and the `Mouse` line reads
`with a wheel`, `no wheel` or `none`.

The sockets are for these two things only. A memory stick or a printer plugged into one
does nothing, and the machine's own storage is still drive C: and the SD card. Plain wired
keyboards and mice are the ones to use. A keyboard with USB sockets of its own, or a
wireless one that comes with a small receiver, may not be recognized.

The mouse does nothing at the prompt or in the editor. Programs read it: `paint`
(chapter 6) draws with it, and `mousetest` from chapter 4 shows what it sends.

::: curious
[]{.ix t="RP2354B; keyboard!how it is read"}**How a key gets from your finger to the 68000**

A USB keyboard is a small computer, and talking to it takes a good deal of program. The
68000 does not do that work. The sockets belong to the RP2354B, the chip that chapter 1
introduced, and it boils everything down to short messages: two bytes to say that a key
has gone down or come up, and four to say how far the mouse has moved and which of its
buttons are held.

Each byte travels down a pair of wires to CPLD 2, which interrupts the 68000, and the
BIOS reads it from a register and puts the message together. From there on nothing knows
that the keyboard is a USB one. The BIOS turns the key into a letter, makes the repeats
when you hold a key down, and remembers whether Caps Lock is on. It tells the RP2354B to
light the keyboard's Caps Lock light, which is the one thing that goes back the other way.
:::

## The serial ports {ix="serial ports; FTDI cable; baud; serial ports!settings"}

A serial port sends text and data down a wire one bit at a time. It is the oldest and
simplest way to connect two computers, and the Griffin Jr. has two, marked SERIAL A and
SERIAL B on the board.

Each is a row of six pins, laid out to take the common USB serial cable known as an FTDI
cable. The other end of the cable goes into a USB socket on a modern computer, where the
Griffin Jr. appears as a serial device.

![A serial header. The names are those used on an FTDI cable.](figures/serial.svg){width=50%}

Pin 1 is ground, which is the black wire on an FTDI cable. Line the cable up with that and
the rest follow.

The settings never change: 38400 baud, 8 data bits, no parity and 1 stop bit, often
written `38400 8N1`. Baud is the number of bits sent each second, so 38400 baud moves
about 3,800 characters a second. Set the program at the other end to the same.

::: careful
The pins work at 5 volts. Use a USB serial cable sold as "5 V TTL", or one that says it
accepts 5 volt signals. Never connect these pins straight to the nine-pin serial port on
an old PC or modem. Those ports use much higher voltages, of both signs, and they can
damage the Griffin Jr.
:::

### Serial port A {ix="serial port A; BASIC!over the serial port"}

Port A is the general-purpose port. Only three of its pins are connected: ground, and one
wire in each direction.

At start-up the BIOS sends the self-test report from chapter 2 out of this port. After
that the BIOS does not touch it, and it belongs to whatever program wants it:

- **`term`** makes the Griffin Jr. a terminal for the computer at the other end.
- **`basic -s`** runs BASIC with the serial port as its keyboard and screen, so that you
  can use BASIC on the Griffin Jr. from a window on another computer. To finish, type
  [Ctrl]{.key} + [D]{.key} at the far end.
- **`sstv`** watches the port while it is sending, and stops if an [ESC]{.key} arrives.
- **`srec`**, a monitor command, receives a program sent from another computer. Chapter
  12 describes it.

To watch the self-test report, connect the cable, open a terminal program on the other
computer at 38400 8N1, and press RESET on the Griffin Jr.

### Serial port B {ix="serial port B"}

Port B is wired exactly as port A is, with ground and one wire in each direction, so the
same kind of cable fits it. The BIOS leaves it entirely alone, and none of the programs
that come with the machine use it. It is there for a program of your own that wants a
serial port to itself, and such a program has to set the port up before using it.

## Video and audio {ix="video; composite video; NTSC; video!how the signal is made"}

The Griffin Jr. has two sockets for a screen, and they show the same picture. You can use
either, or both at once.

The yellow VIDEO socket carries the picture as composite video, the signal that the
yellow input of a television expects, and it follows the NTSC standard. The audio socket
is described in chapter 9.

Composite video sends the whole picture down one wire, with the color folded in on top
of the brightness. A television has to pull the two apart again and never quite manages,
which is why fine detail on a composite picture shows fringes of false color.

If the fringes bother you and the colors do not matter for what you are doing,
`mode 320 mono` from chapter 3 switches the color off, and the fringes go with it.

### The HDMI socket {ix="HDMI; video!HDMI; 80 columns!on HDMI"}

The HDMI socket is for a modern television or monitor. It carries the picture and the
sound in one cable, as a picture 640 pixels across and 480 down, which is a size every
such screen is built to accept. The Griffin Jr.'s picture has 240 lines, so each one is sent twice.

What you see is a copy. The RP2354B watches every pixel on its way to the VIDEO socket,
keeps the last whole frame, and sends that. The copy is exact, where a composite picture
never is: there are no fringes of false color, and each of the 640 pixels of `mode 640`
gets a place of its own, so 80 columns are as sharp as the screen can make them.

The price is time. The copy is one or two frames behind, a thirtieth of a second at most,
before the screen adds any delay of its own, and many modern televisions add more. The
VIDEO socket has no such wait: a pixel written to memory is on a composite screen the next
time the beam passes it. For typing and for most programs you will not notice. For a fast
game with a joystick, composite is the socket to use.

### A monochrome monitor for 80 columns {ix="monochrome monitor; monitor!monochrome; 80 columns!choosing a screen for"}

A monochrome monitor is a screen made for computers that shows one color only, usually
green, amber or white. It takes the same composite signal through the same kind of
socket, so you connect it to VIDEO exactly as you would a television. Because it has no
color to pull apart from the brightness, it can show much finer detail than a color set,
and the 80-column screen of `mode 640` was planned with one in mind. The monitors sold
for the home computers of the early 1980s are the kind to look for.

In `mode 640` the Griffin Jr. sends no color at all, so a color television shows the wide
screen in black and white too. How sharp it looks there depends on the set.

The wide screen puts 640 pixels on each line, and a monitor may hide the first and last
few behind the edges of its tube. If letters are missing at either side, the `margin`
command from chapter 3 moves the text inward.

::: curious
**A picture with no video chip**

Most computers leave the making of a television signal to a chip built for the job. In
the Griffin Jr. the two CPLDs do it between them. CPLD 1 counts out the pixels, the
lines and the frames, so it knows at every instant what the television should be drawing.
CPLD 2 turns that into eight on-or-off wires: four carry the brightness of the pixel as a
binary number, three carry the ripple that chapter 8 described as the color, and one
carries the pulses that tell the set where each line and each frame begins.

Each of the eight wires goes through a resistor to one meeting point, where they add up
to a single voltage, and a transistor passes that voltage on to the socket. The resistors
do the arithmetic. The wire for the largest part of the brightness has the smallest
resistor and so the most say, the next has a resistor twice the size and half the say,
and so on down.
:::

## Power {ix="power; USB-C; fuses"}

The USB-C socket takes in 5 volts. Use a charger marked 2 amps (2 A) or more, because the
board can draw more than 1 amp once a keyboard, a mouse and an HDMI screen are plugged
into it, and each of those takes its power from the board. A USB port on a computer is
not made to give that much. A computer would not see the Griffin Jr.'s files or keys
through this socket in any case, and the serial ports are the way to connect the two.

A fuse that resets itself cuts the power if something on the board goes wrong. The two
USB sockets and the HDMI socket each have a limit of their own as well, so a faulty
keyboard or mouse cannot take more than its share. A small supervisor chip holds the
processor in reset until the voltage is high enough to run on. If the red light is on but
the machine keeps restarting, the supply or the cable is too weak. Try a shorter cable or
a stronger supply.

::: curious
[]{.ix t="RP2354B!its own program; USB-C!data wires"}**What the other wires of the power socket are for**

A USB-C socket has wires for data beside the ones for power, and on the Griffin Jr. they
go to the RP2354B alone. That chip runs a program of its own, kept inside it, and those
wires are how a new copy of the program is put in from another computer. The 68000's
software, the BIOS and drive C:, does not travel that way. It lives in the ROM chips, and
the appendix on updating the BIOS covers it.
:::
