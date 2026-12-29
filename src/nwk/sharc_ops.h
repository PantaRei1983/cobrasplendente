/* sharc_ops.h -- what each SHARC instruction does, once: the interpreter (sharc.c) calls these with the word it fetched, recompiled code with a constant, which
 * the compiler folds. After MAME's compute.hxx and sharcops.hxx (BSD-3-Clause, copyright Ville Linde); see THIRD_PARTY.md. */
#ifndef SHARC_OPS_H
#define SHARC_OPS_H
#include "sharc.h"
#include <math.h>
#include <stdlib.h>
#ifndef LIKELY
#define LIKELY(x)   __builtin_expect(!!(x), 1)
#define UNLIKELY(x) __builtin_expect(!!(x), 0)
#endif
#define SI static inline __attribute__((always_inline))
#define BITS(op, at, n) ((uint32_t)((op) >> (at)) & ((1u << (n)) - 1))

/* ---- memory */
uint32_t sharc_slow_r(Sharc *s, uint32_t a);
void sharc_slow_w(Sharc *s, uint32_t a, uint32_t v);
void sharc_bad(Sharc *s, const char *what, uint64_t op);
SI uint32_t DMR(Sharc *s, uint32_t a) { return LIKELY(a - 0x20000 < 0x20000) ? s->block[(a & 0x18000) != 0][a & 0x7fff] : sharc_slow_r(s, a); }
SI void DMW(Sharc *s, uint32_t a, uint32_t v) { if (LIKELY(a - 0x20000 < 0x20000)) s->block[(a & 0x18000) != 0][a & 0x7fff] = v; else sharc_slow_w(s, a, v); }
SI uint32_t pm_at(uint32_t a, uint32_t *mid, int *odd) { const uint32_t slot = (a & 0x7fff) >> 12, at = (a & 0xfff) + (slot >> 1) * 0x3000; *odd = slot & 1; *mid = (at + 0x1000) & 0x7fff; return (at + (slot & 1) * 0x2000) & 0x7fff; }
SI uint32_t PMR(Sharc *s, uint32_t a) { uint32_t mid; int odd; return s->block[(a & 0x18000) != 0][pm_at(a, &mid, &odd)]; }
SI uint64_t PMR48(Sharc *s, uint32_t a) { uint32_t mid; int odd; const uint32_t *b = s->block[(a & 0x18000) != 0], hi = pm_at(a, &mid, &odd); return (uint64_t)b[hi] << 16 | (odd ? b[mid] & 0xffff : b[mid] >> 16); }
SI void PMW48(Sharc *s, uint32_t a, uint64_t v)
{
    uint32_t mid; int odd; uint32_t *b = s->block[(a & 0x18000) != 0]; const uint32_t hi = pm_at(a, &mid, &odd);
    b[hi] = (uint32_t)(v >> 16);
    b[mid] = odd ? (b[mid] & 0xffff0000u) | (uint32_t)(v & 0xffff) : (b[mid] & 0xffff) | (uint32_t)(v & 0xffff) << 16;
}
/* a data word written to program memory: the instruction's upper 32 bits; the others become 0 */
SI void PMW(Sharc *s, uint32_t a, uint32_t v) { PMW48(s, a, (uint64_t)v << 16); }

/* an address register after an access: +step, and round in its circular buffer (length 0: none) */
SI void step(SRegs *g, int i, uint32_t by)
{
    uint32_t v = g->i[i] + by;
    if (UNLIKELY(g->l[i])) { if (v >= g->b[i] + g->l[i]) v -= g->l[i]; else if (v < g->b[i]) v += g->l[i]; }
    g->i[i] = v;
}

