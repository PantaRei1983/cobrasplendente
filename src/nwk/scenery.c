/* scenery.c -- the games' scenery to the horizon, to the sides of a wide screen, and finely made from far off: src/scene.h for the NWK-TR games.
 *
 * A course is some large pieces, each with one coarse model for all of it and the finer parts that take its place once the camera is near, and the rest by cells
 * on the ground. For every picture one function goes through them, for the camera's planes and range it finds at 3820: two planes at the sides (some 50 degrees),
 * the direction, the place, how far and how high. The arcade lets nothing through beyond 32768 units, 24576 or 16384 by the kind of course. The mirror's camera
 * sees 4096 and is left alone. All this is data in memory: it is changed there just before the function runs.
 *
 * A course of Thrill Drive is some forty or fifty sections along the road. The pieces of the section the car is in, of the one before and of the next stand in a
 * table of 256, filled again whenever the car comes into another, and are shown from 14336 units on: a block or two. The rest is drawn here besides. */
#include "nwk.h"
#include "scenery.h"
#include "../scene.h"
#include "../wide.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { LEFT = 0x3820, RIGHT = 0x382c, AHEAD = 0x3838, RANGE = 0x3854, HEIGHT = 0x3858, FAR_OFF = 0x18000, HILLS = 0x8000, FINE = 60000, PIECES = 256 };
enum { DRAW = 0x8001f8b0, MINE = 0x60000000 /* where the 403 finds our tables */, ENTRY = 0x28, ALL = 4096, MOST = 1536, FARTHER = 0xb000, LIST_MOST = 13500 /* of 16384 words */, WORDS = 9, PIECE_TIME = 130, AGAIN = 10 /* pieces made anew in a picture */, NEAR = 9000 /* what is not farther is left to the game */ };
typedef struct { int32_t x, y, z; int16_t section, also, r; uint8_t entry[ENTRY]; } Piece;           /* also: the way back has the same pieces once more, as another section */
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
static const float small[3] = { 0, 200, 400 };              /* not drawn: what is smaller than half the picture's width divided by this */
static int16_t half_(uint32_t a) { return (int16_t)be16(ram(a)); }
/* A camera, the driver's or the mirror's, set up anew for each picture: how far it sees (74, and 7c for what moves), how wide at the sides (64, for 256 ahead), the
 * same as a plane (84, 88, its length 8c) */
static void look_on(uint32_t r2)
{
    static int32_t made[8]; static int at;
    const uint32_t k = (uint32_t)get(r2 + 0x7c); const int32_t side = get(k + 0x64);
    const int32_t reach = get(k + 0x74); const bool known = nwk_reach && (reach >= 0x4000 || reach & 1);          /* the same picture's */
    if (nwk_reach && !known) { const bool ahead = reach > 0x2000; if (ahead) set(k + 0x7c, FARTHER); set(k + 0x74, ahead ? FARTHER : nwk_reach == 2 ? 0x4000 : reach | 1); }
    if (known || !scene_far || wide_k == 1) return;
    if (!nwk_reach) for (int i = 0; i < 8; i++) if (made[i] == side) return;
    const double far = get(k + 0x88) * (double)wide_k, a = get(k + 0x84);
    set(k + 0x64, made[at] = (int32_t)lrint(side * (double)wide_k)); at = (at + 1) & 7;
    set(k + 0x88, (int32_t)lrint(far)); set(k + 0x8c, (int32_t)lrint(sqrt(a * a + far * far)));
}
typedef struct { float side[3], ahead[3], wide, lean; int32_t at[3]; } Eye;
static Eye eye_of(uint32_t k)
{
    const float drawn = nwk_view_width;           /* from behind the car one sees wider than the 403's planes say */
    Eye e = { .wide = (float)get(k + 0x64) / 256, .at = { get(k + 0x48), get(k + 0x4c), get(k + 0x50) } };
    if (drawn > e.wide && drawn < 6) e.wide = drawn;
    e.lean = sqrtf(1 + e.wide * e.wide);
    for (uint32_t i = 0; i < 3; i++) { e.side[i] = (float)get(k + 0x18 + 12 * i) / 32768; e.ahead[i] = (float)-get(k + 0x20 + 12 * i) / 32768; }
    return e;
}
/* how far ahead a thing is, or -1 when it is not to be seen: behind, at the sides, too small. The game's own reckoning goes wrong beyond 65536 units */
static float sees(const Eye *e, int32_t x_, int32_t y_, int32_t z_, float r)
{
    const float x = (float)(x_ - e->at[0]), y = (float)(y_ - e->at[1]), z = (float)(z_ - e->at[2]), d = x * e->ahead[0] + y * e->ahead[1] + z * e->ahead[2];
    if (d < -r || (nwk_reach && d - r > far_fade[nwk_reach][1]) || fabsf(x * e->side[0] + y * e->side[1] + z * e->side[2]) > d * e->wide + r * e->lean || r * small[nwk_reach] < d * e->wide) return -1;
    return d > 0 ? d : 0;
}
/* The rest of the course. The function at 1f8b0 goes through the table of pieces and writes what is to be seen of them into the list for the SHARC. It runs some
 * times more before that here, with tables of our own: the pieces of all the sections that are not in the game's, of those the camera has before it, and the
 * largest first if there is no room for all. It returns to its own first line then, until it is itself again. A record of a piece (1c long): model, place, turns,
 * kind, section; an entry (28 long), as the function at 1fe2c makes it: flags, section, model, height and radius, place, and nine numbers if it is turned */
