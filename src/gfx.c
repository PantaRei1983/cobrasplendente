/* gfx.c -- the graphics chip: the command FIFO the 604 fills, its registers and texture memory, and a software rasteriser.
 * Command formats, registers and drawing rules come from MAME's cobra.cpp (BSD-3-Clause, copyright Ville Linde) and its Racing Jam DX work
 * (mamedev/mame pull request 17119); see THIRD_PARTY.md. */
#include "gfx.h"
#include "wide.h"
#include <stdio.h>
#include <stdlib.h>

enum { IN = 8192, OUT = 8192 };
static uint32_t in_w[IN], in_n, in_r, out_w[OUT], out_r, out_n;
uint32_t gfx_tex[0x100000];
const GfxSink *gfx_sink;
static uint32_t gram[0x40000], texptr, regsel, status, word1, word2, words, fifo_no;
static uint64_t regs[0x3000], display;
static bool busy, loopback;
static uint8_t in_from[IN];
bool gfx_no_raster, gfx_both;
uint32_t gfx_front[1024 * 1024], gfx_back[1024 * 1024], gfx_frames, gfx_tris;
static uint32_t zbuf[1024 * 1024], overlay[1024 * 1024], stencil[1024 * 1024];
static uint8_t mark[1024 * 400];               /* the stencil as shapes are drawn (the other one is for the chip's self-test) */

bool gfx_shows_front(void) { return display & 4; }
const uint32_t *gfx_shown(void) { return display & 4 ? gfx_front : gfx_back; }
void gfx_reset(void) { in_n = in_r = out_n = out_r = 0; busy = loopback = false; status = 0; regsel = texptr = 0; display = 0; gfx_frames = gfx_tris = 0; memset(gram, 0, sizeof gram); memset(regs, 0, sizeof regs);
    gram[0x90 >> 2] = f_bits(256.0f);               /* half the screen's width: the game asks the chip for it at the start, and refuses to set any window without */
}

static uint32_t pop(void) { if (!in_n) return 0; const uint32_t v = in_w[in_r]; fifo_no = in_from[in_r]; in_r = (in_r + 1) % IN; in_n--; return v; }
static void out(uint32_t v) { if (out_n < OUT) { out_w[(out_r + out_n) % OUT] = v; out_n++; } }

/* ---- rasteriser ------------------------------------------------------------------------------------------------------------------------- */
static inline int wrapped(int u, int w, uint32_t how) { return how == 0 ? u & (w - 1) : how == 1 ? (u & w ? ~u : u) & (w - 1) : u < 0 ? 0 : u >= w ? w - 1 : u; }
static inline uint32_t texel(const Draw *d, int u, int v, int w, int h, int fmt)       /* ARGB */
{
    const uint32_t addr = d->address;
    u = wrapped(u, w, d->wrap >> 17 & 7); v = wrapped(v, h, d->wrap >> 14 & 7);
    const uint32_t t0 = gfx_tex[(addr + ((uint32_t)(v * w + u) >> 1)) & 0xfffff], t = u & 1 ? t0 & 0xffff : t0 >> 16;
    if (fmt == 6) return (t & 15) * 0x11000000u | (t >> 12) * 0x110000u | (t >> 8 & 15) * 0x1100u | (t >> 4 & 15) * 0x11u;
    const uint32_t c = (t & 0xf800) << 8 | (t & 0x7c0) << 5 | (t & 0x3e) << 2;            /* 5 bits to 8: 31 is all the light there is */
    return ((t & 1) ? 0xff000000u : 0) | c | (c >> 5 & 0x070707);
}

static inline uint32_t mix(uint32_t a, uint32_t b, uint32_t f)          /* f 0..255 */
{
    const uint32_t lo = ((a & 0xff00ff) * (256 - f) + (b & 0xff00ff) * f) >> 8 & 0xff00ff;
    const uint32_t hi = (a >> 8 & 0xff00ff) * (256 - f) + (b >> 8 & 0xff00ff) * f;
    return lo | (hi & 0xff00ff00);
}

