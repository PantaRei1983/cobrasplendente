/* gfx.h -- what the graphics chip draws, for a renderer that takes the place of the software one (src/host/render_gl.c) */
#ifndef GFX_H
#define GFX_H
#include "board.h"

typedef struct { float x, y, z, w, u, v, r, g, b, a, iz; } Vtx;    /* x, y on the 512x400 screen; z: more is nearer; u, v over w (0..1 = the texture once); colours 0..255; iz = 1 / distance */
typedef struct { bool alpha_test, depth_write, textured; uint32_t zmode, blend, format, address, fog, wrap, stencil, stencil_op; } Draw;
/* format: bits 28-31 / 24-27 the texture's width / height (1 << n), 2-4 the texel format (6 = 4444, else 5551); address: in 32-bit words of gfx_tex.
 * wrap: what lies beyond the texture's edges, bits 17-19 sideways and 14-16 up and down: 0 it repeats, 1 it repeats mirrored (much of the roads), 2 its edge goes on.
 * blend: source factor in bits 20-23, destination in 12-15 (0 = not set: the alpha of textures); the alpha is the
 * texture's times the vertex's. fog: 0 or 0xff000000 | RGB, the colour seen where the vertex's alpha (then the fog's factor) is 0, with nothing else blended. zmode 7 always passes; the others nearer or equal.
 * stencil: 0 = not used, else bits 29-31 when it passes (6 the stencil is not the reference, 7 always), 16-23 the reference, 4-11 the mask of both; stencil_op: what
 * becomes of it then, 0 it stays, 1 none, 2 the reference */
typedef struct {
    void (*draw)(const Draw *d, const Vtx *v, int n, int kind);        /* kind 0 triangle strip, 2 points, 3 lines */
    void (*swap)(void);                                                /* the picture is finished */
    void (*tex)(uint32_t word, uint32_t count);                        /* texture memory changed */
} GfxSink;
void gfx_line(const Vtx *a, const Vtx *b, float w, float h, Vtx *q);           /* a line's (a == b: a point's) four corners, as a strip, that thick */
extern const GfxSink *gfx_sink;                /* NULL: the software rasteriser */
extern bool gfx_both;                          /* tests: the software rasteriser draws too */
extern uint32_t gfx_tex[0x100000];
#endif
