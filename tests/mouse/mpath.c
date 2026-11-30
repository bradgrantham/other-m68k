/* mpath: the test's own program (run.sh). It waits for a key while the test moves the
 * mouse, then prints what the BIOS queued.
 *
 *   mpath        each report, oldest first (sys_mouse_next): dx dy wheel, the buttons after
 *                it, those it pressed and released, its flags
 *   mpath -s     the sum of them all (sys_mouse)
 *   mpath -c     the reports counted and added up here, and the last one's flags, for a
 *                queue too long to print */
#include <stdio.h>
#include <string.h>
#include "syscalls.h"

int main(int argc, char **argv)
{
    struct mouse m;
    int mode = argc > 1 ? argv[1][1] : 0, n = 0, rc;
    long sx = 0, sy = 0;
    unsigned last = 0, pressed = 0, released = 0;
    for (int i = 0; (rc = sys_mouse(&m)) == E_NODEV && i < 180; i++) sys_wait_vblank();
    if (rc < 0) { printf("no mouse (%d)\n", rc); return 1; }
    printf("ready %d\n", rc);                       /* what was waiting when the program started: nothing */
    sys_getchar();
    if (mode == 's') {
        rc = sys_mouse(&m);
        printf("sum %d: %ld %ld %ld b%lu p%lu r%lu f%lu\n", rc, (long)m.dx, (long)m.dy, (long)m.wheel,
               (unsigned long)m.buttons, (unsigned long)m.pressed, (unsigned long)m.released, (unsigned long)m.flags);
        return 0;
    }
    while ((rc = sys_mouse_next(&m)) == 1) {
        n++;
        sx += m.dx; sy += m.dy;
        last = (unsigned)m.flags; pressed |= (unsigned)m.pressed; released |= (unsigned)m.released;
        if (mode != 'c')
            printf("%d: %ld %ld %ld b%lu p%lu r%lu f%lu\n", n, (long)m.dx, (long)m.dy, (long)m.wheel,
                   (unsigned long)m.buttons, (unsigned long)m.pressed, (unsigned long)m.released, (unsigned long)m.flags);
    }
    if (mode == 'c') printf("count %d: %ld %ld p%u r%u last f%u\n", n, sx, sy, pressed, released, last);
    printf("end %d b%lu\n", rc, (unsigned long)m.buttons);
    return 0;
}
