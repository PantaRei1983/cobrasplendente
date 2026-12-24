/* ppc_ops.h -- what each PowerPC instruction does, once. op_NAME(c, opcode): the interpreter (ppc.c) calls them with the word it fetched,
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
#define EA_D  ((RA ? c->r[RA] : 0) + SIMM)
#define EA_DU (c->r[RA] + SIMM)
#define EA_X  ((RA ? c->r[RA] : 0) + c->r[RB])
#define EA_XU (c->r[RA] + c->r[RB])
#define SPRN (((op >> 16) & 31) | ((op >> 6) & 0x3e0))
#define OP(n) AINL void op_##n(Cpu *c, uint32_t op)

AINL void crs(Cpu *c, int f, int32_t a, int32_t b)   { c->cr[f] = (a < b ? 8 : a > b ? 4 : 2) | c->so; }
AINL void cru(Cpu *c, int f, uint32_t a, uint32_t b) { c->cr[f] = (a < b ? 8 : a > b ? 4 : 2) | c->so; }
AINL void rc0(Cpu *c, uint32_t op, uint32_t v) { if (RCBIT) crs(c, 0, (int32_t)v, 0); }
AINL uint32_t rotl(uint32_t v, int n) { return n & 31 ? v << (n & 31) | v >> (32 - (n & 31)) : v; }
AINL uint32_t mbme(int mb, int me) { const uint32_t a = 0xffffffffu >> mb, b = 0xffffffffu << (31 - me); return mb <= me ? a & b : a | b; }
AINL uint32_t get_cr(const Cpu *c) { uint32_t v = 0; for (int i = 0; i < 8; i++) v = v << 4 | c->cr[i]; return v; }
AINL void set_ov(Cpu *c, bool v) { c->ov = v; if (v) c->so = 1; }

/* integer arithmetic */
OP(addi)   { c->r[RD] = EA_D; }
OP(addis)  { c->r[RD] = (RA ? c->r[RA] : 0) + (op << 16); }
OP(addic)  { const uint32_t a = c->r[RA], v = a + SIMM; c->ca = v < a; c->r[RD] = v; }
OP(addicr) { op_addic(c, op); crs(c, 0, (int32_t)c->r[RD], 0); }
OP(subfic) { const uint32_t a = c->r[RA], b = (uint32_t)SIMM; c->ca = b >= a; c->r[RD] = b - a; }
OP(mulli)  { c->r[RD] = c->r[RA] * (uint32_t)SIMM; }
OP(cmpwi)  { crs(c, RD >> 2, (int32_t)c->r[RA], SIMM); }
OP(cmplwi) { cru(c, RD >> 2, c->r[RA], UIMM); }
OP(cmpw)   { crs(c, RD >> 2, (int32_t)c->r[RA], (int32_t)c->r[RB]); }
OP(cmplw)  { cru(c, RD >> 2, c->r[RA], c->r[RB]); }
#define ADDX(name, A, B, CIN, SETCA) OP(name) { const uint32_t a = (A), b = (B); const uint64_t t = (uint64_t)a + b + (CIN); const uint32_t v = (uint32_t)t; \
    if (SETCA) c->ca = (uint8_t)(t >> 32); if (OEBIT) set_ov(c, (~(a ^ b) & (a ^ v)) >> 31); c->r[RD] = v; rc0(c, op, v); }
