/* m68k.h -- the 68EC020 of the System 22 boards and the 68000s of System 21: its registers, the meaning of its instructions, and what the translated program, the interpreter and
 * the board's code share. Every instruction means one thing in one place: the op_ functions below. The interpreter (m68k.c) calls them, and the C that the
 * recompiler writes (recomp/recomp68.c) calls the same ones. */
#ifndef M68K_H
#define M68K_H
#include <stdbool.h>
#include <stdint.h>

typedef struct M68k {
    uint32_t d[8], a[8];                       /* a[7]: the stack pointer in use */
    uint32_t n, z, v, c, x;                    /* the flags, 0 or 1 each */
    uint32_t s, m, ipl, t;                     /* the rest of the status register */
    uint32_t pc;                               /* at the start of a block, and where the program is during a call into the board */
    uint32_t usp, msp, isp, vbr, sfc, dfc, cacr, caar;
    int32_t left;                              /* instructions until the board's other chips have their turn (rr_budget) */
    bool old;                                  /* a 68000: an exception leaves the status and the address on the stack, nothing else */
} M68k;
typedef uint32_t (*M68kFn)(M68k *, uint32_t pc);           /* runs from pc on; -> where the program goes next */

uint32_t m68k_rd8(uint32_t a), m68k_rd16(uint32_t a), m68k_rd32(uint32_t a);
void m68k_wr8(uint32_t a, uint32_t v), m68k_wr16(uint32_t a, uint32_t v), m68k_wr32(uint32_t a, uint32_t v);
uint32_t m68k_step(M68k *, uint32_t pc);                   /* one instruction, interpreted */
uint32_t m68k_exception(M68k *, int vector, uint32_t back, uint32_t at);       /* -> its handler */
void m68k_poll(M68k *, uint32_t pc);                       /* the board's turn: interrupts are taken inside, and are over when it returns */
void m68k_set_sr(M68k *, uint32_t sr);
uint32_t m68k_sr(const M68k *);
struct Ins; void m68k_keep(struct Ins *room, uint32_t rom);       /* several processors: before one runs, its own room for decoded instructions, and its ROM's size */
enum { M68K_KEPT = 1 << 13 };                              /* the size of that room */

/* the translated program (made by the recompiler) */
typedef struct { uint32_t at; M68kFn fn; } M68kEntry;        /* lists end with fn NULL */
extern const M68kEntry *const m68k_parts[];

#define I static inline __attribute__((always_inline))
I uint32_t mask_of(int z) { return z == 1 ? 0xffu : z == 2 ? 0xffffu : 0xffffffffu; }
I uint32_t top_of(int z) { return z == 1 ? 0x80u : z == 2 ? 0x8000u : 0x80000000u; }
I uint32_t sxt(uint32_t v, int z) { return z == 1 ? (uint32_t)(int8_t)v : z == 2 ? (uint32_t)(int16_t)v : v; }
I uint32_t rdz(uint32_t a, int z) { return z == 1 ? m68k_rd8(a) : z == 2 ? m68k_rd16(a) : m68k_rd32(a); }
I void wrz(uint32_t a, int z, uint32_t v) { if (z == 1) m68k_wr8(a, v); else if (z == 2) m68k_wr16(a, v); else m68k_wr32(a, v); }
I void put(uint32_t *r, int z, uint32_t v) { *r = z == 4 ? v : (*r & ~mask_of(z)) | (v & mask_of(z)); }
I void push32(M68k *c, uint32_t v) { c->a[7] -= 4; m68k_wr32(c->a[7], v); }
I uint32_t pop32(M68k *c) { const uint32_t v = m68k_rd32(c->a[7]); c->a[7] += 4; return v; }
I void logic(M68k *c, int z, uint32_t r) { c->n = (r & top_of(z)) != 0; c->z = (r & mask_of(z)) == 0; c->v = c->c = 0; }
/* an index register, as an extension word names it: register, long, scale */
I uint32_t idx(const M68k *c, int r, int l, int sc) { const uint32_t v = r < 8 ? c->d[r] : c->a[r - 8]; return (l ? v : (uint32_t)(int16_t)v) << sc; }

