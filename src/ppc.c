/* ppc.c -- the CPUs' outer loop: the interpreter (whatever is not recompiled), exceptions, address translation, special registers. */
#include "ppc_ops.h"
#include "ppc_dec.h"
#include <stdio.h>
#include <stdlib.h>


/* ---- translation: BATs, then the hashed page table (32-bit OEA) -------------------------------------------------------------------- */
static bool bat(const Cpu *c, int base, uint32_t ea, uint32_t *pa)
{
    for (int i = 0; i < 4; i++) {
        const uint32_t u = c->spr[base + 2 * i], l = c->spr[base + 2 * i + 1];
        if (!(u & ((c->msr & MSR_PR) ? 1 : 2))) continue;
        const uint32_t len = ((u & 0x1ffc) << 15) | 0x1ffff;
        if ((ea & ~len) != (u & 0xfffe0000u & ~len)) continue;
        *pa = (l & 0xfffe0000u & ~len) | (ea & len);
        return true;
    }
    return false;
}

uint32_t ppc_translate(Cpu *c, uint32_t ea, bool code, bool *ok)
{
    *ok = true;
    if (c->model == CPU_403) return ea & 0x7fffffffu;
    if (!(c->msr & (code ? MSR_IR : MSR_DR))) return ea;
    uint32_t pa;
    if (bat(c, code ? SPR_IBAT0U : SPR_DBAT0U, ea, &pa)) return pa;
    const uint32_t sr = c->sr[ea >> 28];
    if (sr & 0x80000000u) { *ok = false; return ea; }
    const uint32_t vsid = sr & 0xffffff, page = (ea >> 12) & 0xffff, sdr = c->spr[SPR_SDR1];
    uint32_t hash = (vsid & 0x7ffff) ^ page;
    for (int h = 0; h < 2; h++, hash = ~hash) {
        const uint32_t pteg = (sdr & 0xffff0000u) | (((hash & 0x7fc00) >> 10 & (sdr & 0x1ff)) << 16) | (sdr & 0) | ((hash & 0x3ff) << 6);
        const uint32_t want = 0x80000000u | vsid << 7 | h << 6 | page >> 10;
        for (int i = 0; i < 8; i++) {
            const uint32_t a = pteg + 8 * i;
            const uint8_t *p = c->rdr[a >> 16];
            const uint32_t w0 = p ? be32(p + (a & 0xffff)) : (uint32_t)c->io_r(c, a, 4);
            if (w0 != want) continue;
            const uint32_t w1 = p ? be32(p + (a & 0xffff) + 4) : (uint32_t)c->io_r(c, a + 4, 4);
            return (w1 & 0xfffff000u) | (ea & 0xfff);
        }
    }
    *ok = false;
    return ea;
}

static void rebuild(Cpu *c)                    /* the 64 KB table of translated data addresses: BATs only (128 KB and larger); single pages go the slow way */
{
    for (int i = 0; i < 4; i++) for (uint32_t p = c->bat_lo[i]; p < c->bat_hi[i]; p++) c->rdt[p] = c->wrt[p] = NULL;
    for (int i = 3; i >= 0; i--) {             /* the first one that fits wins */
        const uint32_t u = c->spr[SPR_DBAT0U + 2 * i], l = c->spr[SPR_DBAT0U + 2 * i + 1];
        c->bat_lo[i] = c->bat_hi[i] = 0;
        if (!(u & ((c->msr & MSR_PR) ? 1 : 2))) continue;
        const uint32_t len = ((u & 0x1ffc) << 15 | 0x1ffff) >> 16, ea = u >> 16 & ~len & 0xfffe, pa = l >> 16 & ~len & 0xfffe;
        for (uint32_t k = 0; k <= len; k++) { c->rdt[ea | k] = c->rdr[pa | k]; c->wrt[ea | k] = c->wrr[pa | k]; }
        c->bat_lo[i] = ea; c->bat_hi[i] = ea + len + 1;
    }
    c->map_dirty = false;
}