ADDX(add, c->r[RA], c->r[RB], 0, 0)       ADDX(addc, c->r[RA], c->r[RB], 0, 1)       ADDX(adde, c->r[RA], c->r[RB], c->ca, 1)
ADDX(addze, c->r[RA], 0, c->ca, 1)        ADDX(addme, c->r[RA], 0xffffffffu, c->ca, 1)
ADDX(subf, ~c->r[RA], c->r[RB], 1, 0)     ADDX(subfc, ~c->r[RA], c->r[RB], 1, 1)     ADDX(subfe, ~c->r[RA], c->r[RB], c->ca, 1)
ADDX(subfze, ~c->r[RA], 0, c->ca, 1)      ADDX(subfme, ~c->r[RA], 0xffffffffu, c->ca, 1)
ADDX(neg, ~c->r[RA], 0, 1, 0)
OP(mullw)  { const int64_t t = (int64_t)(int32_t)c->r[RA] * (int32_t)c->r[RB]; if (OEBIT) set_ov(c, t != (int32_t)t); c->r[RD] = (uint32_t)t; rc0(c, op, c->r[RD]); }
OP(mulhw)  { c->r[RD] = (uint32_t)(((int64_t)(int32_t)c->r[RA] * (int32_t)c->r[RB]) >> 32); rc0(c, op, c->r[RD]); }
OP(mulhwu) { c->r[RD] = (uint32_t)(((uint64_t)c->r[RA] * c->r[RB]) >> 32); rc0(c, op, c->r[RD]); }
OP(divw)   { const int32_t a = (int32_t)c->r[RA], b = (int32_t)c->r[RB]; const bool bad = b == 0 || (a == INT32_MIN && b == -1);
             if (OEBIT) set_ov(c, bad); c->r[RD] = bad ? (a < 0 ? 0xffffffffu : 0) : (uint32_t)(a / b); rc0(c, op, c->r[RD]); }
OP(divwu)  { const uint32_t b = c->r[RB]; if (OEBIT) set_ov(c, !b); c->r[RD] = b ? c->r[RA] / b : 0; rc0(c, op, c->r[RD]); }

/* logic, shifts */
OP(ori)   { c->r[RA] = c->r[RD] | UIMM; }
OP(oris)  { c->r[RA] = c->r[RD] | UIMM << 16; }
OP(xori)  { c->r[RA] = c->r[RD] ^ UIMM; }
OP(xoris) { c->r[RA] = c->r[RD] ^ UIMM << 16; }
OP(andi)  { c->r[RA] = c->r[RD] & UIMM; crs(c, 0, (int32_t)c->r[RA], 0); }
OP(andis) { c->r[RA] = c->r[RD] & UIMM << 16; crs(c, 0, (int32_t)c->r[RA], 0); }
#define LOGX(name, E) OP(name) { const uint32_t s = c->r[RD], b = c->r[RB]; (void)b; const uint32_t v = (E); c->r[RA] = v; rc0(c, op, v); }
LOGX(and, s & b) LOGX(or, s | b) LOGX(xor, s ^ b) LOGX(nand, ~(s & b)) LOGX(nor, ~(s | b)) LOGX(eqv, ~(s ^ b)) LOGX(andc, s & ~b) LOGX(orc, s | ~b)
LOGX(extsb, (uint32_t)(int32_t)(int8_t)s) LOGX(extsh, (uint32_t)(int32_t)(int16_t)s) LOGX(cntlzw, s ? (uint32_t)__builtin_clz(s) : 32u)
LOGX(slw, b & 32 ? 0 : s << (b & 31)) LOGX(srw, b & 32 ? 0 : s >> (b & 31))
OP(sraw)   { const int32_t s = (int32_t)c->r[RD]; const uint32_t n = c->r[RB] & 63; const uint32_t v = n > 31 ? (uint32_t)(s >> 31) : (uint32_t)(s >> n);
             c->ca = s < 0 && (n > 31 || (n && ((uint32_t)s << (32 - n)))); c->r[RA] = v; rc0(c, op, v); }
OP(srawi)  { const int32_t s = (int32_t)c->r[RD]; const uint32_t n = RB; c->ca = s < 0 && n && ((uint32_t)s << (32 - n)); c->r[RA] = (uint32_t)(s >> n); rc0(c, op, c->r[RA]); }
OP(rlwinm) { c->r[RA] = rotl(c->r[RD], RB) & mbme(RCF, (op >> 1) & 31); rc0(c, op, c->r[RA]); }
OP(rlwnm)  { c->r[RA] = rotl(c->r[RD], c->r[RB] & 31) & mbme(RCF, (op >> 1) & 31); rc0(c, op, c->r[RA]); }
OP(rlwimi) { const uint32_t m = mbme(RCF, (op >> 1) & 31); c->r[RA] = (c->r[RA] & ~m) | (rotl(c->r[RD], RB) & m); rc0(c, op, c->r[RA]); }

