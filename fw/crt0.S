/* other-m68k BIOS: vectors, reset entry, exception/trap entry points, user-mode launch.
 *
 * Layout (see README.md):
 *   .vectors  256 longs at ROM start (overlaid at 0 while the reset overlay is set).
 *             [0] initial SSP, [1] initial PC (_start, in ROM so the overlay clears on the
 *             first instruction fetch). IRQ autovectors 25..28 and TRAP #15 (47) point
 *             directly at their handlers; every other vector points at a 10-byte stub
 *             that pushes its vector number and jumps to exception_common.
 *   After POST the table is copied to RAM at 0 so programs can hook vectors, .data is
 *   copied, .bss cleared and the static constructors run; then bios_main.
 */
#include "hw.inc"

	.equ	STUB_SIZE, 10		/* move.w #imm,-(sp) (4) + jmp abs.l (6) */
/* GPIO at rest (= IO_GPIO_RESET, which hw.inc lacks): LEDs off, color, 320 wide. */
	.equ	GPIO_IDLE, 0

/* ------------------------------------------------------------------------- */
	.section .vectors,"a"
	.globl	_vectors
_vectors:
	.long	SYS_STACK_TOP		/* 0: initial SSP */
	.long	_start			/* 1: initial PC  */
	.set	vn, 2
	.rept	254
	.if	vn == 25
	.long	irq_vblank		/* level 1 autovector */
	.elseif	vn == 26
	.long	irq_link		/* level 2 autovector */
	.elseif	vn == 27
	.long	irq_duart		/* level 3 autovector */
	.elseif	vn == 28
	.long	irq_hsync		/* level 4 autovector */
	.elseif	vn == 47
	.long	trap15_handler		/* TRAP #15 = system call */
	.else
	.long	vec_stubs + (vn - 2) * STUB_SIZE
	.endif
	.set	vn, vn + 1
	.endr

/* ------------------------------------------------------------------------- */
	.text

/* Per-vector stubs. Each is exactly STUB_SIZE bytes; the table above relies on that. */
	.globl	vec_stubs
vec_stubs:
	.set	vn, 2
	.rept	254
	move.w	#vn,-(%sp)
	jmp	(exception_common).l
	.set	vn, vn + 1
	.endr
	.if	(. - vec_stubs) != 254 * STUB_SIZE
	.error	"vector stub size mismatch"
	.endif

/* ------------------------------------------------------------------------- */
/* Reset entry. No RAM may be assumed until post_run has passed. The DUART is set up
 * first (duart.S, registers only) so that the POST can report through it. */
	.globl	_start
_start:
	move.w	#0x2700,%sr
	move.w	#0,IO_INTEN_ADDR		/* no interrupts */
	move.w	#(GPIO_IDLE + GPIO_LED0_MASK),%d7	/* GPIO shadow: LED0 on */
	move.w	%d7,IO_GPIO_ADDR
	lea	1f,%a6
	jmp	duart_reset_init		/* 38400 8N1, TX+RX enabled, IMR = 0 */
1:	jmp	post_run			/* registers only; comes back to post_return */

/* post.S jumps here on success: d7 = GPIO shadow, d6.w = 16-bit ROM word sum (0 = good). */
	.globl	post_return
post_return:
	lea	_sys_stack_top,%sp
	/* copy the vector table ROM -> RAM 0 */
	lea	ROM_BASE,%a0
	suba.l	%a1,%a1
	move.w	#(VECTORS_SIZE / 4) - 1,%d0
1:	move.l	(%a0)+,(%a1)+
	dbf	%d0,1b
	/* copy .data */
	lea	_data_load,%a0
	lea	_data_start,%a1
	lea	_data_end,%a2
2:	cmp.l	%a2,%a1
	bhs	3f
	move.l	(%a0)+,(%a1)+
	bra	2b
3:	/* zero .bss */
	lea	_bss_start,%a1
	lea	_bss_end,%a2
4:	cmp.l	%a2,%a1
	bhs	5f
	clr.l	(%a1)+
	bra	4b
5:	/* hand POST results to C */
	move.w	%d6,post_rom_sum
	move.w	%d7,gpio_shadow
	/* Static constructors: .preinit_array, then .init_array (rom.ld). They run once per
	 * reset, in supervisor mode with interrupts masked, on the supervisor stack, with
	 * .data/.bss and the RAM vector table in place and nothing else: the drivers
	 * (console, serial RX, input, filesystem) come up in bios_main, after them. */
	lea	__preinit_array_start,%a2
	lea	__preinit_array_end,%a3
	bsr	run_init_table
	lea	__init_array_start,%a2
	lea	__init_array_end,%a3
	bsr	run_init_table
	jsr	bios_main
	bra	monitor_restart

/* Call the function pointers in [a2, a3) in ascending order. The C ABI preserves a2/a3
 * across the calls. */
run_init_table:
1:	cmp.l	%a3,%a2
	bhs	2f
	move.l	(%a2)+,%a0
	jsr	(%a0)
	bra	1b
2:	rts

/* int __cxa_atexit(void (*fn)(void *), void *obj, void *dso) -- the constructor of a C++
 * static object that has a destructor registers the destructor here, with &__dso_handle
 * as the third argument. The BIOS never exits, so nothing is recorded and no destructor
 * ever runs; 0 = registered. __dso_handle is only an address. */
	.globl	__cxa_atexit
__cxa_atexit:
	moveq	#0,%d0
	rts
	.globl	__dso_handle
	.equ	__dso_handle, _vectors

