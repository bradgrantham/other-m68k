# An RP2350 on the board: HDMI, USB keyboard and mouse (proposal, 2026-11-30)

**Not decided.** Brad, 2026-11-30: "It feels probably right but is a big change", and "I
will need to let this soak." Nothing here is built, fitted, simulated or tried. The
rejection of 2026-11-29 in `docs/rev2-plan.md` ("An RP2350 as the board's peripheral
adapter") stands until he says otherwise; this file is the proposal that would replace it.
What he has already said about its shape is under "Settled within the proposal" below, so
that the soak starts from the right picture.

**Read "Second pass" first.** Later on 2026-11-30 Brad asked for the larger chip on the bus
and allowed a frame store. That section changes three things in the sections after it: how
the picture keeps step (a frame store and standard timing, no lock), how keys and the mouse
reach the 68000 (through CPLD2's receiver, which Brad chose, with channel B left free), and
the chip (RP2350B). The
later sections are kept as written, as the working behind it.

Each figure below says where it comes from: the repository, a calculation made for this
file, a source read on 2026-11-30 (listed at the end), or memory. The ones from memory are
collected under "To check".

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
| composite video | kept ("Keep composite for novelty") |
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

Following the table in `CLAUDE.md`, from the spec down.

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

Parts of 1983:

* Mostek MK4564-15 (150 ns, 260 ns cycle): <https://www.minuszerodegrees.net/memory/4164/datasheet_MK4564-15_and_MK4564-20.pdf>
* Fujitsu MB8264 (270 ns cycle): <https://www.minuszerodegrees.net/memory/4164/datasheet_MB8264.pdf>
* Toshiba MOS Memory, 1986: <https://ftp.mirrorservice.org/sites/www.bitsavers.org/components/toshiba/_dataBook/1986_Toshiba_MOS_Memory.pdf>
* Hitachi Hyoron, July 1982 (the 8K x 8 CMOS static RAM): <https://www.hitachihyoron.com/jp/pdf/1982/07/1982_07_07.pdf>
* Amiga chip set, the 280 ns colour clock: <https://en.wikipedia.org/wiki/Amiga_Original_Chip_Set>
* Intel 7110 bubble memory: <https://hub.catalogit.app/vintagecomputer.gallery/folder/entry/0c81b630-21fb-11ef-ad5d-5d2641cf1d56>
* WD1772: <https://www.cpcwiki.eu/imgs/3/35/WD1772-JLG.pdf>
