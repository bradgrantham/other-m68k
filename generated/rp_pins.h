/* Generated from spec/board.json by tools/gen.py -- DO NOT EDIT; edit the spec and run `make gen`. */
/* The RP2354B's pins on the board: spec/board.json, rp.
 *
 * The RP2354B's 48 pins for use, and what each is on this board. It is an RP2350B with 2 MB of
 * flash in its package (QFN-80), in the A4 stepping. Every pin that listens to the board's 5 V
 * logic does so through a 74LVC541 buffer on 3.3 V (25 inputs, four buffers); the two wires of
 * the link and everything else are at 3.3 V already. The numbers are chosen for the chip's PIO
 * blocks, each of which sees 32 pins in a row, GPIO 0 to 31 or GPIO 16 to 47 (the PIO GPIOBASE
 * register, RP2350 data sheet): the pixel byte is GPIO 0 to 7 with the three timing signals at
 * 20 to 22, which both windows include; the thirteen bus signals are GPIO 32 to 44 in a row, so
 * that one PIO instruction takes them together, with the clock and the reset line in the same
 * window; the two USB host ports are below 32, where the PIO USB library that was tried on the
 * bench puts them. HSTX, the serializer for HDMI, is GPIO 12 to 19 in the chip, with the pairs
 * in the order of the HDMI socket's pins (2026-12-09; the bench test's order crossed them on
 * the board). CPUCLK is on GPIO 20 because that pin can also be a clock input of the chip
 * (CLOCK GPIN0), which lets its firmware measure the board's clock against its own crystal.
 */
#ifndef GENERATED_RP_PINS_H
#define GENERATED_RP_PINS_H

/* the pixel byte CPLD2 is showing: bits 3..0 are the nets LUMA0..LUMA3 and bits 7..4 are
   PIX4..PIX7. Taken once a CPU clock; in the 640-wide mode the low four bits are the pixel (in,
   buffered) */
#define RP_PIN_PIX0       0
#define RP_PIN_PIX1       1
#define RP_PIN_PIX2       2
#define RP_PIN_PIX3       3
#define RP_PIN_PIX4       4
#define RP_PIN_PIX5       5
#define RP_PIN_PIX6       6
#define RP_PIN_PIX7       7
/* USB host port A (socket J16), D+ then D-, made with PIO (both) */
#define RP_PIN_USB_A_DP   8
#define RP_PIN_USB_A_DM   9
/* USB host port B (socket J17) (both) */
#define RP_PIN_USB_B_DP   10
#define RP_PIN_USB_B_DM   11
/* the HDMI socket's four pairs from HSTX, each wire through 270 ohms: the clock, data 0 (blue
   and the syncs), data 1 (green), data 2 (red), the N wire of each pair on the lower pin. This
   is the order of the socket's pins, so the eight wires reach it on the board without crossing;
   HSTX lets each of its eight pins carry any wire, inverted or not (HSTX_CTRL BIT0 to BIT7)
   (out) */
#define RP_PIN_HDMI_CKN   12
#define RP_PIN_HDMI_CKP   13
#define RP_PIN_HDMI_D0N   14
#define RP_PIN_HDMI_D0P   15
#define RP_PIN_HDMI_D1N   16
#define RP_PIN_HDMI_D1P   17
#define RP_PIN_HDMI_D2N   18
#define RP_PIN_HDMI_D2P   19
/* the 68000's clock, 14.318 MHz: the pixel byte and the bus are sampled by it (in, buffered) */
#define RP_PIN_CPUCLK     20
/* CPLD1's horizontal and vertical sync, which place the captured bytes in the frame (in,
   buffered) */
#define RP_PIN_HSYNC      21
#define RP_PIN_VSYNC      22
/* the board's SYSRESET (low = reset): a reset clears GPIO, the video mode, with no write to
   hear, and the 68000 starts again (in, buffered) */
#define RP_PIN_RESET      23
/* the link to CPLD2's receiver (see link): the clock, which the RP2354B drives low and releases
   and CPLD2 holds low while a byte waits, and the data. 4.7 k to 3.3 V on each (both, out) */
#define RP_PIN_LINK_CLK   24
#define RP_PIN_LINK_DAT   25
/* port A's 5 V switch: high turns the socket's power on (it is off while the chip is in reset,
   by the pin's pull-down), and the switch pulls FLT low while the socket draws more than it
   allows (out, in) */
#define RP_PIN_USB_A_EN   26
#define RP_PIN_USB_A_FLT  27
/* the firmware's own serial port for its development (UART0), on the debug header J18 with SWD;
   nothing on the board uses it (out, in) */
#define RP_PIN_UART_TX    28
#define RP_PIN_UART_RX    29
/* port B's 5 V switch, as port A's (out, in) */
#define RP_PIN_USB_B_EN   30
#define RP_PIN_USB_B_FLT  31
/* the low byte of the data bus on the SRAM side of the transceivers, where CPLD2's registers
   are written: the AUDIO sample, GPIO's mode bits, AUDCTL, and the byte written to LINKDATA
   (in, buffered) */
#define RP_PIN_MD0        32
#define RP_PIN_MD1        33
#define RP_PIN_MD2        34
#define RP_PIN_MD3        35
#define RP_PIN_MD4        36
#define RP_PIN_MD5        37
#define RP_PIN_MD6        38
#define RP_PIN_MD7        39
/* which of CPLD2's eight registers (in, buffered) */
#define RP_PIN_A1         40
#define RP_PIN_A2         41
#define RP_PIN_A3         42
/* CPLD1's select of the I/O block (low) and the 68000's R/W (low = write): a write to CPLD2 is
   both low (in, buffered) */
#define RP_PIN_IOCS       43
#define RP_PIN_RW         44
/* a light for the firmware's own use (D9): high lights it (out) */
#define RP_PIN_LED        45
/* not connected (none) */

#endif