/* ---- arithmetic. Floating point: denormals are 0 (the host is set so), a result that is no number is all ones */
SI float sf(uint32_t v) { float f; memcpy(&f, &v, 4); return f; }
SI uint32_t fs(float f) { uint32_t v; memcpy(&v, &f, 4); return v; }
enum { ALU = A_Z | A_N | A_V | A_C | A_S | A_I, MUL = A_MN | A_MV | A_MU | A_MI, SHF = A_SZ | A_SV | A_SS };
SI uint32_t f_flags(SRegs *g, uint32_t *v)     /* of an ALU result */
{
    uint32_t r = *v, f = A_F;
    if (UNLIKELY((r & 0x7f800000) == 0x7f800000)) {
        if (r & 0x7fffff) { *v = 0xffffffffu; g->stky |= K_AIS; return f | A_I; }
        f |= A_V; g->stky |= K_AVS; if (g->mode1 & M1_TRUNC) *v = (r & 0x80000000u) | 0x7f7fffff;
    }
    if (!(r << 1)) f |= A_Z;
    if (r >> 31) f |= A_N;
    return f;
}
SI uint32_t m_flags(SRegs *g, uint32_t *v)     /* of a product */
{
    uint32_t r = *v, f = 0;
    if (UNLIKELY((r & 0x7f800000) == 0x7f800000)) { if (r & 0x7fffff) { *v = 0xffffffffu; g->stky |= K_MIS; return A_MI; } f |= A_MV; g->stky |= K_MVS; }
    if (r >> 31) f |= A_MN;
    return f;
}
SI void f_done(SRegs *g, int rn, float x) { uint32_t v = fs(x); const uint32_t f = f_flags(g, &v); g->astat = (g->astat & ~ALU) | f; g->r[rn] = v; }
SI bool is_nan(uint32_t v) { return (v & 0x7fffffff) > 0x7f800000; }
SI bool is_zero(uint32_t v) { return !(v & 0x7f800000); }          /* denormals too */
SI void i_done(SRegs *g, int rn, uint32_t r, uint32_t f, bool sat)          /* f: carry, overflow */
{
    if (f & A_V) { g->stky |= K_AOS; if (sat && g->mode1 & M1_ALUSAT) r = (uint32_t)((int32_t)r >> 31) ^ 0x80000000u; }
    g->astat = (g->astat & ~(ALU | A_F)) | f | (r ? 0 : A_Z) | (r >> 31 ? A_N : 0); g->r[rn] = r;
}
SI uint32_t v_add(uint32_t a, uint32_t b, uint32_t r) { return (~(a ^ b) & (a ^ r)) >> 31 ? A_V : 0; }
SI uint32_t v_sub(uint32_t a, uint32_t b, uint32_t r) { return ((a ^ b) & (a ^ r)) >> 31 ? A_V : 0; }
SI void i_adc(SRegs *g, int rn, uint32_t a, uint32_t b, uint32_t c) { const uint64_t t = (uint64_t)a + b + c; i_done(g, rn, (uint32_t)t, v_add(a, b, (uint32_t)t) | (t >> 32 ? A_C : 0), true); }
SI void i_sbc(SRegs *g, int rn, uint32_t a, uint32_t b, uint32_t c) { const uint64_t t = (uint64_t)a + (uint32_t)~b + c; i_done(g, rn, (uint32_t)t, v_sub(a, b, (uint32_t)t) | (t >> 32 ? A_C : 0), true); }
SI void comp(SRegs *g, bool eq, bool lt, uint32_t f) { const uint32_t acc = (g->astat >> 1 & 0x7f000000) | (eq || lt ? 0 : 0x80000000u); g->astat = (g->astat & 0x00ffffffu & ~(ALU | A_F)) | (eq ? A_Z : lt ? A_N : 0) | f | acc; }
SI uint32_t scale2(uint32_t v, int32_t by, uint32_t *f)
{
    const int64_t e = (int64_t)(v >> 23 & 0xff) - 127 + by;
    if (is_zero(v)) return v & 0x80000000u;
    if (e > 127) { *f |= A_V; return (v & 0x80000000u) | 0x7f800000; }
    if (e < -126) return v & 0x80000000u;
    return (v & 0x807fffffu) | (uint32_t)(e + 127) << 23;
}
SI int32_t to_int(const SRegs *g, uint32_t v) { const float f = g->mode1 & M1_TRUNC ? floorf(sf(v)) : nearbyintf(sf(v)); return f >= 2147483648.0f ? 0x7fffffff : f >= -2147483648.0f ? (int32_t)f : (int32_t)0x80000000u; }
extern const uint8_t sharc_recips[128], sharc_rsqrts[128];           /* seeds: 7 and 8 bits of the mantissa, the last at bit 15 */
SI uint32_t sharc_recip(SRegs *g, uint32_t v)
{
    uint32_t f = A_F | (v >> 31 ? A_N : 0), r;
    if (is_nan(v)) { r = 0xffffffffu; f |= A_I; g->stky |= K_AIS; }
    else if (is_zero(v)) { r = (v & 0x80000000u) | 0x7f800000; f |= A_V; }
    else {
        const int e = -((int)(v >> 23 & 0xff) - 127) - 1;
        r = (v & 0x80000000u) | (e > 125 || e < -126 ? 0 : (uint32_t)(e + 127) << 23 | (uint32_t)sharc_recips[v >> 16 & 127] << 15);
        if (!(r << 1)) f |= A_Z;
    }
    g->astat = (g->astat & ~ALU) | f;
    return r;
}
SI uint32_t sharc_rsqrt(SRegs *g, uint32_t v)
{
    uint32_t f = A_F | (v == 0x80000000u ? A_N : 0) | (v << 1 ? 0 : A_V), r;
    if (v > 0x80000000u || is_nan(v)) { r = 0xffffffffu; f |= A_I; g->stky |= K_AIS; }
    else { r = (v & 0x80000000u) | ((uint32_t)(-(((int)(v >> 23 & 0xff) - 127) >> 1) - 1 + 127) & 0xff) << 23 | (uint32_t)sharc_rsqrts[(v & 0xffffff) >> 17] << 15; if (!(r << 1)) f |= A_Z; }
    g->astat = (g->astat & ~ALU) | f;
    return r;
}

SI void m_int(SRegs *g, int64_t r) { const uint32_t h = (uint32_t)(r >> 32), l = (uint32_t)r; g->astat = (g->astat & ~MUL) | (l >> 31 ? A_MN : 0) | (h && h != 0xffffffffu ? A_MV : 0) | (!h && l ? A_MU : 0); }

SI void shift_done(SRegs *g, uint32_t r, bool sv) { g->astat = (g->astat & ~SHF) | (r ? 0 : A_SZ) | (sv ? A_SV : 0); }
SI uint32_t field(uint32_t v, int bit, int len, bool sign) { if (!len || bit >= 32) return 0; v >>= bit; if (len >= 32 || (sign && bit + len > 32)) return v; v &= (1u << len) - 1; return sign ? (uint32_t)((int32_t)(v << (32 - len)) >> (32 - len)) : v; }
SI uint32_t lsh(uint32_t v, int n) { return n <= -32 || n >= 32 ? 0 : n < 0 ? v >> -n : v << n; }
/* Every operation of the three units has a function of its own, which recompiled code calls by name: X(number, what it does). The shifter: y is a register's
 * value or the constant */
#define SHIFTS(X) \
    X(00, r = lsh(x, n); shift_done(g, r, n > 0)) \
    X(01, r = n < 0 ? (uint32_t)((int32_t)x >> (n > -32 ? -n : 31)) : lsh(x, n); shift_done(g, r, n > 0)) \
    X(02, r = n & 31 ? x << (n & 31) | x >> (32 - (n & 31)) : x; shift_done(g, r, false)) \
    X(08, r = lsh(x, n); shift_done(g, r, n > 0); r |= g->r[rn]) \
    X(09, r = n < 0 ? (uint32_t)((int32_t)x >> (n > -32 ? -n : 31)) : lsh(x, n); shift_done(g, r, n > 0); r |= g->r[rn]) \
    X(10, r = field(x, bit, len, false); shift_done(g, r, bit + len > 32)) \
    X(11, r = !len || bit >= 32 ? 0 : field(x, 0, len, false) << bit; shift_done(g, r, bit + len > 32)) \
    X(12, r = field(x, bit, len, true); shift_done(g, r, bit + len > 32)) \
    X(13, r = !len || bit >= 32 ? 0 : field(x, 0, len, true) << bit; shift_done(g, r, bit + len > 32)) \
    X(19, r = g->r[rn] | (!len || bit >= 32 ? 0 : field(x, 0, len, false) << bit); shift_done(g, r, bit + len > 32)) \
    X(1b, r = g->r[rn] | (!len || bit >= 32 ? 0 : field(x, 0, len, true) << bit); shift_done(g, r, bit + len > 32)) \
    X(30, r = y < 32 ? x | 1u << y : x; shift_done(g, r, y > 31)) \
    X(31, r = y < 32 ? x & ~(1u << y) : x; shift_done(g, r, y > 31)) \
    X(32, r = y < 32 ? x ^ 1u << y : x; shift_done(g, r, y > 31)) \
    X(33, shift_done(g, y < 32 ? x & 1u << y : 0, y > 31); return)
