/* other-m68k BIOS: shared declarations. Hardware constants come from generated/hw.h. */
#ifndef BIOS_H
#define BIOS_H

#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include "hw.h"
#include "duart.h"
#include "syscalls.h"
#include "link.h"
#include "bios_syscalls.h"
#include "audio.h"

#ifndef FW_VERSION
#define FW_VERSION "dev"
#endif

#ifdef HOST_TEST
#include <string.h>
#endif

/* Everything the BIOS declares has C linkage, so a C++ source can include this header. */
#ifdef __cplusplus
extern "C" {
#endif

#ifndef HOST_TEST
/* string.c / memops.S */
void *memcpy(void *dst, const void *src, size_t n);
void *memmove(void *dst, const void *src, size_t n);
void *memset(void *dst, int c, size_t n);
int memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);
int strcmp(const char *a, const char *b);
int strncmp(const char *a, const char *b, size_t n);
char *strchr(const char *s, int c);
char *strcpy(char *dst, const char *src);
#endif

/* ---- printf.c (freestanding, no floating point) ---- */
typedef void (*fmt_out_fn)(void *ctx, char c);
int kvformat(fmt_out_fn out, void *ctx, const char *fmt, va_list ap);
int ksnprintf(char *buf, size_t size, const char *fmt, ...);
int kvsnprintf(char *buf, size_t size, const char *fmt, va_list ap);
int kprintf(const char *fmt, ...);      /* to the console (video + serial) */

/* ---- queue.c: single-producer single-consumer byte ring ---- */
struct queue {
    uint8_t *buf;
    uint16_t size;          /* power of two */
    volatile uint16_t head; /* producer writes */
    volatile uint16_t tail; /* consumer writes */
};
void queue_init(struct queue *q, uint8_t *buf, uint16_t size);
int queue_put(struct queue *q, uint8_t c);  /* 0 ok, -1 full */
int queue_get(struct queue *q);             /* byte or -1 */
int queue_empty(const struct queue *q);
int queue_count(const struct queue *q);
int queue_contains(const struct queue *q, uint8_t c);

/* ---- srec.c: Motorola S-record line parser ---- */
struct srec_state {
    void (*store)(void *ctx, uint32_t addr, const uint8_t *data, int n);
    void *ctx;
    uint32_t records;       /* data records accepted */
    uint32_t bytes;
    uint32_t errors;        /* lines rejected (bad checksum/length/char) */
    uint32_t min_addr, max_addr; /* inclusive range of stored data */
    uint32_t entry;         /* from S7/S8/S9 */
    uint8_t have_entry;
    uint8_t have_data;
    uint8_t done;           /* S7/S8/S9 seen */
};
void srec_init(struct srec_state *s,
               void (*store)(void *, uint32_t, const uint8_t *, int), void *ctx);
/* 0 = data/header record ok, 1 = termination record (s->done), -1 = bad line */
int srec_line(struct srec_state *s, const char *line);

/* ---- hexdump.c ---- */
#define HEXDUMP_BYTES_PER_LINE 8
/* Formats "aaaaaa xx xx .. cccccccc" for n <= 8 bytes into out (>= 40 chars). */
void hexdump_line(char *out, uint32_t addr, const uint8_t *data, int n);

/* ---- keys.c: key numbers -> key codes -> characters and raw events; the repeat (pure) ---- */
void keys_init(void);
void key_usage(uint8_t usage, int down);    /* a key by its USB usage number (a KEY message) */
void key_code(uint16_t code, int down);     /* a key by the machine's code (set 2 number | KEY_EXTENDED) */
void keys_service(void);                    /* once a frame, from the VBLANK interrupt: the repeat of a held key */
void keys_release_all(void);                /* the keyboard went away */
uint8_t keys_leds(void);                    /* LINK_LED_* as they should be now */
int keys_repeat(int delay, int every);      /* sys_key_repeat */
/* Sinks, provided by input.c (or the host test). */
void input_kbd_push(uint8_t ascii);
void input_key_event_push(uint16_t ev);