static void set_tables(Cpu *c)
{
    const bool dr = c->model != CPU_403 && (c->msr & MSR_DR);
    if (dr && c->map_dirty) rebuild(c);
    c->bat_len = 0;
    c->rd = dr ? c->rdt : c->rdr;
    c->wr = dr ? c->wrt : c->wrr;
}

static void attn(Cpu *c)                       /* back to the outer loop after this instruction, without losing the slice's cycles */
{
    c->attn = 1;
    if (c->left > 0) { c->hold += c->left; c->left = 0; }
}
void ppc_attention(Cpu *c) { attn(c); }
void ppc_stop_slice(Cpu *c) { c->attn = 1; c->slice -= c->left + c->hold; c->left = c->hold = 0; }

static void bad_access(Cpu *c, uint32_t ea, int size, bool write, const char *why)
{
    static int n, on = -1;
    if (on < 0) on = getenv("COBRA_VERBOSE") != NULL;           /* the main boot ROM does some of these for nothing */
    if ((on || size == 4 && !strcmp(why, "code fetch")) && n++ < 60) fprintf(stderr, "[%s] %s %s%d %08x at pc %08x lr %08x\n", c->name, why, write ? "write" : "read", size * 8, ea, c->pc, c->g.lr);
}

/* a data address, the last BAT tried first: the boards' registers all lie in one or two */
static inline uint32_t data_pa(Cpu *c, uint32_t ea, bool *ok)
{
    if (c->bat_len && (ea & ~c->bat_len) == c->bat_tag) { *ok = true; return c->bat_pa | (ea & c->bat_len); }
    if (c->model != CPU_403 && c->msr & MSR_DR) for (int i = 0; i < 4; i++) {
        const uint32_t u = c->spr[SPR_DBAT0U + 2 * i], l = c->spr[SPR_DBAT0U + 2 * i + 1], len = ((u & 0x1ffc) << 15) | 0x1ffff;
        if (!(u & ((c->msr & MSR_PR) ? 1 : 2)) || (ea & ~len) != (u & 0xfffe0000u & ~len)) continue;
        /* the first that fits decides, so only where no earlier one lies inside it may it be kept */
        c->bat_len = i ? 0x1ffff : len; c->bat_tag = ea & ~c->bat_len; c->bat_pa = ((l & 0xfffe0000u & ~len) | (ea & len)) & ~c->bat_len;
        break;
    }
    return ppc_translate(c, ea, false, ok);
}

uint64_t ppc_slow_r(Cpu *c, uint32_t ea, int size)
{
    if ((ea & 0xffff) + size > 0x10000) {      /* crosses a page */
        uint64_t v = 0;
        for (int i = 0; i < size; i++) v = v << 8 | LD8(c, ea + i);
        return v;
    }
    bool ok;
    const uint32_t pa = data_pa(c, ea, &ok);
    if (!ok) { bad_access(c, ea, size, false, "untranslated"); return 0; }
    const uint8_t *p = c->rdr[pa >> 16];
    if (!p) return c->io_r(c, pa, size);
    p += pa & 0xffff;
    return size == 1 ? *p : size == 2 ? be16(p) : size == 4 ? be32(p) : be64(p);
}

void ppc_slow_w(Cpu *c, uint32_t ea, uint64_t v, int size)
{
    if ((ea & 0xffff) + size > 0x10000) { for (int i = 0; i < size; i++) ST8(c, ea + i, (uint32_t)(v >> (8 * (size - 1 - i)))); return; }
    bool ok;
    const uint32_t pa = data_pa(c, ea, &ok);
    if (!ok) { bad_access(c, ea, size, true, "untranslated"); return; }
    uint8_t *p = c->wrr[pa >> 16];
    if (!p) { c->io_w(c, pa, v, size); return; }
    p += pa & 0xffff;
    if (size == 1) *p = (uint8_t)v; else if (size == 2) pbe16(p, (uint16_t)v); else if (size == 4) pbe32(p, (uint32_t)v); else pbe64(p, v);
}