#define X(id, ...) SI void shf_##id(SRegs *g, uint32_t y, int rn, int rx) { const uint32_t x = g->r[rx]; const int n = (int8_t)y, bit = y & 63, len = y >> 6 & 63; uint32_t r = 0; (void)n; (void)bit; (void)len; __VA_ARGS__; g->r[rn] = r; }
SHIFTS(X)
#undef X
SI void SHIFTER(SRegs *g, Sharc *s, int op, uint32_t y, int rn, int rx, uint64_t whole)
{
    switch (op) {
#define X(id, ...) case 0x##id: shf_##id(g, y, rn, rx); return;
    SHIFTS(X)
#undef X
    }
    sharc_bad(s, "shift", whole);
}

/* a product and something of the ALU: the operands' places are fixed */
#define MULTIS(X) \
    X(18, f_done(g, rn, sf(a) + sf(b))) \
    X(19, f_done(g, rn, sf(a) - sf(b))) \
    X(1a, uint32_t f = A_F, r = scale2(fs((float)(int32_t)a), (int32_t)b, &f); g->astat = (g->astat & ~ALU) | f | (r << 1 ? 0 : A_Z) | (r >> 31 ? A_N : 0); g->r[rn] = r) \
    X(1b, uint32_t f = A_F; const uint32_t r = (uint32_t)to_int(g, scale2(a, (int32_t)b, &f)); g->astat = (g->astat & ~ALU) | A_F | (r ? 0 : A_Z) | (r >> 31 ? A_N : 0) | (is_nan(a) ? A_I : 0); g->r[rn] = r) \
    X(1c, f_done(g, rn, (sf(a) + sf(b)) * 0.5f)) \
    X(1d, uint32_t r = a & 0x7fffffff; if (is_zero(r)) r = 0; const uint32_t f = f_flags(g, &r) | (a >> 31 ? A_S : 0); g->astat = (g->astat & ~ALU) | f; g->r[rn] = r) \
    X(1e, f_done(g, rn, is_nan(a) || is_nan(b) ? NAN : sf(a) > sf(b) ? sf(a) : sf(b))) \
    X(1f, f_done(g, rn, is_nan(a) || is_nan(b) ? NAN : sf(a) < sf(b) ? sf(a) : sf(b)))
