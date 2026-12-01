/* Start-up and output for bench.c on QEMU's mps2-an385 board (Cortex-M3): a vector table,
 * and text through the debugger's semihosting calls. */
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
extern unsigned long __stack_top, __bss_start__, __bss_end__;
int main(void);

static int semihost(int op, void *arg)
{
    register int r0 __asm__("r0") = op;
    register void *r1 __asm__("r1") = arg;
    __asm__ volatile("bkpt 0xab" : "+r"(r0) : "r"(r1) : "memory");
    return r0;
}

int sh_printf(const char *fmt, ...)
{
    static char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    semihost(4, buf);                           /* SYS_WRITE0 */
    return 0;
}

void sh_exit(void)
{
    semihost(0x18, (void *)0x20026);            /* SYS_EXIT, ADP_Stopped_ApplicationExit */
    for (;;)
        ;
}

void reset(void)
{
    for (unsigned long *p = &__bss_start__; p < &__bss_end__; p++)
        *p = 0;
    main();
    sh_exit();
}

__attribute__((section(".vectors"), used)) void *const vectors[16] = { &__stack_top, reset };