void ppc_map(Cpu *c, uint32_t lo, uint32_t size, uint8_t *host, bool writable)
{
    for (uint32_t i = 0; i < size >> 16; i++) {
        const uint32_t p = (lo >> 16) + i;
        c->rdr[p] = host ? host + ((size_t)i << 16) : NULL;
        c->wrr[p] = host && writable ? host + ((size_t)i << 16) : NULL;
        if (c->model == CPU_403) { c->rdr[p ^ 0x8000] = c->rdr[p]; c->wrr[p ^ 0x8000] = c->wrr[p]; }        /* address bit 0 only selects caching */
    }
    c->map_dirty = true;
    c->fetch_tag = 1;
}

void ppc_map_reads(Cpu *c, uint32_t page, uint8_t *host)
{
    if (c->rdr[page] == host) return;
    c->rdr[page] = host;
    if (c->map_dirty) return;                  /* the translated table is made again anyway */
    for (int i = 0; i < 4; i++) {
        const uint32_t n = c->bat_hi[i] - c->bat_lo[i], pa = n ? c->spr[SPR_DBAT0U + 2 * i + 1] >> 16 & ~(n - 1) & 0xfffe : 0;
        if (!n || page < pa || page >= pa + n) continue;
        const uint32_t ea = c->bat_lo[i] + (page - pa);
        int first = 0;                         /* the BAT that decides there */
        while (first < i && !(ea >= c->bat_lo[first] && ea < c->bat_hi[first])) first++;
        if (first == i) c->rdt[ea] = host;
    }
}

/* ---- special registers ----------------------------------------------------------------------------------------------------------------- */
void ppc_set_msr(Cpu *c, uint32_t v) { c->msr = v; c->fetch_tag = 1; set_tables(c); attn(c); }

static uint64_t tb(Cpu *c) { return (uint64_t)((ppc_now(c) - c->tb_off) / c->tb_div); }
void ppc_delay(Cpu *c, uint32_t until)
{
    const int32_t ticks = (int32_t)(until - (uint32_t)tb(c));
    if (c->left <= 0 || ticks <= 0) return;
    const int64_t cycles = (int64_t)(ticks - 1) * c->tb_div;
    c->left = cycles >= c->left ? 0 : c->left - (int32_t)cycles;
}
static void set_tb(Cpu *c, uint64_t v) { c->tb_off = ppc_now(c) - (int64_t)v * c->tb_div; }
uint64_t ppc_timebase(Cpu *c) { return tb(c); }

uint32_t ppc_mfspr(Cpu *c, int n)
{
    switch (n) {
    case 268: return (uint32_t)tb(c);
    case 269: return (uint32_t)(tb(c) >> 32);
    case SPR_DEC: if (c->model != CPU_403) return (uint32_t)((c->dec_at - ppc_now(c) - 1) / (int64_t)c->tb_div); break;
    case SPR_TBLO4: case 0x3cd: if (c->model == CPU_403) return (uint32_t)tb(c); break;
    case SPR_TBHI4: case 0x3cc: if (c->model == CPU_403) return (uint32_t)(tb(c) >> 32) & 0xffffff; break;
    }
    return c->spr[n];
}

void ppc_mtspr(Cpu *c, int n, uint32_t v)
{
    if (n == SPR_PVR) return;
    if (c->model == CPU_403) {
        if (n == SPR_TBLO4) set_tb(c, (tb(c) & 0xffffffff00000000ull) | v);
        else if (n == SPR_TBHI4) set_tb(c, (tb(c) & 0xffffffffull) | (uint64_t)(v & 0xffffff) << 32);
        else if (n == SPR_TSR || n == SPR_TCR || n == SPR_PIT) c->mtspr4(c, n, v);
        else c->spr[n] = v;
        return;
    }
    switch (n) {
    case SPR_DEC: c->dec_at = ppc_now(c) + ((int64_t)v + 1) * c->tb_div; c->dec_pending = false; attn(c); return;
    case SPR_TBL_W: set_tb(c, (tb(c) & 0xffffffff00000000ull) | v); return;
    case SPR_TBU_W: set_tb(c, (tb(c) & 0xffffffffull) | (uint64_t)v << 32); return;
    }
    c->spr[n] = v;
    if (n >= SPR_IBAT0U && n < SPR_IBAT0U + 16) { c->map_dirty = true; c->fetch_tag = 1; if (c->msr & MSR_DR) { set_tables(c); } }
    if (n == SPR_SDR1) c->fetch_tag = 1;
    if (n == 1008 && (v & 0x800) && c->nfuncs) memset(c->func_ok, 0, (size_t)c->nfuncs);       /* HID0: the instruction cache emptied */
}

