/* ppc_ops.h -- what each PowerPC instruction does, once. op_NAME(cpu, registers, opcode): the interpreter (ppc.c) calls them with the word it fetched,
 * recompiled code with a constant, which the compiler folds into straight C. Branches are written by their callers (ppc.c, recomp). */
#ifndef PPC_OPS_H
#define PPC_OPS_H
#include "ppc.h"

#define RD ((op >> 21) & 31)
#define RA ((op >> 16) & 31)
#define RB ((op >> 11) & 31)
#define RCF ((op >> 6) & 31)
#define SIMM ((int32_t)(int16_t)op)
#define UIMM (op & 0xffff)
#define RCBIT (op & 1)
#define OEBIT (op & 0x400)
#define EA_D  ((RA ? g->r[RA] : 0) + SIMM)
#define EA_DU (g->r[RA] + SIMM)
#define EA_X  ((RA ? g->r[RA] : 0) + g->r[RB])
#define EA_XU (g->r[RA] + g->r[RB])
#define SPRN (((op >> 16) & 31) | ((op >> 6) & 0x3e0))
#define OP(n) AINL void op_##n(Cpu *c, Regs *g, uint32_t op)

AINL void crs(Regs *g, int f, int32_t a, int32_t b)   { g->cr[f] = (a < b ? 8 : a > b ? 4 : 2) | g->so; }
AINL void cru(Regs *g, int f, uint32_t a, uint32_t b) { g->cr[f] = (a < b ? 8 : a > b ? 4 : 2) | g->so; }
AINL void rc0(Regs *g, uint32_t op, uint32_t v) { if (RCBIT) crs(g, 0, (int32_t)v, 0); }
AINL uint32_t rotl(uint32_t v, int n) { return n & 31 ? v << (n & 31) | v >> (32 - (n & 31)) : v; }
AINL uint32_t mbme(int mb, int me) { const uint32_t a = 0xffffffffu >> mb, b = 0xffffffffu << (31 - me); return mb <= me ? a & b : a | b; }
AINL uint32_t get_cr(const Regs *g) { uint32_t v = 0; for (int i = 0; i < 8; i++) v = v << 4 | g->cr[i]; return v; }
AINL uint32_t get_xer(const Regs *g) { return (uint32_t)g->so << 31 | (uint32_t)g->ov << 30 | (uint32_t)g->ca << 29 | g->bc; }
AINL void set_xer(Regs *g, uint32_t v) { g->so = v >> 31; g->ov = v >> 30 & 1; g->ca = v >> 29 & 1; g->bc = v & 0x7f; }
AINL void set_ov(Regs *g, bool v) { g->ov = v; if (v) g->so = 1; }

/* integer arithmetic */
OP(addi)   { g->r[RD] = EA_D; }
OP(addis)  { g->r[RD] = (RA ? g->r[RA] : 0) + (op << 16); }
OP(addic)  { const uint32_t a = g->r[RA], v = a + SIMM; g->ca = v < a; g->r[RD] = v; }
OP(addicr) { op_addic(c, g, op); crs(g, 0, (int32_t)g->r[RD], 0); }
OP(subfic) { const uint32_t a = g->r[RA], b = (uint32_t)SIMM; g->ca = b >= a; g->r[RD] = b - a; }
OP(mulli)  { g->r[RD] = g->r[RA] * (uint32_t)SIMM; }
OP(cmpwi)  { crs(g, RD >> 2, (int32_t)g->r[RA], SIMM); }
OP(cmplwi) { cru(g, RD >> 2, g->r[RA], UIMM); }
OP(cmpw)   { crs(g, RD >> 2, (int32_t)g->r[RA], (int32_t)g->r[RB]); }
OP(cmplw)  { cru(g, RD >> 2, g->r[RA], g->r[RB]); }
#define ADDX(name, A, B, CIN, SETCA) OP(name) { const uint32_t a = (A), b = (B); const uint64_t t = (uint64_t)a + b + (CIN); const uint32_t v = (uint32_t)t; \
    if (SETCA) g->ca = (uint8_t)(t >> 32); if (OEBIT) set_ov(g, (~(a ^ b) & (a ^ v)) >> 31); g->r[RD] = v; rc0(g, op, v); }
