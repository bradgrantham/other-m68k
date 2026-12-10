/* lander_core.c: the lander game's ground, flight, landing rules and automatic pilot
 * (lander.h). No BIOS calls and no drawing: test/lander_test.c runs it on the PC. */
#include "lander.h"
#include "hw.h"

#define FX LANDER_FX
#define ONE 65536L

/* Gravity is each body's own at its surface. The engine is the game's: about one and a
 * half times gravity with a full tank and more than twice with an empty one, so every
 * world can be flown. The air is the game's too, in the right order: none on the Moon, a
 * little on Mars, where it is the wind that matters, and a great deal on Titan, where a
 * lander that does nothing settles at about 9 m/s. */
const struct lander_world lander_worlds[LANDER_WORLDS] = {
    { "the Moon", FX(1.62), FX(2.4), FX(3.6), 0,        0,       40, 58, 0,            5,            11,            1 },
    { "Mars",     FX(3.71), FX(5.6), FX(8.2), FX(0.03), FX(8.0), 52, 48, HSL(6, 1, 2), HSL(7, 1, 7), HSL(0, 1, 13), 0 },
    { "Titan",    FX(1.35), FX(2.1), FX(3.1), FX(0.15), FX(2.0), 24, 42, HSL(7, 1, 5), HSL(7, 1, 2), HSL(7, 1, 9),  0 },
};

/* sines of 0, 15, .. 345 degrees */
const int32_t lander_sine[LANDER_ANGLES] = {
    0, 16962, 32768, 46341, 56756, 63303, 65536, 63303, 56756, 46341, 32768, 16962,
    0, -16962, -32768, -46341, -56756, -63303, -65536, -63303, -56756, -46341, -32768, -16962,
};
#define SIN(a) (lander_sine[(a) % LANDER_ANGLES])
#define COS(a) (lander_sine[((a) + 6) % LANDER_ANGLES])

static int32_t mul(int32_t a, int32_t b) { return (int32_t)(((int64_t)a * b) >> 16); }

void lander_turn(int angle, int32_t x, int32_t y, int32_t *ox, int32_t *oy)
{
    int32_t s = SIN(angle), c = COS(angle);
    *ox = mul(x, c) - mul(y, s);
    *oy = mul(x, s) + mul(y, c);
}

/* ---- sites ------------------------------------------------------------------------------- */

static uint32_t rnd(uint32_t *s)
{
    uint32_t v = *s;
    v ^= v << 13; v ^= v >> 17; v ^= v << 5;
    return *s = v;
}
static int below(uint32_t *s, int n) { return n > 0 ? (int)((rnd(s) >> 8) % (uint32_t)n) : 0; }

#define TOP 112         /* the ground keeps between these lines */
#define BOTTOM 222
#define KNOTS 64        /* the hills are laid out at 65 points 5 columns apart */
#define STEEP 4         /* beside a pad the ground rises or falls at most this much a column */

