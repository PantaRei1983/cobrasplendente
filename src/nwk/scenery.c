/* scenery.c -- the games' scenery to the horizon, to the sides of a wide screen, and finely made from far off: src/scene.h for the NWK-TR games.
 *
 * A course is some large pieces, each with one coarse model for all of it and the finer parts that take its place once the camera is near, and the rest by cells
 * on the ground. For every picture one function goes through them, for the camera's planes and range it finds at 3820: two planes at the sides (some 50 degrees),
 * the direction, the place, how far and how high. The arcade lets nothing through beyond 32768 units, 24576 or 16384 by the kind of course. The mirror's camera
 * sees 4096 and is left alone. All this is data in memory: it is changed there just before the function runs.
 *
 * A course of Thrill Drive is some fifty sections along the road. The pieces of the section the car is in, of the one before and of the next stand in a table of
 * 256, filled again whenever the car comes into another; that is as far as one sees. Here as many more sections ahead are let in as the table holds. */
#include "nwk.h"
#include "scenery.h"
#include "../scene.h"
#include "../wide.h"
#include <math.h>
#include <string.h>

enum { LEFT = 0x3820, RIGHT = 0x382c, AHEAD = 0x3838, RANGE = 0x3854, HEIGHT = 0x3858, FAR_OFF = 0x18000, HILLS = 0x8000, FINE = 60000, PIECES = 256 };
static CodeFn draw, seen[2];
static uint32_t kind_at, kind;                 /* the course's kind, set aside for one picture */
static int32_t horizon = FAR_OFF;

static inline uint8_t *ram(uint32_t a) { return nwk_ram + (a & 0x3fffff); }
static inline int32_t get(uint32_t a) { return (int32_t)be32(ram(a)); }
static inline void set(uint32_t a, int32_t v) { pbe32(ram(a), (uint32_t)v); }

/* the two side planes further apart, by the screen's shape; and the range */
static void widen(void)
{
    static int32_t mine[4];
    if (!scene_far || get(RANGE) < 0x4000) return;
    if (get(RANGE) == 0x6000 || get(RANGE) == 0x8000 || get(RANGE) == 24000) { if (get(HEIGHT) >= 0x4000) set(HEIGHT, horizon); set(RANGE, horizon); }
    if (wide_k == 1) return;
    const int32_t now[4] = { get(LEFT), get(LEFT + 8), get(RIGHT), get(RIGHT + 8) };
    if (!memcmp(now, mine, sizeof now)) return;
    const double x = get(AHEAD) / 16384.0, z = get(AHEAD + 8) / 16384.0, s = (now[0] * x + now[1] * z) / 16384;
    if (s < 0.5 || s > 0.95) return;
    const double a = atan(s / sqrt(1 - s * s) * wide_k), sn = sin(a) * 16384, cs = cos(a) * 16384;
    mine[0] = (int32_t)lrint(x * sn + z * cs); mine[1] = (int32_t)lrint(z * sn - x * cs); mine[2] = (int32_t)lrint(x * sn - z * cs); mine[3] = (int32_t)lrint(z * sn + x * cs);
    set(LEFT, mine[0]); set(LEFT + 8, mine[1]); set(RIGHT, mine[2]); set(RIGHT + 8, mine[3]);
}

/* how near a large piece's parts take over: in Racing Jam in hundreds of units and its size besides, in Chapter II in units */
static void finer(uint32_t scene)
{
    static struct { uint32_t at; uint16_t was, mine; } kept[PIECES];
    const uint32_t first = (uint32_t)(get(scene + 0x1c) + 48 * get(scene + 0x24)); const int n = get(scene + 0x28); const uint16_t fine = nwk == &nwk_games[1] ? FINE : FINE / 100;
    for (int i = 0; i < n && i < PIECES; i++) {
        const uint32_t at = first + 48 * (uint32_t)i + 6; const uint16_t v = be16(ram(at)); const bool ours = kept[i].at == at && kept[i].mine == v; const uint16_t was = ours ? kept[i].was : v;
        const uint16_t to = scene_fine && was && was < fine ? fine : was;
        if (to != v) pbe16(ram(at), to);
        kept[i].at = at; kept[i].was = was; kept[i].mine = to;
    }
}
static uint32_t draw_more(Cpu *c, uint32_t pc)
{
    const uint32_t scene = c->g.r[3], cam = c->g.r[4]; const bool two = nwk == &nwk_games[1];
    scenery_restore();
    finer(scene);
    if (scene_far && get(cam + 0x1c) >= 0x4000) {
        const int32_t k = get(scene); const uint32_t table = (uint32_t)(two ? get(c->g.r[2] + 0x188) : 0); const int how = two ? (int8_t)*ram(table + (uint32_t)k) : k == 0 ? 1 : k == 2 || k == 3 ? 2 : 0;
        if (how == 2) {                        /* hills: another kind's number, that sets no range of its own; what is high above or below stays out */
            int32_t other = 1; if (two) for (other = 4; other < 64 && *ram(table + (uint32_t)other); other++) { }
            if (other < 64) { kind_at = scene; kind = (uint32_t)k; set(scene, other); horizon = HILLS; widen(); }
        } else { const int32_t cap = two ? 24000 : 0x6000; if (how == 1 && get(cam + 0x1c) > cap) set(cam + 0x1c, cap); horizon = FAR_OFF; widen(); }
    }
    return draw(c, pc);
}
void scenery_restore(void) { if (kind_at) { set(kind_at, (int32_t)kind); kind_at = 0; } }
static uint32_t seen0(Cpu *c, uint32_t pc) { widen(); return seen[0](c, pc); }
static uint32_t seen1(Cpu *c, uint32_t pc) { widen(); return seen[1](c, pc); }
/* ---- Thrill Drive */
enum { TABLE = 236 /* of 256: some stay for what comes and goes */, LISTS = 16, LIST_MOST = 10000 };
static CodeFn sections, look[2];
static int16_t half_(uint32_t a) { return (int16_t)be16(ram(a)); }
/* The function at 1ff98: from the section, the ones near it (8), those further off, shown coarsely where a course has such pieces (28), and what is new in either
 * (48, 68), each a list that ends with -1. Then the pieces of what is not in the lists any more go, and those of the new ones come */
