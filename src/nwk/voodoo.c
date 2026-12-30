/* voodoo.c -- the Voodoo's registers, frame buffer and texture memory, swaps. After MAME's voodoo.cpp (BSD-3-Clause, copyright Aaron Giles); see THIRD_PARTY.md.
 * Its queues are not here: every write is carried out at once. */
#include "voodoo.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int voodoo_line; const VoodooSink *voodoo_sink; bool voodoo_both; void (*voodoo_undo)(Voodoo *v, int unit, uint32_t *at);
enum { CHIP = 0x0001121a, KIND = 0x04000002 };
static inline uint32_t bswap(uint32_t v) { return __builtin_bswap32(v); }

Voodoo *voodoo_new(int b)
{
    Voodoo *const v = calloc(1, sizeof *v);
    v->board = b; v->fb = calloc(1, V_FBMEM);
    for (int i = 0; i < 2; i++) v->tmu[i].ram = calloc(1, V_TEXMEM + 8);
    return v;
}
void voodoo_reset(Voodoo *v)
{
    uint16_t *const fb = v->fb; uint8_t *const a = v->tmu[0].ram, *const b = v->tmu[1].ram; const int n = v->board;
    memset(v, 0, sizeof *v);
    v->board = n; v->fb = fb; v->tmu[0].ram = a; v->tmu[1].ram = b; v->row = 512; v->buffers = 2; v->back = 1; v->tmu[0].dirty = v->tmu[1].dirty = true;
    for (int i = 0; i < 33; i++) { const uint32_t x = i == 32 ? 255 : (uint32_t)i * 8; v->clut[i] = x * 0x10101; }
}

void voodoo_back(Voodoo *v, const Voodoo *was)
{
    const uint32_t c0 = v->tmu[0].change, c1 = v->tmu[1].change, t = v->texels, f = v->fogs;
    *v = *was;
    v->tmu[0].change = c0 + 1; v->tmu[1].change = c1 + 1; v->texels = t + 1; v->fogs = f + 1; v->tmu[0].dirty = v->tmu[1].dirty = true;      /* whoever goes by these looks again */
}

/* ---- textures */
static uint32_t x5(uint32_t v) { v &= 31; return v << 3 | v >> 2; }
static uint32_t x3(uint32_t v) { v &= 7; return v << 5 | v << 2 | v >> 1; }
static int32_t sx(uint32_t v, int bits) { return (int32_t)(v << (32 - bits)) >> (32 - bits); }
void vtex_look(Voodoo *v, Tmu *t)
{
    (void)v; t->dirty = false;
    t->lodmin = (int32_t)(t->lod & 63) << 6; const int32_t top = t->lod >> 6 & 63; t->lodmax = (top > 32 ? 32 : top) << 6; t->lodbias = sx(t->lod >> 12, 6) << 6;
    t->lodmask = t->lod >> 19 & 1 ? t->lod >> 18 & 1 ? 0x0aa : 0x155 : 0x1ff;
    t->wmask = t->hmask = 0xff; if (t->lod >> 20 & 1) t->hmask >>= t->lod >> 21 & 3; else t->wmask >>= t->lod >> 21 & 3;
    uint32_t at = 0;
    for (int l = 0; l <= 8; l++) {
        const uint32_t b = t->lod >> 24 & 1 ? t->base[l > 3 ? 3 : l] : t->base[0];
        t->start[l] = ((b & 0xfffff) * 8 + at) & (V_TEXMEM - 1);
        if (t->lodmask >> l & 1) { uint32_t n = ((t->wmask >> l) + 1) * ((t->hmask >> l) + 1); if (l >= 3 && n < 4) n = 4; at += n << (t->mode >> 11 & 1); }
    }
    const uint32_t f = t->mode >> 8 & 15;
    for (uint32_t i = 0; i < 256; i++) switch (f) {
    case 0: case 8: t->look[0][i] = 0xff000000u | x3(i >> 5) << 16 | x3(i >> 2) << 8 | (i & 3) * 0x55; break;
    case 1: case 9: {
        const uint32_t *const n = t->ncc + (t->mode >> 5 & 1) * 12; const int y = n[i >> 6] >> (8 * (i >> 4 & 3)) & 255; const uint32_t p = n[4 + (i >> 2 & 3)], q = n[8 + (i & 3)];
        int r = y + sx(p >> 18, 9) + sx(q >> 18, 9), g = y + sx(p >> 9, 9) + sx(q >> 9, 9), b = y + sx(p, 9) + sx(q, 9);
        r = r < 0 ? 0 : r > 255 ? 255 : r; g = g < 0 ? 0 : g > 255 ? 255 : g; b = b < 0 ? 0 : b > 255 ? 255 : b;
        t->look[0][i] = 0xff000000u | (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)b; break; }
    case 2: t->look[0][i] = i * 0x01010101u; break;
    case 3: t->look[0][i] = 0xff000000u | i * 0x10101; break;
    case 4: t->look[0][i] = (i >> 4) * 0x11000000u | (i & 15) * 0x111111; break;
    case 13: t->look[0][i] = i * 0x10101; break;
    default: t->look[0][i] = 0xff000000u | t->pal[i]; break;
    }
}
static void tex_w(Voodoo *v, uint32_t a, uint32_t d)
{
    const uint32_t n = a >> 19 & 3, lod = a >> 15 & 15, tt = a >> 7 & 255;
    if (n > 1 || lod > 8) return;
    Tmu *const t = &v->tmu[n];
    if (t->dirty) vtex_look(v, t);
    if (t->lod >> 25 & 1) d = bswap(d);
    if (t->lod >> 26 & 1) d = d >> 16 | d << 16;
    const uint32_t two = t->mode >> 11 & 1, ts = (a << (v->tmu[0].mode >> 31 && !two ? 2 : 1)) & 255;
    const uint32_t at = (t->start[lod] + ((tt * ((t->wmask >> lod) + 1) + ts) << two)) & (V_TEXMEM - 4);
    if (!memcmp(t->ram + at, &d, 4)) return;
    if (voodoo_undo) voodoo_undo(v, (int)n, (uint32_t *)(t->ram + at));
    memcpy(t->ram + at, &d, 4); v->texels++;
    if (voodoo_sink) voodoo_sink->texels(v, (int)n, at);
}

