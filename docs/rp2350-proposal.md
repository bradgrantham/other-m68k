# An RP2350 on the board: HDMI, USB keyboard and mouse (decided 2026-12-04)

**Decided.** Brad, 2026-12-04, after the bench tests of `rp2350/hdmi-audio-test/`: "That is
enough for me to commit to the RP2350 as an I/O device for mouse and keyboard and secondary
A/V out and leave composite and mono audio output and mono audio input on the board. This
time everyone wins." This replaces the rejection of 2026-11-29 in `docs/rev2-plan.md`.
When it was decided none of it was in `spec/board.json`, the glue logic, the firmware, the
emulator or the board. **Since 2026-12-05 the keyboard and mouse path is**, from the spec
to the BIOS and the emulator ("What exists", below); the RP2354B's own firmware, the
capture of the picture and sound, and the board are not.

**How to read this file.** It began on 2026-11-30 as a proposal and grew by passes, and the
passes are kept below as the record of how the design was reached, with Brad's words. The
next section, "What is to be built", is the design as it stands and is the part to work
from. Where an older section disagrees with it, the older section is history
("Where this file contradicts itself" lists them). Figures say where they come from: the
repository, a calculation, the bench, a source read on the date given, or memory.

## What is to be built (as decided, 2026-12-04)

**The line.** The RP2350 is an I/O device of the 68000's machine. It shows what CPLD2
already makes, plays what the 68000 already writes, and is the keyboard and the mouse. It
does not answer bus cycles, it is not the console, and it could not do the job without the
68000. A board with its firmware missing still boots, shows its POST on serial A and a
picture on composite, and cannot be typed at (accepted, 2026-11-30).

