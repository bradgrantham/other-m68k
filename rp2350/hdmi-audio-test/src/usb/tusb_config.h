/* TinyUSB as a host only, on ports made with PIO (Pico-PIO-USB).  The chip's own USB port
 * is not used by the program: it stays the way to load it (BOOTSEL). */
#ifndef TUSB_CONFIG_H
#define TUSB_CONFIG_H

#define CFG_TUSB_DEBUG              0
#define CFG_TUH_ENABLED             1
#define CFG_TUH_RPI_PIO_USB         1
#define BOARD_TUH_RHPORT            1           /* the PIO ports are root ports 1 and 2 */
#define CFG_TUH_MAX_SPEED           OPT_MODE_FULL_SPEED

#define CFG_TUH_MEM_SECTION
#define CFG_TUH_MEM_ALIGN           __attribute__((aligned(4)))
#define CFG_TUH_ENUMERATION_BUFSIZE 512

#define CFG_TUH_HUB                 2           /* a hub inside a keyboard, and one more */
#define CFG_TUH_DEVICE_MAX          8
#define CFG_TUH_HID                 12          /* a keyboard or a receiver can be three or four */
#define CFG_TUH_HID_EPIN_BUFSIZE    64
#define CFG_TUH_HID_EPOUT_BUFSIZE   64
#define CFG_TUH_CDC                 0
#define CFG_TUH_MSC                 0
#define CFG_TUH_VENDOR              0
#endif
