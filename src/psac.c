/* psac.c -- the K001604 on Racing Jam DX's LAN board: two rotating and scaling tilemaps, one behind the 3D and one in front.
 * Ported to C from MAME's k001604.cpp (BSD-3-Clause, copyright Ville Linde); see THIRD_PARTY.md. */
#include "board.h"
#include <stdlib.h>

static uint32_t reg[64], tiles[0x8000], pal[0x4000];
bool psac_555;                                 /* the NWK-TR boards: 15-bit colours, and twice as many */
static bool changed = true; static uint32_t chance;          /* the same after every start: rec.h */
bool psac_changed(void) { const bool c = changed; changed = false; return c; }
static uint8_t chr[2][0x80000];                /* [front, back] pixels in the order they are shown */

void psac_reset(void) { memset(reg, 0, sizeof reg); memset(tiles, 0, sizeof tiles); memset(chr, 0, sizeof chr); memset(pal, 0, sizeof pal); chance = 1; }

static uint32_t *word(uint32_t a)
{
    a &= 0xfffff;
    if (a < 0x100) return &reg[a >> 2];
    if (a >= 0x10000 && a < (psac_555 ? 0x20000u : 0x18000u)) return &pal[(a & 0xffff) >> 2];
    if (a >= 0x20000 && a < 0x40000) return &tiles[(a & 0x1ffff) >> 2];
    return NULL;
}

static uint8_t *pix(uint32_t a, int *back)
{
    *back = reg[0x18] >> 24 & 1;
    const uint32_t bank = *back ? reg[0x18] >> 8 & 3 : reg[0x18] & 3;
    return chr[*back] + ((((a & 0x3ffff) >> 2) + bank * 0x10000) * 2 & 0x7fffe);
}

uint32_t psac_r(uint32_t a, int size)
{
    uint32_t v = 0;
    if ((a & 0xfffff) >= 0x40000) { int b; const uint8_t *p = pix(a, &b); v = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 8; }
    else if ((a & 0xfffffc) == 0x54 + 0x200000 || (a & 0xfffffc) == 0x5c + 0x200000) { chance = chance * 1664525 + 1013904223; v = chance ^ chance >> 16; }
    else { const uint32_t *w = word(a); if (w) v = *w; }
    return size == 4 ? v : v >> (8 * (4 - size - (a & 3))) & (size == 2 ? 0xffff : 0xff);
}

void psac_w(uint32_t a, uint32_t v, int size)
{
    const int sh = 8 * (4 - size - (a & 3));
    const uint32_t m = size == 4 ? 0xffffffffu : (size == 2 ? 0xffffu : 0xffu) << sh, d = size == 4 ? v : v << sh;
    if ((a & 0xfffff) >= 0x40000) { int b; uint8_t *p = pix(a, &b); if (m & 0xff000000u && p[0] != d >> 24) { p[0] = d >> 24; changed = true; } if (m & 0xff00 && p[1] != (d >> 8 & 0xff)) { p[1] = d >> 8 & 0xff; changed = true; } return; }
    uint32_t *w = word(a);
    if (w && (*w & m) != (d & m)) { *w = (*w & ~m) | (d & m); changed = true; }
}

static inline uint32_t texel(bool front, int x, int y, int size)       /* palette index */
{
    const bool portrait = reg[0x18] & 0x40000, swap = reg[0x1b] & 0x40000000;
    const uint32_t base = portrait ? (front == swap ? 0x4000 : 0) : (front ? 0 : 128), pitch = portrait ? 128 : 256;
    const uint32_t t = tiles[((y / size) * pitch + x / size + base) & 0x7fff];
    x &= size - 1; y &= size - 1;
    if (t & 0x400000) x = size - 1 - x;
    if (t & 0x800000) y = size - 1 - y;
    const uint32_t c = size == 8 ? (t & 0x1fff) * 64 + y * 8 + x : (t & 0x7ff) * 256 + y * 16 + x;
    return (t >> 17 & 31) << 8 | chr[!front][c & 0x7ffff];
}

void psac_draw(uint32_t *dst, int pitch, int w, int h, bool front)     /* screen point 0,0 is the first visible one (40, 31 in the chip's raster) */
{
    if (!(reg[0x18] & (front ? 0x80000000u : 0x40000000u))) return;
    static const int dim[4] = { 128, 128, 64, 32 };
    const uint32_t *r = reg + (front ? 0 : 8);
    int32_t sx = (int32_t)(int16_t)(r[0] >> 16) << 13, sy = (int32_t)(int16_t)r[0] << 13, xx, yx, xy, yy;
    if (front) { yy = (int16_t)r[1]; xy = (int16_t)(r[1] >> 16); yx = (int16_t)r[2]; xx = (int16_t)(r[2] >> 16); }
    else { xx = (int16_t)r[1]; yx = (int16_t)(r[1] >> 16); xy = (int16_t)r[2]; yy = (int16_t)(r[2] >> 16); }
    xx *= 32; yx *= 32; xy *= 32; yy *= 32;
    const int size = front || (reg[0x18] & 0x400000) ? 8 : 16;
    uint32_t mx = 128 * size - 1, my = mx, ox = 0;
    if (!front && (reg[0x1b] & 0x800)) { mx = dim[reg[0x1b] >> 9 & 3] * size - 1; my = dim[reg[0x1b] >> 5 & 3] * size - 1; ox = (reg[0x1b] >> 1 & 3) * 32 * size; }
    for (int y = 0; y < h; y++, sx += yx, sy += yy, dst += pitch) {
        uint32_t cx = sx, cy = sy;
        for (int x = 0; x < w; x++, cx += xx, cy += xy) {
            const uint32_t p = texel(front, (((cx >> 16) + (psac_555 ? 44 : 40)) & mx) + ox, ((cy >> 16) + 31) & my, size);
            if (front && !(p & 0xff)) continue;
            const uint32_t c = pal[p];
            dst[x] = 0xff000000u | (psac_555 ? (c >> 10 & 31) * 0x210000 >> 2 & 0xff0000 | (c >> 5 & 31) * 0x2100 >> 2 & 0xff00 | (c & 31) * 0x21 >> 2 : c >> 8);
        }
    }
}
