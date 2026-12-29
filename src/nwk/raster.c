/* raster.c -- the Voodoo's triangles in software, point by point as the chip does: the reference for the OpenGL renderer, and the picture of runs without a window.
 * After MAME's voodoo_render.cpp (BSD-3-Clause, copyright Aaron Giles); see THIRD_PARTY.md. */
#include "voodoo.h"
#include <math.h>
#include <string.h>

typedef struct { int r, g, b, a; } Px;
static const uint8_t dith4[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 }, dith2[16] = { 8, 10, 8, 10, 11, 9, 11, 9, 8, 10, 8, 10, 11, 9, 11, 9 };
uint16_t vr_dither(uint32_t mode, int x, int y, int r, int g, int b)
{
    if (!(mode >> 8 & 1)) return (uint16_t)(r >> 3 << 11 | g >> 2 << 5 | b >> 3);
    const int d = (mode >> 11 & 1 ? dith2 : dith4)[(y & 3) * 4 + (x & 3)];
    #define RB(v) ((((v) << 1) - ((v) >> 4) + ((v) >> 7) + d) >> 4)
    return (uint16_t)(RB(r) << 11 | (((g << 2) - (g >> 4) + (g >> 6) + d) >> 4) << 5 | RB(b));
}
static inline Px argb(uint32_t v) { return (Px){ (int)(v >> 16 & 255), (int)(v >> 8 & 255), (int)(v & 255), (int)(v >> 24) }; }
static inline int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static int log2_8(double v, int frac) { if (v <= 0) return 0; int e; const double m = frexp(v, &e) * 2; return ((e - 1 - frac) << 8) + (int)(log2(m) * 256); }       /* 8 bits of fraction */

/* a 16-bit floating depth from W, whose 1.0 is bit 48 */
static int w_float(int64_t w) { const int e = w ? __builtin_clzll((uint64_t)w) - 16 : 48; return e < 0 ? 0 : e >= 16 ? 0xffff : ((e << 12) | (int)((w >> (35 - e)) ^ 0x1fff & 0x1fff)) + 1 & 0xffff; }
static int z_of(const Voodoo *v, int32_t z) { if (v->reg[V_FBZCP] >> 28 & 1) return clamp(z >> 12, 0, 0xffff); const uint32_t r = (uint32_t)z >> 12; return r == 0xfffff ? 0 : r == 0x10000 ? 0xffff : (int)(r & 0xffff); }