/* condition register, special registers */
#define CRB(n) ((c->cr[(n) >> 2] >> (3 - ((n) & 3))) & 1)
#define CROP(name, E) OP(name) { const uint32_t a = CRB(RA), b = CRB(RB), v = (E) & 1; const int s = 3 - (RD & 3); c->cr[RD >> 2] = (uint8_t)((c->cr[RD >> 2] & ~(1 << s)) | v << s); }
CROP(crand, a & b) CROP(cror, a | b) CROP(crxor, a ^ b) CROP(crnand, ~(a & b)) CROP(crnor, ~(a | b)) CROP(creqv, ~(a ^ b)) CROP(crandc, a & ~b) CROP(crorc, a | ~b)
OP(mcrf)   { c->cr[RD >> 2] = c->cr[RA >> 2]; }
OP(mcrxr)  { c->cr[RD >> 2] = (uint8_t)(c->so << 3 | c->ov << 2 | c->ca << 1); c->so = c->ov = c->ca = 0; }
OP(mfcr)   { c->r[RD] = get_cr(c); }
OP(mtcrf)  { const uint32_t v = c->r[RD]; for (int i = 0; i < 8; i++) if (op & (0x80000u >> i)) c->cr[i] = (v >> (28 - 4 * i)) & 15; }
OP(mfspr)  { const int n = SPRN; c->r[RD] = n == SPR_LR ? c->lr : n == SPR_CTR ? c->ctr : ppc_mfspr(c, n); }
OP(mtspr)  { const int n = SPRN; if (n == SPR_LR) c->lr = c->r[RD]; else if (n == SPR_CTR) c->ctr = c->r[RD]; else ppc_mtspr(c, n, c->r[RD]); }
OP(mftb)   { c->r[RD] = ppc_mfspr(c, SPRN); }
OP(mfmsr)  { c->r[RD] = c->msr; }
OP(mtmsr)  { ppc_set_msr(c, c->r[RD]); }
OP(wrtee)  { ppc_set_msr(c, (c->msr & ~MSR_EE) | (c->r[RD] & MSR_EE)); }
OP(wrteei) { ppc_set_msr(c, (c->msr & ~MSR_EE) | (op & MSR_EE)); }
OP(mfsr)   { c->r[RD] = c->sr[RA & 15]; }
OP(mfsrin) { c->r[RD] = c->sr[c->r[RB] >> 28]; }
OP(mtsr)   { c->sr[RA & 15] = c->r[RD]; c->map_dirty = true; }
OP(mtsrin) { c->sr[c->r[RB] >> 28] = c->r[RD]; c->map_dirty = true; }
OP(mfdcr)  { c->r[RD] = c->mfdcr ? c->mfdcr(c, SPRN) : 0; }
OP(mtdcr)  { if (c->mtdcr) c->mtdcr(c, SPRN, c->r[RD]); }
OP(nop)    { (void)c; (void)op; }
OP(tlb)    { (void)op; c->map_dirty = true; }
OP(dcbst)  { if (c->dcbst) c->dcbst(c, EA_X); }
OP(icbi)   { ppc_code_changed(c, EA_X); }
OP(dcbz)   { const uint32_t n = c->model == CPU_403 ? 16 : 32, a = EA_X & ~(n - 1); for (uint32_t i = 0; i < n; i += 8) ST64(c, a + i, 0); }