#define PRODUCT const int rn = op >> 8 & 15, rm = op >> 12 & 15; const uint32_t a = g->r[(op >> 2 & 3) + 8], b __attribute__((unused)) = g->r[(op & 3) + 12]; uint32_t p = fs(sf(g->r[op >> 6 & 3]) * sf(g->r[(op >> 4 & 3) + 4])); const uint32_t mf = m_flags(g, &p); g->astat = (g->astat & ~MUL) | mf;
#define X(id, ...) SI void mul_##id(SRegs *g, uint32_t op) { PRODUCT __VA_ARGS__; g->r[rm] = p; }
MULTIS(X)
#undef X
SI void mul_addsub(SRegs *g, uint32_t op) { PRODUCT uint32_t u = fs(sf(a) + sf(b)), v = fs(sf(a) - sf(b)); const uint32_t f = f_flags(g, &u) | f_flags(g, &v); g->astat = (g->astat & ~ALU) | f; g->r[rm] = p; g->r[rn] = u; g->r[op >> 16 & 15] = v; }
SI void mul_mr(SRegs *g, uint32_t op)          /* MR and a register */
{
    const int fn = op >> 12 & 0xff, rn = op >> 8 & 15; int64_t *const mr = fn & 4 ? &g->mrb : &g->mrf;
    if (!(op >> 16 & 1)) g->r[rn] = (uint32_t)(fn & 3 ? *mr >> 32 : *mr);
    else if (fn & 3) *mr = (int64_t)((uint64_t)(uint32_t)*mr | (uint64_t)g->r[rn] << 32); else *mr = (int64_t)(((uint64_t)*mr & ~0xffffffffull) | g->r[rn]);
    g->astat &= ~MUL;
}
SI void mul_int(SRegs *g, uint32_t op)         /* whole numbers */
{
    const int rn = op >> 8 & 15, rm = op >> 12 & 15; const uint32_t a = g->r[(op >> 2 & 3) + 8], b = g->r[(op & 3) + 12], p = (uint32_t)(((int64_t)(int32_t)g->r[op >> 6 & 3] * (int32_t)g->r[(op >> 4 & 3) + 4]) >> 31);
    g->astat = (g->astat & ~MUL) | (p >> 31 ? A_MN : 0);
    if (op >> 16 & 1) i_sbc(g, rn, a, b, 1); else i_adc(g, rn, a, b, 0);
    g->r[rm] = p;
}
/* the ALU */
#define ALUS(X) \
    X(01, i_adc(g, rn, x, y, 0)) \
    X(02, i_sbc(g, rn, x, y, 1)) \
    X(05, i_adc(g, rn, x, y, g->astat >> 3 & 1)) \
    X(06, i_sbc(g, rn, x, y, g->astat >> 3 & 1)) \
    X(09, const uint32_t r = (uint32_t)(((int64_t)(int32_t)x + (int32_t)y) >> 1); i_done(g, rn, r, 0, false)) \
    X(0a, comp(g, x == y, (int32_t)x < (int32_t)y, 0)) \
    X(21, i_done(g, rn, x, 0, false)) \
    X(22, i_sbc(g, rn, 0, x, 1)) \
    X(25, i_adc(g, rn, x, 0, g->astat >> 3 & 1)) \
    X(26, i_adc(g, rn, x, 0xffffffffu, g->astat >> 3 & 1)) \
    X(29, i_adc(g, rn, x, 1, 0)) \
    X(2a, i_sbc(g, rn, x, 1, 1)) \
    X(30, uint32_t r = (int32_t)x < 0 ? 0u - x : x; const bool v = r >> 31; if (v) { g->stky |= K_AOS; if (g->mode1 & M1_ALUSAT) r = 0x7fffffff; } g->astat = (g->astat & ~(ALU | A_F)) | (v ? A_V : 0) | (r ? 0 : A_Z) | (r >> 31 ? A_N : 0) | (x >> 31 ? A_S : 0); g->r[rn] = r) \
    X(40, i_done(g, rn, x & y, 0, false)) \
    X(41, i_done(g, rn, x | y, 0, false)) \
    X(42, i_done(g, rn, x ^ y, 0, false)) \
    X(43, i_done(g, rn, ~x, 0, false)) \
    X(61, i_done(g, rn, (int32_t)x < (int32_t)y ? x : y, 0, false)) \
    X(62, i_done(g, rn, (int32_t)x > (int32_t)y ? x : y, 0, false)) \
    X(63, const int32_t m = abs((int32_t)y), v = (int32_t)x; i_done(g, rn, (uint32_t)(v < -m ? -m : v > m ? m : v), 0, false)) \
    X(81, f_done(g, rn, sf(x) + sf(y))) \
    X(82, f_done(g, rn, sf(x) - sf(y))) \
    X(89, f_done(g, rn, (sf(x) + sf(y)) * 0.5f)) \
    X(8a, const bool bad = is_nan(x) || is_nan(y); if (bad) g->stky |= K_AIS; comp(g, sf(x) == sf(y), sf(x) < sf(y), A_F | (bad ? A_I : 0))) \
    X(91, f_done(g, rn, fabsf(sf(x) + sf(y)))) \
    X(92, f_done(g, rn, fabsf(sf(x) - sf(y)))) \
    X(a1, f_done(g, rn, is_zero(x) ? sf(x & 0x80000000u) : sf(x))) \
    X(a2, f_done(g, rn, is_zero(x) ? sf(~x & 0x80000000u) : sf(x ^ 0x80000000u))) \
    X(a5, f_done(g, rn, sf(x))) \
    X(ad, const uint32_t r = (x & 0x7f800000) == 0x7f800000 || is_zero(x) ? x : (x & 0x807fffffu) | 0x3f800000; f_done(g, rn, sf(r))) \
    X(b0, uint32_t r = is_zero(x) ? 0 : x & 0x7fffffff; const uint32_t f = f_flags(g, &r) | (x >> 31 ? A_S : 0); g->astat = (g->astat & ~ALU) | f; g->r[rn] = r) \
    X(bd, uint32_t f = A_F, r = is_nan(x) ? 0xffffffffu : scale2(x, (int32_t)y, &f); if (is_nan(x)) { f |= A_I; g->stky |= K_AIS; } g->astat = (g->astat & ~ALU) | f | (r << 1 ? 0 : A_Z) | (r >> 31 && !is_nan(x) ? A_N : 0); g->r[rn] = r) \
    X(c1, uint32_t f = A_F, r; if (is_nan(x)) { r = 0xffffffffu; f |= A_I; g->stky |= K_AIS; } else if ((x & 0x7fffffff) == 0x7f800000) { r = 0x7f800000; f |= A_V; } else if (is_zero(x)) { r = 0xff800000u; f |= A_V; } else { r = (x >> 23 & 0xff) - 127; f |= (r ? 0 : A_Z) | (r >> 31 ? A_N : 0); } g->astat = (g->astat & ~ALU) | f; g->r[rn] = r) \
    X(c4, g->r[rn] = sharc_recip(g, x)) \
    X(c5, g->r[rn] = sharc_rsqrt(g, x)) \
    X(c9, uint32_t f = 0; const uint32_t v = 0xc9 & 0x10 ? scale2(x, (int32_t)y, &f) : x; const uint32_t r = (uint32_t)(0xc9 & 4 ? (sf(v) >= 2147483648.0f ? 0x7fffffff : sf(v) >= -2147483648.0f ? (int32_t)sf(v) : (int32_t)0x80000000u) : to_int(g, v)); g->astat = (g->astat & ~ALU) | A_F | (r ? 0 : A_Z) | (r >> 31 ? A_N : 0) | (is_nan(x) ? A_I : 0); g->r[rn] = r) \
    X(d9, uint32_t f = 0; const uint32_t v = 0xd9 & 0x10 ? scale2(x, (int32_t)y, &f) : x; const uint32_t r = (uint32_t)(0xd9 & 4 ? (sf(v) >= 2147483648.0f ? 0x7fffffff : sf(v) >= -2147483648.0f ? (int32_t)sf(v) : (int32_t)0x80000000u) : to_int(g, v)); g->astat = (g->astat & ~ALU) | A_F | (r ? 0 : A_Z) | (r >> 31 ? A_N : 0) | (is_nan(x) ? A_I : 0); g->r[rn] = r) \
    X(cd, uint32_t f = 0; const uint32_t v = 0xcd & 0x10 ? scale2(x, (int32_t)y, &f) : x; const uint32_t r = (uint32_t)(0xcd & 4 ? (sf(v) >= 2147483648.0f ? 0x7fffffff : sf(v) >= -2147483648.0f ? (int32_t)sf(v) : (int32_t)0x80000000u) : to_int(g, v)); g->astat = (g->astat & ~ALU) | A_F | (r ? 0 : A_Z) | (r >> 31 ? A_N : 0) | (is_nan(x) ? A_I : 0); g->r[rn] = r) \
    X(dd, uint32_t f = 0; const uint32_t v = 0xdd & 0x10 ? scale2(x, (int32_t)y, &f) : x; const uint32_t r = (uint32_t)(0xdd & 4 ? (sf(v) >= 2147483648.0f ? 0x7fffffff : sf(v) >= -2147483648.0f ? (int32_t)sf(v) : (int32_t)0x80000000u) : to_int(g, v)); g->astat = (g->astat & ~ALU) | A_F | (r ? 0 : A_Z) | (r >> 31 ? A_N : 0) | (is_nan(x) ? A_I : 0); g->r[rn] = r) \
    X(ca, uint32_t f = A_F, r = fs((float)(int32_t)x); if (0xca & 0x10) r = scale2(r, (int32_t)y, &f); g->astat = (g->astat & ~ALU) | f | (r << 1 ? 0 : A_Z) | (r >> 31 ? A_N : 0); g->r[rn] = r) \
    X(da, uint32_t f = A_F, r = fs((float)(int32_t)x); if (0xda & 0x10) r = scale2(r, (int32_t)y, &f); g->astat = (g->astat & ~ALU) | f | (r << 1 ? 0 : A_Z) | (r >> 31 ? A_N : 0); g->r[rn] = r) \
    X(e0, const bool bad = is_nan(x) || is_nan(y); if (bad) g->stky |= K_AIS; const uint32_t r = bad ? 0xffffffffu : (y & 0x80000000u) | (is_zero(x) ? 0 : x & 0x7fffffff); g->astat = (g->astat & ~ALU) | A_F | (bad ? A_I : (r >> 31 ? A_N : 0) | (r << 1 ? 0 : A_Z)); g->r[rn] = r) \
    X(e1, f_done(g, rn, is_nan(x) || is_nan(y) ? NAN : sf(x) < sf(y) ? sf(x) : sf(y))) \
    X(e2, f_done(g, rn, is_nan(x) || is_nan(y) ? NAN : sf(x) > sf(y) ? sf(x) : sf(y))) \
    X(e3, const float m = fabsf(sf(y)); f_done(g, rn, is_nan(x) || is_nan(y) ? NAN : sf(x) > m ? m : sf(x) < -m ? -m : sf(x)))
