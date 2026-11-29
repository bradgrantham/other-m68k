/* Level-4 (HSYNC) interrupt handlers: the audio sample streamer (spec rev 6; the bytes are
 * samples, not bit patterns, from board revision 2).
 *
 * Three handlers; audio_update_mode() (audio.c) points autovector 28 at one of them, so the
 * common case carries no mode test:
 *   irq_hsync_fast  no audio callback, no level-4 user hook: write the next sample of
 *                   the playing buffer to IO_AUDIO; at the end of a buffer release it and
 *                   take the next queued one, or go idle and switch INTEN.HSYNC off.
 *   irq_hsync_rec   a recording runs (audio_rec_start) and there is no callback or hook:
 *                   read IO_AUDIO, store the sample that the count since the last reading
 *                   stands for, and step through the program's buffer. Its count is below.
 *   irq_hsync_slow  a callback or hook is installed: C-ABI calls, so d1/a1 are saved too.
 *                   The callback, if any, owns IO_AUDIO and replaces the streamer; otherwise
 *                   audio_isr_service() (the C twin of the two fast paths) runs; then the hook.
 *
 * Clock count of the fast path, 68000 user's manual tables (4-clock bus cycles, no RAM
 * slot penalty):
 *   exception entry (autovector)               44
 *   movem.l d0/a0,-(sp)                        24   8+8n
 *   move.w #imm,(xxx).l        W1C HSYNC       20
 *   move.l (xxx).l,d0          play pointer    20
 *   beq.s (not taken)                           8
 *   movea.l d0,a0                               4
 *   move.b (a0)+,d0                             8
 *   move.w d0,(xxx).l          IO_AUDIO        16   (low byte = sample, high byte ignored)
 *   move.l a0,(xxx).l          play pointer    20
 *   cmpa.l (xxx).l,a0          end pointer     22
 *   beq.s (not taken)                           8
 *   movem.l (sp)+,d0/a0                        28   12+8n
 *   rte                                        20
 *                                             242  of the 912 clocks in a line (27 %)
 * The end-of-buffer exit is taken once per buffer and costs about 100 more.
 *
 * The write to IO_AUDIO must not land while CPLD2's audio register counts out a pulse; CPLD1
 * holds such a write (no DTACK) until the count is over, which can cost up to 128 clocks.
 * The move to IO_AUDIO begins 128 clocks after the interrupt is taken (the sum of the lines
 * above it), and the spec places the counts (audio.pwm_first_slot) so that the stretch
 * between two of them runs from 128 to 228 clocks after the leading edge of HSYNC. The write
 * therefore waits only when the interrupt was taken more than about 90 clocks late: in the
 * emulator, 41 lines of 175,000 while `tune` played. Keep the path to the write this long
 * or longer, or move the counts with it. */
#include "hw.inc"
#include "audio.h"
#include "audio_in.inc"

	.text
	.globl	irq_hsync
	.globl	irq_hsync_fast
irq_hsync:
irq_hsync_fast:
	movem.l	%d0/%a0,-(%sp)
	move.w	#INTSTAT_HSYNC_MASK,IO_INTSTAT_ADDR	/* W1C */
	move.l	audio_state+AUD_PLAY,%d0
	beq.s	off
	move.l	%d0,%a0
	move.b	(%a0)+,%d0
	move.w	%d0,IO_AUDIO_ADDR		/* sample in the low byte; high byte ignored */
	move.l	%a0,audio_state+AUD_PLAY
	cmpa.l	audio_state+AUD_END,%a0
	beq.s	endbuf
done:
	movem.l	(%sp)+,%d0/%a0
	rte

	/* the buffer just finished: release it (head++) and take the next one if queued */
endbuf:
	lea	audio_state,%a0
	addq.b	#1,AUD_HEAD(%a0)
	moveq	#0,%d0
	move.b	AUD_HEAD(%a0),%d0
	cmp.b	AUD_TAIL(%a0),%d0
	beq.s	drained
	and.w	#AUD_FIFO_MASK,%d0
	add.w	#AUD_FIFO,%d0
	move.b	(%a0,%d0.w),%d0			/* buffer index 0..AUDIO_NBUF-1 */
	and.w	#0xFF,%d0
	lsl.w	#8,%d0
	add.w	%d0,%d0				/* * AUDIO_BUF_MAX (512) */
	add.l	%a0,%d0				/* buf[idx] (AUD_BUF == 0) */
	move.l	%d0,AUD_PLAY(%a0)
	add.l	AUD_BUFSIZE(%a0),%d0
	move.l	%d0,AUD_END(%a0)
	bra.s	done

	/* nothing queued: an underrun holds the last sample; the end of the stream goes to
	 * the idle level and closes it. Either way the interrupt is switched off (no hook
	 * exists in fast mode); audio_next switches it back on when it queues a buffer. */
