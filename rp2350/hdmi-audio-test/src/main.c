/* HDMI audio test for a Raspberry Pi Pico 2 (RP2350) and an HDMI breakout on GPIO 12..19.
 *
 * Sends 640 x 480 at 60 Hz as HDMI, not bare DVI: a picture, and a 1 kHz tone as 48 kHz
 * 16-bit stereo in data islands.  The picture is a 320 x 240 frame store of Griffin Jr.
 * pixel bytes (hue, saturation, luminance), turned into colours a row at a time with the
 * table in generated/palette.h and doubled both ways, which is the work the proposed
 * display adapter would do (docs/rp2350-proposal.md).  It measures what that costs and
 * shows the figures on the screen and on the serial ports.
 *
 * Core 1 does everything that has a deadline: it prepares lines ahead of time into a ring
 * and its DMA interrupt hands them to the serialiser.  Core 0 draws the text, blinks the
 * LED (the board's, where it has one on a pin, and one of your own on HEARTBEAT_PIN) and
 * prints.
 *
 * The register set-up of the serialiser and of DMA follows Raspberry Pi's
 * pico-examples/hstx/dvi_out_hstx_encoder (BSD-3-Clause, (c) 2024 Raspberry Pi (Trading)
 * Ltd.), which is also where the pin order comes from. */
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "hardware/clocks.h"
#include "hardware/pll.h"
#include "hardware/vreg.h"
#include "hardware/dma.h"
#include "hardware/irq.h"
#include "hardware/structs/bus_ctrl.h"
#include "hardware/structs/hstx_ctrl.h"
#include "hardware/structs/hstx_fifo.h"
#include "hardware/structs/systick.h"
#include "hardware/structs/ioqspi.h"
#include "hardware/structs/sio.h"
#include "hardware/sync.h"
#include "scanout.h"
#ifndef WITH_USB
#define WITH_USB 0              /* 1: a keyboard and a mouse on two PIO USB ports (usb_input.c) */
#endif
#if WITH_USB
#include "pico/platform.h"
#include "usb_input.h"
#endif
#include "../../../generated/palette.h"
#include "../../../fw/font6x10.h"

#ifndef SYS_MHZ
#define SYS_MHZ 120             /* 120, or 240 (outside the chip's 150 MHz rating) */
#endif
#if SYS_MHZ != 120 && SYS_MHZ != 240
#error SYS_MHZ must be 120 or 240: both divide from one 240 MHz PLL, which also gives USB its 48 MHz
#endif

#define HSL(h, s, l) ((uint8_t)(((h) << 5) | ((s) << 4) | (l)))

/* A heartbeat for an LED of your own: the pin, through a resistor, to the LED's long leg,
 * and its short leg to ground.  GP9 is pin 12.  It changes once a second while frames are
 * going out, and eight times a second if core 0 is alive and the picture has stopped.
 * -1 for none. */
#ifndef HEARTBEAT_PIN
#define HEARTBEAT_PIN 9
#endif
#if HEARTBEAT_PIN == 0 || HEARTBEAT_PIN == 1 || (HEARTBEAT_PIN >= 12 && HEARTBEAT_PIN <= 19) || HEARTBEAT_PIN > 22
#error HEARTBEAT_PIN: 0 and 1 are the UART, 12 to 19 the serialiser, and above 22 is not on the header as a plain pin
#endif

/* The button that steps through what is sent (hdmi_line.h, HDMI_MODE_...): the Pico's own
 * BOOTSEL button, or a wire or a switch from MODE_PIN to ground.  GP10 is pin 14, next to
 * the ground of pin 13.  -1 for no pin. */
#ifndef MODE_PIN
#define MODE_PIN 10
#endif
#if MODE_PIN == 0 || MODE_PIN == 1 || (MODE_PIN >= 12 && MODE_PIN <= 19) || MODE_PIN > 22 || MODE_PIN == HEARTBEAT_PIN
#error MODE_PIN: not the UART, the serialiser, the heartbeat, or a pin above 22
#endif

/* The BOOTSEL button pulls the flash chip's select line low.  To read it the line is let
 * go for a moment and looked at, which is safe here because nothing runs from flash (the
 * program is in RAM).  From Raspberry Pi's pico-examples/picoboard/button (BSD-3-Clause,
 * (c) 2020 Raspberry Pi (Trading) Ltd.). */