static uint32_t texel(const Tmu *t, uint32_t base, int s, int tt)
{
    const uint32_t f = t->mode >> 8 & 15;
    if (f < 8) return t->look[0][t->ram[(base + (uint32_t)(tt + s)) & (V_TEXMEM - 1)]];
    const uint8_t *const p = t->ram + ((base + 2u * (uint32_t)(tt + s)) & (V_TEXMEM - 2)); const uint32_t v = p[0] | (uint32_t)p[1] << 8;
    #define X5(x) (((x) & 31) << 3 | ((x) >> 2 & 7))
    switch (f) {
    case 10: return 0xff000000u | X5(v >> 11) << 16 | ((v >> 5 & 63) << 2 | (v >> 9 & 3)) << 8 | X5(v);
    case 11: return (v >> 15 ? 0xff000000u : 0) | X5(v >> 10) << 16 | X5(v >> 5) << 8 | X5(v);
    case 12: return (v >> 12) * 0x11000000u | (v >> 8 & 15) * 0x110000 | (v >> 4 & 15) * 0x1100 | (v & 15) * 0x11;
    }
    return (t->look[0][v & 255] & 0xffffff) | (v >> 8) << 24;
}
static Px fetch(const Tmu *t, int x, int y, double is, double it, double iw, int *lod_io)
{
    const uint32_t m = t->mode; int s, tt, lod = *lod_io;
    if (m & 1) { const double r = iw != 0 ? 256.0 / iw : 0; const double a = is * r, b = it * r; s = fabs(a) < 2e9 ? (int)a : 0; tt = fabs(b) < 2e9 ? (int)b : 0; lod -= log2_8(iw, 32); }
    else { s = (int)(is / 16777216.0); tt = (int)(it / 16777216.0); }
    if (m >> 3 & 1 && iw < 0) s = tt = 0;
    lod += t->lodbias;
    if (m >> 4 & 1) lod += dith4[(y & 3) * 4 + (x & 3)] << 4;
    lod = clamp(lod, t->lodmin, t->lodmax); *lod_io = lod;
    int l = lod >> 8; l += (int)(~t->lodmask >> l & 1); if (l > 8) l = 8;
    const uint32_t base = t->start[l]; const int sm = (int)(t->wmask >> l), tm = (int)(t->hmask >> l);
    if (lod == t->lodmin ? !(m >> 2 & 1) : !(m >> 1 & 1)) {
        s >>= l + 8; tt >>= l + 8;
        if (m >> 6 & 1) s = clamp(s, 0, sm);
        if (m >> 7 & 1) tt = clamp(tt, 0, tm);
        return argb(texel(t, base, s & sm, (tt & tm) * (sm + 1)));
    }
    s = (s >> l) - 0x80; tt = (tt >> l) - 0x80;
    const int fs = s & 0xf0, ft = tt & 0xf0; s >>= 8; tt >>= 8; int s1 = s + 1, t1 = tt + 1;
    if (m >> 6 & 1) { if (s < 0) s = s1 = 0; else if (s >= sm) s = s1 = sm; }
    if (m >> 7 & 1) { if (tt < 0) tt = t1 = 0; else if (tt >= tm) tt = t1 = tm; }
    s &= sm; s1 &= sm; tt = (tt & tm) * (sm + 1); t1 = (t1 & tm) * (sm + 1);
    const Px a = argb(texel(t, base, s, tt)), b = argb(texel(t, base, s1, tt)), c = argb(texel(t, base, s, t1)), d = argb(texel(t, base, s1, t1));
    #define BI(k) ((a.k * (256 - fs) + b.k * fs) * (256 - ft) + (c.k * (256 - fs) + d.k * fs) * ft) >> 16
    return (Px){ BI(r), BI(g), BI(b), BI(a) };
}
/* (other - local) * factor + local or alpha, for a colour or for alpha alone; the same unit is in the texture chips and in the pixel chip */
static inline int unit(int other, int local, int sub, int f, bool rev, int add, bool inv) { if (!rev) f ^= 255; int v = ((sub ? other - local : other) * (f + 1) >> 8) + add; v = clamp(v, 0, 255); return inv ? v ^ 255 : v; }
static Px tex_combine(const Tmu *t, Px l, Px o, int lod)
{
    const uint32_t m = t->mode; int det = 0;
    if ((m >> 14 & 7) == 4 || (m >> 23 & 7) == 4) { const int bias = (int8_t)((t->detail >> 8 & 63) << 2) * 64; if (bias > lod) { det = ((bias - lod) << (t->detail >> 14 & 7)) >> 8 & 255; const int most = (int)(t->detail & 255); if (det > most) det = most; } }
    if (m >> 12 & 1) o.r = o.g = o.b = 0;
    const int oa = m >> 21 & 1 ? 0 : o.a, k = (int)(m >> 14 & 7), ka = (int)(m >> 23 & 7), al = m >> 18 & 1, aa = m >> 19 & 1;
    #define F(c) (k == 1 ? l.c : k == 2 ? o.a : k == 3 ? l.a : k == 4 ? det : k == 5 ? lod & 255 : 0)
    #define A(c) (al && !aa ? l.c : aa && !al ? l.a : 0)
    return (Px){ unit(o.r, l.r, m >> 13 & 1, F(r), m >> 17 & 1, A(r), m >> 20 & 1), unit(o.g, l.g, m >> 13 & 1, F(g), m >> 17 & 1, A(g), m >> 20 & 1), unit(o.b, l.b, m >> 13 & 1, F(b), m >> 17 & 1, A(b), m >> 20 & 1),
                 unit(oa, l.a, m >> 22 & 1, ka == 1 || ka == 3 ? l.a : ka == 2 ? o.a : ka == 4 ? det : ka == 5 ? lod & 255 : 0, m >> 26 & 1, m >> 27 & 3 ? l.a : 0, m >> 29 & 1) };
    #undef F
    #undef A
}
static bool test(int f, int a, int b) { switch (f) { case 0: return false; case 1: return a < b; case 2: return a == b; case 3: return a <= b; case 4: return a > b; case 5: return a != b; case 6: return a >= b; } return true; }

