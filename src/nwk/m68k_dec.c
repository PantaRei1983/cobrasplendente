/* m68k_dec.c -- see m68k_dec.h */
#include "m68k_dec.h"
#include <string.h>

#define X(n, r, w) #n,
const char *const k_name[] = { K_PLAIN(X) };
#undef X
#define X(n, r, w) r,
const uint8_t k_reads[] = { K_PLAIN(X) };
#undef X
#define X(n, r, w) w,
const uint8_t k_writes[] = { K_PLAIN(X) };
#undef X

typedef struct { Ins *i; uint32_t p; Rd16 rd; bool bad; } D;
static uint32_t w16(D *d) { const uint32_t v = d->rd(d->p); d->p += 2; return v; }
static uint32_t w32(D *d) { const uint32_t h = w16(d); return h << 16 | w16(d); }
static uint32_t s16(uint32_t v) { return (uint32_t)(int16_t)v; }

/* what: which modes may be there. 1 Dn, 2 An, 4 memory that can be changed, 8 d(PC), 16 an immediate, 32 (An)+, 64 -(An) */
enum { DN = 1, AN = 2, MEM = 4, PCR = 8, IM = 16, INC = 32, DEC = 64, MEMALL = MEM | INC | DEC, DATA_ALT = DN | MEMALL, ALT = DATA_ALT | AN, DATA = DATA_ALT | PCR | IM, ALL = ALT | PCR | IM, CONTROL = MEM | PCR };
static void indexed(D *d, Ea *e, uint32_t base, bool pc)
{
    const uint32_t x = w16(d);
    e->mode = E_INDEX; e->based = !pc; e->pc = pc; e->indexed = true; e->x = (uint8_t)(x >> 12); e->l = x >> 11 & 1; e->scale = x >> 9 & 3; e->ind = 0; e->outer = 0;
    if (!(x & 0x100)) { e->v = base + (uint32_t)(int32_t)(int8_t)x; return; }
    const bool nobase = x & 0x80; e->indexed = !(x & 0x40);
    const int bd = x >> 4 & 3, is = x & 7;
    if (nobase) { e->based = false; base = 0; }
    e->v = base + (bd == 2 ? s16(w16(d)) : bd == 3 ? w32(d) : 0);
    if (x & 8 || !bd) d->bad = true;
    if (is) {
        if (is == 4 || (!e->indexed && is > 3)) d->bad = true;
        e->ind = is > 4 ? 1 : 2;                                               /* the index is added after the memory access, or before */
        e->outer = (is & 3) == 2 ? s16(w16(d)) : (is & 3) == 3 ? w32(d) : 0;
    }
}
static void ea(D *d, Ea *e, int mode, int reg, int z, int what)
{
    memset(e, 0, sizeof *e); e->reg = (uint8_t)reg;
    int need = MEM;
    switch (mode) {
    case 0: e->mode = E_D; need = DN; break;
    case 1: e->mode = E_A; need = AN; if (z == 1) d->bad = true; break;
    case 2: e->mode = E_IND; break;
    case 3: e->mode = E_INC; need = INC; break;
    case 4: e->mode = E_DEC; need = DEC; break;
    case 5: e->mode = E_DISP; e->v = s16(w16(d)); break;
    case 6: indexed(d, e, 0, false); break;
    default:
        if (reg == 0) { e->mode = E_ABS; e->v = s16(w16(d)); }
        else if (reg == 1) { e->mode = E_ABS; e->v = w32(d); }
        else if (reg == 2) { const uint32_t b = d->p; e->mode = E_ABS; e->v = b + s16(w16(d)); need = PCR; }
        else if (reg == 3) { indexed(d, e, d->p, true); need = PCR; }
        else if (reg == 4) { e->mode = E_IMM; e->v = z == 4 ? w32(d) : z == 2 ? w16(d) : w16(d) & 0xff; need = IM; }
        else d->bad = true;
    }
    if (!(what & need)) d->bad = true;
}
static void reg(Ea *e, int mode, int r) { memset(e, 0, sizeof *e); e->mode = (uint8_t)mode; e->reg = (uint8_t)r; }
static void imm(Ea *e, uint32_t v) { memset(e, 0, sizeof *e); e->mode = E_IMM; e->v = v; }