/* ---- link.c: the messages from the RP2354B (keyboard and mouse), and the commands to it ---- */
void link_init(void);
void link_byte(uint8_t b);                  /* a good byte from LINKDATA (irq_link) */
void link_rx_error(void);                   /* one with a wrong parity or stop bit */
int link_parity_ok(uint16_t linkdata);      /* odd parity over LINKDATA bits 8..0 */
void link_service(void);                    /* once a frame, from the VBLANK interrupt */
void link_leds(uint8_t leds);               /* set the keyboard's lights (LINK_LED_*) */
void link_wait_keyboard(void);              /* before the first prompt: let a keyboard be found, for ESC held in the POST */
int link_answered(void);                    /* the RP2354B has sent a STATUS since start-up */
int link_version(void);                     /* its firmware's version, from that STATUS */
int link_keyboard(void);                    /* it has a keyboard */
extern uint32_t link_errors, link_messages, link_dropped;
/* Provided by irq.c (or the host test): the two writes the RP2354B hears. */
void link_send(uint8_t b);                  /* a command byte, written to LINKDATA */
void link_gpio_again(void);                 /* GPIO written again from its shadow */

/* ---- mouse.c: the queue of the mouse's reports ---- */
void mouse_init(void);
void mouse_report(int dx, int dy, int dz, uint8_t buttons);     /* a MOUSE message (link.c) */
void mouse_attach(int there, int wheel);    /* from a STATUS message */
void mouse_flush(void);                 /* empty the queue of reports */
int mouse_take(struct mouse *m, int all);   /* sys_mouse (all) and sys_mouse_next; the count taken or E_NODEV */
int mouse_present(void);
int mouse_has_wheel(void);
extern uint32_t mouse_reports, mouse_overruns;

/* ---- console.c: text on a page, 53x24 in a 6x10 font at 320 wide, 80x24 in an 8x10 font at 640 ---- */
#define CON_FONT_W 6
#define CON_FONT_H 10
#define CON_HIRES_FONT_W 8
#define CON_MAX_COLS (VIDEO_HIRES_WIDTH / CON_HIRES_FONT_W)     /* 80 x 24: the whole page, 640 wide */
#define CON_MAX_ROWS (VIDEO_HEIGHT / CON_FONT_H)
#define CON_COLS con_cols()             /* the cells in use: fewer when the display hides an edge (con_set_safe) */
#define CON_ROWS con_rows()
int con_cols(void);
int con_rows(void);
void con_get_safe(struct video_safe *r);         /* the part of the page the display shows */
int con_set_safe(const struct video_safe *r);    /* 0, or -1 for a rectangle off the page or too small */
void con_get_layout(struct con_layout *l);       /* where cell (0, 0) is, and the size of a cell */
void con_set_hires(int on);                      /* the video mode became 640 wide, or 320 */
void con_init(uint8_t *fb);
void con_clear(void);
void con_putc(int c);
void con_puts(const char *s);
void con_set_cursor(int x, int y);
void con_get_cursor(int *x, int *y);
void con_set_colors(uint8_t fg, uint8_t bg);
void con_cursor_show(int on);   /* draw/erase the block cursor */
extern uint8_t *con_fb;

/* ---- serial.c / duart.S ---- */
extern uint16_t gpio_shadow;            /* image of the write-only IO_GPIO; every write goes through here */
void serial_init(void);                 /* DUART was programmed by _start; this enables the RX interrupt */
void serial_putc(int c);                /* raw byte, no CR/LF translation; polls SRA.TXRDY */
void serial_puts(const char *s);        /* '\n' -> "\r\n" */
int serial_getc(void);                  /* -1 if none */
void gpio_write(uint16_t v);
void gpio_set(uint16_t bits);
void gpio_clear(uint16_t bits);
void led_set(int n, int on);
void delay_loops(uint32_t n);           /* duart.S: 18 clocks each */
void delay_us(uint32_t us);