/* ---- exceptions ------------------------------------------------------------------------------------------------------------------------- */
void ppc_exception(Cpu *c, uint32_t vector, uint32_t ret, uint32_t srr1_bits)
{
    c->spr[SPR_SRR0] = ret;
    if (c->model == CPU_403) {
        c->spr[SPR_SRR1] = c->msr;
        c->msr &= ~0x0004c008u;                /* WE, EE, PR, PE */
        c->pc = (c->spr[SPR_EVPR] & 0xffff0000u) | vector;
    } else {
        c->spr[SPR_SRR1] = (c->msr & 0x87c0ffffu) | srr1_bits;
        c->msr = (c->msr & ~0x0006ef32u) | (c->msr >> 16 & 1);
        c->pc = ((c->msr & MSR_IP) ? 0xfff00000u : 0) | vector;
    }
    c->reserved = false;
    c->fetch_tag = 1;
    set_tables(c);
}

static void interrupts(Cpu *c)
{
    if (c->model != CPU_403 && ppc_now(c) >= c->dec_at) { c->dec_pending = true; c->dec_at += (int64_t)c->tb_div << 32; }
    if (!(c->msr & MSR_EE)) return;
    if (c->model == CPU_403) {
        if (!c->irq) return;
        const uint32_t tsr = c->spr[SPR_TSR];
        uint32_t v = 0x500;
        if (!(c->dcr[0x40] & c->dcr[0x42])) v = (tsr & 0x04000000u) ? 0x1010 : 0x1000;
        ppc_exception(c, v, c->pc, 0);
    } else if (c->irq) ppc_exception(c, 0x500, c->pc, 0);
    else if (c->dec_pending) { c->dec_pending = false; ppc_exception(c, 0x900, c->pc, 0); }
}

/* ---- recompiled code -------------------------------------------------------------------------------------------------------------------- */
/* the code last started at each of 4096 places, in one entry instead of three tables; ok is the function's func_ok, which still decides */
static struct Start { CodeFn fn; const uint8_t *ok; uint32_t at; } start[3][4096];
void ppc_add_code(Cpu *c, const RecFunc *f, int n)
{
    memset(start[c->model], 0, sizeof start[0]);
    c->funcs = f; c->nfuncs = n; c->func_ok = calloc((size_t)n + 1, 1);
    int from = 0, to = n;                      /* COBRA_REC=main:0-700,...: only these functions, the rest interpreted (to find a wrong one) */
    const char *e = getenv("COBRA_REC"), *q = e ? strstr(e, c->name) : NULL;
    if (e) { from = to = 0; if (q) sscanf(q + strlen(c->name) + 1, "%d-%d", &from, &to); }
    for (int i = from; i < to && i < n; i++) for (int k = 0; k < f[i].nentries; k++) {
        const uint32_t a = f[i].entries[k], p = a >> 16;
        if (!c->code[p]) { c->code[p] = calloc(16384, sizeof(CodeFn)); c->code_no[p] = calloc(16384, 2); }
        ((CodeFn *)c->code[p])[a >> 2 & 16383] = f[i].fn;
        c->code_no[p][a >> 2 & 16383] = (uint16_t)i;
    }
}