ADDX(add, g->r[RA], g->r[RB], 0, 0)       ADDX(addc, g->r[RA], g->r[RB], 0, 1)       ADDX(adde, g->r[RA], g->r[RB], g->ca, 1)
ADDX(addze, g->r[RA], 0, g->ca, 1)        ADDX(addme, g->r[RA], 0xffffffffu, g->ca, 1)
ADDX(subf, ~g->r[RA], g->r[RB], 1, 0)     ADDX(subfc, ~g->r[RA], g->r[RB], 1, 1)     ADDX(subfe, ~g->r[RA], g->r[RB], g->ca, 1)
ADDX(subfze, ~g->r[RA], 0, g->ca, 1)      ADDX(subfme, ~g->r[RA], 0xffffffffu, g->ca, 1)
ADDX(neg, ~g->r[RA], 0, 1, 0)
OP(mullw)  { const int64_t t = (int64_t)(int32_t)g->r[RA] * (int32_t)g->r[RB]; if (OEBIT) set_ov(g, t != (int32_t)t); g->r[RD] = (uint32_t)t; rc0(g, op, g->r[RD]); }
OP(mulhw)  { g->r[RD] = (uint32_t)(((int64_t)(int32_t)g->r[RA] * (int32_t)g->r[RB]) >> 32); rc0(g, op, g->r[RD]); }
OP(mulhwu) { g->r[RD] = (uint32_t)(((uint64_t)g->r[RA] * g->r[RB]) >> 32); rc0(g, op, g->r[RD]); }
OP(divw)   { const int32_t a = (int32_t)g->r[RA], b = (int32_t)g->r[RB]; const bool bad = b == 0 || (a == INT32_MIN && b == -1);
             if (OEBIT) set_ov(g, bad); g->r[RD] = bad ? (a < 0 ? 0xffffffffu : 0) : (uint32_t)(a / b); rc0(g, op, g->r[RD]); }
OP(divwu)  { const uint32_t b = g->r[RB]; if (OEBIT) set_ov(g, !b); g->r[RD] = b ? g->r[RA] / b : 0; rc0(g, op, g->r[RD]); }

/* logic, shifts */
OP(ori)   { g->r[RA] = g->r[RD] | UIMM; }
OP(oris)  { g->r[RA] = g->r[RD] | UIMM << 16; }
OP(xori)  { g->r[RA] = g->r[RD] ^ UIMM; }
OP(xoris) { g->r[RA] = g->r[RD] ^ UIMM << 16; }
OP(andi)  { g->r[RA] = g->r[RD] & UIMM; crs(g, 0, (int32_t)g->r[RA], 0); }
OP(andis) { g->r[RA] = g->r[RD] & UIMM << 16; crs(g, 0, (int32_t)g->r[RA], 0); }
#define LOGX(name, E) OP(name) { const uint32_t s = g->r[RD], b = g->r[RB]; (void)b; const uint32_t v = (E); g->r[RA] = v; rc0(g, op, v); }
LOGX(and, s & b) LOGX(or, s | b) LOGX(xor, s ^ b) LOGX(nand, ~(s & b)) LOGX(nor, ~(s | b)) LOGX(eqv, ~(s ^ b)) LOGX(andc, s & ~b) LOGX(orc, s | ~b)
LOGX(extsb, (uint32_t)(int32_t)(int8_t)s) LOGX(extsh, (uint32_t)(int32_t)(int16_t)s) LOGX(cntlzw, s ? (uint32_t)__builtin_clz(s) : 32u)
LOGX(slw, b & 32 ? 0 : s << (b & 31)) LOGX(srw, b & 32 ? 0 : s >> (b & 31))
OP(sraw)   { const int32_t s = (int32_t)g->r[RD]; const uint32_t n = g->r[RB] & 63; const uint32_t v = n > 31 ? (uint32_t)(s >> 31) : (uint32_t)(s >> n);
             g->ca = s < 0 && (n > 31 || (n && ((uint32_t)s << (32 - n)))); g->r[RA] = v; rc0(g, op, v); }
OP(srawi)  { const int32_t s = (int32_t)g->r[RD]; const uint32_t n = RB; g->ca = s < 0 && n && ((uint32_t)s << (32 - n)); g->r[RA] = (uint32_t)(s >> n); rc0(g, op, g->r[RA]); }
OP(rlwinm) { g->r[RA] = rotl(g->r[RD], RB) & mbme(RCF, (op >> 1) & 31); rc0(g, op, g->r[RA]); }
OP(rlwnm)  { g->r[RA] = rotl(g->r[RD], g->r[RB] & 31) & mbme(RCF, (op >> 1) & 31); rc0(g, op, g->r[RA]); }
OP(rlwimi) { const uint32_t m = mbme(RCF, (op >> 1) & 31); g->r[RA] = (g->r[RA] & ~m) | (rotl(g->r[RD], RB) & m); rc0(g, op, g->r[RA]); }

