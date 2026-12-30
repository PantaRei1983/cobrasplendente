/* sharc.c -- the SHARC's interpreter, its stacks, loops, interrupts and DMA. After MAME's sharc.cpp (BSD-3-Clause, copyright Ville Linde); see THIRD_PARTY.md. */
#include "sharc_ops.h"
#include <stdio.h>
#ifdef __SSE__
#include <xmmintrin.h>
#endif

const uint8_t sharc_recips[128] = {
    0xff, 0xfc, 0xf8, 0xf4, 0xf0, 0xec, 0xe8, 0xe4, 0xe0, 0xde, 0xda, 0xd6, 0xd4, 0xd0, 0xcc, 0xca, 0xc6, 0xc2, 0xc0, 0xbc, 0xba, 0xb6, 0xb4, 0xb2, 0xae, 0xac, 0xa8, 0xa6, 0xa4, 0xa0, 0x9e, 0x9c,
    0x98, 0x96, 0x94, 0x92, 0x8e, 0x8c, 0x8a, 0x88, 0x86, 0x82, 0x80, 0x7e, 0x7c, 0x7a, 0x78, 0x76, 0x74, 0x72, 0x70, 0x6e, 0x6c, 0x6a, 0x68, 0x66, 0x64, 0x62, 0x60, 0x5e, 0x5c, 0x5a, 0x58, 0x56,
    0x54, 0x52, 0x50, 0x50, 0x4e, 0x4c, 0x4a, 0x48, 0x46, 0x46, 0x44, 0x42, 0x40, 0x3e, 0x3e, 0x3c, 0x3a, 0x38, 0x38, 0x36, 0x34, 0x32, 0x32, 0x30, 0x2e, 0x2e, 0x2c, 0x2a, 0x28, 0x28, 0x26, 0x24,
    0x24, 0x22, 0x20, 0x20, 0x1e, 0x1e, 0x1c, 0x1a, 0x1a, 0x18, 0x18, 0x16, 0x14, 0x14, 0x12, 0x12, 0x10, 0x0e, 0x0e, 0x0c, 0x0c, 0x0a, 0x0a, 0x08, 0x08, 0x06, 0x06, 0x04, 0x04, 0x02, 0x02, 0x00 };
const uint8_t sharc_rsqrts[128] = {
    0x6a, 0x66, 0x64, 0x60, 0x5e, 0x5c, 0x5a, 0x56, 0x54, 0x52, 0x50, 0x4e, 0x4c, 0x4a, 0x46, 0x44, 0x42, 0x40, 0x3e, 0x3c, 0x3c, 0x3a, 0x38, 0x36, 0x34, 0x32, 0x30, 0x2e, 0x2c, 0x2c, 0x2a, 0x28,
    0x26, 0x26, 0x24, 0x22, 0x20, 0x20, 0x1e, 0x1c, 0x1c, 0x1a, 0x18, 0x16, 0x16, 0x14, 0x14, 0x12, 0x10, 0x10, 0x0e, 0x0e, 0x0c, 0x0a, 0x0a, 0x08, 0x08, 0x06, 0x06, 0x04, 0x04, 0x02, 0x02, 0x00,
    0xff, 0xfc, 0xf8, 0xf4, 0xf0, 0xec, 0xe8, 0xe6, 0xe2, 0xde, 0xdc, 0xd8, 0xd4, 0xd2, 0xce, 0xcc, 0xc8, 0xc6, 0xc4, 0xc0, 0xbe, 0xbc, 0xb8, 0xb6, 0xb4, 0xb2, 0xae, 0xac, 0xaa, 0xa8, 0xa6, 0xa4,
    0xa2, 0x9e, 0x9c, 0x9a, 0x98, 0x96, 0x94, 0x92, 0x90, 0x8e, 0x8c, 0x8a, 0x8a, 0x88, 0x86, 0x84, 0x82, 0x80, 0x7e, 0x7c, 0x7c, 0x7a, 0x78, 0x76, 0x74, 0x74, 0x72, 0x70, 0x6e, 0x6e, 0x6c, 0x6a };

void sharc_dump(const Sharc *s)
{
    fprintf(stderr, "[sharc %d] pc %05x next %05x %05x %05x astat %08x mode1 %08x imask %08x pending %08x irptl %08x stacks %d %d %d loop count %08x\n", s->board, s->pc, s->next[0], s->next[1], s->next[2], s->g.astat, s->g.mode1, s->imask, s->pending, s->irptl, s->npc, s->nloop, s->nstatus, s->g.curlcntr);
    for (int i = 0; i < 16; i++) fprintf(stderr, "r%-2d %08x i %08x m %08x l %08x b %08x%s", i, s->g.r[i], s->g.i[i], s->g.m[i], s->g.l[i], s->g.b[i], i & 1 ? "\n" : "   ");
    for (int i = 0; i < s->npc; i++) fprintf(stderr, " %05x", s->pcstack[i]);
    if (getenv("NWK_PM")) { FILE *const f = fopen(getenv("NWK_PM"), "w"); for (uint32_t a = 0x20000; a < 0x28000; a++) fprintf(f, "%05x %012llx\n", a, (unsigned long long)PMR48((Sharc *)s, a)); fclose(f); }
    fputc('\n', stderr);
}
void sharc_bad(Sharc *s, const char *what, uint64_t op) { fprintf(stderr, "[sharc %d] unknown %s %012llx at %05x\n", s->board, what, (unsigned long long)op, s->pc); sharc_dump(s); exit(3); }