/* ------------------------------------------------------------------------- */
/* Common exception entry. On entry the stack holds: vector.w, [group-0 extension],
 * SR.w, PC.l. Group-0 (vectors 2 and 3) 68000 frame after the vector word:
 *   +0 FC word (bit4 = R/W, 1 = read; bit3 = I/N; bits 2..0 = function code)
 *   +2 access address (long)
 *   +6 instruction register
 *   +8 SR, +10 PC
 * Everything is saved into `struct exc_frame exc` (exception.c) and C takes over on a
 * fresh supervisor stack. Never returns to the faulting code.
 */
	.globl	exception_common
exception_common:
	ori.w	#0x0700,%sr
	movem.l	%d0-%d7/%a0-%a6,exc		/* exc.d[8], exc.a[7] at offset 0..59 */
	move.w	(%sp)+,%d0			/* vector number */
	move.w	%d0,exc+78
	clr.w	exc+84				/* group0 = 0 */
	cmp.w	#2,%d0
	beq	1f
	cmp.w	#3,%d0
	bne	2f
1:	move.w	#1,exc+84
	move.w	(%sp)+,exc+80			/* fc */
	move.l	(%sp)+,exc+72			/* fault address */
	move.w	(%sp)+,exc+82			/* ir */
2:	move.w	(%sp)+,exc+76			/* sr */
	move.l	(%sp)+,exc+68			/* pc */
	move.l	%sp,exc+60			/* ssp after the frame */
	move.l	%usp,%a0
	move.l	%a0,exc+64			/* usp */
	lea	_sys_stack_top,%sp
	jsr	exception_entry
	bra	monitor_restart

/* ------------------------------------------------------------------------- */
/* TRAP #15 system call. struct trap_frame { d0,d1,d2,d3,a0,a1 } is the movem image;
 * syscall_dispatch() writes the result into f->d0. Runs with the caller's interrupt mask
 * (user programs: all enabled) on the supervisor stack.
 */
	.globl	trap15_handler
trap15_handler:
	movem.l	%d0-%d3/%a0-%a1,-(%sp)
	pea	(%sp)
	jsr	syscall_dispatch
	addq.l	#4,%sp
	movem.l	(%sp)+,%d0-%d3/%a0-%a1
	rte

/* ------------------------------------------------------------------------- */
/* void run_user(uint32_t pc, uint32_t usp) -- start a program in user mode. The caller
 * (exec.c user_launch) has built the user stack: return address = user_exit_stub so a
 * stray `rts` from the entry point becomes sys_exit(0), then argc and argv. Supervisor
 * stack is reset; bios_exit returns to the monitor. */
	.globl	run_user
run_user:
	move.l	4(%sp),%a0			/* pc  */
	move.l	8(%sp),%a1			/* usp */
	lea	_sys_stack_top,%sp
	move.l	%a1,%usp
	moveq	#0,%d0
	moveq	#0,%d1
	move.l	%d0,%d2
	move.l	%d0,%d3
	move.l	%d0,%d4
	move.l	%d0,%d5
	move.l	%d0,%d6
	move.l	%d0,%d7
	suba.l	%a1,%a1
	suba.l	%a2,%a2
	suba.l	%a3,%a3
	suba.l	%a4,%a4
	suba.l	%a5,%a5
	suba.l	%a6,%a6
	move.l	%a0,-(%sp)			/* PC */
	move.w	#0x0000,-(%sp)			/* SR: user mode, interrupts enabled */
	rte

	.globl	user_exit_stub
user_exit_stub:
	moveq	#0,%d1
	moveq	#SYS_exit,%d0
	trap	#SYSCALL_TRAP
	bra	user_exit_stub

/* ------------------------------------------------------------------------- */
/* void monitor_restart(void) -- fresh supervisor stack, interrupts on, into the monitor. */
	.globl	monitor_restart
monitor_restart:
	move.w	#0x2700,%sr
	lea	_sys_stack_top,%sp
	move.w	#0x2000,%sr
	jsr	monitor_main
	bra	monitor_restart

/* void cpu_reset(void) -- RESET instruction then the reset path. The glue is not reset
 * (overlay stays clear), which is fine because _start lives in ROM. */
	.globl	cpu_reset
cpu_reset:
	move.w	#0x2700,%sr
	reset
	jmp	_start

/* void cpu_reboot(void) -- start whatever ROM is in the flash now: interrupts off, SSP and
 * PC from the reset vector pair at ROM_BASE (not this image's _start: after `flash` the
 * new image's vectors are there). The glue is not reset (overlay stays clear). */
	.globl	cpu_reboot
cpu_reboot:
	move.w	#0x2700,%sr
	move.w	#0,IO_INTEN_ADDR
	movea.l	ROM_BASE,%sp
	movea.l	ROM_BASE+4,%a0
	jmp	(%a0)

/* uint16_t irq_disable(void) -- returns previous SR; void irq_restore(uint16_t sr). */
	.globl	irq_disable
irq_disable:
	move.w	%sr,%d0
	ori.w	#0x0700,%sr
	rts
	.globl	irq_restore
irq_restore:
	move.w	6(%sp),%sr
	rts
/* uint16_t irq_block_link(void): raise the interrupt mask to level 2, the link's, if it is
 * lower (never lower it); d0 = the SR as it was, for irq_restore. */
	.globl	irq_block_link
irq_block_link:
	move.w	%sr,%d0
	move.w	%d0,%d1
	andi.w	#0x0700,%d1
	cmpi.w	#0x0200,%d1
	bcc.s	1f
	move.w	%d0,%d1
	andi.w	#0xF8FF,%d1
	ori.w	#0x0200,%d1
	move.w	%d1,%sr
1:	rts