#define X(id, ...) SI void alu_##id(SRegs *g, int rn, int rx, int ry) { const uint32_t x = g->r[rx], y = g->r[ry]; (void)x; (void)y; __VA_ARGS__; }
ALUS(X)
#undef X
SI void alu_addsub_f(SRegs *g, int rn, int rs, int rx, int ry) { const uint32_t x = g->r[rx], y = g->r[ry]; uint32_t u = fs(sf(x) + sf(y)), v = fs(sf(x) - sf(y)); const uint32_t f = f_flags(g, &u) | f_flags(g, &v); g->astat = (g->astat & ~ALU) | f; g->r[rn] = u; g->r[rs] = v; }
SI void alu_addsub_i(SRegs *g, int rn, int rs, int rx, int ry)
{
    const uint32_t x = g->r[rx], y = g->r[ry], u = x + y, v = x - y, f = v_add(x, y, u) | v_sub(x, y, v) | (u < x || v <= x ? A_C : 0);
    if (f & A_V) g->stky |= K_AOS;
    g->astat = (g->astat & ~(ALU | A_F)) | f | (!u || !v ? A_Z : 0) | ((u | v) >> 31 ? A_N : 0); g->r[rn] = u; g->r[rs] = v;
}
/* the multiplier */
#define MULS(X) \
    X(14, g->mrf = 0; g->astat &= ~MUL) \
    X(16, g->mrb = 0; g->astat &= ~MUL) \
    X(30, uint32_t p = fs(sf(x) * sf(y)); const uint32_t f = m_flags(g, &p); g->astat = (g->astat & ~MUL) | f; g->r[rn] = p) \
    X(40, const int64_t r = (int64_t)((uint64_t)x * y); m_int(g, r); g->r[rn] = (uint32_t)r) \
    X(70, const int64_t r = (int64_t)(int32_t)x * (int32_t)y; m_int(g, r); g->r[rn] = (uint32_t)r) \
    X(74, const int64_t r = (int64_t)(int32_t)x * (int32_t)y; m_int(g, r); if (0x74 & 2) g->mrb = r; else g->mrf = r) \
    X(76, const int64_t r = (int64_t)(int32_t)x * (int32_t)y; m_int(g, r); if (0x76 & 2) g->mrb = r; else g->mrf = r) \
    X(b0, const int64_t r = (0xb0 & 2 ? g->mrb : g->mrf) + (int64_t)(int32_t)x * (int32_t)y; m_int(g, r); g->r[rn] = (uint32_t)r) \
    X(b2, const int64_t r = (0xb2 & 2 ? g->mrb : g->mrf) + (int64_t)(int32_t)x * (int32_t)y; m_int(g, r); g->r[rn] = (uint32_t)r) \
    X(b4, int64_t *const m = 0xb4 & 2 ? &g->mrb : &g->mrf; *m += (int64_t)(int32_t)x * (int32_t)y; m_int(g, *m)) \
    X(b6, int64_t *const m = 0xb6 & 2 ? &g->mrb : &g->mrf; *m += (int64_t)(int32_t)x * (int32_t)y; m_int(g, *m))
#define X(id, ...) SI void mpy_##id(SRegs *g, int rn, int rx, int ry) { const uint32_t x = g->r[rx], y = g->r[ry]; (void)x; (void)y; (void)rn; __VA_ARGS__; }
MULS(X)
#undef X

SI void COMPUTE(Sharc *s, SRegs *g, uint32_t op)
{
    const int fn = op >> 12 & 0xff, rn = op >> 8 & 15, rx = op >> 4 & 15, ry = op & 15;
    if (op & 0x400000) {                       /* several at once */
        const int k = op >> 16 & 0x3f;
        if (k <= 1) { mul_mr(g, op); return; }
        if (k == 4 || k == 5) { mul_int(g, op); return; }
        if (k >= 0x30) { mul_addsub(g, op); return; }
        switch (k) {
#define X(id, ...) case 0x##id: mul_##id(g, op); return;
        MULTIS(X)
#undef X
        }
        sharc_bad(s, "multifunction", op);
        return;
    }
    switch (op >> 20 & 3) {
    case 0:
        if (fn >= 0xf0) { alu_addsub_f(g, rn, fn & 15, rx, ry); return; }
        if (fn >= 0x70 && fn < 0x80) { alu_addsub_i(g, rn, fn & 15, rx, ry); return; }
        switch (fn) {
#define X(id, ...) case 0x##id: alu_##id(g, rn, rx, ry); return;
        ALUS(X)
#undef X
        }
        break;
    case 1:
        switch (fn) {
#define X(id, ...) case 0x##id: mpy_##id(g, rn, rx, ry); return;
        MULS(X)
#undef X
        }
        break;
    case 2: SHIFTER(g, s, fn >> 2, g->r[ry], rn, rx, op); return;
    }
    sharc_bad(s, "compute", op);
}

/* ---- stacks -------------------------------------------------------------------------------------------------------------------------------------- */
SI void push_pc(Sharc *s, SRegs *g, uint32_t a) { if (s->npc >= 30) sharc_bad(s, "PC stack", 0); s->pcstack[s->npc++] = a; g->stky &= ~K_PCEM; }
SI uint32_t pop_pc(Sharc *s, SRegs *g) { if (!s->npc) sharc_bad(s, "PC stack", 1); const uint32_t a = s->pcstack[--s->npc]; if (!s->npc) g->stky |= K_PCEM; return a; }
SI uint32_t top_pc(const Sharc *s) { return s->npc ? s->pcstack[s->npc - 1] : 0xffffff; }
SI void push_loop(Sharc *s, SRegs *g, uint32_t addr, int code, int type)
{
    if (s->nloop >= 6) sharc_bad(s, "loop stack", 0);
    if (s->nloop) s->loop[s->nloop - 1].count = g->curlcntr;
    g->curlcntr = g->lcntr;
    s->loop[s->nloop].addr = addr; s->loop[s->nloop].code = (uint8_t)code; s->loop[s->nloop].type = (uint8_t)type;
    s->nloop++;
    g->lcntr = s->nloop < 6 ? s->loop[s->nloop].count : 0xffffffffu;
    g->stky &= ~K_LSEM;
}
SI void pop_loop(Sharc *s, SRegs *g)
{
    if (!s->nloop) sharc_bad(s, "loop stack", 1);
    s->nloop--;
    g->lcntr = s->loop[s->nloop].count = g->curlcntr;
    if (s->nloop) g->curlcntr = s->loop[s->nloop - 1].count; else { g->curlcntr = 0xffffffffu; g->stky |= K_LSEM; }
}
SI void push_status(Sharc *s, SRegs *g) { if (s->nstatus >= 5) sharc_bad(s, "status stack", 0); s->status[s->nstatus].mode1 = g->mode1; s->status[s->nstatus++].astat = g->astat; g->stky &= ~K_SSEM; }

