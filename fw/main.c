/* BIOS C entry: called by crt0.S after POST, vector copy and .data/.bss setup. */
#include "bios.h"
#include "sd.h"
#include "fs.h"
#include "clock.h"

uint16_t post_rom_sum;
int console_serial = 1;             /* mirror the console to DUART A: only until the banner is out */

void putchar_both(int c)
{
    if (more_active && more_filter(c)) return;      /* the monitor's pause at each screenful */
    con_putc(c);
    if (!console_serial) return;
    if (c == '\n') serial_putc('\r');
    serial_putc(c);
}

/* What the machine says at power-on: its name and the RAM a program can have. A bad ROM
 * sum is the one thing worth a third line; everything else is in the monitor's `info`. */
void print_banner(void)
{
    kprintf("%s\n%uK RAM available\n", BOARD_NAME, (unsigned)(USER_SIZE / 1024));
    if (post_rom_sum != 0) kprintf("ROM BAD: type info\n");
}


void bios_main(void)
{
    /* LED1 only: C init (post.S left it that way; gpio_shadow was stored by crt0) */
    IO_INTEN = 0;
    inten_shadow = 0;
    serial_init();
    input_init();
    sd_hw_init();                       /* all six card lines released */
    fs_init();                          /* C: (flash) and D: (card), mounted on first use */
    SW_PAGE0_SET();
    video_page = 0;
    video_page1_mode = VIDEO_MODE_320;
    con_init((uint8_t *)FB_PAGE0_ADDR);
    audio_init();                           /* idle level into the AUDIO register, no stream */
    irq_init();
    serial_puts("\n");
    print_banner();
    gpio_clear(GPIO_LED0 | GPIO_LED1);
    /* The POST and the banner went to video and serial. From here on serial port A is
     * released (spec serial.console): the monitor, exceptions and programs print to video
     * only and read the keyboard only; a program claims the port through /dev/ttya or the
     * serial_putc/serial_getc syscalls. The RX interrupt keeps filling serial_rx_q. */
    console_serial = 0;
    /* crt0 continues into monitor_restart() */
}
