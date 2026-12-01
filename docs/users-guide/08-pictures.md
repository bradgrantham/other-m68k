# Pictures {ix="pictures; screen"}

Everything you see on the screen of the Griffin Jr., text included, is a grid of colored
squares called pixels, and every pixel is one byte in RAM. There is no separate text screen and no fixed set of
shapes. A program that can write a byte to memory can draw anything.

This chapter explains how that works, using nothing but the monitor's memory commands
from chapter 3.

## One byte, one pixel {ix="pixels; pictures!in memory; screen!size; screen!addresses"}

The picture is 320 pixels wide and 240 pixels high, which makes 76,800 pixels, and so the
picture takes 76,800 bytes of RAM. The bytes are stored in reading order: the first byte
is the top left pixel, the next is the pixel to its right, and when a row ends the next row
begins straight after it.

![The screen and the addresses of its four corners.](figures/screenmem.svg){width=92%}

Each row is 320 bytes long, which is hex `140`. So to find a pixel, start at `ed400`, add
hex `140` for every row down, and add 1 for every pixel across.

Type `cls`, and then these four lines:

```
mb f6aa0 0f
fill f8300 140 fa
fill f8580 280 38
fill f8a80 500 7a
```

![One white pixel, then one, two and four rows of color.](shots/rows.png){width=62%}

The `mb` command wrote a single byte and lit a single white pixel near the middle of the
screen. Look closely and you will find it above the stripes. The first `fill` wrote hex
`140` bytes, which is exactly one row, so it drew a line one pixel thick from edge to edge.
The others wrote two rows and four rows.

::: try
Type `fill ed400 12c00 7a`. Hex `12c00` is 76,800, so this fills every pixel on the screen
with sky blue, including the pixels that made up the text. Type `cls` to get the usual
background back.
:::

## How a byte becomes a color {ix="colors!how a byte becomes one; hue; brightness; grays; HSL (hue, color, brightness)"}

A byte is eight bits, and the Griffin Jr. shares them out among three questions: which
hue, color or no color, and how bright.

![The eight bits of a color byte. The number in each box is what that bit is worth within its own group.](figures/byte.svg){width=78%}

**The hue** takes the top three bits, which makes eight hues, numbered from 0 to 7.

| Hue | Name | | Hue | Name |
|---|---------|--|---|---------|
| 0 | Yellow-green | | 4 | Violet-blue |
| 1 | Green | | 5 | Purple |
| 2 | Blue-green | | 6 | Rose |
| 3 | Sky blue | | 7 | Orange |

**The color bit** switches the hue on. When it is 0 the pixel is a gray, and the three
hue bits are ignored.

**The brightness** takes the bottom four bits and runs from 0, the darkest, to 15, the
brightest. For a gray, 0 is black and 15 is white.

That makes 16 grays, and 16 shades of each of the 8 hues, which is 144 colors in all.
The other 112 of the 256 possible bytes are the grays over again, with hue bits that are
not used.

To work out the byte for a color, multiply the hue by 32, add 16 if the color is on,
and add the brightness:

| Color | Hue | Color bit | Brightness | Sum | Byte in hex |
|--------|----|----|----|----------|------|
| Black | | 0 | 0 | 0 | `00` |
| Mid gray | | 0 | 8 | 8 | `08` |
| White | | 0 | 15 | 15 | `0f` |
| Pale yellow | 0 | 1 | 15 | 16 + 15 = 31 | `1f` |
| Green | 1 | 1 | 8 | 32 + 16 + 8 = 56 | `38` |
| Sky blue | 3 | 1 | 10 | 96 + 16 + 10 = 122 | `7a` |
| The screen's deep blue | 4 | 1 | 1 | 128 + 16 + 1 = 145 | `91` |
| Rose | 6 | 1 | 9 | 192 + 16 + 9 = 217 | `d9` |
| Orange | 7 | 1 | 10 | 224 + 16 + 10 = 250 | `fa` |

In hex the sum is hardly needed. The second digit of the byte is the brightness. The
first digit is twice the hue, plus one if the color is on, so every byte whose first
digit is odd is colored and every byte whose first digit is even is a gray.

This is the sum that BASIC's `HSL` does for you. The chart in appendix C shows all the
colors with their numbers, which is quicker than arithmetic when you only want to pick
one.

Keep three things in mind when you plan a picture.

**They are soft.** A color here is a gray with a fixed, modest amount of hue laid over
it. There is a rose and an orange but no strong red, and no yellow stronger than the pale
one at the bright end of hue 0. Dark colors are dark first and colored second.

**They vary from one television to the next.** The pictures in this guide show the colors
an ideal set would make of each byte. A real set will differ somewhat, and its color and
tint controls shift all the hues together.

