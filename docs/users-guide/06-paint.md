# Painting {ix="`paint`; painting; pictures!drawing; drawing"}

`paint` is the program for making pictures. You draw on the screen with the mouse, the
joystick or the keyboard, in any of the machine's colors, and keep what you have made as
a file on the SD card.

```
paint
```

The screen goes black, with a small cross in the middle and a line of help at the bottom
that goes away after a few seconds. The black is your picture, all 320 by 240 pixels of
it, and the cross is the **pointer**: it marks the spot where you are about to draw. The
middle of the cross is left open so that you can see the pixel under it.

![A picture made with `paint`: a filled sky, three rectangles, an ellipse, two thick lines, some words and a path drawn with the brush.](shots/paint.png){width=62%}

## Pointing and drawing {ix="pointer; `paint`!with the mouse; `paint`!with the joystick; `paint`!with the keyboard; mouse!in `paint`; joystick!in `paint`"}

There are three ways to move the pointer, and all three work at once, so there is nothing
to set up. Use whichever you have plugged in.

| | To move the pointer | To draw |
|------|--------------------|------------|
| Mouse | Move the mouse | Hold the left button |
| Joystick | Push the stick. It moves one pixel, then walks, slowly at first and then faster | Hold the button |
| Keyboard | The arrow keys, which move as the stick does. With [Shift]{.key}, eight pixels at a time | Hold [Space]{.key} |

Hold the button down, move, and a line follows the pointer. That is the brush, the tool
`paint` starts with. Let go and move somewhere else, and nothing is drawn on the way.

The keyboard is the slowest way to cross the screen and the best way to land on one exact
pixel, so it is worth remembering even when you have a mouse: get close with the mouse
and finish with the arrow keys.

If you plug a mouse in after `paint` has started, it begins to work a second or so later.

## The panel {ix="panel, in `paint`; `paint`!panel; `paint`!choosing a color; colors!choosing in `paint`"}

Press [Tab]{.key} and a panel rises over the bottom of the picture. It holds the tools,
the brush sizes and every color. Press [Tab]{.key} again, or press the button with the
pointer on the picture, and the panel goes away and the picture under it is as it was.
(The middle button of a mouse does the same as [Tab]{.key}.)

![The panel. The brush is chosen, at the third size, and the drawing color is a pale yellow.](shots/paint_panel.png){width=62%}

On the left are seven boxes with a letter each, which are the tools. Point at one and
press the button to choose it. The box of the tool in use is white. Under them are four
boxes for the size of the brush.

On the right is the palette: a row for each of the eight hues, running from dark to
bright, and a row of grays at the bottom. Point at a color and press the left button to
draw with it. A thin frame marks the color in use.

Between the two are a pair of overlapping squares. The one in front is the **drawing
color**, which the left button draws with. The one behind is the **background color**,
which is what a new picture is filled with, and which the right button draws with.
Pressing the right button on a color in the palette makes it the background color, and
pressing either button on the two squares makes the colors change places.

You do not have to open the panel to choose something. Every tool has a key, which is the
letter in its box, and the next section lists them. When you change a tool, a size or a
color with a key, a line at the bottom of the screen tells you what is now chosen and
shows the two colors, then goes away.

## The tools {ix="`paint`!tools; brush; lines!drawing in `paint`; rectangles; ellipses and circles; filling an area; text!in a picture"}

| Key | Tool | How to use it |
|--|------|--------------------|
| [B]{.key} | Brush | Hold the button and move. The line is as thick as the brush size |
| [L]{.key} | Line | Press where the line starts, move, and let go where it ends. The line follows the pointer until you let go. With [Shift]{.key} held it stays level or upright |
| [R]{.key} | Rectangle | Press at one corner, move, and let go at the opposite corner. Press [R]{.key} again to change between an outline and a filled rectangle |
| [E]{.key} | Ellipse | Press at the center, move outward, and let go. Press [E]{.key} again to change between an outline and a filled ellipse. With [Shift]{.key} held it is a circle |
| [F]{.key} | Fill | Press inside an area of one color, and the whole area takes the drawing color, out to wherever the color changes |
| [P]{.key} | Pick | Press on any pixel of the picture, and its color becomes the drawing color. The tool you had before comes back by itself |
| [T]{.key} | Text | Press where the words should start and type them. [Enter]{.key} finishes |