/* ---- the I/O processor and memory outside ----------------------------------------------------------------------------------------------------- */
static void dma_go(Sharc *s, int n);
uint32_t sharc_slow_r(Sharc *s, uint32_t a)
{
    if (a >= 0x80000) return s->ext_r(s, a);
    if (a >= 0x40000) { const uint32_t w = s->block[(a & 0x30000) != 0][a >> 1 & 0x7fff], v = a & 1 ? w >> 16 : w & 0xffff; return s->g.mode1 & M1_SSE ? (uint32_t)(int32_t)(int16_t)v : v; }
    if (a >= 0x20000) return s->block[(a & 0x18000) != 0][a & 0x7fff];
    if (a == 0x37) return s->dma_status;
    if (a) fprintf(stderr, "[sharc %d] I/O read %02x at %05x\n", s->board, a, s->pc);
    return 0;
}
void sharc_slow_w(Sharc *s, uint32_t a, uint32_t v)
{
    if (a >= 0x80000) { s->ext_w(s, a, v); return; }
    if (a >= 0x40000) { uint32_t *const w = &s->block[(a & 0x30000) != 0][a >> 1 & 0x7fff]; *w = a & 1 ? (*w & 0xffff) | v << 16 : (*w & 0xffff0000u) | (v & 0xffff); return; }
    if (a >= 0x20000) { s->block[(a & 0x18000) != 0][a & 0x7fff] = v; return; }
    if (a >= 0x40 && a < 0x50) {
        SDmaRegs *const d = &s->dmar[a >> 3 & 1];
        uint32_t *const r[8] = { &d->ii, &d->im, &d->c, &d->cp, &d->gp, &d->ei, &d->em, &d->ec };
        *r[a & 7] = v;
    } else if (a == 0x1c || a == 0x1d) { s->dmar[a & 1].control = v; if (v & 1) s->dma_start[a & 1] = a & 1 ? 30 : 1; }
    else if (a == 0) s->syscon = v;
}

/* the chain: eight words in the chip's memory, downwards */
static void dma_chain(Sharc *s, int n, uint32_t ptr, bool out)
{
    SDma *const d = &s->dma[n]; const uint32_t p = 0x20000 + (ptr & 0x1ffff);
    const uint32_t ii = DMR(s, p), im = DMR(s, p - 1), c = DMR(s, p - 2), cp = DMR(s, p - 3), ei = DMR(s, p - 5), em = DMR(s, p - 6), ec = DMR(s, p - 7);
    *d = out ? (SDma){ ii, ei, cp, (int32_t)im, (int32_t)em, (int32_t)c, 0, true, true, out } : (SDma){ ei, ii, cp, (int32_t)em, (int32_t)im, (int32_t)ec, 0, true, true, out };
    s->dma_status |= 0x40u << n;
}
static void dma_go(Sharc *s, int n)
{
    const SDmaRegs *const r = &s->dmar[n]; const bool out = r->control >> 2 & 1; int mode = r->control >> 6 & 3;
    if (s->dma[n].active) return;
    if (r->control & 0xc00) fprintf(stderr, "[sharc %d] DMA control %08x\n", s->board, r->control);
    if (r->control & 2) { dma_chain(s, n, r->cp, out); return; }
    if (r->control & 0x20) mode = 4;           /* instructions, from bytes */
    const uint32_t in = (r->ii & 0x1ffff) | 0x20000;
    s->dma[n] = out ? (SDma){ in, r->ei, 0, (int32_t)r->im, (int32_t)r->em, (int32_t)r->c, mode, true, false, out } : (SDma){ r->ei, in, 0, (int32_t)r->em, (int32_t)r->im, (int32_t)r->ec, mode, true, false, out };
    s->dma_status |= 0x40u << n;
}
static void code_changed(Sharc *s) { s->loaded = true; s->loads++; }
static void dma_word(Sharc *s, int n)          /* one transfer of a channel */
{
    SDma *const d = &s->dma[n];
    if (d->mode == 0) { DMW(s, d->dst, DMR(s, d->src)); d->src += (uint32_t)d->src_step; d->count--; }
    else if (d->mode == 1) { const uint32_t v = DMR(s, d->src) << 16; DMW(s, d->dst, v | (DMR(s, d->src + 1) & 0xffff)); d->src += 2 * (uint32_t)d->src_step; d->count -= 2; }
    else if (d->mode == 4) { uint64_t v = 0; for (uint32_t i = 0; i < 6; i++) v |= (uint64_t)(DMR(s, d->src + i) & 0xff) << (8 * i); PMW48(s, d->dst, v); d->src += 6 * (uint32_t)d->src_step; d->count -= 6; }
    else { fprintf(stderr, "[sharc %d] DMA packing %d\n", s->board, d->mode); d->count = 0; }
    d->dst += (uint32_t)d->dst_step;
    if (d->count > 0) return;
    s->dma_status &= ~(0x40u << n); d->active = false;
    if (d->mode == 4) code_changed(s);
    if (!d->chained || d->chain & 0x20000) { s->irptl |= 0x10000u << n; if (s->imask & 0x10000u << n) s->pending |= 0x10000u << n; }
    if (d->chain & 0x1ffff) dma_chain(s, n, d->chain, d->out);
}
void sharc_dma(Sharc *s, int32_t n)      /* n instructions' time: a transfer each */
{
    for (int k = 0; k < 2; k++) {
        int32_t left = n;
        if (s->dma_start[k]) { if (s->dma_start[k] > left) { s->dma_start[k] -= left; continue; } left -= s->dma_start[k]; s->dma_start[k] = 0; dma_go(s, k); }
        while (left-- > 0 && s->dma_status & 0x40u << k) dma_word(s, k);
    }
}