static bool check_func(Cpu *c, int no)         /* is what is in memory what was recompiled? */
{
    const RecFunc *f = &c->funcs[no];
    uint64_t h = 0xcbf29ce484222325ull;
    for (uint32_t i = 0; i < f->words; i++) {
        bool ok;
        const uint32_t a = ppc_translate(c, f->lo + 4 * i, true, &ok);
        const uint8_t *p = ok ? c->rdr[a >> 16] : NULL;
        h = (h ^ (p ? be32(p + (a & 0xffff)) : 0)) * 0x100000001b3ull;
    }
    c->func_ok[no] = h == f->hash ? 1 : 2;
    return h == f->hash;
}

void ppc_code_changed(Cpu *c, uint32_t ea)     /* icbi: whatever touches this 4 KB page is checked again */
{
    if (!c->nfuncs) return;
    const uint32_t a = ea & ~0xfffu, b = a + 0x1000;
    int lo = 0, hi = c->nfuncs;
    while (lo < hi) { const int m = (lo + hi) / 2; if (c->funcs[m].lo + 4 * c->funcs[m].words <= a) lo = m + 1; else hi = m; }
    for (; lo < c->nfuncs && c->funcs[lo].lo < b; lo++) c->func_ok[lo] = 0;
}


/* ---- the interpreter -------------------------------------------------------------------------------------------------------------------- */
static uint8_t opid[65536]; static uint32_t opw[65536];                    /* decoded opcodes */

static inline int decode(uint32_t op)
{
    const uint32_t h = (op ^ op >> 13 ^ op >> 21) & 0xffff;
    if (UNLIKELY(opw[h] != op)) { opw[h] = op; opid[h] = (uint8_t)ppc_decode(op); }
    return opid[h];
}

static bool fetch_page(Cpu *c, uint32_t pc)
{
    bool ok;
    const uint32_t pa = ppc_translate(c, pc, true, &ok);
    const uint8_t *p = ok ? c->rdr[pa >> 16] : NULL;
    if (!p) return false;
    c->fetch_tag = pc & ~0xfffu;
    c->fetch_ptr = p + (pa & 0xf000);
    return true;
}

void (*ppc_fatal)(void);
static void illegal(Cpu *c, uint32_t pc, uint32_t op)
{
    fprintf(stderr, "[%s] illegal opcode %08x at %08x lr %08x\n", c->name, op, pc, c->g.lr);
    ppc_dump(c);
    if (ppc_fatal) ppc_fatal();
    exit(3);
}

#ifdef PPC_BP                                  /* COBRA_BP=main:fff04660,sub:80002394: prints the registers each time an address is reached */
static struct { const char *cpu; uint32_t pc; } bp[32]; static int bps = -1;
static void bp_check(Cpu *c, uint32_t pc)
{
    if (bps < 0) {
        bps = 0;
        const char *e = getenv("COBRA_BP");
        for (char *s = e ? strdup(e) : NULL, *t; s && (t = strtok(s, ",")) && bps < 32; s = NULL + 0) for (; t && bps < 32; t = strtok(NULL, ",")) { char *k = strchr(t, ':'); if (!k) continue; *k = 0; bp[bps].cpu = t; bp[bps++].pc = (uint32_t)strtoul(k + 1, NULL, 16); }
    }
    for (int i = 0; i < bps; i++) if (bp[i].pc == pc && !strcmp(bp[i].cpu, c->name)) {
        fprintf(stderr, "BP %s %08x t=%.6f lr %08x ctr %08x cr %08x", c->name, pc, (double)ppc_now(c) / c->hz, c->g.lr, c->g.ctr, get_cr(&c->g));
        for (int k = 0; k < 32; k++) fprintf(stderr, "%s%08x", k % 8 ? " " : "\n    ", c->g.r[k]);
        fputc('\n', stderr);
    }
}
#define BP(c, pc) bp_check(c, pc)
#else
#define BP(c, pc) (void)0
#endif

