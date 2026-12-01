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

## The mouse port {ix="mouse; mouse port; PS/2!mouse"}

The second PS/2 socket takes a mouse with the round six-pin plug. The Griffin Jr. looks
for one about a second after it starts, and the last line of `info` says what it found:
`with a wheel`, `no wheel`, or `none`. A mouse plugged in later is found too, though the
caution in chapter 1 about plugging PS/2 devices in with the power on still holds.

A mouse with a plain PS/2 plug works. So do many USB mice that were sold with a small
green adapter from USB to PS/2, because those mice were built to speak both ways. A USB
mouse that came without one usually speaks USB only, and an adapter will not help it.

The mouse does nothing at the prompt or in the editor. Programs read it: `paint`
(chapter 6) draws with it, and `mousetest` from chapter 4 shows what it sends.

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

The yellow VIDEO socket carries the picture as composite video, the signal that the
yellow input of a television expects, and it follows the NTSC standard. The audio socket
is described in chapter 9.

Composite video sends the whole picture down one wire, with the color folded in on top
of the brightness. A television has to pull the two apart again and never quite manages,
which is why fine detail on a composite picture shows fringes of false color.

If the fringes bother you and the colors do not matter for what you are doing,
`mode 320 mono` from chapter 3 switches the color off, and the fringes go with it.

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

The USB-C socket takes in 5 volts and nothing else. It does not carry data, so plugging
the Griffin Jr. into a computer powers it but does not connect the two.

The board draws up to about 1 amp. A fuse that resets itself protects the board and your
power supply if something goes wrong, and a small supervisor chip holds the processor in
reset until the voltage is high enough to run on. If the red light is on but the machine
keeps restarting, the supply or the cable is too weak. Try a shorter cable or a stronger
supply.
