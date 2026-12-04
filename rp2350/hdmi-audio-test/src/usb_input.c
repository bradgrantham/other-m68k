/* USB host for a keyboard and a mouse: TinyUSB's host stack over Pico-PIO-USB, two root
 * ports.  Everything here runs on one core: the library's 1 ms timer interrupt does the
 * bus, and the callbacks below are called from usb_input_task().
 *
 * Devices are used in the HID boot protocol, which every keyboard and mouse is supposed to
 * offer and TinyUSB selects by itself.  An interface that offers neither is counted and
 * its reports are counted, and that is all: making sense of those is the work the real
 * adapter would have to do (docs/rp2350-proposal.md, issue 3). */
#include <string.h>
#include "pico/stdlib.h"
#include "tusb.h"
#include "host/hcd.h"
#include "pio_usb.h"
#include "usb_input.h"

usb_state_t usb_state = { .x = 160, .y = 120 };

#define MAX_ITF CFG_TUH_HID
static struct { uint8_t dev, inst, protocol; bool used; } itf[MAX_ITF];
static uint8_t last_keys[6];
static uint8_t led_report;          /* must outlive the transfer */

static void describe(usb_dev_t *d, uint8_t dev_addr)
{
    hcd_devtree_info_t t;
    hcd_devtree_get_info(dev_addr, &t);
    d->present = true;
    d->port = (char)('A' + t.rhport - BOARD_TUH_RHPORT);
    d->hub = t.hub_addr != 0;
    d->low_speed = t.speed == TUSB_SPEED_LOW;
    tuh_vid_pid_get(dev_addr, &d->vid, &d->pid);
}

static void recount(void)
{
    unsigned n = 0, other = 0;
    bool kbd = false, mouse = false;
    for (int i = 0; i < MAX_ITF; i++) {
        if (!itf[i].used)
            continue;
        n++;
        if (itf[i].protocol == HID_ITF_PROTOCOL_KEYBOARD)
            kbd = true;
        else if (itf[i].protocol == HID_ITF_PROTOCOL_MOUSE)
            mouse = true;
        else
            other++;
    }
    usb_state.interfaces = n;
    usb_state.other = other;
    if (!kbd)
        usb_state.kbd.present = false;
    if (!mouse)
        usb_state.mouse.present = false;
    usb_state.changes++;
}

void tuh_hid_mount_cb(uint8_t dev_addr, uint8_t instance, uint8_t const *desc_report, uint16_t desc_len)
{
    (void)desc_report, (void)desc_len;
    uint8_t protocol = tuh_hid_interface_protocol(dev_addr, instance);
    for (int i = 0; i < MAX_ITF; i++)
        if (!itf[i].used) {
            itf[i].used = true, itf[i].dev = dev_addr, itf[i].inst = instance, itf[i].protocol = protocol;
            break;
        }
    if (protocol == HID_ITF_PROTOCOL_KEYBOARD)
        describe(&usb_state.kbd, dev_addr);
    else if (protocol == HID_ITF_PROTOCOL_MOUSE)
        describe(&usb_state.mouse, dev_addr);
    usb_state.mounts++;
    recount();
    tuh_hid_receive_report(dev_addr, instance);
}

void tuh_hid_umount_cb(uint8_t dev_addr, uint8_t instance)
{
    for (int i = 0; i < MAX_ITF; i++)
        if (itf[i].used && itf[i].dev == dev_addr && itf[i].inst == instance)
            itf[i].used = false;
    usb_state.unmounts++;
    recount();
}

static void type(char c)
{
    size_t n = strlen(usb_state.typed);
    if (c == '\b') {
        if (n)
            usb_state.typed[n - 1] = 0;
        return;
    }
    if (n == sizeof usb_state.typed - 1) {
        memmove(usb_state.typed, usb_state.typed + 1, n);
        n--;
    }
    usb_state.typed[n] = c;
    usb_state.typed[n + 1] = 0;
}

static void keyboard(uint8_t dev_addr, uint8_t instance, const hid_keyboard_report_t *r)
{
    static const uint8_t ascii[128][2] = { HID_KEYCODE_TO_ASCII };
    bool shift = r->modifier & (KEYBOARD_MODIFIER_LEFTSHIFT | KEYBOARD_MODIFIER_RIGHTSHIFT);
    for (int i = 0; i < 6; i++) {
        uint8_t k = r->keycode[i];
        if (k < 4 || k >= 128 || memchr(last_keys, k, 6))
            continue;                           /* none, an error code, or already down */
        if (k == HID_KEY_CAPS_LOCK) {
            usb_state.caps = !usb_state.caps;
            led_report = usb_state.caps ? KEYBOARD_LED_CAPSLOCK : 0;
            tuh_hid_set_report(dev_addr, instance, 0, HID_REPORT_TYPE_OUTPUT, &led_report, 1);
            continue;
        }
        char c = (char)ascii[k][shift];
        if (usb_state.caps && c >= 'a' && c <= 'z')
            c = (char)(c - 32);
        if (c == '\r') {
            type('<'), type('C'), type('R'), type('>');
        } else if (c == '\b' || (c >= 32 && c < 127)) {
            type(c);
        }
    }
    memcpy(last_keys, r->keycode, 6);
    usb_state.modifiers = r->modifier;
    usb_state.kbd_reports++;
}

static void mouse(const uint8_t *r, uint16_t len)
{
    if (len < 3)
        return;
    usb_state.buttons = r[0];
    usb_state.x += (int8_t)r[1];
    usb_state.y += (int8_t)r[2];
    if (len >= 4)
        usb_state.wheel += (int8_t)r[3];
    if (usb_state.x < 0) usb_state.x = 0;
    if (usb_state.x > 319) usb_state.x = 319;
    if (usb_state.y < 0) usb_state.y = 0;
    if (usb_state.y > 239) usb_state.y = 239;
    usb_state.mouse_reports++;
}

void tuh_hid_report_received_cb(uint8_t dev_addr, uint8_t instance, uint8_t const *report, uint16_t len)
{
    switch (tuh_hid_interface_protocol(dev_addr, instance)) {
    case HID_ITF_PROTOCOL_KEYBOARD:
        if (len >= sizeof(hid_keyboard_report_t)) {
            describe(&usb_state.kbd, dev_addr);
            keyboard(dev_addr, instance, (const hid_keyboard_report_t *)report);
        }
        break;
    case HID_ITF_PROTOCOL_MOUSE:
        describe(&usb_state.mouse, dev_addr);
        mouse(report, len);
        break;
    default:
        usb_state.other_reports++;
        break;
    }
    usb_state.changes++;
    tuh_hid_receive_report(dev_addr, instance);
}

void usb_input_init(void)
{
    /* The library's defaults put its transmitter on DMA channel 0, which is one of the
     * two the picture uses.  It gets channel 2. */
    pio_usb_configuration_t cfg = PIO_USB_DEFAULT_CONFIG;
    cfg.pin_dp = USB_A_DP_PIN;
    cfg.tx_ch = 2;
    tuh_configure(BOARD_TUH_RHPORT, TUH_CFGID_RPI_PIO_USB_CONFIGURATION, &cfg);
    tuh_init(BOARD_TUH_RHPORT);
    /* The second socket: another root port on the same state machines.  TinyUSB starts
     * one controller, and a device found here reaches it as root port 2. */
    pio_usb_host_add_port(USB_B_DP_PIN, PIO_USB_PINOUT_DPDM);
}

void usb_input_task(void)
{
    tuh_task();
}