/* ---- the frame buffer, written directly */
static uint16_t *buffer(Voodoo *v, uint32_t which) { return which == 0 ? v->fb + v->rgb[v->front] : which == 1 ? v->fb + v->rgb[v->back] : which == 2 ? v->fb + v->aux : NULL; }
static void lfb_w(Voodoo *v, uint32_t a, uint32_t d)
{
    const uint32_t m = v->reg[V_LFBMODE], f = m & 15, lanes = m >> 9 & 3;
    if (m >> 12 & 1) d = bswap(d);
    if (m >> 11 & 1) d = d >> 16 | d << 16;
    uint32_t c[2] = { 0, 0 }; uint16_t z[2]; int n = 1; bool col = true, dep = false, alpha = false;
    z[0] = z[1] = (uint16_t)v->reg[V_ZACOLOR]; const uint32_t za = v->reg[V_ZACOLOR] & 0xff000000u;
    if (f == 15) { n = 2; col = false; dep = true; z[0] = (uint16_t)d; z[1] = (uint16_t)(d >> 16); }
    else if (f == 4 || f == 5) {
        const uint32_t r = lanes == 1 ? (d & 0xff00ff00u) | (d & 255) << 16 | (d >> 16 & 255) : lanes == 2 ? d >> 8 | d << 24 : lanes == 3 ? bswap(d) : d;
        c[0] = f == 5 ? r : (r & 0xffffff) | za; alpha = f == 5;
    } else {
        const bool both = f < 4; n = both ? 2 : 1; const int k = (int)(f & 3);
        if (!both) { z[0] = (uint16_t)(d >> 16); dep = true; }
        for (int i = 0; i < n; i++) {
            const uint32_t p = d >> (16 * i) & 0xffff; uint32_t r, g, b, al = 0;
            if (k == 0) { r = x5(p >> 11); g = (p >> 5 & 63) << 2 | (p >> 9 & 3); b = x5(p); }
            else if (lanes & 2) { r = x5(p >> 11); g = x5(p >> 6); b = x5(p >> 1); al = p & 1; } else { r = x5(p >> 10); g = x5(p >> 5); b = x5(p); al = p >> 15; }
            if (lanes & 1) { const uint32_t t = r; r = b; b = t; }
            c[i] = r << 16 | g << 8 | b | (k == 2 ? al * 0xff000000u : za);
        }
        alpha = k == 2;
    }
    if (n == 2) a <<= 1;
    const int x = (int)(a & 1023), y = (int)(a >> 10 & 1023);
    uint16_t *const to = buffer(v, m >> 4 & 3);
    if (!to) return;
    const uint32_t fz = v->reg[V_FBZMODE];
    if (m >> 8 & 1) { for (int i = 0; i < n; i++) vr_point(v, x + i, y, c[i], z[i]); return; }
    const int sy = m >> 13 & 1 ? v->yorigin - y : y;
    if (sy < 0 || (uint32_t)(x + n) > v->row) return;
    for (int i = 0; i < n; i++) {
        const uint32_t at = (uint32_t)sy * v->row + (uint32_t)(x + i);
        if (to + at >= v->fb + V_FBMEM / 2) return;
        if (col) to[at] = vr_dither(fz, x + i, sy, c[i] >> 16 & 255, c[i] >> 8 & 255, c[i] & 255);
        if (v->aux + at < V_FBMEM / 2) { if (fz >> 18 & 1) { if (alpha) v->fb[v->aux + at] = (uint16_t)(c[i] >> 24); } else if (dep) v->fb[v->aux + at] = z[i]; }
    }
}
static uint32_t lfb_r(Voodoo *v, uint32_t a)
{
    const uint32_t m = v->reg[V_LFBMODE]; a <<= 1;
    const int x = (int)(a & 1023); int y = (int)(a >> 10 & 1023); if (m >> 13 & 1) y = v->yorigin - y;
    const uint16_t *const p = buffer(v, m >> 6 & 3); const uint32_t at = (uint32_t)y * v->row + (uint32_t)x;
    if (!p || y < 0 || p + at + 1 >= v->fb + V_FBMEM / 2) return 0xffffffffu;
    uint32_t d = p[at] | (uint32_t)p[at + 1] << 16;
    if (m >> 15 & 1) d = d >> 16 | d << 16;
    if (m >> 16 & 1) d = bswap(d);
    return d;
}

