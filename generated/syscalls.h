/* Generated from spec/board.json by tools/gen.py -- DO NOT EDIT; edit the spec and run `make gen`. */
#ifndef SYSCALLS_H
#define SYSCALLS_H
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SYSCALL_TRAP 15

/* ---- ABI constants ---- */
#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR 2
#define O_CREAT 256
#define O_TRUNC 512
#define O_APPEND 1024
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#define ATTR_DIR 1
#define ATTR_READONLY 2
#define ATTR_HIDDEN 4
#define VIDEO_STD_NTSC 0
#define VIDEO_MODE_HIRES 1
#define VIDEO_MODE_MONO 2
#define VIDEO_MODE_320 0
#define VIDEO_MODE_640 3
#define E_NOENT -2
#define E_ACCES -13
#define E_FAULT -14
#define E_IO -5
#define E_NOEXEC -8
#define E_BADF -9
#define E_NOMEM -12
#define E_EXIST -17
#define E_NOTDIR -20
#define E_NODEV -19
#define E_ISDIR -21
#define E_INVAL -22
#define E_NFILE -23
#define E_NOSPC -28
#define E_ROFS -30
#define E_NAMETOOLONG -36
#define E_NOSYS -38
#define KEY_RELEASE 256
#define KEY_EXTENDED 512
#define KEY_REPEAT_DELAY 30
#define KEY_REPEAT_EVERY 3
#define KEY_REPEAT_MAX 255
#define AUDIO_BUF_MAX 512
#define AUDIO_NBUF 3
#define JOY_UP 1
#define JOY_DOWN 2
#define JOY_LEFT 4
#define JOY_RIGHT 8
#define JOY_FIRE 16
#define PADDLE_FULL 1023
#define PADDLE_A_VALID 1
#define PADDLE_B_VALID 2
#define MOUSE_LEFT 1
#define MOUSE_RIGHT 2
#define MOUSE_MIDDLE 4
#define MOUSE_WHEEL 1
#define MOUSE_OVERRUN 2
#define MOUSE_QUEUE 64
#define MOUSE_RATE 60
#define MOUSE_COUNTS_PER_MM 4

/* ---- ABI structures ---- */
struct video_info {
    uint32_t width;
    uint32_t height;
    uint32_t bpp;
    uint32_t bytes_per_line;
    uint32_t page_addr[2];
    uint32_t current_page;
    uint32_t standard;
};
struct mem_info {
    uint32_t user_start;
    uint32_t user_end;
    uint32_t user_end_without_fb1;
};
struct video_safe {
    uint32_t x;
    uint32_t y;
    uint32_t width;
    uint32_t height;
};
struct con_layout {
    uint32_t x;
    uint32_t y;
    uint32_t cell_width;
    uint32_t cell_height;
};
struct con_info {
    uint32_t cols;
    uint32_t rows;
    uint32_t cursor_x;
    uint32_t cursor_y;
};
struct dirent {
    char name[64];
    uint32_t size;
    uint32_t attr;
    uint32_t mtime;
};
struct paddles {
    uint32_t a;
    uint32_t b;
    uint32_t valid;
    uint32_t frame;
};
struct mouse {
    int32_t dx;
    int32_t dy;
    int32_t wheel;
    uint32_t buttons;
    uint32_t pressed;
    uint32_t released;
    uint32_t tick;
    uint32_t flags;
};