While you are dragging out a line, a rectangle or an ellipse, nothing is final. Move the
pointer about until the shape is right, then let go. If you change your mind while the
button is still down, press [ESC]{.key} and the shape is gone.

The brush has four sizes: 1, 2, 4 and 8 pixels. The keys [1]{.key} to [4]{.key} choose
one, and so does the wheel of a mouse. The size also sets how thick the Line tool's
lines and the outlines of rectangles and ellipses are, and how large the letters of the
Text tool are, so there are four sizes of lettering too.

With the Text tool, [Backspace]{.key} rubs out the last letter and [ESC]{.key} throws
away everything typed since you pressed the button. While you are typing, the letter keys
are letters and not tools, so finish with [Enter]{.key} before choosing something else.

These keys change the drawing color without opening the panel:

| Key | What it does |
|------|--------------------|
| [\[]{.key} [\]]{.key} | The hue before or after this one. The grays come after the last hue |
| [-]{.key} [=]{.key} | Darker or brighter |
| [X]{.key} | The drawing color and the background color change places |

## Rubbing out and undoing {ix="undo!in `paint`; `paint`!undo; rubbing out"}

There is no eraser, because the background color does that job. Draw with the right
button of the mouse and the brush paints in the background color, which on a new picture
is black. Without a mouse, press [X]{.key} to make the background color the drawing color,
paint over the mistake, and press [X]{.key} again.

For a mistake you have only just made there is a quicker way. [Ctrl]{.key} +
[Z]{.key} takes back the last thing you did: one stroke of the brush, one shape, one
fill, or one piece of text. Press it again and the thing comes back. `paint` remembers
one step only, so use it before you draw anything else.

::: try
Draw the house in the picture at the start of this chapter. Start with the sky: press
[F]{.key}, choose a blue, and press the button anywhere to fill the whole picture. Press
[R]{.key} twice for filled rectangles and drag out the ground in green and the wall in a
light gray. The sun is a filled ellipse ([E]{.key} twice). The roof is two lines with a
fat brush: press [L]{.key}, then [3]{.key}. Sign it with the Text tool.

If a fill runs away and floods the whole sky with the wrong color, [Ctrl]{.key} +
[Z]{.key} puts it right.
:::

## Saving and opening {ix="`paint`!saving and opening; saving!a picture; BMP file!made by `paint`; pictures!saving"}

[Ctrl]{.key} + [S]{.key} saves the picture. A line at the bottom of the screen asks for a
name. Type one, with `D:` in front to put it on the SD card, and press [Enter]{.key}.

![Saving: the line at the bottom asks for a name.](shots/paint_save.png){width=62%}

You can leave off the ending and `paint` adds `.BMP`. The next time you save, the same
name is offered, so pressing [Enter]{.key} alone saves over the earlier file. Rub the name
out with [Backspace]{.key} to type a different one, or press [ESC]{.key} to go back
without saving.

The file is an ordinary BMP picture. `bmpview` shows it, `sstv` sends it, and a PC or a
phone can open it. It takes 77 KB, so the SD card is the place for pictures: drive C: has
room for only a few.

[Ctrl]{.key} + [O]{.key} asks for a name in the same way and opens that picture. You can
also name the picture when you start the program:

```
paint D:HOUSE
```

If there is no such file yet, `paint` starts a new picture and remembers the name for
when you save. A picture that `paint` saved comes back exactly as it was. Any other BMP
file is fitted to the screen in the nearest colors the machine has, as `bmpview` would
show it, and you can then draw on it.