/* ---- swaps and the screen */
static void swap(Voodoo *v) { if (voodoo_sink) voodoo_sink->swap(v); v->front = (v->front + 1) % v->buffers; v->back = (v->front + 1) % v->buffers; if (v->swaps_due) v->swaps_due--; v->blanks = 0; v->swap_wait = false; v->swaps++; }
void voodoo_vblank(Voodoo *v, bool on)
{
    v->blank = on;
    if (!on) return;
    if (v->blanks < 250) v->blanks++;
    if (v->swap_wait && v->blanks >= v->swap_every) swap(v);
}
static void memory(Voodoo *v)                  /* where the buffers are */
{
    const uint32_t pages = (v->reg[V_INIT2] >> 11 & 511) * 0x800, three = v->reg[V_INIT2] >> 4 & 1, most = V_FBMEM / 2 - 1;
    v->row = (v->reg[V_INIT1] >> 4 & 15) * 64; if (!v->row) v->row = 64;
    v->buffers = three ? 3 : 2;
    for (uint32_t i = 0; i < 3; i++) v->rgb[i] = i * pages > most ? most : i * pages;
    v->aux = (three ? 3 : 2) * pages; if (v->aux > most) v->aux = most;
    if (v->front >= v->buffers) v->front = 0;
    v->back = (v->front + 1) % v->buffers;
}
void voodoo_picture(const Voodoo *v, uint32_t *to, int w, int h)
{
    uint8_t r[32], g[64];
    if (v->reg[V_INIT1] >> 12 & 1) { memset(to, 0, sizeof *to * (size_t)(w * h)); return; }          /* blanked */
    uint8_t b[32];
    #define GAMMA(x, s) (uint8_t)(((v->clut[(x) >> 3] >> (s) & 255) * (8 - ((x) & 7)) + (v->clut[((x) >> 3) + 1] >> (s) & 255) * ((x) & 7)) >> 3)
    for (uint32_t i = 0; i < 32; i++) { r[i] = GAMMA(x5(i), 16); b[i] = GAMMA(x5(i), 0); }
    for (uint32_t i = 0; i < 64; i++) { const uint32_t x = i << 2 | i >> 4; g[i] = GAMMA(x, 8); }
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        const uint32_t at = v->rgb[v->front] + (uint32_t)y * v->row + (uint32_t)x; const uint16_t p = at < V_FBMEM / 2 ? v->fb[at] : 0;
        to[y * w + x] = 0xff000000u | (uint32_t)r[p >> 11] << 16 | (uint32_t)g[p >> 5 & 63] << 8 | b[p & 31];
    }
}