I bool cond(const M68k *c, int k)
{
    switch (k) {
    case 0: return true; case 1: return false;
    case 2: return !c->c && !c->z; case 3: return c->c || c->z;
    case 4: return !c->c; case 5: return c->c;
    case 6: return !c->z; case 7: return c->z;
    case 8: return !c->v; case 9: return c->v;
    case 10: return !c->n; case 11: return c->n;
    case 12: return c->n == c->v; case 13: return c->n != c->v;
    case 14: return c->n == c->v && !c->z; default: return c->n != c->v || c->z;
    }
}

/* s: the source (or the count), d: what the destination holds; both without extension. -> the new value */
#define OP(name) I uint32_t op_##name(M68k *c, int z, uint32_t s, uint32_t d)
OP(move) { (void)d; logic(c, z, s); return s; }
OP(movea) { (void)c; (void)d; return sxt(s, z); }
OP(and) { const uint32_t r = s & d; logic(c, z, r); return r; }
OP(or) { const uint32_t r = s | d; logic(c, z, r); return r; }
OP(eor) { const uint32_t r = s ^ d; logic(c, z, r); return r; }
OP(not) { (void)s; const uint32_t r = ~d; logic(c, z, r); return r; }
OP(clr) { (void)s; (void)d; logic(c, z, 0); return 0; }
OP(tst) { (void)s; logic(c, z, d); return d; }
OP(tas) { (void)s; logic(c, z, d); return d | 0x80; }
OP(add)
{
    const uint32_t m = mask_of(z), t = top_of(z), r = (s + d) & m; s &= m; d &= m;
    c->n = (r & t) != 0; c->z = r == 0; c->c = c->x = r < s; c->v = ((s ^ r) & (d ^ r) & t) != 0; return r;
}
OP(sub)
{
    const uint32_t m = mask_of(z), t = top_of(z), r = (d - s) & m; s &= m; d &= m;
    c->n = (r & t) != 0; c->z = r == 0; c->c = c->x = s > d; c->v = ((s ^ d) & (r ^ d) & t) != 0; return r;
}
OP(cmp)
{
    const uint32_t m = mask_of(z), t = top_of(z), r = (d - s) & m; s &= m; d &= m;
    c->n = (r & t) != 0; c->z = r == 0; c->c = s > d; c->v = ((s ^ d) & (r ^ d) & t) != 0; return d;
}
OP(cmpa) { return op_cmp(c, 4, sxt(s, z), d); }
OP(adda) { (void)c; return d + sxt(s, z); }
OP(suba) { (void)c; return d - sxt(s, z); }
OP(addx)
{
    const uint32_t m = mask_of(z), t = top_of(z); s &= m; d &= m;
    const uint64_t w = (uint64_t)s + d + c->x; const uint32_t r = (uint32_t)w & m;
    c->n = (r & t) != 0; if (r) c->z = 0; c->c = c->x = w > m; c->v = ((s ^ r) & (d ^ r) & t) != 0; return r;
}
OP(subx)
{
    const uint32_t m = mask_of(z), t = top_of(z); s &= m; d &= m;
    const uint64_t w = (uint64_t)s + c->x; const uint32_t r = (uint32_t)(d - w) & m;
    c->n = (r & t) != 0; if (r) c->z = 0; c->c = c->x = w > d; c->v = ((s ^ d) & (r ^ d) & t) != 0; return r;
}
OP(neg) { (void)s; return op_sub(c, z, d, 0); }
OP(negx) { (void)s; return op_subx(c, z, d, 0); }
OP(ext) { (void)s; const uint32_t r = z == 2 ? (uint32_t)(uint16_t)(int8_t)d : (uint32_t)(int16_t)d; logic(c, z, r); return r; }
OP(extb) { (void)s; (void)z; const uint32_t r = (uint32_t)(int8_t)d; logic(c, 4, r); return r; }
OP(swap) { (void)s; (void)z; const uint32_t r = d << 16 | d >> 16; logic(c, 4, r); return r; }
OP(mulu) { (void)z; const uint32_t r = (uint32_t)(uint16_t)s * (uint16_t)d; logic(c, 4, r); return r; }
OP(muls) { (void)z; const uint32_t r = (uint32_t)((int32_t)(int16_t)s * (int16_t)d); logic(c, 4, r); return r; }
/* bits: z 4 in a register, 1 in memory */
OP(btst) { const uint32_t b = 1u << (s & (uint32_t)(8 * z - 1)); c->z = !(d & b); return d; }
OP(bchg) { const uint32_t b = 1u << (s & (uint32_t)(8 * z - 1)); c->z = !(d & b); return d ^ b; }
OP(bclr) { const uint32_t b = 1u << (s & (uint32_t)(8 * z - 1)); c->z = !(d & b); return d & ~b; }
OP(bset) { const uint32_t b = 1u << (s & (uint32_t)(8 * z - 1)); c->z = !(d & b); return d | b; }
/* shifts: the count modulo 64 */
OP(lsl)
{
    const uint32_t m = mask_of(z); const unsigned w = 8u * z; s &= 63; d &= m;
    const uint32_t r = s >= w ? 0 : (d << s) & m;
    c->c = s && s <= w ? d >> (w - s) & 1 : 0; if (s) c->x = c->c;
    c->n = (r & top_of(z)) != 0; c->z = r == 0; c->v = 0; return r;
}
OP(lsr)
{
    const uint32_t m = mask_of(z); const unsigned w = 8u * z; s &= 63; d &= m;
    const uint32_t r = s >= w ? 0 : d >> s;
    c->c = s && s <= w ? d >> (s - 1) & 1 : 0; if (s) c->x = c->c;
    c->n = (r & top_of(z)) != 0; c->z = r == 0; c->v = 0; return r;
}
OP(asl)
{
    const uint32_t m = mask_of(z), was = d & m; const unsigned w = 8u * z;
    const uint32_t r = op_lsl(c, z, s, d); s &= 63;
    if (s >= w) c->v = was != 0;
    else if (s) { const uint32_t up = m & ~(m >> (s + 1)), k = was & up; c->v = k != 0 && k != up; }        /* the sign changed on the way */
    return r;
}
OP(asr)
{
    const uint32_t m = mask_of(z); const unsigned w = 8u * z; s &= 63; const int32_t v = (int32_t)sxt(d, z);
    const uint32_t r = (uint32_t)(v >> (s >= 32 ? 31 : s)) & m;
    c->c = s ? (uint32_t)(v >> (s - 1 >= 31 ? 31 : s - 1)) & 1 : 0; (void)w; if (s) c->x = c->c;
    c->n = (r & top_of(z)) != 0; c->z = r == 0; c->v = 0; return r;
}
OP(rol)
{
    const uint32_t m = mask_of(z); const unsigned w = 8u * z, k = s & (w - 1); d &= m;
    const uint32_t r = k ? (d << k | d >> (w - k)) & m : d;
    c->c = s & 63 ? r & 1 : 0; c->n = (r & top_of(z)) != 0; c->z = r == 0; c->v = 0; return r;
}
OP(ror)
{
    const uint32_t m = mask_of(z); const unsigned w = 8u * z, k = s & (w - 1); d &= m;
    const uint32_t r = k ? (d >> k | d << (w - k)) & m : d;
    c->c = s & 63 ? (r & top_of(z)) != 0 : 0; c->n = (r & top_of(z)) != 0; c->z = r == 0; c->v = 0; return r;
}
OP(roxl)
{
    const uint32_t m = mask_of(z); const unsigned w = 8u * z + 1, k = (s & 63) % w; uint64_t v = (uint64_t)c->x << (w - 1) | (d & m);
    if (k) v = (v << k | v >> (w - k)) & ((1ull << w) - 1);
    c->x = c->c = (uint32_t)(v >> (w - 1)) & 1; const uint32_t r = (uint32_t)v & m;
    c->n = (r & top_of(z)) != 0; c->z = r == 0; c->v = 0; return r;
}
OP(roxr)
{
    const uint32_t m = mask_of(z); const unsigned w = 8u * z + 1, k = (s & 63) % w; uint64_t v = (uint64_t)c->x << (w - 1) | (d & m);
    if (k) v = (v >> k | v << (w - k)) & ((1ull << w) - 1);
    c->x = c->c = (uint32_t)(v >> (w - 1)) & 1; const uint32_t r = (uint32_t)v & m;
    c->n = (r & top_of(z)) != 0; c->z = r == 0; c->v = 0; return r;
}
OP(abcd)
{
    (void)z; uint32_t lo = (d & 15) + (s & 15) + c->x, r = (d & 0xf0) + (s & 0xf0); if (lo > 9) lo += 6; r += lo;
    c->c = c->x = r > 0x9f; if (r > 0x9f) r += 0x60; r &= 0xff; if (r) c->z = 0; c->n = r >> 7; return r;
}
OP(sbcd)
{
    (void)z; const int bin = (int)(d & 0xff) - (int)(s & 0xff) - (int)c->x; int lo = (int)(d & 15) - (int)(s & 15) - (int)c->x, r = bin;
    if (lo < 0) r -= 6;
    if (bin < 0) r -= 0x60;
    c->c = c->x = r < 0; r &= 0xff; if (r) c->z = 0; c->n = (uint32_t)r >> 7; return (uint32_t)r;
}
OP(nbcd) { (void)s; return op_sbcd(c, z, d, 0); }
#undef OP

