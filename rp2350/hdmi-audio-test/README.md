# HDMI audio test for a Pico 2

The first experiment of `docs/rp2350-proposal.md` ("Open issues, in order", issues 1 and
2): can an RP2350 send sound in an HDMI stream, and what does it cost at 120 MHz. Written
2026-12-01. **Run on hardware 2026-12-03 and 04: picture and sound on all six displays
tried** ("Results"). What was checked before that, and how, is under "What is checked here".

The firmware sends 640 x 480 at 60 Hz as HDMI (not bare DVI) from the RP2350's serialiser
(HSTX), with a 1 kHz tone as 48 kHz 16-bit stereo. The picture is a 320 x 240 frame store of
Griffin Jr. pixel bytes, converted a row at a time through `generated/palette.h` and doubled
both ways, which is the work the proposed display adapter would do. It measures its own load
and shows it on the screen.

## What you need

* A Raspberry Pi Pico 2 or Pico 2 W (both RP2350A, with the same header). GPIO 12 to 19
  are the only pins HSTX reaches. On a Pico 2 W the wireless chip is left switched off
  and its pins (GPIO 23, 24, 25 and 29) are not touched; the LED is on that chip, so it
  stays dark.
* An HDMI socket on a breakout, with **about 270 ohms in series with each of the eight
  signal wires** if the breakout has none (the Pico DVI Sock and Adafruit's HSTX boards
  have them).
* Displays: at least one, and a television among them if possible. Which displays play the
  sound is half the question.

## Wiring

The order is the Pico DVI Sock's, which Raspberry Pi's example uses:

| Pico 2 pin | GPIO | signal | HDMI type A pin |
|---|---|---|---|
| 16 | 12 | data 0 + (blue, and sync) | 7 |
| 17 | 13 | data 0 - | 9 |
| 19 | 14 | clock + | 10 |
| 20 | 15 | clock - | 12 |
| 21 | 16 | data 2 + (red) | 1 |
| 22 | 17 | data 2 - | 3 |
| 24 | 18 | data 1 + (green) | 4 |
| 25 | 19 | data 1 - | 6 |
| 18, 23 | | ground | 2, 5, 8, 11, 17 |
| 40 (VBUS) | | 5 V to the display | 18 |

Keep the eight wires short and each pair together. Pins 13 to 16 and 19 of the socket
(CEC, DDC, hot plug) stay unconnected: the firmware does not read the display's
capabilities, it sends the one mode every HDMI display has to accept.

For another order, set `HDMI_CLK_BIT` and `HDMI_LANE_BITS` (`src/main.c`, `hstx_setup`): the
serialiser can put any pair on any two neighbouring pins.

### On a breadboard

`breadboard-map.svg` is one layout, hole by hole: the Pico at rows 1 to 20 with its USB
socket at row 1, and a breakout whose odd pins 19 to 1 are at rows 35 to 44 on the left and
whose even pins 18 to 2 are at rows 36 to 44 on the right (Brad's bench of 2026-12-03, with
220 ohm resistors because those were in hand: about 610 mV of swing by calculation, at the
top of the range, where 270 gives about 520). Eight resistors in the open between the two,
24 numbered wires (two of them for the heartbeat LED, below the breakout), and only
insulated wire under the breakout. The map takes its grounds from the Pico's pins by a
chain of wires. The board's power rails serve as well and give more paths: ground a rail
from several of the Pico's ground pins (not pin 33, the analogue ground), check with a
meter that the rail is not split half way along, join the left rail to the right, and take
each ground of the socket to the nearest rail. `breadboard_map.py` draws
it, and before drawing follows every connection from the socket back to the Pico and stops
if a signal does not reach the right pin through exactly one resistor.

## Building

Needs the Pico SDK (2.x; built here with 2.3.1) and `arm-none-eabi-gcc`.