/* ---- registers */
static int64_t f32(uint32_t d) { float f; memcpy(&f, &d, 4); return isfinite(f) ? (int64_t)((double)f * 4294967296.0) : 0; }
static int32_t f12(uint32_t d) { float f; memcpy(&f, &d, 4); const double x = (double)f * 4096.0; return x > 2147483647.0 ? 0x7fffffff : x > -2147483648.0 ? (int32_t)x : (int32_t)0x80000000u; }
static int32_t f4(uint32_t d) { float f; memcpy(&f, &d, 4); return isfinite(f) && fabsf(f) < 1e6f ? (int16_t)(int32_t)(f * 16.0f) : 0; }

static void triangle(Voodoo *v)
{
    if (v->reg[V_FBZCP] >> 26 & 1) {           /* the values at the first point's centre, not at the first corner */
        const int32_t x = 8 - (v->ax & 15), y = 8 - (v->ay & 15);
        for (int i = 0; i < 4; i++) v->c[i] += (y * v->cdy[i] + x * v->cdx[i]) >> 4;
        v->z += (int32_t)(((int64_t)y * v->zdy + (int64_t)x * v->zdx) >> 4); v->w += (y * v->wdy + x * v->wdx) >> 4;
        for (int i = 0; i < 2; i++) { Tmu *const t = &v->tmu[i]; t->at.s += (y * t->dy.s + x * t->dx.s) >> 4; t->at.t += (y * t->dy.t + x * t->dx.t) >> 4; t->at.w += (y * t->dy.w + x * t->dx.w) >> 4; }
    }
    v->triangles++;
    if (voodoo_sink) voodoo_sink->triangle(v);
    if (!voodoo_sink || voodoo_both) vr_triangle(v);
}
static void reg_w(Voodoo *v, uint32_t chips, uint32_t r, uint32_t d)
{
    const bool fl = r >= 0x20 && r <= 0x40;
    if (!chips) chips = 15;
    if (r < 0x40 && (r & 31) >= 2 && (r & 31) < 8) {      /* the corners */
        int32_t *const p[6] = { &v->ax, &v->ay, &v->bx, &v->by, &v->cx, &v->cy }; *p[(r & 31) - 2] = fl ? f4(d) : (int16_t)d; return;
    }
    if (r < 0x40 && (r & 31) >= 8) {           /* the values at a corner, and how they change along x and y */
        const uint32_t k = (r & 31) - 8, what = k & 7, how = k >> 3;
        if (what < 3 || what == 4) { if (chips & 1) (how == 0 ? v->c : how == 1 ? v->cdx : v->cdy)[what == 4 ? 3 : what] = fl ? f12(d) : sx(d, 24); }
        else if (what == 3) { if (chips & 1) *(how == 0 ? &v->z : how == 1 ? &v->zdx : &v->zdy) = fl ? f12(d) : (int32_t)d; }
        else {
            const int64_t x = fl ? f32(d) : (int64_t)(int32_t)d << (what == 7 ? 2 : 14);
            if (what == 7 && chips & 1) *(how == 0 ? &v->w : how == 1 ? &v->wdx : &v->wdy) = x;
            for (int i = 0; i < 2; i++) if (chips >> (1 + i) & 1) { Stw *const q = how == 0 ? &v->tmu[i].at : how == 1 ? &v->tmu[i].dx : &v->tmu[i].dy; *(what == 5 ? &q->s : what == 6 ? &q->t : &q->w) = x; }
        }
        return;
    }
    if (r == 0x20 || r == 0x40) { triangle(v); return; }
    if (r >= V_TEXMODE) {
        for (int i = 0; i < 2; i++) if (chips >> (1 + i) & 1) {
            Tmu *const t = &v->tmu[i]; const uint32_t k = r - V_TEXMODE;
            if (k == 0) t->mode = d; else if (k == 1) t->lod = d; else if (k == 2) t->detail = d; else if (k < 7) t->base[k - 3] = d;
            else if (k >= 9 && k < 33) { const uint32_t n = k - 9; if (n >= 4 && n < 12 && d >> 31) t->pal[(d >> 23 & 0xfe) | (n & 1)] = d & 0xffffff; else t->ncc[n] = d; }
            t->dirty = true; t->change++;
        }
        return;
    }
    if (!(chips & 1)) return;
    if (r >= V_INIT4 && r <= V_INIT3 && r != V_LINE && r < V_INIT0 + 4 && (r == V_INIT4 || r >= V_INIT0) && !(v->pci[0x10] & 1)) return;      /* only when the PCI side allows it */
    switch (r) {
    case V_FILL: if (voodoo_sink) voodoo_sink->fill(v); if (!voodoo_sink || voodoo_both) vr_fill(v); return;
    case V_SWAP: v->swap_wait = true; v->swap_every = d >> 1 & 255; if (!(d & 1)) swap(v); return;
    case V_NOP: return;
    case V_CLUT: if (!(v->reg[V_INIT1] >> 8 & 1) && d >> 24 <= 32) v->clut[d >> 24] = d & 0xffffff; return;
    case V_DAC: { const uint32_t n = (d >> 8 & 7) + 8 * (d >> 12 & 3); if (!(d >> 11 & 1)) v->dac[n] = (uint8_t)d; else { v->dac_out = v->dac[n]; if (n == 5) { if (v->dac[7] == 1) v->dac_out = 0x55; else if (v->dac[7] == 7) v->dac_out = 0x71; else if (v->dac[7] == 11) v->dac_out = 0x79; } } return; }
    }
    v->reg[r] = d;
    if (r >= V_FOGTABLE && r < V_FOGTABLE + 32) { v->fogs++; const uint32_t n = 2 * (r - V_FOGTABLE); v->fogdelta[n] = (uint8_t)d; v->fog[n] = (uint8_t)(d >> 8); v->fogdelta[n + 1] = (uint8_t)(d >> 16); v->fog[n + 1] = (uint8_t)(d >> 24); }
    if (r == V_INIT1 || r == V_INIT2) memory(v);
    if (r == V_INIT3) v->yorigin = (int)(d >> 22 & 0x3ff);
}