/* ---- input.c ---- */
void input_init(void);
int input_pollchar(void);
int input_has_esc(void);        /* an ESC is waiting in the keyboard queue (type-ahead kept) */
void input_flush(void);         /* drop everything typed ahead */               /* keyboard; -1 if none (serial is not console input) */
int input_getchar(void);                /* blocking */
int input_key_event(void);              /* -1 if none */
extern struct queue serial_rx_q;
extern uint32_t serial_rx_overruns;

/* ---- irq.c ---- */
typedef void (*irq_hook_fn)(void);
extern volatile uint32_t ticks;
extern volatile uint32_t ticks_per_sec;
extern irq_hook_fn irq_user_hook[8];    /* indexed by level 1..4 */
extern irq_hook_fn audio_cb;
extern uint16_t inten_shadow;         /* last value written to the write-only INTEN */
void irq_init(void);
void irq_reset_user(void);              /* drop user hooks, default INTEN */
void irq_update_inten(void);
uint16_t irq_disable(void);             /* crt0.S */
void irq_restore(uint16_t sr);
uint16_t irq_block_link(void);          /* crt0.S: raise the mask to level 2 (the link's); returns the old SR for irq_restore */
void irq_vblank(void);
void irq_link(void);
void irq_duart(void);
void irq_hsync(void);                   /* irq_hsync.S */

/* ---- exception.c ---- */
struct exc_frame {
    uint32_t d[8];          /* 0  */
    uint32_t a[7];          /* 32 */
    uint32_t ssp;           /* 60 */
    uint32_t usp;           /* 64 */
    uint32_t pc;            /* 68 */
    uint32_t fault_addr;    /* 72 */
    uint16_t sr;            /* 76 */
    uint16_t vector;        /* 78 */
    uint16_t fc;            /* 80 */
    uint16_t ir;            /* 82 */
    uint16_t group0;        /* 84 */
    uint16_t valid;         /* 86: set once an exception has been recorded */
};
extern struct exc_frame exc;
void exception_entry(void);
void exception_print_regs(void);
const char *exception_name(int vector);

/* ---- syscall.c ---- */
struct trap_frame { uint32_t d0, d1, d2, d3, a0, a1; };
void syscall_dispatch(struct trap_frame *f);
void user_cleanup(void);                /* restore BIOS state after a user program */
extern uint32_t video_standard;         /* VIDEO_STD_NTSC, the only one */
extern uint32_t video_page;             /* displayed page */
extern uint32_t video_mode;             /* VIDEO_MODE_HIRES | VIDEO_MODE_MONO in use */
extern uint32_t video_mode_shell;       /* the mode the monitor's `mode` set: put back when a program ends */
extern uint32_t video_page1_mode;       /* the mode in use when a program last had page 1 on show (sys_video_page_mode) */
int video_set_mode(int mode);           /* GPIO and the console; 0 or E_INVAL */
int video_show_page(int page);          /* the page on show; 0 or E_INVAL. Leaves video_page1_mode alone */

/* ---- monitor.c ---- */
void monitor_main(void) __attribute__((noreturn));
void monitor_restart(void) __attribute__((noreturn));    /* crt0.S */
void run_user(uint32_t pc, uint32_t usp) __attribute__((noreturn)); /* crt0.S; see exec.c user_launch */
void cpu_reset(void) __attribute__((noreturn));          /* crt0.S */
void cpu_reboot(void) __attribute__((noreturn));         /* crt0.S: jump through the reset vectors in the flash */
extern uint32_t last_entry;             /* default address for `go` */

/* ---- sd.c / fs.c / elf.c / exec.c: see sd.h, fs.h, elf.h, exec.h ---- */

/* ---- main.c ---- */
extern uint16_t post_rom_sum;           /* 16-bit word sum from POST (0 = good) */
void bios_main(void);
void print_banner(void);             /* power-on: name, available RAM */
void putchar_both(int c);               /* console, plus serial while console_serial is set */
extern int more_active;                 /* monitor.c: a listing command is printing */
int more_filter(int c);                 /* 1 = do not print c (the user stopped the listing) */
extern int console_serial;              /* 1 during POST/banner, 0 after: serial A belongs to programs */

#ifdef __cplusplus
}
#endif

#endif