/* ---- syscall numbers ---- */
enum {
    SYS_exit = 0,
    SYS_putchar = 1,
    SYS_getchar = 2,
    SYS_pollchar = 3,
    SYS_puts = 4,
    SYS_serial_putc = 5,
    SYS_serial_getc = 6,
    SYS_ticks = 7,
    SYS_wait_vblank = 8,
    SYS_video_info = 9,
    SYS_video_set_page = 10,
    SYS_open = 11,
    SYS_close = 12,
    SYS_read = 13,
    SYS_write = 14,
    SYS_lseek = 15,
    SYS_opendir = 16,
    SYS_readdir = 17,
    SYS_closedir = 18,
    SYS_sd_read_block = 19,
    SYS_sd_write_block = 20,
    SYS_set_irq_handler = 21,
    SYS_mem_info = 22,
    SYS_con_set_cursor = 23,
    SYS_con_clear = 24,
    SYS_con_info = 25,
    SYS_exec = 26,
    SYS_key_event = 27,
    SYS_sleep_ms = 28,
    SYS_set_audio_cb = 29,
    SYS_audio_start = 30,
    SYS_audio_next = 31,
    SYS_audio_last = 32,
    SYS_unlink = 33,
    SYS_rename = 34,
    SYS_mkdir = 35,
    SYS_chdir = 36,
    SYS_getcwd = 37,
    SYS_time = 38,
    SYS_set_time = 39,
    SYS_joystick = 40,
    SYS_paddles = 41,
    SYS_video_safe = 42,
    SYS_set_video_safe = 43,
    SYS_con_layout = 44,
    SYS_video_mode = 45,
    SYS_audio_rec = 46,
    SYS_audio_rec_start = 47,
    SYS_audio_rec_count = 48,
    SYS_video_page_mode = 49,
    SYS_mouse = 50,
    SYS_mouse_next = 51,
    SYS_key_repeat = 52,
    SYS_COUNT = 53
};

