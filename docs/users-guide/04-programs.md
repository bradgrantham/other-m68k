# The programs {ix="programs!supplied"}

The Griffin Jr. comes with a small set of programs. Some are there to be used, some show
off one part of the machine, and a few are short examples left in place for people who
want to write programs of their own. This chapter takes them one at a time.

Most of them are on drive C:, and because the monitor looks there wherever you are, you
can run any of those by typing its name. A few more come as files to copy to the SD card,
and the last section of this chapter describes that package.

| Program | What it does |
|----------|--------------------|
| `edit` | The text editor. Chapter 5 describes it |
| `paint` | The painting program. Chapter 6 describes it |
| `basic` | The BASIC language. Chapter 7 is all about it |
| `hello` | Prints a few facts about the machine |
| `plasma` | A moving pattern of color |
| `demo` | A tour of what the screen can do, a scene at a time |
| `lander` | A game: set a lander down on the Moon, on Mars or on Titan |
| `bmpview` | Shows a picture file |
| `tune` | Plays a piece of music |
| `sdplay` | Plays a sound file from the SD card |
| `record` | Records sound from the audio input to a file on the SD card |
| `joytest` | Shows what the joystick and paddles are doing |
| `mousetest` | Shows what the mouse is doing, and draws with it |
| `keyrate` | Sets how soon and how fast a held key repeats |
| `term` | Turns the Griffin Jr. into a terminal on serial port A |
| `abench` | Measures what sound costs the processor |
| `sstv` | Sends a picture as sound, to a phone or a radio. On the card |
| `fstest` | Checks that files can be written and read back. On the card |
| `ls` `cat` | Programmers' examples. On the card |

Several of the examples below use files from the guide's own SD card: a picture named
`SUNSET.BMP` and a sound named `CHIME.PCM`. Your card will not have these, so put a
picture or a sound of your own in their place. Each section says how to make one.

## hello {ix="`hello`"}

`hello` is the smallest useful program on the drive. You met it in chapter 3. It prints
the size of the picture and where it is kept in memory, how much of it the display shows
(the whole 320 by 240 unless you have set margins), how much room programs have and the
size of the text screen, and then it waits for you to press a key. It is a quick way to
check that programs load and run.

## plasma {ix="`plasma`"}

```
plasma
```

`plasma` fills the screen with slowly swirling bands of color and keeps them moving until
you press a key.

![`plasma`, caught in mid-swirl.](shots/plasma.png){width=62%}

Nothing here is stored as a picture. The program works out the color of every one of its
6,400 blocks afresh for each new picture, about twelve times a second, which is a fair show of what the
68000 can do while the screen is being drawn.

::: curious
[]{.ix t="pages"}**Two pages, and why the picture never tears**

The Griffin Jr. keeps two complete pictures in memory, called page 0 and page 1, and a
switch chooses which one goes to the television. `plasma` always draws on the page you
cannot see. When that page is finished, it flips the switch and starts drawing on the
other one.

Because you only ever see finished pictures, the movement is clean. Chapter 8 shows how to
flip pages yourself.
:::

## demo {ix="`demo`; sprites; pictures!moving; 640-pixel screen!in `demo`"}

```
demo
```

`demo` is a tour of what the Griffin Jr. can put on the screen. It has six scenes and
shows each for about twelve seconds before moving to the next, round and round. Press the
space bar, or the button on a joystick, to move on at once, and [ESC]{.key} when you have
seen enough.

![The first scene of `demo`: every color the machine has.](shots/demo.png){width=62%}

| Scene | What it shows |
|---|--------------------|
| 1 | All 144 colors: the eight hues and the grays, each from dark to light |
| 2 | Six balls bouncing over a landscape, with a new picture sixty times a second |
| 3 | A cube turning in space, built from filled triangles |
| 4 | Words laid over a moving picture, and a line of words traveling along the bottom |
| 5 | The same thin colored figures drawn with a fine pen and with one twice as wide |
| 6 | The 640-pixel screen: fine lines, sixteen grays and 106 letters to a line |

To start at a particular scene, give its number: `demo 5` begins with the thin lines.

Scene 2 uses the two pages you met under `plasma`. The landscape is on both of them, and
for each new picture the program moves the balls on the page you cannot see and then
flips. Before it moves a ball it puts back the piece of landscape the ball was covering,
which is far less work than drawing the whole landscape again, and is how the scene keeps
up with the television.