/* factors, numbered as OpenGL's: 0 none, 1 all, 2 / 3 source colour, 4 / 5 source alpha, 6 / 7 destination colour, 8 / 9 destination alpha (which is
 * always one: nothing here keeps it); odd = one minus. 0..256 */
static inline int factor(uint32_t code, int a, int src, int dst)
{
    int f;
    switch (code & 14) { case 0: return code ? 256 : 0; case 2: f = src; break; case 4: f = a; break; case 6: f = dst; break; default: f = 255; break; }
    if (code & 1) f = 255 - f;
    return f + (f >> 7);
}

static void triangle(const Draw *d, const Vtx *a, const Vtx *b, const Vtx *c)
{
    if (gfx_no_raster) return;
    if (a->y > b->y) { const Vtx *t = a; a = b; b = t; }
    if (b->y > c->y) { const Vtx *t = b; b = c; c = t; }
    if (a->y > b->y) { const Vtx *t = a; a = b; b = t; }
    const float area = (b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y);
    if (!(fabsf(area) > 1e-6f) || !(fabsf(area) < 1e12f)) return;
    float g[8][2];                             /* gradients of z w u v r g b a */
    const float *va = &a->z, *vb = &b->z, *vc = &c->z;
    for (int i = 0; i < 8; i++) {
        const float d1 = vb[i] - va[i], d2 = vc[i] - va[i];
        g[i][0] = (d1 * (c->y - a->y) - d2 * (b->y - a->y)) / area;
        g[i][1] = (d2 * (b->x - a->x) - d1 * (c->x - a->x)) / area;
    }
    int y0 = (int)ceilf(a->y - 0.5f), y1 = (int)ceilf(c->y - 0.5f);
    if (y0 < 0) y0 = 0;
    if (y1 > 400) y1 = 400;
    const int tw = 1 << (d->format >> 28), th = 1 << (d->format >> 24 & 15), fmt = d->format >> 2 & 7;
    uint32_t fsc = d->blend >> 20 & 15, fdc = d->blend >> 12 & 15;
    if (!d->blend) { fsc = d->textured ? 4 : 1; fdc = d->textured ? 5 : 0; }
    for (int y = y0; y < y1; y++) {
        const float fy = y + 0.5f;
        float xl = a->x + (c->x - a->x) * (fy - a->y) / (c->y - a->y);
        float xr = fy < b->y ? a->x + (b->x - a->x) * (fy - a->y) / (b->y - a->y) : b->x + (c->x - b->x) * (fy - b->y) / (c->y - b->y);
        if (xl > xr) { const float t = xl; xl = xr; xr = t; }
        int x0 = (int)ceilf(xl - 0.5f), x1 = (int)ceilf(xr - 0.5f);
        if (x0 < 0) x0 = 0;
        if (x1 > 512) x1 = 512;
        if (x0 >= x1) continue;
        float p[8];
        for (int i = 0; i < 8; i++) p[i] = va[i] + g[i][0] * (x0 + 0.5f - a->x) + g[i][1] * (fy - a->y);
        uint32_t *fb = gfx_back + 1024 * y;
        float *zb = (float *)zbuf + 1024 * y; uint8_t *mk = mark + 1024 * y;
        const uint8_t smask = (uint8_t)(d->stencil >> 4), sref = (uint8_t)(d->stencil >> 16); const bool unlike = d->stencil >> 29 == 6;
        for (int x = x0; x < x1; x++, p[0] += g[0][0], p[1] += g[1][0], p[2] += g[2][0], p[3] += g[3][0], p[4] += g[4][0], p[5] += g[5][0], p[6] += g[6][0], p[7] += g[7][0]) {
            if (unlike && !((mk[x] ^ sref) & smask)) continue;
            if (d->zmode != 7 && !(p[0] >= zb[x])) continue;
            int r = (int)p[4], gg = (int)p[5], bb = (int)p[6], al = (int)p[7];
            r = r < 0 ? 0 : r > 1023 ? 1023 : r; gg = gg < 0 ? 0 : gg > 1023 ? 1023 : gg; bb = bb < 0 ? 0 : bb > 1023 ? 1023 : bb; al = al < 0 ? 0 : al > 255 ? 255 : al;
            if (d->textured) {
                const float oow = p[1] == 0 ? 1.0f : 1.0f / p[1], tu = p[2] * oow * tw - 0.5f, tv = p[3] * oow * th - 0.5f, iu = floorf(tu), iv = floorf(tv);
                const int u = (int)iu, v = (int)iv, lu = (int)((tu - iu) * 255), lv = (int)((tv - iv) * 255);
                const uint32_t t = mix(mix(texel(d, u, v, tw, th, fmt), texel(d, u + 1, v, tw, th, fmt), lu),
                                       mix(texel(d, u, v + 1, tw, th, fmt), texel(d, u + 1, v + 1, tw, th, fmt), lu), lv);
                if (t >> 24 == 0 && d->alpha_test) continue;
                if (!d->fog) al = (int)(t >> 24) * (al + 1) >> 8;
                r = (int)(t >> 16 & 255) * r / 255; gg = (int)(t >> 8 & 255) * gg / 255; bb = (int)(t & 255) * bb / 255;      /* the light goes over 1 (the night roads): only the product stops there */
            }
            r = r > 255 ? 255 : r; gg = gg > 255 ? 255 : gg; bb = bb > 255 ? 255 : bb;
            if (d->fog) { r = (r * al + (int)(d->fog >> 16 & 255) * (255 - al)) / 255; gg = (gg * al + (int)(d->fog >> 8 & 255) * (255 - al)) / 255; bb = (bb * al + (int)(d->fog & 255) * (255 - al)) / 255; }
            else if (fsc != 1 || fdc) {
                const uint32_t o = fb[x];
                const int or = o >> 16 & 255, og = o >> 8 & 255, ob = o & 255;
                const int nr = (r * factor(fsc, al, r, or) >> 8) + (or * factor(fdc, al, r, or) >> 8), ng = (gg * factor(fsc, al, gg, og) >> 8) + (og * factor(fdc, al, gg, og) >> 8), nb = (bb * factor(fsc, al, bb, ob) >> 8) + (ob * factor(fdc, al, bb, ob) >> 8);
                r = nr > 255 ? 255 : nr; gg = ng > 255 ? 255 : ng; bb = nb > 255 ? 255 : nb;
            }
            fb[x] = 0xff000000u | (uint32_t)r << 16 | (uint32_t)gg << 8 | (uint32_t)bb;
            if (d->depth_write) zb[x] = p[0];
            if (d->stencil_op) mk[x] = d->stencil_op == 2 ? sref : 0;
        }
    }
}