```
cmake -S rp2350/hdmi-audio-test -B build/hdmi-audio-test -DPICO_SDK_PATH=/path/to/pico-sdk
cmake --build build/hdmi-audio-test
```

For a Pico 2 W add `-DPICO_BOARD=pico2_w` to the first line. The only difference is that
the LED is left alone: a program built for the Pico 2 would toggle GPIO 25, which on the
W is the wireless chip's select line.

Two programs come out, the same but for the system clock:

| file | system clock | |
|---|---|---|
| `hdmi_audio_test_120.uf2` | 120 MHz | inside the RP2350's 150 MHz rating; the clock the proposal's USB library wants |
| `hdmi_audio_test_240.uf2` | 240 MHz | outside the rating; the core voltage is raised from 1.10 V to 1.25 V |

Hold BOOTSEL, plug the Pico 2 in, and copy one of them to the drive that appears. The
program runs from RAM, so the faster clock needs no flash timing.

In both, one PLL makes 240 MHz for the system (divided by two or not) and for USB (divided
by five, 48 MHz), and the other makes exactly 126 MHz for the serialiser: a pixel clock of
25.2 MHz, for which 48 kHz sound needs no rounding (N = 6144, CTS = 25200).

## What you should see and hear

* **The picture:** white text on deep blue, as the Griffin's console; a chart of nine bands
  (sixteen greys, then the eight hues at sixteen luminances); a white block moving evenly
  along the bottom edge, a pixel a frame.
* **The sound,** in a cycle of four seconds: the tone from both sides, from the left only,
  from the right only, silence. The screen says which. Each second fades in and out over
  5 ms, so a click is a fault.
* **The figures,** renewed every second on the screen, on the Pico's USB serial port and on
  its UART (GPIO 0, at 115200):

  | line on the screen | meaning |
  |---|---|
  | `core 1 busy N%: preparing N%, handler N%` | the share of one core the picture and the sound take at this clock |
  | `a line: average N clocks, longest N; handler N` | against the clocks in one line, shown above it |
  | `late lines N, jumps N, odd interrupts N` | all three should stay 0 |
  | `N frames/s; samples sent N` | 60.00, and 48,000 more each second |

**A button.** The Pico's BOOTSEL button (or a wire touched from GP10, pin 14, to the ground
of pin 13) changes two things while the program runs, and the screen's last line of text
says where both stand. A tap steps through three modes:

| mode | what is sent |
|---|---|
| 1 | HDMI with sound; the audio InfoFrame says "see the stream", as the specification asks. The mode at the start. |
| 2 | HDMI with sound; the audio InfoFrame says "PCM, 16 bits, 48 kHz" itself, as the two published encoders do |
| 3 | plain DVI: no data islands, no preamble or guard band, no sound |

Mode 2 is for a display that can make sound and does not in mode 1. Mode 3 is for telling a
display that dislikes this HDMI from a poor connection: a picture that drops out in mode 3
as well is the wiring or the signal, not the stream. A display may take some seconds to
follow a change.

Held for a second, the button steps through how hard the eight pins to the socket are
driven: 4 mA with slow edges (how the chip starts, and what Raspberry Pi's example
leaves), 8 mA with fast edges, 12 mA with fast edges, 2 mA. Stronger is for a picture
that drops out; 2 mA is for seeing how much a display that works has in hand. The stronger
settings draw more from the chip, on top of what 220 ohm resistors already ask.

**A heartbeat.** GP9 (pin 12) changes once a second while frames are going out, and eight
times a second if core 0 is alive and the picture has stopped. Wire it through a resistor
(330 ohms, or 220) to the long leg of an LED, the short leg to ground. `HEARTBEAT_PIN`
in `src/main.c` moves it or, as -1, removes it. A Pico 2's own LED does the same; a Pico
2 W's is on its wireless chip and stays dark.

## A USB keyboard and mouse (the `_usb` programs)

