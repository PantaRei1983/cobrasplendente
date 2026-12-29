/* m68k.c -- the 68020 interpreter: what the translated program does not hold, and its rarer instructions. See m68k.h */
#include "m68k.h"
#include "m68k_dec.h"
#include <string.h>

uint32_t m68k_sr(const M68k *c) { return c->t << 14 | c->s << 13 | c->m << 12 | c->ipl << 8 | c->x << 4 | c->n << 3 | c->z << 2 | c->v << 1 | c->c; }
static void set_ccr(M68k *c, uint32_t v) { c->x = v >> 4 & 1; c->n = v >> 3 & 1; c->z = v >> 2 & 1; c->v = v >> 1 & 1; c->c = v & 1; }
void m68k_set_sr(M68k *c, uint32_t sr)                                         /* another stack pointer, when the mode changes */
{
    *(c->s ? c->m ? &c->msp : &c->isp : &c->usp) = c->a[7];
    set_ccr(c, sr); c->t = sr >> 14 & 3; c->s = sr >> 13 & 1; c->m = sr >> 12 & 1; c->ipl = sr >> 8 & 7;
    c->a[7] = c->s ? c->m ? c->msp : c->isp : c->usp;
}
uint32_t m68k_exception(M68k *c, int vector, uint32_t back, uint32_t at)
{
    if (c->old) { const uint32_t was = m68k_sr(c); m68k_set_sr(c, (was | 0x2000) & 0x3fff); push32(c, back); c->a[7] -= 2; m68k_wr16(c->a[7], was); return m68k_rd32(4 * (uint32_t)vector); }
    const uint32_t sr = m68k_sr(c); const bool six = vector == 5 || vector == 6 || vector == 7;
    m68k_set_sr(c, (sr | 0x2000) & 0x3fff);
    if (six) push32(c, at);                                                    /* the frame with the instruction's own address */
    c->a[7] -= 2; m68k_wr16(c->a[7], (six ? 0x2000u : 0) | (uint32_t)vector * 4);
    push32(c, back);
    c->a[7] -= 2; m68k_wr16(c->a[7], sr);
    return m68k_rd32(c->vbr + 4 * (uint32_t)vector);
}

uint32_t bf_mem_get(uint32_t ea, int32_t off, uint32_t w)
{
    const uint32_t a = ea + (uint32_t)(off >> 3), bit = (uint32_t)off & 7, n = (bit + w + 7) >> 3; uint64_t v = 0;
    for (uint32_t i = 0; i < n; i++) v = v << 8 | m68k_rd8(a + i);
    return (uint32_t)(v >> (n * 8 - bit - w)) & bf_mask(w);
}
void bf_mem_put(uint32_t ea, int32_t off, uint32_t w, uint32_t f)
{
    const uint32_t a = ea + (uint32_t)(off >> 3), bit = (uint32_t)off & 7, n = (bit + w + 7) >> 3, sh = n * 8 - bit - w; uint64_t v = 0;
    for (uint32_t i = 0; i < n; i++) v = v << 8 | m68k_rd8(a + i);
    const uint64_t m = (uint64_t)bf_mask(w) << sh; v = (v & ~m) | ((uint64_t)f << sh & m);
    for (uint32_t i = 0; i < n; i++) m68k_wr8(a + i, (uint32_t)(v >> ((n - 1 - i) * 8)) & 0xff);
}

static uint32_t address(M68k *c, const Ea *e, int z)                           /* also moves the register of (An)+ and -(An) */
{
    const uint32_t by = z == 1 && e->reg == 7 ? 2 : (uint32_t)z;
    switch (e->mode) {
    case E_IND: return c->a[e->reg];
    case E_INC: { const uint32_t a = c->a[e->reg]; c->a[e->reg] += by; return a; }
    case E_DEC: return c->a[e->reg] -= by;
    case E_DISP: return c->a[e->reg] + e->v;
    case E_ABS: return e->v;
    default: {
        uint32_t a = e->v + (e->based ? c->a[e->reg] : 0); const uint32_t x = e->indexed ? idx(c, e->x, e->l, e->scale) : 0;
        if (!e->ind) return a + x;
        a = m68k_rd32(e->ind == 2 ? a + x : a) + e->outer;
        return e->ind == 1 ? a + x : a; }
    }
}
static uint32_t load(M68k *c, const Ea *e, int z, uint32_t *at)
{
    if (e->mode == E_D) return c->d[e->reg] & mask_of(z);
    if (e->mode == E_A) return c->a[e->reg] & mask_of(z);
    if (e->mode == E_IMM) return e->v & mask_of(z);
    return rdz(*at = address(c, e, z), z);
}

