/* lander_test.c: the lander game's ground, flight, landing rules and automatic pilot
 * (examples/lander_core.c), checked on the PC.  make -C sdk test */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lander.h"

static int checks, fails;
#define CHECK(ok, ...) do { checks++; if (!(ok)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define FX LANDER_FX
#define M(v) ((v) / 65536.0)

static const struct lander_world *moon = &lander_worlds[LANDER_MOON];

/* flat ground at line 200 with one pad of 30 columns at 100 */
static void flat(struct lander *L, const struct lander_world *w)
{
    lander_new_game(L, w, 1);
    for (int x = 0; x < LANDER_W; x++) L->ground[x] = 200;
    L->pad[0] = (struct lander_pad){ 100, 30, 2 };
    L->pad[1] = L->pad[2] = (struct lander_pad){ 0, 0, 1 };
    L->wind = 0;
    lander_start(L);
}

/* meet the ground with a speed and a tilt; the state */
static int touch(struct lander *L, int x, double vx, double vy, int angle)
{
    lander_start(L);
    L->x = x * 65536;
    L->y = (200 - LANDER_SOLE) * 65536 - FX(0.03);     /* a step or two above the ground */
    L->vx = FX(vx);
    L->vy = FX(vy);
    L->angle = (uint8_t)angle;
    for (int i = 0; i < 600 && L->state == LS_FLYING; i++) lander_step(L, 0);
    return L->state;
}

static void test_flight(void)
{
    struct lander L;
    flat(&L, moon);
    /* a fall with no engine: 3 seconds, against g t^2 / 2 and g t */
    L.vx = 0;
    int32_t y0 = L.y;
    for (int i = 0; i < 180; i++) lander_step(&L, 0);
    CHECK(L.state == LS_FLYING, "still falling after 3 s");
    double fell = M(L.y - y0), should = 0.5 * 1.62 * 9;
    CHECK(fell > should * 0.98 && fell < should * 1.02, "fell %.2f m in 3 s, the formula says %.2f", fell, should);
    CHECK(M(L.vy) > 4.85 && M(L.vy) < 4.87, "speed after 3 s is %.3f, should be 4.86", M(L.vy));
    CHECK(L.x == FX(24) && L.fuel == LANDER_TANK, "a fall moves nothing sideways and burns nothing");
    CHECK(L.height == 200 - LANDER_SOLE - (L.y >> 16) - ((L.y & 0xFFFF) ? 1 : 0) || L.height == 200 - LANDER_SOLE - (L.y >> 16),
          "height %d with the middle at %.1f", L.height, M(L.y));

    /* the engine, upright: thrust less gravity upward, a unit of fuel a step */
    flat(&L, moon);
    L.vx = 0;
    for (int i = 0; i < 60; i++) lander_step(&L, LC_BURN);
    CHECK(L.fuel == LANDER_TANK - 60 && L.burning, "a second of burning takes 60 of the tank (%d left)", L.fuel);
    CHECK(M(L.vy) < -0.77 && M(L.vy) > -0.81, "a second of full-tank thrust on the Moon: %.3f m/s, should be near -0.79", M(L.vy));
    CHECK(lander_thrust(&L) > moon->thrust_full && lander_thrust(&L) < moon->thrust_empty, "the engine grows stronger as the tank empties");
    L.fuel = 0;
    CHECK(lander_thrust(&L) > moon->thrust_empty - FX(0.01) && lander_thrust(&L) <= moon->thrust_empty, "empty-tank thrust %.3f", M(lander_thrust(&L)));
    int32_t v = L.vy;
    lander_step(&L, LC_BURN);
    CHECK(!L.burning && L.vy > v && L.fuel == 0, "an empty tank burns nothing");
    CHECK(lander_fuel_percent(&L) == 0, "0 percent");
    L.fuel = LANDER_TANK;
    CHECK(lander_fuel_percent(&L) == 100, "100 percent");

    /* the engine on its side pushes sideways and gravity is alone downward */
    flat(&L, moon);
    L.vx = 0;
    L.angle = 6;
    for (int i = 0; i < 60; i++) lander_step(&L, LC_BURN);
    CHECK(M(L.vx) > 2.38 && M(L.vx) < 2.45, "a second lying on the right side: %.3f m/s across", M(L.vx));
    CHECK(M(L.vy) > 1.60 && M(L.vy) < 1.64, "and %.3f m/s down", M(L.vy));
    flat(&L, moon);
    L.vx = 0;
    L.angle = 18;
    for (int i = 0; i < 60; i++) lander_step(&L, LC_BURN);
    CHECK(M(L.vx) < -2.38 && M(L.vx) > -2.45, "on the left side: %.3f", M(L.vx));

    /* turning: at once, then a step every LANDER_TURN frames while held */
    flat(&L, moon);
    lander_step(&L, LC_RIGHT);
    CHECK(L.angle == 1, "a press turns at once");
    for (int i = 1; i < 60; i++) lander_step(&L, LC_RIGHT);
    CHECK(L.angle == 6, "held for a second: 6 steps (%d)", L.angle);
    lander_step(&L, 0);
    lander_step(&L, LC_LEFT);
    CHECK(L.angle == 5, "let go and pressed the other way: at once");
    for (int i = 0; i < 5; i++) { lander_step(&L, 0); lander_step(&L, LC_LEFT); }
    CHECK(L.angle == 0, "five taps: back upright (%d)", L.angle);
    lander_step(&L, 0);
    lander_step(&L, LC_LEFT);
    CHECK(L.angle == LANDER_ANGLES - 1, "and past it");
    lander_step(&L, LC_LEFT | LC_RIGHT);
    CHECK(L.angle == LANDER_ANGLES - 1, "both ways at once is neither");

    /* the walls */
    flat(&L, moon);
    L.vx = FX(-30000);
    lander_step(&L, 0);
    CHECK(L.x == FX(8) && L.vx == 0, "the left side stops it");
    L.vx = FX(30000);
    lander_step(&L, 0);
    CHECK(L.x == FX(311) && L.vx == 0, "the right side stops it");
    L.vy = FX(-30000);
    lander_step(&L, 0);
    CHECK(L.y == FX(-40) && L.vy == 0, "and the top of the sky");

    /* air: on Titan a lander that does nothing settles where drag equals gravity, and drifts with the wind */
    const struct lander_world *titan = &lander_worlds[LANDER_TITAN];
    flat(&L, titan);
    for (int x = 0; x < LANDER_W; x++) L.ground[x] = 30000;
    L.wind = FX(-2);
    for (int i = 0; i < 60 * 90; i++) { lander_step(&L, 0); L.y = 0; L.x = FX(160); }
    double settle = M(titan->gravity) / M(titan->drag);
    CHECK(M(L.vy) > settle * 0.99 && M(L.vy) < settle * 1.01, "Titan: settles at %.2f m/s, gravity over drag is %.2f", M(L.vy), settle);
    CHECK(M(L.vx) < -1.98 && M(L.vx) > -2.02, "and goes with the wind: %.2f", M(L.vx));
    lander_turn(6, FX(0), FX(-1), &v, &y0);
    CHECK(v == FX(1) && y0 == 0, "a quarter turn takes the top to the right");
}