[Ctrl]{.key} + [N]{.key} starts a new picture, filled with the background color.

[Ctrl]{.key} + [Q]{.key} or [ESC]{.key} leaves. If you have changed the picture since you
last saved it, `paint` asks first: answer `y` to leave without saving, or `n` to go back
to the picture.

## Sixteen grays, twice as wide {ix="`paint`!640 wide; 640-pixel screen!in `paint`; grays!painting in"}

The Griffin Jr. has a second kind of screen, 640 pixels across in 16 grays and no colors
(chapter 8 explains why it is one or the other). To paint on that screen, start the
program with `-w`:

```
paint -w
```

![`paint -w`: the pixels are half as wide, and the palette is the sixteen grays.](shots/paint_wide.png){width=62%}

Everything works as before. The pixels are half as wide, so lettering and the edges of
curves are finer, and the palette is one row of grays. All four color keys step through
them, [\[]{.key} and [-]{.key} toward black and [\]]{.key} and [=]{.key} toward white. The
brush keeps its shape: at size 2 it is four of these narrow pixels across and two lines
high, which looks square on the screen.

A picture belongs to the kind of screen it was made on. `paint -w` opens only pictures it
saved itself.

## All the keys {ix="`paint`!keys; keys!in `paint`"}

| Key | What it does |
|----------|--------------------|
| [←]{.key} [→]{.key} [↑]{.key} [↓]{.key} | Move the pointer. With [Shift]{.key}, eight pixels |
| [Space]{.key} | Draw, as the mouse's left button does |
| [Tab]{.key} | Show or hide the panel |
| [B]{.key} [L]{.key} [R]{.key} [E]{.key} | Brush, Line, Rectangle, Ellipse |
| [F]{.key} [P]{.key} [T]{.key} | Fill, Pick a color, Text |
| [1]{.key} [2]{.key} [3]{.key} [4]{.key} | Brush size 1, 2, 4 or 8 |
| [\[]{.key} [\]]{.key} | Previous or next hue |
| [-]{.key} [=]{.key} | Darker or brighter |
| [X]{.key} | Swap the drawing and background colors |
| [Shift]{.key} while dragging | A level or upright line; a circle |
| [Ctrl]{.key} + [Z]{.key} | Undo, and undo the undo |
| [Ctrl]{.key} + [S]{.key} | Save |
| [Ctrl]{.key} + [O]{.key} | Open |
| [Ctrl]{.key} + [N]{.key} | New picture |
| [ESC]{.key} | Give up the shape or text in hand; close the panel; leave |
| [Ctrl]{.key} + [Q]{.key} | Leave |

::: curious
[]{.ix t="`paint`!and page 1; thin colored lines; `paint`!thin lines have no color"}**Things worth knowing**

The picture you paint is the second page of the screen (chapter 8, "Two pages"), and it
stays there after you leave. Type `page 1` at the prompt to look at it again and
`page 0` to come back, or send it with `sstv --page 1`, without saving it first. It
lasts until another program uses that page.

A colored line drawn with the size 1 brush comes out gray or nearly so on a television.
That is not a fault in the program. A hue takes two pixels side by side to show, for the
reason chapter 8 gives, which is why `paint` starts with the size 2 brush. Size 1 is
right for grays, for white and for upright strokes you want as fine as possible.

The Shift key's circle is round on a television, whose pixels are a little narrower than
they are high. Count its pixels and you will find it wider than it is tall.

A picture is always the whole page, 320 by 240. If you have told the monitor that your
television hides its edges (the `margin` command), the pointer and the panel keep to the
part you can see, but a fill still runs to the true edge and the file has the whole page,
so the picture has no gaps when it is shown somewhere else.

Fill follows an area into every corner, and an area with a great many twists, such as
the gaps in a page of small text, can be more than it can keep track of. It then fills
what it reached and says so. Press the button again in a part that was missed.
:::
