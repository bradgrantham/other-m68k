/* audio.c: audio sample streaming by buffer hand-off (spec rev 6).
 *
 * The BIOS owns AUDIO_NBUF buffers of AUDIO_BUF_MAX bytes. The program gets one from
 * audio_start, fills it with unsigned 8-bit samples (128 is silence; board revision 2 plays the
 * byte as a pulse width, so there is nothing to encode), hands it in with audio_next and gets the next free one back, blocking
 * if asked until the level-4 handler has finished a buffer: that paces the program to the
 * line rate. audio_last hands in the final buffer and, if asked, waits for the end.
 *
 * Producer (syscall, user context) and consumer (irq_hsync.S) share a 4-slot FIFO of buffer
 * indices: the producer appends at tail, the consumer plays fifo[head] and advances head
 * when the buffer is done. Only the producer writes tail/fifo, only the consumer writes head;
 * play/end are written by the consumer, and by the producer only while nothing is playing,
 * with interrupts masked. The BIOS does no per-sample work outside the handler.
 *
 * Two level-4 handlers exist (irq_hsync.S): the fast one (no callback, no level-4 hook)
 * and the slow one, which calls audio_isr_service() below and the hooks; audio_update_mode
 * points autovector 28 at the right one, so the fast path has no mode test.
 *
 * Recording (board revision 2, audio_rec_start) is the same thing the other way: a third
 * handler, irq_hsync_rec, reads the AUDIO register once a line and stores a sample in the
 * program's own buffer, which may be a ring. There is no hand-off: the program asks how
 * many samples have been stored (audio_rec_count) and takes them from its buffer.
 *
 * Under HOST_TEST the register write and read, the INTEN update, the vector switch and the
 * blocking wait are routed to the test. */
#include "bios.h"
#include "audio.h"

struct audio_state audio_state;
struct audio_rec audio_rec_state;
#define rec audio_rec_state

#ifndef HOST_TEST                                   /* offsets for irq_hsync.S: 32-bit pointers */
_Static_assert(__builtin_offsetof(struct audio_state, buf) == AUD_BUF, "AUD_BUF");
_Static_assert(__builtin_offsetof(struct audio_state, play) == AUD_PLAY, "AUD_PLAY");
_Static_assert(__builtin_offsetof(struct audio_state, end) == AUD_END, "AUD_END");
_Static_assert(__builtin_offsetof(struct audio_state, bufsize) == AUD_BUFSIZE, "AUD_BUFSIZE");
_Static_assert(__builtin_offsetof(struct audio_state, head) == AUD_HEAD, "AUD_HEAD");
_Static_assert(__builtin_offsetof(struct audio_state, tail) == AUD_TAIL, "AUD_TAIL");
_Static_assert(__builtin_offsetof(struct audio_state, ending) == AUD_ENDING, "AUD_ENDING");
_Static_assert(__builtin_offsetof(struct audio_state, started) == AUD_STARTED, "AUD_STARTED");
_Static_assert(__builtin_offsetof(struct audio_state, fifo) == AUD_FIFO, "AUD_FIFO");
_Static_assert(__builtin_offsetof(struct audio_state, owned) == AUD_OWNED, "AUD_OWNED");
_Static_assert(AUDIO_NBUF * AUDIO_BUF_MAX == AUD_PLAY, "buffers must fill the front of the struct");
_Static_assert(AUDIO_NBUF <= AUD_FIFO_MASK, "the FIFO needs one spare slot");
_Static_assert(__builtin_offsetof(struct audio_rec, ptr) == REC_PTR, "REC_PTR");
_Static_assert(__builtin_offsetof(struct audio_rec, end) == REC_END, "REC_END");
_Static_assert(__builtin_offsetof(struct audio_rec, base) == REC_BASE, "REC_BASE");
_Static_assert(__builtin_offsetof(struct audio_rec, laps) == REC_LAPS, "REC_LAPS");
_Static_assert(__builtin_offsetof(struct audio_rec, last) == REC_LAST, "REC_LAST");
_Static_assert(__builtin_offsetof(struct audio_rec, loop) == REC_LOOP, "REC_LOOP");
_Static_assert(__builtin_offsetof(struct audio_rec, done) == REC_DONE, "REC_DONE");
#endif

/* which level-4 handler: VECTOR_SET's argument */
enum { MODE_PLAY, MODE_SLOW, MODE_REC };