/* ---- registers of the chip itself ----------------------------------------------------------------------------------------------------------------- */
SI void swap(uint32_t *a, uint32_t *b, int from, int n) { for (int i = from; i < from + n; i++) { const uint32_t t = a[i]; a[i] = b[i]; b[i] = t; } }
SI void mode1_now(Sharc *s, SRegs *g)      /* the other set of registers, as MODE1 now says */
{
    const uint32_t d = s->mode1_new ^ s->mode1_was;
    s->mode1_in = 0;
    if (d & 7) sharc_bad(s, "MODE1", s->mode1_new);
    const struct { uint32_t bit; int from; } dag[4] = { { M1_SRD1L, 0 }, { M1_SRD1H, 4 }, { M1_SRD2L, 8 }, { M1_SRD2H, 12 } };
    for (int k = 0; k < 4; k++) if (d & dag[k].bit) { swap(g->i, s->alti, dag[k].from, 4); swap(g->m, s->altm, dag[k].from, 4); swap(g->l, s->altl, dag[k].from, 4); swap(g->b, s->altb, dag[k].from, 4); }
    if (d & M1_SRRFL) swap(g->r, s->alt, 0, 8);
    if (d & M1_SRRFH) swap(g->r, s->alt, 8, 8);
}
SI uint32_t sharc_get(Sharc *s, SRegs *g, int u)
{
    switch (u) {
    case 0x63: return s->pc; case 0x64: return top_pc(s); case 0x65: return (uint32_t)s->npc;
    case 0x70: case 0x71: return s->ustat[u & 1]; case 0x79: return s->irptl; case 0x7a: return s->mode2; case 0x7b: return g->mode1;
    case 0x7c: { uint32_t v = g->astat & (0xff87ffffu | (s->mode2 >> 15 & 15) << 19); for (int i = 0; i < 4; i++) if (!(s->mode2 >> (15 + i) & 1)) v |= (uint32_t)s->flag[i] << (19 + i); return v; }
    case 0x7d: return s->imask; case 0x7e: return g->stky;
    }
    sharc_bad(s, "register read", (uint64_t)u);
    return 0;
}
SI void sharc_set(Sharc *s, SRegs *g, int u, uint32_t v)
{
    switch (u) {
    case 0x64: if (s->npc) s->pcstack[s->npc - 1] = v & 0xffffff; return;
    case 0x65: s->npc = (int)(v & 31); if (s->npc) g->stky &= ~K_PCEM; else g->stky |= K_PCEM; return;
    case 0x67: if (s->nloop) g->curlcntr = v; return;
    case 0x70: case 0x71: s->ustat[u & 1] = v; return;
    case 0x79: s->irptl = v; return; case 0x7a: s->mode2 = v; return;
    case 0x7b: if (s->mode1_in) mode1_now(s, g); s->mode1_was = g->mode1; s->mode1_new = v; s->mode1_in = 1; g->mode1 = s->g.mode1 = v; return;
    case 0x7c: g->astat = v; return;
    case 0x7d: s->imask = v; return;
    case 0x7e: { const uint32_t keep = 0x07e00000; g->stky = (g->stky & keep) | (v & ~keep); return; }
    }
    sharc_bad(s, "register write", (uint64_t)u);
}

SI void pop_status(Sharc *s, SRegs *g) { if (!s->nstatus) sharc_bad(s, "status stack", 1); s->nstatus--; sharc_set(s, g, 0x7b, s->status[s->nstatus].mode1); g->astat = s->status[s->nstatus].astat; if (!s->nstatus) g->stky |= K_SSEM; }

/* ---- registers by number */
SI uint32_t UGET(Sharc *s, SRegs *g, int u)
{
    const int n = u & 15;
    switch (u >> 4) {
    case 0: return g->r[n]; case 1: return g->i[n]; case 3: return g->l[n]; case 4: return g->b[n];
    case 2: return n & 8 ? (uint32_t)((int32_t)(g->m[n] << 8) >> 8) : g->m[n];
    }
    return u == 0x67 ? g->curlcntr : u == 0x68 ? g->lcntr : u == 0xdb ? (uint32_t)g->px : u == 0xdc ? (uint32_t)(g->px & 0xffff) : u == 0xdd ? (uint32_t)(g->px >> 16) : sharc_get(s, g, u);
}
SI void USET(Sharc *s, SRegs *g, int u, uint32_t v)
{
    const int n = u & 15;
    switch (u >> 4) {
    case 0: g->r[n] = v; return; case 1: g->i[n] = v; return; case 2: g->m[n] = v; return; case 3: g->l[n] = v; return; case 4: g->b[n] = g->i[n] = v; return;
    }
    if (u == 0x68) g->lcntr = v; else if (u == 0xdc) g->px = (g->px & ~0xffffull) | (v & 0xffff); else if (u == 0xdd) g->px = (g->px & 0xffff) | (uint64_t)v << 16; else sharc_set(s, g, u, v);
}

/* ---- conditions */
SI bool IF(const Sharc *s, const SRegs *g, int k)
{
    const uint32_t a = g->astat; bool v;
    if (k == 31) return true;
    switch (k & 15) {
    case 0: v = a & A_Z; break;
    case 1: v = a & A_F ? (a & A_N) && !(a & A_Z) : ((a & A_N) != 0) != ((a & A_V) && !(g->mode1 & M1_ALUSAT)); break;
    case 2: v = (a & A_Z) || (a & A_F ? (a & A_N) != 0 : ((a & A_N) != 0) != ((a & A_V) && !(g->mode1 & M1_ALUSAT))); break;
    case 3: v = a & A_C; break; case 4: v = a & A_V; break; case 5: v = a & A_MV; break; case 6: v = a & A_MN; break; case 7: v = a & A_SV; break; case 8: v = a & A_SZ; break;
    case 9: case 10: case 11: case 12: v = s->flag[(k & 15) - 9]; break;
    case 13: v = a & A_BTF; break;
    case 14: v = false; break;                 /* bus master */
    default: return g->curlcntr != 1;          /* 15: not the last time round */
    }
    return v != (k >> 4);
}