static int place(int i, int last) { return i < 0 ? i + last : i > last ? i - last - 1 : i; }        /* round the course, as the game counts */
static uint32_t sections_more(Cpu *c, uint32_t pc)
{
    const uint32_t r2 = c->g.r[2], s = (uint32_t)get(r2 + 0x1f4), game_ = (uint32_t)get(r2 + 0x2c), course = (uint32_t)get(r2 + 0x1f0) + 20 * (uint32_t)(int8_t)*ram(game_ + 0xb5);
    const int now = (int32_t)c->g.r[3], last = half_(s + 2), all = last + 1; int near = 1, far = 4, count[2][128] = { { 0 } };
    if ((!scene_far && !scene_fine) || all < 12 || all > 128 || nwk_list_words > LIST_MOST) return sections(c, pc);
    for (int k = 0; k < 2; k++) {
        uint32_t e = (uint32_t)get(course + 4 + 4 * (uint32_t)k); if (!e) continue;
        for (int n = 0; n < 4000 && half_(e) != -1; n++, e += 0x1c) { const int at = half_(e + 0x18); if (!half_(e + 0x16) && at >= 0 && at < all) count[k][at]++; }
    }
    const bool coarse = get(course + 8) != 0;
    for (int more = 1; more; ) {               /* one section more, while they fit */
        more = 0;
        for (int k = 0; k < 2; k++) {
            const int n = near + (k == 0 && (scene_fine || !coarse)), f = far + (k == 1 && scene_far && coarse), most = f > n ? f : n; int sum = 0;
            if ((n == near && f == far) || n > 10 || most > LISTS - 3 || most + 5 > all) continue;
            for (int i = -4; i <= most; i++) { const int at = place(now + i, last); sum += i >= -1 && i <= n ? count[0][at] : count[1][at]; }
            if (sum <= TABLE) { near = n; far = f; more = 1; }
        }
    }
    int16_t list[2][LISTS], fresh[2][LISTS]; int n[2] = { 0, 0 }, m[2] = { 0, 0 };
    memset(list, -1, sizeof list); memset(fresh, -1, sizeof fresh);
    for (int i = -4; i <= (far > near ? far : near); i++) {
        const int at = place(now + i, last), k = i >= -1 && i <= near ? 0 : 1; bool had = false;
        if (n[k] >= LISTS - 1) continue;
        list[k][n[k]++] = (int16_t)at;
        for (uint32_t j = 0; j < LISTS && half_(s + 8 + 0x20 * (uint32_t)k + 2 * j) != -1; j++) if (half_(s + 8 + 0x20 * (uint32_t)k + 2 * j) == at) had = true;
        if (!had) fresh[k][m[k]++] = (int16_t)at;
    }
    for (uint32_t k = 0; k < 2; k++) for (uint32_t j = 0; j < LISTS; j++) { pbe16(ram(s + 8 + 0x20 * k + 2 * j), (uint16_t)list[k][j]); pbe16(ram(s + 0x48 + 0x20 * k + 2 * j), (uint16_t)fresh[k][j]); }
    c->left -= 2000;
    return c->g.lr;
}
/* A camera, the driver's or the mirror's, set up anew for each picture: how far it sees (74), how wide at the sides (64, for 256 ahead), the same as a plane (84,
 * 88, its length 8c) */
static void look_on(uint32_t r2)
{
    static int32_t made[8]; static int at;
    const uint32_t k = (uint32_t)get(r2 + 0x7c); const int32_t side = get(k + 0x64);
    if (!scene_far) return;
    for (int i = 0; i < 8; i++) if (made[i] == side && get(k + 0x74) >= 0x4000) return;
    const double far = get(k + 0x88) * (double)wide_k, a = get(k + 0x84);
    set(k + 0x74, get(k + 0x74) > 0x2000 ? 0x7000 : 0x4000);
    set(k + 0x64, made[at] = (int32_t)lrint(side * (double)wide_k)); at = (at + 1) & 7;
    set(k + 0x88, (int32_t)lrint(far)); set(k + 0x8c, (int32_t)lrint(sqrt(a * a + far * far)));
}
static uint32_t look0(Cpu *c, uint32_t pc) { look_on(c->g.r[2]); return look[0](c, pc); }
static uint32_t look1(Cpu *c, uint32_t pc) { look_on(c->g.r[2]); return look[1](c, pc); }

void scenery_install(Cpu *c)                   /* the function that draws the course, and those asked whether a car or another thing is to be seen */
{
    if (nwk == &nwk_games[0]) { ppc_hook(c, 0x80028f68, &draw, draw_more); ppc_hook(c, 0x80028e94, &seen[0], seen0); }
    else if (nwk == &nwk_games[1]) { ppc_hook(c, 0x800298b0, &draw, draw_more); ppc_hook(c, 0x80028cd0, &seen[0], seen0); ppc_hook(c, 0x80035424, &seen[1], seen1); }
    else { ppc_hook(c, 0x8001ff98, &sections, sections_more); ppc_hook(c, 0x8000ded8, &look[0], look0); ppc_hook(c, 0x8000d860, &look[1], look1); }
}
