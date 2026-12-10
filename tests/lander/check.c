/* check.c: the score the lander game should have when it has flown itself.
 *
 *   check WORLD SITE LANDINGS      WORLD: 0 the Moon, 1 Mars, 2 Titan
 *
 * `lander -a` flies with the automatic pilot of lander_core.c and fills the tank before
 * every flight. The flight is stepped once for each frame whatever the screen is doing,
 * so the same flights made here end the same way. Prints the score after that many
 * landings, which run.sh compares with what the game printed as it left. */
#include <stdio.h>
#include <stdlib.h>
#include "lander.h"

int main(int argc, char **argv)
{
    static struct lander L;
    if (argc != 4) { fprintf(stderr, "usage: check WORLD SITE LANDINGS\n"); return 2; }
    int world = atoi(argv[1]), want = atoi(argv[3]);
    if (world < 0 || world >= LANDER_WORLDS) return 2;
    lander_new_game(&L, &lander_worlds[world], atoi(argv[2]));
    while (L.landings < want) {
        for (long f = 0; L.state == LS_FLYING; f++) {
            if (f > 60L * 600) { fprintf(stderr, "check: a flight that does not end\n"); return 1; }
            lander_step(&L, lander_auto(&L));
        }
        if (L.state != LS_LANDED) { fprintf(stderr, "check: the pilot crashed at site %u\n", L.site); return 1; }
        L.fuel = LANDER_TANK;
        lander_after(&L);
    }
    printf("%lu\n", (unsigned long)L.score);
    return 0;
}