/* A line or a point as a strip of two triangles, w x h of the 512 x 400 screen thick. The chip draws it like any other shape, with its texture, light,
 * depth and blending: the rain of Fighting Wu-Shu 2nd! is lines behind and between the fighters, each with a narrow strip of texture along it, bright at the
 * drop and fading out behind it */
void gfx_line(const Vtx *a, const Vtx *b, float w, float h, Vtx *q)
{
    const float dx = b->x - a->x, dy = b->y - a->y;
    const bool point = a == b, steep = fabsf(dy) * w >= fabsf(dx) * h;
    q[0] = q[1] = *a; q[2] = q[3] = *b;
    if (point) { q[1].x += w; q[2].y += h; q[3].x += w; q[3].y += h; }
    else for (int i = 0; i < 4; i++) *(steep ? &q[i].x : &q[i].y) += (i & 1 ? 0.5f : -0.5f) * (steep ? w : h);
}

/* ---- registers -------------------------------------------------------------------------------------------------------------------------- */
#define G(a) gram[(a) >> 2]
static bool texwindow(uint32_t a) { return (a & 0xf0000) == 0xc0000 && (a & 0x3c00) == 0x0c00; }

static uint32_t gram_r(uint32_t a)
{
    if (texwindow(a)) {                        /* texture memory read back */
        const uint32_t s = G(0xc3028), at = (a >> 2 & 0xff) * 2 + (a >> 14 & 1);
        return gfx_tex[((s >> 9) * 0x800 + (a & 0x8000 ? 0x400 : 0) + (s & 0x100 ? 0x200 : 0) + at) & 0xfffff];
    }
    return gram[(a & 0xfffff) >> 2];
}