static void test_landing(void)
{
    struct lander L;
    flat(&L, moon);
    CHECK(touch(&L, 115, 0, 1.0, 0) == LS_LANDED, "slow, upright, on the pad: landed (%d)", L.state);
    CHECK(L.y == (200 - LANDER_SOLE) * 65536 && L.vy == 0 && L.vx == 0 && L.angle == 0, "and stands on it");
    CHECK(L.height == 0, "height 0");
    CHECK(touch(&L, 115, 0, 1.9, 0) == LS_LANDED, "1.9 m/s down");
    CHECK(touch(&L, 115, 0, 2.1, 0) == LS_FAST, "2.1 m/s down: too fast");
    CHECK(touch(&L, 115, 0.9, 1.0, 0) == LS_LANDED, "0.9 m/s across");
    CHECK(touch(&L, 115, -0.9, 1.0, 0) == LS_LANDED, "0.9 m/s across the other way");
    CHECK(touch(&L, 115, 1.1, 1.0, 0) == LS_FAST, "1.1 m/s across");
    CHECK(touch(&L, 115, -1.1, 1.0, 0) == LS_FAST, "1.1 m/s across the other way");
    CHECK(touch(&L, 115, 0, 1.0, 1) == LS_LANDED && L.angle == 0, "one step of tilt, and it is set upright");
    CHECK(touch(&L, 115, 0, 1.0, LANDER_ANGLES - 1) == LS_LANDED, "one step the other way");
    CHECK(touch(&L, 115, 0, 1.0, 2) == LS_TILTED, "two steps: tilted");
    CHECK(touch(&L, 115, 0, 1.0, LANDER_ANGLES - 2) == LS_TILTED, "two steps the other way");
    CHECK(touch(&L, 115, 0, 0.0, 12) == LS_TILTED, "upside down");     /* its top is a meter higher than its soles were */
    CHECK(touch(&L, 107, 0, 1.0, 0) == LS_LANDED, "the left foot on the pad's first column");
    CHECK(touch(&L, 106, 0, 1.0, 0) == LS_MISSED, "the left foot a column off");
    CHECK(touch(&L, 122, 0, 1.0, 0) == LS_LANDED, "the right foot on the pad's last column");
    CHECK(touch(&L, 123, 0, 1.0, 0) == LS_MISSED, "the right foot a column off");
    CHECK(touch(&L, 220, 0, 1.0, 0) == LS_MISSED, "nowhere near");
    CHECK(touch(&L, 220, 0, 5.0, 3) == LS_FAST, "fast, tilted and off the pad: fast is said first");
    CHECK(touch(&L, 220, 0, 1.0, 3) == LS_TILTED, "tilted and off the pad: tilted");
    CHECK(lander_step(&L, LC_BURN) == LS_TILTED, "down stays down");

    /* a hillside meets the body before the feet */
    flat(&L, moon);
    for (int x = 160; x < LANDER_W; x++) L.ground[x] = 100;
    lander_start(&L);
    L.x = FX(150); L.y = FX(120); L.vx = FX(5); L.vy = 0;
    for (int i = 0; i < 120 && L.state == LS_FLYING; i++) lander_step(&L, LC_BURN);
    CHECK(L.state == LS_FAST && (L.x >> 16) < 160, "flown into a cliff: %d at %d", L.state, (int)(L.x >> 16));

    /* the score, the fuel for the pad, and what comes after */
    flat(&L, moon);
    L.fuel = LANDER_TANK / 2;
    touch(&L, 115, 0, 1.0, 0);
    CHECK(L.gained == 1000 && L.score == 1000 && L.landings == 1 && L.mult == 2, "half a tank on a x2 pad: %lu points", (unsigned long)L.gained);
    CHECK(L.fuel == LANDER_TANK / 2 + LANDER_TANK / 10, "and a tenth of a tank more (%d)", L.fuel);
    CHECK(lander_after(&L) == 1 && L.site == 2 && L.state == LS_FLYING && L.landers == 3, "then site 2");
    CHECK(L.fuel == LANDER_TANK / 2 + LANDER_TANK / 10, "with the fuel it had");
    for (int x = 0; x < LANDER_W; x++) L.ground[x] = 200;
    L.pad[0] = (struct lander_pad){ 100, 30, 5 };
    L.fuel = LANDER_TANK - 10;
    touch(&L, 115, 0, 1.0, 0);
    CHECK(L.gained == 4950 && L.score == 5950 && L.fuel == LANDER_TANK, "99 percent on a x5 pad: %lu, and the tank does not run over", (unsigned long)L.gained);

    flat(&L, moon);
    L.fuel = 100;
    touch(&L, 220, 0, 5.0, 0);
    CHECK(lander_after(&L) == 1 && L.landers == 2 && L.crashes == 1 && L.site == 1, "a crash: one lander fewer, the same site");
    CHECK(L.fuel == LANDER_TANK && L.state == LS_FLYING && L.x == FX(24) && L.angle == 0, "a full tank and back at the start");
    CHECK(L.ground[150] == 200, "over the same ground");
    touch(&L, 220, 0, 5.0, 0);
    CHECK(lander_after(&L) == 1 && L.landers == 1, "the second crash");
    touch(&L, 220, 0, 5.0, 0);
    CHECK(lander_after(&L) == 0 && L.landers == 0 && L.crashes == 3 && L.score == 0, "the third ends the game");
}