#ifdef HOST_TEST
void host_audio_out(uint8_t sample);
void host_inten_update(void);
void host_vector_set(int mode);
void host_audio_wait(void);
void host_audctl_out(uint16_t v);
uint8_t host_audio_in(void);
#include "audio_in.h"                               /* audio_in_sample[] */
#define AUDIO_OUT(p)   host_audio_out((uint8_t)(p))
#define AUDIO_IN()     host_audio_in()
#define AUDCTL_OUT(v)  host_audctl_out((uint16_t)(v))
#define INTEN_UPDATE() host_inten_update()
#define VECTOR_SET(m)  host_vector_set(m)
#define VECTOR_IS_BIOS() 1
#define WAIT()         host_audio_wait()
#define IRQ_OFF()      0
#define IRQ_ON(sr)     ((void)(sr))
#else
extern void irq_hsync_fast(void), irq_hsync_slow(void), irq_hsync_rec(void);
extern const uint8_t audio_in_sample[256];          /* irq_hsync.S: the count -> sample table of generated/audio_in.inc */
#define AUDIO_OUT(p)   (IO_AUDIO = (uint16_t)(p))
#define AUDIO_IN()     ((uint8_t)IO_AUDIO)
#define AUDCTL_OUT(v)  (IO_AUDCTL = (uint16_t)(v))
#define INTEN_UPDATE() irq_update_inten()
#define VECTOR_SET(m)  (*(volatile uint32_t *)IRQ_HSYNC_VECTOR_ADDR = \
                            (uint32_t)((m) == MODE_SLOW ? irq_hsync_slow : (m) == MODE_REC ? irq_hsync_rec : irq_hsync_fast))
#define VECTOR_IS_BIOS() (*(volatile uint32_t *)IRQ_HSYNC_VECTOR_ADDR == (uint32_t)irq_hsync_fast || \
                          *(volatile uint32_t *)IRQ_HSYNC_VECTOR_ADDR == (uint32_t)irq_hsync_slow || \
                          *(volatile uint32_t *)IRQ_HSYNC_VECTOR_ADDR == (uint32_t)irq_hsync_rec)
#define WAIT()         ((void)0)
#define IRQ_OFF()      irq_disable()
#define IRQ_ON(sr)     irq_restore(sr)
#endif

static void reset_state(void)
{
    audio_state.play = 0;
    audio_state.end = 0;
    audio_state.head = audio_state.tail = 0;
    audio_state.ending = 0;
    audio_state.started = 0;
    audio_state.owned = AUD_NONE;
}

void audio_init(void)
{
    reset_state();
    audio_state.bufsize = AUDIO_BUF_MAX;
    AUDIO_OUT(AUDIO_IDLE_SAMPLE);
}

/* The AUDIO register plays or records (AUDCTL.REC, write-only, so the state is kept here). */
static uint8_t recording;
static uint32_t rec_final;              /* what audio_rec_count says once a recording has been ended */

static uint32_t rec_size(void)
{
    return (uint32_t)(rec.end - rec.base);
}

/* Samples stored since audio_rec_start: while it runs, the laps of the ring and where the
 * handler is in it.
 *
 * Interrupts are masked here, and in rec_arm, for as short a time as will do. The handler
 * must read the register between one line's conversion and the next, so while a recording
 * runs nothing may keep the line interrupt out for more than about 700 clocks (a line is
 * 912): the multiplication below is outside the masked part for that reason. */
uint32_t audio_rec_count(void)
{
    uint16_t sr = IRQ_OFF();
    uint8_t *p = rec.ptr;
    uint32_t laps = rec.laps;
    int done = rec.done;
    IRQ_ON(sr);
    return p ? laps * rec_size() + (uint32_t)(p - rec.base) : done ? rec_size() : rec_final;
}

/* End a recording into a buffer, keeping its count. */
static void rec_off(void)
{
    uint32_t n = audio_rec_count();
    uint16_t sr = IRQ_OFF();
    rec.ptr = 0;
    rec.done = 0;
    rec_final = n;
    INTEN_UPDATE();
    IRQ_ON(sr);
}

/* Begin at the start of the buffer. Only when nothing is being stored (the first time, or a
 * buffer that filled) do the vector and INTEN want setting, which takes most of a line. */
static void rec_arm(uint8_t *buf, uint32_t size, int loop)
{
    uint16_t sr = IRQ_OFF();
    int idle = !rec.ptr;
    rec.base = buf;
    rec.end = buf + size;
    rec.loop = loop != 0;
    rec.laps = 0;
    rec.done = 0;
    rec_final = 0;
    rec.ptr = buf;
    if (idle) INTEN_UPDATE();                       /* ptr != 0: the recording handler, INTEN.HSYNC on */
    IRQ_ON(sr);
}