Scene 5 is worth a look on a real television. The star and the circle on the left are
drawn one pixel wide and those on the right two pixels wide, in the same colors. On the
television the left side keeps its brightness and loses most of its color, and chapter 8
says why. On the emulator both sides look the same.

::: curious
**One library behind all six**

Every scene is drawn by the same set of ready-made routines, which programmers call a
library. It knows how to draw lines, circles, filled shapes and letters, how to copy a
small picture onto a big one, and how to do all of it on either page and at either screen
width. The source of `demo` is `sdk/examples/demo.c`, and it is the place to start if you
want moving pictures in a program of your own. Chapter 12 says more.
:::

## lander {ix="`lander`; games; landing game; Moon, landing on the; Mars; Titan; joystick!in `lander`"}

```
lander
```

`lander` is a game. A lander is falling toward the Moon with an engine, one tank of fuel
and three flat pads to choose from, and your job is to set it down on one of them gently
enough to stand there.

![`lander`, paused on the way down. The engine is firing, the speed across is nearly small enough to land with, and the speed down is not yet.](shots/lander.png){width=62%}

The lander starts at the top left, drifting to the right, and the Moon pulls it down a
little faster every second. You have two controls, and the joystick and the keyboard both
work without anything to set up.

| To | Joystick | Keyboard |
|------|--------------|--------------|
| Tilt the lander left or right | Push the stick left or right | [←]{.key} [→]{.key} |
| Fire the engine | Hold the button, or push the stick up | Hold [Space]{.key} or [↑]{.key} |

The engine pushes the lander toward wherever its top is pointing. Upright, it slows the
fall. Tilted, it pushes you sideways as well, and that is the only way to stop the drift
and to steer toward a pad. A tap tilts the lander by one step, and holding the stick keeps
it turning, right over onto its back if you let it.

The top left of the screen tells you how you are doing. `HEIGHT` is how far the lander's
feet are above the ground beneath them, in meters. `ACROSS` and `DOWN` are its two speeds
in meters a second, with a small arrow to say which way across. Each speed sits on a
green block when it is slow enough to land with and on a red block when it is not. `FUEL`
is the tank, and when it is nearly empty the game beeps at you once a second.

To land, three things must be true at the moment the feet touch:

- both feet are on a pad;
- the lander is upright, or one step from it;
- both speeds are on green, which is less than 2 down and less than 1 across.

Anything else is a crash, and the game says which rule you broke.

A landing scores 10 points for each percent of fuel still in the tank, times the number
written under the pad. The pads marked `x2` and `x5` are narrower than the one marked
`x1`, and the `x5` pad is seldom in an easy place. The pad also gives you a little fuel,
a twentieth of a tank times its number, and then you go on to the next site with what you
have. Each site is rougher than the one before and its pads are narrower, until site 10.

You have three landers. A crash costs one of them, and the next one starts over the same
site with a full tank. When the third is gone the game is over. If your score is one of
the best five, the game asks for your initials and keeps them, with the score, in a file
named `LANDER.DAT` beside the program.

| Key | What it does |
|------|--------------------|
| [P]{.key} | Stops the game until you press it again |
| [R]{.key} | Starts this site again. The fuel you have burned stays burned |
| [ESC]{.key} | Leaves |

::: try
**A first landing**

Aim for the ground before you aim for a pad. Tap left twice, so that the lander leans
against its drift, and hold the engine on until `ACROSS` is near zero. Tap right twice to
stand it up again, and let it fall. From then on fire the engine in short bursts whenever
`DOWN` is more than a tenth of `HEIGHT`: no more than 10 when the height is 100, no more
than 3 when it is 30, and about 1 for the last few meters.

You will probably come down between the pads, and the game will call that a crash. But
"Missed the pad" is a far better thing to read than "Too fast", and once you can come
down softly anywhere, steering is the only thing left to learn.
:::

### Mars and Titan {ix="`lander`!on Mars and Titan; gravity; wind, in `lander`"}

| Type | Where | What is different |
|--------|------|--------------------|
| `lander` | The Moon | No air at all. Nothing slows the lander but its engine |
| `lander -m` | Mars | More than twice the Moon's gravity, so everything happens sooner. The air is thin, but there is wind, and it pushes the lander sideways all the way down |
| `lander -t` | Titan, the largest moon of Saturn | A little less gravity than the Moon and very thick air. A lander that does nothing settles to a steady 9 meters a second, and loses its drift by itself. The wind is gentle, and the air is thick enough for it to carry you along |