Issue 3 of the proposal, added to the same bench: two USB host ports made with PIO, a
keyboard and a mouse, while the picture and the sound go on. Written 2026-12-04 and **run
the same day: a keyboard and a mouse work** ("Results"). Nothing here could check it
without hardware.

`hdmi_audio_test_usb_120.uf2` and `_240.uf2` are the usual programs with this added. They
need Pico-PIO-USB, which is not part of the SDK:

```
git clone https://github.com/sekigon-gonnoc/Pico-PIO-USB
git -C Pico-PIO-USB checkout fe9133f      # 0.6.1, the version TinyUSB 0.18 in SDK 2.3.1 names
cmake -S rp2350/hdmi-audio-test -B build/hdmi-audio-test -DPICO_SDK_PATH=... -DPICO_PIO_USB_PATH=/path/to/Pico-PIO-USB
```

**Wiring.** A USB-A socket has four contacts in a row: VBUS, D-, D+, ground (pins 1 to 4).

| socket | D+ | D- | VBUS (pin 1) | ground (pin 4) |
|---|---|---|---|---|
| A | GP2, Pico pin 4 | GP3, pin 5 | the Pico's VBUS, pin 40 | pin 3 |
| B | GP6, pin 9 | GP7, pin 10 | the Pico's VBUS, pin 40 | pin 8 |

* The data wires go straight to the pins, no series resistor, kept short and together.
* **A resistor from each D+ and each D- to ground: four, of 4.7 k to 8.2 k.** A USB host
  holds both wires low so that it can tell an empty socket from a device. The library
  uses the chip's own pull-downs for that, and on the first RP2350s (stepping A2, erratum
  E9) those cannot hold a pin low once it has been high: the chip's notes ask for 8.2 k or
  less outside. The A4 stepping is said to cure it. The screen shows which chip this is
  ("chip rev A2"). Without the resistors on an A2 chip, expect devices that seem to be
  there when they are not, or that are never seen to leave.
* Find which end of the socket is VBUS before a device goes in: reversed power can kill
  it. A scrap USB cable plugged into the socket tells, by a meter from the socket's pins
  to the cable's wires (red VBUS, white D-, green D+, black ground).
* The devices take their 5 V from the same supply as the Pico. Plugging one in pulls that
  down for a moment; a capacitor of 100 uF or so from VBUS to ground at the sockets helps
  if the Pico restarts when something is plugged in.

**What the screen shows** (the chart is half its height to make room):

| line | meaning |
|---|---|
| `USB: chip rev A2; N HID interfaces, N other; +N -N` | interfaces mounted now, how many of them are neither a boot keyboard nor a boot mouse, and how many have come and gone |
| `keyboard: port A, low speed, 046d:c31c` | where the keyboard is (and `via a hub` if so), its speed, its maker and product numbers |
| `typed: ...` | what has been typed. Caps Lock should also turn the keyboard's own light on and off, which is the host writing to the device |
| `mouse: port B, ...` and `pointer x,y  buttons L.R  wheel N` | and a small square on the picture follows the mouse |
| `reports a second: keyboard N, mouse N, other N` | |

**What to try, and to report for each device:** its make and model; whether it appears, on
either socket; whether it types or moves the square; whether taking it out and putting it
back works; whether the Caps Lock light follows; a keyboard and a mouse at once; a hub, or
a keyboard with one inside; a wireless receiver. And whether the picture or the sound
suffers while USB is busy, and what `core 1 busy` reads (USB is on core 0 and should not
move it).

**What it does and does not do.** TinyUSB's host stack on core 0, over Pico-PIO-USB, with
a second root port added for the second socket (the library allows two; TinyUSB starts one
controller and takes a device on the second port as root port 2, which is the least
certain part). Devices are used in the HID boot protocol, which keyboards and mice are
supposed to offer. An interface that offers neither is only counted: making sense of
those is the firmware work the proposal names as its largest unknown. These programs do
not use the chip's own USB port, so their text goes to the UART only (GP0, 115200).