/* one basic block at most: up to a branch, an instruction that wants attention or n instructions */
#ifdef PROFILE_INT
void *prof_h;
__attribute__((destructor)) static void prof_show(void) { struct { uint32_t pc; int cpu; uint64_t n; } *h = prof_h; for (int i = 0; h && i < 65536; i++) if (h[i].n > 2000) printf("int %c %08x %llu\n", h[i].cpu, h[i].pc, (unsigned long long)h[i].n); }
#endif
static void interpret(Cpu *c)
{
    static void *const go[I_count] = {
#define X(n) [I_##n] = &&L_##n,
        PPC_OPS(X)
#undef X
        [I_bad] = &&L_bad, [I_b] = &&L_b, [I_bc] = &&L_bc, [I_bclr] = &&L_bclr, [I_bcctr] = &&L_bcctr, [I_sc] = &&L_sc, [I_rfi] = &&L_rfi, [I_rfci] = &&L_rfci, [I_twi] = &&L_twi, [I_tw] = &&L_tw };
    uint32_t pc = c->pc, op, t;
    const uint32_t start = pc;
    c->trace_pc[c->trace_n++ & 63] = pc;
#define NEXT do { \
        if (UNLIKELY((pc & ~0xfffu) != c->fetch_tag) && !fetch_page(c, pc)) { bad_access(c, pc, 4, false, "code fetch"); ppc_dump(c); exit(3); } \
        BP(c, pc); op = be32(c->fetch_ptr + (pc & 0xfff)); goto *go[decode(op)]; } while (0)
    NEXT;
#define X(n) L_##n: op_##n(c, &c->g, op); pc += 4; c->pc = pc; c->left--; if (UNLIKELY(c->left <= 0)) goto out; NEXT;
    PPC_OPS(X)
#undef X
L_b:    t = (uint32_t)((int32_t)(op << 6) >> 6 & ~3); if (!(op & 2)) t += pc; if (op & 1) c->g.lr = pc + 4; pc = t; goto taken;
L_bc:   t = (uint32_t)((int32_t)(int16_t)op & ~3); if (!(op & 2)) t += pc; { const bool y = br_cond(&c->g, op); if (op & 1) c->g.lr = pc + 4; pc = y ? t : pc + 4; } goto taken;
L_bclr: { const bool y = br_cond(&c->g, op); t = c->g.lr & ~3u; if (op & 1) c->g.lr = pc + 4; pc = y ? t : pc + 4; } goto taken;
L_bcctr:{ const bool y = br_cond(&c->g, op); t = c->g.ctr & ~3u; if (op & 1) c->g.lr = pc + 4; pc = y ? t : pc + 4; } goto taken;
L_sc:   c->left--; ppc_exception(c, 0xc00, pc + 4, 0); goto done;
L_rfi:  c->left--; pc = c->spr[SPR_SRR0] & ~3u; c->pc = pc; c->n_int += 1; ppc_set_msr(c, c->model == CPU_403 ? c->spr[SPR_SRR1] : (c->msr & 0x00040000u) | (c->spr[SPR_SRR1] & 0x87c0ffffu)); return;
L_rfci: c->left--; pc = c->spr[SPR_SRR2] & ~3u; c->pc = pc; ppc_set_msr(c, c->spr[SPR_SRR3]); return;
L_twi:  if (trap_cond(RD, c->g.r[RA], (uint32_t)SIMM)) { ppc_exception(c, 0x700, pc, 0x20000); goto done; } pc += 4; goto taken;
L_tw:   if (trap_cond(RD, c->g.r[RA], c->g.r[RB])) { ppc_exception(c, 0x700, pc, 0x20000); goto done; } pc += 4; goto taken;
L_bad:  illegal(c, pc, op);
taken:  c->left--;
out:    c->pc = pc;
done:   c->n_int += (pc - start) / 4 < 1024 ? (pc - start) / 4 + 1 : 1;
#ifdef PROFILE_INT                             /* which addresses the interpreter is entered at, how often, and whether the recompiled code was there but differs */
    { static struct { uint32_t pc; int cpu; uint64_t n; } h[65536];
      const int cpu = c->name[0]; uint32_t i = (start >> 2 ^ start >> 15 ^ (uint32_t)cpu * 977) & 65535; while (h[i].n && (h[i].pc != start || h[i].cpu != cpu)) i = (i + 1) & 65535;
      h[i].pc = start; h[i].cpu = cpu; h[i].n++; extern void *prof_h; prof_h = h; }