/* sys_audio_rec_start: record into the program's buffer, one sample a line, until it is full
 * or, if it is a ring, until audio_rec(0). The first reading of the register has no reading
 * before it to subtract, and it may fall inside a conversion (the interrupt that brings it
 * can be one left pending from before); the second is taken as every later one is. So the
 * handler first runs two lines into a ring of its own, and only then is pointed at the
 * program's buffer: what the program gets starts with a whole conversion. */
int audio_rec_start(uint8_t *buf, uint32_t size, int loop)
{
    if (!buf || !size || audio_state.started || audio_cb) return E_INVAL;
    rec_off();
    recording = 1;
    AUDCTL_OUT(AUDCTL_REC);
    static uint8_t scratch[4];
    rec_arm(scratch, sizeof scratch, 1);
    while (audio_rec_count() < 2) WAIT();           /* interrupts are enabled: two or three lines */
    rec_arm(buf, size, loop);
    return 0;
}

/* `info hw`: a few samples of the input, their lowest and highest. With nothing plugged in
 * both are near 128; 255 means the comparator never answered and 0 that it answered at once.
 * E_INVAL if something is playing or recording. */
int audio_in_probe(uint8_t *lo, uint8_t *hi)
{
    static uint8_t probe[32];
    if (recording) return E_INVAL;
    int rc = audio_rec_start(probe, sizeof probe, 0);
    if (rc) return rc;
    while (audio_rec_count() < sizeof probe) WAIT();
    audio_rec(0);
    *lo = *hi = probe[0];
    for (unsigned i = 1; i < sizeof probe; i++) {
        if (probe[i] < *lo) *lo = probe[i];
        if (probe[i] > *hi) *hi = probe[i];
    }
    return 0;
}

/* sys_audio_rec: recording on or off, returning what it was; a negative `on` only asks.
 * Recording is refused while a stream is open: the stream's handler writes AUDIO every
 * line, which a recording must not have. With this call alone the program takes the samples
 * itself, from an audio callback (the callback owns AUDIO, so the BIOS writes nothing while
 * one is set); audio_rec_start has the BIOS take them. Off ends that recording too. */
int audio_rec(int on)
{
    int was = recording;
    if (on < 0) return was;
    if (audio_state.started) return E_INVAL;
    if (!on) rec_off();
    recording = on ? 1 : 0;
    AUDCTL_OUT(recording ? AUDCTL_REC : 0);
    if (!recording) AUDIO_OUT(AUDIO_IDLE_SAMPLE);       /* the register held a count: back to silence */
    return was;
}

void audio_stop(void)
{
    uint16_t sr = IRQ_OFF();
    reset_state();
    rec.ptr = 0;
    rec.done = 0;
    rec_final = 0;
    IRQ_ON(sr);
    if (recording) { recording = 0; AUDCTL_OUT(0); }
    AUDIO_OUT(AUDIO_IDLE_SAMPLE);
    INTEN_UPDATE();
}

int audio_active(void)
{
    return audio_state.play != 0 || rec.ptr != 0;
}

/* The slow handler while a callback or a level-4 hook is installed; otherwise the recording
 * handler while a recording runs, and the playing one the rest of the time. */
static int mode(void)
{
    return (audio_cb || irq_user_hook[IRQ_HSYNC_LEVEL]) ? MODE_SLOW : rec.ptr ? MODE_REC : MODE_PLAY;
}

/* Called from irq_update_inten with interrupts masked. The slow handler is needed while a
 * callback or a level-4 hook is installed. A vector 28 that points anywhere else belongs to
 * the program (it replaced the level-4 vector itself) and is left alone; audio_reset_vector
 * (program exit) puts the BIOS handler back unconditionally. */
void audio_update_mode(void)
{
    if (VECTOR_IS_BIOS()) VECTOR_SET(mode());
}

void audio_reset_vector(void)
{
    VECTOR_SET(mode());
}

/* sys_read may fill a BIOS audio buffer directly (spec rev 8): the whole range must lie in
 * the AUDIO_NBUF buffers at the front of audio_state and a stream must be open, so a
 * program cannot use a stale pointer to scribble on the BIOS between streams. */
int audio_buf_range_ok(const void *p, uint32_t len)
{
    uintptr_t a = (uintptr_t)p, b0 = (uintptr_t)&audio_state.buf[0][0];
    return audio_state.started && a >= b0 && a - b0 < AUDIO_NBUF * AUDIO_BUF_MAX &&
           len <= AUDIO_NBUF * AUDIO_BUF_MAX - (a - b0);
}

