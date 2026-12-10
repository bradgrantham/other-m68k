<!-- Generated from spec/board.json by tools/gen.py -- DO NOT EDIT; edit the spec and run `make gen`. -->
# Griffin Jr. hardware reference

68000 SBC: 1 MB SRAM, 1 MB flash ROM window (256 KB BIOS image + 768 KB FAT12 volume), memory-mapped 320x240 composite colour framebuffer of hue/saturation/luminance bytes, with a 640x240 mode of 16 greys, made without a video encoder chip and time-slicing the SRAM with the CPU; 28.636 MHz oscillator (8 x the NTSC colour subcarrier, so one bus slot is one subcarrier cycle) and a 14.318 MHz CPU; a USB keyboard and mouse and a second picture and sound output over HDMI, both through an RP2354B that listens to the machine and never answers a bus cycle (see link); Atari joystick/paddle port on the DUART's I/O pins, bit-banged SD, 68681 DUART serial (two FTDI headers), 8-bit audio (one sample per video line, played by CPLD2 as a pulse of that width four times a line). This is board revision 2, planned and not yet built (docs/rev2-plan.md); the board that was built, rev C3 (24 MHz, RGB332, AD724 encoder), is the git tag rev-c3.

CPU clock 14.318 MHz from a 29 MHz oscillator; one slot = 4 CPU clocks.

## Memory map