![`lander -m -a`: Mars, with the machine flying. It has just landed on the easy pad.](shots/lander_mars.png){width=62%}

On Mars and Titan a line under the fuel says how strong the wind is at this site and
which way it blows. The engine is stronger on Mars, to match the gravity, and the scores
for each world are kept apart.

![`lander -t 5`: Titan, and what is left of a lander that nobody was flying.](shots/lander_titan.png){width=62%}

There are three more things you can put after the name.

| Type | What it does |
|--------|--------------------|
| `lander 7` | Starts at site 7. A site is the same ground every time, so two people can take turns at one and compare |
| `lander -a` | The machine flies, to show how it is done, until you press a key. It flies carefully and wastes fuel, and you will soon beat it |
| `lander -q` | No sound |

They can be put together: `lander -t -a 9` watches the machine land on the ninth site of
Titan.

::: curious
[]{.ix t="`lander`!how it works; fixed point"}**What is real and what is not**

The three gravities are the real ones: 1.62 meters a second, every second, on the Moon,
3.71 on Mars and 1.35 on Titan. The engine is not any real engine. On each world it is
about one and a half times as strong as gravity with a full tank and more than twice as
strong with an empty one, because an empty lander is lighter. The air and the wind are
right in kind and made up in amount.

One pixel of the screen is one meter, which makes the lander 16 meters across, nearly
twice the size of the one that went to the Moon, so that you can see which way it leans.

The game works out the flight sixty times a second, once for every picture the
television shows, and it does so in whole numbers. The 68000 has no arithmetic for
fractions, so a speed is kept as a count of 65,536ths of a meter a second, and the
fraction is thrown away only when the lander is drawn.

The speeds are black figures on colored blocks, and not colored figures, for the reason
chapter 8 gives: a colored line one pixel wide loses its color on a television, and the
strokes of these letters are one pixel wide.

The source is `sdk/examples/lander.c`, with the flight and the rules apart from the
screen in `lander_core.c`. Chapter 12 says how programs like it are built.
:::

## bmpview {ix="`bmpview`; BMP file; pictures!from a file; dithering"}

```
bmpview D:SUNSET.BMP
```

`bmpview` shows a picture file on the screen and waits for a key.

