/* wide.c -- see wide.h.
 *
 * Every frame the game writes a list of drawing commands, much like OpenGL's calls, which a function at 80e0 carries out. A word of a command: its code,
 * its length in words, 16 bits. Those which place the picture:
 *     14  perspective: field of view, aspect (16.16), near, far
 *     15  viewport: centre x, centre y, width, height, of 512 x 384 (the mirror's width is negative)
 *     22  orthographic view: left, right, bottom, top, near, far (floats)
 *     24 / 2b / 25  begin, vertex (x, y, z; floats), end
 * The orthographic view is a race's map, the cars' marks on it and the rev counter's needle; the rest of the panels is a tilemap (render_gl.c).
 * On its way to that function the list is copied, with a wider aspect for the views that fill the screen and the rest narrowed to match. The graphics chip
 * then gets the wide picture squeezed into its 512 points, and the renderer draws it at its real width. The game's own list stays as it was.
 *
 * Fighting Wu-Shu 2nd! has a small OpenGL instead. Its gluPerspective, at eda4, gets a wider aspect; the 2D parts are narrowed on their way into the
 * graphics chip (wide_flat, called by gfx.c), where every one of their points has a depth of exactly 1. */
#include "wide.h"
#include "board.h"

enum { LISTS = 0x80e0, PERSPECTIVE = 0xeda4, HERE = 0x00800000 };    /* the function; an address without memory on the board, for the copy */
float wide_k = 1; bool wide_edges = true;
static CodeFn lists, perspective;
static uint8_t copy[0x10000];

bool wide_race(void) { return game == &games[RACJAMDX] && main_ram[0x18d878] == 4; }
void wide_set(float k, bool hud_edges) { wide_k = k < 1.01f ? 1 : k > 2.7f ? 2.7f : k; wide_edges = hud_edges; }

static int near_int(float v) { return (int)floorf(v + 0.5f); }

static float getf(const uint8_t *p) { const uint32_t u = be32(p); float f; memcpy(&f, &u, 4); return f; }
static void putf(uint8_t *p, float f) { uint32_t u; memcpy(&u, &f, 4); pbe32(p, u); }

/* a figure of the 2D part goes to the edge it is near to, as far as the tilemap's panels do; one as wide as the screen gets wider */
static void figure(uint8_t *const *x, int n, float d)
{
    float lo = 1e9f, hi = -1e9f;
    for (int i = 0; i < n; i++) { const float v = getf(x[i]); if (v < lo) lo = v; if (v > hi) hi = v; }
    if (!n) return;
    if (lo <= 0 && hi >= 512) { for (int i = 0; i < n; i++) { const float v = getf(x[i]); putf(x[i], v < 256 ? v - d : v + d); } return; }
    if (!wide_race() || !wide_edges) return;
    const float by = hi <= 170 ? -d : lo >= 342 ? d : 0;
    for (int i = 0; i < n; i++) putf(x[i], getf(x[i]) + by);
}

static bool rewrite(const uint8_t *s, const uint8_t *end)
{
    const float d = 256 * (wide_k - 1);
    uint8_t *o = copy, *x[64];
    bool flat = false; int n = -1;             /* in the 2D view; the figure's vertices so far, -1 outside one */
    for (;;) {
        const uint32_t w = be32(s), op = w >> 24;
        const uint32_t len = w >> 16 & 255 ? w >> 16 & 255 : 1;
        if (s + 4 * len + 20 > end || o + 4 * len > copy + sizeof copy) return false;
        memcpy(o, s, 4 * len);
        if (op == 0x14) {
            flat = false;
            const uint8_t *v = s + 4 * len;    /* the viewport comes right after */
            const bool full = be32(v) >> 24 != 0x15 || (be32(v + 4) == 256 && be32(v + 12) == 512);
            if (full && be32(o + 8) == 0x15555) pbe32(o + 8, (uint32_t)(0x15555 * wide_k));
        } else if (op == 0x15) {
            const int cx = (int)be32(o + 4), vw = (int)be32(o + 12);
            if (cx != 256 || vw != 512) { pbe32(o + 4, (uint32_t)near_int(256 + (cx - 256) / wide_k)); pbe32(o + 12, (uint32_t)near_int(vw / wide_k)); }
        } else if (op == 0x22) {
            flat = getf(o + 4) == 0 && getf(o + 8) == 512;
            if (flat) { putf(o + 4, -d); putf(o + 8, 512 + d); }
        } else if (flat && op == 0x24) n = 0;
        else if (op == 0x2b && n >= 0 && n < 64) x[n++] = o + 4;
        else if (op == 0x25 && n >= 0) { figure(x, n, d); n = -1; }
        s += 4 * len; o += 4 * len;
        if (!op) return true;
    }
}

static uint32_t lists_wide(Cpu *c, uint32_t pc)
{
    const uint32_t a = c->g.r[3];
    if (wide_k > 1 && a < sizeof main_ram && !(a & 3) && rewrite(main_ram + a, main_ram + sizeof main_ram)) {
        c->rdr[HERE >> 16] = c->rdt[HERE >> 16] = copy;
        c->g.r[3] = HERE;
    }
    return lists(c, pc);
}

static uint32_t perspective_wide(Cpu *c, uint32_t pc)                         /* field of view, aspect, near, far */
{
    if (wide_k > 1) c->g.f[2] *= wide_k;
    return perspective(c, pc);
}

/* A flat shape, its points x[0], x[step], ..: narrowed towards the middle. One as wide as the screen stays so if it is a plain colour (a fade) or lies
 * over a scene; a whole picture by itself keeps its shape */
void wide_flat(float *x, int n, int step, bool picture)
{
    if (wide_k == 1 || game->lan) return;
    float lo = 1e9f, hi = -1e9f;
    for (int i = 0; i < n; i++) { const float v = x[i * step]; if (v < lo) lo = v; if (v > hi) hi = v; }
    if (lo <= 0 && hi >= 512 && !picture) return;
    for (int i = 0; i < n; i++) x[i * step] = 256 + (x[i * step] - 256) / wide_k;
}

void wide_install(Cpu *c)
{
    if (game == &games[RACJAMDX]) ppc_hook(c, LISTS, &lists, lists_wide);
    else ppc_hook(c, PERSPECTIVE, &perspective, perspective_wide);
}