static void gram_w(uint32_t a, uint32_t mask, uint32_t v)
{
    if (a == 0xc3020 || a == 0xc0020) texptr = (v & mask) * 4;
    a = (a & 0xfffff) >> 2;
    gram[a] = (gram[a] & ~mask) | (v & mask);
}

static bool shown;                             /* a picture in this vblank */
void gfx_vblank(void) { shown = false; }

static void reg_w(uint64_t v)
{
    if (regsel == 0x10 || regsel == 0) {       /* swaps the buffers: 0x10 Racing Jam DX, 0 Fighting Wu-Shu */
        display = v;
        gfx_frames++; shown = true;
        if (gfx_sink) gfx_sink->swap();
        if (!gfx_sink || gfx_both)
        for (int y = 0; y < 400; y++) {
            memcpy(gfx_front + 1024 * y, gfx_back + 1024 * y, 512 * 4);
            for (int x = 0; x < 512; x++) gfx_back[1024 * y + x] = 0xff000000u;
            memset(zbuf + 1024 * y, 0, 512 * 4); memset(mark + 1024 * y, 0, 512);
        }
    }
    if (regsel < 0x3000) regs[regsel] = v;
}

static uint32_t *buffer(void)
{
    switch (G(0x80104)) { case 0x800000: return gfx_front; case 0x200000: return gfx_back; case 0x0e0000: return overlay; case 0x000800: return zbuf; case 0x000200: return stencil; }
    board_log("gfx: pixel buffer %08x", G(0x80104));
    return overlay;
}

/* ---- commands --------------------------------------------------------------------------------------------------------------------------- */
static uint32_t need(void)                     /* words the command waits for */
{
    switch (word1 >> 24) {
    case 0x00: case 0x0f: case 0xf0: return 6;
    case 0xe0: case 0xe2: case 0xe3: return (8 + (word2 >> 30 & 1) + (word2 >> 29 & 1) + (word2 >> 21 & 1) * 3 + (word2 & 1)) * (word1 & 0xff);
    case 0xe8: case 0xb0: return word2;
    }
    return 0;
}