static bool __no_inline_not_in_flash_func(bootsel_pressed)(void)
{
    const uint CS_PIN_INDEX = 1;
    uint32_t flags = save_and_disable_interrupts();
    hw_write_masked(&ioqspi_hw->io[CS_PIN_INDEX].ctrl,
                    GPIO_OVERRIDE_LOW << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB,
                    IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS);
    for (volatile int i = 0; i < 1000; ++i)
        ;
    bool pressed = !(sio_hw->gpio_hi_in & SIO_GPIO_HI_IN_QSPI_CSN_BITS);
    hw_write_masked(&ioqspi_hw->io[CS_PIN_INDEX].ctrl,
                    GPIO_OVERRIDE_NORMAL << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB,
                    IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS);
    restore_interrupts(flags);
    return pressed;
}

static bool button_down(void)
{
    bool down = bootsel_pressed();
#if MODE_PIN >= 0
    down |= !gpio_get(MODE_PIN);
#endif
    return down;
}

/* How hard the eight pins to the socket are driven.  The pads start at 4 mA with slow
 * edges, which is what Raspberry Pi's example leaves them at.  Holding the button steps
 * through these, to find how much a display or a connection has in hand: stronger for one
 * that drops out, weaker to see how close the edge is. */
static const struct { enum gpio_drive_strength ma; enum gpio_slew_rate slew; const char *name; } drive[] = {
    { GPIO_DRIVE_STRENGTH_4MA,  GPIO_SLEW_RATE_SLOW, "4 mA" },
    { GPIO_DRIVE_STRENGTH_8MA,  GPIO_SLEW_RATE_FAST, "8 mA fast" },
    { GPIO_DRIVE_STRENGTH_12MA, GPIO_SLEW_RATE_FAST, "12 mA fast" },
    { GPIO_DRIVE_STRENGTH_2MA,  GPIO_SLEW_RATE_SLOW, "2 mA" },
};
#define DRIVES (sizeof drive / sizeof drive[0])

static void drive_set(unsigned d)
{
    for (uint pin = 12; pin <= 19; pin++) {
        gpio_set_drive_strength(pin, drive[d].ma);
        gpio_set_slew_rate(pin, drive[d].slew);
    }
}

static void heartbeat_toggle(void)
{
#if HEARTBEAT_PIN >= 0
    gpio_xor_mask(1u << HEARTBEAT_PIN);
#endif
#ifdef PICO_DEFAULT_LED_PIN
    gpio_xor_mask(1u << PICO_DEFAULT_LED_PIN);
#endif
}

/* ---------------------------------------------------------------- clocks
 *
 * The usual arrangement gives the system one PLL and USB the other.  Here the serialiser
 * needs exactly 126 MHz (two bits a clock, ten bits a pixel: 25.2 MHz), so the system and
 * USB share one PLL and the serialiser has the other:
 *
 *   pll_sys: 12 MHz x 100 = 1200 MHz / 5     = 240 MHz -> clk_sys (/2 or /1), clk_usb (/5 = 48 MHz)
 *   pll_usb: 12 MHz x 105 = 1260 MHz / 5 / 2 = 126 MHz -> clk_hstx
 */