/* ---- the instructions that only work on data: true if this was one. pc: its own address */
enum { S_DATA, S_JUMP, S_CALL, S_RTS, S_RTI, S_DO, S_IDLE, S_STACKS, S_BAD };
SI int sharc_kind(uint64_t op)
{
    const uint32_t k = op >> 39 & 0x1ff;
    if (k >> 6 == 6 || k >> 6 == 7) return S_JUMP;
    if (k >> 6) return S_DATA;
    switch (k >> 1) {
    case 0x00: return k ? S_IDLE : S_DATA;
    case 0x06: case 0x07: case 0x08: case 0x09: return k & 1 ? S_CALL : S_JUMP;
    case 0x0a: return S_RTS; case 0x0b: return S_RTI;
    case 0x0c: case 0x0d: case 0x0e: return S_DO;
    case 0x17: return S_STACKS;
    case 0x01: case 0x02: case 0x04: case 0x0f: case 0x10: case 0x11: case 0x12: case 0x13: case 0x14: return S_DATA;
    case 0x16: return k & 1 ? S_BAD : S_DATA;
    }
    return S_BAD;
}
SI void sharc_data(Sharc *s, SRegs *g, uint64_t op)
{
    const uint32_t k = op >> 39 & 0x1ff, cu = (uint32_t)op & 0x7fffff; const int cond = BITS(op, 33, 5);
#define DOC if (cu) COMPUTE(s, g, cu)
    if (k >> 6 == 1) {                         /* compute, a register and data memory, another and program memory */
        const int pd = BITS(op, 23, 4), dd = BITS(op, 33, 4), pi = BITS(op, 30, 3) + 8, pm = BITS(op, 27, 3) + 8, di = BITS(op, 41, 3), dm = BITS(op, 38, 3);
        const uint32_t vp = g->r[pd], vd = g->r[dd];
        DOC;
        if (op >> 37 & 1) PMW(s, g->i[pi], vp); else g->r[pd] = PMR(s, g->i[pi]);
        step(g, pi, g->m[pm]);
        if (op >> 44 & 1) DMW(s, g->i[di], vd); else g->r[dd] = DMR(s, g->i[di]);
        step(g, di, g->m[dm]);
    } else if (k >> 6 == 2) {                  /* compute, any register and memory */
        const int prog = op >> 32 & 1, i = BITS(op, 41, 3) + 8 * prog, m = BITS(op, 38, 3) + 8 * prog, u = BITS(op, 23, 8); const bool out = op >> 31 & 1, post = op >> 44 & 1;
        if (!IF(s, g, cond)) return;
        const uint32_t v = out ? UGET(s, g, u) : 0;
        DOC;
        const uint32_t a = post ? g->i[i] : g->i[i] + g->m[m];
        const uint32_t by = g->m[m];
        if (prog && u == 0xdb) { if (out) { PMW48(s, a, g->px); s->loaded = true; } else g->px = PMR48(s, a); if (post) step(g, i, by); }
        else if (out) { if (prog) PMW(s, a, v); else DMW(s, a, v); if (post) step(g, i, by); }
        else { USET(s, g, u, prog ? PMR(s, a) : DMR(s, a)); if (post) step(g, i, by); }
    } else if (k >> 5 == 6) {                  /* compute, a register and memory at a small distance */
        const int prog = op >> 40 & 1, i = BITS(op, 41, 3) + 8 * prog, d = BITS(op, 23, 4); const uint32_t mod = (uint32_t)((int32_t)((uint32_t)(op >> 27) << 26) >> 26); const bool post = op >> 38 & 1, out = op >> 39 & 1;
        const uint32_t v = g->r[d];
        if (!IF(s, g, cond)) return;
        DOC;
        const uint32_t a = post ? g->i[i] : g->i[i] + mod;
        if (out) { if (prog) PMW(s, a, v); else DMW(s, a, v); } else g->r[d] = prog ? PMR(s, a) : DMR(s, a);
        if (post) step(g, i, mod);
    } else if (k >> 5 == 7) {                  /* compute, register to register */
        if (!IF(s, g, BITS(op, 31, 5))) return;
        const uint32_t v = UGET(s, g, BITS(op, 36, 8));
        DOC;
        USET(s, g, BITS(op, 23, 8), v);
    } else if (k >> 5 == 8) {                  /* shift by a constant, a register and memory */
        const int prog = op >> 32 & 1, i = BITS(op, 41, 3) + 8 * prog, m = BITS(op, 38, 3) + 8 * prog, d = BITS(op, 23, 4);
        if (!IF(s, g, cond)) return;
        const uint32_t v = g->r[d], y = BITS(op, 8, 8) | (BITS(op, 27, 4) << 8);
        SHIFTER(g, s, BITS(op, 16, 6), y, BITS(op, 4, 4), BITS(op, 0, 4), op);
        if (op >> 31 & 1) { if (prog) PMW(s, g->i[i], v); else DMW(s, g->i[i], v); } else g->r[d] = prog ? PMR(s, g->i[i]) : DMR(s, g->i[i]);
        step(g, i, g->m[m]);
    } else if (k >> 5 == 9) {                  /* a constant to memory */
        const int prog = op >> 37 & 1, i = BITS(op, 41, 3) + 8 * prog, m = BITS(op, 38, 3) + 8 * prog;
        if (prog) PMW(s, g->i[i], (uint32_t)op); else DMW(s, g->i[i], (uint32_t)op);
        step(g, i, g->m[m]);
    } else if (k >> 6 == 5) {                  /* any register and memory at a distance */
        const int prog = op >> 44 & 1, i = BITS(op, 41, 3) + 8 * prog, u = BITS(op, 32, 8); const uint32_t a = g->i[i] + (uint32_t)op;
        if (op >> 40 & 1) { if (prog && u == 0xdb) { PMW48(s, a, g->px); s->loaded = true; } else if (prog) PMW(s, a, UGET(s, g, u)); else DMW(s, a, UGET(s, g, u)); }
        else if (prog && u == 0xdb) g->px = PMR48(s, a); else USET(s, g, u, prog ? PMR(s, a) : DMR(s, a));
    } else switch (k >> 1) {
    case 0x00: break;
    case 0x01: if (IF(s, g, cond)) DOC; break;
    case 0x02: if (IF(s, g, cond)) SHIFTER(g, s, BITS(op, 16, 6), BITS(op, 8, 8) | (BITS(op, 27, 4) << 8), BITS(op, 4, 4), BITS(op, 0, 4), op); break;
    case 0x04: if (IF(s, g, cond)) { const int o = op >> 38 & 1 ? 8 : 0; DOC; step(g, BITS(op, 30, 3) + o, g->m[BITS(op, 27, 3) + o]); } break;
    case 0x0f: USET(s, g, BITS(op, 32, 8), (uint32_t)op); break;
    case 0x10: case 0x11: case 0x12: case 0x13: { /* any register and memory at an address */
        const int prog = op >> 41 & 1, u = BITS(op, 32, 8); const uint32_t a = (uint32_t)op;
        if (op >> 40 & 1) { if (prog && u == 0xdb) { PMW48(s, a, g->px); s->loaded = true; } else if (prog) PMW(s, a, UGET(s, g, u)); else DMW(s, a, UGET(s, g, u)); }
        else if (prog && u == 0xdb) g->px = PMR48(s, a); else USET(s, g, u, prog ? PMR(s, a) : DMR(s, a));
        break; }
    case 0x14: {                               /* bits of a system register */
        const int u = 0x70 | BITS(op, 32, 4); const uint32_t d = (uint32_t)op; uint32_t v = UGET(s, g, u);
        switch (BITS(op, 37, 3)) {
        case 0: USET(s, g, u, v | d); break; case 1: USET(s, g, u, v & ~d); break; case 2: USET(s, g, u, v ^ d); break;
        case 4: g->astat = (v & d) == d ? g->astat | A_BTF : g->astat & ~A_BTF; break;
        case 5: g->astat = v == d ? g->astat | A_BTF : g->astat & ~A_BTF; break;
        default: sharc_bad(s, "bit operation", op);
        }
        break; }
    case 0x16: { const int o = op >> 38 & 1 ? 8 : 0; step(g, BITS(op, 32, 3) + o, (uint32_t)op); break; }
    default: sharc_bad(s, "instruction", op);
    }
#undef DOC
}