static void draw(void)
{
    static Vtx v[256];
    const int n = word1 & 0xff;
    bool flat = true; static bool scene; static uint32_t of;      /* 2D: every point at depth 1; a 3D scene in this picture already */
    if (of != gfx_frames) { of = gfx_frames; scene = false; }
    float vw = bits_f(G(0x90)), vh = bits_f(G(0xa4)), cx = bits_f(G(0x9c)), cy = bits_f(G(0xac));
    if (vw == 0.0f) { vw = 256; cx = 256; }
    if (vh == 0.0f) { vh = -200; cy = 200; }
    /* Depths. Racing Jam DX's are in order by distance alone, except for what lies flat on the screen (z 1), whose depth of -1..1 counts: the mirror starts
     * with a black rectangle at 1, the furthest, that always passes: it clears the race's depths there. Fighting Wu-Shu 2nd! draws what is far away in a
     * tenth of the range at its end (glDepthRange), so that its mist goes over the lake it lies in, and never clears them: the pictures take turns with 0..0.5, where less is nearer, and 1..0.5 */
    const float ds = bits_f(G(0xb8)), dc = bits_f(G(0xbc)); const bool ranges = !game->lan && ds != 0;
    /* need() has seen to it that all the words are there */
    uint32_t at = in_r;
#define popf() bits_f(in_w[at++ % IN])
    for (int i = 0; i < n; i++) {
        Vtx *p = &v[i];
        at += (word2 >> 30 & 1) + (word2 >> 29 & 1);
        const float x = popf(), y = popf(), depth = popf(), z = popf();
        p->w = 1; p->u = p->v = 0;
        if (word2 & 0x00200000) { p->w = popf(); p->u = popf(); p->v = popf(); }
        p->a = popf() * 255; p->r = popf() * 255; p->g = popf() * 255; p->b = popf() * 255;
        at += word2 & 1;
        p->x = x / z * vw + cx; p->y = y / z * vh + cy; p->iz = p->z = 1 / z;
        if (game->lan && z == 1) p->z = 0.5f - 0.5f * depth;
        if (ranges) { const float at = dc + ds * depth / z; p->z = ds > 0 ? 1 - 2 * at : 2 * at - 1; }
        flat &= z == 1;
    }
#undef popf
    if (at != in_r) { fifo_no = in_from[(at - 1) % IN]; in_n -= at - in_r; in_r = at % IN; }
    const int kind = word1 >> 24 & 15;
    if (kind == 3 && (G(0x80020) >> 17 & 7) != 7) flat = false;               /* the rain: a scene's, for all that the game itself brings its lines to the screen, and cuts them there */
    if (!flat) scene = true; else if (n) wide_flat(&v[0].x, n, sizeof *v / sizeof(float), (word2 >> 21 & 1) && !scene);
    const int t = G(0x400f4) >> 29;
    Draw d = { .alpha_test = G(0x40198) >> 31, .zmode = G(0x80020) >> 17 & 7, .blend = G(0x80050), .format = G(0x2910 + (t << 7)), .address = G(0x2914 + (t << 7)) >> 12, .wrap = G(0x2908 + (t << 7)) & 0xfc000, .textured = word2 >> 21 & 1 };
    if (d.blend & 0x08000000) { d.fog = 0xff000000u | (G(0x80040) >> 7 & 0xff) << 16 | (G(0x80044) >> 7 & 0xff) << 8 | (G(0x80048) >> 7 & 0xff); d.blend = 0x00100000; }       /* the sky and what lies far behind */
    d.depth_write = (d.zmode != 7 || game->lan) && (G(0x80120) & 0xffff);
    if (ranges && G(0x8001c) >> 28 >= 12) { const uint32_t op = G(0x80054) >> 21 & 7; d.stencil = G(0x8001c) & 0xe0ff0ff0; d.stencil_op = op < 3 ? op : 0; if (d.stencil >> 29 == 7 && !d.stencil_op) d.stencil = 0; }
    gfx_tris += kind == 0 && n > 2 ? n - 2 : 0;
    if (gfx_sink) { gfx_sink->draw(&d, v, n, kind); if (!gfx_both) return; }
    if (kind == 0) for (int i = 2; i < n; i++) triangle(&d, &v[i - 2], &v[i - 1], &v[i]);
    else for (int i = 0; i + (kind == 3) < n; i += kind == 3 ? 2 : 1) {
        Vtx q[4];
        gfx_line(&v[i], &v[kind == 3 ? i + 1 : i], 1, 1, q);
        triangle(&d, &q[0], &q[1], &q[2]); triangle(&d, &q[1], &q[2], &q[3]);
    }
}