## What to report

1. For each display: its make and model, whether there is a picture, whether there is
   sound, and whether left and right are the right way round.
2. The figures at 120 MHz, and at 240 MHz if tried.
3. Anything that drifts with time: clicks, a sound that stops after minutes, a block that
   stutters.

## If it does not work

| what happens | try |
|---|---|
| no picture on any display | the wiring and the resistors; then Raspberry Pi's `pico-examples/hstx/dvi_out_hstx_encoder`, which uses the same pins and sends plain DVI |
| a picture, each pixel half as wide as it should be and the right half of the screen wrong | add `-DEXTRA_DEFINES=SCANOUT_EXPANDER_DOUBLES=0` to the `cmake -S` line: the serialiser is not repeating pixels and the firmware writes each twice instead |
| a picture and no sound on one display | first make sure the display can make sound at all (many monitors have no loudspeakers, only a headphone socket; try another source on it); then press the button for mode 2 |
| a picture that drops out, or sound that is distorted | listen in the silent second: crackle there is bit errors, not the tone. Tap the button to mode 3: if the picture still drops out it is the wiring, the cable or the signal level. Hold the button for a stronger drive and see whether it steadies |
| a picture and no sound on any display | report it: that is the answer to issue 1 for this mode, and 720 x 480 is the next thing to try |
| `late lines` counting up at 120 MHz | report the figures: that is the answer to issue 2 |

## Results

**2026-12-03, Brad's bench.** A Pico 2 W on a breadboard wired by `breadboard-map.svg`,
220 ohm resistors, the 120 MHz program, a Philips 276E monitor.

* **Picture: works.** Text, the chart of every colour and the moving block, steady, as
  drawn. So the clock arrangement, the serialiser's and DMA's registers, the pixel
  doubling in the expander (`SCANOUT_EXPANDER_DOUBLES` = 1) and the line layout with its
  HDMI preambles and guard bands are right, on this display.
* **Sound, first day:** two displays played it (the Philips through loudspeakers plugged
  into it, and a portable monitor); a Samsung gave none, and a ViewSonic CDE4302 gave a
  picture that cut in and out and distorted sound. Both turned out not to be the stream:
  see the second day.
* **Load at 120 MHz, from the screen after 48 s:** core 1 busy 51.3% (preparing 45.7%,
  handler 5.6%); a line 1,743 clocks on average of the 3,809 in a line, the longest 4,285;
  late lines 0, jumps 0, odd interrupts 0. The estimate by count was 53 to 61%: the code
  runs at about 1.28 clocks an instruction (1,743 against 1,360), just under the range
  assumed. The longest line is longer than a line, as counted, and the ring absorbs it.
* The screen read 59.98 frames a second. That is the measuring, not the clock: whole
  frames are counted over an interval a little longer than a second. The samples sent
  (2,305,232 at "48 s") agree with 48,000 a second over the same slightly long seconds.
* The heartbeat on GP9 changed once a second before a display was connected.

**2026-12-04, the program with the button** (120 MHz, Pico 2 W, the same breadboard and
220 ohm resistors). Brad's record:

| display | picture and sound | |
|---|---|---|
| Samsung SyncMaster 2494HM | "works great" | silent the day before, also from a MacBook; fine after the monitor's power was cycled |
| ViewSonic VX1755 portable monitor | "works great" | (called an Asus the day before) |
| Philips 276E | "works great" | sound through loudspeakers plugged into it |
| TCL Roku 32S335 television | "works great" | |
| ViewSonic CDE4302, 43 inch commercial display | "works great" | the day before's dropouts and distortion were "a marginal HDMI cable. I swapped cables and clear as day." |
| JVC television, 55 inch class | "works great" | |

* **On every one: both forms of the audio InfoFrame (modes 1 and 2), and all four drive
  strengths**, 2 mA included. So the InfoFrame's form does not matter to these six, and
  the signal has room to spare with 220 ohm resistors on a breadboard.
