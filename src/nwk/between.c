/* between.c -- see between.h.
 *
 * A picture is a list of commands for the SHARC: matrices are pushed, moved, turned and popped, models drawn. The lists of two pictures one after the other are
 * nearly the same, but things come and go. So the two sequences are laid side by side for the best match (the same model with the same model, a movement with the
 * nearest one), and what has a partner gets the values half way between. What has none, or is too far from it, a new view of the scene, stays as it is. */
#include "between.h"
#include <math.h>
#include <string.h>

enum { NONE, PUSH, POP, MOVE, TURN3, TURN1, PLACE, MODEL, MOST = 2600, BAND = 200 /* how far apart in the two lists partners may be */, FAR_OFF = 2500 /* fast cars do some 400 */ };
typedef struct { uint8_t kind; uint16_t at; uint16_t w[16]; } Ev;
typedef struct { Ev e[MOST]; int n; } Seq;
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
static float turned(const Ev *a, const Ev *b, int from, int n, int of) { float m = 1; for (int i = 0; i < n; i++) { const float x = alike(a->w + from + i * of, b->w + from + i * of, of); if (x < m) m = x; } return m; }
static float match(const Ev *a, const Ev *b)   /* how good a pair they would be; 0: none */
{
    if (a->kind != b->kind) return 0;
    double d;
    switch (a->kind) {
    case MODEL: return a->w[0] == b->w[0] ? 3 : 0;
    case MOVE: d = apart(a, b); return d >= FAR_OFF ? 0.01f : 0.2f + 1.8f * (float)(1 - d / FAR_OFF);
    case PLACE: d = apart(a, b); return a->w[15] != b->w[15] ? 0 : d >= FAR_OFF ? 0.01f : 1 + 3 * (float)(1 - d / FAR_OFF);
    case TURN3: return 0.3f + 0.5f * (1 + turned(a, b, 0, 3, 2));
    case TURN1: return 0.3f + 0.5f * (1 + turned(a, b, 0, 1, 2));
    }
    return 0.4f;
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
static void pair(const Ev *a, const Ev *b)     /* now's and the one before */
{
    if (a->kind == MOVE || a->kind == PLACE) {
        if (apart(a, b) >= FAR_OFF) return;
        for (int i = 0; i < 3; i++) { const uint32_t v = (uint32_t)(((int64_t)whole(a->w + 2 * i) + whole(b->w + 2 * i)) >> 1), at = e_at(a, 2 * i); half[at] = (uint16_t)(v >> 16); half[(at + 1) & 0x7fff] = (uint16_t)v; other[at] = other[(at + 1) & 0x7fff] = 1; }
        if (a->kind == PLACE) for (int i = 0; i < 3; i++) middle(a, b, 6 + 3 * i, 3);
    } else if (a->kind == TURN3 || a->kind == TURN1) for (int i = 0; i < length[a->kind] / 2; i++) middle(a, b, 2 * i, 2);
}
void between_work_out(void)
{
    static float best[2][MOST + 2]; static uint8_t way[MOST + 1][2 * BAND + 1];
    const Seq *const a = &seq[now], *const b = &seq[now ^ 1]; const int n = a->n, m = b->n; const float never = -1e9f; int end = m;
    memset(other, 0, sizeof other);
    if (!n || !m) return;
    #define FROM(i) ((i) * m / n - BAND < 1 ? 1 : (i) * m / n - BAND)
    #define TO(i) ((i) * m / n + BAND > m ? m : (i) * m / n + BAND)
    memset(best[0], 0, sizeof best[0]);
    for (int i = 1; i <= n; i++) {
        float *const up = best[(i - 1) & 1], *const row = best[i & 1]; const int lo = FROM(i), hi = TO(i);
        for (int k = end + 1; k <= hi; k++) up[k] = never;
        row[lo - 1] = lo == 1 ? 0 : never;
        for (int k = lo; k <= hi; k++) {
            const float p = match(&a->e[i - 1], &b->e[k - 1]), both = p > 0 ? up[k - 1] + p : never;
            float v = up[k]; uint8_t w = 1;
            if (row[k - 1] > v) { v = row[k - 1]; w = 2; }
            if (both >= v) { v = both; w = 3; }
            row[k] = v; way[i][k - lo] = w;
        }
        end = hi;
    }
    for (int i = n, k = m; i > 0 && k > 0; ) {
        const int lo = FROM(i);
        switch (k < lo ? 1 : k > TO(i) ? 2 : way[i][k - lo]) { case 3: pair(&a->e[i - 1], &b->e[k - 1]); i--; k--; break; case 2: k--; break; default: i--; }
    }
}
bool between_read(uint32_t at, uint32_t *v) { at &= 0x7fff; if (!other[at]) return false; *v = half[at]; return true; }