static void clocks_setup(void)
{
#if SYS_MHZ > 150
    vreg_set_voltage(VREG_VOLTAGE_1_25);        /* the default is 1.10 V */
    sleep_ms(10);
#endif
    /* the system on the USB PLL's 48 MHz while its own PLL changes */
    clock_configure_undivided(clk_sys, CLOCKS_CLK_SYS_CTRL_SRC_VALUE_CLKSRC_CLK_SYS_AUX,
                              CLOCKS_CLK_SYS_CTRL_AUXSRC_VALUE_CLKSRC_PLL_USB, USB_CLK_HZ);
    pll_init(pll_sys, 1, 1200 * MHZ, 5, 1);
    clock_configure(clk_sys, CLOCKS_CLK_SYS_CTRL_SRC_VALUE_CLKSRC_CLK_SYS_AUX,
                    CLOCKS_CLK_SYS_CTRL_AUXSRC_VALUE_CLKSRC_PLL_SYS, 240 * MHZ, SYS_MHZ * MHZ);
    clock_configure_undivided(clk_peri, 0, CLOCKS_CLK_PERI_CTRL_AUXSRC_VALUE_CLK_SYS, SYS_MHZ * MHZ);
    clock_configure(clk_usb, 0, CLOCKS_CLK_USB_CTRL_AUXSRC_VALUE_CLKSRC_PLL_SYS, 240 * MHZ, 48 * MHZ);
    clock_stop(clk_adc);                        /* it was on the USB PLL; nothing here uses it */
    /* nothing is left on the USB PLL: it becomes the serialiser's */
    pll_init(pll_usb, 1, 1260 * MHZ, 5, 2);
    clock_configure_undivided(clk_hstx, 0, CLOCKS_CLK_HSTX_CTRL_AUXSRC_VALUE_CLKSRC_PLL_USB, 126 * MHZ);
}

/* ---------------------------------------------------------------- the picture */

static uint8_t fb[FB_H * FB_W];
#define COLS (FB_W / FONT6X10_W)        /* 53 */
#define TEXT_FG HSL(0, 0, 15)           /* the BIOS console's colours: white on deep blue */
#define TEXT_BG HSL(4, 1, 1)

#if WITH_USB
/* The mouse's pointer: a square whose pixels have their luminance turned over, so that it
 * shows on anything and a second turn takes it away.  Whatever draws lines of the picture
 * (all of it on core 0) takes the pointer away first if it is in them, and the main loop
 * puts it back, so it never spoils the text and is only ever gone for a moment. */
#define POINTER 6
static int pointer_x = -1, pointer_y;

static void pointer_turn(void)
{
    for (int y = pointer_y; y < pointer_y + POINTER && y < FB_H; y++)
        for (int x = pointer_x; x < pointer_x + POINTER && x < FB_W; x++)
            fb[y * FB_W + x] ^= 0x0f;
}

static void pointer_hide(void)
{
    if (pointer_x >= 0)
        pointer_turn();
    pointer_x = -1;
}

static void pointer_show(int x, int y)
{
    pointer_x = x, pointer_y = y;
    pointer_turn();
}

/* Lines y0 up to y1 are about to be drawn. */
static void pointer_avoid(int y0, int y1)
{
    if (pointer_x >= 0 && pointer_y < y1 && pointer_y + POINTER > y0)
        pointer_hide();
}
#else
#define pointer_avoid(y0, y1) ((void)0)
#endif

static void put_char(int col, int row, char ch, uint8_t fg, uint8_t bg)
{
    const unsigned char *g = font6x10[(unsigned char)ch & 127];
    uint8_t *p = fb + row * FONT6X10_H * FB_W + col * FONT6X10_W;
    for (int y = 0; y < FONT6X10_H; y++, p += FB_W)
        for (int x = 0; x < FONT6X10_W; x++)
            p[x] = (g[y] & (0x20 >> x)) ? fg : bg;
}

static void put_line(int row, const char *s)
{
    int col = 0;
    pointer_avoid(row * FONT6X10_H, (row + 1) * FONT6X10_H);
    for (; *s && col < COLS; col++)
        put_char(col, row, *s++, TEXT_FG, TEXT_BG);
    for (; col < COLS; col++)
        put_char(col, row, ' ', TEXT_FG, TEXT_BG);
}

/* Below the fourth line of text: every colour the byte can be.  Nine bands, the greys
 * first and then the eight hues, sixteen luminances across.  The bands are twelve lines
 * each, or six when the USB lines need the room under them (text rows 10 to 15). */
#define CHART_Y 44
#define BAND_H (WITH_USB ? 6 : 12)
static void draw_card(void)
{
    memset(fb, TEXT_BG, sizeof fb);
    for (int band = 0; band < 9; band++)
        for (int y = 0; y < BAND_H; y++) {
            uint8_t *p = fb + (CHART_Y + band * BAND_H + y) * FB_W;
            for (int x = 0; x < FB_W; x++)
                p[x] = band ? HSL(band - 1, 1, x / 20) : HSL(0, 0, x / 20);
        }
    put_line(0, "Griffin Jr. HDMI audio test");
    put_line(1, "640 x 480, 60 Hz, 25.2 MHz; 48 kHz 16-bit stereo");
    put_line(2, "BOOTSEL: tap = next mode, hold 1 s = next drive");
    put_line(3, "greys, then hues 0 to 7; luminance 0 to 15 across:");
}

