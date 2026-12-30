/* voodoo.h -- a 3dfx Voodoo Graphics (SST-1): 2 MB of frame buffer, two texture units with 2 MB each */
#ifndef VOODOO_H
#define VOODOO_H
#include <stdbool.h>
#include <stdint.h>

enum { V_STATUS, V_FBZCP = 0x41, V_FOGMODE, V_ALPHAMODE, V_FBZMODE, V_LFBMODE, V_CLIPX, V_CLIPY, V_NOP, V_FILL, V_SWAP, V_FOGCOLOR, V_ZACOLOR, V_CHROMAKEY, V_CHROMARANGE, V_STIPPLE = 0x50, V_COLOR0, V_COLOR1,
       V_FOGTABLE = 0x58, V_INIT4 = 0x80, V_LINE, V_PORCH, V_SIZE, V_INIT0, V_INIT1, V_INIT2, V_INIT3, V_HSYNC, V_VSYNC, V_CLUT, V_DAC, V_TEXMODE = 0xc0, V_TLOD, V_TDETAIL, V_TBASE, V_NCC = 0xc9 };

typedef struct { int64_t s, t, w; } Stw;       /* 32 bits of fraction */
typedef struct {                               /* a texture unit */
    uint32_t mode, lod, detail, base[4], ncc[24];
    Stw at, dx, dy;
    uint8_t *ram; uint32_t pal[256];
    bool dirty;                                /* what follows is to be worked out again */
    uint32_t change;                           /* counts writes to the registers */
    uint32_t wmask, hmask, lodmask, start[9]; int32_t lodmin, lodmax, lodbias;
    uint32_t look[2][256];                     /* 8-bit texels to colours, YIQ with either table */
} Tmu;
enum { V_TEXMEM = 0x200000, V_FBMEM = 0x200000 };
typedef struct Voodoo {
    int board;
    uint32_t reg[256], pci[64];
    int32_t ax, ay, bx, by, cx, cy;            /* 1/16 of a point */
    int32_t c[4], cdx[4], cdy[4], z, zdx, zdy; int64_t w, wdx, wdy;                /* r g b a, 12 bits of fraction */
    Tmu tmu[2];
    uint8_t fog[64], fogdelta[64]; uint32_t clut[33];
    uint16_t *fb; uint32_t rgb[3], aux, row; int front, back, buffers; int yorigin;
    bool blank, swap_wait; int swap_every, blanks, swaps_due; uint8_t dac[32]; uint32_t dac_out;
    uint32_t triangles, swaps, writes, fogs, texels;       /* fogs, texels: writes to the fog table, to texture memory */
} Voodoo;
Voodoo *voodoo_new(int board);
void voodoo_reset(Voodoo *v);
uint32_t voodoo_r(Voodoo *v, uint32_t at);                 /* 32-bit words of its 16 MB */
void voodoo_w(Voodoo *v, uint32_t at, uint32_t d);
uint32_t voodoo_pci_r(Voodoo *v, uint32_t reg);            /* the PCI configuration, words */
void voodoo_pci_w(Voodoo *v, uint32_t reg, uint32_t d);
void voodoo_vblank(Voodoo *v, bool begins);
void voodoo_picture(const Voodoo *v, uint32_t *to, int w, int h);              /* what is on the screen */
extern int voodoo_line;                        /* the raster's */
void vtex_look(Voodoo *v, Tmu *t);             /* fills in what depends on its registers */

typedef struct {                               /* a renderer in the place of raster.c */
    void (*triangle)(Voodoo *v);               /* everything is in v, at the first corner's centre */
    void (*fill)(Voodoo *v);
    void (*swap)(Voodoo *v);                   /* the picture drawn so far is about to be shown */
    void (*texels)(Voodoo *v, int unit, uint32_t at);      /* four bytes there have changed */
} VoodooSink;
extern void (*voodoo_undo)(Voodoo *v, int unit, uint32_t *at);              /* if set: called before four bytes of texture memory change */
void voodoo_back(Voodoo *v, const Voodoo *was);            /* its registers as they were; not what it remembers in its memories */
extern const VoodooSink *voodoo_sink; extern bool voodoo_both;                 /* NULL: raster.c; both: tests */

/* raster.c */
void vr_triangle(Voodoo *v);
void vr_fill(Voodoo *v);
void vr_point(Voodoo *v, int x, int y, uint32_t argb, uint16_t depth);        /* through the pixel pipeline */
uint16_t vr_dither(uint32_t mode, int x, int y, int r, int g, int b);
#endif