**They need room.** A television can tell brightness pixel by pixel, but it needs a
little width to tell a hue. A single colored pixel, or an upright colored line one pixel
wide, will not show its true hue. Make colored things two pixels wide or more. The grays
have no such limit, which is one reason the text on the screen is white.

::: curious
[]{.ix t="television!how color is sent; color burst"}**Where the hues come from**

A television is not sent red, green and blue. It is sent the brightness of the picture,
and riding on the brightness is a fine ripple, about three and a half million waves of it
every second. The size of the ripple says how strong the color is, and its timing says
which hue. At the start of every line the Griffin Jr. sends a short burst of plain ripple,
and the set judges the timing of everything on the line against that burst.

CPLD 2 can start the ripple at eight evenly spaced moments within one wave. Those eight
timings are the eight hues, and they are where they are because the board's clock ticks
exactly eight times in one wave. The ripple it makes comes in one size only, which is why
every color has the same modest strength.

One pixel lasts for half a wave. That is too short a sample for a television to judge
the timing, and it is the reason a hue needs two pixels or more.
:::

## Where the text comes from {ix="text!how it is drawn; characters, size of; scrolling; screen!640 wide"}

When the BIOS prints a letter, it draws the letter's shape into the picture, pixel by pixel,
exactly as your own program might. Each character sits in a box 6 pixels wide and 10 high.
Fifty-three boxes fit across the 320 pixels with two pixels to spare, and twenty-four fit down
the 240, which is where the screen's 53 columns and 24 lines come from.

This explains two things you may have noticed. Text and drawings can share the screen,
because both are only pixels. And scrolling the text takes a moment, because the BIOS has to
move nearly the whole picture up by ten rows, which is about 74,000 bytes each time.

The wide screen of `mode 640` uses the same 76,800 bytes in a different way. Each byte
is cut into two halves of four bits, and each half is one pixel with a brightness from 0
to 15 and no color. That doubles the pixels on a row from 320 to 640. The characters
there sit in boxes 8 pixels wide and 10 high, with thicker strokes, and exactly 80 of them
fit across.

::: try
Type `cls`, then `mode 640`, then `fill f5100 1900 f0`. In the wide mode the first hex
digit of a byte is the brightness of its left-hand pixel and the second digit is the
brightness of the right-hand one, so `f0` is a white pixel beside a black one, and the
`fill` paints a band of very fine upright stripes. Try `a5` in place of `f0` for a quieter
pair of grays. Type `mode 320` to come back. The Griffin Jr. draws the screen again from
its text when the mode changes, so the stripes are wiped away.
:::

## Two pages {ix="pages; page 0 and page 1; `page`"}

The Griffin Jr. sets aside room for two complete pictures. Page 0 starts at `ed400` and is
the one you normally see. Page 1 starts at `da800`, just below it in memory. A switch in
CPLD 1 chooses which page goes to the television, and the change takes effect between one
frame and the next, so the screen never shows half of each.

The monitor's `page` command works the switch.

::: try
Run `plasma`, let it play for a moment and press a key. Now type `page 1`. The screen
shows the last picture that `plasma` drew on the other page, frozen. The monitor is still
listening, although you cannot see what you type, so type `page 0` to come back.
:::

Programs use the two pages to move things smoothly, as chapters 4 and 7 described: draw
on the page that is hidden, then swap. A program that does not need two pages can use
page 1's 75 KB as ordinary memory.

::: curious
[]{.ix t="television!sharing the memory; RAM!shared with the picture"}**Sharing the memory with the television**

A television draws its picture one line at a time, 262 lines in each frame and about 60
frames a second, and it cannot wait. While it sweeps across a line, the Griffin Jr. has
to fetch the bytes for that line from RAM at a steady rate of one byte for every pixel.

In many home computers of the 1980s the processor had to stop and wait whenever the
picture needed the memory, and some lost a large part of their speed that way. The
Griffin Jr. does it differently. Time is cut into slots a little over a quarter of a
millionth of a second long. In the first half of every slot the RAM belongs to the picture, and in the second
half it belongs to the processor. The two bus buffer chips from chapter 1 are the gates
that keep the halves apart.

The processor never has to stop, so a program runs at the same speed whether the
television is drawing the top of the screen, the bottom, or nothing at all. That steadiness
is what lets a program count on having exactly the same time for every line, which matters
a great deal for sound, as the next chapter shows.
:::

::: curious
[]{.ix t="frames; `VSYNC`"}**Sixty times a second**

Each time the television finishes a frame and goes back to the top, CPLD 2 sends the
processor a signal. The BIOS uses it to count the `ticks` you met in chapter 3 and to keep
the clock. Programs use it as a steady beat: BASIC's `VSYNC` waits for it, and so does
every game that wants to move at an even speed.

A frame lasts for 262 lines of 912 clock ticks each. That is 238,944 ticks of the
processor's 14.3 MHz clock, which comes to 59.92 frames a second and not quite 60.
:::
