/* Generated from spec/board.json by tools/gen.py -- DO NOT EDIT; edit the spec and run `make gen`. */
/* The link between the RP2354B (USB keyboard and mouse) and the BIOS: spec/board.json, link.
 *
 * The first byte of a message has bit 7 set and says what the message is; the bytes after it
 * have bit 7 clear. A byte with bit 7 set always starts a new message, so a lost or damaged
 * byte costs one message and the two ends cannot stay out of step. A byte with wrong parity or
 * a framing error is dropped and the message it belonged to with it. A first byte the BIOS does
 * not know is skipped with the bytes after it.
 *
 * To the BIOS, through CPLD2's receiver (LINKDATA):
 *   KEY     2 bytes  1000 00DU, 0uuu uuuu
 *       A key went down (D = 1) or came up (D = 0). U and u are the key's number in the USB
 *       keyboard usage table (U is its bit 7): 0x04 is A, 0x28 Enter, 0xE0 to 0xE7 the Ctrl,
 *       Shift, Alt and GUI keys of the left and right side, which are keys like any other. The
 *       RP2354B sends each change once: a held key is not sent again, and the BIOS makes the
 *       repeats.
 *   MOUSE   4 bytes  11YX 0MRL, 0xxx xxxx, 0yyy yyyy, 0xyw wwww
 *       The mouse moved, a button changed or the wheel turned. Movement is two nine-bit two's
 *       complement counts: X is bit 4 of the first byte (bit 8, the sign), bit 6 of the fourth
 *       (bit 7) and the second byte (bits 6..0), right positive; Y is bit 5 of the first, bit 5
 *       of the fourth and the third byte, down the screen positive. M, R and L are the middle,
 *       right and left buttons as they now are (1 = down), in the places of MOUSE_MIDDLE,
 *       MOUSE_RIGHT and MOUSE_LEFT. w is the wheel, five bits two's complement, notches toward
 *       the user positive. The RP2354B adds up what the mouse reports and sends at most
 *       MOUSE_RATE messages a second, none while nothing changes; a movement too large for one
 *       message goes in the next.
 *   STATUS  3 bytes  1010 0000, 0000 rwmk, 0vvv vvvv
 *       What is plugged in: k = a keyboard, m = a mouse, w = that mouse has a wheel. r = the
 *       RP2354B has started since it last sent a STATUS (it lost what it knew: the BIOS writes
 *       GPIO again, for the video mode, and sends the keyboard's lights again). v is the
 *       version of the RP2354B's firmware, 1 to 127. Sent when it starts, when a device is
 *       plugged in or pulled out, and when the BIOS asks.
 *
 * From the BIOS, one byte written to LINKDATA:
 *   LEDS    0001 0scn
 *       Set the keyboard's lights: n Num Lock, c Caps Lock, s Scroll Lock (1 = lit). The
 *       RP2354B keeps them and sets them on a keyboard plugged in later.
 *   STATUS  0010 0000
 *       Send a STATUS message now, and after it a KEY message for each key that is down. The
 *       BIOS sends this when it starts, so a key held through the reset button reaches it.
 */
#ifndef GENERATED_LINK_H
#define GENERATED_LINK_H

#define LINK_FIRST             0x80
#define LINK_KEY               0x80
#define LINK_KEY_MASK          0xFC
#define LINK_KEY_DOWN          0x02
#define LINK_KEY_USAGE7        0x01
#define LINK_KEY_BYTES         2
#define LINK_MOUSE             0xC0
#define LINK_MOUSE_MASK        0xC8
#define LINK_MOUSE_Y8          0x20
#define LINK_MOUSE_X8          0x10
#define LINK_MOUSE_BUTTONS     0x07
#define LINK_MOUSE_X7          0x40
#define LINK_MOUSE_Y7          0x20
#define LINK_MOUSE_WHEEL       0x1F
#define LINK_MOUSE_BYTES       4
#define LINK_STATUS            0xA0
#define LINK_STATUS_KBD        0x01
#define LINK_STATUS_MOUSE      0x02
#define LINK_STATUS_WHEEL      0x04
#define LINK_STATUS_RESTART    0x08
#define LINK_STATUS_BYTES      3
#define LINK_CMD_LEDS          0x10
#define LINK_LED_NUM           0x01
#define LINK_LED_CAPS          0x02
#define LINK_LED_SCROLL        0x04
#define LINK_CMD_STATUS        0x20
#define LINK_CLOCK_HZ          20000    /* the RP2354B's clock on the link, Hz: a byte is 11 bits */
#define LINK_MOUSE_RATE        60    /* mouse messages a second at most (abi.constants MOUSE_RATE) */

#endif