static bool decode(D *d)
{
    Ins *i = d->i;
    const uint32_t op = w16(d);
    const int m = op >> 3 & 7, r = op & 7, r9 = op >> 9 & 7, zz = op >> 6 & 3, z = zz == 0 ? 1 : zz == 1 ? 2 : 4;
    i->op = (uint16_t)op;
#define K(k, s) (i->kind = (k), i->size = (uint8_t)(s))
    switch (op >> 12) {
    case 0:
        if (op & 0x100) {
            if (m == 1) { K(K_MOVEP, op & 0x40 ? 4 : 2); i->ext = (uint16_t)w16(d); return true; }
            static const uint8_t k[4] = { K_btst, K_bchg, K_bclr, K_bset };
            K(k[zz], m == 0 ? 4 : 1); reg(&i->src, E_D, r9); ea(d, &i->dst, m, r, 1, zz ? DATA_ALT : DATA); return true;
        }
        if (r9 == 4) {
            static const uint8_t k[4] = { K_btst, K_bchg, K_bclr, K_bset };
            K(k[zz], m == 0 ? 4 : 1); imm(&i->src, w16(d) & 0xff); ea(d, &i->dst, m, r, 1, zz ? DATA_ALT : DATA_ALT | PCR); return true;
        }
        if (r9 == 7) return false;                                             /* moves */
        if (zz == 3) {
            if (r9 >= 5) {                                                     /* cas, cas2 */
                const int s = r9 == 5 ? 1 : r9 == 6 ? 2 : 4;
                if ((op & 63) == 60) { K(K_CAS2, s); i->ext = (uint16_t)w16(d); i->ext2 = (uint16_t)w16(d); return s > 1; }
                K(K_CAS, s); i->ext = (uint16_t)w16(d); ea(d, &i->dst, m, r, s, MEMALL); return true;
            }
            if (r9 == 3) return false;                                         /* rtm, callm */
            K(K_CHK2, r9 == 0 ? 1 : r9 == 1 ? 2 : 4); i->ext = (uint16_t)w16(d); ea(d, &i->src, m, r, i->size, CONTROL); return true;
        }
        {
            static const uint8_t k[8] = { K_or, K_and, K_sub, K_add, 0, K_eor, K_cmp, 0 };
            K(k[r9], z);
            if ((op & 63) == 60 && (r9 == 0 || r9 == 1 || r9 == 5)) {
                if (z == 4) return false;
                i->kind = z == 1 ? K_LOGIC_CCR : K_LOGIC_SR; i->cc = k[r9]; i->ext = (uint16_t)w16(d); return true;
            }
            imm(&i->src, z == 4 ? w32(d) : z == 2 ? w16(d) : w16(d) & 0xff);
            ea(d, &i->dst, m, r, z, r9 == 6 ? DATA_ALT | PCR : DATA_ALT); return true;
        }
    case 1: case 2: case 3: {
        const int s = op >> 12 == 1 ? 1 : op >> 12 == 2 ? 4 : 2, dm = op >> 6 & 7;
        K(dm == 1 ? K_movea : K_move, s); ea(d, &i->src, m, r, s, ALL);
        if (dm == 1) { if (s == 1) return false; reg(&i->dst, E_A, r9); } else ea(d, &i->dst, dm, r9, s, DATA_ALT);
        return true; }
    case 4:
        if (op & 0x100) {
            if (zz == 3) { if (m == 0 && r9 == 4) { K(K_extb, 4); reg(&i->dst, E_D, r); return true; } K(K_LEA, 4); ea(d, &i->src, m, r, 4, CONTROL); reg(&i->dst, E_A, r9); return true; }
            if (zz == 1 || zz == 0) return false;
            K(K_CHK, op & 0x80 ? 2 : 4); ea(d, &i->src, m, r, i->size, DATA); i->cc = (uint8_t)r9; return true;
        }
        switch (op >> 8 & 15) {
        case 0: if (zz == 3) { K(K_FROM_SR, 2); ea(d, &i->dst, m, r, 2, DATA_ALT); return true; } K(K_negx, z); ea(d, &i->dst, m, r, z, DATA_ALT); return true;
        case 2: if (zz == 3) { K(K_FROM_CCR, 2); ea(d, &i->dst, m, r, 2, DATA_ALT); return true; } K(K_clr, z); ea(d, &i->dst, m, r, z, DATA_ALT); return true;
        case 4: if (zz == 3) { K(K_TO_CCR, 2); ea(d, &i->src, m, r, 2, DATA); return true; } K(K_neg, z); ea(d, &i->dst, m, r, z, DATA_ALT); return true;
        case 6: if (zz == 3) { K(K_TO_SR, 2); ea(d, &i->src, m, r, 2, DATA); return true; } K(K_not, z); ea(d, &i->dst, m, r, z, DATA_ALT); return true;
        case 8:
            if (zz == 0) { if (m == 1) { K(K_LINK, 4); i->ext = (uint16_t)r; imm(&i->src, w32(d)); reg(&i->dst, E_A, r); return true; } K(K_nbcd, 1); ea(d, &i->dst, m, r, 1, DATA_ALT); return true; }
            if (zz == 1) { if (m == 0) { K(K_swap, 4); reg(&i->dst, E_D, r); return true; } if (m == 1) { K(K_BKPT, 2); return true; } K(K_PEA, 4); ea(d, &i->src, m, r, 4, CONTROL); return true; }
            if (m == 0) { K(K_ext, zz == 2 ? 2 : 4); reg(&i->dst, E_D, r); return true; }
            K(K_MOVEM_OUT, zz == 2 ? 2 : 4); i->ext = (uint16_t)w16(d); ea(d, &i->dst, m, r, i->size, MEM | DEC); return true;
        case 10:
            if (op == 0x4afc) return false;
            if (zz == 3) { K(K_tas, 1); ea(d, &i->dst, m, r, 1, DATA_ALT); return true; }
            K(K_tst, z); ea(d, &i->dst, m, r, z, ALL); return true;
        case 12:
            if (zz < 2) { K(zz ? K_DIVL : K_MULL, 4); i->ext = (uint16_t)w16(d); ea(d, &i->src, m, r, 4, DATA); return true; }
            K(K_MOVEM_IN, zz == 2 ? 2 : 4); i->ext = (uint16_t)w16(d); ea(d, &i->src, m, r, i->size, CONTROL | INC); return true;
        case 14:
            if (zz == 2) { K(K_JSR, 4); ea(d, &i->src, m, r, 4, CONTROL); return true; }
            if (zz == 3) { K(K_JMP, 4); ea(d, &i->src, m, r, 4, CONTROL); return true; }
            if (zz == 0) return false;
            switch (m) {
            case 0: case 1: K(K_TRAP, 2); i->ext = op & 15; return true;
            case 2: K(K_LINK, 2); imm(&i->src, s16(w16(d))); reg(&i->dst, E_A, r); return true;
            case 3: K(K_UNLK, 4); reg(&i->dst, E_A, r); return true;
            case 4: case 5: K(K_USP, 4); return true;
            case 6:
                switch (r) {
                case 0: K(K_RESET, 2); return true;
                case 1: K(K_NOP, 2); return true;
                case 2: K(K_STOP, 2); i->ext = (uint16_t)w16(d); return true;
                case 3: K(K_RTE, 2); return true;
                case 4: K(K_RTD, 2); i->ext = (uint16_t)w16(d); return true;
                case 5: K(K_RTS, 2); return true;
                case 6: K(K_TRAPV, 2); return true;
                default: K(K_RTR, 2); return true;
                }
            default: if (r == 2 || r == 3) { K(K_MOVEC, 4); i->ext = (uint16_t)w16(d); return true; } return false;
            }
        }
        return false;
    case 5:
        if (zz == 3) {
            i->cc = op >> 8 & 15;
            if (m == 1) { const uint32_t b = d->p; K(K_DBCC, 2); i->to = b + s16(w16(d)); return true; }
            if (m == 7 && r >= 2 && r <= 4) { K(K_TRAPCC, 2); if (r == 2) w16(d); if (r == 3) w32(d); return true; }
            K(K_SCC, 1); ea(d, &i->dst, m, r, 1, DATA_ALT); return true;
        }
        if (m == 1) { if (z == 1) return false; K(op & 0x100 ? K_suba : K_adda, 4); }
        else K(op & 0x100 ? K_sub : K_add, z);
        imm(&i->src, r9 ? (uint32_t)r9 : 8); ea(d, &i->dst, m, r, z, ALT); return true;
    case 6: {
        const uint32_t b = d->p; const int8_t s = (int8_t)op;
        i->cc = op >> 8 & 15; K(i->cc == 1 ? K_BSR : K_BCC, 2);
        i->to = b + (s == 0 ? s16(w16(d)) : s == -1 ? w32(d) : (uint32_t)(int32_t)s); return true; }
    case 7: if (op & 0x100) return false; K(K_move, 4); imm(&i->src, (uint32_t)(int32_t)(int8_t)op); reg(&i->dst, E_D, r9); return true;
    case 8: case 12:
        if (zz == 3) {
            if (op >> 12 == 8) { K(op & 0x100 ? K_DIVS : K_DIVU, 2); ea(d, &i->src, m, r, 2, DATA); i->cc = (uint8_t)r9; return true; }
            K(op & 0x100 ? K_muls : K_mulu, 4); ea(d, &i->src, m, r, 2, DATA); reg(&i->dst, E_D, r9); return true;
        }
        if (op & 0x100 && m < 2) {
            if (zz == 0) { K(op >> 12 == 8 ? K_sbcd : K_abcd, 1); reg(&i->src, m ? E_DEC : E_D, r); reg(&i->dst, m ? E_DEC : E_D, r9); return true; }
            if (op >> 12 == 8) { if (zz == 3) return false; K(zz == 1 ? K_PACK : K_UNPK, 2); i->ext = (uint16_t)w16(d); return true; }
            K(K_EXG, 4);
            if (zz == 1) { reg(&i->src, m ? E_A : E_D, r9); reg(&i->dst, m ? E_A : E_D, r); return true; }
            if (zz == 2 && m == 1) { reg(&i->src, E_D, r9); reg(&i->dst, E_A, r); return true; }
            return false;
        }
        K(op >> 12 == 8 ? K_or : K_and, z);
        if (op & 0x100) { reg(&i->src, E_D, r9); ea(d, &i->dst, m, r, z, MEMALL); } else { ea(d, &i->src, m, r, z, DATA); reg(&i->dst, E_D, r9); }
        return true;
    case 9: case 13: {
        const bool sub = op >> 12 == 9;
        if (zz == 3) { K(sub ? K_suba : K_adda, op & 0x100 ? 4 : 2); ea(d, &i->src, m, r, i->size, ALL); reg(&i->dst, E_A, r9); return true; }
        if (op & 0x100 && m < 2) { K(sub ? K_subx : K_addx, z); reg(&i->src, m ? E_DEC : E_D, r); reg(&i->dst, m ? E_DEC : E_D, r9); return true; }
        K(sub ? K_sub : K_add, z);
        if (op & 0x100) { reg(&i->src, E_D, r9); ea(d, &i->dst, m, r, z, MEMALL); } else { ea(d, &i->src, m, r, z, ALL); reg(&i->dst, E_D, r9); }
        return true; }
    case 11:
        if (zz == 3) { K(K_cmpa, op & 0x100 ? 4 : 2); ea(d, &i->src, m, r, i->size, ALL); reg(&i->dst, E_A, r9); return true; }
        if (op & 0x100) {
            if (m == 1) { K(K_cmp, z); reg(&i->src, E_INC, r); reg(&i->dst, E_INC, r9); return true; }
            K(K_eor, z); reg(&i->src, E_D, r9); ea(d, &i->dst, m, r, z, DATA_ALT); return true;
        }
        K(K_cmp, z); ea(d, &i->src, m, r, z, ALL); reg(&i->dst, E_D, r9); return true;
    case 14: {
        static const uint8_t right[4] = { K_asr, K_lsr, K_roxr, K_ror }, left[4] = { K_asl, K_lsl, K_roxl, K_rol };
        const uint8_t *k = op & 0x100 ? left : right;
        if (zz == 3) {
            if (op & 0x800) {                                                  /* bit fields */
                K(K_BF, 4); i->cc = op >> 8 & 7; i->ext = (uint16_t)w16(d);
                ea(d, &i->dst, m, r, 4, i->cc == 0 || i->cc == 1 || i->cc == 3 || i->cc == 5 ? DN | CONTROL : DN | MEM); return true;
            }
            K(k[r9], 2); imm(&i->src, 1); ea(d, &i->dst, m, r, 2, MEMALL); return true;
        }
        K(k[m & 3], z); if (op & 0x20) reg(&i->src, E_D, r9); else imm(&i->src, r9 ? (uint32_t)r9 : 8); reg(&i->dst, E_D, r); return true; }
    }
    return false;
#undef K
}

void m68k_decode(Ins *i, uint32_t at, Rd16 rd)
{
    memset(i, 0, sizeof *i); i->at = at;
    D d = { i, at, rd, false };
    if (!decode(&d) || d.bad) { const uint16_t op = i->op; memset(i, 0, sizeof *i); i->at = at; i->op = op; i->kind = K_ILLEGAL; i->size = 2; i->len = 2; return; }
    i->len = (uint8_t)(d.p - at);
}