/* ---- user-side prototypes (implemented by generated/syscall_stubs.S) ---- */
void sys_exit(int code); /* Terminate the program and return to the monitor. */
int sys_putchar(int c); /* Write a character to the video console. */
int sys_getchar(void); /* Blocking read of one character from the keyboard. */
int sys_pollchar(void); /* Non-blocking keyboard read; -1 if no character is available. */
int sys_puts(const char * s); /* Write a NUL-terminated string to the video console (no newline added). */
int sys_serial_putc(int c); /* Write a byte to serial port A (free for programs after the POST; see also /dev/ttya). */
int sys_serial_getc(void); /* Non-blocking read from serial port A's receive ring; -1 if none. */
uint32_t sys_ticks(void); /* Frames since boot (VBLANK counter, ~60 Hz). */
void sys_wait_vblank(void); /* Block until the next vertical blanking interval. */
int sys_video_info(struct video_info * info); /* Fill in framebuffer geometry, page addresses and current page, for the video mode in use: width 320, bpp 8 (a byte a pixel: hue, saturation, luminance) or, in the 640-wide mode, width 640, bpp 4 (a byte is two pixels of luminance, the high nibble on the left). bytes_per_line is 320 and height 240 in both. A program that writes the frame buffer either sets the mode it needs with sys_video_mode or reads this and works in what it finds; the mode can only change under a running program if the program changes it. */
int sys_video_set_page(int page); /* Select displayed framebuffer page (0 or 1); takes effect at next frame. */
int sys_open(int flags, const char * path); /* Open a file (path syntax and names: "filesystem"; O_* flags from the ABI; O_CREAT/O_TRUNC/O_APPEND values differ from newlib's, the SDK shim translates). Returns fd >= 3 or a negative error; fds 0..2 are the console. Paths starting with /dev/ open a device instead (serial.devices); /dev/ttya needs no card. */
int sys_close(int fd); /* Close a file. */
int sys_read(int fd, unsigned len, void * buf); /* Read up to len bytes. Returns count or negative error. fd 0 is the keyboard (blocks for the first byte, then returns what is queued); /dev/ttya behaves the same on the serial ring. The destination must be in user RAM, or inside a BIOS audio buffer the program currently holds (audio_start/audio_next) so a file can stream straight into it. */
int sys_write(int fd, unsigned len, const void * buf); /* Write len bytes. Returns count or negative error. fd 1 and 2 are the video console; a /dev/ttya descriptor sends raw bytes to serial port A. */
int sys_lseek(int fd, int offset, int whence); /* Reposition; returns new offset or negative error. */
int sys_opendir(const char * path); /* Open a directory ("" or "." is the current directory); returns handle or negative error. */
int sys_readdir(int handle, struct dirent * ent); /* Next entry; 1 if filled, 0 at end, negative error. dirent.name is the long name (the 8.3 name if there is no long one), mtime the modification time (seconds since 1970, 0 if none). */
int sys_closedir(int handle); /* Close a directory handle. */
int sys_sd_read_block(uint32_t lba, void * buf); /* Raw 512-byte block read. */
int sys_sd_write_block(uint32_t lba, const void * buf); /* Raw 512-byte block write. */
void * sys_set_irq_handler(int level, void * handler); /* Install a user interrupt handler for level 1..4 (called from the BIOS ISR in supervisor mode at that interrupt's own priority, so higher levels can still interrupt it); returns the previous one. NULL restores default. */
int sys_mem_info(struct mem_info * info); /* Report the user RAM region available to the program. */
int sys_con_set_cursor(int x, int y); /* Move the console text cursor. */
int sys_con_clear(void); /* Clear the console. */
int sys_con_info(struct con_info * info); /* Console columns, rows, cursor position. */
int sys_exec(const char * path, const char * args); /* Load and run another ELF executable (path syntax as for open; no search path) with argument string `args` (passed as given: no wildcard expansion; words split on blanks, double quotes group). Returns a negative error only if the file cannot be opened or does not fit user RAM, before any user memory is overwritten; otherwise the new program replaces the caller and its exit returns to the monitor. */
int sys_key_event(void); /* Next raw keyboard event: bit 8 = release, bits 7..0 = the key's code, bit 9 set for the keys of the second group (the arrows and the block above them, the right Ctrl and Alt, the keypad's Enter and /); -1 if none. The codes are those of PS/2 scan code set 2 (0x1C is A, 0x5A Enter, 0x275 the up arrow), which is what the machine's first keyboards sent; the BIOS now makes them from the USB keyboard's key numbers, so programs written for them need no change. A key held down comes again as presses, after half a second and then twenty times a second unless key_repeat has set it otherwise, with one release at the end. */
void sys_sleep_ms(uint32_t ms); /* Delay for approximately ms milliseconds. */
int sys_set_audio_cb(void * cb); /* Install a function called from the HSYNC interrupt once per video line (15.7 kHz) in supervisor mode; it takes over the AUDIO register (the buffer stream of audio_start/next/last is not serviced while a callback is installed, and audio_start fails while one is) and should write one sample per call. A write to AUDIO waits (up to 128 CPU clocks) if it arrives while the hardware counts out a pulse; the callback is entered in the stretch between two counts, so it should write the sample it worked out on the previous line as its first act and then work out the next. NULL disables. */
uint8_t * sys_audio_start(unsigned bufsize); /* Begin streaming samples to the AUDIO register, one byte per video line (15.7 kHz). The BIOS owns AUDIO_NBUF buffers of AUDIO_BUF_MAX bytes; bufsize (1..AUDIO_BUF_MAX) is how many bytes of each the program will fill and the hardware will play. Resets the stream (anything queued is dropped, the output goes to the idle level) and returns the first buffer to fill. Non-blocking. Returns NULL if bufsize is out of range or an audio callback is installed. The bytes are unsigned 8-bit samples, 128 = silence, written to AUDIO as they are (board revision 2; they were pulse-density patterns before). Playback starts at the first audio_next. The buffer is BIOS RAM below user RAM; sys_read may still write into it while the stream is open. */
uint8_t * sys_audio_next(const uint8_t * filled, int block); /* Hand the BIOS a buffer the program has filled (one obtained from audio_start or a previous audio_next) and get the next buffer to fill. Buffers play in the order handed in; the HSYNC interrupt is enabled while any are queued. If no buffer is free: block != 0 waits (interrupts enabled) until the one being played finishes, which paces the program to the audio rate; block == 0 returns NULL at once and the program retries later (the handed buffer is still accepted). filled == NULL hands nothing in and only tries to obtain a free buffer. Returns NULL also when the stream is not started, or when filled is not one of the BIOS buffers. */
int sys_audio_last(const uint8_t * filled, int block); /* Hand in the final buffer (filled may be NULL for none) and end the stream. block != 0 waits until everything queued has played; block == 0 returns at once and the queued buffers finish playing on their own. When the last byte has played the handler writes the idle level 0x80 and disables the HSYNC interrupt, so idle audio costs no CPU. Returns 0, or E_INVAL if the stream was not started. Exiting the program stops the stream at once instead: queued buffers are dropped, the idle level is written and the interrupt is disabled. */
int sys_unlink(const char * path); /* Delete a file or an empty directory. E_NOENT if missing, E_EXIST if the directory is not empty, E_ACCES if the entry is read-only. */
int sys_rename(const char * oldpath, const char * newpath); /* Rename or move a file or directory within one volume: `newpath` is resolved against the current directory of the volume `oldpath` is on (a drive letter in `newpath` is ignored), so give a directory in `newpath` to move the entry and a bare name to rename it in place when that volume's current directory is the one it lives in. E_EXIST if `newpath` exists. */
int sys_mkdir(const char * path); /* Create a directory. E_EXIST if the name is taken. */
int sys_chdir(const char * path); /* Change the current directory of a volume, or with a bare "X:" the current drive (DOS semantics: `chdir("D:/GAMES")` sets D:'s directory without switching to it). The setting is global and survives program exit. */
int sys_getcwd(unsigned len, char * buf); /* Current drive and directory as "X:/dir/sub" into buf (len bytes, NUL included). Returns the length, E_INVAL if len is 0 or it does not fit, E_NODEV if the current volume is not mounted. */
uint32_t sys_time(void); /* BIOS clock: seconds since 1970-01-01 00:00 local time; 0 if it has not been set since power-on ("filesystem" clock). */
int sys_set_time(uint32_t secs); /* Set the BIOS clock (seconds since 1970-01-01 00:00 local time). Used by the monitor's `date` command; a program may set it too. */
int sys_joystick(void); /* Joystick switches as a bit mask (JOY_UP, JOY_DOWN, JOY_LEFT, JOY_RIGHT, JOY_FIRE; 1 = pressed), read directly from the DUART input port. With paddles plugged in, left and right are the paddle buttons and up/down are the pot lines (meaningless). */
int sys_paddles(struct paddles * p); /* Paddle positions: a and b are 0..PADDLE_FULL (1023 = the nominal 12 ms full scale), valid has PADDLE_A_VALID/PADDLE_B_VALID for the lines that fell during the measured frame (clear: no paddle, or at the end stop; the value is then 1023), frame is the ticks value of the measurement. The first call switches measuring on (that call returns valid 0; data follows a frame later); p == NULL switches it off and leaves the capacitors discharged so up/down read as a joystick again. Off at program exit. */
int sys_video_safe(struct video_safe * safe); /* The part of the page the display shows (video.safe_area, as last set): x and y of its top left corner, width and height, in units of the 320 x 240 page (1/320 of the picture's width, 1/240 of its height) whatever the video mode. In the 320-wide mode those are pixels; the SDK's video_safe_pixels() gives pixels of the mode in use. Read it when the program starts; it changes only when someone changes the margins. */
int sys_set_video_safe(const struct video_safe * safe); /* Set the part of the page the display shows, in the units of video_safe. The console is laid out again inside it (whole cells, centred), the page is repainted from the console's copy of its text, and lines that no longer fit are cut off at the right and dropped from the top. E_INVAL, with nothing changed, if the rectangle leaves the page or is smaller than video.safe_area's min_width by min_height. This is what the monitor's `margin` command calls; the setting lasts until reset. */
int sys_con_layout(struct con_layout * layout); /* Where the console's cells are on the page: x and y of the top left pixel of cell (0, 0), and the width and height of a cell, in pixels of the video mode in use (6 x 10 in the 320-wide mode). With sys_con_info's columns and rows this is all a program needs to draw text of its own in the console's place, as the editor does. x is even. */
int sys_video_mode(int mode); /* Set the video mode and return the one that was on; a negative mode changes nothing and only asks. A mode is VIDEO_MODE_HIRES (640 pixels a line, four bits each, luminance only) and VIDEO_MODE_MONO (no colour burst and no chroma) added together: VIDEO_MODE_320 is 0, the colour mode the machine starts in, and VIDEO_MODE_640 is both, because 640-wide detail on a colour set turns to false colour. HIRES without MONO is allowed. The BIOS keeps the mode (GPIO is write-only and shared, so a program must not write GPIO.HIRES or GPIO.MONO itself). The console lays itself out for the new mode and repaints its text: 53 x 24 cells of 6 x 10 at 320, 80 x 24 cells of 8 x 10 at 640 (fewer with a margin set). The contents of the pages are not converted: the same bytes mean a different picture, so a program that draws clears or redraws after a change. When a program ends, the mode goes back to the one the monitor's `mode` command last set. E_INVAL for a mode with other bits. */
int sys_audio_rec(int on); /* Turn the AUDIO register to recording (on = 1) or back to playing (on = 0) and return what it was (0 or 1); a negative argument only asks. While it records, the audio output is silent and the register advances once a video line by the count of one conversion of the audio input (see the AUDIO register and audio_in). This call alone leaves the samples to the program, which takes them from a callback installed with set_audio_cb once recording is on: read IO_AUDIO, subtract the last reading modulo 256, and look the difference up in audio_in_sample[] (generated/audio_in.h). Most programs want audio_rec_start instead, which does that in the BIOS. Turning recording off (on = 0) also ends a recording begun with audio_rec_start. Returns E_INVAL, and changes nothing, if a stream of audio_start is open. The BIOS turns recording off when the program ends. */
int sys_audio_rec_start(uint8_t * buf, uint32_t size, int loop); /* Record from the audio input into the program's buffer: recording is turned on (as audio_rec(1)) and from then on the line interrupt stores one sample a video line (15.7 kHz), an unsigned byte with 128 for silence and line level for full scale, which is what the audio stream plays. The BIOS reads the AUDIO register after the line's conversion, takes the difference from its last reading and looks it up in audio_in_sample[]. loop = 0: the recording stops by itself when size bytes are stored. loop != 0: the buffer is a ring; after the last byte the next goes to the first, for as long as the recording runs, and the program must take the samples out before they are overwritten (audio_rec_count says how many have been stored in all, so the newest is at (count - 1) modulo size). The call returns when the first sample is due, one or two lines later; the reading before it, which has no reading before it to subtract, is thrown away. The handler takes about a third of the CPU while it records (irq_hsync.S has the count) and the audio output is silent. End it with audio_rec(0); the BIOS ends it when the program ends. Returns 0; E_INVAL if size is 0, a stream of audio_start is open or an audio callback is installed; E_FAULT if the buffer is not in the program's memory. A callback installed while it runs takes the line interrupt over and the recording stands still. */
uint32_t sys_audio_rec_count(void); /* The number of samples audio_rec_start's recording has stored since it began (it goes on counting past size when the buffer is a ring); 0 when there has been none. The count stays readable after the recording ends, until the next one begins. */
int sys_video_page_mode(int page); /* The video mode (VIDEO_MODE_* as in sys_video_mode) that the picture on a page was made for, so that a program which reads a page another program left knows whether its bytes are 320 pixels of hue, saturation and luminance or 640 of luminance. Page 0 is the console's, so its answer is the mode in use. For page 1 the BIOS remembers the mode in use at the last moment a program had page 1 on show: it is noted when sys_video_set_page(1) is called and when sys_video_mode is called while page 1 is on show. The BIOS's own return to the monitor's mode and to page 0, when a program ends or faults, does not change the note, and neither do the monitor's `mode` and `page` commands; it is VIDEO_MODE_320 from start-up until a program shows page 1. A program that draws on page 1 and never shows it leaves no note. E_INVAL for a page other than 0 or 1; E_NOSYS from a BIOS older than this call, which a caller takes as VIDEO_MODE_320. */
int sys_mouse(struct mouse * m); /* What the mouse has done since the program last asked, as one sum. The BIOS queues each report of the mouse that reaches it (MOUSE_QUEUE of them; the RP2354B, which the mouse is plugged into, sends at most MOUSE_RATE a second, one a frame, and none for a mouse at rest); this call takes every report that is waiting and adds them up: dx and dy are counts moved, right and down positive (about MOUSE_COUNTS_PER_MM counts to a millimeter of travel on the desk for a mouse of 100 counts to the inch, the old standard; many mice count several times finer); wheel is notches turned, toward the user positive; buttons is MOUSE_LEFT, MOUSE_RIGHT and MOUSE_MIDDLE as they are now (1 = held down); pressed and released are the buttons that went down and that came up among the reports taken, so a click that began and ended between two calls shows in both; tick is the sys_ticks value at which the newest report taken arrived, or the present one if there was none; flags has MOUSE_WHEEL if the mouse has a wheel and MOUSE_OVERRUN if the queue was full at some point (see mouse_next). Returns the number of reports added up, 0 if the mouse has not moved; E_NODEV, with the structure zeroed, if there is no mouse (none is plugged in, or the RP2354B has not yet found it: a mouse plugged in later is found by itself, so a program may go on asking); E_FAULT for a pointer outside the program's memory. The BIOS holds no pointer position: a program adds the counts to a position of its own, scaled to the video mode. The queue is emptied when a program starts, so nothing from before it ran is seen. A program that wants the path the mouse took, and where on it each button changed, takes the reports one at a time with mouse_next. */
int sys_mouse_next(struct mouse * m); /* The oldest report still in the mouse's queue, by itself, in the same structure as sys_mouse: dx, dy and wheel of that report, buttons as they were after it, pressed and released the buttons it changed, tick the sys_ticks value when it arrived. Returns 1 with the report, 0 if none is waiting (the structure then holds zeros and the present buttons), E_NODEV and E_FAULT as sys_mouse. Call it until it returns 0 and act on each report in turn: a drawing program gets a line through every point the mouse reported, with each press and release at its own place, even when one pass of its loop took several frames. The queue holds MOUSE_QUEUE reports, about a second of steady movement. When it is full the BIOS adds each new report into the newest entry and marks that entry MOUSE_OVERRUN in flags: the total movement and the button changes are still right and only the detail of the path within that entry is lost. sys_mouse and sys_mouse_next take from the same queue and may be mixed. */
int sys_key_repeat(int delay, int every); /* Set how a held key repeats, and read how it did. delay is the number of frames (sixtieths of a second) a key is held before it first repeats, 1 to KEY_REPEAT_MAX, or 0 for no repeat at all; every is the number of frames from one repeat to the next, 1 to KEY_REPEAT_MAX. A negative value leaves that one as it is, so sys_key_repeat(-1, -1) only reads. Returns the setting from before the call as delay * 256 + every, or E_INVAL, with nothing changed, if either value is above KEY_REPEAT_MAX or every is 0. The setting is the BIOS's and is for the whole machine: it stays when the program ends, for the monitor and every program after, until the reset button or the power switch puts back KEY_REPEAT_DELAY and KEY_REPEAT_EVERY (half a second, then twenty a second). A key that is repeating when the call is made takes the new interval after its next repeat. A program that changes the setting for its own use (a game that wants no repeat) puts the old one back before it ends; the `keyrate` program is the way to change it from the keyboard or from AUTOEXEC.CMD. */

#ifdef __cplusplus
}
#endif

#endif /* SYSCALLS_H */