static uint32_t plain(M68k *c, int k, int z, uint32_t s, uint32_t d)
{
    switch (k) {
#define X(n, r, w) case K_##n: return op_##n(c, z, s, d);
    K_PLAIN(X)
#undef X
    }
    return d;
}
static uint32_t *control(M68k *c, uint32_t n)
{
    switch (n) {
    case 0: return &c->sfc; case 1: return &c->dfc; case 2: return &c->cacr; case 0x800: return &c->usp; case 0x801: return &c->vbr; case 0x802: return &c->caar;
    case 0x803: return c->s && c->m ? &c->a[7] : &c->msp; case 0x804: return c->s && !c->m ? &c->a[7] : &c->isp;
    }
    return NULL;
}
static uint32_t *any(M68k *c, uint32_t r) { return r < 8 ? &c->d[r] : &c->a[r - 8]; }

/* decoded instructions of the program ROM are kept */
static Ins own_room[M68K_KEPT], *kept = own_room; static uint32_t kept_rom = 0x200000;
void m68k_keep(Ins *room, uint32_t rom) { kept = room; kept_rom = rom; }

uint32_t m68k_step(M68k *c, uint32_t pc)
{
    Ins one, *i = &one;
    if (pc < kept_rom) { i = &kept[pc >> 1 & (M68K_KEPT - 1)]; if (i->at != pc || !i->len) m68k_decode(i, pc, m68k_rd16); }
    else m68k_decode(i, pc, m68k_rd16);
    const uint32_t next = pc + i->len, ext = i->ext; const int z = i->size; uint32_t at = 0, x = 0;
    c->pc = pc; c->left--;
    if (i->kind < K_NPLAIN) {
        const int k = i->kind;
        const uint32_t s = i->src.mode ? load(c, &i->src, k == K_mulu || k == K_muls ? 2 : z, &x) : 0;
        if (i->dst.mode == E_A) { c->a[i->dst.reg] = k == K_cmpa ? (plain(c, k, z, s, c->a[i->dst.reg]), c->a[i->dst.reg]) : plain(c, k, z, s, c->a[i->dst.reg]); return next; }
        if (i->dst.mode == E_D) {
            uint32_t *r = &c->d[i->dst.reg]; const uint32_t v = plain(c, k, z, s, *r);
            if (k_writes[k]) put(r, z, v);
            return next;
        }
        if (i->dst.mode == E_IMM) { plain(c, k, z, s, i->dst.v); return next; }
        at = address(c, &i->dst, z);
        const uint32_t v = plain(c, k, z, s, k_reads[k] ? rdz(at, z) : 0);
        if (k_writes[k]) wrz(at, z, v);
        return next;
    }
    switch (i->kind) {
    case K_BCC: if (!cond(c, i->cc)) return next; if (i->to <= pc) m68k_poll(c, i->to); return i->to;
    case K_BSR: push32(c, next); m68k_poll(c, i->to); return i->to;
    case K_DBCC: {
        if (cond(c, i->cc)) return next;
        uint32_t *r = &c->d[i->op & 7]; const uint32_t v = (*r - 1) & 0xffff; put(r, 2, v);
        if (v == 0xffff) return next;
        if (i->to <= pc) m68k_poll(c, i->to);
        return i->to; }
    case K_SCC: { const uint32_t v = cond(c, i->cc) ? 0xff : 0; if (i->dst.mode == E_D) put(&c->d[i->dst.reg], 1, v); else { at = address(c, &i->dst, 1); m68k_wr8(at, v); } return next; }
    case K_JMP: { const uint32_t t = address(c, &i->src, 4); if (t <= pc) m68k_poll(c, t); return t; }
    case K_JSR: { const uint32_t t = address(c, &i->src, 4); push32(c, next); m68k_poll(c, t); return t; }
    case K_RTS: return pop32(c);
    case K_RTD: { const uint32_t t = pop32(c); c->a[7] += (uint32_t)(int16_t)ext; return t; }
    case K_RTR: { set_ccr(c, m68k_rd16(c->a[7])); c->a[7] += 2; return pop32(c); }
    case K_RTE: {
        const uint32_t sr = m68k_rd16(c->a[7]), t = m68k_rd32(c->a[7] + 2), f = c->old ? 0 : m68k_rd16(c->a[7] + 6) >> 12;
        if (c->old) c->a[7] += 6; else c->a[7] += f == 2 ? 12 : f == 9 ? 20 : 8; m68k_set_sr(c, sr);
        extern void m68k_returned(M68k *); m68k_returned(c); return t; }
    case K_LEA: c->a[i->dst.reg] = address(c, &i->src, 4); return next;
    case K_PEA: push32(c, address(c, &i->src, 4)); return next;
    case K_LINK: { const uint32_t v = c->a[i->dst.reg] - (i->dst.reg == 7 ? 4 : 0); push32(c, v); c->a[i->dst.reg] = c->a[7]; c->a[7] += i->src.v; return next; }
    case K_UNLK: { c->a[7] = c->a[i->dst.reg]; const uint32_t v = pop32(c); c->a[i->dst.reg] = v; return next; }
    case K_MOVEM_OUT:
        if (i->dst.mode == E_DEC) {
            uint32_t *r = &c->a[i->dst.reg]; const uint32_t was = *r; at = was;
            for (int b = 0; b < 16; b++) if (ext >> b & 1) { at -= (uint32_t)z; wrz(at, z, 15 - b == 8 + i->dst.reg ? was - (uint32_t)z : *any(c, 15u - (uint32_t)b)); }
            *r = at;
        } else { at = address(c, &i->dst, z); for (uint32_t b = 0; b < 16; b++) if (ext >> b & 1) { wrz(at, z, *any(c, b)); at += (uint32_t)z; } }
        return next;
    case K_MOVEM_IN:
        at = i->src.mode == E_INC ? c->a[i->src.reg] : address(c, &i->src, z);
        for (uint32_t b = 0; b < 16; b++) if (ext >> b & 1) { *any(c, b) = sxt(rdz(at, z), z); at += (uint32_t)z; }
        if (i->src.mode == E_INC) c->a[i->src.reg] = at;
        return next;
    case K_MOVEP: {
        uint32_t *r = &c->d[i->op >> 9 & 7]; at = c->a[i->op & 7] + (uint32_t)(int16_t)ext;
        if (i->op & 0x80) for (int k = z - 1; k >= 0; k--, at += 2) m68k_wr8(at, *r >> (8 * k) & 0xff);
        else { uint32_t v = 0; for (int k = 0; k < z; k++, at += 2) v = v << 8 | m68k_rd8(at); put(r, z, v); }
        return next; }
    case K_EXG: { uint32_t *a = i->src.mode == E_D ? &c->d[i->src.reg] : &c->a[i->src.reg], *b = i->dst.mode == E_D ? &c->d[i->dst.reg] : &c->a[i->dst.reg]; const uint32_t v = *a; *a = *b; *b = v; return next; }
    case K_DIVU: { const uint32_t s = load(c, &i->src, 2, &x); return divu_w(c, s, &c->d[i->cc]) ? next : m68k_exception(c, 5, next, pc); }
    case K_DIVS: { const uint32_t s = load(c, &i->src, 2, &x); return divs_w(c, s, &c->d[i->cc]) ? next : m68k_exception(c, 5, next, pc); }
    case K_MULL: {
        const uint32_t s = load(c, &i->src, 4, &x), l = ext >> 12 & 7, h = ext & 7; const bool sg = ext & 0x800, q = ext & 0x400;
        const uint64_t r = sg ? (uint64_t)((int64_t)(int32_t)s * (int32_t)c->d[l]) : (uint64_t)s * c->d[l];
        if (q) { c->d[h] = (uint32_t)(r >> 32); c->d[l] = (uint32_t)r; c->n = r >> 63; c->z = r == 0; c->v = c->c = 0; }
        else { c->d[l] = (uint32_t)r; c->n = (uint32_t)r >> 31; c->z = !(uint32_t)r; c->v = sg ? (int64_t)r != (int32_t)r : r >> 32 != 0; c->c = 0; }
        return next; }
    case K_DIVL: {
        const uint32_t s = load(c, &i->src, 4, &x), l = ext >> 12 & 7, h = ext & 7; const bool sg = ext & 0x800, q = ext & 0x400;
        if (!s) return m68k_exception(c, 5, next, pc);
        c->c = 0; uint32_t quo, rem; bool over;
        if (sg) {
            const int64_t v = q ? (int64_t)((uint64_t)c->d[h] << 32 | c->d[l]) : (int32_t)c->d[l], b = (int32_t)s;
            if (v == INT64_MIN && b == -1) over = true, quo = rem = 0; else { const int64_t u = v / b; over = u != (int32_t)u; quo = (uint32_t)u; rem = (uint32_t)(v % b); }
        } else { const uint64_t v = q ? (uint64_t)c->d[h] << 32 | c->d[l] : c->d[l], u = v / s; over = u >> 32 != 0; quo = (uint32_t)u; rem = (uint32_t)(v % s); }
        if (over) { c->v = 1; c->n = 1; c->z = 0; return next; }
        c->d[h] = rem; c->d[l] = quo; c->v = 0; c->n = quo >> 31; c->z = quo == 0; return next; }
    case K_BF: {
        const uint32_t offs = ext & 0x800 ? c->d[ext >> 6 & 7] : ext >> 6 & 31, off = i->dst.mode == E_D ? offs & 31 : offs, wv = ext & 0x20 ? c->d[ext & 7] : ext, w = ((wv - 1) & 31) + 1; uint32_t *r = &c->d[ext >> 12 & 7];
        const bool in = i->dst.mode == E_D; uint32_t f, put_ = 0; bool wr = true;
        if (!in) at = address(c, &i->dst, 4);
        f = in ? bf_reg_get(c->d[i->dst.reg], off, w) : bf_mem_get(at, (int32_t)off, w);
        bf_flags(c, f, w);
        switch (i->cc) {
        case 0: wr = false; break;                                             /* tst, extu, chg, exts, clr, ffo, set, ins */
        case 1: *r = f; wr = false; break;
        case 2: put_ = ~f; break;
        case 3: *r = (uint32_t)((int32_t)(f << (32 - w)) >> (32 - w)); wr = false; break;
        case 4: break;
        case 5: { uint32_t k = 0; while (k < w && !(f >> (w - 1 - k) & 1)) k++; *r = off + k; wr = false; break; }
        case 6: put_ = 0xffffffffu; break;
        default: put_ = *r; bf_flags(c, put_ & bf_mask(w), w);
        }
        if (wr) { put_ &= bf_mask(w); if (in) c->d[i->dst.reg] = bf_reg_put(c->d[i->dst.reg], off, w, put_); else bf_mem_put(at, (int32_t)off, w, put_); }
        return next; }
    case K_FROM_SR: case K_FROM_CCR: {
        if (i->kind == K_FROM_SR && !c->s) return m68k_exception(c, 8, pc, pc);
        const uint32_t v = i->kind == K_FROM_SR ? m68k_sr(c) : m68k_sr(c) & 0xff;
        if (i->dst.mode == E_D) put(&c->d[i->dst.reg], 2, v); else { at = address(c, &i->dst, 2); m68k_wr16(at, v); }
        return next; }
    case K_TO_CCR: set_ccr(c, load(c, &i->src, 2, &x)); return next;
    case K_TO_SR: if (!c->s) return m68k_exception(c, 8, pc, pc); m68k_set_sr(c, load(c, &i->src, 2, &x)); return next;
    case K_LOGIC_CCR: { const uint32_t v = m68k_sr(c); set_ccr(c, i->cc == K_or ? v | ext : i->cc == K_and ? v & ext : v ^ ext); return next; }
    case K_LOGIC_SR: { if (!c->s) return m68k_exception(c, 8, pc, pc); const uint32_t v = m68k_sr(c); m68k_set_sr(c, i->cc == K_or ? v | ext : i->cc == K_and ? v & ext : v ^ ext); return next; }
    case K_USP: if (!c->s) return m68k_exception(c, 8, pc, pc); if (i->op & 8) c->a[i->op & 7] = c->usp; else c->usp = c->a[i->op & 7]; return next;
    case K_MOVEC: { if (!c->s) return m68k_exception(c, 8, pc, pc); uint32_t *k = control(c, ext & 0xfff), *r = any(c, ext >> 12); if (!k) return m68k_exception(c, 4, pc, pc); if (i->op & 1) *k = *r; else *r = *k; return next; }
    case K_CAS: { at = address(c, &i->dst, z); const uint32_t v = rdz(at, z); uint32_t *dc = &c->d[ext & 7]; op_cmp(c, z, *dc, v); if (c->z) wrz(at, z, c->d[ext >> 6 & 7]); else put(dc, z, v); return next; }
    case K_CAS2: {
        const uint32_t e[2] = { ext, i->ext2 }, p[2] = { *any(c, e[0] >> 12), *any(c, e[1] >> 12) }, v[2] = { rdz(p[0], z), rdz(p[1], z) };
        op_cmp(c, z, c->d[e[0] & 7], v[0]); if (c->z) op_cmp(c, z, c->d[e[1] & 7], v[1]);
        if (c->z) { wrz(p[0], z, c->d[e[0] >> 6 & 7]); wrz(p[1], z, c->d[e[1] >> 6 & 7]); } else { put(&c->d[e[1] & 7], z, v[1]); put(&c->d[e[0] & 7], z, v[0]); }
        return next; }
    case K_CHK: { const int32_t b = (int32_t)sxt(load(c, &i->src, z, &x), z), v = (int32_t)sxt(c->d[i->cc], z); c->z = v == 0; c->v = c->c = 0; if (v < 0 || v > b) { c->n = v < 0; return m68k_exception(c, 6, next, pc); } return next; }
    case K_CHK2: {
        at = address(c, &i->src, z); const uint32_t r = ext >> 12; const bool a = r > 7; const int32_t lo = (int32_t)sxt(rdz(at, z), z), hi = (int32_t)sxt(rdz(at + (uint32_t)z, z), z);
        const int32_t v = a ? (int32_t)c->a[r - 8] : (int32_t)sxt(c->d[r], z);
        c->z = v == lo || v == hi; c->c = lo <= hi ? v < lo || v > hi : v > hi && v < lo;
        return c->c && ext & 0x800 ? m68k_exception(c, 6, next, pc) : next; }
    case K_PACK: case K_UNPK: {
        const uint32_t y = i->op & 7, w = i->op >> 9 & 7; const bool pk = i->kind == K_PACK;
        uint32_t v;
        if (i->op & 8) { if (pk) { const uint32_t lo = m68k_rd8(c->a[y] -= y == 7 ? 2 : 1), hi = m68k_rd8(c->a[y] -= y == 7 ? 2 : 1); v = hi << 8 | lo; } else v = m68k_rd8(c->a[y] -= y == 7 ? 2 : 1); } else v = c->d[y];
        v = pk ? (v + ext) & 0xffff : ((v & 0xf0) << 4 | (v & 15)) + ext;
        if (pk) v = (v >> 4 & 0xf0) | (v & 15);
        if (i->op & 8) { if (pk) m68k_wr8(c->a[w] -= w == 7 ? 2 : 1, v); else { m68k_wr8(c->a[w] -= w == 7 ? 2 : 1, v & 0xff); m68k_wr8(c->a[w] -= w == 7 ? 2 : 1, v >> 8 & 0xff); } } else put(&c->d[w], pk ? 1 : 2, v);
        return next; }
    case K_TRAP: return m68k_exception(c, 32 + (int)ext, next, pc);
    case K_TRAPV: return c->v ? m68k_exception(c, 7, next, pc) : next;
    case K_TRAPCC: return cond(c, i->cc) ? m68k_exception(c, 7, next, pc) : next;
    case K_STOP: { extern void m68k_stopped(M68k *, uint32_t); if (!c->s) return m68k_exception(c, 8, pc, pc); m68k_set_sr(c, ext); m68k_stopped(c, next); return next; }
    case K_RESET: case K_NOP: return next;
    default: { extern void m68k_strange(M68k *, uint32_t, uint32_t); m68k_strange(c, pc, i->op); return m68k_exception(c, i->op >> 12 == 10 ? 10 : i->op >> 12 == 15 ? 11 : 4, pc, pc); }
    }
}