#if WITH_USB
static void usb_dev_line(char *s, size_t n, const char *what, const usb_dev_t *d)
{
    if (d->present)
        snprintf(s, n, "%s: port %c%s, %s speed, %04x:%04x", what, d->port, d->hub ? " via a hub" : "",
                 d->low_speed ? "low" : "full", d->vid, d->pid);
    else
        snprintf(s, n, "%s: none", what);
}
#endif

/* ---------------------------------------------------------------- the sound
 *
 * One second each of: both channels, left only, right only, silence.  A 1 kHz sine at a
 * quarter of full scale (48 samples to a cycle, so the table is exact), faded over 5 ms
 * at each end of a second so that a click means a fault and not the test. */
static const int16_t sine48[48] = {
    0, 1069, 2120, 3135, 4096, 4987, 5793, 6499, 7094, 7568, 7913, 8122,
    8192, 8122, 7913, 7568, 7094, 6499, 5793, 4987, 4096, 3135, 2120, 1069,
    0, -1069, -2120, -3135, -4096, -4987, -5793, -6499, -7094, -7568, -7913, -8122,
    -8192, -8122, -7913, -7568, -7094, -6499, -5793, -4987, -4096, -3135, -2120, -1069,
};
static uint32_t tone_pos;                   /* sample within the second */
static unsigned tone_i;                     /* index into the sine */
static volatile unsigned tone_part;         /* 0 both, 1 left, 2 right, 3 silence */

static void tone(int16_t (*lr)[2], unsigned n)
{
    for (unsigned i = 0; i < n; i++) {
        uint32_t edge = tone_pos < 24000 ? tone_pos : 47999 - tone_pos;
        int32_t s = sine48[tone_i];
        if (edge < 240)
            s = s * (int32_t)edge / 240;
        unsigned part = tone_part;
        lr[i][0] = (int16_t)((part == 0 || part == 1) ? s : 0);
        lr[i][1] = (int16_t)((part == 0 || part == 2) ? s : 0);
        if (++tone_i == 48)
            tone_i = 0;
        if (++tone_pos == 48000) {
            tone_pos = 0;
            tone_part = (part + 1) & 3;
        }
    }
}

/* ---------------------------------------------------------------- core 1: the lines */

static scanout_t sc;

/* What core 1 spends, in system clocks, counted with its SysTick timer. */
static volatile uint32_t prep_cycles, prep_lines, prep_max;     /* preparing lines, the handler's time taken out */
static volatile uint32_t irq_cycles, irq_count, irq_max;        /* in the handler */
static volatile uint32_t irq_odd;                               /* the channel expected had not finished */
#define IRQ_ENTRY_EXIT 30       /* clocks to enter and leave an exception, which the handler cannot see */

#define DMACH_PING 0
#define DMACH_PONG 1
static bool dma_pong;

static inline uint32_t cycles_since(uint32_t then)
{
    return (then - systick_hw->cvr) & 0x00ffffffu;      /* it counts down, 24 bits */
}

/* A transfer has finished and the other channel has started on the next: give this one
 * the transfer after that. */
static void dma_irq(void)
{
    uint32_t t0 = systick_hw->cvr;
    uint ch = dma_pong ? DMACH_PONG : DMACH_PING;
    if (!(dma_hw->ints0 & (1u << ch)))
        irq_odd++;
    dma_hw->ints0 = 1u << ch;
    dma_pong = !dma_pong;

    const uint32_t *words;
    uint32_t count;
    scanout_next(&sc, &words, &count);
    dma_hw->ch[ch].read_addr = (uintptr_t)words;
    dma_hw->ch[ch].transfer_count = count;

    uint32_t dt = cycles_since(t0);
    if (dt > irq_max)
        irq_max = dt;
    irq_cycles += dt + IRQ_ENTRY_EXIT;
    irq_count++;
}