/* ---- running ------------------------------------------------------------------------------------------------------------------------------------- */
void sharc_irq(Sharc *s, int line, bool on) { if (on) s->pending |= 0x100u >> line; else s->pending &= ~(0x100u >> line); }
static void go(Sharc *s, uint32_t a) { a &= 0xffffff; s->next[0] = a; s->next[1] = a + 1; s->next[2] = a + 2; }

static void interrupts(Sharc *s)
{
    if (!(s->pending & s->imask) || !(s->g.mode1 & M1_IRPTEN) || s->in_irq || s->next[1] != s->next[0] + 1 || s->next[2] != s->next[0] + 2 || s->mode1_in) return;
    const int n = __builtin_ctz(s->pending & s->imask);
    push_pc(s, &s->g, s->idle ? s->next[0] + 1 : s->next[0]);
    s->irptl |= 1u << n; s->pending &= ~(1u << n);
    if (n >= 6 && n <= 8) push_status(s, &s->g);
    go(s, 0x20000 + 4 * (uint32_t)n);
    s->irq_now = n; s->in_irq = true; s->idle = false;
}

static void irq_over(Sharc *s) { s->irptl &= ~(1u << s->irq_now); if (s->irq_now >= 6 && s->irq_now <= 8) pop_status(s, &s->g); s->in_irq = false; }
static void branch(Sharc *s, uint64_t op, int kind)          /* jumps, calls, returns, with what goes along with them */
{
    SRegs *const g = &s->g; const bool late = op >> 26 & 1 && op >> 46 != 3; uint32_t to = 0;
    if (kind == S_RTI) s->irptl &= ~(1u << s->irq_now);
    if (kind == S_JUMP && op >> 46 != 3 && op >> 24 & 1 && (op >> 40 >= 8 || IF(s, g, BITS(op, 33, 5)))) irq_over(s);
    if (BRANCH(s, g, op, kind, s->pc, late ? s->next[2] : s->next[0], &to)) { if (late) s->next[2] = to & 0xffffff; else go(s, to); }
    if (kind == S_RTI) { if (s->irq_now >= 6 && s->irq_now <= 8) pop_status(s, g); s->in_irq = false; }
}

