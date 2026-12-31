/* between.c -- see between.h.
 *
 * A picture is a list of commands for the SHARC: matrices are pushed, moved, turned and popped, models drawn. A list is one or two views (the road, then the
 * mirror), each begun by its camera, and then only closed pieces, after which the matrix is what it was: PUSH .. POP, what can move, mostly; a movement, models
 * and the movement back; a model with its own matrix. Those two never move. So each PUSH .. POP looks for itself in the list before, where it should have been
 * from how it moved until now, and inside it, as far as the two are made the same way, everything gets the values half way between. What finds no partner stays as
 * it is. Where the camera jumps, a new scene, nothing is between and the view is the new one already. */
#include "between.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { NONE, PUSH, POP, MOVE, TURN3, TURN1, PLACE, MODEL, MOST = 6000, PIECES = 1000, FAR_OFF = 1000 /* fast cars do some 400 from one list to the next */ };
typedef struct { uint8_t kind; uint16_t at; uint16_t w[16]; } Ev;
typedef struct { int from, to; uint16_t model; uint8_t view; uint32_t made; int32_t at[3], by[3]; bool moved; } Piece;       /* PUSH .. POP; where, and by how much it moved to there */
#define SMOKE(p) ((p)->to - (p)->from == 2 && (p)->model >= 0xa8 && (p)->model < 0xd0)       /* puffs, a film of some forty models: the numbers go down */
typedef struct { Ev e[MOST]; int n; Piece p[PIECES]; int np, view[4], nview; } Seq;
static Seq seq[2]; static int now;             /* the list of now, the one before */
static uint16_t half[0x8000]; static uint8_t other[0x8000];
static const uint8_t length[] = { 0, 0, 0, 6, 6, 2, 16, 1 };

/* the instruction that reads a command's first halfword says which command it is */
static const struct { uint16_t pc; uint8_t kind; } first[] = { { 0x1e7, PUSH }, { 0x205, POP }, { 0x32a, MOVE }, { 0x402, TURN3 }, { 0x430, TURN3 }, { 0x45e, TURN3 }, { 0x48c, TURN3 }, { 0x4ba, TURN3 }, { 0x4e8, TURN3 },
    { 0x3cb, TURN1 }, { 0x3de, TURN1 }, { 0x3f0, TURN1 }, { 0xdd7, PLACE }, { 0xdd9, MODEL } };
static uint8_t kind_at[0x1000];

bool between_knows(const Sharc *s)
{
    if (!kind_at[0xdd9]) for (unsigned i = 0; i < sizeof first / sizeof *first; i++) kind_at[first[i].pc] = first[i].kind;
    return pm_get(s, 0x2032a) == 0x587e06842eeeull && pm_get(s, 0x20dd7) == 0x587e06842eeeull && pm_get(s, 0x20430) == 0x587e01800000ull && pm_get(s, 0x204e8) == 0x587e01800000ull && pm_get(s, 0x20205) == 0x587e00800000ull && pm_get(s, 0x20dd9) == 0x587e00000000ull;
}
void between_list(void) { now ^= 1; seq[now].n = 0; }
static uint32_t halfword(const uint32_t *shared, uint32_t a) { const uint32_t w = shared[a >> 1 & 0x3fff]; return a & 1 ? w & 0xffff : w >> 16; }
void between_note(uint32_t pc, uint32_t at, const uint32_t *shared)
{
    const uint8_t k = pc - 0x20000 < 0x1000 ? kind_at[pc & 0xfff] : NONE; Seq *const q = &seq[now];
    if (!k || q->n >= MOST) return;
    if (k == MODEL && q->n && q->e[q->n - 1].kind == PLACE && (at & 0x7fff) == q->e[q->n - 1].at + 15u) return;      /* it is in that already */
    Ev *const e = &q->e[q->n++]; e->kind = k; e->at = (uint16_t)(at & 0x7fff);
    for (int i = 0; i < length[k]; i++) e->w[i] = (uint16_t)halfword(shared, e->at + (uint32_t)i);
}