![`bmpview` showing the picture from the guide's card.](shots/bmpview.png){width=62%}

The picture must be a BMP file, which is a simple kind of picture file that almost any
paint or photo program can save. It can be any size. `bmpview` shrinks or enlarges it to
fit the screen and keeps its shape, so a picture that is not the same shape as the screen
gets black bars at its sides or at top and bottom. If you would rather fill the whole
screen and accept some stretching, add `-s`:

```
bmpview D:SUNSET.BMP -s
```

If you have set margins with the `margin` command, the picture is fitted inside them, so
none of it is lost behind the edges of your television.

A photograph can hold millions of colors and the Griffin Jr. has 144, so `bmpview` cannot
give each pixel its true color. Instead it mixes the colors it has, putting pixels of two
nearby colors side by side so that from a little distance they blend into the one it
wanted. This is called dithering, and you can see it if you look closely at the sky in the
picture above.

Some colors are out of reach even of a mixture. The Griffin Jr.'s colors are soft ones,
as chapter 8 explains, and no blend of them makes a strong red. When a picture asks for a
color like that, `bmpview` keeps the brightness and the hue and lets the color be
weaker. A bright red comes out as a dull brick red, but the light and shade of the picture
are kept.

All of this is worked out pixel by pixel as the file is read, and you can watch it happen.
The picture builds up from the bottom of the screen, and one that fills the screen takes
twelve to fifteen seconds.

To make a picture of your own, open it on another computer, save or export it as BMP, and
copy it to the SD card. A picture already cut down to 320 by 240 loads fastest, because
the Griffin Jr. then has less to read and no shrinking to do. One of 640 by 480 takes
nearly three times as long.

## tune {ix="`tune`; music"}

```
tune
```

`tune` plays Beethoven's "Ode to Joy" through the audio socket, printing the name of each
note as it goes. Press any key to stop it.

```{.screen session=tune}
```

There are two voices, a melody and a bass line under it. No recording is involved: the
program works out the shape of the sound wave as it plays, about 15,700 values a second,
and hands them to the BIOS a small batch at a time. Chapter 9 explains how those numbers
become sound.

## sdplay {ix="`sdplay`; sound!from a file; PCM file; `ffmpeg`"}

```
sdplay D:CHIME.PCM
```

`sdplay` plays a recorded sound from a file. Where `tune` makes its sound up as it goes,
`sdplay` reads it from the card, so it can play anything you can record: speech, music or
sound effects. Press any key to stop it before the end.

```{.screen session=sdplay}
```

When the sound ends, `sdplay` reports how long it took against how long it should have
taken. If the two are close, the card kept up and nothing was lost. The last figure is the
share of the time the program spent waiting for the sound to catch up, which is time a
game could have spent on something else.

`sdplay` plays two kinds of file. The first is a WAV file, the kind most computers use
for sound, as long as it has one channel, 8 bits a sample, and 15,700 or 7,850 samples a
second. The second is the same sound with nothing in front of it, called raw sound, which
is what `CHIME.PCM` is. The odd rate is the number of lines the television draws each
second, because the Griffin Jr. sends out one sample for every line. One second of sound
takes about 15 KB of card space, so a three-minute song is under 3 MB.

With the free program `ffmpeg` on another computer, this line turns any sound file into a
WAV file that `sdplay` can use:

```
ffmpeg -i song.mp3 -ac 1 -ar 15700 -c:a pcm_u8 SONG.WAV
```

When card space matters more than quality, make the file at half the rate, with `-ar 7850`
in that line. The file is half the size and the sound is duller, much as a telephone is
duller than a radio. A WAV file says what its rate is, so `sdplay` plays either kind
without being told. A raw file cannot say, so for one at the lower rate you add `-half`:

```
sdplay -half D:SONG.PCM
```

## record {ix="`record`; sound!recording; recording sound; WAV file; audio input"}

```
record D:MEMO.WAV
```

`record` listens to the audio input socket and writes what it hears to a file on the card.
Run a cable with a 3.5 mm plug at each end from the headphone socket of a phone or a radio
to the input socket, start the sound playing, and type the line above. The recording goes on until you press a key.

```{.screen session=recording}
```

While it records, the bottom line shows the time so far and how loud the sound is. The
bar fills from the left as the sound gets louder, and the loudest parts of what you are
recording should fill most of it. If the words `too loud` appear beside the bar, the
sound was more than the input can take, and it will be harsh at those moments when you
play it back. The Griffin Jr. has no volume control for its input, so turn the source down
a little and start again. If only the first few marks ever light, turn the source up.

When you press a key, `record` finishes the file and says how long the recording is. It
is a WAV file, so `sdplay` plays it, and so will another computer if you take the card
there.

```{.screen session=record}
```

There are two things you can add to the command:

| | |
|----------|--------------------|
| `--rate 15700` | Keeps 15,700 samples a second, one for every line of the picture, in place of the usual 7,850 |
| `--time 30` | Stops by itself after 30 seconds. A key still stops it sooner |

The usual rate is good for speech, and a minute of it takes a little under half a
megabyte of the card. Music keeps its high notes better at 15,700, where a minute takes
twice the room. `record` writes only to the card. Drive C: is too small for sound, and
the machine stops for a moment each time it writes there, which would leave gaps in the
recording.

Nothing comes out of the audio socket while `record` is running, because one part of the
machine does both jobs and it can only do one at a time. Chapter 9 explains how the input
works.

## joytest {ix="`joytest`; joystick!testing; paddles!testing"}

`joytest` shows what the controller port is reading, a few times a second, until you press
a key. Use it to check a joystick or a set of paddles, or to find out which way a
controller thinks is up.

For a joystick, add `-j`:

```{.screen session=joystick}
```

The five places stand for up, down, left, right and the fire button. A letter appears
while that switch is closed and a dash while it is open. Here the stick is held to the
left with the button pressed.

For paddles, run it without the `-j`:

```{.screen session=paddles}
```

`A` and `B` are the two paddles. Each reads from 0 at one end of its travel to 1023 at the
other. A question mark after a number means that the Griffin Jr. got no reading from that
paddle, which is what you see on the first line before the first measurement, and what you
see all the time if no paddle is plugged in. The number at the end of the line counts
frames, so you can see how often readings arrive.

The buttons on a pair of paddles show up as the left and right switches.

## mousetest {ix="`mousetest`; mouse!testing; mouse!drawing with"}

`mousetest` shows what the mouse is doing. Run it, move the mouse and press its buttons,
and it prints a line each time something has changed, until you press a key:

```{.screen session=mousetest}
```

`x` and `y` say where a pointer would be on a screen 320 across and 240 down, counted from
the left edge and from the top, and they start in the middle. The three places after them
stand for the left, middle and right buttons: a letter shows for a button that has been
down since the line before, and a dash for one that has not. `wheel` counts the notches
the wheel has turned, upward as you roll it toward you, and `reports` counts the messages
the mouse has sent. Here the mouse went up and to the right, its left button was held
while it came back down, and then the wheel was turned two notches.

If no mouse is plugged in, `mousetest` says so and waits. Plug one into a USB socket and
it carries on.

Add `-p` and the program puts a pointer on the screen:

```
mousetest -p
```

![`mousetest -p`, after a little drawing. The square in the corner shows the color in use.](shots/mousedraw.png){width=62%}

The arrow follows the mouse. Hold the left button down and it draws a line as it goes.
The right button wipes the screen, and the wheel changes the color, as the middle button
does on a mouse that has no wheel. Press any key to leave.

::: curious
[]{.ix t="mouse!how it is read; pointer"}**Where the pointer lives**

The Griffin Jr. itself has no pointer. A mouse does not know where it is, only how far it
has moved, and up to sixty times a second a report of that reaches the BIOS, with the
state of its buttons. The BIOS keeps those reports in a queue, in the order they came, and a program
collects them when it is ready. Adding them up into a position, and drawing an arrow
there, is the program's job, which is why the arrow in one program need not look like the
arrow in another. It is also why a line drawn with `mousetest -p` follows the path your
hand took even if the program was busy for a moment: no report is thrown away until
sixty-four are waiting.
:::

::: curious
[]{.ix t="paddles!how they are read"}**Why the -j?**

A joystick is five switches, and reading a switch is easy. A paddle is a knob that changes
an electrical resistance, and the Griffin Jr. has no direct way to measure that. So it
times something instead: it lets a small part called a capacitor charge up through the
paddle and measures how long that takes. The further you turn the knob, the longer the wait.

The two paddles report back along the same wires as the joystick's up and down switches.
While the Griffin Jr. is timing paddles, a joystick pushed up or down would confuse it,
and so a program has to choose one or the other. `-j` chooses the joystick. Chapter 10 goes
through the port pin by pin.
:::

## keyrate {ix="`keyrate`; keys!repeating; repeat of a held key"}

A key you hold down repeats, and `keyrate` sets how soon and how fast. Typed by itself, it
tells you the setting:

```{.screen session=keyrate}
```

A key begins to repeat when you have held it for half a second, and then it comes twenty
times a second for as long as you hold it. If that feels slow when you are moving through
a long file in the editor, or too quick for your fingers, give `keyrate` two numbers. The
first is the wait before the repeat begins, in thousandths of a second, so that 500 is
half a second. The second is how many times a second the key repeats after that.

```{.screen session=keyrate2}
```

The Griffin Jr. looks after the keys sixty times a second, once for each picture it sends
to the screen, so it cannot keep every time you might ask for. It takes the nearest one it
can keep and tells you what that is, which is why asking for 25 a second gave 30. The wait
can be anything from 17 to 4250, and the rate from 1 to 60.

Two words can stand in place of the numbers. `keyrate off` stops keys repeating
altogether, and `keyrate default` puts back the setting the machine starts with.

```{.screen session=keyrate3}
```

The setting holds for the monitor and for every program you run after it, the editor and
BASIC among them, until you press the reset button or switch off. To have your own setting
made each time the machine starts, put the `keyrate` line in `AUTOEXEC.CMD`, which chapter
3 describes. It prints its answer there as it does here, so the opening screen will show
the setting. [Shift]{.key}, [Ctrl]{.key}, [Alt]{.key} and [Caps Lock]{.key} do not repeat,
whatever the setting.

## sstv {ix="`sstv`; slow-scan television"}

```
sstv D:SUNSET.BMP
```

`sstv` is one of the programs in the card package, so it runs when a card that holds it
is in the socket.

It sends a picture as sound. Slow-scan television, or SSTV, is a way of turning a
picture into a long warbling tone that can travel over anything that carries a voice.
Radio amateurs use it to send pictures around the world, and a close relative of it
carried the first television pictures back from the Moon.

To try it, put a free SSTV app such as Robot36 on a phone, hold the phone near a speaker
connected to the Griffin Jr., and run the command above. Over the next half minute the
picture builds up on the phone, one line at a time.

![The picture `sstv` shows while it is sending.](shots/sstv.png){width=62%}

Without a file name, `sstv` sends whatever is on the screen at that moment, text and all.
Press [ESC]{.key} to stop a picture part of the way through.

A few extra words after the command change what it does:

| Option | What it does |
|----------|--------------------|
| `--mode r36` | Robot 36, which takes 36 seconds. This is what you get if you do not say |
| `--mode r72` | Robot 72. Twice as long, with better color |
| `--mode m1` | Martin M1. Almost two minutes, and a favorite of radio amateurs |
| `--loop` | Sends the picture again and again until you press [ESC]{.key} |
| `--page 1` | Sends page 1 of the screen and not page 0 |
| `--wav D:OUT.WAV` | Writes the sound to a file on the card and plays nothing |

So `sstv --mode r72 --loop D:SUNSET.BMP` sends the picture in Robot 72, over and over.

A picture that arrives slanted means that the app has guessed the speed slightly wrong,
and most apps have a setting to straighten it. A picture with smeared patches means that
the Griffin Jr. was interrupted while sending, which should not happen unless something
else is using the machine.

## term {ix="`term`; terminal"}

```
term
```

`term` turns the Griffin Jr. into a terminal, which is a screen and keyboard for another
computer. Whatever you type goes out of serial port A, and whatever comes in on serial
port A appears on the screen. Press [ESC]{.key} to leave.

```{.screen session=term}
```

Here the line of text was typed on a computer at the other end of the cable. What was
typed on the Griffin Jr. went the other way and is not shown, because a terminal leaves it
to the other computer to send back what it wants you to see. If you want to see your own
typing as well, start it with `term -echo`.

You need a serial cable to use `term`, and the other computer must be set to 38400 baud.
Chapter 10 covers the cable and the settings.

## The programmers' examples {ix="`abench`; examples for programmers"}

Three programs are there mainly to be read. Their source code is part of the software for
the Griffin Jr., and chapter 12 points you to it. Two of them, `ls` and `cat`, do what
monitor commands already do, so they are kept in the card package and not on drive C:.

**`ls`** lists a directory, much as the monitor's `dir` does. The monitor has a command of
its own called `ls`, which is another name for `dir`, and the monitor's own commands
always win. To run the program you must give its full name:

```{.screen session=lsprog}
```

The first line shows the arguments just as the program received them, which is the point
of the example.

**`cat`** prints files, like the monitor's `cat`, and can take several names at once. As
with `ls`, type `cat.elf` to get the program and not the monitor's command.

**`abench`** is on drive C:. It measures how much of the processor is left for a program
while sound is playing, for each of the ways a program can make sound. The numbers matter
if you are writing a game, and chapter 9 explains what they mean. Its lines are longer
than 53 characters, so type `mode 640` first, as was done here, to see them unbroken.

```{.screen session=abench}
```

## Adding and removing programs {ix="programs!adding and removing"}

A program is a file like any other, so you manage programs with the file commands from
chapter 3.

A program does not have to be on drive C: to run. If it is on the SD card, the monitor
finds it there, as long as no program on C: has the same name. Drive C: is small, so the
card is the best place for a large collection.

To put a program on drive C: anyway, so that it is there without the card, copy it across:

```
copy D:GAME.ELF C:
```

To make room, delete one you do not use:

```
del C:ABENCH.ELF
```

Nothing is lost for good by doing this. The programs that came on drive C: are part of the
software for the Griffin Jr., so you can copy any of them back from a card later.

## The card package {ix="card package; `griffin-jr-card.zip`; `fstest`"}

The software for the Griffin Jr. includes a folder of extra files meant for the SD card,
which is also supplied as a single file named `griffin-jr-card.zip`. Copy its contents to
your card on another computer.

| File | What it is |
|----------|--------------------|
| `SSTV.ELF` | The `sstv` program described above |
| `FSTEST.ELF` | A test that writes a file, reads it back and reports whether the two match. Useful when a card or drive C: is in doubt |
| `LS.ELF` `CAT.ELF` | The two programmers' examples described above |
| `GUESS.BAS` and five more | The BASIC programs from chapter 7, ready to run, so that you need not type them in |
| `GREET.CMD` | The script from chapter 3 |
| `README.TXT` | A list of what is on the card |

These are kept off drive C: to leave room there for your own things. If you use one of
them often, copy it to drive C: and it will be there without the card.