/* loads and stores */
#define LOADS(n, E)  OP(n) { const uint32_t a = EA_D; c->r[RD] = (E); }  OP(n##u) { const uint32_t a = EA_DU; const uint32_t v = (E); c->r[RA] = a; c->r[RD] = v; } \
                     OP(n##x) { const uint32_t a = EA_X; c->r[RD] = (E); } OP(n##ux) { const uint32_t a = EA_XU; const uint32_t v = (E); c->r[RA] = a; c->r[RD] = v; }
LOADS(lwz, LD32(c, a)) LOADS(lbz, LD8(c, a)) LOADS(lhz, LD16(c, a)) LOADS(lha, (uint32_t)(int32_t)(int16_t)LD16(c, a))
#define STORES(n, F) OP(n) { F(c, EA_D, c->r[RD]); } OP(n##u) { const uint32_t a = EA_DU; F(c, a, c->r[RD]); c->r[RA] = a; } \
                     OP(n##x) { F(c, EA_X, c->r[RD]); } OP(n##ux) { const uint32_t a = EA_XU; F(c, a, c->r[RD]); c->r[RA] = a; }
STORES(stw, ST32) STORES(stb, ST8) STORES(sth, ST16)
OP(lwbrx)  { c->r[RD] = __builtin_bswap32(LD32(c, EA_X)); }
OP(lhbrx)  { c->r[RD] = __builtin_bswap16((uint16_t)LD16(c, EA_X)); }
OP(stwbrx) { ST32(c, EA_X, __builtin_bswap32(c->r[RD])); }
OP(sthbrx) { ST16(c, EA_X, __builtin_bswap16((uint16_t)c->r[RD])); }
OP(lmw)    { uint32_t a = EA_D; for (uint32_t i = RD; i < 32; i++, a += 4) c->r[i] = LD32(c, a); }
OP(stmw)   { uint32_t a = EA_D; for (uint32_t i = RD; i < 32; i++, a += 4) ST32(c, a, c->r[i]); }
AINL void lsw(Cpu *c, uint32_t a, uint32_t n, uint32_t r) { for (uint32_t i = 0; i < n; i++) { if (!(i & 3)) c->r[(r + (i >> 2)) & 31] = 0; c->r[(r + (i >> 2)) & 31] |= LD8(c, a + i) << (24 - 8 * (i & 3)); } }
AINL void stsw(Cpu *c, uint32_t a, uint32_t n, uint32_t r) { for (uint32_t i = 0; i < n; i++) ST8(c, a + i, c->r[(r + (i >> 2)) & 31] >> (24 - 8 * (i & 3))); }
OP(lswi)   { lsw(c, RA ? c->r[RA] : 0, RB ? RB : 32, RD); }
OP(stswi)  { stsw(c, RA ? c->r[RA] : 0, RB ? RB : 32, RD); }
OP(lswx)   { lsw(c, EA_X, c->bc, RD); }
OP(stswx)  { stsw(c, EA_X, c->bc, RD); }
OP(lwarx)  { const uint32_t a = EA_X; c->r[RD] = LD32(c, a); c->reserve = a; c->reserved = true; }
OP(stwcxr) { const uint32_t a = EA_X; const bool ok = c->reserved && c->reserve == a; if (ok) ST32(c, a, c->r[RD]); c->reserved = false; c->cr[0] = (ok ? 2 : 0) | c->so; }

/* floating point */
#define FD c->f[RD]
#define FA c->f[RA]
#define FB c->f[RB]
#define FC c->f[RCF]
#define LDFS(a) ((double)bits_f(LD32(c, a)))
#define STFS(a) ST32(c, a, f_bits((float)FD))
OP(lfs)  { FD = LDFS(EA_D); } OP(lfsu) { const uint32_t a = EA_DU; FD = LDFS(a); c->r[RA] = a; } OP(lfsx) { FD = LDFS(EA_X); } OP(lfsux) { const uint32_t a = EA_XU; FD = LDFS(a); c->r[RA] = a; }
OP(lfd)  { FD = bits_d(LD64(c, EA_D)); } OP(lfdu) { const uint32_t a = EA_DU; FD = bits_d(LD64(c, a)); c->r[RA] = a; } OP(lfdx) { FD = bits_d(LD64(c, EA_X)); } OP(lfdux) { const uint32_t a = EA_XU; FD = bits_d(LD64(c, a)); c->r[RA] = a; }
OP(stfs) { STFS(EA_D); } OP(stfsu) { const uint32_t a = EA_DU; STFS(a); c->r[RA] = a; } OP(stfsx) { STFS(EA_X); } OP(stfsux) { const uint32_t a = EA_XU; STFS(a); c->r[RA] = a; }
OP(stfd) { ST64(c, EA_D, d_bits(FD)); } OP(stfdu) { const uint32_t a = EA_DU; ST64(c, a, d_bits(FD)); c->r[RA] = a; } OP(stfdx) { ST64(c, EA_X, d_bits(FD)); } OP(stfdux) { const uint32_t a = EA_XU; ST64(c, a, d_bits(FD)); c->r[RA] = a; }
OP(stfiwx) { ST32(c, EA_X, (uint32_t)d_bits(FD)); }
AINL void rc1(Cpu *c, uint32_t op) { if (RCBIT) c->cr[1] = c->fpscr >> 28; }
#define FOP(n, E) OP(n) { FD = (E); rc1(c, op); } OP(n##s) { FD = (double)(float)(E); rc1(c, op); }
FOP(fadd, FA + FB) FOP(fsub, FA - FB) FOP(fmul, FA * FC) FOP(fdiv, FA / FB) FOP(fsqrt, sqrt(FB))
FOP(fmadd, FA * FC + FB) FOP(fmsub, FA * FC - FB) FOP(fnmadd, -(FA * FC + FB)) FOP(fnmsub, -(FA * FC - FB))
OP(fres)    { FD = (double)(float)(1.0 / FB); rc1(c, op); }
OP(frsqrte) { FD = 1.0 / sqrt(FB); rc1(c, op); }
OP(fsel)    { FD = FA >= 0.0 ? FC : FB; rc1(c, op); }
OP(frsp)    { FD = (double)(float)FB; rc1(c, op); }
OP(fmr)     { FD = FB; rc1(c, op); }
OP(fneg)    { FD = bits_d(d_bits(FB) ^ 0x8000000000000000ull); rc1(c, op); }
OP(fabs)    { FD = bits_d(d_bits(FB) & ~0x8000000000000000ull); rc1(c, op); }
OP(fnabs)   { FD = bits_d(d_bits(FB) | 0x8000000000000000ull); rc1(c, op); }
AINL uint32_t f_toint(double v) { return v >= 2147483647.0 ? 0x7fffffffu : v > -2147483648.0 ? (uint32_t)(int32_t)v : 0x80000000u; }    /* NaN: 0x80000000 */
OP(fctiwz)  { FD = bits_d(0xfff8000000000000ull | f_toint(FB)); rc1(c, op); }
OP(fctiw)   { const int m = c->fpscr & 3; const double v = FB; FD = bits_d(0xfff8000000000000ull | f_toint(m == 0 ? nearbyint(v) : m == 1 ? trunc(v) : m == 2 ? ceil(v) : floor(v))); rc1(c, op); }
OP(fcmp)    { const double a = FA, b = FB; const uint8_t v = a < b ? 8 : a > b ? 4 : a == b ? 2 : 1; c->cr[RD >> 2] = v; c->fpscr = (c->fpscr & ~0xf000u) | v << 12; }
OP(mffs)    { FD = bits_d(0xfff8000000000000ull | c->fpscr); rc1(c, op); }
OP(mtfsf)   { const uint32_t v = (uint32_t)d_bits(FB); uint32_t m = 0; for (int i = 0; i < 8; i++) if (op & (0x1000000u >> i)) m |= 0xf0000000u >> (4 * i); c->fpscr = (c->fpscr & ~m) | (v & m); rc1(c, op); }
OP(mtfsfi)  { const int s = 28 - 4 * (RD >> 2); c->fpscr = (c->fpscr & ~(15u << s)) | ((op >> 12) & 15) << s; rc1(c, op); }
OP(mtfsb0)  { c->fpscr &= ~(0x80000000u >> RD); rc1(c, op); }
OP(mtfsb1)  { c->fpscr |= 0x80000000u >> RD; rc1(c, op); }
OP(mcrfs)   { c->cr[RD >> 2] = (c->fpscr >> (28 - 4 * (RA >> 2))) & 15; }

/* the condition of bc / bclr / bcctr; counts CTR down where the form says so */
AINL bool br_cond(Cpu *c, uint32_t op) { const uint32_t bo = RD; bool ok = true;
    if (!(bo & 4)) { c->ctr--; ok = (c->ctr != 0) != ((bo & 2) != 0); }
    if (!(bo & 16)) ok = ok && CRB(RA) == ((bo >> 3) & 1);
    return ok; }
AINL bool trap_cond(uint32_t to, uint32_t a, uint32_t b) { return ((to & 16) && (int32_t)a < (int32_t)b) || ((to & 8) && (int32_t)a > (int32_t)b) || ((to & 4) && a == b) || ((to & 2) && a < b) || ((to & 1) && a > b); }
#endif