static void test_sites(void)
{
    static struct lander A, B;
    for (int w = 0; w < LANDER_WORLDS; w++) {
        const struct lander_world *world = &lander_worlds[w];
        int bad_range = 0, bad_pad = 0, bad_wind = 0, same_as_next = 0, narrowest = 99;
        for (int site = 1; site <= 60; site++) {
            lander_new_game(&A, world, site);
            lander_new_game(&B, world, site);
            if (site == 1 || site == 37) CHECK(!memcmp(&A, &B, sizeof A), "%s site %d is the same twice", world->name, site);
            lander_new_game(&B, world, site + 1);
            if (!memcmp(A.ground, B.ground, sizeof A.ground)) same_as_next++;
            for (int x = 0; x < LANDER_W; x++) if (A.ground[x] < 112 || A.ground[x] > 222) bad_range++;
            int mults = 0, last_end = 16;
            for (int z = 0; z < LANDER_PADS; z++) {
                const struct lander_pad *p = &A.pad[z];
                if (p->x < last_end || p->x + p->w > 304 || p->w < 2 * LANDER_FOOT + 1 + 4) bad_pad++;
                last_end = p->x + p->w;
                for (int x = p->x; x < p->x + p->w; x++) if (A.ground[x] != A.ground[p->x]) bad_pad++;
                if (p->x > 0 && abs(A.ground[p->x - 1] - A.ground[p->x]) > 4) bad_pad++;            /* no cliff at its edges */
                if (abs(A.ground[p->x + p->w] - A.ground[p->x]) > 4) bad_pad++;
                mults += p->mult;
                if (p->mult == 1 && p->w != 36) bad_pad++;
                if (p->w < narrowest) narrowest = p->w;
            }
            if (mults != 8) bad_pad++;
            if (labs(A.wind) > world->wind) bad_wind++;
            if (!world->drag && A.wind) bad_wind++;
        }
        CHECK(!bad_range, "%s: %d columns of ground outside lines 112..222", world->name, bad_range);
        CHECK(!bad_pad, "%s: %d things wrong with pads", world->name, bad_pad);
        CHECK(!bad_wind, "%s: %d sites with a wind out of range", world->name, bad_wind);
        CHECK(!same_as_next, "%s: %d sites the same as the next", world->name, same_as_next);
        CHECK(narrowest == 20, "%s: the narrowest pad is %d", world->name, narrowest);
    }
    lander_new_game(&A, moon, 1);
    lander_new_game(&B, &lander_worlds[LANDER_MARS], 1);
    CHECK(memcmp(A.ground, B.ground, sizeof A.ground), "site 1 of the Moon is not site 1 of Mars");
    lander_new_game(&A, moon, 0);
    CHECK(A.site == 1, "site 0 is taken as site 1");
    CHECK(A.x == FX(24) && A.y == FX(52) && A.vx == FX(10) && A.vy == 0 && A.landers == LANDER_LIVES && A.fuel == LANDER_TANK, "the start");
    int w1 = 0, w10 = 0;
    for (int z = 0; z < LANDER_PADS; z++) if (A.pad[z].mult == 5) w1 = A.pad[z].w;
    lander_new_game(&A, moon, 10);
    for (int z = 0; z < LANDER_PADS; z++) if (A.pad[z].mult == 5) w10 = A.pad[z].w;
    CHECK(w1 == 28 && w10 == 20, "the x5 pad is 28 wide at site 1 and 20 at site 10 (%d, %d)", w1, w10);
}