static void hstx_setup(void)
{
    /* The TMDS encoder takes a word as 0x00RRGGBB: eight bits for each lane, red on lane 2. */
    hstx_ctrl_hw->expand_tmds =
        7  << HSTX_CTRL_EXPAND_TMDS_L2_NBITS_LSB |
        16 << HSTX_CTRL_EXPAND_TMDS_L2_ROT_LSB   |
        7  << HSTX_CTRL_EXPAND_TMDS_L1_NBITS_LSB |
        8  << HSTX_CTRL_EXPAND_TMDS_L1_ROT_LSB   |
        7  << HSTX_CTRL_EXPAND_TMDS_L0_NBITS_LSB |
        0  << HSTX_CTRL_EXPAND_TMDS_L0_ROT_LSB;

    /* A pixel word is used twice without moving (which doubles the pixel), a raw word once. */
    hstx_ctrl_hw->expand_shift =
        (SCANOUT_EXPANDER_DOUBLES ? 2 : 1) << HSTX_CTRL_EXPAND_SHIFT_ENC_N_SHIFTS_LSB |
        0 << HSTX_CTRL_EXPAND_SHIFT_ENC_SHIFT_LSB |
        1 << HSTX_CTRL_EXPAND_SHIFT_RAW_N_SHIFTS_LSB |
        0 << HSTX_CTRL_EXPAND_SHIFT_RAW_SHIFT_LSB;

    /* Ten bits a pixel, two bits a clock of the serialiser: a pixel clock every five. */
    hstx_ctrl_hw->csr = 0;
    hstx_ctrl_hw->csr =
        HSTX_CTRL_CSR_EXPAND_EN_BITS |
        5u << HSTX_CTRL_CSR_CLKDIV_LSB |
        5u << HSTX_CTRL_CSR_N_SHIFTS_LSB |
        2u << HSTX_CTRL_CSR_SHIFT_LSB |
        HSTX_CTRL_CSR_EN_BITS;

    /* The serialiser's outputs 0 to 7 are GPIO 12 to 19.  The order is the Pico DVI Sock's:
     *
     *   GP12 D0+  GP13 D0-     GP14 CK+  GP15 CK-     GP16 D2+  GP17 D2-     GP18 D1+  GP19 D1-
     *
     * For another breakout change HDMI_CLK_BIT and HDMI_LANE_BITS: each is the output (0 to
     * 6, even) that carries the positive wire of a pair; the negative is the next one. */
#ifndef HDMI_CLK_BIT
#define HDMI_CLK_BIT 2
#endif
#ifndef HDMI_LANE_BITS
#define HDMI_LANE_BITS { 0, 6, 4 }
#endif
    hstx_ctrl_hw->bit[HDMI_CLK_BIT] = HSTX_CTRL_BIT0_CLK_BITS;
    hstx_ctrl_hw->bit[HDMI_CLK_BIT + 1] = HSTX_CTRL_BIT0_CLK_BITS | HSTX_CTRL_BIT0_INV_BITS;
    static const int lane_to_output_bit[3] = HDMI_LANE_BITS;
    for (uint lane = 0; lane < 3; ++lane) {
        int bit = lane_to_output_bit[lane];
        uint32_t sel = (lane * 10) << HSTX_CTRL_BIT0_SEL_P_LSB | (lane * 10 + 1) << HSTX_CTRL_BIT0_SEL_N_LSB;
        hstx_ctrl_hw->bit[bit] = sel;
        hstx_ctrl_hw->bit[bit + 1] = sel | HSTX_CTRL_BIT0_INV_BITS;
    }
    for (int i = 12; i <= 19; ++i)
        gpio_set_function(i, GPIO_FUNC_HSTX);
}