/* condition register, special registers */
#define CRB(n) ((g->cr[(n) >> 2] >> (3 - ((n) & 3))) & 1)
#define CROP(name, E) OP(name) { const uint32_t a = CRB(RA), b = CRB(RB), v = (E) & 1; const int s = 3 - (RD & 3); g->cr[RD >> 2] = (uint8_t)((g->cr[RD >> 2] & ~(1 << s)) | v << s); }
CROP(crand, a & b) CROP(cror, a | b) CROP(crxor, a ^ b) CROP(crnand, ~(a & b)) CROP(crnor, ~(a | b)) CROP(creqv, ~(a ^ b)) CROP(crandc, a & ~b) CROP(crorc, a | ~b)
OP(mcrf)   { g->cr[RD >> 2] = g->cr[RA >> 2]; }
OP(mcrxr)  { g->cr[RD >> 2] = (uint8_t)(g->so << 3 | g->ov << 2 | g->ca << 1); g->so = g->ov = g->ca = 0; }
OP(mfcr)   { g->r[RD] = get_cr(g); }
OP(mtcrf)  { const uint32_t v = g->r[RD]; for (int i = 0; i < 8; i++) if (op & (0x80000u >> i)) g->cr[i] = (v >> (28 - 4 * i)) & 15; }
OP(mfspr)  { const int n = SPRN; g->r[RD] = n == SPR_LR ? g->lr : n == SPR_CTR ? g->ctr : n == SPR_XER ? get_xer(g) : ppc_mfspr(c, n); }
OP(mtspr)  { const int n = SPRN; if (n == SPR_LR) g->lr = g->r[RD]; else if (n == SPR_CTR) g->ctr = g->r[RD]; else if (n == SPR_XER) set_xer(g, g->r[RD]); else ppc_mtspr(c, n, g->r[RD]); }
OP(mftb)   { g->r[RD] = ppc_mfspr(c, SPRN); }
OP(mfmsr)  { g->r[RD] = c->msr; }
OP(mtmsr)  { ppc_set_msr(c, g->r[RD]); }
OP(wrtee)  { ppc_set_msr(c, (c->msr & ~MSR_EE) | (g->r[RD] & MSR_EE)); }
OP(wrteei) { (void)g; ppc_set_msr(c, (c->msr & ~MSR_EE) | (op & MSR_EE)); }
OP(mfsr)   { g->r[RD] = c->sr[RA & 15]; }
OP(mfsrin) { g->r[RD] = c->sr[g->r[RB] >> 28]; }
OP(mtsr)   { c->sr[RA & 15] = g->r[RD]; c->map_dirty = true; }
OP(mtsrin) { c->sr[g->r[RB] >> 28] = g->r[RD]; c->map_dirty = true; }
OP(mfdcr)  { g->r[RD] = c->mfdcr ? c->mfdcr(c, SPRN) : 0; }
OP(mtdcr)  { if (c->mtdcr) c->mtdcr(c, SPRN, g->r[RD]); }
OP(nop)    { (void)c; (void)g; (void)op; }
OP(tlb)    { (void)op; (void)g; c->map_dirty = true; }
OP(dcbst)  { if (c->dcbst) c->dcbst(c, EA_X); }
OP(icbi)   { ppc_code_changed(c, EA_X); }
OP(dcbz)   { const uint32_t n = c->model == CPU_403 ? 16 : 32, a = EA_X & ~(n - 1); for (uint32_t i = 0; i < n; i += 8) ST64(c, a + i, 0); }