/* The automatic pilot lands on every one of the first 40 sites of each world with a full
 * tank, which also says that every site can be landed on. */
static void test_pilot(void)
{
    static struct lander L;
    for (int w = 0; w < LANDER_WORLDS; w++) {
        int landed = 0, n = 40, longest = 0, most = 0;
        for (int site = 1; site <= n; site++) {
            lander_new_game(&L, &lander_worlds[w], site);
            int frames = 0;
            while (L.state == LS_FLYING && frames < 60 * 180) { lander_step(&L, lander_auto(&L)); frames++; }
            if (L.state == LS_LANDED) landed++;
            else printf("  %s site %d: state %d after %d frames\n", L.world->name, site, L.state, frames);
            if (frames > longest) longest = frames;
            if (LANDER_TANK - L.fuel > most) most = LANDER_TANK - L.fuel;
        }
        CHECK(landed == n, "%s: the pilot landed on %d of %d sites", lander_worlds[w].name, landed, n);
        CHECK(longest < 60 * 120, "%s: its longest flight took %d s", lander_worlds[w].name, longest / 60);
        printf("  %s: longest flight %d s, most fuel used %d%%\n", lander_worlds[w].name, longest / 60, most * 100 / LANDER_TANK);
    }
}

int main(void)
{
    test_flight();
    test_landing();
    test_sites();
    test_pilot();
    printf("lander_test: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