static void core1_main(void)
{
    systick_hw->rvr = 0x00ffffffu;
    systick_hw->cvr = 0;
    systick_hw->csr = M33_SYST_CSR_ENABLE_BITS | M33_SYST_CSR_CLKSOURCE_BITS;   /* counts system clocks */

    while (scanout_prepare(&sc))
        ;
    hstx_setup();

    /* Two channels that chain to each other.  Each transfers one list to the serialiser's
     * FIFO; when it finishes the other starts by itself, and the handler has that long to
     * give this one its next list. */
    const uint32_t *words;
    uint32_t count;
    dma_channel_claim(DMACH_PING);
    dma_channel_claim(DMACH_PONG);
    dma_channel_config c = dma_channel_get_default_config(DMACH_PING);
    channel_config_set_chain_to(&c, DMACH_PONG);
    channel_config_set_dreq(&c, DREQ_HSTX);
    scanout_next(&sc, &words, &count);
    dma_channel_configure(DMACH_PING, &c, &hstx_fifo_hw->fifo, words, count, false);
    c = dma_channel_get_default_config(DMACH_PONG);
    channel_config_set_chain_to(&c, DMACH_PING);
    channel_config_set_dreq(&c, DREQ_HSTX);
    scanout_next(&sc, &words, &count);
    dma_channel_configure(DMACH_PONG, &c, &hstx_fifo_hw->fifo, words, count, false);

    dma_hw->ints0 = (1u << DMACH_PING) | (1u << DMACH_PONG);
    dma_hw->inte0 = (1u << DMACH_PING) | (1u << DMACH_PONG);
    irq_set_exclusive_handler(DMA_IRQ_0, dma_irq);
    irq_set_priority(DMA_IRQ_0, 0);
    irq_set_enabled(DMA_IRQ_0, true);           /* on this core */
    bus_ctrl_hw->priority = BUSCTRL_BUS_PRIORITY_DMA_W_BITS | BUSCTRL_BUS_PRIORITY_DMA_R_BITS;
    dma_channel_start(DMACH_PING);

    for (;;) {
        uint32_t t0 = systick_hw->cvr, i0 = irq_cycles;
        if (scanout_prepare(&sc)) {
            uint32_t dt = cycles_since(t0) - (irq_cycles - i0);     /* less the handler's share */
            if ((int32_t)dt < 0)
                dt = 0;
            if (dt > prep_max)
                prep_max = dt;
            prep_cycles += dt;
            prep_lines++;
        } else {
            __wfi();                            /* the ring is full: until the next transfer ends */
        }
    }
}

/* ---------------------------------------------------------------- core 0: the figures */