static void one(Sharc *s)                      /* one instruction, interpreted */
{
    SRegs *const g = &s->g;
    const uint32_t pc = s->pc = s->next[0];
    s->next[0] = s->next[1]; s->next[1] = s->next[2]; s->next[2]++;
    s->astat_old[2] = s->astat_old[1]; s->astat_old[1] = s->astat_old[0]; s->astat_old[0] = g->astat;
    const uint64_t op = PMR48(s, pc);
    if (s->nloop && pc == s->loop[s->nloop - 1].addr) {
        const int type = s->loop[s->nloop - 1].type;
        bool end;
        if (type == 0) { const uint32_t a = g->astat; if (pc - top_pc(s) > 2) g->astat = s->astat_old[2]; end = loop_ends(s, g, s->loop[s->nloop - 1].code); g->astat = a; }
        else end = --g->curlcntr == 0;
        if (end) { pop_loop(s, g); pop_pc(s, g); } else go(s, top_pc(s));
    }
    const int in = s->mode1_in, kind = sharc_kind(op);
    switch (kind) {
    case S_DATA: sharc_data(s, g, op); break;
    case S_JUMP: case S_CALL: case S_RTS: case S_RTI: branch(s, op, kind); break;
    case S_DO: DO_LOOP(s, g, op, pc); break;
    case S_IDLE: go(s, pc); s->idle = true; break;
    case S_STACKS:
        if (op >> 39 & 1) push_loop(s, g, 0xffffff, 0, 0);
        if (op >> 38 & 1) pop_loop(s, g);
        if (op >> 37 & 1) push_status(s, g);
        if (op >> 36 & 1) pop_status(s, g);
        if (op >> 35 & 1) push_pc(s, g, 0);
        if (op >> 34 & 1) pop_pc(s, g);
        break;
    default: sharc_bad(s, "instruction", op);
    }
    if (in && s->mode1_in == in && --s->mode1_in == 0) mode1_now(s, g);
}

void sharc_add_code(Sharc *s, const SharcFunc *f, int n)
{
    s->funcs = f; s->nfuncs = n; s->code_no = calloc(0x8000, sizeof *s->code_no); s->func_ok = calloc((size_t)n, 1); s->loaded = true;
    for (int i = 0; i < n; i++) for (int k = 0; k < f[i].nentries; k++) s->code_no[f[i].entries[k] & 0x7fff] = (uint16_t)(i + 1);
}
static bool recompiled(Sharc *s)               /* the code from here on, if it was compiled and is still the same */
{
    const uint32_t a = s->next[0]; int i;
    if (!s->nfuncs || a - 0x20000 >= 0x8000 || !(i = s->code_no[a & 0x7fff]) || s->next[1] != a + 1 || s->next[2] != a + 2 || s->mode1_in) return false;
    if (s->loaded) { s->loaded = false; memset(s->func_ok, 0, (size_t)s->nfuncs); }
    const SharcFunc *const f = &s->funcs[--i];
    if (UNLIKELY(!s->func_ok[i])) { uint64_t h = 0xcbf29ce484222325ull; for (uint32_t k = 0; k < f->words; k++) h = (h ^ pm_get(s, f->lo + k)) * 0x100000001b3ull; s->func_ok[i] = h == f->hash ? 1 : 2; }
    if (s->func_ok[i] != 1) return false;
    const int32_t left = s->left;
    go(s, f->fn(s, a));
    s->n_rec += (uint64_t)(left - s->left);
    return true;
}

int32_t sharc_run(Sharc *s, int32_t n)
{
    if (!s->running) return 0;
#ifdef __SSE__
    const unsigned csr = _mm_getcsr(); _mm_setcsr(csr | 0x8040);
#endif
    s->left = n;
    while (s->left > 0) {
        if (s->pending) interrupts(s);
        if (s->idle) {                         /* asleep: only the DMA goes on, and may wake it */
            if (!(s->dma_status | (uint32_t)s->dma_start[0] | (uint32_t)s->dma_start[1])) break;
            sharc_dma(s, 1); s->left--;
            continue;
        }
        if (recompiled(s)) continue;
        one(s); s->left--; s->n_int++;
        if (s->dma_status | (uint32_t)s->dma_start[0] | (uint32_t)s->dma_start[1]) sharc_dma(s, 1);
    }
    const int32_t did = n - s->left;
    s->ran += did;
#ifdef __SSE__
    _mm_setcsr(csr);
#endif
    return did;
}

void sharc_reset(Sharc *s, bool run)
{
    if (!run) { s->running = false; return; }
    if (s->running) return;
    s->running = true;
    memset(s->block, 0, sizeof s->block);
    for (uint32_t i = 0; i < 0x100; i++) { uint64_t v = 0; for (uint32_t k = 0; k < 6; k++) v |= (uint64_t)(s->ext_r(s, 0x400000 + 6 * i + k) & 0xff) << (8 * k); PMW48(s, 0x20000 + i, v); }
    memset(s->dma, 0, sizeof s->dma); memset(s->dmar, 0, sizeof s->dmar); s->dma_status = 0; s->dma_start[0] = s->dma_start[1] = 0;
    s->loaded = true;
    go(s, 0x20004);
    s->idle = s->in_irq = false; s->g.mode1 = 0; s->mode1_in = 0; s->mode2 &= 0xf0000000u; s->g.astat = 0; s->g.stky = K_PCEM | K_SSEM | K_LSEM;
    s->irptl = 0; s->imask = 3; s->pending = 0; s->npc = s->nloop = s->nstatus = 0; s->g.curlcntr = 0xffffffffu; s->syscon = 0x10;
    if (getenv("NWK_SHARC")) fprintf(stderr, "[sharc %d] started\n", s->board);
}