/* loads and stores */
#define LOADS(n, E)  OP(n) { const uint32_t a = EA_D; g->r[RD] = (E); }  OP(n##u) { const uint32_t a = EA_DU; const uint32_t v = (E); g->r[RA] = a; g->r[RD] = v; } \
                     OP(n##x) { const uint32_t a = EA_X; g->r[RD] = (E); } OP(n##ux) { const uint32_t a = EA_XU; const uint32_t v = (E); g->r[RA] = a; g->r[RD] = v; }
LOADS(lwz, LD32(c, a)) LOADS(lbz, LD8(c, a)) LOADS(lhz, LD16(c, a)) LOADS(lha, (uint32_t)(int32_t)(int16_t)LD16(c, a))
#define STORES(n, F) OP(n) { F(c, EA_D, g->r[RD]); } OP(n##u) { const uint32_t a = EA_DU; F(c, a, g->r[RD]); g->r[RA] = a; } \
                     OP(n##x) { F(c, EA_X, g->r[RD]); } OP(n##ux) { const uint32_t a = EA_XU; F(c, a, g->r[RD]); g->r[RA] = a; }
STORES(stw, ST32) STORES(stb, ST8) STORES(sth, ST16)
OP(lwbrx)  { g->r[RD] = __builtin_bswap32(LD32(c, EA_X)); }
OP(lhbrx)  { g->r[RD] = __builtin_bswap16((uint16_t)LD16(c, EA_X)); }
OP(stwbrx) { ST32(c, EA_X, __builtin_bswap32(g->r[RD])); }
OP(sthbrx) { ST16(c, EA_X, __builtin_bswap16((uint16_t)g->r[RD])); }
OP(lmw)    { uint32_t a = EA_D; for (uint32_t i = RD; i < 32; i++, a += 4) g->r[i] = LD32(c, a); }
OP(stmw)   { uint32_t a = EA_D; for (uint32_t i = RD; i < 32; i++, a += 4) ST32(c, a, g->r[i]); }
AINL void lsw(Cpu *c, Regs *g, uint32_t a, uint32_t n, uint32_t r) { for (uint32_t i = 0; i < n; i++) { if (!(i & 3)) g->r[(r + (i >> 2)) & 31] = 0; g->r[(r + (i >> 2)) & 31] |= LD8(c, a + i) << (24 - 8 * (i & 3)); } }
AINL void stsw(Cpu *c, Regs *g, uint32_t a, uint32_t n, uint32_t r) { for (uint32_t i = 0; i < n; i++) ST8(c, a + i, g->r[(r + (i >> 2)) & 31] >> (24 - 8 * (i & 3))); }
OP(lswi)   { lsw(c, g, RA ? g->r[RA] : 0, RB ? RB : 32, RD); }
OP(stswi)  { stsw(c, g, RA ? g->r[RA] : 0, RB ? RB : 32, RD); }
OP(lswx)   { lsw(c, g, EA_X, g->bc, RD); }
OP(stswx)  { stsw(c, g, EA_X, g->bc, RD); }
OP(lwarx)  { const uint32_t a = EA_X; g->r[RD] = LD32(c, a); c->reserve = a; c->reserved = true; }
OP(stwcxr) { const uint32_t a = EA_X; const bool ok = c->reserved && c->reserve == a; if (ok) ST32(c, a, g->r[RD]); c->reserved = false; g->cr[0] = (ok ? 2 : 0) | g->so; }

/* floating point */
#define FD g->f[RD]
#define FA g->f[RA]
#define FB g->f[RB]
#define FC g->f[RCF]
#define LDFS(a) ((double)bits_f(LD32(c, a)))
/* storing a single does not round: the double's extra bits are dropped (checked against QEMU, like the rest) */
AINL uint32_t f_store(double d) { const uint64_t b = d_bits(d); const uint32_t e = b >> 52 & 0x7ff; return LIKELY(e > 896 || !(b << 1)) ? (uint32_t)(b >> 32 & 0xc0000000u) | (uint32_t)(b >> 29 & 0x3fffffffu) : f_bits((float)d); }
#define STFS(a) ST32(c, a, f_store(FD))
OP(lfs)  { FD = LDFS(EA_D); } OP(lfsu) { const uint32_t a = EA_DU; FD = LDFS(a); g->r[RA] = a; } OP(lfsx) { FD = LDFS(EA_X); } OP(lfsux) { const uint32_t a = EA_XU; FD = LDFS(a); g->r[RA] = a; }
OP(lfd)  { FD = bits_d(LD64(c, EA_D)); } OP(lfdu) { const uint32_t a = EA_DU; FD = bits_d(LD64(c, a)); g->r[RA] = a; } OP(lfdx) { FD = bits_d(LD64(c, EA_X)); } OP(lfdux) { const uint32_t a = EA_XU; FD = bits_d(LD64(c, a)); g->r[RA] = a; }
OP(stfs) { STFS(EA_D); } OP(stfsu) { const uint32_t a = EA_DU; STFS(a); g->r[RA] = a; } OP(stfsx) { STFS(EA_X); } OP(stfsux) { const uint32_t a = EA_XU; STFS(a); g->r[RA] = a; }
OP(stfd) { ST64(c, EA_D, d_bits(FD)); } OP(stfdu) { const uint32_t a = EA_DU; ST64(c, a, d_bits(FD)); g->r[RA] = a; } OP(stfdx) { ST64(c, EA_X, d_bits(FD)); } OP(stfdux) { const uint32_t a = EA_XU; ST64(c, a, d_bits(FD)); g->r[RA] = a; }
OP(stfiwx) { ST32(c, EA_X, (uint32_t)d_bits(FD)); }
AINL void rc1(Regs *g, uint32_t op) { if (RCBIT) g->cr[1] = g->fpscr >> 28; }
#define FOP(n, E) OP(n) { FD = (E); rc1(g, op); } OP(n##s) { FD = (double)(float)(E); rc1(g, op); }
FOP(fadd, FA + FB) FOP(fsub, FA - FB) FOP(fmul, FA * FC) FOP(fdiv, FA / FB) FOP(fsqrt, sqrt(FB))
FOP(fmadd, FA * FC + FB) FOP(fmsub, FA * FC - FB) FOP(fnmadd, -(FA * FC + FB)) FOP(fnmsub, -(FA * FC - FB))
OP(fres)    { FD = (double)(float)(1.0 / FB); rc1(g, op); }
OP(frsqrte) { FD = 1.0 / sqrt(FB); rc1(g, op); }
OP(fsel)    { FD = FA >= 0.0 ? FC : FB; rc1(g, op); }
OP(frsp)    { FD = (double)(float)FB; rc1(g, op); }
OP(fmr)     { FD = FB; rc1(g, op); }
OP(fneg)    { FD = bits_d(d_bits(FB) ^ 0x8000000000000000ull); rc1(g, op); }
OP(fabs)    { FD = bits_d(d_bits(FB) & ~0x8000000000000000ull); rc1(g, op); }
OP(fnabs)   { FD = bits_d(d_bits(FB) | 0x8000000000000000ull); rc1(g, op); }
AINL uint32_t f_toint(double v) { return v >= 2147483647.0 ? 0x7fffffffu : v > -2147483648.0 ? (uint32_t)(int32_t)v : 0x80000000u; }    /* NaN: 0x80000000 */
OP(fctiwz)  { FD = bits_d(0xfff8000000000000ull | f_toint(FB)); rc1(g, op); }
OP(fctiw)   { const int m = g->fpscr & 3; const double v = FB; FD = bits_d(0xfff8000000000000ull | f_toint(m == 0 ? nearbyint(v) : m == 1 ? trunc(v) : m == 2 ? ceil(v) : floor(v))); rc1(g, op); }
OP(fcmp)    { const double a = FA, b = FB; const uint8_t v = a < b ? 8 : a > b ? 4 : a == b ? 2 : 1; g->cr[RD >> 2] = v; g->fpscr = (g->fpscr & ~0xf000u) | v << 12; }
OP(mffs)    { FD = bits_d(0xfff8000000000000ull | g->fpscr); rc1(g, op); }
OP(mtfsf)   { const uint32_t v = (uint32_t)d_bits(FB); uint32_t m = 0; for (int i = 0; i < 8; i++) if (op & (0x1000000u >> i)) m |= 0xf0000000u >> (4 * i); g->fpscr = (g->fpscr & ~m) | (v & m); rc1(g, op); }
OP(mtfsfi)  { const int s = 28 - 4 * (RD >> 2); g->fpscr = (g->fpscr & ~(15u << s)) | ((op >> 12) & 15) << s; rc1(g, op); }
OP(mtfsb0)  { g->fpscr &= ~(0x80000000u >> RD); rc1(g, op); }
OP(mtfsb1)  { g->fpscr |= 0x80000000u >> RD; rc1(g, op); }
OP(mcrfs)   { g->cr[RD >> 2] = (g->fpscr >> (28 - 4 * (RA >> 2))) & 15; }

/* the condition of bc / bclr / bcctr; counts CTR down where the form says so */
AINL bool br_cond(Regs *g, uint32_t op) { const uint32_t bo = RD; bool ok = true;
    if (!(bo & 4)) { g->ctr--; ok = (g->ctr != 0) != ((bo & 2) != 0); }
    if (!(bo & 16)) ok = ok && CRB(RA) == ((bo >> 3) & 1);
    return ok; }
AINL bool trap_cond(uint32_t to, uint32_t a, uint32_t b) { return ((to & 16) && (int32_t)a < (int32_t)b) || ((to & 8) && (int32_t)a > (int32_t)b) || ((to & 4) && a == b) || ((to & 2) && a < b) || ((to & 1) && a > b); }
#endif