int main(void)
{
    clocks_setup();
    stdio_init_all();
    /* A Pico 2 has an LED on a pin.  A Pico 2 W's is on its wireless chip, which this
     * test leaves switched off, so there the seconds on the screen are the sign of life. */
#ifdef PICO_DEFAULT_LED_PIN
    gpio_init(PICO_DEFAULT_LED_PIN);
    gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
#endif
#if HEARTBEAT_PIN >= 0
    gpio_init(HEARTBEAT_PIN);
    gpio_set_dir(HEARTBEAT_PIN, GPIO_OUT);
#endif
#if MODE_PIN >= 0
    gpio_init(MODE_PIN);
    gpio_pull_up(MODE_PIN);
#endif

    draw_card();
    scanout_init(&sc, fb, video_rgb, tone);
    multicore_launch_core1(core1_main);
#if WITH_USB
    usb_input_init();               /* on this core: its 1 ms timer interrupt will be here */
    uint32_t usb_shown = ~0u, kr0 = 0, mr0 = 0, or0 = 0, kbd_rate = 0, mouse_rate = 0, other_rate = 0;
#endif

    static const char *const part_name[4] = { "left and right", "left only", "right only", "silence" };
    static const char *const mode_name[HDMI_MODES] = {
        "1/3 HDMI, InfoFrame: see the stream",
        "2/3 HDMI, InfoFrame: PCM 16-bit 48k",
        "3/3 plain DVI, no sound",
    };
    unsigned shown_mode = 99, button_count = 0, drive_now = 0, shown_drive = 99;
    bool button_spent = true;           /* held at the start does not count as a press */
    uint64_t next_button = 0;
    const uint32_t line_cycles = SYS_MHZ * 1000000u / (HDMI_PIXEL_HZ / MODE_H_TOTAL);
    uint32_t p0 = 0, i0 = 0, n0 = 0, l0 = 0, f0 = 0, shown_part = 99, shown_frame = 0;
    uint64_t t0 = time_us_64();
    unsigned seconds = 0;
    bool video_stopped = false;
    uint64_t next_fast = 0;
    char s[120];                    /* put_line shows the first COLS of it */

    for (;;) {
#if WITH_USB
        usb_input_task();
        if (usb_state.changes != usb_shown) {
            usb_shown = usb_state.changes;
            snprintf(s, sizeof s, "USB: chip rev A%u; %u HID interfaces, %u other; +%lu -%lu",
                     rp2350_chip_version(), usb_state.interfaces, usb_state.other,
                     (unsigned long)usb_state.mounts, (unsigned long)usb_state.unmounts);
            put_line(10, s);
            usb_dev_line(s, sizeof s, "keyboard", &usb_state.kbd);
            put_line(11, s);
            snprintf(s, sizeof s, "typed: %s%s", usb_state.typed, usb_state.caps ? " [CAPS]" : "");
            put_line(12, s);
            usb_dev_line(s, sizeof s, "mouse", &usb_state.mouse);
            put_line(13, s);
            snprintf(s, sizeof s, "pointer %d,%d  buttons %c%c%c  wheel %d", usb_state.x, usb_state.y,
                     usb_state.buttons & 1 ? 'L' : '.', usb_state.buttons & 4 ? 'M' : '.',
                     usb_state.buttons & 2 ? 'R' : '.', usb_state.wheel);
            put_line(14, s);
        }
#endif
        /* a block that moves a pixel a frame along the bottom: it should move evenly */
        uint32_t f = sc.frames;
        if (f != shown_frame) {
            pointer_avoid(FB_H - 6, FB_H);
            for (int y = FB_H - 6; y < FB_H; y++) {
                uint8_t *row = fb + y * FB_W;
                for (int x = 0; x < 8; x++)
                    row[(shown_frame + x) % FB_W] = TEXT_BG;
                for (int x = 0; x < 8; x++)
                    row[(f + x) % FB_W] = HSL(0, 0, 15);
            }
            shown_frame = f;
        }
        uint64_t now = time_us_64();

        /* the button, looked at every 10 ms.  Let go after 30 ms to 0.8 s: the next mode.
         * Held for 0.8 s: the next drive, at once. */
        if (now >= next_button) {
            next_button = now + 10000;
            if (button_down()) {
                if (!button_spent && ++button_count == 80) {
                    button_spent = true;
                    drive_now = (drive_now + 1) % DRIVES;
                    drive_set(drive_now);
                }
            } else {
                if (!button_spent && button_count >= 3)
                    sc.tx.mode = (uint8_t)((sc.tx.mode + 1) % HDMI_MODES);
                button_count = 0;
                button_spent = false;
            }
        }
        unsigned mode = sc.tx.mode;
        if (mode != shown_mode || drive_now != shown_drive) {
            snprintf(s, sizeof s, "%s; %s", mode_name[mode], drive[drive_now].name);
            put_line(22, s);
            printf("mode %s; drive %s\n", mode_name[mode], drive[drive_now].name);
            shown_mode = mode;
            shown_drive = drive_now;
            shown_part = 99;
        }
        unsigned part = tone_part;
        if (part != shown_part) {
            if (mode == HDMI_MODE_DVI)
                snprintf(s, sizeof s, "sound now: none in this mode");
            else
                snprintf(s, sizeof s, "sound now: 1 kHz, %s", part_name[part]);
            put_line(21, s);
            shown_part = part;
        }

        if (video_stopped && now >= next_fast) {
            heartbeat_toggle();
            next_fast = now + 125000;
        }
        if (now - t0 >= 1000000) {
            uint32_t us = (uint32_t)(now - t0);
            uint32_t p1 = prep_cycles, i1 = irq_cycles, n1 = irq_count, l1 = prep_lines, f1 = sc.frames;
            uint32_t pmax = prep_max, imax = irq_max;
            prep_max = 0, irq_max = 0;
            uint64_t total = (uint64_t)us * SYS_MHZ;                 /* system clocks in the interval */
            uint32_t prep = p1 - p0, irq = i1 - i0, lines = l1 - l0;
            uint32_t load = (uint32_t)(((uint64_t)(prep + irq) * 1000) / total);
            uint32_t fps100 = (uint32_t)((uint64_t)(f1 - f0) * 100000000u / us);
            seconds++;

            snprintf(s, sizeof s, "system clock %d MHz; a line is %lu clocks", SYS_MHZ, (unsigned long)line_cycles);
            put_line(16, s);
            snprintf(s, sizeof s, "core 1 busy %lu.%lu%%: preparing %lu.%lu%%, handler %lu.%lu%%",
                     (unsigned long)(load / 10), (unsigned long)(load % 10),
                     (unsigned long)((uint64_t)prep * 1000 / total / 10), (unsigned long)((uint64_t)prep * 1000 / total % 10),
                     (unsigned long)((uint64_t)irq * 1000 / total / 10), (unsigned long)((uint64_t)irq * 1000 / total % 10));
            put_line(17, s);
            snprintf(s, sizeof s, "a line: average %lu clocks, longest %lu; handler %lu",
                     (unsigned long)(lines ? prep / lines : 0), (unsigned long)pmax, (unsigned long)imax);
            put_line(18, s);
            snprintf(s, sizeof s, "late lines %lu, jumps %lu, odd interrupts %lu",
                     (unsigned long)sc.late, (unsigned long)sc.skipped, (unsigned long)irq_odd);
            put_line(19, s);
            snprintf(s, sizeof s, "%lu.%02lu frames/s; samples sent %lu; %u s",
                     (unsigned long)(fps100 / 100), (unsigned long)(fps100 % 100), (unsigned long)sc.tx.n_samples, seconds);
            put_line(20, s);

            printf("%4u s  clk_sys %d MHz  core1 %lu.%lu%% (prepare %lu, handler %lu clocks/s; %lu transfers/s)  "
                   "line avg %lu max %lu of %lu  handler max %lu  late %lu jumps %lu odd %lu  %lu.%02lu fps  samples %lu  packets %lu  acr %lu\n",
                   seconds, SYS_MHZ, (unsigned long)(load / 10), (unsigned long)(load % 10),
                   (unsigned long)((uint64_t)prep * 1000000 / us), (unsigned long)((uint64_t)irq * 1000000 / us),
                   (unsigned long)((uint64_t)(n1 - n0) * 1000000 / us),
                   (unsigned long)(lines ? prep / lines : 0), (unsigned long)pmax, (unsigned long)line_cycles, (unsigned long)imax,
                   (unsigned long)sc.late, (unsigned long)sc.skipped, (unsigned long)irq_odd,
                   (unsigned long)(fps100 / 100), (unsigned long)(fps100 % 100),
                   (unsigned long)sc.tx.n_samples, (unsigned long)sc.tx.n_audio_packets, (unsigned long)sc.tx.n_acr);
            video_stopped = f1 == f0;
            if (!video_stopped)
                heartbeat_toggle();
#if WITH_USB
            kbd_rate = usb_state.kbd_reports - kr0, kr0 = usb_state.kbd_reports;
            mouse_rate = usb_state.mouse_reports - mr0, mr0 = usb_state.mouse_reports;
            other_rate = usb_state.other_reports - or0, or0 = usb_state.other_reports;
            snprintf(s, sizeof s, "reports a second: keyboard %lu, mouse %lu, other %lu",
                     (unsigned long)kbd_rate, (unsigned long)mouse_rate, (unsigned long)other_rate);
            put_line(15, s);
            printf("usb: %u interfaces (%u other), mounts %lu unmounts %lu, reports/s kbd %lu mouse %lu other %lu, typed \"%s\"\n",
                   usb_state.interfaces, usb_state.other, (unsigned long)usb_state.mounts, (unsigned long)usb_state.unmounts,
                   (unsigned long)kbd_rate, (unsigned long)mouse_rate, (unsigned long)other_rate, usb_state.typed);
#endif
            p0 = p1, i0 = i1, n0 = n1, l0 = l1, f0 = f1, t0 = now;
        }
#if WITH_USB
        if (pointer_x != usb_state.x || pointer_y != usb_state.y) {
            pointer_hide();
            pointer_show(usb_state.x, usb_state.y);
        }                                           /* and round again at once: the bus wants attention */
#else
        sleep_ms(2);
#endif
    }
}