| Region | Start | End | Size | Kind | Notes |
|---|---|---|---|---|---|
| RAM | 0x000000 | 0x0FFFFF | 1024 KB | ram | 1 MB SRAM. Time-sliced with the video fetch; CPU accesses are phase-aligned by DTACK (0 or 2 wait clocks). CPLD1 drives MA0..MA16 (CPU A1..A17 or the video counter); CPLD2 drives MA17..MA18 (CPU A18..A19 in the CPU half of a slot, the framebuffer pages' fixed bits 19..18 during the video fetch). At reset the ROM is overlaid here until the first access to the ROM region. |
| ROM | 0xE00000 | 0xEFFFFF | 1024 KB | rom | 1 MB flash window. The BIOS image occupies the first 256 KB (ROM_IMAGE_SIZE, checksum in its last word); the remaining 768 KB (FLASH_VOL_OFFSET..) hold a FAT12 volume that the BIOS mounts as drive C: (see "flash" volume_desc). Reads: zero wait states, not subject to slot alignment. Writes get DTACK and reach the chips (ROMWE), so the firmware can reprogram itself in place and write the volume with the JEDEC command sequence (see "flash"). Vectors at offset 0 (overlaid at 0x000000 at reset). |
| IO | 0xF00000 | 0xF0FFFF | 64 KB | io | CPLD2 peripheral registers. 16-bit word access only; address bits A4..A15 are not decoded, so the 16-byte register block repeats through the region. INTEN, GPIO and AUDCTL are write-only (read as 0): the fitter budget does not allow read-back; software keeps shadows. AUDIO reads back, which the audio input needs. SDIO reads back the six card lines. |
| SWITCHES | 0xF10000 | 0xF1FFFF | 64 KB | io | CPLD1 soft switches. Write-only; writing any value to the address performs the action. Reads return garbage. |
| DUART | 0xF20000 | 0xF2FFFF | 64 KB | io | 68681 DUART. Byte registers on D7..D0 at ODD addresses (A1..A4 -> RS1..RS4); A5..A15 ignored. Use odd-address byte accesses only: an even-byte or word cycle still selects the chip (undefined data; a read pops the FIFO into the wrong lane). DTACK comes from the DUART (open drain, shared with CPLD1); accesses are not slot aligned. |

BERR asserted (bus error exception) for any access outside the regions above, except the interrupt-acknowledge pattern A23..A4 all ones, which is autovectored via VPA.

## Flash ROM

SST39SF040-70-4C-PHE, one per byte lane (U4 = D15..D8 even bytes, U5 = D7..D0 odd bytes). Chip 512 KB, sectors 4096 bytes per chip (8192 bytes in the CPU's word view).

Both chips see the same command sequence because every command is issued as a WORD write with the byte repeated in both halves: chip byte address N is CPU address ROM_BASE + 2N, so the JEDEC unlock addresses 0x5555/0x2AAA become FLASH_CMD1 = ROM_BASE + 0xAAAA and FLASH_CMD2 = ROM_BASE + 0x5554. Program a word: 0xAAAA->CMD1, 0x5555->CMD2, 0xA0A0->CMD1, data->address, then poll until a read returns the data (each byte shows toggling DQ6 / inverted DQ7 while busy; at most 20 us). Erase the 8 KB (CPU view) sector holding address X: 0xAAAA->CMD1, 0x5555->CMD2, 0x8080->CMD1, 0xAAAA->CMD1, 0x5555->CMD2, 0x3030->X, poll until 0xFFFF (at most 25 ms). ID: 0xAAAA->CMD1, 0x5555->CMD2, 0x9090->CMD1; read ROM_BASE -> 0xBFBF, ROM_BASE+2 -> 0xB7B7; 0xF0F0 anywhere exits. Programming only clears bits: erase first. The chips cannot be read (code cannot run from them) while an operation is in progress, so the routine that issues commands runs from RAM with interrupts masked; the NMI button must not be pressed meanwhile. Only word writes are used; a byte write would present the same byte to both chips (the 68000 duplicates write data on both bus halves) and is not part of the protocol.

Drive C: is a FAT12 volume (512-byte sectors, 1536 of them, 4 KB clusters, two FATs, 224 root entries, data aligned to the 8 KB erase sector) in the window at ROM_BASE + FLASH_VOL_OFFSET. The BIOS reads it directly from the flash and writes it through an 8 KB erase-sector cache: a sector write loads the enclosing erase sector into RAM, patches it and, when the cache must move or the file is synced/closed, erases and reprograms the whole 8 KB from a RAM-resident routine with interrupts masked (about 100 ms by the data sheet: erase up to 25 ms plus 4096 word programs of up to 20 us; the emulator's model takes about 150 ms; the routine counts the VBLANK flags it sees meanwhile so the tick counter and the clock stay right, but serial receive bytes beyond the DUART's 3-byte FIFO are lost and audio repeats its last sample). The volume lives in its own erase sectors, so the monitor's `flash` command, which rewrites only the first ROM_IMAGE_SIZE bytes, leaves it intact, and programming the chips in the TL866 from rom_even.bin/rom_odd.bin (built from fw/build/flash.img = BIOS image + volume image) installs both. The emulator's --rom-save keeps writes across runs. The monitor's `format C:` recreates an empty volume.

| Constant | Value |
|---|---|
| FLASH_CHIP_SIZE | 0x080000UL |
| FLASH_SECTOR_BYTES | 0x002000UL |
| FLASH_VOL_OFFSET | 0x040000UL |
| FLASH_VOL_SIZE | 0x0C0000UL |
| FLASH_CMD1 | 0xE0AAAAUL |
| FLASH_CMD2 | 0xE05554UL |
| FLASH_MFR_ID | 0xBF |
| FLASH_DEV_ID | 0xB7 |
| FLASH_T_BYTE_PROGRAM_US | 20 |
| FLASH_T_SECTOR_ERASE_MS | 25 |
| FLASH_T_CHIP_ERASE_MS | 100 |

## RAM layout

| Area | Start | End | Size | Purpose |
|---|---|---|---|---|
| VECTORS | 0x000000 | 0x0003FF | 1024 bytes | Exception vector table (RAM after overlay clears). |
| SYSDATA | 0x000400 | 0x007FFF | 31744 bytes | BIOS .data/.bss (31 KB: file tables for two volumes, the 8 KB flash erase-sector cache, the flash RAM routine, the script stack); supervisor stack grows down from the top (0x008000). |
| USER | 0x008000 | 0x0DA7FF | 862208 bytes | User program load region (ELF link address 0x008000). User stack grows down from the top (0x0DA800). Extends to 0x0ED400 if page 1 of the framebuffer is not used. |
| FB1 | 0x0DA800 | 0x0ED3FF | 76800 bytes | Framebuffer page 1 (optional double buffer). |
| FB0 | 0x0ED400 | 0x0FFFFF | 76800 bytes | Framebuffer page 0 (default, displayed after reset). |

## Video

320x240, 8 bpp HSL314. bits 7..5 hue (the phase of the chroma square wave: hue n leads the colour burst by n eighths of a subcarrier cycle), bit 4 saturation (0 = grey, 1 = colour), bits 3..0 luminance. Byte at the even (upper, D15..D8) address is the left pixel of the word. With GPIO.HIRES set a byte is two pixels of four bits, luminance only, the high nibble on the left: 640 pixels a line in the same 320 bytes. GPIO.MONO removes the colour burst and the chroma.

Pages: page 0 at 0x0ED400, page 1 at 0x0DA800

Encoder: None. CPLD2 drives four luminance pins into a resistor DAC, three chroma pins (a square wave at the subcarrier frequency, its inverse, or a steady level, in combinations that all have the same mean) and composite sync. NTSC only.

| Standard | Line clocks | H active/front/sync/back | Lines | V active/bottom/sync/top | Rates |
|---|---|---|---|---|---|
| NTSC | 912 | 640/80/68/124 | 262 | 240/3/3/16 | 15.700 kHz, 59.92 Hz |

All horizontal quantities are CPU clocks and are multiples of the 4-clock slot, so the active region never jitters against the slot grid. Video fetches one 16-bit word (two pixels) per slot during the active region.

Horizontal count 0 = first active pixel; vertical count 0 = first active line. The VBLANK interrupt flag sets at the leading edge of vertical sync (line v_active + v_bottom), not at the end of active video.

### Video output network

The resistors that make composite video from CPLD2's eight video pins. Every pin drives one resistor into a common node, which also has a resistor to +5 V and one to ground; an emitter follower and a 75 ohm series resistor take the node to the jack. Values in ohms. Proposed 2026-11-27 by calculation; not built, and the two bias resistors are to be trimmed once the CPLD's output-high voltage has been measured. tools/gen.py computes the levels from these and checks them; the emulator takes its grey scale and its colour saturation from them.

| from | resistor |
|---|---|
| LUMA3 | 3000 |
| LUMA2 | 6200 |
| LUMA1 | 12000 |
| LUMA0 | 24000 |
| CSYNC | 3900 |
| CHROMA0 (A) | 10000 |
| CHROMA1 (B) | 20000 |
| CHROMA2 (C) | 6800 |
| +5 V | 4300 |
| ground | 3600 |
| follower to jack | 75 in series |

Computed from those, with the pins' high level taken as 3.9 V and a 75 ohm load:

| quantity | value | wanted |
|---|---|---|
| sync, blanking to tip | 297 mV | 286 mV |
| white above blanking | 718 mV | 714 mV |
| burst, fundamental, peak to peak | 41.3 IRE (a square wave of 232 mV) | 40 IRE |
| colour, fundamental, peak to peak | 61.4 IRE (a square wave of 344 mV) | |
| colour against burst | 1.49 | |
| luminance moved by switching colour on | -0.24 IRE | 0 |
| lowest and highest excursion (colour on black, colour on white) | -31 and 131 IRE | 100% colour bars: -23 and 131 |
| at the load: sync tip, blanking, white | 0.19, 0.49, 1.21 V | |
| the node: lowest, highest, impedance | 1.04 V, 3.41 V, 594 ohm | |
| most current from one pin | 0.95 mA | |

Luminance codes 0..15 as a fraction of white: 0.000, 0.067, 0.134, 0.202, 0.260, 0.328, 0.395, 0.462, 0.538, 0.605, 0.672, 0.740, 0.798, 0.866, 0.933, 1.000.

What an ideal NTSC set would make of each of the 256 bytes, fed from these values, is `palette.h` (`video_rgb`: red, green and blue for every byte), with a table of the nearest byte to a colour (`video_nearest`). Both are a model, not a measurement; the emulator, `sdk/bmp.c` and `sdk/sstv_enc.c` take their colours from it. A colour's chroma is 0.30 of white at every luminance, so colours are pale, and dark and bright ones are cut off at black and white.

## Audio input

Audio input: a single-slope converter timed by CPLD2 (decided 2026-11-29; by calculation and a model, not built). A 3.5 mm mono jack takes line level (1 V rms). The signal passes a series capacitor and two resistor-capacitor low-pass stages and is biased at bias_v by a divider from +5 V; that is the comparator's inverting input. Its other input is the ramp: a capacitor to ground charged from +5 V through a resistor, and held near ground by CPLD2's AIN_RAMP pin (open drain, through ramp_series_ohm) except during a conversion. Once a video line, in the audio period that begins with HSYNC and while AUDCTL.REC is set, CPLD2 releases the ramp and the AUDIO register counts fast clocks until the comparator's output (AIN_CMP, a push-pull output; high = the ramp has passed the input) is seen high. The first high ends the conversion and CPLD2 takes the capacitor down again, so what the output does after that does not matter. The count is the conversion: the later the trip, the higher the input. tools/gen.py works out the voltage each count stands for and from it audio_in_sample[] (generated/audio_in.h), the unsigned sample for each count (128 = no signal, 1 V rms at the jack = full scale), and checks that the ramp covers the signal with the parts at their tolerance and that the signal stays inside the comparator's input range. The emulator converts a sound file with the same figures (--audio-in). The filter is two simple stages with their corners near 10 kHz, a compromise: it takes 4 dB off at 7.8 kHz, the top of the band, and only 10 dB at 15.7 kHz, so what a source has above 7.8 kHz folds back into the band a little reduced. To be listened to before the values are fixed. The audio output is silent while recording (the register is shared).

| part | value |
|---|---|
| series capacitor | 1 uF |
| filter, first stage | 4700 ohm, 3.3 nF (10.3 kHz) |
| filter, second stage | 22000 ohm, 0.68 nF (10.6 kHz) |
| bias divider | 220000 ohm to +5 V, 110000 ohm to ground |
| ramp | 10000 ohm to +5 V, 1 nF to ground. A 1 % resistor and a 5 % C0G capacitor, with a little for the capacitance of the pin and the trace. |
| ramp, to CPLD2's pin | 100 ohm. Between CPLD2's AIN_RAMP pin and the capacitor (2026-11-29). Without it the pin would short a charged capacitor to ground once a line, with nothing but the pin to limit the current, in the chip that makes the video. With it the most the pin takes is the capacitor's voltage over this resistor, under 30 mA for a few tenths of a microsecond, and the capacitor is back down within a microsecond, where it has 50 before the next conversion (tools/gen.py checks that). The price is that the ramp starts a little above the pin's level, by the supply divided between this and ramp_r_ohm. |
| comparator | TLV3201 (or MCP6561, the same pins), push-pull output |

Computed from those:

| quantity | value |
|---|---|
| the comparator's input with no signal | 1.67 V |
| loss in the divider's load on the filter | 0.73 of the input |
| line level (1 V rms) at the comparator | 1.04 V peak: 0.63 to 2.70 V (the comparator takes 0.0 to 5.0 V) |
| the same with the supply at 4.75 V | 0.55 to 2.62 V (the comparator takes 0.0 to 4.75 V); counts 34 to 228, to 244 with the parts slow |
| the same with the supply at 5.25 V | 0.71 to 2.79 V (the comparator takes 0.0 to 5.25 V); counts 41 to 215, to 230 with the parts slow |
| the ramp | from 0.10 V with a time constant of 10.0 us; 2.99 V at the last count, 2.87 V with the parts 7 % slow |
| counts for line level | 37 to 221 of 255 (to 237 with the parts 7 % slow) |
| one count | 15.3 mV at the bottom of the signal, 8.0 mV at the top |
| the filter's loss | 3.9 dB at 7.8 kHz (half the sample rate), 10.3 dB at 15.7 kHz |
| the capacitor going back down | within a millivolt in 0.9 us of the 55 us it has; 30 mA at most into the pin |

How close to ground and to the supply the comparator's inputs may come and the comparison still be promised. The TLV3201's common-mode range is from 0.2 V below ground to 0.2 V above the supply over its whole temperature range (TI SBOS561C, electrical characteristics at 5 V), and the data sheet says its output does not invert when an input goes past a rail (8.1.1); the range is taken here as ground to the supply. So the ramp is inside it from where it starts, and so is a signal well over line level. The MCP6561 (Microchip DS20002139E) has the same pins in the same package (SOT-23-5: 1 output, 2 ground, 3 +, 4 -, 5 supply), a range 0.3 V past both rails at 5.5 V and the same statement about inversion, with an offset of up to 10 mV where the TLV3201 has 3 to 4: either part fits the board. Until 2026-11-29 the part was an LM311 (TI SLCS007K), whose range is 0.5 V above ground to 2.0 V below the supply and is given only for supplies of +15 and -15 V: the ramp started below it, where the data sheet does not say what the output does, and at a supply of 4.75 V the bottom of a line-level signal came within 0.05 V of it. The bias divider and the ramp's resistor (first 330 k, 220 k and 8.2 k) were set for that part's range and are kept: they suit this one as well.

For the board, from the TLV3201 data sheet's layout guidelines (8.4.1) and the circuit: 100 nF at the comparator's supply pin; the ramp's capacitor and the second filter capacitor at its two input pins, with the ramp's resistor, the series resistor and the bias divider beside them; the output's track kept away from the two inputs; unbroken ground under all of it; the comparator close to CPLD2's two pins, and all of it away from the oscillator and the video output. A test point each on AIN_SIG, AIN_RAMP and AIN_CMP.

`audio_in.h` has these figures and `audio_in_sample[]`, the sample for each count.

## IO registers (base 0xF00000, 16-bit)

CPLD2 peripheral registers. 16-bit word access only; address bits A4..A15 are not decoded, so the 16-byte register block repeats through the region. INTEN, GPIO and AUDCTL are write-only (read as 0): the fitter budget does not allow read-back; software keeps shadows. AUDIO reads back, which the audio input needs. SDIO reads back the six card lines.

### INTSTAT @ 0xF00000 (RW)

Interrupt and pin status. Reading returns flags and live pin levels; bits not listed read 0. Writing 1 to a clearable bit clears it.

| Bit | Name | Description |
|---|---|---|
| 0 | VBLANK | Set at the leading edge of vertical sync (3 lines after the last active line on NTSC). W1C. |
| 1 | HSYNC | Set at start of each horizontal sync. W1C. |
| 2 | LINKRDY | A byte from the RP2354B (the keyboard and the mouse; see link) waits in LINKDATA; cleared by reading LINKDATA. |
| 3 | DUARTIRQ | Live level of the DUART IRQ pin, inverted (1 = DUART requesting). Read the DUART ISR for the cause. |
| 5 | LINKERR | The stop bit of the last frame from the RP2354B was not 1 (a framing error). Parity is not checked in CPLD2: the parity bit is LINKDATA.PARITY and the host checks it. W1C. |
| 7 | NMIBTN | Live level of the NMI/break pushbutton (1 = pressed). |
| 13 | VSYNCPIN | Live vertical sync (1 during vsync lines). |
| 14 | DEPIN | Live display enable (1 during active video). |
| 15 | HSYNCPIN | Live horizontal sync (1 during sync). |

### INTEN @ 0xF00002 (W) reset 0x0000

Interrupt enables (write-only, reads 0). A pending flag with its enable set drives IPL at the level listed in interrupts[].

| Bit | Name | Description |
|---|---|---|
| 0 | VBLANK | Enable level-1 interrupt on VBLANK flag. |
| 1 | HSYNC | Enable level-4 interrupt on HSYNC flag. |
| 2 | LINK | Enable level-2 interrupt on LINKRDY. |
| 3 | DUART | Enable level-3 interrupt while the DUART IRQ pin is asserted. |

### SDIO @ 0xF00004 (RW) reset 0x003F

SD card lines, native 4-bit SD bus bit-banged by the CPU (revision 7). Each bit is an open-drain driver: writing 0 drives the line low, writing 1 releases it to the 10 k pull-up (3.3 V). Reading returns the LEVEL of each line in the same bit position (the card drives CMD during responses and DAT0..3 during reads), so no shadow is needed: read-modify-write works, but the usual loop writes a precomputed word per clock phase. The card samples CMD/DAT on the rising edge of CLK and drives them after the falling edge; the CPU drives CLK low (bit 1 = 0), sets CMD/DAT, then releases CLK (bit 1 = 1). Reset 0x003F: everything released, bus idle with CLK high. SPI mode is no longer wired: CMD has no divider and the card's responses come back on CMD.

| Bit | Name | Description |
|---|---|---|
| 0 | DAT3 | DAT3 (the SPI-mode CS pin). Data line in 4-bit mode; drive low = 0, release = 1. |
| 1 | CLK | Card clock, host driven: 0 drives low, 1 releases high. Idle high. |
| 2 | CMD | Command line, bidirectional: host commands (with CRC7), card responses. |
| 3 | DAT0 | Data line 0 (the only data line in 1-bit mode; busy signal after a write). |
| 4 | DAT1 | Data line 1. |
| 5 | DAT2 | Data line 2. |

### GPIO @ 0xF00006 (W) reset 0x0000

Misc outputs (write-only, reads 0). Bits 2 and 5 select the video mode; the RP2354B hears writes to this register to know the mode (see link), and the reset line tells it that the register went back to 0.

| Bit | Name | Description |
|---|---|---|
| 3 | LED0 | Diagnostic LED 0 (1 = on). |
| 4 | LED1 | Diagnostic LED 1 (1 = on). |
| 2 | MONO | 1 = no colour burst and no chroma: a monochrome picture. |
| 5 | HIRES | 1 = 640 pixels a line, four bits each, luminance only (see video.pixel_desc). The burst stays under MONO. |

### LINKDATA @ 0xF00008 (RW)

Read: the last byte the RP2354B sent (bits 7..0) and its parity bit (bit 8); reading clears INTSTAT.LINKRDY. CPLD2 holds the link's clock wire low from the stop bit until this register is read, so the RP2354B keeps its next byte until then and nothing is lost when the 68000 is slow to read. Write: CPLD2 stores nothing; the RP2354B, which listens to writes in the I/O region, takes the low byte as a command (see link, from_bios). A write is not acknowledged and is lost if the RP2354B is not running.

| Bit | Name | Description |
|---|---|---|
| 7..0 | DATA | Read: the received byte of a message. Write: a command byte for the RP2354B. |
| 8 | PARITY | Read only: the parity bit of the frame as received. A good frame has an odd number of ones in bits 8..0; the host checks this (CPLD2 does not, from glue revision 3). |

### AUDIO @ 0xF0000A (RW) reset 0x0000

Audio sample when playing, conversion count when recording (AUDCTL.REC). Playing: the low byte sets the width of the pulse on the audio pin: the pin is high for (value + 1) fast clocks (35 ns each) in every period of 456, four periods to a video line (62.8 kHz), so the level after the output filter is (value + 1) / 456 of 5 V, 0.2 % to 56 %, and the byte is an unsigned sample (0x80 = silence). There is no counter beside the register: CPLD1 holds AUDSTEP high for 256 fast clocks (32 bus slots) of each period of 57 slots, and while it is high the register itself counts up, so after the 256 counts it holds the written value again; the pin goes high when the count passes 0xFF and low when AUDSTEP falls. The pulse is therefore at the end of the count and a value keeps playing until the next write. A write must not land while the register counts, so CPLD1 makes one wait: it does not answer a write to AUDIO (no DTACK) until AUDSTEP is low, at most 32 slots (128 CPU clocks) later. In the other 25 slots of each period a write takes the usual time; a count begins in the slot where HSYNC begins (audio.pwm_first_slot), which puts those 25 slots from 128 to 228 CPU clocks after the leading edge of HSYNC, where the BIOS's line handler makes its write. Write once per line from the HSYNC interrupt; the BIOS streams samples with audio_start/audio_next/audio_last. Writing two values alternately at a tone's rate makes a square wave. A read returns the register as it stands: the value written, outside a count. Recording (AUDCTL.REC = 1): the pin stays low, and the register counts only in the audio period that begins with HSYNC, from the clock after CPLD2 releases the ramp capacitor of the audio input (AIN_RAMP) until the comparator (AIN_CMP) reports that the ramp has passed the input, or to the end of the 256 clocks if it never does. So once a line the register advances by the conversion's count, 0 to 255: read it once a line, no sooner than 128 CPU clocks after the leading edge of HSYNC (the BIOS's line handler and an audio callback are later than that), subtract the last reading modulo 256, and look the difference up in audio_in_sample[] (generated/audio_in.h) for the sample. A write while recording sets the register and is otherwise without effect.

| Bit | Name | Description |
|---|---|---|
| 7..0 | SAMPLE | Pulse width less one, in fast clocks: an unsigned sample, 0x80 = silence. |

### AUDCTL @ 0xF0000C (W) reset 0x0000

Audio control (write-only, reads 0). One bit, which turns the AUDIO register from playing to recording. It is bit 4 and not bit 0 because of where the data bus reaches inside CPLD2: with the bit taken from D3, D4 or D5 the chip fits with its pins where they are, and from the others it does not (2026-11-29).

| Bit | Name | Description |
|---|---|---|
| 4 | REC | 1 = the AUDIO register records (see AUDIO and audio_in): the audio pin stays low and the register counts only during a conversion of the audio input, one a video line. 0 = it plays. The BIOS writes it (sys_audio_rec). |

### ID @ 0xF0000E (R) reset 0x6805

Board/glue identification: 0x68 in the upper byte, CPLD2 logic revision in the lower byte. 2 = the rev C3 board as built (PS/2 parity checked in CPLD2); 3 = the rev C3 board with PS/2 parity left to the host; 4 = board revision 2 with two PS/2 ports (never built); 5 = board revision 2 with the RP2354B: one receiver for its messages (LINKDATA), no PS/2 line bits in GPIO or INTSTAT, the whole pixel byte on pins.

| Bit | Name | Description |
|---|---|---|
| 7..0 | REV | Glue logic revision. |
| 15..8 | MAGIC | Always 0x68. |

## SWITCHES registers (base 0xF10000, 16-bit)

### PAGE0 @ 0xF10000 (W)

Display framebuffer page 0 (0x0ED400) starting next frame.

### PAGE1 @ 0xF10002 (W)

Display framebuffer page 1 (0x0DA800) starting next frame.

## DUART registers (base 0xF20000, 8-bit, byte access at odd addresses)

MC68681 registers; one name per direction where read and write differ at the same offset. Offsets 5 and 21 must not be READ (factory test locations: CRA/CRB are write-only). Even-address bytes and word accesses in this region do hit the chip (DUARTCS is asserted for any cycle in the region) with undefined data: do not use them.

### MRA @ 0xF20001 (RW)

Mode register: first access after reset or a 'reset MR pointer' command is MR1 (bits: 1..0 bits per char 00=5..11=8, 2 parity mode, 4..3 parity type, 5 error mode, 6 RX interrupt select, 7 RX RTS control), the next is MR2 (bits: 3..0 stop bits (0x7 = 1 stop), 4 CTS enable TX, 5 RTS control, 7..6 channel mode 00 = normal).

### SRA @ 0xF20003 (R)

Status register A.

| Bit | Name | Description |
|---|---|---|
| 0 | RXRDY | Receiver ready: a character is in the FIFO. |
| 1 | FFULL | Receiver FIFO full (3 characters). |
| 2 | TXRDY | Transmitter ready to accept a character. |
| 3 | TXEMT | Transmitter empty. |
| 4 | OE | Overrun error. |
| 5 | PE | Parity error (of the character at the FIFO top). |
| 6 | FE | Framing error. |
| 7 | RB | Received break. |

### CSRA @ 0xF20003 (W)

Clock select: bits 7..4 receiver, 3..0 transmitter baud code from the data-sheet table (set 1, ACR[7]=0: 0xC = 38.4k, 0xB = 9600, 0x8 = 2400; set 2 swaps some rows, e.g. 0xC = 19.2k).

### CRA @ 0xF20005 (W)

Command register: bits 1..0 RX enable/disable (01 enable, 10 disable), 3..2 TX enable/disable, 7..4 misc command (0001 reset MR pointer, 0010 reset RX, 0011 reset TX, 0100 reset error status, 0101 reset break-change interrupt).

### RBA @ 0xF20007 (R)

Receiver buffer A (FIFO top); reading pops the FIFO.

### TBA @ 0xF20007 (W)

Transmitter buffer A.

### IPCR @ 0xF20009 (R)

Input port change register: bits 3..0 the current levels of IP3..IP0, bits 7..4 set when that input changed since the last read (reading clears them and ISR.IPC). Change detection on an input is enabled by its ACR bit 3..0.

| Bit | Name | Description |
|---|---|---|
| 0 | IP0 | level of IP0 |
| 1 | IP1 | level of IP1 |
| 2 | IP2 | level of IP2 |
| 3 | IP3 | level of IP3 |
| 4 | DIP0 | IP0 changed since the last read |
| 5 | DIP1 | IP1 changed since the last read |
| 6 | DIP2 | IP2 changed since the last read |
| 7 | DIP3 | IP3 changed since the last read |

### ACR @ 0xF20009 (W)

Auxiliary control: bit 7 baud-rate set (0 = set 1, used here: 0xC = 38.4k), bits 6..4 counter/timer mode and source, bits 3..0 IP change interrupt enables.

| Bit | Name | Description |
|---|---|---|
| 0 | IPC0_EN | interrupt (ISR.IPC) on a change of IP0 |
| 1 | IPC1_EN | interrupt (ISR.IPC) on a change of IP1 |
| 2 | IPC2_EN | interrupt (ISR.IPC) on a change of IP2 |
| 3 | IPC3_EN | interrupt (ISR.IPC) on a change of IP3 |
| 4 | CT_MODE0 | counter/timer mode and source, bits 6..4: 000 counter IP2, 001 counter TxCA, 010 counter TxCB, 011 counter X1/16, 100 timer IP2, 101 timer IP2/16, 110 timer X1, 111 timer X1/16 |
| 5 | CT_MODE1 | see CT_MODE0 |
| 6 | CT_MODE2 | see CT_MODE0 |
| 7 | BRG_SET | baud-rate generator set (0 = set 1, used: 0xC = 38.4k) |

### ISR @ 0xF2000B (R)

Interrupt status register.

| Bit | Name | Description |
|---|---|---|
| 0 | TXRDYA | TxRDY A |
| 1 | RXRDYA | RxRDY/FFULL A |
| 2 | DBA | Change in break A |
| 3 | CTR | Counter/timer ready |
| 4 | TXRDYB | TxRDY B |
| 5 | RXRDYB | RxRDY/FFULL B |
| 6 | DBB | Change in break B |
| 7 | IPC | Input port change |

### IMR @ 0xF2000B (W)

Interrupt mask register (same bits as ISR).

| Bit | Name | Description |
|---|---|---|
| 0 | TXRDYA | TxRDY A |
| 1 | RXRDYA | RxRDY/FFULL A |
| 2 | DBA | Change in break A |
| 3 | CTR | Counter/timer ready |
| 4 | TXRDYB | TxRDY B |
| 5 | RXRDYB | RxRDY/FFULL B |
| 6 | DBB | Change in break B |
| 7 | IPC | Input port change |

### CUR @ 0xF2000D (R)

Counter upper byte.

### CTUR @ 0xF2000D (W)

Counter/timer upper preset.

### CLR @ 0xF2000F (R)

Counter lower byte.

### CTLR @ 0xF2000F (W)

Counter/timer lower preset.

### MRB @ 0xF20011 (RW)

Mode register: first access after reset or a 'reset MR pointer' command is MR1B (bits: 1..0 bits per char 00=5..11=8, 2 parity mode, 4..3 parity type, 5 error mode, 6 RX interrupt select, 7 RX RTS control), the next is MR2B (bits: 3..0 stop bits (0x7 = 1 stop), 4 CTS enable TX, 5 RTS control, 7..6 channel mode 00 = normal).

### SRB @ 0xF20013 (R)

Status register B.

| Bit | Name | Description |
|---|---|---|
| 0 | RXRDY | Receiver ready: a character is in the FIFO. |
| 1 | FFULL | Receiver FIFO full (3 characters). |
| 2 | TXRDY | Transmitter ready to accept a character. |
| 3 | TXEMT | Transmitter empty. |
| 4 | OE | Overrun error. |
| 5 | PE | Parity error (of the character at the FIFO top). |
| 6 | FE | Framing error. |
| 7 | RB | Received break. |

### CSRB @ 0xF20013 (W)

Clock select: bits 7..4 receiver, 3..0 transmitter baud code from the data-sheet table (set 1, ACR[7]=0: 0xC = 38.4k, 0xB = 9600, 0x8 = 2400; set 2 swaps some rows, e.g. 0xC = 19.2k).

### CRB @ 0xF20015 (W)

Command register: bits 1..0 RX enable/disable (01 enable, 10 disable), 3..2 TX enable/disable, 7..4 misc command (0001 reset MR pointer, 0010 reset RX, 0011 reset TX, 0100 reset error status, 0101 reset break-change interrupt).

### RBB @ 0xF20017 (R)

Receiver buffer B.

### TBB @ 0xF20017 (W)

Transmitter buffer B.

### IVR @ 0xF20019 (RW)

Interrupt vector register. Unused: IACK is tied high and interrupts are autovectored.

### IP @ 0xF2001B (R)

Input port IP0..IP5 (unlatched; bits 6 and 7 read 1). On this board the pins carry the joystick port (see "joystick"): a pressed switch reads 0.

| Bit | Name | Description |
|---|---|---|
| 0 | IP0 | joystick up / paddle A end-of-charge (Schmitt output through a diode) |
| 1 | IP1 | joystick down / paddle B end-of-charge |
| 2 | IP2 | joystick left / paddle button |
| 3 | IP3 | joystick right / paddle button |
| 4 | IP4 | joystick fire |
| 5 | IP5 | spare, pulled up |

### OPCR @ 0xF2001B (W)

Output port configuration register.

### START_CTR @ 0xF2001D (R)

Address-triggered command: start counter/timer.

### OPR_SET @ 0xF2001D (W)

Output port register: set the bits written as 1. The OP pins carry the complement of the register bits (reset: register 0, pins high). OP0 drives the paddle discharge transistors: bit 0 set = pin low = transistors off = the paddle capacitors charge; bit 0 clear = discharging (the reset state). The other OP pins are unconnected (rev C3 had OP1 on serial header J11 pin 6).

### STOP_CTR @ 0xF2001F (R)

Address-triggered command: stop counter/timer.

### OPR_RESET @ 0xF2001F (W)

Output port register: clear the bits written as 1.

## Interrupts

autovector (VPA asserted by CPLD1 on every IACK; the DUART's IACK pin is tied inactive); vector = 24 + level

| Level | Name | Vector | Source | Description |
|---|---|---|---|---|
| 1 | VBLANK | 25 (0x064) | INTSTAT.VBLANK & INTEN.VBLANK | Leading edge of vertical sync, 59.92 Hz. |
| 2 | LINK | 26 (0x068) | INTSTAT.LINKRDY & INTEN.LINK | A byte from the RP2354B is available: part of a key, mouse or status message. |
| 3 | DUART | 27 (0x06C) | DUART IRQ pin & INTEN.DUART | 68681 interrupt (receiver ready, transmitter ready, counter/timer, ...): read the DUART ISR. Level sensitive; the DUART IACK pin is tied high, so this is autovectored like the others. |
| 4 | HSYNC | 28 (0x070) | INTSTAT.HSYNC & INTEN.HSYNC | Line tick, 15.7 kHz; audio sample timer. |
| 7 | NMI | 31 (0x07C) | pushbutton | Break into monitor. Edge-triggered by the 68000. |

## Peripherals

**serial**: device: MC68681 DUART channel A on the FTDI header J2 (serial A); channel B on the identical FTDI header J11 (serial B, board rev C2; rev B/C1 brought it to the expansion header); baud: 38400; format: 8N1; xtal_hz: 3686400; csr: 0xCC; acr_brg_set: 0; mr1: 0x13; mr2: 0x07; cr_commands: OrderedDict({'RESET_MR': '0x10', 'RESET_RX': '0x20', 'RESET_TX': '0x30', 'RESET_ERR': '0x40', 'RESET_BRK': '0x50', 'ENABLE': '0x05'}); init: MR1A=0x13 (8 bits, no parity), MR2A=0x07 (1 stop), ACR=0x00 (baud-rate set 1), CSRA=0xCC (38.4k RX and TX), CRA=0x05 (enable RX+TX); IMR bit 1 (RXRDYA) for receive interrupts; note: 38400 is the highest rate in the 68681's fixed tables: CSR code 0xC is 38.4k in set 1 (ACR[7]=0) and 19.2k in set 2 (ACR[7]=1), data sheet Table 4-5. The counter/timer or an external 16x clock could give more but are not used.; connector: two 6-pin FTDI headers, J2 channel A and J11 channel B (GND, CTS, VCC, TXD, RXD, RTS); both right-angle headers at the back edge, wired alike: only GND (pin 1), TXD (pin 4, into the DUART's receiver) and RXD (pin 5, from its transmitter) are connected, so an FTDI cable or breakout can go into either; pins 2 (CTS), 3 (VCC) and 6 (RTS) are not connected (rev C3's J11 put 5 V on pin 3 and DUART OP1 on pin 6 for a serial-mouse adapter; revision 2 has PS/2 port B for a mouse); 5V TTL levels, FT232H inputs are 5V tolerant; console: Channel A carries the power-on self test report and the BIOS banner. After the banner the BIOS releases it: console output (monitor, exceptions, putchar/puts/write to fd 1 and 2) goes to the video console only and console input (getchar/pollchar, read from fd 0) comes from the PS/2 keyboard only. The receive interrupt keeps filling the 512-byte ring, which serial_getc and reads of /dev/ttya drain; the BIOS itself never touches the port again except for the monitor's `srec` command while it runs, and the `flash` command's RAM routine, which reports its progress and result there because the ROM holding the video console code is being rewritten.; devices: `/dev/ttya` (DUART channel A as a byte stream: open(O_RDONLY/O_WRONLY/O_RDWR; O_CREAT, O_TRUNC and O_APPEND are ignored) needs no card. write sends raw bytes (no newline translation, blocks on the transmitter). read blocks for the first byte and then returns what else is already in the receive ring, up to len. lseek is E_INVAL. Unknown /dev/ names are E_NOENT. An operating system personality that wants a serial terminal opens this and uses it as its console; the BIOS's own console stays on video.)

**sd**: mode: Native SD bus (not SPI), 4-bit data, bit-banged through SDIO. All six lines (CLK, CMD, DAT0..3) are open-drain from the 5 V CPLD2 with 10 k pull-ups to 3.3 V; the CPU drives a line low or releases it and reads every line back from SDIO. Commands carry CRC7 (48-bit frames on CMD, responses R1/R2/R3/R6/R7 read back on CMD). Data blocks are 512 bytes sent as 1024 nibbles on DAT3..0 (MSB nibble first), start bit (all four lines low), then 16 CRC16-CCITT bits per line, end bit; the BIOS ignores the CRC on reads and computes the four CRC16s on writes. Initialisation: 74+ clocks, CMD0, CMD8 (SDHC), ACMD41 until ready (HCS set), CMD2 (CID), CMD3 (RCA), CMD7 (select), ACMD6 (4-bit bus), CMD16 512 (SDSC); block I/O with CMD17 / CMD24 (single block), busy on DAT0 after a write. Speed: two clock pulses per byte of data (a nibble per pulse) instead of eight in SPI mode.; connector: microSD push-push socket; power: 3.3V LDO; CLK, CMD, DAT0..3 open-drain from CPLD2 (drive low / release) with 10 k pull-ups to 3.3 V; no level dividers.; filesystem: Drive D:. FAT12/16/32 via FatFs (long file names on, see "filesystem"). A FAT32 volume needs >= 65525 clusters: use cards/images of 64 MB or more for FAT32 (smaller ones are FAT16, also fine). The socket has no card-detect line: the card is treated as fixed media; removing it while powered is unsupported (an open file loses its data and the FAT may be left inconsistent).

**filesystem**: drives: Two FatFs volumes with DOS-style letters: C: is the 768 KB FAT12 volume in the flash (always present, see flash.volume_desc), D: is the SD card. Each has its own current directory and there is a current drive, C: after reset. Both are mounted lazily on first use; a card error drops D: and the next access re-initialises it.; paths: A path is [X:][/]dir/.../name. Without a drive letter it refers to the current drive; without a leading slash it is relative to that drive's current directory. "X:" alone names that drive's current directory. Names are VFAT long file names of up to 63 characters (ASCII; case preserved, matched case-insensitively), 8.3 aliases included; a longer or malformed name is E_NAMETOOLONG. Subdirectories, rename, delete and mkdir work on both volumes. Paths that start with /dev/ are devices (serial.devices), not files.; timestamps: Files carry FAT modification dates from the BIOS clock (see "clock"); readdir reports them as dirent.mtime, seconds since 1970-01-01 00:00 local time, 0 when the volume stored none.; search_path: A monitor command word that is not built in is looked up as NAME, NAME.ELF, then NAME.CMD, in the current directory, then C:/, then D:/ (DOS: current directory first, then the path). A word with a drive or directory in it is tried as given, plus .ELF and .CMD. So `D:` then `bmpview foo.bmp` runs C:/BMPVIEW.ELF on D:'s FOO.BMP.; scripts: A .CMD file is a script: its lines are executed as if typed (comments start with # or ;, `echo` prints). A line that runs a program resumes the script when the program exits, so scripts chain programs. ESC aborts a script between lines. C:/AUTOEXEC.CMD runs at boot unless ESC is pressed during the POST.; clock: The BIOS keeps a wall clock as seconds since 1970-01-01 00:00 (local time, no zone) advanced from the VBLANK interrupt using the exact frame length (200,168 or 239,616 CPU clocks). There is no battery: it reads 0 until set with the monitor's `date` command (or sys_set_time), typically from AUTOEXEC.CMD; files written before that get the fixed date 2026-01-01 00:00.

**audio**: enabled: True; lowpass_r_ohm: 1000; lowpass_c_nf: 33; pwm_periods: 4; pwm_count_slots: 32; pwm_first_slot: 9; lowpass_desc: First-order RC after the audio pin (R 1 k, C 33 nF since board rev C1: 4.8 kHz corner; rev B4 had 10 nF). The emulator models exactly this RC on the pin waveform before it samples the result at 48 kHz, so what it plays and writes to --audio-wav has the shape of what the jack carries; without the filter the 62.8 kHz of the pulses would alias into the audio band.; desc: AUDIO register -> one pulse in each of pwm_periods periods a video line (57 slots each, 62.8 kHz), (value + 1) fast clocks wide, made by CPLD2 with the register as its own counter while CPLD1 holds AUDSTEP high for pwm_count_slots slots (256 fast clocks) -> 1 k / 33 nF RC low-pass -> 10 k : 4.7 k divider -> 10 uF DC-blocking cap -> 3.5mm jack. The level after the filter is (value + 1) / 456 of 5 V, so full scale is 2.8 V peak to peak before the divider and 0.9 V after it, which is what rev C3 gives (5 V through 10 k : 2.2 k). Board revision 2 (2026-11-28); until then the register was an 8-bit rotating pulse-density shifter (spec rev 5), whose noise in the audio band was about 21 dB below full scale whatever the signal. A model of the pulse on this clock and filter gives noise 52 dB below full scale and harmonics 38 dB below it on a full-scale 1 kHz tone, 64 dB below at a tenth of that level. Sampled audio: the program hands the BIOS buffers of unsigned 8-bit samples (128 = silence) (audio_start / audio_next / audio_last, AUDIO_NBUF buffers of up to AUDIO_BUF_MAX bytes, producer/consumer, optionally blocking so the program is paced to the line rate); the BIOS HSYNC interrupt writes one sample per line (15.7 kHz) and does no other per-sample work. There is nothing to encode. A value is repeated by the hardware until the next write. A write to AUDIO while the register counts waits for the count to end (see the AUDIO register): the BIOS's own write comes in the stretch between two counts; a callback of set_audio_cb should make its write first and work out the next sample afterwards. Beeps: write 0x00 and 0xFF alternately at the tone rate. Idle level: 0x80, so starting and stopping playback does not click.

**joystick**: connector: J12, DE-9 male (board rev C3), Atari pinout: 1 up, 2 down, 3 left, 4 right, 5 paddle B pot, 6 fire, 7 +5 V (200 mA polyfuse), 8 GND, 9 paddle A pot. Shell to GND. Atari paddle buttons: paddle A's on pin 4 (right), paddle B's on pin 3 (left).; ip_up: 0; ip_down: 1; ip_left: 2; ip_right: 3; ip_fire: 4; ip_spare: 5; op_discharge: 0; pot_c_nf: 15; pot_full_scale_us: 12000; acr_paddles: 0x33; desc: The five switches go through 1 k series resistors to DUART inputs IP0..IP4, which the board already pulls up with 10 k, so a pressed switch reads 0 (sys_joystick inverts and masks them). Paddles: each 1 M pot (pins 9 and 5) charges, through a 1 k series resistor that limits the current when the pot sits at its end stop, a 15 nF capacitor to ground; a 74HC14 Schmitt inverter watches each capacitor and its output pulls the up (paddle A) or down (paddle B) line low through a Schottky diode once the capacitor passes the threshold, so the two lines double as the paddle end-of-charge signals (a joystick never has pots, so its up/down lines are never pulled by the gates; paddles never have the up/down switches). Both capacitors are shorted by a dual NPN driven from OP0 through 4.7 k; OP0 high (the reset state, OPR bit 0 clear) discharges, low releases. Measuring: the BIOS runs the DUART counter/timer in counter mode from X1/16 (230.4 kHz; started from 0xFFFF it counts down, rolls over and keeps counting, 284 ms a turn) and enables change-of-state interrupts on IP0 and IP1 (ACR = 0x33, IMR.IPC). It is counter mode because the count is read while it runs: Motorola's data sheet says of timer mode that the count value should not be read (3.5.2, 4.2.17), and the first board read every paddle as 0 with ACR = 0x73, timer mode, which is what a count that does not move gives (found 2026-12-09; the data sheet also wants a counter stopped before it is read, for the borrow between the two bytes, which the BIOS covers by reading the high byte twice); every VBLANK interrupt it shorts the capacitors; the lines of the paddles that had charged rise, and when the DUART (which samples its inputs at 38.4 kHz) reports that rise through the change interrupt, the level-3 handler releases the capacitors and notes the counter, so the release happens only after the DUART has registered the step and the following fall is always seen, however fast a paddle at zero charges; when a line falls the handler reads IPCR and the counter and stores the elapsed count. If no line rose during a frame (no paddle charged last frame, or none is plugged in) the next VBLANK handler releases directly. IMR is written only when measuring starts and stops. sys_paddles reports each paddle scaled so that 1023 = pot_full_scale_us (12 ms, 2764 counts), clamped, with a valid bit when the line fell during the frame (a paddle at the end stop or no paddle leaves it clear). Paddle measuring is off until the first sys_paddles call and off again at program exit, which also returns the counter/timer and ACR to the serial defaults. The DUART samples its inputs at 38.4 kHz, so a fall is detected 26..52 us after it happens, which together with the interrupt latency behind the level-4 line handler bounds the resolution at about 8 bits. A joystick held up or down while paddles are being measured keeps that line low, so it reads as no paddle (valid clear, 1023) except in the frame the switch closes. Cost (measured in the emulator): about 430 CPU clocks a frame with no paddle plugged in (0.2 %), about 3,500 with two paddles (1.8 %: the rise and the two falls each cost a level-3 interrupt with its DUART register accesses).

**power**: input: USB-C receptacle, 5V only (5.1k CC pull-downs); its data pair goes to the RP2354B's own USB port, for loading that chip's firmware; rails: 5V, 3.3V (the SD card, the RP2354B and its buffers; the RP2354B makes its own 1.1 V)

**reset**: supervisor: open-drain voltage supervisor + pushbutton -> SYSRESET; diodes to 68000 RESET and HALT; SYSRESET also resets both CPLDs. The RESET instruction does not reset the glue (so the ROM overlay is not re-armed by software).

## The link to the RP2354B: keyboard and mouse

The keyboard and the mouse are USB devices on an RP2354B, which sends what they do to the 68000 as messages of the board's own, a byte at a time through CPLD2's serial receiver (LINKDATA, INTSTAT.LINKRDY, the level-2 interrupt). The 68000 sends it one-byte commands by writing LINKDATA, which the RP2354B hears on the bus. The RP2354B also hears writes to GPIO (the video mode), AUDCTL and AUDIO, for the picture and sound it sends over HDMI; those need nothing from the BIOS.

**The wires.** Two wires from the RP2354B to CPLD2, clock and data, each pulled up to 3.3 V. A frame is the eleven bits a PS/2 device sends: start (0), eight data bits low bit first, odd parity, stop (1). The RP2354B makes the clock; it changes data while the clock is high and CPLD2 takes each bit at the clock's falling edge. CPLD2 pulls the clock low from the stop bit until LINKDATA is read (flow control), and the RP2354B starts no frame while the clock is low. A frame that stops for three line times is dropped by CPLD2. (the RP2354B clocks at 20000 Hz, so a byte takes 0.55 ms)

**Messages.** The first byte of a message has bit 7 set and says what the message is; the bytes after it have bit 7 clear. A byte with bit 7 set always starts a new message, so a lost or damaged byte costs one message and the two ends cannot stay out of step. A byte with wrong parity or a framing error is dropped and the message it belonged to with it. A first byte the BIOS does not know is skipped with the bytes after it.

| To the BIOS | Bytes | Layout | Meaning |
|---|---|---|---|
| KEY | 2 | `1000 00DU, 0uuu uuuu` | A key went down (D = 1) or came up (D = 0). U and u are the key's number in the USB keyboard usage table (U is its bit 7): 0x04 is A, 0x28 Enter, 0xE0 to 0xE7 the Ctrl, Shift, Alt and GUI keys of the left and right side, which are keys like any other. The RP2354B sends each change once: a held key is not sent again, and the BIOS makes the repeats. |
| MOUSE | 4 | `11YX 0MRL, 0xxx xxxx, 0yyy yyyy, 0xyw wwww` | The mouse moved, a button changed or the wheel turned. Movement is two nine-bit two's complement counts: X is bit 4 of the first byte (bit 8, the sign), bit 6 of the fourth (bit 7) and the second byte (bits 6..0), right positive; Y is bit 5 of the first, bit 5 of the fourth and the third byte, down the screen positive. M, R and L are the middle, right and left buttons as they now are (1 = down), in the places of MOUSE_MIDDLE, MOUSE_RIGHT and MOUSE_LEFT. w is the wheel, five bits two's complement, notches toward the user positive. The RP2354B adds up what the mouse reports and sends at most MOUSE_RATE messages a second, none while nothing changes; a movement too large for one message goes in the next. |
| STATUS | 3 | `1010 0000, 0000 rwmk, 0vvv vvvv` | What is plugged in: k = a keyboard, m = a mouse, w = that mouse has a wheel. r = the RP2354B has started since it last sent a STATUS (it lost what it knew: the BIOS writes GPIO again, for the video mode, and sends the keyboard's lights again). v is the version of the RP2354B's firmware, 1 to 127. Sent when it starts, when a device is plugged in or pulled out, and when the BIOS asks. |

| From the BIOS (a write to LINKDATA) | Byte | Meaning |
|---|---|---|
| LEDS | `0001 0scn` | Set the keyboard's lights: n Num Lock, c Caps Lock, s Scroll Lock (1 = lit). The RP2354B keeps them and sets them on a keyboard plugged in later. |
| STATUS | `0010 0000` | Send a STATUS message now, and after it a KEY message for each key that is down. The BIOS sends this when it starts, so a key held through the reset button reaches it. |

`generated/link.h` has these as constants for the BIOS, the emulator and the RP2354B's firmware:

| Name | Value |
|---|---|
| LINK_FIRST | 0x80 |
| LINK_KEY | 0x80 |
| LINK_KEY_MASK | 0xFC |
| LINK_KEY_DOWN | 0x02 |
| LINK_KEY_USAGE7 | 0x01 |
| LINK_KEY_BYTES | 2 |
| LINK_MOUSE | 0xC0 |
| LINK_MOUSE_MASK | 0xC8 |
| LINK_MOUSE_Y8 | 0x20 |
| LINK_MOUSE_X8 | 0x10 |
| LINK_MOUSE_BUTTONS | 0x07 |
| LINK_MOUSE_X7 | 0x40 |
| LINK_MOUSE_Y7 | 0x20 |
| LINK_MOUSE_WHEEL | 0x1F |
| LINK_MOUSE_BYTES | 4 |
| LINK_STATUS | 0xA0 |
| LINK_STATUS_KBD | 0x01 |
| LINK_STATUS_MOUSE | 0x02 |
| LINK_STATUS_WHEEL | 0x04 |
| LINK_STATUS_RESTART | 0x08 |
| LINK_STATUS_BYTES | 3 |
| LINK_CMD_LEDS | 0x10 |
| LINK_LED_NUM | 0x01 |
| LINK_LED_CAPS | 0x02 |
| LINK_LED_SCROLL | 0x04 |
| LINK_CMD_STATUS | 0x20 |

## The RP2354B's pins

The RP2354B's 48 pins for use, and what each is on this board. It is an RP2350B with 2 MB of flash in its package (QFN-80), in the A4 stepping. Every pin that listens to the board's 5 V logic does so through a 74LVC541 buffer on 3.3 V (25 inputs, four buffers); the two wires of the link and everything else are at 3.3 V already. The numbers are chosen for the chip's PIO blocks, each of which sees 32 pins in a row, GPIO 0 to 31 or GPIO 16 to 47 (the PIO GPIOBASE register, RP2350 data sheet): the pixel byte is GPIO 0 to 7 with the three timing signals at 20 to 22, which both windows include; the thirteen bus signals are GPIO 32 to 44 in a row, so that one PIO instruction takes them together, with the clock and the reset line in the same window; the two USB host ports are below 32, where the PIO USB library that was tried on the bench puts them. HSTX, the serializer for HDMI, is GPIO 12 to 19 in the chip, with the pairs in the order of the HDMI socket's pins (2026-12-09; the bench test's order crossed them on the board). CPUCLK is on GPIO 20 because that pin can also be a clock input of the chip (CLOCK GPIN0), which lets its firmware measure the board's clock against its own crystal.

| GPIO | Signal | Direction | What it is |
|---|---|---|---|
| 0 to 7 | PIX0, PIX1, PIX2, PIX3, PIX4, PIX5, PIX6, PIX7 | in, buffered | the pixel byte CPLD2 is showing: bits 3..0 are the nets LUMA0..LUMA3 and bits 7..4 are PIX4..PIX7. Taken once a CPU clock; in the 640-wide mode the low four bits are the pixel |
| 8 to 9 | USB_A_DP, USB_A_DM | both | USB host port A (socket J16), D+ then D-, made with PIO |
| 10 to 11 | USB_B_DP, USB_B_DM | both | USB host port B (socket J17) |
| 12 to 19 | HDMI_CKN, HDMI_CKP, HDMI_D0N, HDMI_D0P, HDMI_D1N, HDMI_D1P, HDMI_D2N, HDMI_D2P | out | the HDMI socket's four pairs from HSTX, each wire through 270 ohms: the clock, data 0 (blue and the syncs), data 1 (green), data 2 (red), the N wire of each pair on the lower pin. This is the order of the socket's pins, so the eight wires reach it on the board without crossing; HSTX lets each of its eight pins carry any wire, inverted or not (HSTX_CTRL BIT0 to BIT7) |
| 20 | CPUCLK | in, buffered | the 68000's clock, 14.318 MHz: the pixel byte and the bus are sampled by it |
| 21 to 22 | HSYNC, VSYNC | in, buffered | CPLD1's horizontal and vertical sync, which place the captured bytes in the frame |
| 23 | RESET | in, buffered | the board's SYSRESET (low = reset): a reset clears GPIO, the video mode, with no write to hear, and the 68000 starts again |
| 24 to 25 | LINK_CLK, LINK_DAT | both, out | the link to CPLD2's receiver (see link): the clock, which the RP2354B drives low and releases and CPLD2 holds low while a byte waits, and the data. 4.7 k to 3.3 V on each |
| 26 to 27 | USB_A_EN, USB_A_FLT | out, in | port A's 5 V switch: high turns the socket's power on (it is off while the chip is in reset, by the pin's pull-down), and the switch pulls FLT low while the socket draws more than it allows |
| 28 to 29 | UART_TX, UART_RX | out, in | the firmware's own serial port for its development (UART0), on the debug header J18 with SWD; nothing on the board uses it |
| 30 to 31 | USB_B_EN, USB_B_FLT | out, in | port B's 5 V switch, as port A's |
| 32 to 39 | MD0, MD1, MD2, MD3, MD4, MD5, MD6, MD7 | in, buffered | the low byte of the data bus on the SRAM side of the transceivers, where CPLD2's registers are written: the AUDIO sample, GPIO's mode bits, AUDCTL, and the byte written to LINKDATA |
| 40 to 42 | A1, A2, A3 | in, buffered | which of CPLD2's eight registers |
| 43 to 44 | IOCS, RW | in, buffered | CPLD1's select of the I/O block (low) and the 68000's R/W (low = write): a write to CPLD2 is both low |
| 45 | LED | out | a light for the firmware's own use (D9): high lights it |
| 46 to 47 | SPARE46, SPARE47 | none | not connected |

USB_DP and USB_DM, the chip's own USB port, go to the USB-C socket's data pair through 27 ohms each: with nothing in its flash, or with BOOTSEL (SW3) held while power comes on, the chip is a USB drive there that takes a firmware file. QSPI_SS is the BOOTSEL pin, through 1 k to the button; the other QSPI pins serve the flash inside the package and are not connected. RUN, the chip's reset, is on the debug header and has no button: the 68000's reset button does not restart the RP2354B, which keeps its USB devices through it. A 12 MHz crystal (Abracon ABM8-272-T3, 15 pF each side, 1 k in series with XOUT) and the core regulator's parts (3.3 uH, 4.7 uF in and out, 33 ohms and 4.7 uF to its analog supply) are Raspberry Pi's, from "Hardware design with RP2350".

`generated/rp_pins.h` has the numbers as constants for the RP2354B's firmware; `kicad/board.py` draws the schematic from the same table.

## System calls

TRAP #15 with the call number in D0.W. Integer args in D1..D3, pointer args in A0..A1 in the order listed. Result in D0.L. All other registers preserved.

| # | Name | Prototype | Description |
|---|---|---|---|
| 0 | exit | `void sys_exit(int code)` | Terminate the program and return to the monitor. |
| 1 | putchar | `int sys_putchar(int c)` | Write a character to the video console. |
| 2 | getchar | `int sys_getchar(void)` | Blocking read of one character from the keyboard. |
| 3 | pollchar | `int sys_pollchar(void)` | Non-blocking keyboard read; -1 if no character is available. |
| 4 | puts | `int sys_puts(const char * s)` | Write a NUL-terminated string to the video console (no newline added). |
| 5 | serial_putc | `int sys_serial_putc(int c)` | Write a byte to serial port A (free for programs after the POST; see also /dev/ttya). |
| 6 | serial_getc | `int sys_serial_getc(void)` | Non-blocking read from serial port A's receive ring; -1 if none. |
| 7 | ticks | `uint32_t sys_ticks(void)` | Frames since boot (VBLANK counter, ~60 Hz). |
| 8 | wait_vblank | `void sys_wait_vblank(void)` | Block until the next vertical blanking interval. |
| 9 | video_info | `int sys_video_info(struct video_info * info)` | Fill in framebuffer geometry, page addresses and current page, for the video mode in use: width 320, bpp 8 (a byte a pixel: hue, saturation, luminance) or, in the 640-wide mode, width 640, bpp 4 (a byte is two pixels of luminance, the high nibble on the left). bytes_per_line is 320 and height 240 in both. A program that writes the frame buffer either sets the mode it needs with sys_video_mode or reads this and works in what it finds; the mode can only change under a running program if the program changes it. |
| 10 | video_set_page | `int sys_video_set_page(int page)` | Select displayed framebuffer page (0 or 1); takes effect at next frame. |
| 11 | open | `int sys_open(int flags, const char * path)` | Open a file (path syntax and names: "filesystem"; O_* flags from the ABI; O_CREAT/O_TRUNC/O_APPEND values differ from newlib's, the SDK shim translates). Returns fd >= 3 or a negative error; fds 0..2 are the console. Paths starting with /dev/ open a device instead (serial.devices); /dev/ttya needs no card. |
| 12 | close | `int sys_close(int fd)` | Close a file. |
| 13 | read | `int sys_read(int fd, unsigned len, void * buf)` | Read up to len bytes. Returns count or negative error. fd 0 is the keyboard (blocks for the first byte, then returns what is queued); /dev/ttya behaves the same on the serial ring. The destination must be in user RAM, or inside a BIOS audio buffer the program currently holds (audio_start/audio_next) so a file can stream straight into it. |
| 14 | write | `int sys_write(int fd, unsigned len, const void * buf)` | Write len bytes. Returns count or negative error. fd 1 and 2 are the video console; a /dev/ttya descriptor sends raw bytes to serial port A. |
| 15 | lseek | `int sys_lseek(int fd, int offset, int whence)` | Reposition; returns new offset or negative error. |
| 16 | opendir | `int sys_opendir(const char * path)` | Open a directory ("" or "." is the current directory); returns handle or negative error. |
| 17 | readdir | `int sys_readdir(int handle, struct dirent * ent)` | Next entry; 1 if filled, 0 at end, negative error. dirent.name is the long name (the 8.3 name if there is no long one), mtime the modification time (seconds since 1970, 0 if none). |
| 18 | closedir | `int sys_closedir(int handle)` | Close a directory handle. |
| 19 | sd_read_block | `int sys_sd_read_block(uint32_t lba, void * buf)` | Raw 512-byte block read. |
| 20 | sd_write_block | `int sys_sd_write_block(uint32_t lba, const void * buf)` | Raw 512-byte block write. |
| 21 | set_irq_handler | `void * sys_set_irq_handler(int level, void * handler)` | Install a user interrupt handler for level 1..4 (called from the BIOS ISR in supervisor mode at that interrupt's own priority, so higher levels can still interrupt it); returns the previous one. NULL restores default. |
| 22 | mem_info | `int sys_mem_info(struct mem_info * info)` | Report the user RAM region available to the program. |
| 23 | con_set_cursor | `int sys_con_set_cursor(int x, int y)` | Move the console text cursor. |
| 24 | con_clear | `int sys_con_clear(void)` | Clear the console. |
| 25 | con_info | `int sys_con_info(struct con_info * info)` | Console columns, rows, cursor position. |
| 26 | exec | `int sys_exec(const char * path, const char * args)` | Load and run another ELF executable (path syntax as for open; no search path) with argument string `args` (passed as given: no wildcard expansion; words split on blanks, double quotes group). Returns a negative error only if the file cannot be opened or does not fit user RAM, before any user memory is overwritten; otherwise the new program replaces the caller and its exit returns to the monitor. |
| 27 | key_event | `int sys_key_event(void)` | Next raw keyboard event: bit 8 = release, bits 7..0 = the key's code, bit 9 set for the keys of the second group (the arrows and the block above them, the right Ctrl and Alt, the keypad's Enter and /); -1 if none. The codes are those of PS/2 scan code set 2 (0x1C is A, 0x5A Enter, 0x275 the up arrow), which is what the machine's first keyboards sent; the BIOS now makes them from the USB keyboard's key numbers, so programs written for them need no change. A key held down comes again as presses, after half a second and then twenty times a second unless key_repeat has set it otherwise, with one release at the end. |
| 28 | sleep_ms | `void sys_sleep_ms(uint32_t ms)` | Delay for approximately ms milliseconds. |
| 29 | set_audio_cb | `int sys_set_audio_cb(void * cb)` | Install a function called from the HSYNC interrupt once per video line (15.7 kHz) in supervisor mode; it takes over the AUDIO register (the buffer stream of audio_start/next/last is not serviced while a callback is installed, and audio_start fails while one is) and should write one sample per call. A write to AUDIO waits (up to 128 CPU clocks) if it arrives while the hardware counts out a pulse; the callback is entered in the stretch between two counts, so it should write the sample it worked out on the previous line as its first act and then work out the next. NULL disables. |
| 30 | audio_start | `uint8_t * sys_audio_start(unsigned bufsize)` | Begin streaming samples to the AUDIO register, one byte per video line (15.7 kHz). The BIOS owns AUDIO_NBUF buffers of AUDIO_BUF_MAX bytes; bufsize (1..AUDIO_BUF_MAX) is how many bytes of each the program will fill and the hardware will play. Resets the stream (anything queued is dropped, the output goes to the idle level) and returns the first buffer to fill. Non-blocking. Returns NULL if bufsize is out of range or an audio callback is installed. The bytes are unsigned 8-bit samples, 128 = silence, written to AUDIO as they are (board revision 2; they were pulse-density patterns before). Playback starts at the first audio_next. The buffer is BIOS RAM below user RAM; sys_read may still write into it while the stream is open. |
| 31 | audio_next | `uint8_t * sys_audio_next(const uint8_t * filled, int block)` | Hand the BIOS a buffer the program has filled (one obtained from audio_start or a previous audio_next) and get the next buffer to fill. Buffers play in the order handed in; the HSYNC interrupt is enabled while any are queued. If no buffer is free: block != 0 waits (interrupts enabled) until the one being played finishes, which paces the program to the audio rate; block == 0 returns NULL at once and the program retries later (the handed buffer is still accepted). filled == NULL hands nothing in and only tries to obtain a free buffer. Returns NULL also when the stream is not started, or when filled is not one of the BIOS buffers. |
| 32 | audio_last | `int sys_audio_last(const uint8_t * filled, int block)` | Hand in the final buffer (filled may be NULL for none) and end the stream. block != 0 waits until everything queued has played; block == 0 returns at once and the queued buffers finish playing on their own. When the last byte has played the handler writes the idle level 0x80 and disables the HSYNC interrupt, so idle audio costs no CPU. Returns 0, or E_INVAL if the stream was not started. Exiting the program stops the stream at once instead: queued buffers are dropped, the idle level is written and the interrupt is disabled. |
| 33 | unlink | `int sys_unlink(const char * path)` | Delete a file or an empty directory. E_NOENT if missing, E_EXIST if the directory is not empty, E_ACCES if the entry is read-only. |
| 34 | rename | `int sys_rename(const char * oldpath, const char * newpath)` | Rename or move a file or directory within one volume: `newpath` is resolved against the current directory of the volume `oldpath` is on (a drive letter in `newpath` is ignored), so give a directory in `newpath` to move the entry and a bare name to rename it in place when that volume's current directory is the one it lives in. E_EXIST if `newpath` exists. |
| 35 | mkdir | `int sys_mkdir(const char * path)` | Create a directory. E_EXIST if the name is taken. |
| 36 | chdir | `int sys_chdir(const char * path)` | Change the current directory of a volume, or with a bare "X:" the current drive (DOS semantics: `chdir("D:/GAMES")` sets D:'s directory without switching to it). The setting is global and survives program exit. |
| 37 | getcwd | `int sys_getcwd(unsigned len, char * buf)` | Current drive and directory as "X:/dir/sub" into buf (len bytes, NUL included). Returns the length, E_INVAL if len is 0 or it does not fit, E_NODEV if the current volume is not mounted. |
| 38 | time | `uint32_t sys_time(void)` | BIOS clock: seconds since 1970-01-01 00:00 local time; 0 if it has not been set since power-on ("filesystem" clock). |
| 39 | set_time | `int sys_set_time(uint32_t secs)` | Set the BIOS clock (seconds since 1970-01-01 00:00 local time). Used by the monitor's `date` command; a program may set it too. |
| 40 | joystick | `int sys_joystick(void)` | Joystick switches as a bit mask (JOY_UP, JOY_DOWN, JOY_LEFT, JOY_RIGHT, JOY_FIRE; 1 = pressed), read directly from the DUART input port. With paddles plugged in, left and right are the paddle buttons and up/down are the pot lines (meaningless). |
| 41 | paddles | `int sys_paddles(struct paddles * p)` | Paddle positions: a and b are 0..PADDLE_FULL (1023 = the nominal 12 ms full scale), valid has PADDLE_A_VALID/PADDLE_B_VALID for the lines that fell during the measured frame (clear: no paddle, or at the end stop; the value is then 1023), frame is the ticks value of the measurement. The first call switches measuring on (that call returns valid 0; data follows a frame later); p == NULL switches it off and leaves the capacitors discharged so up/down read as a joystick again. Off at program exit. |
| 42 | video_safe | `int sys_video_safe(struct video_safe * safe)` | The part of the page the display shows (video.safe_area, as last set): x and y of its top left corner, width and height, in units of the 320 x 240 page (1/320 of the picture's width, 1/240 of its height) whatever the video mode. In the 320-wide mode those are pixels; the SDK's video_safe_pixels() gives pixels of the mode in use. Read it when the program starts; it changes only when someone changes the margins. |
| 43 | set_video_safe | `int sys_set_video_safe(const struct video_safe * safe)` | Set the part of the page the display shows, in the units of video_safe. The console is laid out again inside it (whole cells, centred), the page is repainted from the console's copy of its text, and lines that no longer fit are cut off at the right and dropped from the top. E_INVAL, with nothing changed, if the rectangle leaves the page or is smaller than video.safe_area's min_width by min_height. This is what the monitor's `margin` command calls; the setting lasts until reset. |
| 44 | con_layout | `int sys_con_layout(struct con_layout * layout)` | Where the console's cells are on the page: x and y of the top left pixel of cell (0, 0), and the width and height of a cell, in pixels of the video mode in use (6 x 10 in the 320-wide mode). With sys_con_info's columns and rows this is all a program needs to draw text of its own in the console's place, as the editor does. x is even. |
| 45 | video_mode | `int sys_video_mode(int mode)` | Set the video mode and return the one that was on; a negative mode changes nothing and only asks. A mode is VIDEO_MODE_HIRES (640 pixels a line, four bits each, luminance only) and VIDEO_MODE_MONO (no colour burst and no chroma) added together: VIDEO_MODE_320 is 0, the colour mode the machine starts in, and VIDEO_MODE_640 is both, because 640-wide detail on a colour set turns to false colour. HIRES without MONO is allowed. The BIOS keeps the mode (GPIO is write-only and shared, so a program must not write GPIO.HIRES or GPIO.MONO itself). The console lays itself out for the new mode and repaints its text: 53 x 24 cells of 6 x 10 at 320, 80 x 24 cells of 8 x 10 at 640 (fewer with a margin set). The contents of the pages are not converted: the same bytes mean a different picture, so a program that draws clears or redraws after a change. When a program ends, the mode goes back to the one the monitor's `mode` command last set. E_INVAL for a mode with other bits. |
| 46 | audio_rec | `int sys_audio_rec(int on)` | Turn the AUDIO register to recording (on = 1) or back to playing (on = 0) and return what it was (0 or 1); a negative argument only asks. While it records, the audio output is silent and the register advances once a video line by the count of one conversion of the audio input (see the AUDIO register and audio_in). This call alone leaves the samples to the program, which takes them from a callback installed with set_audio_cb once recording is on: read IO_AUDIO, subtract the last reading modulo 256, and look the difference up in audio_in_sample[] (generated/audio_in.h). Most programs want audio_rec_start instead, which does that in the BIOS. Turning recording off (on = 0) also ends a recording begun with audio_rec_start. Returns E_INVAL, and changes nothing, if a stream of audio_start is open. The BIOS turns recording off when the program ends. |
| 47 | audio_rec_start | `int sys_audio_rec_start(uint8_t * buf, uint32_t size, int loop)` | Record from the audio input into the program's buffer: recording is turned on (as audio_rec(1)) and from then on the line interrupt stores one sample a video line (15.7 kHz), an unsigned byte with 128 for silence and line level for full scale, which is what the audio stream plays. The BIOS reads the AUDIO register after the line's conversion, takes the difference from its last reading and looks it up in audio_in_sample[]. loop = 0: the recording stops by itself when size bytes are stored. loop != 0: the buffer is a ring; after the last byte the next goes to the first, for as long as the recording runs, and the program must take the samples out before they are overwritten (audio_rec_count says how many have been stored in all, so the newest is at (count - 1) modulo size). The call returns when the first sample is due, one or two lines later; the reading before it, which has no reading before it to subtract, is thrown away. The handler takes about a third of the CPU while it records (irq_hsync.S has the count) and the audio output is silent. End it with audio_rec(0); the BIOS ends it when the program ends. Returns 0; E_INVAL if size is 0, a stream of audio_start is open or an audio callback is installed; E_FAULT if the buffer is not in the program's memory. A callback installed while it runs takes the line interrupt over and the recording stands still. |
| 48 | audio_rec_count | `uint32_t sys_audio_rec_count(void)` | The number of samples audio_rec_start's recording has stored since it began (it goes on counting past size when the buffer is a ring); 0 when there has been none. The count stays readable after the recording ends, until the next one begins. |
| 49 | video_page_mode | `int sys_video_page_mode(int page)` | The video mode (VIDEO_MODE_* as in sys_video_mode) that the picture on a page was made for, so that a program which reads a page another program left knows whether its bytes are 320 pixels of hue, saturation and luminance or 640 of luminance. Page 0 is the console's, so its answer is the mode in use. For page 1 the BIOS remembers the mode in use at the last moment a program had page 1 on show: it is noted when sys_video_set_page(1) is called and when sys_video_mode is called while page 1 is on show. The BIOS's own return to the monitor's mode and to page 0, when a program ends or faults, does not change the note, and neither do the monitor's `mode` and `page` commands; it is VIDEO_MODE_320 from start-up until a program shows page 1. A program that draws on page 1 and never shows it leaves no note. E_INVAL for a page other than 0 or 1; E_NOSYS from a BIOS older than this call, which a caller takes as VIDEO_MODE_320. |
| 50 | mouse | `int sys_mouse(struct mouse * m)` | What the mouse has done since the program last asked, as one sum. The BIOS queues each report of the mouse that reaches it (MOUSE_QUEUE of them; the RP2354B, which the mouse is plugged into, sends at most MOUSE_RATE a second, one a frame, and none for a mouse at rest); this call takes every report that is waiting and adds them up: dx and dy are counts moved, right and down positive (about MOUSE_COUNTS_PER_MM counts to a millimeter of travel on the desk for a mouse of 100 counts to the inch, the old standard; many mice count several times finer); wheel is notches turned, toward the user positive; buttons is MOUSE_LEFT, MOUSE_RIGHT and MOUSE_MIDDLE as they are now (1 = held down); pressed and released are the buttons that went down and that came up among the reports taken, so a click that began and ended between two calls shows in both; tick is the sys_ticks value at which the newest report taken arrived, or the present one if there was none; flags has MOUSE_WHEEL if the mouse has a wheel and MOUSE_OVERRUN if the queue was full at some point (see mouse_next). Returns the number of reports added up, 0 if the mouse has not moved; E_NODEV, with the structure zeroed, if there is no mouse (none is plugged in, or the RP2354B has not yet found it: a mouse plugged in later is found by itself, so a program may go on asking); E_FAULT for a pointer outside the program's memory. The BIOS holds no pointer position: a program adds the counts to a position of its own, scaled to the video mode. The queue is emptied when a program starts, so nothing from before it ran is seen. A program that wants the path the mouse took, and where on it each button changed, takes the reports one at a time with mouse_next. |
| 51 | mouse_next | `int sys_mouse_next(struct mouse * m)` | The oldest report still in the mouse's queue, by itself, in the same structure as sys_mouse: dx, dy and wheel of that report, buttons as they were after it, pressed and released the buttons it changed, tick the sys_ticks value when it arrived. Returns 1 with the report, 0 if none is waiting (the structure then holds zeros and the present buttons), E_NODEV and E_FAULT as sys_mouse. Call it until it returns 0 and act on each report in turn: a drawing program gets a line through every point the mouse reported, with each press and release at its own place, even when one pass of its loop took several frames. The queue holds MOUSE_QUEUE reports, about a second of steady movement. When it is full the BIOS adds each new report into the newest entry and marks that entry MOUSE_OVERRUN in flags: the total movement and the button changes are still right and only the detail of the path within that entry is lost. sys_mouse and sys_mouse_next take from the same queue and may be mixed. |
| 52 | key_repeat | `int sys_key_repeat(int delay, int every)` | Set how a held key repeats, and read how it did. delay is the number of frames (sixtieths of a second) a key is held before it first repeats, 1 to KEY_REPEAT_MAX, or 0 for no repeat at all; every is the number of frames from one repeat to the next, 1 to KEY_REPEAT_MAX. A negative value leaves that one as it is, so sys_key_repeat(-1, -1) only reads. Returns the setting from before the call as delay * 256 + every, or E_INVAL, with nothing changed, if either value is above KEY_REPEAT_MAX or every is 0. The setting is the BIOS's and is for the whole machine: it stays when the program ends, for the monitor and every program after, until the reset button or the power switch puts back KEY_REPEAT_DELAY and KEY_REPEAT_EVERY (half a second, then twenty a second). A key that is repeating when the call is made takes the new interval after its next repeat. A program that changes the setting for its own use (a game that wants no repeat) puts the old one back before it ends; the `keyrate` program is the way to change it from the keyboard or from AUTOEXEC.CMD. |

### ABI constants

| Name | Value |
|---|---|
| O_RDONLY | 0 |
| O_WRONLY | 1 |
| O_RDWR | 2 |
| O_CREAT | 256 |
| O_TRUNC | 512 |
| O_APPEND | 1024 |
| SEEK_SET | 0 |
| SEEK_CUR | 1 |
| SEEK_END | 2 |
| ATTR_DIR | 1 |
| ATTR_READONLY | 2 |
| ATTR_HIDDEN | 4 |
| VIDEO_STD_NTSC | 0 |
| VIDEO_MODE_HIRES | 1 |
| VIDEO_MODE_MONO | 2 |
| VIDEO_MODE_320 | 0 |
| VIDEO_MODE_640 | 3 |
| E_NOENT | -2 |
| E_ACCES | -13 |
| E_FAULT | -14 |
| E_IO | -5 |
| E_NOEXEC | -8 |
| E_BADF | -9 |
| E_NOMEM | -12 |
| E_EXIST | -17 |
| E_NOTDIR | -20 |
| E_NODEV | -19 |
| E_ISDIR | -21 |
| E_INVAL | -22 |
| E_NFILE | -23 |
| E_NOSPC | -28 |
| E_ROFS | -30 |
| E_NAMETOOLONG | -36 |
| E_NOSYS | -38 |
| KEY_RELEASE | 256 |
| KEY_EXTENDED | 512 |
| KEY_REPEAT_DELAY | 30 |
| KEY_REPEAT_EVERY | 3 |
| KEY_REPEAT_MAX | 255 |
| AUDIO_BUF_MAX | 512 |
| AUDIO_NBUF | 3 |
| JOY_UP | 1 |
| JOY_DOWN | 2 |
| JOY_LEFT | 4 |
| JOY_RIGHT | 8 |
| JOY_FIRE | 16 |
| PADDLE_FULL | 1023 |
| PADDLE_A_VALID | 1 |
| PADDLE_B_VALID | 2 |
| MOUSE_LEFT | 1 |
| MOUSE_RIGHT | 2 |
| MOUSE_MIDDLE | 4 |
| MOUSE_WHEEL | 1 |
| MOUSE_OVERRUN | 2 |
| MOUSE_QUEUE | 64 |
| MOUSE_RATE | 60 |
| MOUSE_COUNTS_PER_MM | 4 |

### ABI structures

`struct video_info { uint32_t width; uint32_t height; uint32_t bpp; uint32_t bytes_per_line; uint32_t page_addr[2]; uint32_t current_page; uint32_t standard; }`

`struct mem_info { uint32_t user_start; uint32_t user_end; uint32_t user_end_without_fb1; }`

`struct video_safe { uint32_t x; uint32_t y; uint32_t width; uint32_t height; }`

`struct con_layout { uint32_t x; uint32_t y; uint32_t cell_width; uint32_t cell_height; }`

`struct con_info { uint32_t cols; uint32_t rows; uint32_t cursor_x; uint32_t cursor_y; }`

`struct dirent { char name[64]; uint32_t size; uint32_t attr; uint32_t mtime; }`

`struct paddles { uint32_t a; uint32_t b; uint32_t valid; uint32_t frame; }`

`struct mouse { int32_t dx; int32_t dy; int32_t wheel; uint32_t buttons; uint32_t pressed; uint32_t released; uint32_t tick; uint32_t flags; }`

## Glue logic

**CPLD1** (ATF1508AS-7JX84): MMU: CPU clock divider, address decode, ROM overlay, flash read/write strobes, DTACK/BERR/VPA, SRAM address mux and strobes, video address counter, H/V timing and from it the audio count and colour burst windows for CPLD2, the hold on writes to AUDIO while it counts, soft switches, DUART chip select (spaced 140 ns apart; DTACK released during DUART cycles)

* inputs: FCLK, SYSRESET, A1..A23, AS, UDS, LDS, RW
* outputs: CPUCLK, MA0..MA16, DTACK, BERR, VPA, RAMOE, WEU, WEL, ROMOE, ROMWE, IOCS, BUFEN, LATCH, DE, HSYNC, VSYNC, DUARTCS, AUDSTEP, BURST

**CPLD2** (ATF1508AS-7JX84): I/O and shifter: video word latch and the video outputs (luminance, chroma and composite sync from a hue/saturation/luminance pixel; the 640-wide mode), interrupt controller (incl. DUART IRQ), the serial receiver for the RP2354B's messages (LINKDATA), the whole pixel byte on pins for the RP2354B to capture, 4-bit SD card lines (open drain, read back), GPIO bits, the audio pulse (the AUDIO register is its own counter), registers, upper SRAM address bits MA17..MA18 (CPU A18..A19 in the CPU half of each slot, the framebuffer page bits during the video fetch)

* inputs: FCLK, SYSRESET, A1..A3, A18, A19, IOCS, RW, LATCH, DE, HSYNC, VSYNC, AUDSTEP, BURST, NMIBTN, DUART_IRQ, AIN_CMP, LINK_DAT
* bidir: D0..D15 (SRAM-side bus), AIN_RAMP (open drain), LINK_CLK (open drain: CPLD2 only pulls it low), SD_CLK, SD_CMD, SD_DAT0..SD_DAT3
* outputs: IPL0, IPL1, IPL2, LUMA0..LUMA3, PIX4..PIX7 (bits 7..4 of the pixel register, beside LUMA0..3, which are bits 3..0: the byte the RP2354B captures; in the 640-wide mode the nibble that comes next), CHROMA0..CHROMA2, CSYNC, AUDIO, LED0, LED1, MA17, MA18

2x 74AHCT245 between the CPU data bus (CPU, flash, DUART on D0..D7) and the SRAM-side data bus (SRAMs, CPLD2). Enabled only during the CPU half of each slot for RAM and IO cycles; direction from R/W.

DTACK is an open-drain bus with a 4.7k pull-up: CPLD1 drives it low (and high again) for RAM, ROM, IO and SWITCHES cycles and releases it (high-Z) whenever AS is low in the DUART region; the DUART's open-drain DTACK answers those cycles. The DUART IRQ (open drain, pull-up) is an input of CPLD2; its IACK pin is tied high.