/* divw: 32 by 16 bits; false: by zero */
I bool divu_w(M68k *c, uint32_t s, uint32_t *d)
{
    s &= 0xffff; if (!s) return false;
    const uint32_t q = *d / s, r = *d % s; c->c = 0;
    if (q > 0xffff) { c->v = 1; c->n = 1; c->z = 0; return true; }
    c->v = 0; c->n = q >> 15; c->z = q == 0; *d = r << 16 | q; return true;
}
I bool divs_w(M68k *c, uint32_t s, uint32_t *d)
{
    const int32_t v = (int16_t)s; if (!v) return false;
    const int64_t q = (int64_t)(int32_t)*d / v, r = (int64_t)(int32_t)*d % v; c->c = 0;
    if (q != (int16_t)q) { c->v = 1; c->n = 1; c->z = 0; return true; }
    c->v = 0; c->n = q < 0; c->z = q == 0; *d = (uint32_t)r << 16 | (uint16_t)q; return true;
}
/* bit fields: w bits (1..32) from bit off on, counted from the top; in a register it goes round, in memory off is signed */
I uint32_t bf_mask(uint32_t w) { return w >= 32 ? 0xffffffffu : (1u << w) - 1; }
I uint32_t rol32(uint32_t v, uint32_t k) { k &= 31; return k ? v << k | v >> (32 - k) : v; }
I uint32_t bf_reg_get(uint32_t v, uint32_t off, uint32_t w) { return rol32(v, off) >> (32 - w); }
I uint32_t bf_reg_put(uint32_t v, uint32_t off, uint32_t w, uint32_t f) { const uint32_t m = bf_mask(w) << (32 - w); return rol32((rol32(v, off) & ~m) | (f << (32 - w) & m), 32 - (off & 31)); }
uint32_t bf_mem_get(uint32_t ea, int32_t off, uint32_t w);
void bf_mem_put(uint32_t ea, int32_t off, uint32_t w, uint32_t f);
I void bf_flags(M68k *c, uint32_t f, uint32_t w) { c->n = f >> (w - 1) & 1; c->z = f == 0; c->v = c->c = 0; }
#undef I
#endif
