/* lander.h: the lander game's world, flight and rules (lander_core.c), apart from its
 * screen, sound and controls (lander.c) so that the PC tests can run them.
 *
 * A site is LANDER_W columns of ground, one meter each, with flat pads cut into it. The
 * lander is a point with a speed, one of LANDER_ANGLES tilts and a tank. lander_step moves
 * it by a sixtieth of a second and says when it has come down and how. Nothing here calls
 * the BIOS or draws.
 *
 * Positions and speeds are whole numbers with 16 bits of fraction (LANDER_FX), in meters
 * and meters a second; x is to the right and y is DOWN, as on the screen, so a height is
 * a small y and falling is a positive speed.
 *
 * Any gravity, air and ground will do. For a world of your own fill in a struct
 * lander_world; for ground of your own fill in ground[] and pad[] after lander_new_game
 * and call lander_start. */
#ifndef LANDER_GAME_H
#define LANDER_GAME_H
#include <stdint.h>

#define LANDER_W      320       /* columns of ground: the screen's width */
#define LANDER_H      240
#define LANDER_PADS   3
#define LANDER_ANGLES 24        /* 15 degrees apart; 0 is upright, 6 is lying on its right side */
#define LANDER_TANK   2700      /* a full tank, in sixtieths of a second of burning: 45 s */
#define LANDER_TURN   10        /* frames between two steps of a held turn: 90 degrees a second */
#define LANDER_LIVES  3
#define LANDER_FOOT   7         /* the feet are this many columns either side of the middle... */
#define LANDER_SOLE   8         /* ...and their soles this many lines below it */

#define LANDER_FX(v) ((int32_t)((v) * 65536.0 + ((v) < 0 ? -0.5 : 0.5)))

#define LANDER_SAFE_DOWN   LANDER_FX(2.0)   /* a landing is slower than this downward... */
#define LANDER_SAFE_ACROSS LANDER_FX(1.0)   /* ...and than this sideways */

enum { LC_LEFT = 1, LC_RIGHT = 2, LC_BURN = 4 };                    /* the controls of one step */
enum { LS_FLYING, LS_LANDED, LS_FAST, LS_TILTED, LS_MISSED };       /* what lander_step says */

struct lander_world {
    const char *name;
    int32_t gravity;                    /* m/s2 */
    int32_t thrust_full, thrust_empty;  /* what the engine adds with a full and with an empty tank, m/s2 */
    int32_t drag;                       /* air: the part of its speed through the air the lander loses a second */
    int32_t wind;                       /* the strongest wind a site has, m/s */
    uint8_t hills;                      /* how far the ground of site 1 may rise and fall, m */
    uint8_t rough;                      /* of a hill's height, the percent that the bumps on it have: 40 smooth, 65 jagged */
    uint8_t sky, ground, rim;           /* colors (bytes of the 320-wide screen) */
    uint8_t stars;                      /* 1: a sky with stars in it */
};
enum { LANDER_MOON, LANDER_MARS, LANDER_TITAN, LANDER_WORLDS };
extern const struct lander_world lander_worlds[LANDER_WORLDS];

struct lander_pad { int16_t x, w; uint8_t mult; };      /* columns x .. x + w - 1; the score is times mult */

struct lander {
    const struct lander_world *world;
    int16_t ground[LANDER_W];           /* for each column the y of its topmost line of ground */
    struct lander_pad pad[LANDER_PADS];
    int32_t x, y, vx, vy;               /* the lander's middle */
    int32_t wind;                       /* this site's, m/s, to the right positive */
    int16_t fuel;                       /* 0 .. LANDER_TANK */
    int16_t height;                     /* whole meters between the lander's lowest point and the ground under it */
    uint8_t angle, turn_wait;
    uint8_t burning;                    /* the engine fired in the last step */
    uint8_t state;                      /* LS_* */
    /* the game */
    uint16_t site;
    uint8_t  landers;                   /* still to fly, this one included */
    uint16_t landings, crashes;
    uint32_t score, gained;             /* gained: by the last landing */
    uint8_t  mult;                      /* the number of the pad of the last landing */
    /* the automatic pilot */
    uint8_t  auto_final, auto_wait;
    int16_t  auto_floor;
};

/* A new game on a world, at a site (1 and up): three landers, a full tank, the site made. */
void lander_new_game(struct lander *L, const struct lander_world *w, int site);
/* Make the ground, the pads and the wind of L->site (the same for the same world and
 * number, always) and put the lander at its start. */
void lander_site(struct lander *L);
/* Put the lander at the start of a flight over the ground that is there. */
void lander_start(struct lander *L);
/* One sixtieth of a second with these controls. Returns L->state: LS_FLYING, or how it
 * came down. A landing is scored at once (gained, score, landings). */
int  lander_step(struct lander *L, int controls);
/* After coming down: the next site with a little fuel for the pad, or, after a crash, the
 * same site with one lander fewer and a full tank. 0 when no lander is left. */
int  lander_after(struct lander *L);
/* The controls an automatic pilot would use for the next step. It lands on the widest pad. */
int  lander_auto(struct lander *L);

int32_t lander_thrust(const struct lander *L);          /* what the engine adds now, m/s2 */
int  lander_fuel_percent(const struct lander *L);
/* Turn the point (x, y) about the origin by a tilt: (0, -1), the lander's top, goes to
 * the right for angles 1 to 11. */
void lander_turn(int angle, int32_t x, int32_t y, int32_t *ox, int32_t *oy);
extern const int32_t lander_sine[LANDER_ANGLES];      /* the sine of each tilt; the cosine of a is the sine of a + 6 */

#endif