uint8_t *audio_start(unsigned bufsize)
{
    if (bufsize == 0 || bufsize > AUDIO_BUF_MAX || audio_cb) return 0;
    audio_stop();
    audio_state.bufsize = bufsize;
    audio_state.started = 1;
    audio_state.owned = 0;
    return audio_state.buf[0];
}

/* Index of a BIOS buffer, or -1. */
static int buf_index(const uint8_t *p)
{
    for (int i = 0; i < AUDIO_NBUF; i++)
        if (p == audio_state.buf[i]) return i;
    return -1;
}

static unsigned queued(void)
{
    return (uint8_t)(audio_state.tail - audio_state.head);
}

/* Append the program's buffer to the FIFO; start it at once if nothing is playing. */
static void enqueue(int idx)
{
    audio_state.fifo[audio_state.tail & AUD_FIFO_MASK] = (uint8_t)idx;
    audio_state.tail++;                            /* publish */
    audio_state.owned = AUD_NONE;
    uint16_t sr = IRQ_OFF();
    if (!audio_state.play) {
        audio_state.play = audio_state.buf[idx];
        audio_state.end = audio_state.buf[idx] + audio_state.bufsize;
        INTEN_UPDATE();                            /* play != 0 now: INTEN.HSYNC goes on */
    }
    IRQ_ON(sr);
}

/* A buffer that is neither queued nor owned by the program, or -1. A buffer leaves the
 * FIFO window when the handler advances head past it. */
static int free_buffer(void)
{
    if (audio_state.owned != AUD_NONE) return -1;
    if (queued() >= AUDIO_NBUF) return -1;
    for (int i = 0; i < AUDIO_NBUF; i++) {
        int busy = 0;
        for (uint8_t s = audio_state.head; s != audio_state.tail; s++)
            if (audio_state.fifo[s & AUD_FIFO_MASK] == i) busy = 1;
        if (!busy) return i;
    }
    return -1;
}

uint8_t *audio_next(const uint8_t *filled, int block)
{
    if (!audio_state.started || audio_state.ending) return 0;
    if (filled) {
        int idx = buf_index(filled);
        if (idx < 0 || idx != audio_state.owned) return 0;
        enqueue(idx);
    }
    int idx;
    while ((idx = free_buffer()) < 0) {
        if (!block || !audio_state.started) return 0;
        WAIT();                                    /* interrupts are enabled: the handler frees one */
    }
    audio_state.owned = (uint8_t)idx;
    return audio_state.buf[idx];
}

int audio_last(const uint8_t *filled, int block)
{
    if (!audio_state.started) return E_INVAL;
    if (filled) {
        int idx = buf_index(filled);
        if (idx >= 0 && idx == audio_state.owned) enqueue(idx);
    }
    audio_state.owned = AUD_NONE;
    uint16_t sr = IRQ_OFF();
    audio_state.ending = 1;
    if (!audio_state.play) {                       /* nothing queued at all: finish here */
        audio_state.started = 0;
        AUDIO_OUT(AUDIO_IDLE_SAMPLE);
    }
    IRQ_ON(sr);
    if (block)
        while (audio_state.started) WAIT();
    return 0;
}

/* One line of the player, in C: the slow handler calls this when no callback is installed
 * (the asm fast path does the same thing). At the end of a buffer: release it, take the
 * next, or go idle (idle level only when the stream is ending; an underrun just holds
 * the last sample). INTEN.HSYNC is recomputed through irq_update_inten, which keeps it on
 * for a level-4 hook. */
void audio_isr_service(void)
{
    uint8_t *p = rec.ptr;
    if (p) {                                        /* recording: the C twin of irq_hsync_rec */
        uint8_t now = AUDIO_IN();
        *p++ = audio_in_sample[(uint8_t)(now - rec.last)];
        rec.last = now;
        if (p == rec.end) {
            if (rec.loop) { p = rec.base; rec.laps++; }
            else { rec.done = 1; rec.ptr = 0; INTEN_UPDATE(); return; }
        }
        rec.ptr = p;
        return;
    }
    p = audio_state.play;
    if (!p) return;
    AUDIO_OUT(*p++);
    if (p != audio_state.end) { audio_state.play = p; return; }
    uint8_t h = (uint8_t)(audio_state.head + 1);
    audio_state.head = h;
    if (h != audio_state.tail) {
        int idx = audio_state.fifo[h & AUD_FIFO_MASK];
        audio_state.play = audio_state.buf[idx];
        audio_state.end = audio_state.buf[idx] + audio_state.bufsize;
        return;
    }
    audio_state.play = 0;
    if (audio_state.ending) {
        AUDIO_OUT(AUDIO_IDLE_SAMPLE);
        audio_state.started = 0;
    }
    INTEN_UPDATE();
}