/* ---- the flow */
SI bool loop_ends(const Sharc *s, const SRegs *g, int code) { return code == 15 ? g->curlcntr == 1 : code == 31 ? false : IF(s, g, code); }
SI bool BRANCH(Sharc *s, SRegs *g, uint64_t op, int kind, uint32_t pc, uint32_t back, uint32_t *to)        /* taken? to: where; back: what a call returns to */
{
    const uint32_t k = op >> 39 & 0x1ff, cu = (uint32_t)op & 0x7fffff; const int cond = BITS(op, 33, 5), t = k >> 1; const bool with = t >= 8, other = op >> 25 & 1;
    if (k >> 7 == 3) {                         /* jump, or else compute with a move */
        const int d = BITS(op, 23, 4), i = BITS(op, 41, 3), m = BITS(op, 38, 3);
        if (IF(s, g, cond)) { *to = (k >> 6 == 6 ? g->i[8 + BITS(op, 30, 3)] + g->m[8 + BITS(op, 27, 3)] : pc + (uint32_t)((int32_t)((uint32_t)(op >> 27) << 26) >> 26)) & 0xffffff; return true; }
        const uint32_t v = g->r[d];
        if (cu) COMPUTE(s, g, cu);
        if (op >> 44 & 1) DMW(s, g->i[i], v); else g->r[d] = DMR(s, g->i[i]);
        step(g, i, g->m[m]);
        return false;
    }
    if (!IF(s, g, cond)) { if (with && other && cu) COMPUTE(s, g, cu); return false; }
    if (with && !other && cu) COMPUTE(s, g, cu);
    if (kind == S_RTS || kind == S_RTI) *to = pop_pc(s, g);
    else *to = (t == 6 ? (uint32_t)op & 0xffffff : t == 7 ? pc + (uint32_t)((int32_t)((uint32_t)op << 8) >> 8) : t == 8 ? g->i[8 + BITS(op, 30, 3)] + g->m[8 + BITS(op, 27, 3)] : pc + (uint32_t)((int32_t)((uint32_t)(op >> 27) << 26) >> 26)) & 0xffffff;
    if (kind == S_CALL) push_pc(s, g, back);
    if (kind == S_JUMP && op >> 38 & 1) { pop_pc(s, g); pop_loop(s, g); }
    return true;
}
/* recompiled code: the instruction at pc ends a hardware loop, if one is under way that says so. True: from its top again, once this instruction is done */
SI bool LOOP(Sharc *s, SRegs *g, uint32_t pc)
{
    if (UNLIKELY(!s->nloop || s->loop[s->nloop - 1].addr != pc)) return false;
    if (--g->curlcntr) return true;
    pop_loop(s, g); pop_pc(s, g);
    return false;
}
SI bool LOOP_UNTIL(Sharc *s, SRegs *g, uint32_t pc, uint32_t astat)
{
    if (UNLIKELY(!s->nloop || s->loop[s->nloop - 1].addr != pc)) return false;
    const uint32_t a = g->astat; g->astat = astat; const bool end = loop_ends(s, g, s->loop[s->nloop - 1].code); g->astat = a;
    if (!end) return true;
    pop_loop(s, g); pop_pc(s, g);
    return false;
}
void sharc_dma(Sharc *s, int32_t n);
#define SPENT(n) do { s->left -= (n); if (UNLIKELY(s->dma_status | (uint32_t)s->dma_start[0] | (uint32_t)s->dma_start[1])) sharc_dma(s, n); } while (0)      /* n instructions' time */
SI void DO_LOOP(Sharc *s, SRegs *g, uint64_t op, uint32_t pc)
{
    const int t = op >> 40 & 15; const int32_t off = (int32_t)((uint32_t)op << 8) >> 8;
    if (t == 12) g->lcntr = BITS(op, 24, 16); else if (t == 13) g->lcntr = UGET(s, g, BITS(op, 32, 8));
    push_pc(s, g, pc + 1); push_loop(s, g, (pc + (uint32_t)off) & 0xffffff, t == 14 ? (int)BITS(op, 33, 5) : 15, t == 14 ? 0 : 1);
}
#endif