uint32_t voodoo_r(Voodoo *v, uint32_t a)
{
    if (a < 0x100000) {
        a &= 255;
        if (a == V_STATUS) return 0x3f | (uint32_t)v->blank << 6 | (uint32_t)v->front << 10 | 0xffffu << 12 | (uint32_t)(v->swaps_due > 7 ? 7 : v->swaps_due) << 28;
        if (a == V_LINE) return v->blank ? 0 : (uint32_t)voodoo_line;
        if (a == V_INIT2 && v->pci[0x10] >> 2 & 1) return v->dac_out;
        return v->reg[a];
    }
    return a < 0x200000 ? lfb_r(v, a & 0xfffff) : 0xffffffffu;
}
void voodoo_w(Voodoo *v, uint32_t a, uint32_t d)
{
    v->writes++;
    if (a >= 0x200000) { tex_w(v, a & 0x1fffff, d); return; }
    if (a >= 0x100000) { lfb_w(v, a & 0xfffff, d); return; }
    uint32_t r = a & 255;
    if (a >> 18 & 1 && v->reg[V_INIT0] >> 3 & 1) d = bswap(d);
    if (a >> 19 & 1 && v->reg[V_INIT3] & 1 && r < 0x40 && (r & 31) >= 8) { const uint32_t k = (r & 31) - 8; r = (r & 32) + 8 + k / 3 + k % 3 * 8; }      /* the other order: a value with its two steps */
    if (r == V_SWAP) v->swaps_due++;
    reg_w(v, a >> 8 & 15, r, d);
}
uint32_t voodoo_pci_r(Voodoo *v, uint32_t r) { return r == 0 ? CHIP : r == 2 ? KIND : r == 4 ? v->pci[4] | 8 : v->pci[r & 63]; }
void voodoo_pci_w(Voodoo *v, uint32_t r, uint32_t d) { v->pci[r & 63] = r == 4 ? d & 0xff000000u : r == 15 ? d & 255 : d; }      /* the 403 wants to read back only the interrupt line, without the pin */