void lander_site(struct lander *L)
{
    const struct lander_world *w = L->world;
    uint32_t seed = (uint32_t)L->site * 2654435761u ^ (uint32_t)(w - lander_worlds + 1) * 40503u ^ 0x9E3779B9u;
    if (!seed) seed = 1;
    for (int i = 0; i < 8; i++) rnd(&seed);
    int hard = L->site < 1 ? 0 : L->site > 10 ? 9 : L->site - 1;      /* 0 at site 1, 9 from site 10 on */

    /* hills: the two ends, then the middle of each stretch moved up or down by less each time */
    int knot[KNOTS + 1];
    int amp = w->hills + 3 * hard, mid = (TOP + BOTTOM) / 2;
    knot[0] = mid + below(&seed, 2 * amp + 1) - amp;
    knot[KNOTS] = mid + below(&seed, 2 * amp + 1) - amp;
    for (int step = KNOTS; step > 1; step /= 2) {
        for (int i = step / 2; i < KNOTS; i += step)
            knot[i] = (knot[i - step / 2] + knot[i + step / 2]) / 2 + below(&seed, 2 * amp + 1) - amp;
        amp = amp * w->rough / 100;
    }
    /* fit them between TOP and BOTTOM: squeezed if they are too tall, then set as low as a throw of the dice says */
    int lo = knot[0], hi = knot[0];
    for (int i = 1; i <= KNOTS; i++) {
        if (knot[i] < lo) lo = knot[i];
        if (knot[i] > hi) hi = knot[i];
    }
    int tall = hi - lo, room = BOTTOM - TOP;
    if (tall > room) {
        for (int i = 0; i <= KNOTS; i++) knot[i] = lo + (knot[i] - lo) * room / tall;
        tall = room;
    }
    int shift = BOTTOM - below(&seed, (room - tall) / 2 + 1) - tall - lo;
    for (int x = 0; x < LANDER_W; x++) {
        int i = x / 5, f = x % 5;
        L->ground[x] = (int16_t)(knot[i] + (knot[i + 1] - knot[i]) * f / 5 + shift);
    }

    /* pads: one in each third of the site, the widths dealt out by the site number */
    static const uint8_t deal[6][3] = { {0,1,2}, {0,2,1}, {1,0,2}, {1,2,0}, {2,0,1}, {2,1,0} };
    const uint8_t *d = deal[below(&seed, 6)];
    int width[3] = { 36, 32 - 8 * hard / 9, 28 - 8 * hard / 9 };
    static const uint8_t mult[3] = { 1, 2, 5 };
    for (int z = 0; z < LANDER_PADS; z++) {
        struct lander_pad *p = &L->pad[z];
        p->w = (int16_t)width[d[z]];
        p->mult = mult[d[z]];
        p->x = (int16_t)(16 + 96 * z + 4 + below(&seed, 96 - 8 - p->w));
        int y = L->ground[p->x + p->w / 2];
        for (int x = p->x; x < p->x + p->w; x++) L->ground[x] = (int16_t)y;
    }
    /* no cliff at a pad's edge: ease the ground beside it, as far as the next pad */
    for (int z = 0; z < LANDER_PADS; z++) {
        const struct lander_pad *p = &L->pad[z];
        int stop = z ? L->pad[z - 1].x + L->pad[z - 1].w : 0;
        for (int x = p->x - 1; x >= stop; x--) {
            int n = L->ground[x + 1];
            if (L->ground[x] > n + STEEP) L->ground[x] = (int16_t)(n + STEEP);
            else if (L->ground[x] < n - STEEP) L->ground[x] = (int16_t)(n - STEEP);
            else break;
        }
        stop = z < LANDER_PADS - 1 ? L->pad[z + 1].x : LANDER_W;
        for (int x = p->x + p->w; x < stop; x++) {
            int n = L->ground[x - 1];
            if (L->ground[x] > n + STEEP) L->ground[x] = (int16_t)(n + STEEP);
            else if (L->ground[x] < n - STEEP) L->ground[x] = (int16_t)(n - STEEP);
            else break;
        }
    }
    /* wind: a tenth of a meter a second at a time, either way, stronger at later sites */
    int most = (int)(mul(w->wind, FX(10)) >> 16) * (4 + hard) / 13;
    L->wind = most ? (below(&seed, 2 * most + 1) - most) * (ONE / 10) : 0;
    lander_start(L);
}

void lander_start(struct lander *L)
{
    L->x = FX(24);
    L->y = FX(52);
    L->vx = FX(10);
    L->vy = 0;
    L->angle = 0;
    L->turn_wait = 0;
    L->burning = 0;
    L->state = LS_FLYING;
    L->auto_final = L->auto_wait = 0;
    L->height = (int16_t)(L->ground[24] - 52 - LANDER_SOLE);
}

void lander_new_game(struct lander *L, const struct lander_world *w, int site)
{
    L->world = w;
    L->site = (uint16_t)(site < 1 ? 1 : site);
    L->landers = LANDER_LIVES;
    L->landings = L->crashes = 0;
    L->score = L->gained = 0;
    L->fuel = LANDER_TANK;
    lander_site(L);
}

/* ---- the flight -------------------------------------------------------------------------- */

int32_t lander_thrust(const struct lander *L)
{
    const struct lander_world *w = L->world;
    return w->thrust_full + (w->thrust_empty - w->thrust_full) / LANDER_TANK * (LANDER_TANK - L->fuel);
}

int lander_fuel_percent(const struct lander *L)
{
    return (int)((long)L->fuel * 100 / LANDER_TANK);
}

/* The points of the lander that can touch something: the two soles first, then the body. */
static const int8_t hull[][2] = {
    { -LANDER_FOOT, LANDER_SOLE }, { LANDER_FOOT, LANDER_SOLE }, { -6, -4 }, { 6, -4 }, { 0, -7 }, { -6, 1 }, { 6, 1 },
};