static Piece piece[ALL]; static int pieces; static uint32_t pieces_of;
static uint8_t mine_[0x10000]; static int chosen;
static CodeFn draw_table, look[2]; static bool ours;
/* the piece that stands there, or -1 */
static int16_t shelf[1024], nextto[ALL];
static unsigned shelf_of(int32_t x, int32_t z) { return ((uint32_t)x * 2654435761u ^ (uint32_t)z * 2246822519u) >> 22; }
static int piece_at(int32_t x, int32_t y, int32_t z, int r) { int i = shelf[shelf_of(x, z)]; while (i >= 0 && (piece[i].x != x || piece[i].y != y || piece[i].z != z || piece[i].r != r)) i = nextto[i]; return i; }
static void course_read(uint32_t r2, uint32_t course)
{
    const uint32_t models = (uint32_t)get(course + 0x10), sine = (uint32_t)get(r2 + 0x38); uint32_t e = (uint32_t)get(course + 4);
    static uint32_t from[ALL]; for (int i = 0; i < 1024; i++) shelf[i] = -1; pieces = 0; pieces_of = course;
    for (int n = 0; n < ALL && half_(e) != -1; n++, e += 0x1c) {
        if (half_(e + 0x16)) continue;         /* what can be run down or changes: the game has all of it at hand, and draws it by itself */
        int twin = 0; while (twin < pieces && memcmp(ram(from[twin]), ram(e), 0x16)) twin++;
        if (twin < pieces) { piece[twin].also = half_(e + 0x18); continue; }
        from[pieces] = e; Piece *const p = &piece[pieces++]; uint8_t *const t = p->entry; const uint32_t k = models + ((uint32_t)(half_(e) - 0x498) & 0x3ff) * 4;
        *p = (Piece){ .x = get(e + 4), .y = get(e + 8), .z = get(e + 12), .section = half_(e + 0x18), .also = -1, .r = half_(k) };
        const int rx = half_(e + 0x10), ry = half_(e + 0x12), rz = half_(e + 0x14); const bool turned = rx || ry || rz;
        int16_t *const on = &shelf[shelf_of(p->x, p->z)]; nextto[p - piece] = *on; *on = (int16_t)(p - piece);
        t[0] = turned ? 0x80 : 0xa0; t[1] = (uint8_t)p->section; memcpy(t + 2, ram(e), 2); memcpy(t + 4, ram(k + 2), 2); memcpy(t + 6, ram(k), 2); memcpy(t + 8, ram(e + 4), 12);
        if (!turned) continue;
        const int sa = half_(sine + 2 * (uint32_t)(rz & 0xfff)), ca = half_(sine + 0x800 + 2 * (uint32_t)(rz & 0xfff)), sb = half_(sine + 2 * (uint32_t)(ry & 0xfff)), cb = half_(sine + 0x800 + 2 * (uint32_t)(ry & 0xfff)),
            sc = half_(sine + 2 * (uint32_t)(rx & 0xfff)), cc = half_(sine + 0x800 + 2 * (uint32_t)(rx & 0xfff)), u = ca * sb >> 15, v = sa * sb >> 15;
        const int m[9] = { cb * ca >> 15, cb * sa >> 15, -sb, (sc * u >> 15) - (cc * sa >> 15), (ca * cc >> 15) + (sc * v >> 15), cb * sc >> 15, (sa * sc >> 15) + (cc * u >> 15), (cc * v >> 15) - (ca * sc >> 15), cb * cc >> 15 };
        for (int i = 0; i < 9; i++) pbe16(t + 0x14 + 2 * i, (uint16_t)m[i]);
    }
}
typedef struct { float d, size; int i; } Seen;
static int larger(const void *a, const void *b) { const float x = ((const Seen *)a)->size, y = ((const Seen *)b)->size; return x > y ? -1 : x < y; }
static int farther(const void *a, const void *b) { const float x = ((const Seen *)a)->d, y = ((const Seen *)b)->d; return x > y ? -1 : x < y; }
static void choose(uint32_t r2)
{
    static Seen seen_[ALL], old_[ALL]; FarList *const l_ = &far_making; int nold = 0; const uint32_t s = (uint32_t)get(r2 + 0x1f4); const Eye e = eye_of((uint32_t)get(r2 + 0x7c)); bool theirs[256] = { false }; int n = 0;
    l_->nkept = l_->nsent = 0;
    for (uint32_t j = 0; j < 16 && half_(s + 8 + 2 * j) != -1; j++) theirs[half_(s + 8 + 2 * j) & 255] = true;
    for (int i = 0; i < pieces; i++) {
        const Piece *const p = &piece[i]; const bool near = theirs[p->section & 255] || p->also >= 0 && theirs[p->also & 255]; if (near && !far_keeps) continue;
        const float d = sees(&e, p->x, p->y, p->z, p->r);
        if (d < 0 || near && d < NEAR) continue;
        const float dx = (float)(e.at[0] - p->x), dy = (float)(e.at[1] - p->y), dz = (float)(e.at[2] - p->z), l = sqrtf(dx * dx + dy * dy + dz * dz) + 1, to[3] = { dx / l, dy / l, dz / l }, size = (float)p->r / (d + 1);
        const float old = far_keeps && d > p->r + 256 ? far_staleness(i, to, size) : -1;             /* not what the camera is in: that is cut at its sides */
        if (old >= 0 && l_->nkept < FAR_MOST) { l_->kept[l_->nkept++] = (int16_t)i; if (old >= 1) old_[nold++] = (Seen){ d, old * size, i }; }
        else seen_[n++] = (Seen){ d, size, i };
    }
    /* of what is kept and old some is made anew: then it is in the list, and not shown from what is kept */
    if (nold > AGAIN) { qsort(old_, (size_t)nold, sizeof *old_, larger); nold = AGAIN; }
    for (int i = 0; i < nold; i++) { seen_[n++] = old_[i]; for (int k = 0; k < l_->nkept; k++) if (l_->kept[k] == old_[i].i) { l_->kept[k] = l_->kept[--l_->nkept]; break; } }
    /* the last list without what was put into it here, and how many pieces fit besides */
    int room = (LIST_MOST - ((int)nwk_list_words - WORDS * chosen)) / WORDS; if (room > MOST) room = MOST; if (room < 0) room = 0;
    if (n > room) { qsort(seen_, (size_t)n, sizeof *seen_, larger); n = room; }
    qsort(seen_, (size_t)n, sizeof *seen_, farther);         /* the farthest first: some have holes to see through */
    memset(mine_, 0, sizeof mine_); chosen = n;
    for (int i = 0; i < n; i++) { memcpy(mine_ + ENTRY * i, piece[seen_[i].i].entry, ENTRY); l_->sent[l_->nsent++] = (int16_t)seen_[i].i; }
    for (uint32_t i = 0; i < 3; i++) { l_->v.side[i] = e.side[i]; l_->v.ahead[i] = e.ahead[i]; l_->v.up[i] = (float)get((uint32_t)get(r2 + 0x7c) + 0x1c + 12 * i) / 32768; l_->v.at[i] = e.at[i]; }
    l_->any = true;
}
float far_radius(int i) { return piece[i].r; }
void far_place(int i, int32_t at[3]) { at[0] = piece[i].x; at[1] = piece[i].y; at[2] = piece[i].z; }
FarList far_making; bool far_keeps; const float far_fade[3][2] = { { 0, 0 }, { 60000, 95000 }, { 110000, 170000 } };
static uint32_t list_at(uint32_t r2) { return ((uint32_t)get((uint32_t)get((uint32_t)get(r2 + 8)) + 0x18) & 0xffff) / 2; }           /* where the 403 writes next, in halfwords */
static uint32_t draw_all(Cpu *c, uint32_t pc)
{
    const uint32_t r2 = c->g.r[2]; static uint32_t back, table; static int pass, passes;
    if (!ours || c->g.lr != DRAW) {            /* the game calls it */
        ours = false; nwk_quick = 3;
        const uint32_t course = (uint32_t)get(r2 + 0x1f0) + 20 * (uint32_t)(int8_t)*ram((uint32_t)get(r2 + 0x2c) + 0xb5);
        if (!nwk_reach) { chosen = 0; far_making.any = false; return draw_table(c, pc); }
        if (pieces_of != course) { course_read(r2, course); far_forget(); }
        look_on(r2); choose(r2);
        nwk_far_list.from = nwk_far_list.to = list_at(r2);
        if (!chosen) return draw_table(c, pc);
        nwk_quick = 24; ours = true; back = c->g.lr; table = (uint32_t)get(r2 + 0xacc); pass = 0; passes = (chosen + 255) / 256;
    }
    if (pass < passes) { set(r2 + 0xacc, (int32_t)(MINE + 256 * ENTRY * (uint32_t)pass++)); c->g.lr = DRAW; }
    else { set(r2 + 0xacc, (int32_t)table); ours = false; c->g.lr = back; nwk_far_list.to = list_at(r2); }
    return draw_table(c, pc);
}
static uint32_t looks(Cpu *c, uint32_t pc, int which)       /* is a piece to be seen? r3 r4 r5: where it is, r6: its radius */
{
    if (ours) {                                /* chosen already. What our tables cost the 403 is given back to it: the game shall not run slower for the view */
        const int32_t most = c->slice - c->hold, left = c->left + PIECE_TIME;
        c->g.r[3] = 1; c->left = left < most ? left : most;
        return c->g.lr;
    }
    look_on(c->g.r[2]);
    const uint32_t k = (uint32_t)get(c->g.r[2] + 0x7c);
    if (!nwk_reach || get(k + 0x74) != FARTHER) return look[which](c, pc);
    const Eye e = eye_of(k); const float d = sees(&e, (int32_t)c->g.r[3], (int32_t)c->g.r[4], (int32_t)c->g.r[5], (float)(int32_t)c->g.r[6]);
    const bool other = d >= NEAR && far_keeps && c->g.lr - DRAW < 0x57c && piece_at((int32_t)c->g.r[3], (int32_t)c->g.r[4], (int32_t)c->g.r[5], (int32_t)c->g.r[6]) >= 0;          /* chosen above, with the far ones */
    c->g.r[3] = d >= 0 && !other; c->left -= 90;
    return c->g.lr;
}
static uint32_t look0(Cpu *c, uint32_t pc) { return looks(c, pc, 0); }
static uint32_t look1(Cpu *c, uint32_t pc) { return looks(c, pc, 1); }

void scenery_install(Cpu *c)                   /* the function that draws the course, and those asked whether a car or another thing is to be seen */
{
    if (nwk == &nwk_games[0]) { ppc_hook(c, 0x80028f68, &draw, draw_more); ppc_hook(c, 0x80028e94, &seen[0], seen0); }
    else if (nwk == &nwk_games[1]) { ppc_hook(c, 0x800298b0, &draw, draw_more); ppc_hook(c, 0x80028cd0, &seen[0], seen0); ppc_hook(c, 0x80035424, &seen[1], seen1); }
    else { ppc_map(c, MINE, sizeof mine_, mine_, false); ppc_hook(c, DRAW, &draw_table, draw_all); ppc_hook(c, 0x8000ded8, &look[0], look0); ppc_hook(c, 0x8000d860, &look[1], look1); }
}