drained:
	clr.l	AUD_PLAY(%a0)
	tst.b	AUD_ENDING(%a0)
	beq.s	off
	move.w	#AUDIO_IDLE_SAMPLE,IO_AUDIO_ADDR
	clr.b	AUD_STARTED(%a0)
off:
	andi.w	#~INTEN_HSYNC_MASK,inten_shadow
	move.w	inten_shadow,IO_INTEN_ADDR
	bra.s	done

/* Recording (board revision 2): one sample a line from the audio input into the program's
 * buffer. With AUDCTL.REC set, CPLD2 runs one conversion a line, in the count that begins
 * with HSYNC, and the AUDIO register is further on by that conversion's count; it is not
 * cleared in between. So: read it, subtract the last reading (modulo 256, as the register
 * is), look the count up in audio_in_sample[] and store the byte.
 *
 * The conversion can last until 128 clocks after the leading edge of HSYNC (the count window;
 * a line-level signal ends it by 111), and a reading taken before it is over would split a
 * count between two samples. The read of IO_AUDIO below is the instruction that begins 144
 * clocks after the interrupt is taken (the sum of the lines above it), so it cannot be early.
 * Keep it there or later.
 *
 * Clock count (as for the fast path above):
 *   exception entry (autovector)               44
 *   movem.l d0-d1/a0,-(sp)                     32   8+8n
 *   move.w #imm,(xxx).l        W1C HSYNC       20
 *   move.l (xxx).l,d0          store pointer   20
 *   beq.s (not taken)                           8
 *   movea.l d0,a0                               4
 *   move.b (xxx).l,d1          last reading    16
 *   move.w (xxx).l,d0          IO_AUDIO        16
 *   move.b d0,(xxx).l          last reading    16
 *   sub.b d1,d0                                 4
 *   and.w #imm,d0                               8
 *   move.b d8(pc,d0.w),(a0)+   the sample      18
 *   cmpa.l (xxx).l,a0          end pointer     22
 *   bne.s (taken)                              10
 *   move.l a0,(xxx).l          store pointer   20
 *   movem.l (sp)+,d0-d1/a0                     36   12+8n
 *   rte                                        20
 *                                             314  of the 912 clocks in a line (34 %)
 * The end of the buffer is met once a lap and costs about 60 more. */
	.globl	irq_hsync_rec
irq_hsync_rec:
	movem.l	%d0-%d1/%a0,-(%sp)
	move.w	#INTSTAT_HSYNC_MASK,IO_INTSTAT_ADDR	/* W1C */
	move.l	audio_rec_state+REC_PTR,%d0
	beq.s	rec_off
	move.l	%d0,%a0
	move.b	audio_rec_state+REC_LAST,%d1
	move.w	IO_AUDIO_ADDR,%d0		/* the register in the low byte */
	move.b	%d0,audio_rec_state+REC_LAST
	sub.b	%d1,%d0				/* this line's count */
	and.w	#0xFF,%d0
	move.b	audio_in_sample(%pc,%d0.w),(%a0)+
	cmpa.l	audio_rec_state+REC_END,%a0
	bne.s	rec_store
	/* the end of the buffer: round again if it is a ring, otherwise the recording is over */
	tst.b	audio_rec_state+REC_LOOP
	beq.s	rec_full
	move.l	audio_rec_state+REC_BASE,%a0
	addq.l	#1,audio_rec_state+REC_LAPS
rec_store:
	move.l	%a0,audio_rec_state+REC_PTR
rec_done:
	movem.l	(%sp)+,%d0-%d1/%a0
	rte
rec_full:
	st	audio_rec_state+REC_DONE
	clr.l	audio_rec_state+REC_PTR
	/* nothing to store into: the interrupt goes off (no hook exists in this mode);
	 * irq_update_inten puts the vector back when it next runs */
rec_off:
	andi.w	#~INTEN_HSYNC_MASK,inten_shadow
	move.w	inten_shadow,IO_INTEN_ADDR
	bra.s	rec_done

/* count -> unsigned sample (generated/audio_in.inc, from the spec's audio_in): here, within
 * reach of the handler's program-counter addressing, and audio.c's table too */
	.globl	audio_in_sample
audio_in_sample:
	AUDIO_IN_SAMPLE_BYTES
	.even

	.globl	irq_hsync_slow
irq_hsync_slow:
	movem.l	%d0-%d1/%a0-%a1,-(%sp)
	move.w	#INTSTAT_HSYNC_MASK,IO_INTSTAT_ADDR	/* W1C */
	move.l	audio_cb,%d0
	beq.s	1f
	move.l	%d0,%a1
	jsr	(%a1)				/* callback owns IO_AUDIO */
	bra.s	2f
1:	jsr	audio_isr_service
2:	move.l	irq_user_hook+4*IRQ_HSYNC_LEVEL,%d0
	beq.s	3f
	move.l	%d0,%a1
	jsr	(%a1)
3:	movem.l	(%sp)+,%d0-%d1/%a0-%a1
	rte