/* one point: it: the interpolated colour; tx: the textures' */
static void point(Voodoo *v, uint16_t *to, uint16_t *aux, int x, int y, Px it, Px tx, int32_t z, int64_t w, int depth)
{
    const uint32_t *const R = v->reg; const uint32_t cp = R[V_FBZCP], fz = R[V_FBZMODE], am = R[V_ALPHAMODE], fm = R[V_FOGMODE];
    const int wf = w_float(w); int zv = depth >= 0 ? depth : fz >> 3 & 1 ? wf : z_of(v, z);
    if (depth < 0 && fz >> 16 & 1) zv = clamp(zv + (int16_t)R[V_ZACOLOR], 0, 0xffff);
    if (fz >> 2 & 1) { const uint32_t st = R[V_STIPPLE]; if (!(fz >> 12 & 1 ? st >> ((y & 3) << 3 | (~x & 7)) & 1 : st >> (31 - (x & 31)) & 1)) return; }
    if (fz >> 4 & 1 && !test((int)(fz >> 5 & 7), fz >> 20 & 1 ? (int)(R[V_ZACOLOR] & 0xffff) : zv, *aux)) return;
    const Px c0 = argb(R[V_COLOR0]), c1 = argb(R[V_COLOR1]);
    Px o = (cp & 3) == 0 ? it : (cp & 3) == 1 ? tx : (cp & 3) == 2 ? c1 : (Px){ 0, 0, 0, 0 };
    if (fz >> 1 & 1) {
        const Px k = argb(R[V_CHROMAKEY]), h = argb(R[V_CHROMARANGE]); const uint32_t cr = R[V_CHROMARANGE];
        if (!(cr >> 28 & 1)) { if (o.r == k.r && o.g == k.g && o.b == k.b) return; }
        else { const int b = (o.b >= k.b && o.b <= h.b) ^ (cr >> 24 & 1), g = (o.g >= k.g && o.g <= h.g) ^ (cr >> 25 & 1), r = (o.r >= k.r && o.r <= h.r) ^ (cr >> 26 & 1); if (cr >> 27 & 1 ? b | g | r : b & g & r) return; }
    }
    o.a = (cp >> 2 & 3) == 0 ? it.a : (cp >> 2 & 3) == 1 ? tx.a : (cp >> 2 & 3) == 2 ? c1.a : 0;
    if (fz >> 13 & 1 && !(o.a & 1)) return;
    Px l = (cp >> 7 & 1 ? tx.a >> 7 : cp >> 4 & 1) ? c0 : it;
    switch (cp >> 5 & 3) { case 0: l.a = it.a; break; case 1: l.a = c0.a; break; case 2: l.a = z_of(v, z) >> 8; break; default: l.a = clamp((int)(w >> 48), 0, 255); }
    const int k = (int)(cp >> 10 & 7), ka = (int)(cp >> 19 & 7), al = cp >> 14 & 1, aa = cp >> 15 & 1; const bool zo = cp >> 8 & 1;
    #define F(c) (k == 1 ? l.c : k == 2 ? o.a : k == 3 ? l.a : k == 4 ? tx.a : k == 5 ? tx.c : 0)
    #define A(c) (al && !aa ? l.c : aa && !al ? l.a : 0)
    Px c = { unit(zo ? 0 : o.r, l.r, cp >> 9 & 1, F(r), cp >> 13 & 1, A(r), cp >> 16 & 1), unit(zo ? 0 : o.g, l.g, cp >> 9 & 1, F(g), cp >> 13 & 1, A(g), cp >> 16 & 1), unit(zo ? 0 : o.b, l.b, cp >> 9 & 1, F(b), cp >> 13 & 1, A(b), cp >> 16 & 1),
             unit(cp >> 17 & 1 ? 0 : o.a, l.a, cp >> 18 & 1, ka == 1 || ka == 3 ? l.a : ka == 2 ? o.a : ka == 4 ? tx.a : 0, cp >> 22 & 1, cp >> 23 & 3 ? l.a : 0, cp >> 25 & 1) };
    if (am & 1 && !test((int)(am >> 1 & 7), c.a, (int)(am >> 24))) return;
    const Px pre = c;
    if (fm & 1) {
        Px f = argb(R[V_FOGCOLOR]);
        if (fm >> 5 & 1) { if (!(fm >> 2 & 1)) { f.r += c.r; f.g += c.g; f.b += c.b; } }
        else {
            int b;
            if (fm >> 1 & 1) f.r = f.g = f.b = 0;
            if (!(fm >> 2 & 1)) { f.r -= c.r; f.g -= c.g; f.b -= c.b; }
            switch (fm >> 3 & 3) {
            case 0: { const int q = fz >> 16 & 1 ? clamp(wf + (int16_t)R[V_ZACOLOR], 0, 0xffff) : wf; b = v->fog[q >> 10] + ((v->fogdelta[q >> 10] & 0xff) * (q >> 2 & 0xff) >> 10); break; }
            case 1: b = it.a; break; case 2: b = z_of(v, z) >> 8; break; default: b = clamp((int)(w >> 48), 0, 255);
            }
            b++;
            f.r = f.r * b >> 8; f.g = f.g * b >> 8; f.b = f.b * b >> 8;
            if (!(fm >> 2 & 1)) { f.r += c.r; f.g += c.g; f.b += c.b; }
        }
        c.r = clamp(f.r, 0, 255); c.g = clamp(f.g, 0, 255); c.b = clamp(f.b, 0, 255);
    }
    if (am >> 4 & 1) {
        const uint16_t p = *to; Px d = { X5(p >> 11), (p >> 5 & 63) << 2 | (p >> 9 & 3), X5(p), fz >> 18 & 1 ? *aux & 255 : 255 };
        if (fz >> 19 & 1 && fz >> 8 & 1) { const int s = (15 - (fz >> 11 & 1 ? dith2 : dith4)[(y & 3) * 4 + (x & 3)]) >> 1; d.r += s; d.g += s >> 1; d.b += s; }
        const int sa = c.a, da = d.a, sat = (sa < 256 - da ? sa : 256 - da) + 1; Px S, D;
        #define ALL(q) (Px){ q, q, q, 0 }
        switch (am >> 8 & 15) { case 1: S = ALL(sa + 1); break; case 2: S = (Px){ d.r + 1, d.g + 1, d.b + 1, 0 }; break; case 3: S = ALL(da + 1); break; case 4: S = ALL(256); break; case 5: S = ALL(256 - sa); break;
            case 6: S = (Px){ 256 - d.r, 256 - d.g, 256 - d.b, 0 }; break; case 7: S = ALL(256 - da); break; case 15: S = ALL(sat); break; default: S = ALL(0); }
        switch (am >> 12 & 15) { case 1: D = ALL(sa + 1); break; case 2: D = (Px){ c.r + 1, c.g + 1, c.b + 1, 0 }; break; case 3: D = ALL(da + 1); break; case 4: D = ALL(256); break; case 5: D = ALL(256 - sa); break;
            case 6: D = (Px){ 256 - c.r, 256 - c.g, 256 - c.b, 0 }; break; case 7: D = ALL(256 - da); break; case 15: D = (Px){ pre.r + 1, pre.g + 1, pre.b + 1, 0 }; break; default: D = ALL(0); }
        c.r = clamp((c.r * S.r + d.r * D.r) >> 8, 0, 255); c.g = clamp((c.g * S.g + d.g * D.g) >> 8, 0, 255); c.b = clamp((c.b * S.b + d.b * D.b) >> 8, 0, 255);
        c.a = clamp(((am >> 16 & 15) == 4 ? c.a : 0) + ((am >> 20 & 15) == 4 ? da : 0), 0, 255);
    }
    if (fz >> 9 & 1) *to = vr_dither(fz, x, y, c.r, c.g, c.b);
    if (fz >> 10 & 1) *aux = (uint16_t)(fz >> 18 & 1 ? c.a : zv);
}