* **Six of six**, against Brad's measure of the day before ("If I can get better than 50%
  then I'll commit to RP2350 as second A/V output and USB").
* **Mode 3, plain DVI, "showed nothing" on any of them, "and at least one time caused 8Hz
  heartbeat LED"**, which is the picture stopped. A fault in the firmware, found and
  mended the same day, and the cause mattered to the other modes too:

  The serialiser's FIFO holds eight words and DMA keeps it full, so a DMA transfer has
  finished as soon as the word eight before its last has been taken. The DVI lines were
  lists of exactly eight words. Such a list is in the FIFO whole while the line before it
  is still going out, so the transfer after it finished 16 pixel clocks (0.6 microseconds)
  after the one before, and the interrupt handler, which has until then to give a channel
  its next list, cannot do it in that: the channel started again on stale addresses and
  sent whatever lay after its old list as commands. Raspberry Pi's example says to pad
  lists "to be >= HSTX FIFO size" for this reason; eight was not enough after a row of
  pixels. The HDMI lists were eleven words or more and left 34 pixel clocks, which the
  handler met on every display, narrowly and by luck.

  Now every list has eight words after the command for its back porch (NOPs at the end,
  where they are not taken early), so no transfer finishes until 112 pixel clocks into
  its line: the handler has 130 pixel clocks, 5 microseconds, in every mode. The host
  test now works out when each transfer finishes and fails below 100; it fails on the
  code as it was (16 in DVI, 34 in HDMI) and passes on the code as it is.

**2026-12-04, the first USB program** (120 MHz, built before the hand-over fix described
above). Brad: "kbd and mouse into A and B worked great (both 'low-speed', was able to
type, mouse moved the square), didn't try hotplugging, neither picture nor sound were
affected."

* One keyboard and one mouse, one on each socket, both low speed, in the boot protocol,
  there from the start. So the second root port works under TinyUSB.
* Not tried: plugging in and out while running, a hub, a wireless receiver, a full-speed
  device, the Caps Lock light. The makes and models, the chip's stepping the screen
  showed, and whether the data wires had their resistors to ground are not recorded.
* **Not yet run on hardware:** the programs rebuilt after the hand-over fix (the `v2`
  images of 2026-12-04, with and without USB), and with them the plain DVI mode.

On these results Brad decided to put an RP2350 on the board (`docs/rp2350-proposal.md`).

## How it works

| file | |
|---|---|
| `src/hdmi_packet.c` | the packets (clock regeneration, audio samples, the two InfoFrames), their parity, and the 36 characters of a data island |
| `src/hdmi_line.c` | one line as a list of words for the serialiser's command expander: where the island sits, the preambles and guard bands HDMI adds to DVI, which packet each line carries, and the three modes |
| `src/scanout.c` | a ring of lines prepared ahead of time, a row of pixels converted once for the two lines that show it, and the hand-over to DMA; what happens when a line is not ready (it goes out blank, and the count shows it) |
| `src/main.c` | the RP2350: clocks, the serialiser, DMA, the two cores, the test card, the tone, the measurements |

Core 1 prepares lines into the ring and its DMA interrupt hands them over, one transfer for
a blanking line and two for an active one (the list for the blanking, then the row). Core 0
draws the text and prints. A line that takes longer than a line to prepare is absorbed by
the ring, so what matters is the average.

The first three files have no hardware in them. The test runs them on the host.

## What is checked here

