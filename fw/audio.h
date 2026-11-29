/* audio.h: audio sample streaming by buffer hand-off, shared by audio.c (C) and irq_hsync.S
 * (asm). Spec rev 6: audio_start / audio_next / audio_last. */
#ifndef AUDIO_H
#define AUDIO_H

/* struct audio_state layout (checked by static asserts in audio.c). The buffers come first
 * so that buffer i starts at audio_state + i * AUDIO_BUF_MAX. */
#define AUD_BUF         0               /* uint8_t buf[AUDIO_NBUF][AUDIO_BUF_MAX]: samples */
#define AUD_PLAY        1536            /* uint8_t *: next byte to write, 0 when nothing is playing */
#define AUD_END         1540            /* uint8_t *: end of the playing buffer */
#define AUD_BUFSIZE     1544            /* uint32_t: bytes played per buffer (1..AUDIO_BUF_MAX) */
#define AUD_HEAD        1548            /* uint8_t: FIFO slot of the playing buffer (consumer, free running) */
#define AUD_TAIL        1549            /* uint8_t: FIFO slot to append to (producer, free running) */
#define AUD_ENDING      1550            /* uint8_t: audio_last was called: finish and go idle */
#define AUD_STARTED     1551            /* uint8_t: stream open (cleared by the handler when it ends) */
#define AUD_FIFO        1552            /* uint8_t fifo[4]: buffer indices in play order */
#define AUD_OWNED       1556            /* uint8_t: buffer handed to the program, or AUD_NONE */
#define AUD_FIFO_MASK   3
#define AUD_NONE        0xFF
#define AUDIO_IDLE_SAMPLE 0x80          /* the silence level: mid-scale */

/* struct audio_rec layout: a recording into the program's buffer (audio_rec_start) */
#define REC_PTR         0               /* uint8_t *: where the next sample goes, 0 when nothing records */
#define REC_END         4               /* uint8_t *: end of the buffer */
#define REC_BASE        8               /* uint8_t *: its start */
#define REC_LAPS        12              /* uint32_t: times the ring has been filled */
#define REC_LAST        16              /* uint8_t: the AUDIO register at the last reading */
#define REC_LOOP        17              /* uint8_t: the buffer is a ring */
#define REC_DONE        18              /* uint8_t: a buffer that is not a ring is full */

#ifndef __ASSEMBLER__
#include <stdint.h>
#include "syscalls.h"                   /* AUDIO_NBUF, AUDIO_BUF_MAX */

#ifdef __cplusplus
extern "C" {
#endif
struct audio_state {
    uint8_t  buf[AUDIO_NBUF][AUDIO_BUF_MAX];
    uint8_t *volatile play;
    uint8_t *end;
    uint32_t bufsize;
    volatile uint8_t head;
    volatile uint8_t tail;
    uint8_t  ending;
    volatile uint8_t started;
    uint8_t  fifo[4];
    uint8_t  owned;
    uint8_t  pad[3];
};
extern struct audio_state audio_state;

struct audio_rec {
    uint8_t *volatile ptr;
    uint8_t *end;
    uint8_t *base;
    volatile uint32_t laps;
    uint8_t  last;
    uint8_t  loop;
    volatile uint8_t done;
    uint8_t  pad;
};
extern struct audio_rec audio_rec_state;

void     audio_init(void);                /* idle level to the AUDIO register, no stream */
uint8_t *audio_start(unsigned bufsize);   /* bios_audio_start */
int      audio_buf_range_ok(const void *p, uint32_t len);  /* [p, p+len) inside the BIOS buffers while a stream is open */
uint8_t *audio_next(const uint8_t *filled, int block);
int      audio_last(const uint8_t *filled, int block);
void     audio_stop(void);                /* drop everything, recording off, idle level (sys_exit, start) */
int      audio_rec(int on);               /* bios_audio_rec: the AUDIO register records (1) or plays (0); returns what it was */
int      audio_rec_start(uint8_t *buf, uint32_t size, int loop);  /* bios_audio_rec_start: record into buf, a sample a line */
uint32_t audio_rec_count(void);           /* samples stored since audio_rec_start */
int      audio_in_probe(uint8_t *lo, uint8_t *hi);  /* `info hw`: the lowest and highest of a few samples of the input */
int      audio_active(void);              /* a buffer is playing or queued, or a recording runs: INTEN.HSYNC wanted */
void     audio_update_mode(void);         /* pick the playing, the recording or the slow level-4 handler (if vector 28 is the BIOS's) */
void     audio_reset_vector(void);        /* force vector 28 back to a BIOS handler (program exit) */
void     audio_isr_service(void);         /* one line of the player or the recorder in C (the slow handler) */

#ifdef __cplusplus
}
#endif
#endif
#endif