| | stays | comes | goes |
|---|---|---|---|
| picture | composite from CPLD2 and resistors, with its low delay from a written byte to the beam; the pixel stays the byte of hue, saturation and luminance | HDMI, 640 x 480 at 60 Hz, as a second output | |
| sound | the mono output jack; the mono input (comparator, ramp, CPLD2's AUDIO register) | the same sound in the HDMI stream | |
| keyboard and mouse | | two USB-A sockets | the PS/2 sockets, CPLD2's second PS/2 port, the GPIO bits that drive the PS/2 lines |
| serial, joystick, SD card | the 68681 with both channels (B stays free, with its header), the joystick port, the card | | |
| power and programming | USB-C for power | the USB-C socket's data pair to the RP2350, for loading its firmware; a BOOTSEL button | |

**The parts.**

* An RP2354B: the 80-pin RP2350B (48 pins for use) with 2 MB of flash inside the package,
  so the board carries no flash chip (Brad, 2026-12-04: "Pico 2 with flash onboard", read
  as this part, since a Pico 2 module has 26 pins for use and the design needs 41). A
  12 MHz crystal of its own and the inductor of its core regulator. The A4 stepping, which
  is the one now made (Brad, 2026-12-04: "I can ensure I request the stepping that is 5v
  tolerant").
* **Four 74LVC541 buffers on 3.3 V** between the board's 5 V logic and the RP2354B's 25
  inputs (the pixel byte, HSYNC, VSYNC, CPUCLK, MD0 to MD7, A1 to A3, IOCS, R/W and the
  reset line), placed at the bus so that the taps are short (Brad, 2026-12-04: "I think
  I'd better acquiesce on the buffers!"). The two wires to CPLD2's receiver need none:
  CPLD2 only pulls its clock wire low and reads both at TTL levels, so their pull-ups go
  to 3.3 V. "Still open", 1, has the reason.
* An HDMI socket on GPIO 12 to 19 through series resistors (220 ohms was used on the bench;
  270 is the usual figure), 5 V to its pin 18, protection on its lines.
* Two USB-A sockets on pairs of pins, each with 5 V through a current-limited switch, and
  a resistor from each data wire to ground: 15 k, USB's figure (first written here as
  8.2 k or less whatever the stepping, for the A2's erratum E9; changed on 2026-12-05,
  below, since the board's chip is the A4).
* A 16-pin USB-C receptacle in place of the power-only one.

**Drawn (2026-12-05).** The schematic has all of it, on two sheets, and the spec has the
table of the chip's pins (`rp`; `generated/rp_pins.h` for its firmware). The parts chosen
in drawing it, each of which is one line in `kicad/README.md`, "The RP2354B's sheets", with
its reason: 270 ohms in each HDMI wire (arrays as drawn; eight single resistors since 2026-12-07), a TPD4E05U06 on each four HDMI wires and an AP2331SA (0.2 A,
blocks current coming back) for the socket's 5 V; a TPS2051C (rated 0.5 A) for each USB-A socket
with its own enable and fault pins, 27 ohms in series with each data wire, 15 k to ground
and a USBLC6-2SC6 (an SRV05-4 since 2026-12-07, a part JLCPCB keeps loaded); a BOOTSEL button and no reset button; a six-pin debug header that is not
fitted; the crystal, the inductor and the capacitors Raspberry Pi names. DDC, CEC and hot
plug detect are not connected, as on the bench.

**Changed the same day, on Brad's reading of the first drawing.** The pull-downs on the
USB-A data wires are 15 k, not 8.2 k ("The bench breadboard used an A2 stepping Pi Pico 2,
so I don't know if I would take 8.2k as gospel. Probably better to go with best
practice"): 8.2 k is the data sheet's cure for erratum E9, which it lists for the A2 only
and as fixed in the A3, and 15 k is USB's figure and what the chip's own USB port has
inside. The 3.3 V regulator U12 is an AP2114H-3.3 in SOT-223 in place of the AP2112K in
SOT-23-5 ("Move U12 to a SOT-223 now"). `kicad/README.md` has both with their figures.
**Since 2026-12-09 the RP2354B and its buffers have a regulator of their own, U28, the same
part** (Brad, at the layout: "the second 3.3V regulator will be great"), on a net that is an
island in the board's 5 V layer under the chip, and U12 feeds the SD card alone again; and
the four HDMI pairs are on GPIO 12 to 19 in the order of the socket's pins ("HDMI pair swap
is fine"), not the bench test's. `kicad/README.md` has the reasons.

**Where the sockets go (Brad, 2026-12-04):** "HDMI on the back edge, two single USBs on
the front edge." The back edge has the power socket, the serial headers and the composite
jack; the front edge is where the PS/2 socket was.

**Key repeat is the BIOS's (Brad, 2026-12-04):** "I think key repeat in the bios. There is
precedent for app space key repeat in Rocinante but I think that is awkward and puts a
burden on app developers." A USB keyboard does not repeat a held key, so the RP2354B
sends key down and key up and the BIOS, which has the frame's tick and already keeps which
keys are held, makes the repeats. The emulator then needs no repeat of its own.

**What the RP2350 does.**

| job | how | shown on the bench? |
|---|---|---|
| the picture | CPLD2 puts the whole pixel byte on eight pins (four are new: bits 7..4); the RP2350 samples it at the CPU clock with HSYNC and VSYNC, keeps two frames of 76.8 KB, and sends each line twice as 640 x 480, with the colours of `generated/palette.h`. One frame in about 780 is shown twice (59.92 against 60.00 Hz); the delay is one to two frames | sending: yes, on six displays. Capturing from CPLD2: no |
| the 640-wide mode | the same bytes as 640 grey pixels; the mode (GPIO.HIRES, GPIO.MONO) is heard on the bus | no |
| sound | the samples are heard as the 68000 writes them to AUDIO, converted from the line rate to 48 kHz, and sent as HDMI audio packets; silent while AUDCTL.REC is set | the packets: yes, on six displays. Hearing the bus and converting the rate: no |
| hearing the bus | 13 pins on the SRAM side of the transceivers (D0 to D7, A1 to A3, IOCS, R/W), never driven; and the reset line, because a reset clears GPIO with no write | no |
| keyboard and mouse | USB host on two ports made with PIO; events go to the 68000 as bytes of the board's own messages through CPLD2's serial receiver (the PS2DATA register, its level-2 interrupt and its flow control stay, under another name: LINKDATA since 2026-12-05); the 68000 speaks to the RP2350 by a write it hears at I/O offset 8, which CPLD2 ignores | a boot-protocol keyboard and mouse on the two ports beside picture and sound: yes. The path to the 68000: no |
| its clocks | one PLL gives the system 120 MHz (or 240) and USB 48 MHz; the other gives the serialiser exactly 126 MHz, a 25.2 MHz pixel clock | yes |

**What the bench found** (`rp2350/hdmi-audio-test/README.md`, "Results"):

* Picture and sound on six displays of six (three monitors, a commercial display, two
  televisions), with either form of the audio InfoFrame and at every drive strength.
* Picture and sound together take 51% of one core at 120 MHz; a keyboard and a mouse on the
  other core did not disturb either. 240 MHz is a reserve, not a need.
* A list of commands for the serialiser must not fit whole in its eight-word FIFO, or the
  interrupt handler has no time to hand over: every list is padded at its end, and the
  host test measures the time. This cost a blank screen in the plain DVI mode.
* A poor HDMI cable looks like a fault in the stream. A monitor may need its power cycled.

**What exists (2026-12-05).** The first tranche of the redesign: everything on the 68000's
side of the keyboard and the mouse.

| layer | what is there |
|---|---|
| `spec/board.json` (revision 14) | the receiver's register is LINKDATA, with INTSTAT.LINKRDY and LINKERR, INTEN.LINK and level 2; GPIO and INTSTAT have no PS/2 bits; glue ID 0x6805; the `link` section has the wire, the framing and the messages, and `generated/link.h` their constants for all three parties |
| the messages (point 5 below) | KEY: two bytes, down or up and the USB usage number. MOUSE: four bytes, nine-bit X and Y, a five-bit wheel, three buttons, at most 60 a second. STATUS: three bytes, keyboard, mouse, wheel, "I restarted", the version. A first byte has bit 7 set and the rest have it clear. From the BIOS, one byte written to LINKDATA: the keyboard's lights, or "send your STATUS", which is answered with the STATUS and a KEY for every key that is down |
| `hdl/` | CPLD2 as point 2 below describes, simulated and fitted; the testbench has a model of the RP2354B's sender |
| `fw/` | `link.c` (the messages), `keys.c` (usage number to the key codes programs have always read, characters, the repeat of a held key, Caps Lock and its light), `mouse.c` (the queue behind `sys_mouse` and `sys_mouse_next`, unchanged from the calls up); the BIOS asks for the STATUS until it has one, writes GPIO and the lights again when the RP2354B says it restarted, and waits for a keyboard before the first prompt so that ESC held during the POST counts |
| `emu/` | `rp.c`: the RP2354B as the 68000 sees it, in place of the PS/2 keyboard and mouse; `--keyboard none`, `--rp off`, `--link-bad-parity` |
| tests | 907 host checks of the BIOS, `tests/mouse` (56; both counts include `keyrate` and its call, added the same day), the emulator's own with a host test of the model, the glue logic's simulations |
| `kicad/board.py` | the PS/2 sockets are out; the RP2354B, its buffers, the HDMI and USB-A sockets and the 16-pin USB-C socket are drawn (ERC clean, 285 nets equal to the description), from the spec's table of the chip's pins. No board: nothing is placed or routed |

What that leaves of this file's design, none of it started: **the RP2354B's firmware**
(what exists is the bench test, `rp2350/hdmi-audio-test/`, which shows a picture of its own
and reads a keyboard and a mouse; it does not capture, does not listen to the bus and does
not speak the link), **the capture of the picture and the sound** (point 3), and **the
board** (the schematic and the pin table are done). The link has
therefore met the emulator's model of the RP2354B and the testbench's, and nothing else.
The sign of the wheel is one thing the firmware must settle: the messages want notches
toward the user positive, and a USB mouse reports its own convention.

**Still open, for the redesign.** In the order they could change the board:

1. **The pins that meet 5 V logic: settled by buffers (2026-12-04).** Raspberry Pi's
   note on the A4 stepping (read 2026-12-04, in the sources below) says the chip "is now
   officially 5V tolerant", that Erratum 9 is fixed, and: "Just make sure to keep IOVDD
   powered when 5V is applied to any GPIO pad, otherwise the pad will be damaged." On this
   board 3.3 V is made from 5 V, so the 5 V parts are powered first every time. The gap is
   probably short (the regulator follows the 5 V rail up; not measured, and the data
   sheet's own wording of the condition has not been read), and the eight pins that can
   be analog inputs (GPIO 40 to 47) are said by secondary sources not to be tolerant at
   all. With buffers none of it matters: an LVC input stands 5 V with its own supply off
   (from memory of the family's data sheets; to read for the part chosen), and the 13 taps
   on the bus become short ones. **Read and given out (2026-12-05).** The data sheet
   (release 9, in the sources below) says it in its own words: the pins of the "FT" kind
   "will tolerate voltages up to 5.5 V, provided IOVDD is powered to 3.3 V", and its table
   of absolute maximum ratings gives 3.63 V for them with IOVDD at 0 V; GPIO 40 to 47 are
   of the other kind ("Digital IO / Analogue"), limited to IOVDD + 0.5 V. The SN74LVC541A
   (TI SCAS298) takes 5.5 V on its inputs at any supply, with no current into them at a
   supply of 0 V. A PIO block does see 32 pins in a row: its GPIOBASE register takes "only
   the values 0 and 16". The pins as given out are the spec's `rp` table: the pixel byte
   on GPIO 0 to 7; the clock, the two syncs and the reset line on 20 to 23, which both
   windows include; the thirteen bus signals on 32 to 44 in a row (40 to 44 are of the
   kind that is not tolerant, which does not matter behind a buffer); USB on 8 to 11.
2. **CPLD2's fit: done (2026-12-05).** `hdl/cpld2_io.v` has port B, the port flag, the four
   GPIO bits that drove PS/2 lines and INTSTAT's three PS/2 line and port bits taken out,
   the receiver's data pin an input, the clock held low only while a byte waits, and
   `pix[7:4]` on four pins. The Atmel fitter places it with the pin block kept, every
   earlier pin where it was and the four new ones on 75, 76, 79 and 81 (the two that were
   spare and port B's two): 125 of 128 macrocells, as before the change, 80 flip-flops
   against 86, 9 foldbacks against 27, worst fan-in 38 of 40, on the second pass; all 60
   I/O pins are in use. (A trial copy the day before came to 124; the logic is the same and
   the names differ.) Simulated: the whole-board testbench with a model of the RP2354B's
   sender, and the video bench with the four new pins checked on every fast clock. In the
   640-wide mode the four pins carry the nibble that comes next and 0 beside the last
   nibble of a word, which a capture that takes the low nibble at every CPU clock does not
   mind.
3. **Everything between CPLD2 and the RP2350 is untried** on hardware (2026-12-05: CPLD2's
   side of the link and the pixel pins exist and pass simulation; the RP2354B's side of
   everything does not): sampling the pixel byte,
   hearing the bus, the wires into CPLD2's receiver, the frame store across two clocks,
   the sound's rate conversion, and the load of all of it at once. The rev C3 board has an
   eight-bit pixel on pins and could carry the first of these experiments.
4. **USB as people own it.** Tried: one keyboard and one mouse, both low speed, boot
   protocol, plugged in before power. Not tried: plugging in and out while running, a hub
   or a keyboard with one inside, a wireless receiver, full-speed devices, anything that
   offers no boot protocol. Key repeat (USB keyboards do not repeat by
   themselves) is the BIOS's and is done (2026-12-05), and so is the wait for a keyboard
   that is slow to appear when ESC is held during the POST, up to a second and a half; the
   RP2354B's part of that, sending the keys that are down when it finds a keyboard and when
   it is asked for its STATUS, is for its firmware.
5. **The messages** between the RP2350 and the BIOS, and their home in `spec/board.json`:
   done (2026-12-05), agreed by Brad as proposed on 2026-12-04; "What exists" above.
6. **Power**: the sum, the USB-C source it asks for, and sockets that do not dip the 5 V
   when something is plugged in. A first sum (2026-12-05, from data sheets, nothing
   measured). Added to what the board drew before: the RP2354B, tens of milliamps at 3.3 V
   (the data sheet's own cases are 12 to 15 mA with one core busy at 150 MHz; two cores and
   the serializer will be more, and the bench test did not measure it); the display's 5 V
   pin, up to 50 mA (HDMI's limit for a display, from memory of the specification); a
   keyboard and a mouse, 100 mA each or less if they keep to USB's figure for such devices
   (also from memory). That is about 0.3 A on top of the "up to 1 A" the user's guide
   gives, so about 1.3 A in use. The USB sockets' switches are rated for 0.5 A and limit
   at 0.85 A (0.67 to 1.01; TI's table), and the HDMI one limits at 0.4 A, so the worst the
   board can be made to draw, with both sockets and the display's pin overloaded, is about
   3 A, against a 2 A polyfuse. A USB-C charger usually offers 1.5 A or 3 A through the
   board's two 5.1 k resistors; a computer's port, or a charger on an old cable, may offer
   0.5 to 0.9 A, which is not enough. Each USB-A socket has 220 uF behind its switch, and the
   switch limits what a device can take as it is plugged in. One more thing for the
   board: U12, the 3.3 V regulator (AP2112K, 600 mA, SOT-23-5), fed only the SD card until
   now, and with the RP2354B and a card in use it turns about a quarter of a watt into
   heat: 46 degrees of rise by its data sheet's 184 degrees a watt (first written here as
   some 60, from memory). Decided 2026-12-05: an AP2114H-3.3 in SOT-223, 32 degrees by
   the same kind of figure and less with copper under its tab. On the polyfuse, asked
   the same day: it is there for a fault on the board fed by a supply that will give 3 A
   or more, not for a surge and not to spare the supply, and the sockets' own switches
   limit what a device can take; so the 3 A above is a case where it or the supply may
   rightly open, and what it has to stand is the 1.3 A. Still to do: the supply the
   user's guide asks for (it says a computer's port will do), and a measurement of what
   the rev C3 board draws, since its 1 A is an estimate.
7. **Cost** against the limit in `docs/rev2-plan.md`.

"What it changes in the repository", near the end, lists the layers; read it with the
note above it in "Second pass" (the receiver and PS2DATA stay, the DUART is not touched).

## How it came up

Two questions on 2026-11-30, in this order.

**Could the board be filled out with parts of 1983?** Looked at and set aside: the section
"The other direction: parts of 1983" at the end has the figures. In short the RAM forces a
different machine: 7.16 MHz, 128 to 256 KB of dynamic RAM, four bits a pixel, 32 to 64 KB
of EPROM, cassette and floppy. Brad: "I feel like 4 bits and 128K RAM and 64K ROM and
floppy would simply be too limited, even though it would be much more a period experience."

**Then why hold the line at the connectors?** Brad: "if the thing is anachronistic, why
require composite and PS/2? If ROM and RAM and storage are outsized, why limit the
interface? Why not have 68000 and 'retro experience' be the period part and enable modern
peripherals? That way at least if I hand one to some rando they're much more likely to be
able to play with it."

The answer given (Claude's opinion, which he asked for): the period part is what the 68000
sees and what a person at the keyboard can poke, which is a frame buffer at an address, a
keyboard, the registers in `HARDWARE.md`, the monitor and BASIC. None of it changes if a
chip downstream of the video pins doubles the lines for a modern display and turns USB
reports into bytes for the BIOS. PS/2 is a connector of 1987 and the board already has
55 ns SRAM, flash, an SD card, CPLDs and USB-C power; composite and PS/2 are the two
anachronisms that were declined, and they are the two that decide whether a stranger can
use the machine. The wish recorded on 2026-11-26 (with an Apple //e in hand he would have
wished for this computer) was for the machine and not for its cables.

## The line

The test for "too far" is whether the RP2350 could do the job without the 68000.

* **In:** it listens to the pixels CPLD2 already makes and sends them to a display; it
  listens to the audio pulse and sends that with them; it is the keyboard and the mouse,
  as the 6301 was in the Atari ST.
* **Out:** on the 68000's bus, in the 68681's place, as the console, or running the
  emulator. Those are the forms the rejection of 2026-11-29 covered, and they stay
  rejected in this proposal.

The 68000 cannot tell what display is connected. It can tell that its keyboard is a serial
link and not a PS/2 port, and that is the one place the machine's own definition changes.

## Settled within the proposal (Brad, 2026-11-30)

| question | answer |
|---|---|
| a header and a plug-in adapter, or on the board | on the board, "with HDMI and USB-A" |
| power and programming | "Run USB-C to it for board power and flashing the 2350" |
| a BOOTSEL button | yes |
| current limits and protection on the new ports | yes ("Yes on power conditioning") |
| composite video | kept ("Keep composite for novelty"); and more than a novelty, 2026-12-02: "that's a substantial part of the value for me - extremely low latency from controller to beam" |
| PS/2 | dropped ("dump PS/2") |
| how keys and mouse reach the 68000 | the 68681's channel B ("kbd and mouse over port B seems fine") ; replaced later the same day by CPLD2's receiver: "Yes, use CPLD2's receiver as the mailbox" ("Second pass") |
| the picture locked to the board's video | wanted: "Locking to the video output would be best if that can work" ; given up later the same day for standard timing from a frame store ("Second pass") |
| the keyboard depending on the RP2350's firmware | accepted: "I'm not worried about the RP2350 firmware failing and killing keyboard" |
| sound through the display | wanted ("Right, sound; I will want that") |
| audio input | wanted, and unchanged from what is committed (see "Audio input") |

Not said in so many words, and assumed from "keep composite": the pixel stays the byte of
hue, saturation and luminance. Going back to R3G3B2 was raised and advised against (see
"The pixel byte").

## Second pass: the larger chip, listening on the bus, and a frame store (2026-11-30)

Brad, after reading the above: "Why not put on the bus an rp2350 with more pins? Then it
can do its own service of keyboard and mouse and receive sound writes. I imagine old or
marginal displays won't handle off-spec video streams. Maybe it's okay to store a
framebuffer on the RP2350; I'm not prioritizing low latency for this project."

### A frame store and standard timing

Agreed, and it makes the design simpler. This replaces the order of preference in "Keeping
step with the board's video" below: its third way becomes the only one.

* The RP2350 keeps its own 12 MHz crystal. One PLL gives 126 MHz for the serialiser, a
  pixel clock of exactly 25.2 MHz, and the picture is 800 x 525 in total: the 60.00 Hz form
  of standard 640 x 480, which is the mode every display has to accept. The other PLL
  gives 240 MHz, from which 120 MHz for the system and 48 MHz for USB are exact. The boot
  ROM finds the crystal it expects. No feed from the board's oscillator, no one-time
  settings, no line of varying length.
* The capture writes the pixel bytes as they come, 320 a line and 240 lines: 76.8 KB a
  frame in either video mode, converted to colours as they are sent. Two stores (153.6 KB
  of the chip's 520 KB), swapped between frames, so that no frame is shown half new.
* The source makes 59.92 frames a second and the display takes 60.00, so about every 13
  seconds one frame is shown twice. The delay from the 68000's write to the display is one
  to two frames, 17 to 33 ms, which Brad accepts.
* Sound no longer shares a clock with the display, so the conversion from the line rate to
  48 kHz has to follow two clocks that drift against each other: a short buffer and a
  ratio that is nudged to keep it half full.
* "Store a framebuffer" is read here as this store of captured pixels. The other reading,
  the machine's own frame buffer living in the RP2350 with the 68000 writing pixels to it,
  is not proposed: it ends composite, and it is the point where the RP2350 could do the
  job alone.

### On the bus

The line drawn above ("not on the bus") was drawn too wide. A keyboard register and a
sound register on the bus are peripherals as a 68681 or a sound chip are, and they pass
the test that section sets (the RP2350 could not do the job without the 68000). What is
against it is practical, and it separates into listening, which is cheap, and answering,
which is not.

**Why not as a peripheral that is selected and answers:**

* **There is no select for it.** CPLD1 has no pin left (`hdl/STATUS.md`). The RP2350 would
  decode the address itself: A16 to A23 and AS on top of data, register address, R/W,
  DTACK and an interrupt, about 24 pins. With the 26 the display, the capture and USB
  take, that is 50, and the larger chip has 48. CPLD1's logic would change as well, so
  that the region is neither a bus error nor answered by CPLD1.
* **A read is answered by firmware.** The RP2350 would drive the 5 V data bus and DTACK.
  If its firmware has stopped, the 68000 waits for DTACK for ever, or two parts drive the
  bus at once. That is a machine that does not boot, which is a different failure from
  the one accepted above (a machine that boots and cannot be typed at).
* **Inside the I/O region instead,** where CPLD2 could make the select, DTACK is CPLD1's
  and on the slot: a read would have to be on the bus about 55 ns after the select
  (`docs/architecture.md`, section 2: IOCS at E5, the CPU's sample at E7). PIO can drive
  a byte it already holds in that time; it cannot compute one.

**Listening costs 13 pins and can do no harm.** The RP2350 watches writes to the I/O
region on the SRAM side of the transceivers: D0 to D7, A1 to A3, IOCS and R/W. It never
drives a pin and nothing waits for it. It hears:

* writes to AUDIO: the samples themselves, which is "receive sound writes". The pulse
  need not be timed and its pin is not needed;
* writes to GPIO: HIRES and MONO, so the video mode needs neither two CPLD2 pins nor a
  message;
* writes to AUDCTL: REC, to be silent during a recording;
* writes to an address that only it acts on, for what the 68000 has to tell it (the
  keyboard's lights, a version query). All eight I/O addresses are taken, but PS2DATA at
  offset 8 is read-only, and a write there would do. To check that CPLD2 ignores it.

The write data is on those wires from about 192 ns into the slot until after the E0 at
which CPLD2 takes it, a window of some 90 ns, which a PIO program started by IOCS can
sample.

**Answering: through CPLD2's receiver, which is already a mailbox.** CPLD2 has a serial
receiver with a register on the bus (PS2DATA), an interrupt of its own (level 2), and flow
control: it holds the sender's clock low from the stop bit until the 68000 has read the
byte (`spec/board.json`, PS2DATA). Two wires from the RP2350 to CPLD2, no socket, and
every key and mouse event is a byte the 68000 reads from a register on an interrupt. The
bytes are the board's own messages ("The link to the 68000" below), not PS/2 scan codes.

| | DUART channel B (the earlier answer) | CPLD2's receiver (chosen) |
|---|---|---|
| serial channel B | used up | stays free, with its header |
| pacing | to settle: a three-byte buffer behind the line interrupt | built in: the clock is held until the byte is read |
| CPLD2 | the receiver goes: about 25 flip-flops and four pins back | one port of the receiver stays; the second port's two pins and the two spare make four |
| those four pins | `pix[7:4]`, with two over | `pix[7:4]` exactly; the mode comes from listening |
| BIOS | a new driver on the DUART | the bottom of `fw/ps2.c` stays; the scan-code decoder above it gives way to the messages |
| 68000 to RP2350 | the same link | a write it hears on the bus |

**Settled (Brad, 2026-11-30): "Yes, use CPLD2's receiver as the mailbox."** Channel B and
its header J11 stay a free serial port.

### The chip and its pins

RP2350B (80 pins, 48 for use), which is what "with more pins" asks for.

| use | pins |
|---|---|
| HSTX to the HDMI socket (GPIO 12 to 19) | 8 |
| pixel byte | 8 |
| HSYNC, VSYNC, CPUCLK | 3 |
| listening to I/O writes: D0 to D7, A1 to A3, IOCS, R/W | 13 |
| to CPLD2's receiver: clock, data | 2 |
| two USB host ports | 4 |
| USB-A power: enable, fault | 2 |
| a status LED | 1 |
| **total** | **41** |

Twenty-six of them are inputs from 5 V logic, so the note on 5 V under "Pins" below
applies to twice as many.

### What this changes in the rest of this file

* "Keeping step": ways 1 and 2 are not pursued. The PLL figures there stay as a record.
* "Sound": the samples come from the bus and not from the pulse; the rest holds.
* "The link to the 68000": the messages hold; the wires are CPLD2's receiver, and channel
  B and J11 stay as they are.
* "Pins" and "The chip on the board": RP2350B and the table above.
* "What it changes in the repository": PS2DATA, its interrupt and the receiver stay in the
  spec and in CPLD2 under another name; the second PS/2 port and the GPIO bits that drive
  the lines go. The DUART is not touched.
* "To check": the lock items go. Added: the listener's sampling window on a real board,
  a write to offset 8, and the fit of CPLD2 with one receiver port and four pixel pins.

## Open issues, in order (2026-12-01)

A review of this file against itself and against `hdl/cpld2_io.v`, then a triage Brad asked
for. The ranking is a judgement. Nothing in it has been tested.

### Where this file contradicts itself

"Second pass" overrides the sections after it by a list, and their text still stands. Until
an editing pass (worth doing once the shape stops moving), read these as superseded:

* "The line": "on the 68000's bus" as out, and the keyboard as "a serial link".
* The diagram and the table of jobs under "What the RP2350 does": DUART channel B and the
  timed audio pulse.
* "Capturing the picture", the modes: HIRES and MONO come from listening to GPIO, not from
  pins or a message.
* "Sound": the samples come from writes to AUDIO, not from the pulse.
* "The link to the 68000", "Pins", "The chip on the board": channel B, the RP2350A, 29 pins.
* "What it changes in the repository": that PS2DATA and the receiver go, that the emulator
  uses channel B, that J11 goes.
* "Try it first" and "To check": the soft lock, keys sent to J11, the lock items.

Two items under "To check" are now read from the source. CPLD2 ignores a write to offset 8:
its write block stores GPIO, AUDCTL and AUDIO among others and has no case for PS2DATA,
which has only a read side effect (`hdl/cpld2_io.v`, the `if (wr_en)` block and the line
after it). And REC (bit 4 of AUDCTL), HIRES and MONO (bits 5 and 2 of GPIO) and the sample
are all in the low byte, which is the byte the listener sees (`spec/board.json`).

### What did not hold up

* **"Listening can do no harm" is too strong.** It is 13 taps on the tightest bus of the
  board, and with the pixel byte, the timing nets and the two wires to CPLD2 it is 28 pins
  that meet 5 V. From memory, eight of the RP2350B's 48 pins can be analogue inputs and do
  not stand 5 V, which leaves 32 that do, eight of them taken by the HDMI outputs. If that
  is right the count does not fit as it stands.
* **The estimate of the processor's load was for another design.** "Well under half of one
  core" was for a line doubler. With a frame store the RP2350 converts 640-wide lines as
  it sends them, converts the sound's rate, builds HDMI audio packets and runs two USB
  ports, with the system clock held at 120 MHz by the USB library.
* **Raspberry Pi's DVI example is not the path.** It sends RGB332, which has no 16 greys.
  The word sent has to be wider than the example's.
* **Listening misses a reset.** The reset button clears GPIO without a write, so the
  RP2350 would go on reading the 640 mode's bytes as before. The same when the RP2350
  restarts while the 68000 runs. It needs the reset line (a pin) and a message that asks
  the BIOS to say the mode again.

### The five that decide it

| # | issue | why it matters | how to settle it |
|---|---|---|---|
| 1 | sound in the HDMI stream | Brad wants it; it is the least proven part (no example in C was found), and some displays are thought to play no sound at 640 x 480 (not checked) | on the bench: a Pico 2, an HDMI breakout and several displays; no Griffin board |
| 2 | one chip doing all of it at once | capture, frame store, colour conversion, audio packets and two USB ports on two cores; nothing is measured; if it does not fit, a job moves or goes | add each job to the bench set-up of 1 and measure |
| 3 | USB keyboards and mice as people own them | it is the point of the proposal ("hand one to some rando"); two PIO ports, keyboards with a hub inside, receivers that are two devices, and the larger chip's limit of 32 pins to a PIO block with this library are all untried | the same set-up and a pile of keyboards and mice |
| 4 | 28 pins on 5 V logic | if the chip's tolerance, the number of tolerant pins or the order the rails rise in is not good enough, the board needs buffers: more area and cost, not a dead end | read the pad table in the RP2350 data sheet; look at the two rails |
| 5 | CPLD2's fit | one receiver port and four pixel pins must fit a chip whose last fits were fragile; if not, the pins are planned again | run the fitter on a trial copy (it is not on the machine this was written on) |

1 to 3 are one experiment that grows, on parts in hand. If they pass, the rest is ordinary
work.

**The bench (Brad, 2026-12-01): "I have a Pico 2 and HDMI breakout", and "I don't mind
clocking the Pico 2 at 240Mhz".**

* **For 1 it is enough,** with two conditions. The breakout goes on GPIO 12 to 19, which
  the Pico 2 brings out, with about 270 ohms in series with each of the eight lines if the
  breakout has none (the serialiser can put any signal, either polarity, on any of the
  eight pins, so their order is free; from memory). And the question has two halves:
  whether the packets can be made, which one display answers, and which displays play
  them, which takes several, a television among them. The sound for the test is a tone
  made in the firmware. If 640 x 480 turns out silent on some, the same set-up tries
  720 x 480 (27 MHz; 135 MHz for the serialiser is exact from the 12 MHz crystal).
* **For 2, 240 MHz would very likely work and does not settle it by itself.** It is twice
  120, so the USB library and the 48 MHz USB clock are served, and the serialiser has its
  own clock and is not affected. It is also 60% over the 150 MHz the chip is specified
  for: it wants the core voltage raised and the flash clock divided further, both of which
  the SDK has settings for (from memory; widely done, and outside the data sheet). The
  only setting inside the data sheet that the USB library accepts is 120 MHz. So the
  experiment should measure the load at both. If 120 MHz is enough, the board is inside
  its ratings. If only 240 MHz is, that is a finding to weigh for a board that is given
  away: move the colour conversion to the capture, drop to one USB port and a hub, or
  accept the overclock knowingly.

### The first experiment is written (2026-12-01)

Brad: "I'm okay with 240MHz if necessary. I and the industry have had excellent luck
overclocking. Write the Pico 2 firmware for the HDMI audio test, and assess its suitability
to 120MHz."

It is `rp2350/hdmi-audio-test/` (its README has the wiring, the build and what to look
for): 640 x 480 at 60 Hz as HDMI from HSTX with a 1 kHz tone as 48 kHz stereo, the picture
a 320 x 240 frame store of Griffin pixel bytes converted through `generated/palette.h` and
doubled, and its own load measured and shown on the screen. Two programs, at 120 and at
240 MHz. **Not run on a Pico 2 and not seen by a display.**

* **A correction to issue 1.** "No example in C was found" (here and under "Sound") was
  wrong. CircuitPython's picodvi sends 48 kHz sound through HSTX from C
  (`ports/raspberrypi/common-hal/picodvi/AudioOut.c`, dated 2026, on the pico_hdmi
  encoder), at 640 wide, on Adafruit's boards. So that the packets can be made on this
  chip is shown by others. What is still open is this firmware's own stream on a real
  display, and which displays play it.
* **What is checked without the hardware.** The firmware's line code runs on the host
  against a model of the serialiser's command expander and a model of an HDMI sink written
  apart from it, which checks the timing, the periods and their rules, every packet's
  parity, the InfoFrames, N and CTS, the samples in order, and every pixel
  (`make -C rp2350/hdmi-audio-test/test`, in the top-level `make check`). The packet
  format was read against two published encoders, and the place of the island in the line
  is CircuitPython's.
* **What is not:** the clocks, the serialiser's and DMA's registers (they follow Raspberry
  Pi's example and CircuitPython), the interrupt's timing, and anything a display does.

**Suitability at 120 MHz, by count.** The per-line work was run on an emulated Cortex-M3
and its instructions counted (`make ... bench`): 47.5 million a second for the picture and
the sound together, of which the audio packets are about 41%, the pixel rows 37%, the line
lists 12% and the interrupts 10%. At an estimated 1.3 to 1.5 clocks an instruction that is
64 to 73 million clocks: **53 to 61% of one core at 120 MHz**, 27 to 30% at 240 MHz, with
the other core untouched. So by count 120 MHz carries the picture and the sound on one
core, and 240 MHz is a reserve and not a need. Three things qualify that:

* The clocks-an-instruction figure is an estimate. The board's own figure replaces it.
* It works at 120 MHz only because lines are prepared ahead in a ring: the longest line
  costs more than one line's time.
* The proposal's other work is not in it. The capture is DMA and costs little; the bus
  listener and the rate conversion are small (some thousands of events a second); the USB
  host stack would have the other core. None of that is measured.

### The first experiment has run (2026-12-03)

Brad built it on a breadboard (a Pico 2 W, 220 ohm resistors, the layout of
`rp2350/hdmi-audio-test/breadboard-map.svg`) and ran the 120 MHz program. The record is in
that directory's README, "Results". For the five questions above:

* **1, sound in the HDMI stream: yes, on all six displays tried (2026-12-04).** Two
  monitors, a portable monitor, a 43 inch commercial display and two televisions (their
  makes and models are in the experiment's README), each with both forms of the audio
  InfoFrame and at every drive strength from 2 to 12 mA. The two that failed the day
  before were a monitor that needed its power cycled and a poor HDMI cable. **Brad's
  measure (2026-12-03): "If I can get better than 50% then I'll commit to RP2350 as second
  A/V output and USB." It is met, six of six,** and with the keyboard and mouse working he
  decided the same day (the top of this file).
* **2, one chip doing all of it: answered for the picture and the sound.** Core 1 is 51.3%
  busy at 120 MHz with nothing late, against 53 to 61% by count. 240 MHz is not needed for
  these two. What is not in the figure is as listed above: the capture, the bus listener,
  the rate conversion, and USB on the other core.
* **3, USB keyboards and mice: a keyboard and a mouse work (2026-12-04).** Two host ports
  made with PIO on core 0, TinyUSB's host stack, boot protocol. Brad, with the first USB
  program (before the hand-over fix of the same day, which he has not yet run): "kbd and
  mouse into A and B worked great (both 'low-speed', was able to type, mouse moved the
  square), didn't try hotplugging, neither picture nor sound were affected." So two root
  ports under TinyUSB work, which was the least certain part. What people own beyond one
  plain keyboard and one plain mouse is still open ("Still open", 4). Found on the way:
  the first RP2350s (stepping A2, erratum E9) cannot hold a pin low with their own
  pull-downs, which a USB host port depends on, so each data wire needs a resistor of
  8.2 k or less to ground; the board should have them whichever stepping it gets.
* **4 and 5** (the 5 V pins, CPLD2's fit) are untouched.

Also shown in passing: the arrangement of the two PLLs (the system and USB from one, the
serialiser's exact 126 MHz from the other) works, and 252 Mbit/s holds on a solderless
breadboard with the wiring kept short.

### Known fixes, not urgent

* The reset blind spot: the reset line on a pin and a "say the mode again" message.
* Key repeat: a USB keyboard does not repeat a held key and the BIOS has no repeat of its
  own (a PS/2 keyboard does it). The RP2350 or the BIOS makes it.
* ESC held during the POST: a USB keyboard can take a second to be found. The BIOS waits
  a short time for the RP2350 to report one.
* Power: the sum, and switches for the USB-A sockets that turn on gently, so that plugging
  in a keyboard does not dip 5 V below the reset supervisor's threshold.
* The picture is one to two frames behind the sound: delay the sound to match.
* In the 640 mode, packing 640 nibbles into 320 stored bytes needs the capture to know
  the slot's phase, which it takes from HSYNC.
* The palette is a model of resistors not yet built. With HDMI as the display most people
  use, the table becomes the reference and composite the approximation of it.

### Can wait

* The editing pass over this file.
* Whether GPIO.MONO turns the HDMI picture grey.
* A display feeding voltage into the serialiser's pins with the board off.
* Cost against the limit, and the case.

### A decision, not a risk

The pixel is still the byte that composite needs, and composite is now kept "for novelty":
144 colours with 16 clean greys, against 256 for R3G3B2 with no composite. Keeping it was
advised and still is. HDMI becoming the main display weakens the case, so it should be a
choice made on purpose and not a leftover.

**Made (Brad, 2026-12-02).** Composite is not a novelty to him: its "extremely low latency
from controller to beam" is "a substantial part of the value". So the byte composite needs
stays, on purpose. It also explains the delay accepted for HDMI ("I'm not prioritizing low
latency", of the frame store): the display that has to be quick is the composite one,
where a byte written to the frame buffer is on the screen the next time the beam passes
it. HDMI is the display for whoever has no such monitor, a frame or two behind before the
display's own processing.

### Looked at as an aside: the whole machine on a Pico 2 (2026-12-02; not planned)

No 68000 at all, with everything compiled again for the RP2350. Brad asked what it would
be and does not plan it. It is a different machine from this proposal's, and it has its
own file: `docs/pico-2-griffin-jr.md`.

## What the RP2350 does

```
                    +--------------------------- 68000, RAM, flash, SD, CPLD1: unchanged
                    |
   CPLD2 ---- LUMA0..3, CHROMA0..2, CSYNC --> resistors --> composite jack   (kept)
     |
     +------- PIX7..0 (the pixel byte as it is shown) ----+
   CPLD1 ---- HSYNC, VSYNC, CPUCLK -----------------------+--> RP2350 --> HDMI socket
   CPLD2 ---- AUDIO (the pulse, before its filter) -------+      |  |
                                                                 |  +--> 2 x USB-A (keyboard, mouse)
   68681 channel B  <---- two wires, both directions ------------+
   USB-C socket: 5 V for the board; its data pair to the RP2350 (programming)
```

| job | how |
|---|---|
| display | captures the pixel byte at the CPU clock's rate, turns it into a colour with the table in `generated/palette.h`, sends each line twice as 640 x 480 |
| sound to the display | times the audio pulse, which is the sample, and sends it in the HDMI stream |
| keyboard and mouse | USB host on two USB-A sockets; events go to the 68000 as messages on DUART channel B |
| its own programming | USB device on the board's USB-C socket, through the chip's boot ROM |

### Capturing the picture

* **The pins today carry luminance plainly and colour as a wave.** `luma[3:0]` is the low
  nibble of the pixel being shown (`hdl/cpld2_io.v`, `assign luma = pix[3:0]`). The three
  chroma pins are the subcarrier square wave at the phase the hue selects, or a steady
  `110` for grey (`cpld2_io.v`, the three `chroma[n] <=` lines). Hue and saturation can be
  recovered from them by sampling at the fast clock (four samples a pixel tell the eight
  phases apart; worked out for this file, not tried), but it is the long way round.
* **Better: four more pins with `pix[7:4]`.** With PS/2 gone CPLD2 gets back `ps2_clk`,
  `ps2_dat`, `ps2b_clk` and `ps2b_dat`, and it has two pins spare (`hdl/STATUS.md`): six.
  Four carry bits 7..4 of the pixel register, and the eight together are the byte. The PS/2
  receiver is about 25 flip-flops by count of the source (the shift register, the
  synchroniser, the watchdog, the port and busy bits, two flags, four GPIO bits and an
  interrupt enable); the chip is at 125 of 128 macrocells today. **Not fitted:** the last
  free placement of CPLD2 moved every pin, so this needs a real fit before it is believed.
* **Sync and clock need no CPLD pin.** HSYNC and VSYNC are nets from CPLD1 to CPLD2, and
  CPUCLK is CPLD1's output to the 68000. The RP2350 taps them. DE is not needed: the pixel
  register is 0 outside the active line.
* **Sampling.** The byte changes on rising edges of CPUCLK (E0 and E4 in the 320 mode;
  E0, E2, E4, E6 for the nibbles of the 640 mode; `docs/architecture.md`, section 2). A PIO
  program that waits for the falling edge and then reads the eight pins samples about 17
  to 25 ns after that edge at a 120 MHz system clock (two synchroniser stages and one
  clock of uncertainty; from memory of how PIO inputs work), which is 10 to 18 ns before
  the next change. One sample per CPU clock serves both modes: in the 320 mode a pixel is
  two equal samples.
* **The modes.** In the 320 mode a sample is a pixel byte, and the colour is
  `video_rgb[byte]` from `generated/palette.h`, the same table the emulator draws with, so
  the display shows what the emulator shows. With GPIO.MONO the hue is ignored. In the 640
  mode the low nibble of each sample is one of 640 grey pixels, which is an exact 640 x 480
  after doubling the lines: the blur of 80 columns on a composite input does not exist
  here. The RP2350 has to know the mode. The two CPLD2 pins left over can carry HIRES and
  MONO, which cannot fall out of step; or the BIOS says so on the link, since it owns the
  mode (`sys_video_mode`). Pins if the fit allows.
* **Cost in the RP2350.** 320 table lookups a line, 15,700 lines a second: about 5 million
  a second, estimated at well under half of one of the two cores. An estimate, not a
  measurement.

### The pixel byte

It stays H3 S1 L4. A table sits in the path either way, so the display does not need
R3G3B2.

| | H3 S1 L4 (now) | R3 G3 B2 |
|---|---|---|
| distinct colours | 144 (counted from `generated/palette.h`) | 256 |
| neutral greys | 16 | black and white; the rest are tinted, because blue has two bits |
| composite output | stays, from the same pins | gone, or an encoder chip comes back |
| software | as on `main` | the SDK, BASIC, the emulator and the guide converted back |
| RP2350 work | one table lookup a pixel | none (Raspberry Pi's DVI example is RGB332) |

R3G3B2 is better for photographs. It is worse for text and for the 640 mode's greys, it
ends composite, and it undoes the conversion finished on 2026-11-28.

### Keeping step with the board's video

The source is 912 CPU clocks a line and 262 lines: a line of 63.695 us and 59.92 frames a
second (`spec/board.json`, `video.timing.ntsc`). Standard 640 x 480 is 800 x 525 at
25.175 or 25.2 MHz, 59.94 or 60.00 frames a second. Three ways to join them, best first.

1. **Hard lock: the RP2350 runs from the board's oscillator.** With 14.318 MHz as the
   PLL's reference, a feedback divider of 70 and post dividers of 4 and 2 give 125.284 MHz
   for the serialiser, which is a pixel clock of 25.0568 MHz. Half a source line is then
   exactly 798 pixel clocks, so every source line goes out twice from a buffer one line
   long: 798 x 524 in total, 59.92 Hz, no frame store, no repeated or dropped frame, one
   line of delay. (Calculated for this file; 25.0568 MHz is 0.47% below 25.175.) The price
   is the USB clock. The nearest the second PLL comes to the 120 MHz the USB library wants
   is 119.915 MHz, and to 48 MHz, 47.966 MHz: both 710 parts per million slow (a search of
   every setting inside the limits remembered for the PLL found nothing closer). That is
   inside what a full-speed device is allowed, which covers programming over USB-C, and
   outside the 500 parts per million remembered as the limit for a host, which is what the
   keyboard ports are. Keyboards may well not mind. Also, the boot ROM's USB mode expects
   a 12 MHz crystal unless one-time-programmable settings say otherwise.
2. **Soft lock: the RP2350 keeps a 12 MHz crystal.** Every USB clock is exact and the boot
   ROM needs nothing. At a 25.2 MHz pixel clock half a source line is 802.56 pixel clocks,
   so the firmware sends lines of 802 and 803 clocks, the extra one in the blanking,
   choosing each from the source HSYNC it measures. Still a one-line buffer and no slipped
   frame. The risk is the display: its line length varies by one pixel clock, 40 ns.
3. **No lock:** hold a whole frame (76.8 KB; the chip has 520 KB) and repeat one about
   every 13 seconds. This always works and is the fallback.

All three give 524 or 525 lines and a pixel clock close to the standard one. A display has
to be tried with each. The board can carry both a crystal's footprint and a feed from the
oscillator, with one of them fitted, so the choice between 1 and 2 need not be made before
the board is drawn.

### Sending it: HDMI

* The RP2350's serialiser (HSTX) makes the DVI signal in hardware, on GPIO 12 to 19 only,
  through series resistors of about 270 ohms to the socket (read 2026-11-30). 640 x 480 is
  the mode Raspberry Pi's own example sends.
* The socket also wants 5 V on its pin 18 and, for sound, the stream has to be HDMI and
  not bare DVI (below). What a DVI-only display makes of the extra packets is to try.
* Protection parts on the socket's lines go with "power conditioning".

### Sound

* The AUDIO pin is high for (value + 1) fast clocks in every 456, four times a line
  (`docs/architecture.md`, section 4). The pulse's width is the sample. A fast clock is
  34.9 ns, which is 4.2 clocks of a 120 MHz RP2350, so timing the pulse recovers all eight
  bits. One more input pin, taken before the 1 k / 33 nF filter.
* That gives samples at the line rate, 15.7 kHz, exactly what the jack plays. HDMI carries
  48 kHz, so the RP2350 converts the rate. With the hard lock the two rates are in a fixed
  ratio.
* Sound in an HDMI stream goes in packets between the lines ("data islands"). HSTX encodes
  pixels and sync by itself; the packets have been sent through it by others (the
  hsdaoh-rp2350 project uses Shuichi Takano's encoder for them, and CircuitPython 11 plays
  48 kHz sound through HSTX boards; both read 2026-11-30, neither tried). No example in C
  that sends audio packets this way was found, so this is the least certain part.
  (Wrong: CircuitPython's is in C. See "The first experiment is written".)
* The 3.5 mm output jack stays.

### Audio input

Unchanged. It is a comparator, a ramp and CPLD2's AUDIO register counting once a line
(`spec/board.json`, `audio_in`; decided 2026-11-29), and nothing in it touches PS/2 or the
RP2350. CPLD2's two pins for it, `ain_cmp` and the ramp, stay where they are. While
AUDCTL.REC is set the AUDIO pin stays low (`docs/architecture.md`, "Audio input"), so the
display is silent during a recording, as the output jack already is.

### USB

* **USB-C, the device side.** J1 today is a six-pin receptacle with power only
  (`kicad/README.md`, "USB-C"). It becomes a 16-pin USB 2.0 receptacle with its data pair
  to the RP2350's own USB pins. Programming is the chip's boot ROM: hold BOOTSEL, plug in,
  copy a file. The boot ROM is in the chip's mask ROM, so a bad image cannot stop the next
  one being loaded.
* **Two USB-A sockets, the host side.** The chip has one USB controller and the USB-C
  socket has it, so the two host ports are made with PIO by the Pico-PIO-USB library:
  low and full speed, which is what keyboards and mice are. The library lists more than
  one port as a feature (`pio_usb_add_port`; read 2026-11-30). From memory it uses two of
  the chip's three PIO blocks, which leaves the third for the capture. It wants the system
  clock at 120 MHz or a multiple.
* **Each USB-A socket** gets 5 V through a current-limited switch, and protection on its
  data lines.
* **Which keyboards.** "Whatever a stranger has" includes keyboards with a hub inside,
  wireless receivers that are a keyboard and a mouse at once, and keyboards that send more
  than the six-key report. That is firmware work in the RP2350 and the largest unknown in
  its size.

### The link to the 68000

DUART channel B, which the BIOS does not use today. Two wires, both directions, the DUART
interrupt that already exists (level 3), no CPLD pin. From the assessment of 2026-11-24
(in the history of `docs/rev2-plan.md`), which still reads right:

* The messages are the board's own: key down and up by USB usage number, mouse movement
  with wheel and buttons, game controllers later; from the 68000, the keyboard's lights, a
  version query at POST, and the video mode if the pins do not carry it.
* Framed so that a lost byte cannot leave the two ends out of step (a marker bit on the
  first byte of a message).
* The message set is specified in `spec/board.json` and `tools/gen.py` writes a header for
  the RP2350's firmware beside the ones for the BIOS and the emulator.
* To settle: the rate (the 68681's receiver holds three bytes, and the level-4 line
  interrupt runs ahead of it), and whether the RP2350 paces its bytes.

Channel B stops being a free serial port, and its header J11 goes or stays only as a tap
for bring-up. Channel A, its header and the POST on it do not change.

**Accepted (Brad):** the monitor reads only the keyboard (`fw/README.md`: `input_pollchar`
reads the keyboard only), so with the RP2350's firmware missing or broken the board boots,
shows its POST on serial A and a picture on composite, and cannot be typed at.

### Pins

On the 60-pin RP2350A, which has 30 (the 80-pin RP2350B has 48):

| use | pins |
|---|---|
| HSTX to the HDMI socket (GPIO 12 to 19) | 8 |
| pixel byte | 8 |
| HSYNC, VSYNC, CPUCLK | 3 |
| the audio pulse | 1 |
| two USB host ports | 4 |
| link to DUART channel B | 2 |
| a status LED | 1 |
| USB-A power: enable, fault | 2 |
| **total** | **29** |

It fits with one to spare. HIRES and MONO as pins would need two more, which is the
RP2350B or dropping the LED and the fault input.

Thirteen of the inputs come from 5 V logic (the pixel byte, the three timing nets, the
audio pulse, the DUART's transmitter). The assessment of 2026-11-24 recorded that the
chip's ordinary pins stand 5 V on the A4 stepping while its 3.3 V supply is up and are
damaged by it when that supply is down: series resistors, and a look at the order the two
rails rise in. The oscillator feed for the hard lock goes to the crystal input, which is
not one of those pins and needs its own divider or buffer.

### Power

* The rev C3 board is recorded as drawing about 1 A (`kicad/ORDER.md`), with the AD724
  that revision 2 no longer has. Add the RP2350, two USB devices and the display's 5 V
  pin. The sum has to be made, and the 2 A polyfuse and the supply the board asks of its
  USB-C source looked at with it: a computer's port may offer less than this needs.
* The 3.3 V regulator (U12, AP2112K) feeds the SD card today and would feed the RP2350
  too. The chip makes its own core voltage with a switching regulator that needs one
  particular inductor.

### The chip on the board

The bare RP2350A, A4 stepping, with its flash chip, the crystal or the oscillator feed,
the inductor, a BOOTSEL button and a reset. It is a fine-pitch package with a pad
underneath, so the fabricator mounts it, as it mounts the other surface-mount parts. A
Pico 2 module soldered down was considered and is worse here: its own USB socket, its own
crystal (no hard lock), and 26 pins.

## What it changes in the repository

Following the table in `CLAUDE.md`, from the spec down. This is the table of 2026-11-30,
kept as written; "Where this file contradicts itself" lists what in it was overtaken the
same day (the receiver stays, the DUART is not touched), and **as of 2026-12-05** its rows
stand like this: the spec, `tools/gen.py`, `hdl/`, `fw/` and `emu/` are done for the
keyboard and the mouse ("What exists", near the top; the register is LINKDATA, not gone,
`fw/ps2.c` became `keys.c` and `kbd.c` went, the mouse driver that did exist by then gave
way too, and the emulator's messages go through CPLD2's receiver, not channel B); the
programmer's guide, the READMEs, `docs/architecture.md` and `docs/rev2-plan.md` follow them;
the RP2354B's firmware directory, its pin table in the spec, its sheet in `kicad/` and
`enclosure/` are not started.

| layer | change |
|---|---|
| `spec/board.json` | PS2DATA, the PS/2 bits of INTSTAT, INTEN and GPIO go; four pixel pins (and perhaps HIRES and MONO) on CPLD2; the link's messages and constants; the RP2350's pin table, checked against the netlist as the CPLDs' are; a new glue revision number |
| `tools/gen.py`, `generated/` | a header for the RP2350's firmware; the message tables in `HARDWARE.md`; `palette.h` is used as it is |
| `hdl/` | CPLD2 loses the PS/2 receiver and gains `pix[7:4]` as outputs; the testbench's PS/2 tests go and a check of the pixel pins comes; a new fit; CPLD1 does not change |
| `fw/` | `ps2.c` and `kbd.c` give way to a driver for the link; `input.c` takes key events from it; the mouse arrives as events (no mouse driver exists yet, so nothing is lost); `info hw` reports the RP2350's version |
| a new directory for the RP2350's firmware | C on the Pico SDK: capture, the display, sound, USB host, the link. A second toolchain and a second thing to flash |
| `emu/` | the keyboard and mouse come in as link messages on DUART channel B in place of PS/2 frames; `--type` and the tests keep working through that; the window already shows what the display would |
| `sdk/` | nothing for the display. A mouse call, when there is one, reads events the link delivered |
| `docs/programmers-guide.md`, `fw/README.md` | the keyboard chapter, the registers, interrupts (level 2 loses PS/2), the link |
| `docs/users-guide/` | plugging in (a display, a keyboard, a mouse), the board tour, connectors and pinouts, the case; the quick-reference card where it names a connector; the index |
| `docs/experience-plan.md` | the paint program's note about a PS/2 mouse on port B |
| `kicad/`, `enclosure/` | the RP2350 and its parts, the HDMI socket, two USB-A sockets, the 16-pin USB-C, the switches and protection, the button; the PS/2 jacks and J11 go; `parts.json`, `fab_export.py`, `ORDER.md`; new openings in the case |
| `docs/rev2-plan.md` | the decisions "One video output: composite" (2026-11-29) and "The RP2350 is out" (2026-11-29) get their successors; cost, section 4 |

## Try it first

Before the board is drawn, on what is in hand:

* **The picture.** The rev C3 board's CPLD2 already puts an eight-bit pixel on pins (to
  its resistor ladders, as R3G3B2) with HSYNC and VSYNC. A Pico 2 with a DVI breakout,
  wired to those pins through the level shifter, can prove the capture, the doubled
  output, the soft lock (it has its own crystal) and which displays accept the timing.
  Rev C3 runs at 12 MHz, so its numbers differ; the method does not.
* **The keyboard.** Rev C3 has channel B on J11. The same Pico 2 with one PIO-USB port can
  send key messages there, to a BIOS on a branch of `rev-c3-bringup`.
* **Sound in the HDMI stream** needs neither board: a Pico 2, a breakout and a display.
  It is the least certain part and can be tried alone.
* **CPLD2's fit** with the PS/2 receiver out and the four pixel pins in can be run today.

## To check

From memory or from secondary sources; each is a real open point.

* RP2350 PLL limits used in the search: reference at least 5 MHz, the oscillator between
  750 and 1600 MHz, feedback divider 16 to 320, post dividers 1 to 7. That the serialiser's
  clock can come from the second PLL.
* The crystal input driven by an external clock, and at what level.
* The boot ROM's USB mode with a clock other than 12 MHz (one-time-programmable settings).
* USB tolerances: 0.25% for a full-speed device's bit rate, 0.05% for a host.
* Pico-PIO-USB: two ports sharing its state machines; two PIO blocks used; that it runs
  beside the capture and the serialiser's interrupts without either missing its time; its
  clock requirement (sources say a multiple of 120 MHz).
* TinyUSB as the host stack over two PIO ports, with hubs and combined devices.
* HDMI: 640 x 480 with totals of 798 x 524, or with lines of alternating length, on real
  displays; audio packets through HSTX; the socket's 5 V pin (55 mA remembered).
* 5 V on the RP2350's inputs (A4 stepping), and the 68681's input threshold against a
  3.3 V output (2.0 V remembered).
* The power sum, and what the USB-C source must offer.
* The 16-pin USB-C receptacle's part and footprint.
* CPLD2: the fit, and the flip-flops really freed.
* Cost against the limit in `docs/rev2-plan.md` ("under $100 for the boards").

## The other direction: parts of 1983

Looked at on 2026-11-30 before any of the above, against `docs/architecture.md`.

| | the board | with parts of 1983 |
|---|---|---|
| RAM | two accesses (video, then CPU) in a 279 ns slot, about 90 ns each, which is why the SRAM is a 55 ns part | static RAM of the time was 2K x 8 at 120 to 200 ns, with 8K x 8 just arriving; 1 MB would be 128 of the larger. Dynamic RAM was the 64K x 1 4164: 150 ns access and a cycle of 260 to 270 ns, so **one** access fits a slot, not two |
| what follows | 14.3 MHz, a word of video every slot | the CPU at 7.16 MHz with video and CPU taking alternate 280 ns cycles, which is the Amiga's arrangement; half the video data, so four bits a pixel at 320 wide (or the frame buffer read 32 chips wide; calculated, not simulated); 16 or 32 chips for 128 or 256 KB, and 128 chips for 1 MB |
| ROM | 70 ns flash, no wait state, programmed in place | EPROMs of 250 ns (200 selected): one or two wait states at 14.3 MHz, none at 7.16; 256 KB is eight 27256 or sixteen 27128; erased under ultraviolet and programmed out of the board |
| drive C: | 768 KB of the flash | no cheap equivalent; bubble memory (Intel 7110, 128 KB a module, 1979) is the honest one |
| storage | microSD | cassette through the audio jacks the board already has (software only; 162 KB of BASIC at 1200 baud is about 22 minutes), or a 360 KB floppy on a WD179x or a uPD765, which FatFs would read as it stands |
| CPU, glue, serial | MC68HC000, two ATF1508AS, 68681 | NMOS 68000 at 8 MHz; about 240 macrocells of PALs and TTL; a 6850 or Z8530 (the 68681's data sheet in hand is of 1985) |

Not confirmed by the searches made: the year of the 27256, the year of the WD1770, and the
access time of the first 6264s.

## Sources read on 2026-11-30

The RP2350 and its software:

* RP2350 HSTX, its pins and the DVI example: <https://www.cnx-software.com/2024/08/15/raspberry-pi-rp2350-hstx-high-speed-serial-transmit-interface/>
* pico-examples, `dvi_out_hstx_encoder` (RGB332): <https://gitee.com/xianii/pico-examples>
* Adafruit's HSTX DVI board: <https://learn.adafruit.com/adafruit-picowbell-hstx-dvi-output>
* Hardware design with RP2350: <https://pip-assets.raspberrypi.com/categories/1214-rp2350/documents/RP-008280-DS-2-hardware-design-with-rp2350.pdf>
* RP2350 product brief: <https://datasheets.raspberrypi.com/rp2350/rp2350-product-brief.pdf>
* Pico-PIO-USB: <https://github.com/sekigon-gonnoc/Pico-PIO-USB>, and with the current SDK: <https://github.com/sekigon-gonnoc/Pico-PIO-USB/discussions/194>
* TinyUSB's hub driver: <https://pigweed.googlesource.com/third_party/github/hathach/tinyusb/+/e115e087281bf1c52f4c67d1bec3f6a778acce15/src/host/hub.c>
* DVI audio in CircuitPython 11: <https://learn.adafruit.com/using-dvi-video-in-circuitpython/dvi-audio>
* hsdaoh-rp2350 (HDMI data islands through HSTX): <https://www.hackster.io/news/steve-markgraf-releases-a-new-hsdaoh-to-give-the-raspberry-pi-pico-2-rp2350-high-speed-data-472d5ad3e3dc>
* PicoDVI-N64 (a console's digital video captured and sent as DVI by an RP2040): <https://github.com/kbeckmann/PicoDVI-N64>
* Read 2026-12-05, for the schematic: the RP2350 data sheet, release 9 (build of
  2026-11-19): the pins of the 80-pin package (Table 1674), the pad kinds and their limits
  (14.8.2.1, Table 1680), the PIO GPIOBASE register, the functions of each GPIO, the core
  regulator's circuit (Figure 22), typical currents (14.9.7):
  <https://datasheets.raspberrypi.com/rp2350/rp2350-datasheet.pdf>; "Hardware design with
  RP2350", release 3 (the crystal, the inductor, BOOTSEL, the 27 ohm resistors, what to
  leave out for an RP2354): <https://datasheets.raspberrypi.com/rp2350/hardware-design-with-rp2350.pdf>;
  SN74LVC541A, TI SCAS298: <https://www.ti.com/lit/ds/symlink/sn74lvc541a.pdf>; TPS2051C,
  TI SLVSAU6: <https://www.ti.com/lit/ds/symlink/tps2051c.pdf>; AP2331:
  <https://www.diodes.com/assets/Datasheets/AP2331.pdf>; TPD4E05U06, TI SLVSBO7:
  <https://www.ti.com/lit/ds/symlink/tpd4e05u06.pdf>; USBLC6-2:
  <https://www.st.com/resource/en/datasheet/usblc6-2.pdf>; later the same day, for the
  pull-downs and the regulator: the same data sheet's erratum RP2350-E9 (appendix D.5.1,
  "Affects RP2350 A2"), the A3's list of fixes (appendix C), the pads' pull-down
  resistance (36 to 113 k at 3.3 V) and the USB pins' (14.25 to 15.75 k), both in 14.9;
  the PIO USB library's README ("Series 22ohm resitors are better") and its
  `gpio_pull_down` on both pins of a host port (src/pio_usb.c):
  <https://github.com/sekigon-gonnoc/Pico-PIO-USB>; AP2114 (pins of the H package, 128
  degrees a watt, 4.7 uF): <https://www.diodes.com/assets/Datasheets/AP2114.pdf>; AP2112
  (184 degrees a watt in SOT-25): <https://www.diodes.com/assets/Datasheets/AP2112.pdf>
* Read 2026-12-04: the A4 stepping, 5 V tolerance and its condition, and the RP2354 (2 MB of flash in the package, pin-compatible, $1.40 against $1.20 for the RP2350B; no date of availability given): <https://www.raspberrypi.com/news/rp2350-a4-rp2354-and-a-new-hacking-challenge/>

Parts of 1983:

* Mostek MK4564-15 (150 ns, 260 ns cycle): <https://www.minuszerodegrees.net/memory/4164/datasheet_MK4564-15_and_MK4564-20.pdf>
* Fujitsu MB8264 (270 ns cycle): <https://www.minuszerodegrees.net/memory/4164/datasheet_MB8264.pdf>
* Toshiba MOS Memory, 1986: <https://ftp.mirrorservice.org/sites/www.bitsavers.org/components/toshiba/_dataBook/1986_Toshiba_MOS_Memory.pdf>
* Hitachi Hyoron, July 1982 (the 8K x 8 CMOS static RAM): <https://www.hitachihyoron.com/jp/pdf/1982/07/1982_07_07.pdf>
* Amiga chip set, the 280 ns colour clock: <https://en.wikipedia.org/wiki/Amiga_Original_Chip_Set>
* Intel 7110 bubble memory: <https://hub.catalogit.app/vintagecomputer.gallery/folder/entry/0c81b630-21fb-11ef-ad5d-5d2641cf1d56>
* WD1772: <https://www.cpcwiki.eu/imgs/3/35/WD1772-JLG.pdf>