/* The least distance from a point of the hull down to the ground under it. Where the
 * points are at each tilt is worked out once. */
#define HULL (sizeof hull / sizeof hull[0])
static int32_t hull_at[LANDER_ANGLES][HULL][2];
static uint8_t hull_made;

static int32_t clearance(const struct lander *L)
{
    if (!hull_made) {
        for (int a = 0; a < LANDER_ANGLES; a++)
            for (unsigned i = 0; i < HULL; i++)
                lander_turn(a, hull[i][0] * ONE, hull[i][1] * ONE, &hull_at[a][i][0], &hull_at[a][i][1]);
        hull_made = 1;
    }
    int32_t least = 0x7FFFFFFF;
    for (unsigned i = 0; i < HULL; i++) {
        const int32_t *at = hull_at[L->angle][i];
        int col = (int)((L->x + at[0]) >> 16);
        if (col < 0) col = 0;
        if (col >= LANDER_W) col = LANDER_W - 1;
        int32_t gap = (int32_t)L->ground[col] * ONE - (L->y + at[1]);
        if (gap < least) least = gap;
    }
    return least;
}

static const struct lander_pad *pad_under(const struct lander *L)
{
    int cx = (int)(L->x >> 16);
    for (int z = 0; z < LANDER_PADS; z++) {
        const struct lander_pad *p = &L->pad[z];
        if (cx - LANDER_FOOT >= p->x && cx + LANDER_FOOT < p->x + p->w) return p;
    }
    return 0;
}

int lander_step(struct lander *L, int controls)
{
    if (L->state != LS_FLYING) return L->state;
    const struct lander_world *w = L->world;

    int turn = (controls & LC_RIGHT ? 1 : 0) - (controls & LC_LEFT ? 1 : 0);
    if (!turn) L->turn_wait = 0;
    else if (L->turn_wait) L->turn_wait--;
    else {
        L->angle = (uint8_t)((L->angle + LANDER_ANGLES + turn) % LANDER_ANGLES);
        L->turn_wait = LANDER_TURN - 1;
    }

    int32_t ax = 0, ay = w->gravity;
    L->burning = (controls & LC_BURN) && L->fuel > 0;
    if (L->burning) {
        int32_t t = lander_thrust(L);
        ax += mul(t, SIN(L->angle));
        ay -= mul(t, COS(L->angle));
        L->fuel--;
    }
    if (w->drag) {
        ax -= mul(w->drag, L->vx - L->wind);
        ay -= mul(w->drag, L->vy);
    }
    L->vx += ax / 60;
    L->vy += ay / 60;
    L->x += L->vx / 60;
    L->y += L->vy / 60;
    /* the sides of the site and the top of the sky are soft walls */
    if (L->x < FX(8))   { L->x = FX(8);   if (L->vx < 0) L->vx = 0; }
    if (L->x > FX(311)) { L->x = FX(311); if (L->vx > 0) L->vx = 0; }
    if (L->y < FX(-40)) { L->y = FX(-40); if (L->vy < 0) L->vy = 0; }

    int32_t gap = clearance(L);
    L->height = (int16_t)(gap > 0 ? gap >> 16 : 0);
    if (gap > 0) return LS_FLYING;

    const struct lander_pad *p = pad_under(L);
    int32_t across = L->vx < 0 ? -L->vx : L->vx;
    if (L->vy >= LANDER_SAFE_DOWN || across >= LANDER_SAFE_ACROSS) L->state = LS_FAST;
    else if (L->angle != 0 && L->angle != 1 && L->angle != LANDER_ANGLES - 1) L->state = LS_TILTED;
    else if (!p) L->state = LS_MISSED;
    else {
        L->state = LS_LANDED;
        L->angle = 0;
        L->y = (int32_t)(L->ground[p->x] - LANDER_SOLE) * ONE;
        L->vx = L->vy = 0;
        L->gained = 10uL * (uint32_t)lander_fuel_percent(L) * p->mult;
        L->mult = p->mult;
        L->score += L->gained;
        L->landings++;
        /* a little fuel for the pad, taken on before the next site */
        long more = L->fuel + (long)LANDER_TANK * 5 * p->mult / 100;
        L->fuel = (int16_t)(more > LANDER_TANK ? LANDER_TANK : more);
    }
    L->burning = 0;
    return L->state;
}

