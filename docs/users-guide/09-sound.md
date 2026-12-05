# Sound {ix="sound"}

The Griffin Jr. has no sound chip. It has one wire that can be switched on and off very
quickly, a few small parts to smooth the result, and a processor with time to spare.
Speech, music and three-part harmony all come out of that one wire. This chapter explains
how.

## From numbers to sound {ix="samples; sound!samples"}

A loudspeaker makes sound by moving in and out. To play a recording, a computer sends the
speaker a long list of numbers, each one saying how far out the speaker should be at that
instant. Each number is called a **sample**, and if the samples arrive fast enough, the ear
hears a smooth sound.

The Griffin Jr. uses samples from 0 to 255, where 128 is the resting position, and it
sends out 15,700 of them every second. That rate is high enough for clear speech and
pleasant music. It is about the quality of an AM radio.

## One wire and a pulse {ix="sound!how it is made; pulses"}

A sample can have 256 values, but the wire has only two states, on and off. The Griffin
Jr. gets from one to the other with a trick as old as the light dimmer: it switches the
wire so quickly that only the average matters.

For each sample, CPLD 2 switches the wire on for a moment and then off again, and the
length of that moment is the sample. It measures the length in ticks of the board's
oscillator, which come 28.6 million times a second. A sample of 0 holds the wire on for a
single tick, every step up adds one tick more, and a sample of 255 holds it on for 256
ticks. Then the wire rests until the next pulse, which begins 456 ticks after this one
did.

![Five samples, each shown as two pulses in a row, and the level each one gives.](figures/pulse.svg){width=100%}

The pulses go by 62,800 times a second, far too fast to hear. A resistor and a capacitor
beside the audio socket smooth the rapid switching into a level, in the way a heavy
flywheel smooths the kicks of an engine, and what reaches your speaker is the average. A
longer pulse gives a higher level.

Because a pulse can have any of 256 lengths, each of the 256 sample values has a level of
its own. The sample goes to the wire exactly as the program wrote it, and nothing has to
be rounded off on the way.

## Why 15,700? {ix="sound!sample rate; sound!cost to the processor"}

The number is the count of lines the television draws each second. At the start of every
line CPLD 2 sends the processor a signal, and the BIOS answers by handing over the next
sample. CPLD 2 plays that sample as four pulses, one after another, in the time the line
takes to draw, and by then the next sample has arrived. So the picture is the metronome
for the sound, and no separate timer is needed.

It also means sound costs processor time. Answering that signal 15,700 times a second
takes about a quarter of everything the 68000 can do, for as long as sound is playing.
When nothing is playing, the BIOS switches the signal off and the cost is nothing.

## Sound coming in {ix="sound!recording; audio input!how it works; comparator; line level; `info`!audio input"}

The audio input turns sound back into samples, and it does so without a chip made for
the job, in the same spirit as the output. What arrives at the socket is a voltage that
swings up and down with the sound. To measure it, the Griffin Jr. times a race.

Beside the socket is a capacitor, a part that fills with electricity the way a bucket
fills with water, so that its voltage climbs steadily while it fills. At the start of
every line of the picture, CPLD 2 empties the capacitor, lets it start filling, and
begins to count with its fastest clock. A chip called a comparator watches the climbing
voltage and the voltage of the sound, and signals the moment the first passes the
second. CPLD 2 stops counting there. A higher voltage takes longer to reach, so the count
is a measure of the sound at that instant, and the BIOS turns it into a sample of the same
kind that the output plays: a number from 0 to 255, with 128 for silence.

One measurement fits in each line, which is why recording has the same top rate as
playing, 15,700 samples a second. It costs processor time in the same way too. While a
program records, answering the line signal takes about a third of what the 68000 can do.

The input is made for line level, the strength of signal that comes from the headphone
socket of a phone or the output of a tape deck, about 1 volt. A microphone alone is far
too quiet for it and needs an amplifier in between.

::: try
Type `info hw`. The last line, `Audio in`, is the BIOS listening to the input for a
moment and printing the samples it heard. With nothing plugged in it prints `128`,
which is silence. With sound coming in it prints the lowest and the highest sample
it caught.
:::

The audio socket falls silent whenever the input is being used, because CPLD 2 uses the
same counter for both. The sound on the HDMI socket stops with it.

## Making sound from a program {ix="sound!from a program; BIOS!sound stream"}

A program has three ways to make sound, in order of effort.

**The monitor's `beep`** is the simplest, and BASIC has a `BEEP` of its own.

**BASIC's `SOUND` and `PLAY`**, from chapter 7, give you three voices. BASIC works out
the samples for all three, adds them together and passes the total to the BIOS.

**The BIOS sound stream** is what programs written in C use, and it is how `tune`, `sdplay`
and `sstv` work. The program fills a small buffer with samples and hands it to the BIOS,
which plays it and gives back an empty one. As long as the program keeps the buffers
coming, the sound never breaks. A buffer holds up to 512 samples, which is about a
thirtieth of a second.

A sound file for `sdplay` is nothing more than those samples, one byte each, in the order
they are played. `sdplay` reads them from the card straight into the buffers and has no
other work to do, which is why it can report that it spent most of its time waiting.

::: curious
[]{.ix t="`abench`"}**Reading the abench numbers**

Chapter 4 showed the program `abench`, which measures the cost of sound. Here are its
results again.

```{.screen session=abench}
```

Every line of the picture lasts 912 ticks of the processor's clock. The figure at the end
of each row is how many of those ticks went on sound, and the percentage is what was left
for the program.

The BIOS stream is the cheapest at about 240 ticks, which leaves the program 74 per cent
of the machine. The rows marked "callback" are for programs that ask to be called on every
line so that they can work out each sample at the last moment. That gives the most
control and costs the most. The "empty callback" row is a program that asks to be called
and then does nothing, so it shows what the calling alone costs. The two rows after it
are one small callback written twice, in C and then by hand in the processor's own
instructions, which is the row marked "asm".
:::

## Getting the best sound {ix="audio socket; sound!stutter"}

The audio socket gives a signal at the level that amplified speakers, headphones and the
audio input of a television expect. The same signal goes to both ears. A screen on the
HDMI socket is sent the same sound through its cable, so one with speakers needs nothing
plugged into the audio socket at all.

Sound stutters briefly whenever a file is written to drive C:. Writing to the flash chips
stops everything else for about a tenth of a second at a time, and the sound holds its
last value until the machine comes back. Writing to the SD card does not do this.