static int32_t whole(const uint16_t *w) { return (int32_t)((uint32_t)w[0] << 16 | w[1]); }
static double apart(const Ev *a, const Ev *b) { double d = 0; for (int i = 0; i < 3; i++) { const double x = (double)whole(a->w + 2 * i) - whole(b->w + 2 * i); d += x * x; } return sqrt(d); }
static float alike(const uint16_t *a, const uint16_t *b, int n)          /* two directions: 1 the same, 0 across */
{
    float ab = 0, aa = 0, bb = 0;
    for (int i = 0; i < n; i++) { const float x = (int16_t)a[i], y = (int16_t)b[i]; ab += x * y; aa += x * x; bb += y * y; }
    return aa > 0 && bb > 0 ? ab / sqrtf(aa * bb) : aa == bb;
}
static void put(const Ev *e, int i, float v) { const uint32_t a = (e->at + (uint32_t)i) & 0x7fff; half[a] = (uint16_t)(int16_t)lrintf(v > 32767 ? 32767 : v < -32768 ? -32768 : v); other[a] = 1; }
static void middle(const Ev *a, const Ev *b, int from, int n)            /* a direction half way, as long as now's */
{
    float m[3], l = 0, len = 0;
    if (alike(a->w + from, b->w + from, n) < 0.3f) return;
    for (int i = 0; i < n; i++) { const float x = (int16_t)a->w[from + i]; m[i] = x + (int16_t)b->w[from + i]; l += m[i] * m[i]; len += x * x; }
    if (l <= 0) return;
    for (int i = 0; i < n; i++) put(a, from + i, m[i] * sqrtf(len / l));
}
static uint32_t e_at(const Ev *e, int i) { return (e->at + (uint32_t)i) & 0x7fff; }
static bool half_turn(const Ev *a, const Ev *b)      /* angles that jump are the same direction written differently, or a wheel: they stay */
{
    for (int i = 0; i < length[a->kind]; i += 2) if (alike(a->w + i, b->w + i, 2) < 0.3f) return false;
    for (int i = 0; i < length[a->kind]; i += 2) middle(a, b, i, 2);
    return true;
}
static void put_whole(const Ev *e, int i, int32_t v) { const uint32_t at = e_at(e, 2 * i), lo = (at + 1) & 0x7fff; half[at] = (uint16_t)((uint32_t)v >> 16); half[lo] = (uint16_t)v; other[at] = other[lo] = 1; }
static void half_move(const Ev *a, const Ev *b) { if (apart(a, b) < FAR_OFF) for (int i = 0; i < 3; i++) put_whole(a, i, (int32_t)(((int64_t)whole(a->w + 2 * i) + whole(b->w + 2 * i)) >> 1)); }
static void pair(const Ev *a, const Ev *b)     /* now's and the one before */
{
    if (a->kind == MOVE) half_move(a, b);
    else if (a->kind == PLACE) { if (apart(a, b) < FAR_OFF) { half_move(a, b); for (int i = 0; i < 3; i++) middle(a, b, 6 + 3 * i, 3); } }
    else if (a->kind == TURN3 || a->kind == TURN1) half_turn(a, b);
}