int lander_after(struct lander *L)
{
    if (L->state == LS_FLYING) return 1;
    if (L->state == LS_LANDED) {
        L->site++;
        lander_site(L);
        return 1;
    }
    L->crashes++;
    if (L->landers) L->landers--;
    if (!L->landers) return 0;
    L->fuel = LANDER_TANK;
    lander_start(L);
    return 1;
}

/* ---- the automatic pilot ----------------------------------------------------------------- */

/* the square root of a 16.16 number, to 8 bits of fraction */
static int32_t root(int32_t v)
{
    if (v <= 0) return 0;
    uint32_t n = (uint32_t)v, r = 0, bit = 1uL << 30;
    while (bit > n) bit >>= 2;
    while (bit) {
        if (n >= r + bit) { n -= r + bit; r = (r >> 1) + bit; }
        else r >>= 1;
        bit >>= 2;
    }
    return (int32_t)(r << 8);
}

/* It flies as a careful person would: across to the pad at a height that clears everything
 * between, slowing as it nears, then straight down, slower the lower it is. The engine
 * holds the speed downward at what the height allows, and the tilt holds the speed across. */
int lander_auto(struct lander *L)
{
    const struct lander_world *w = L->world;
    const struct lander_pad *p = &L->pad[0];
    for (int z = 1; z < LANDER_PADS; z++) if (L->pad[z].w > p->w) p = &L->pad[z];
    int cx = (int)(L->x >> 16), tx = p->x + p->w / 2, dx = tx - cx, far = dx < 0 ? -dx : dx;
    int32_t across = L->vx < 0 ? -L->vx : L->vx;

    if (!L->auto_final) { if (far <= 3 && across < FX(0.6)) L->auto_final = 1; }
    else if (far > 7) L->auto_final = 0;

    int floor = L->ground[p->x];
    if (!L->auto_final) {
        if (!L->auto_wait) {            /* the highest ground on the way, looked for every eighth step */
            int lo = (cx < tx ? cx : tx) - 18, hi = (cx > tx ? cx : tx) + 18;
            if (lo < 0) lo = 0;
            if (hi >= LANDER_W) hi = LANDER_W - 1;
            for (int x = lo; x <= hi; x++) if (L->ground[x] < floor) floor = L->ground[x];
            L->auto_floor = (int16_t)(floor - 24);
            L->auto_wait = 8;
        }
        L->auto_wait--;
        floor = L->auto_floor;
    }
    int32_t h = (int32_t)(floor - LANDER_SOLE) * ONE - L->y;      /* above the floor */
    int32_t slow = (lander_thrust(L) - w->gravity) / 2;           /* braking to count on */
    int32_t down;
    if (L->auto_final) h -= FX(3);                                /* the last 3 m at a walking pace: a tilted foot is lower than the middle */
    if (h <= 0) down = L->auto_final ? FX(1.0) : FX(-3.0);
    else {
        if (h > FX(150)) h = FX(150);
        down = root(2 * mul(slow, h) + (L->auto_final ? FX(1.0) : 0));
        if (down > FX(12)) down = FX(12);
    }

    int32_t want;
    if (L->auto_final) want = dx * (ONE / 4);
    else {
        want = root(mul(w->gravity, far * ONE) / 2);
        if (want > FX(8)) want = FX(8);
        if (want > far * (ONE / 4)) want = far * (ONE / 4);         /* gently for the last few meters */
        if (dx < 0) want = -want;
    }
    int32_t err = want - L->vx;
    int tilt = err > FX(2.5) ? 2 : err > FX(0.3) ? 1 : err < FX(-2.5) ? -2 : err < FX(-0.3) ? -1 : 0;
    int aim = (tilt + LANDER_ANGLES) % LANDER_ANGLES;
    int c = 0;
    int turn = (aim - L->angle + LANDER_ANGLES) % LANDER_ANGLES;
    if (turn) c |= turn <= LANDER_ANGLES / 2 ? LC_RIGHT : LC_LEFT;

    if (L->vy > down) c |= LC_BURN;
    else if (tilt && L->angle == aim && (err > FX(2.5) || err < FX(-2.5)) && L->vy > down - FX(1.5)) c |= LC_BURN;
    return c;
}