static void run(void)
{
    if (loopback) return;
    while (busy || in_n >= 2) {
        if (!busy) { word1 = pop(); word2 = pop(); words = 0; busy = true; }
        if (in_n < need()) return;
        const uint32_t reg = word1 >> 8 & 0xfffff;
        switch (word1 >> 24) {
        case 0x00: {
            uint32_t w[6];
            for (int i = 0; i < 6; i++) w[i] = pop();
            if (word2 == 0x10500010) regsel = w[3];
            else if (word2 == 0x10500018) reg_w((uint64_t)w[2] << 32 | w[3]);
            else if (word1 | word2) board_log("gfx: command %08x %08x %08x %08x %08x %08x", word1, word2, w[0], w[1], w[2], w[3]);
            break; }
        case 0x0f: case 0xf0: {
            const uint32_t a = pop(), b = pop();
            for (int i = 0; i < 4; i++) pop();
            if (word1 == 0x0f600000 && word2 == 0x10520c00) { out(word1); out(word2); out(a); out(b); }
            break; }
        case 0xf1: case 0xf4: case 0x8f: break;
        case 0xe0: case 0xe2: case 0xe3: draw(); break;
        case 0xe8: {
            const uint32_t x = G(0x118) >> 16 & 0x3ff;
            uint32_t y = G(0x118) & 0x3ff, *b = buffer();
            for (uint32_t i = 0; i < word2; i += 4, y = (y + 1) & 0x3ff) for (int k = 0; k < 4; k++) b[y * 1024 + ((x + k) & 0x3ff)] = pop();
            break; }
        case 0xe9: {
            const uint32_t x = G(0x118) >> 16 & 0x3ff, y = G(0x118) & 0x3ff, n = G(0x114) & 0xffff, l = G(0x114) >> 16, *b = buffer();
            out_n = out_r = 0;
            for (uint32_t i = 0; i < l; i++) for (uint32_t k = 0; k < n; k++) out(b[((y + i) & 0x3ff) * 1024 + ((x + k) & 0x3ff)]);
            break; }
        case 0x80: case 0xa4: case 0xa8: case 0xac: {
            uint32_t m = 0;
            for (int i = 0; i < 8; i++) if (word1 >> i & 1) m |= 15u << (4 * i);
            gram_w(reg, m, word2);
            break; }
        case 0xb0: for (uint32_t i = 0; i < word2; i++) gram_w(reg + 4 * i, 0xffffffffu, pop()); break;
        case 0xc0: case 0xc4: case 0xc8: case 0xcc: out(gram_r(reg)); break;
        case 0xd0: if (OUT - out_n < word2) return; for (uint32_t i = 0; i < word2; i++) out(gram_r(reg + 4 * i)); break;
        case 0xed:
            status |= 0x400;
            { const uint32_t from = texptr; while (words < word2 && in_n) { gfx_tex[texptr++ & 0xfffff] = pop(); words++; } if (gfx_sink && texptr != from) gfx_sink->tex(from & 0xfffff, texptr - from); }
            if (words < word2) return;
            break;
        default: board_log("gfx: unknown command %08x %08x (%u words waiting)", word1, word2, in_n); in_n = 0; break;
        }
        busy = false;
    }
}

void gfx_fifo_push(const uint32_t *w, int n, int fifo)
{
    if (in_n + n <= IN && (in_r + in_n) % IN + n <= IN) { const uint32_t p = (in_r + in_n) % IN; memcpy(in_w + p, w, 4 * (size_t)n); memset(in_from + p, fifo, (size_t)n); in_n += n; }
    else for (int i = 0; i < n; i++) if (in_n < IN) { const uint32_t p = (in_r + in_n) % IN; in_w[p] = w[i]; in_from[p] = (uint8_t)fifo; in_n++; } else board_log("gfx: FIFO full");
    run();
}

uint32_t gfx_out_r(void)
{
    run();
    if (!out_n) return 0;
    const uint32_t v = out_w[out_r];
    out_r = (out_r + 1) % OUT; out_n--;
    return v;
}

void gfx_request(uint64_t v)                   /* what the CPU wants to read next */
{
    run();
    if (v == 0x00a0000110500018ull) { const uint64_t r = regsel < 0x3000 ? regs[regsel] : 0; out_n = out_r = 0; out((uint32_t)(r >> 32)); out((uint32_t)r); }
    else if (v == 0x00a0000110520800ull) { out(status); status &= ~0x400u; }
    else if (v != 0x00a0000110520200ull) out(0);
}

static uint32_t last_fifo;
uint64_t gfx_status_r(uint32_t pa, int size)   /* 0xffff0000: ready and time to show a picture (one per vblank), FIFO test */
{
    const uint8_t b[8] = { (uint8_t)(0x78 | (board_vblank && !shown ? 0 : 3)), 0, 0x7f, 0, (uint8_t)(last_fifo & 3), 0, 0, 0 };
    uint64_t v = 0;
    for (int i = 0; i < size; i++) v = v << 8 | b[(pa + i) & 7];
    return v;
}

void gfx_status_w(uint32_t pa, uint64_t v, int size)
{
    for (int i = 0; i < size; i++) {
        const uint8_t b = (uint8_t)(v >> (8 * (size - 1 - i)));
        const int at = (pa + i) & 7;
        if (at == 0 && (b & 0x80)) loopback = false;
        if (at == 4) {
            if (b == 0xc0) { const uint32_t a = pop(); last_fifo = fifo_no; const uint32_t c = pop(); out(a); out(c); }
            else if (b == 0x80) loopback = true;
        }
    }
}