static int back(const Seq *q, int i)           /* a movement, models, the movement back: where that is; or 0 */
{
    int j = i + 1;
    while (j < q->n && q->e[j].kind == MODEL) j++;
    if (j == i + 1 || j >= q->n || q->e[j].kind != MOVE) return 0;
    for (int k = 0; k < 6; k += 2) if ((uint32_t)whole(q->e[i].w + k) + (uint32_t)whole(q->e[j].w + k)) return 0;
    return j;
}
static void take_apart(Seq *q)
{
    bool camera = false; int around = 0;       /* a PUSH .. POP round several of them (the police) */
    q->np = q->nview = 0;
    for (int i = 0; i < q->n; i++) {
        const Ev *const e = &q->e[i]; int j;
        if (e->kind == PUSH) {
            int deep = 1; Piece *const p = &q->p[q->np];
            for (j = i + 1; j < q->n && deep; j++) deep += (q->e[j].kind == PUSH) - (q->e[j].kind == POP);
            if (deep) return;
            if (q->e[i + 1].kind == PUSH) { around++; camera = false; continue; }
            if (j > i + 2 && q->e[i + 1].kind == MOVE && q->np < PIECES) {
                *p = (Piece){ .from = i + 1, .to = j - 1, .view = (uint8_t)q->nview };
                for (int k = 0; k < 3; k++) p->at[k] = whole(q->e[i + 1].w + 2 * k);
                for (int k = i + 1; k < j; k++) { p->made = p->made * 31 + q->e[k].kind; if (q->e[k].kind == MODEL && !p->model) p->model = q->e[k].w[0]; }
                q->np++;
            }
            i = j - 1; camera = false;
        } else if (e->kind == MOVE && (j = back(q, i))) { i = j; camera = false; }
        else if (e->kind == MOVE || e->kind == TURN3 || e->kind == TURN1) { if (!around && !camera && q->nview < 4) q->view[q->nview++] = i; camera = !around; }
        else { camera = false; if (e->kind == POP && around) around--; }
    }
}
static int camera_of(const Seq *q, int v) { int i = v < q->nview ? q->view[v] : q->n; const int from = i; while (i < q->n && (q->e[i].kind == MOVE || q->e[i].kind == TURN3 || q->e[i].kind == TURN1) && (q->e[i].kind != MOVE || !back(q, i))) i++; return i - from; }
static bool same_scene(const Seq *a, const Seq *b, int v)                /* or does the camera jump? */
{
    const int n = camera_of(a, v);
    if (!n || n != camera_of(b, v)) return false;
    for (int i = 0; i < n; i++) {
        const Ev *const x = &a->e[a->view[v] + i], *const y = &b->e[b->view[v] + i];
        if (x->kind != y->kind) return false;
        if (x->kind == MOVE) { if (apart(x, y) >= FAR_OFF) return false; }
        else for (int k = 0; k < length[x->kind]; k += 2) if (alike(x->w + k, y->w + k, 2) < 0.9f) return false;
    }
    return true;
}

typedef struct { float cost; int16_t a, b; } Maybe;
static int nearer(const void *x, const void *y) { const float a = ((const Maybe *)x)->cost, b = ((const Maybe *)y)->cost; return a < b ? -1 : a > b; }
static float off(const Piece *a, const Piece *b, bool expected) { double d = 0; for (int i = 0; i < 3; i++) { const double x = (double)a->at[i] - b->at[i] - (expected ? b->by[i] : 0); d += x * x; } return (float)sqrt(d); }
static bool same_way(const Ev *a, const Ev *b)
{
    if (a->kind != TURN3 || b->kind != TURN3) return false;
    for (int i = 0; i < 6; i += 2) if (alike(a->w + i, b->w + i, 2) < 0.9f) return false;
    return true;
}
static void inside(const Seq *a, const Piece *p, const Seq *b, const Piece *q)
{
    for (int i = p->from, k = q->from; i < p->to && k < q->to && a->e[i].kind == b->e[k].kind; i++, k++) {
        if (a->e[i].kind == MODEL && a->e[i].w[0] != b->e[k].w[0] && p->made != q->made) break;             /* made of less: only where it is */
        pair(&a->e[i], &b->e[k]);
    }
    for (int i = p->from, j; i < p->to; i++) if (a->e[i].kind == MOVE && (j = back(a, i))) {                /* back by as much as there */
        for (int k = 0; k < 3; k++) {
            const uint32_t at = e_at(&a->e[i], 2 * k), to = e_at(&a->e[j], 2 * k);
            if (other[at]) put_whole(&a->e[j], k, (int32_t)-((uint32_t)half[at] << 16 | half[(at + 1) & 0x7fff])); else other[to] = other[(to + 1) & 0x7fff] = 0;
        }
        i = j;
    }
}
static void join(const Seq *a, Piece *p, const Seq *b, const Piece *q)
{
    for (int k = 0; k < 3; k++) p->by[k] = p->at[k] - q->at[k];
    p->moved = true; inside(a, p, b, q);
}
/* A car's smoke stays where it is, puff by puff, but the cloud goes with the car: puffs go out at its end and come new at the wheels. Half way each on its own the
 * cloud would be shorter in every other picture. So: where half the puffs round a car or more have one in the same place of the car in the list before, all go with the car */