#endif
}

void ppc_hook(Cpu *c, uint32_t at, CodeFn *was, CodeFn now)
{
    CodeFn *t = (CodeFn *)c->code[at >> 16];
    if (!t || !t[at >> 2 & 16383]) return;
    *was = t[at >> 2 & 16383];
    memset(start[c->model], 0, sizeof start[0]);
    t[at >> 2 & 16383] = now;
}

int32_t ppc_run(Cpu *c, int32_t cycles)
{
    struct Start *const s0 = start[c->model];
    c->slice = c->left = cycles; c->hold = 0;
    for (;;) {
        if (c->map_dirty) set_tables(c);
        c->left += c->hold; c->hold = 0; c->attn = 0;
        if (c->left <= 0) break;
        interrupts(c);
        if (c->model != CPU_403) {             /* stop where the decrementer passes zero */
            const int64_t until = c->dec_at - ppc_now(c);
            if (until < c->left) { c->hold = c->left - (int32_t)until; c->left = (int32_t)until; }
        }
        if (c->hook) c->hook(c);
        while (c->left > 0) {
            const uint32_t pc = c->pc, i = pc >> 2 & 16383;
            struct Start *const s = &s0[i & 4095];
            if (s->at == pc + 1 && *s->ok == 1) { c->pc = s->fn(c, pc); continue; }
            const CodeFn *t = c->code[pc >> 16];
            if (t && t[i]) {
                const int no = c->code_no[pc >> 16][i];
                if (c->func_ok[no] == 1 || (!c->func_ok[no] && check_func(c, no))) { *s = (struct Start){ t[i], &c->func_ok[no], pc + 1 }; c->pc = t[i](c, pc); continue; }
            }
            interpret(c);
        }
    }
    const int32_t ran = c->slice - c->left;
    c->t0 += ran; c->slice = c->left = 0;
    return ran;
}

void ppc_init(Cpu *c, const char *name, int model, uint32_t hz, uint32_t tb_div)
{
    memset(c, 0, sizeof *c);
    c->name = name; c->model = model; c->hz = hz; c->tb_div = tb_div;
    c->spr[SPR_PVR] = model == CPU_603 ? 0x00070101 : model == CPU_604 ? 0x00040103 : 0x00200011;
    c->fetch_tag = 1;
    c->map_dirty = true;
}

void ppc_reset(Cpu *c)
{
    const uint32_t pvr = c->spr[SPR_PVR];
    memset(&c->g, 0, sizeof c->g); memset(c->spr, 0, sizeof c->spr); memset(c->sr, 0, sizeof c->sr);
    c->spr[SPR_PVR] = pvr; c->tb_off = 0; c->reserve = 0;
    if (c->nfuncs) memset(c->func_ok, 0, (size_t)c->nfuncs);
    c->msr = c->model == CPU_403 ? 0 : MSR_IP;
    c->pc = c->model == CPU_403 ? 0xfffffffcu : 0xfff00100u;
    c->dec_at = ppc_now(c) + ((int64_t)c->tb_div << 32);
    c->dec_pending = c->irq = c->reserved = false;
    c->fetch_tag = 1; c->map_dirty = true;
    set_tables(c);
}

void ppc_dump(Cpu *c)
{
    fprintf(stderr, "[%s] pc %08x lr %08x ctr %08x cr %08x xer %08x msr %08x srr0 %08x srr1 %08x\n", c->name, c->pc, c->g.lr, c->g.ctr, get_cr(&c->g), get_xer(&c->g), c->msr, c->spr[26], c->spr[27]);
    for (int i = 0; i < 32; i++) fprintf(stderr, "r%-2d %08x%s", i, c->g.r[i], i % 8 == 7 ? "\n" : "  ");
    fprintf(stderr, "blocks:");
    for (int i = 24; i > 0; i--) fprintf(stderr, " %08x", c->trace_pc[(c->trace_n - i) & 63]);
    fprintf(stderr, "\n");
}