* **`make -C rp2350/hdmi-audio-test/test`** (also part of the top-level `make check`). The
  firmware's own line code feeds a model of the command expander, and a model of an HDMI
  sink reads the result: 800 pixel clocks a line and 525 lines, the sync levels at every
  clock, the periods of each line and the rules between them, every packet's parity, the
  InfoFrames' checksums and contents, N and CTS, the samples in order with their parity and
  channel status bits, and every pixel against the frame store. The sink's TERC4 table is
  typed from the specification and its parity is computed another way, so that it shares
  no mistake with the encoder. A second run starves the preparing loop and checks that
  what goes out is still a legal stream and that it recovers. Further runs check modes 2
  and 3, and a stream in which the mode changes every so often as the button changes it.
  Each run also works out when every DMA transfer finishes against the eight-word FIFO,
  and fails if the interrupt handler would ever have less than 100 pixel clocks to hand
  over (added 2026-12-04, after plain DVI failed on hardware for want of it). Deliberate faults in the
  encoder (the parity polynomial, two lanes swapped, a preamble of seven, one wrong TERC4
  character, a wrong CTS, a status bit in the wrong frame, too small a margin in the ring)
  each fail it.
* **The encoding against two published ones.** The packet format here matches Shuichi
  Takano's encoder (as carried in hsdaoh-rp2350) and pico_hdmi's (as carried in
  CircuitPython's picodvi), read side by side; the test compares the parity table's first
  and last rows with theirs. The place of the island in the line is CircuitPython's, which
  is in use on Adafruit's HSTX boards.
* **`make -C rp2350/hdmi-audio-test/test bench`** counts instructions on an emulated
  Cortex-M3 (needs `qemu-system-arm`). Result of 2026-12-01: 1,360 instructions a line on
  average, 42.8 million a second, of which the audio packets are about 46% (12,000 a
  second at some 1,640 each), the pixel rows 41% (14,400 a second at some 1,215, which is
  3.8 a pixel) and the line lists the rest; the hand-over (60,300 interrupts a second, 32
  instructions in `scanout_next` and about 45 around it) adds about 4.7 million.
* **All the programs build** with SDK 2.3.1 without a warning, for the Pico 2 and for the
  Pico 2 W; the USB ones with Pico-PIO-USB 0.6.1.

Not checked, because it takes the hardware: the clock arrangement, the serialiser's and
DMA's registers (they follow Raspberry Pi's example, and the pixel format and the doubling
follow CircuitPython's), the interrupt's timing, and everything a display does.

## What the count says about 120 MHz

About 47.5 million instructions a second on core 1. This code is loads, stores and table
look-ups, at an estimated 1.3 to 1.5 clocks an instruction on a Cortex-M33, which with the
cost of entering and leaving 60,300 interrupts a second comes to 64 to 73 million clocks:
**about 53 to 61% of one core at 120 MHz**, half that at 240 MHz. The other core is free.
The 1.3 to 1.5 is an estimate, not a measurement. The figure on the screen is the
measurement; this is what to compare it with.

The ring matters to this. The longest line (a row converted and four samples encoded) is
about 3,080 instructions, more than the 3,809 clocks of one line at 120 MHz once it is
turned into clocks, so a design that prepared each line in the line before it would not
fit at 120 MHz. Preparing thirteen lines ahead makes it a question of the average.

## Sources and thanks

* Raspberry Pi's `pico-examples/hstx/dvi_out_hstx_encoder` (BSD-3-Clause): the register
  set-up of HSTX and DMA, and the pin order. `pico_sdk_import.cmake` is the SDK's file.
* Shuichi Takano's `pico_lib` data packet encoder (MIT), read in
  <https://github.com/steve-m/hsdaoh-rp2350>, and `pico_hdmi` by fliperama86 (Unlicense),
  read in CircuitPython's `ports/raspberrypi/common-hal/picodvi` (MIT): read to check the
  packet format and the line layout. No code is copied from either.
* TinyUSB (MIT) and Pico-PIO-USB by sekigon-gonnoc (MIT) for the `_usb` programs, used
  as libraries; `src/usb_input.c` follows TinyUSB's `examples/host/cdc_msc_hid`.
* The font is the BIOS's (`fw/font6x10.h`, from the X11 "6x10", public domain), and the
  colours are `generated/palette.h`.
