/* A USB keyboard and mouse on two host ports made with PIO, for the test card to show. */
#ifndef USB_INPUT_H
#define USB_INPUT_H
#include <stdint.h>
#include <stdbool.h>

/* D+ of each port; D- is the next pin up.  GP2/GP3 are pins 4 and 5, GP6/GP7 pins 9 and 10,
 * each pair beside a ground pin (3 and 8). */
#ifndef USB_A_DP_PIN
#define USB_A_DP_PIN 2
#endif
#ifndef USB_B_DP_PIN
#define USB_B_DP_PIN 6
#endif

typedef struct {
    bool present;
    char port;                  /* 'A' or 'B' */
    bool hub;                   /* reached through a hub */
    bool low_speed;
    uint16_t vid, pid;
} usb_dev_t;

typedef struct {
    usb_dev_t kbd, mouse;       /* the keyboard and the mouse heard from last */
    unsigned interfaces;        /* HID interfaces mounted now, of all kinds */
    unsigned other;             /* of which neither a boot keyboard nor a boot mouse */
    uint32_t mounts, unmounts;
    uint32_t kbd_reports, mouse_reports, other_reports;
    char typed[46];             /* the end of what has been typed */
    uint8_t modifiers;
    bool caps;                  /* Caps Lock, and the keyboard's light with it */
    int x, y;                   /* the pointer, 0..319 and 0..239 */
    uint8_t buttons;
    int wheel;
    uint32_t changes;           /* counts up whenever anything above changes */
} usb_state_t;

extern usb_state_t usb_state;

void usb_input_init(void);      /* on the core that will call usb_input_task */
void usb_input_task(void);      /* often */
#endif