/* the clipping rectangle counts from the origin the program chose: these games draw to 0-383 and clip to 0-383, with the origin at the bottom of 400 lines */
static bool area(const Voodoo *v, int *x0, int *x1, int *y0, int *y1)
{
    const uint32_t cx = v->reg[V_CLIPX], cy = v->reg[V_CLIPY];
    *x0 = 0; *x1 = (int)v->row; *y0 = 0; *y1 = 1024;
    if (v->reg[V_FBZMODE] & 1) { *x0 = (int)(cx >> 16 & 1023); if ((int)(cx & 1023) < *x1) *x1 = (int)(cx & 1023); *y0 = (int)(cy >> 16 & 1023); *y1 = (int)(cy & 1023); }
    return *x0 < *x1 && *y0 < *y1;
}
static uint16_t *drawn(Voodoo *v) { const uint32_t b = v->reg[V_FBZMODE] >> 14 & 3; return b > 1 ? NULL : v->fb + v->rgb[b ? v->back : v->front]; }

void vr_triangle(Voodoo *v)
{
    const uint32_t cp = v->reg[V_FBZCP], fz = v->reg[V_FBZMODE]; uint16_t *const fb = drawn(v); int cx0, cx1, cy0, cy1;
    if (!fb || !area(v, &cx0, &cx1, &cy0, &cy1)) return;
    const double X[3] = { v->ax / 16.0, v->bx / 16.0, v->cx / 16.0 }, Y[3] = { v->ay / 16.0, v->by / 16.0, v->cy / 16.0 };
    double top = Y[0], end = Y[0]; for (int i = 1; i < 3; i++) { if (Y[i] < top) top = Y[i]; if (Y[i] > end) end = Y[i]; }
    int y0 = (int)ceil(top - 0.5), y1 = (int)ceil(end - 0.5); const bool flip = fz >> 17 & 1;
    if (y0 < 0) y0 = 0;
    if (y1 > 1024) y1 = 1024;
    const bool tex = cp >> 27 & 1; int lod[2] = { 0, 0 };
    const bool one = tex && (v->tmu[0].mode >> 12 & 1) && !(v->tmu[0].mode >> 23 & 7) && v->tmu[0].mode >> 21 & 1;       /* unit 0 takes nothing from unit 1 */
    if (tex) for (int i = 0; i < 2; i++) {
        Tmu *const t = &v->tmu[i]; if (t->dirty) vtex_look(v, t);
        const double a = (double)t->dx.s * (double)t->dx.s + (double)t->dx.t * (double)t->dx.t, b = (double)t->dy.s * (double)t->dy.s + (double)t->dy.t * (double)t->dy.t;
        lod[i] = log2_8(a > b ? a : b, 64) / 2;
    }
    for (int y = y0; y < y1; y++) {
        const int sy = flip ? v->yorigin - y : y; double lo = 1e9, hi = -1e9;
        if (y < cy0 || y >= cy1 || sy < 0) continue;
        for (int i = 0; i < 3; i++) { const int j = (i + 1) % 3; const double c = y + 0.5; if ((Y[i] <= c) == (Y[j] <= c)) continue; const double x = X[i] + (c - Y[i]) * (X[j] - X[i]) / (Y[j] - Y[i]); if (x < lo) lo = x; if (x > hi) hi = x; }
        int x0 = (int)ceil(lo - 0.5), x1 = (int)ceil(hi - 0.5);
        if (x0 < cx0) x0 = cx0;
        if (x1 > cx1) x1 = cx1;
        const int dy = y - (v->ay >> 4); const uint32_t row = (uint32_t)sy * v->row;
        for (int x = x0; x < x1; x++) {
            if (v->rgb[1] && row + (uint32_t)x >= v->rgb[1]) break;
            const int dx = x - (v->ax >> 4); int q[4];
            for (int i = 0; i < 4; i++) {
                const int32_t c = (int32_t)((uint32_t)(v->c[i] + dy * v->cdy[i] + dx * v->cdx[i]) << 8) >> 20;
                q[i] = cp >> 28 & 1 ? clamp(c, 0, 255) : (c & 0xfff) == 0xfff ? 0 : (c & 0xfff) == 0x100 ? 255 : c & 255;
            }
            Px tx = { 0, 0, 0, 0 };
            if (tex) {
                if (!one) { const Tmu *const t = &v->tmu[1]; int l = lod[1]; const Px p = fetch(t, x, sy, (double)(t->at.s + dy * t->dy.s + dx * t->dx.s), (double)(t->at.t + dy * t->dy.t + dx * t->dx.t), (double)(t->at.w + dy * t->dy.w + dx * t->dx.w), &l); tx = tex_combine(t, p, tx, l); }
                const Tmu *const t = &v->tmu[0]; int l = lod[0]; const Px p = fetch(t, x, sy, (double)(t->at.s + dy * t->dy.s + dx * t->dx.s), (double)(t->at.t + dy * t->dy.t + dx * t->dx.t), (double)(t->at.w + dy * t->dy.w + dx * t->dx.w), &l); tx = tex_combine(t, p, tx, l);
            }
            point(v, fb + row + x, v->fb + ((v->aux + row + (uint32_t)x) & (V_FBMEM / 2 - 1)), x, sy, (Px){ q[0], q[1], q[2], q[3] }, tx, (int32_t)((uint32_t)v->z + (uint32_t)dy * (uint32_t)v->zdy + (uint32_t)dx * (uint32_t)v->zdx), (v->w + dy * v->wdy + dx * v->wdx) * 65536, -1);
        }
    }
}
void vr_point(Voodoo *v, int x, int y, uint32_t c, uint16_t depth)
{
    int x0, x1, y0, y1; uint16_t *const fb = drawn(v); const int sy = v->reg[V_FBZMODE] >> 17 & 1 ? v->yorigin - y : y;
    if (!fb || !area(v, &x0, &x1, &y0, &y1) || x < x0 || x >= x1 || y < y0 || y >= y1 || sy < 0) return;
    const uint32_t at = (uint32_t)sy * v->row + (uint32_t)x;
    point(v, fb + at, v->fb + ((v->aux + at) & (V_FBMEM / 2 - 1)), x, sy, argb(c), (Px){ 0, 0, 0, 0 }, depth << 12, (int64_t)depth << 32, depth);
}
void vr_fill(Voodoo *v)
{
    int x0, x1, y0, y1; uint16_t *const fb = drawn(v); const uint32_t fz = v->reg[V_FBZMODE], cx = v->reg[V_CLIPX], cy = v->reg[V_CLIPY]; const Px c = argb(v->reg[V_COLOR1]);
    x0 = (int)(cx >> 16 & 1023); x1 = (int)(cx & 1023); y0 = (int)(cy >> 16 & 1023); y1 = (int)(cy & 1023);
    if (!fb) return;
    if (x1 > (int)v->row) x1 = (int)v->row;
    for (int y = y0; y < y1; y++) {
        const int sy = fz >> 17 & 1 ? v->yorigin - y : y; if (sy < 0) continue;
        const uint32_t row = (uint32_t)sy * v->row; if (v->rgb[1] && row + (uint32_t)x1 > v->rgb[1]) continue;
        for (int x = x0; x < x1; x++) { if (fz >> 9 & 1) fb[row + (uint32_t)x] = vr_dither(fz, x, y, c.r, c.g, c.b); if (fz >> 10 & 1) v->fb[(v->aux + row + (uint32_t)x) & (V_FBMEM / 2 - 1)] = (uint16_t)v->reg[V_ZACOLOR]; }
    }
}