static void smoke(const Seq *a, const Seq *b, bool *taken)
{
    const Piece *smokes[8]; int ns = 0;
    int sa[128], sb[128], na = 0, nb = 0;
    for (int i = 0; i < a->np && na < 128; i++) if (SMOKE(&a->p[i])) sa[na++] = i;
    for (int i = 0; i < b->np && nb < 128; i++) if (SMOKE(&b->p[i])) sb[nb++] = i;
    if (!na || !nb) return;
    for (int c = 0; c < a->np && ns < 8; c++) {
        const Piece *const car = &a->p[c]; int all = 0, known = 0;
        if (!car->moved || car->to - car->from <= 3 || abs(car->by[0]) + abs(car->by[2]) <= 20) continue;
        for (int i = 0; i < na; i++) {
            const Piece *const p = &a->p[sa[i]]; bool found = false;
            if (p->view != car->view || off(p, car, false) > 600) continue;
            for (int k = 0; k < nb && !found; k++) {
                const Piece *const q = &b->p[sb[k]]; float d = 0;
                if (q->view != p->view) continue;
                for (int x = 0; x < 3; x++) { const float e = (float)(p->at[x] - car->by[x] - q->at[x]); d += e * e; }
                found = d < 40 * 40;
            }
            all++; known += found;
        }
        if (all && known * 2 >= all) smokes[ns++] = car;
    }
    for (int i = 0; i < na; i++) {
        Piece *const p = (Piece *)&a->p[sa[i]]; const Piece *with = NULL; float near = 600;
        for (int c = 0; c < ns; c++) if (smokes[c]->view == p->view) { const float r = off(p, smokes[c], false); if (r < near) { near = r; with = smokes[c]; } }
        if (!with) continue;
        for (int x = 0; x < 3; x++) put_whole(&a->e[p->from], x, p->at[x] - with->by[x] / 2);
        taken[sa[i]] = true;
    }
}
static void search(Seq *a, const Seq *b, const bool *same, bool *ta, bool *tb, bool puffs)           /* each piece's partner, the nearest pairs first */
{
    static Maybe may[40000]; int n = 0;
    for (int i = 0; i < a->np; i++) if (!ta[i] && same[a->p[i].view] && SMOKE(&a->p[i]) == puffs) for (int k = 0; k < b->np; k++) {
        const Piece *const p = &a->p[i], *const q = &b->p[k];
        if (tb[k] || p->view != q->view || abs(p->at[0] - q->at[0]) >= FAR_OFF || abs(p->at[2] - q->at[2]) >= FAR_OFF) continue;
        const float d = off(p, q, false), e = q->moved ? off(p, q, true) : d;
        const bool puff = p->to - p->from == 2 && q->to - q->from == 2 && p->made == q->made;              /* smoke: models that follow each other, not much moved */
        const bool other_model = p->model != q->model;                 /* the same car with its lights on, or from further away, made of less: near and the same way round */
        if (puff ? e >= 60 || (!SMOKE(p) || !SMOKE(q) ? other_model : !q->moved && (unsigned)(q->model - p->model) > 8) : d >= (q->moved && e < 300 ? FAR_OFF : 450)) continue;
        if (!puff && other_model && ((q->moved ? e : d) > 300 || !same_way(&a->e[p->from + 1], &b->e[q->from + 1]))) continue;
        const float cost = (q->moved ? e < 300 ? e : 300 + d : 50 + d) + (!puff && other_model ? 400 : p->made != q->made ? 30 : 0) + 0.2f * (float)abs(i - k);
        if (n < (int)(sizeof may / sizeof *may)) may[n++] = (Maybe){ cost, (int16_t)i, (int16_t)k };
    }
    qsort(may, (size_t)n, sizeof *may, nearer);
    for (int i = 0; i < n; i++) if (!ta[may[i].a] && !tb[may[i].b]) {
        ta[may[i].a] = tb[may[i].b] = true; join(a, &a->p[may[i].a], b, &b->p[may[i].b]);
    }
}
void between_work_out(void)
{
    static bool taken[2][PIECES]; bool same[5] = { false };
    Seq *const a = &seq[now]; const Seq *const b = &seq[now ^ 1];
    memset(other, 0, sizeof other); memset(taken, 0, sizeof taken);
    take_apart(a);
    for (int v = 0; v < a->nview; v++) if ((same[v + 1] = same_scene(a, b, v) && (!v || same[1]))) for (int i = camera_of(a, v) - 1; i >= 0; i--) pair(&a->e[a->view[v] + i], &b->e[b->view[v] + i]);
    for (int i = 0, by = 0; i < a->np; i++) {                                              /* most are where they are expected, in the order of before */
        for (int t = 0; t < 7; t++) {
            const int k = i + by + (t & 1 ? (t + 1) / 2 : -t / 2); Piece *const p = &a->p[i]; if (k < 0 || k >= b->np || taken[1][k]) continue;
            const Piece *const q = &b->p[k];
            if (SMOKE(p) || p->model != q->model || p->made != q->made || p->view != q->view || !same[p->view] || off(p, q, q->moved) > (q->moved ? 25 : 0)) continue;
            join(a, p, b, q); taken[0][i] = taken[1][k] = true; by = k - i; break;
        }
    }
    search(a, b, same, taken[0], taken[1], false); smoke(a, b, taken[0]); search(a, b, same, taken[0], taken[1], true);
    /* what has just come out of a car goes with it: smoke at its wheels, and what had another one like it in the same place of the car before, sparks */
    int cars[64], nc = 0;
    for (int i = 0; i < a->np && nc < 64; i++) if (a->p[i].moved && a->p[i].to - a->p[i].from > 3 && abs(a->p[i].by[0]) + abs(a->p[i].by[2]) > 20) cars[nc++] = i;
    for (int i = 0; i < a->np; i++) if (!taken[0][i] && same[a->p[i].view]) {
        const Piece *const p = &a->p[i], *with = NULL; float best = 60, near = 250;
        for (int c = 0; c < nc; c++) {
            const Piece *const car = &a->p[cars[c]]; const float r = off(p, car, false);
            if (car->view != p->view || r > 500) continue;
            if (SMOKE(p) && r < near) { near = r; with = car; }
            if (near < 250) continue;
            for (int k = 0; k < b->np; k++) {
                const Piece *const q = &b->p[k]; float d = 0;
                if (q->model != p->model || q->made != p->made || q->view != p->view) continue;
                for (int x = 0; x < 3; x++) { const float e = (float)(p->at[x] - car->by[x] - q->at[x]); d += e * e; }
                if (d < best * best) { best = sqrtf(d); with = car; }
            }
        }
        if (with) for (int x = 0; x < 3; x++) put_whole(&a->e[p->from], x, p->at[x] - with->by[x] / 2);
    }
}
bool between_read(uint32_t at, uint32_t *v) { at &= 0x7fff; if (!other[at]) return false; *v = half[at]; return true; }
