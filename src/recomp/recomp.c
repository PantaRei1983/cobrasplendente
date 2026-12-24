/* recomp.c -- the static recompiler. Finds the functions of a program (from the traceback table the IBM compiler leaves behind each one, then by
 * following branches), cuts them into blocks and writes one C function per function, made of the same op_ functions the interpreter uses, with
 * the opcode as a constant: the C compiler folds the decoding away.
 *
 * A C function holds the guest registers it uses in locals. It leaves (to the dispatcher in ppc.c) at every call, return and computed jump, and at
 * loop heads when the slice is over; so calls never nest on the host stack and any CPU can stop at any loop. */
#include "recomp.h"
#include "../ppc_dec.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint32_t lo, end; } Fn;
typedef struct {
    const RecCpu *cpu;
    Fn *fn; int nfn, cap;
    uint8_t *mark[4];                          /* per word: 1 = in a function, 2 = reached by following, 4 = block start, 8 = loop head, 16 = called */
} Rec;

static uint32_t be(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static int region_of(const Rec *r, uint32_t a) { for (int i = 0; i < r->cpu->nregions; i++) if (a - r->cpu->region[i].lo < r->cpu->region[i].size) return i; return -1; }
static uint32_t word(const Rec *r, uint32_t a) { const int i = region_of(r, a); return i < 0 ? 0 : be(r->cpu->region[i].image + (a - r->cpu->region[i].lo)); }
static uint8_t none;
static uint8_t *mark(const Rec *r, uint32_t a) { const int i = region_of(r, a); if (i < 0) { none = 0; return &none; } return &r->mark[i][(a - r->cpu->region[i].lo) >> 2]; }

/* ---- what an opcode does to the flow --------------------------------------------------------------------------------------------------- */
static bool target(uint32_t op, uint32_t pc, int id, uint32_t *t)
{
    if (id == I_b) { *t = (uint32_t)((int32_t)(op << 6) >> 6 & ~3) + (op & 2 ? 0 : pc); return true; }
    if (id == I_bc) { *t = (uint32_t)((int32_t)(int16_t)op & ~3) + (op & 2 ? 0 : pc); return true; }
    return false;
}
static bool always(uint32_t op) { return (op >> 21 & 0x14) == 0x14; }
static bool is_flow(int id) { return id >= I_b || id == I_bad; }
static bool ends(uint32_t op, int id) { return id == I_bad || id == I_rfi || id == I_rfci || (id == I_b && !(op & 1)) || ((id == I_bclr || id == I_bcctr || id == I_bc) && always(op) && !(op & 1)); }

static void add_fn(Rec *r, uint32_t lo, uint32_t end)
{
    if (r->nfn == r->cap) r->fn = realloc(r->fn, (size_t)(r->cap = r->cap ? 2 * r->cap : 1024) * sizeof *r->fn);
    r->fn[r->nfn++] = (Fn){ lo, end };
}
static int by_address(const void *a, const void *b) { const uint32_t x = ((const Fn *)a)->lo, y = ((const Fn *)b)->lo; return x < y ? -1 : x > y; }

static void from_tracebacks(Rec *r)
{
    for (int k = 0; k < r->cpu->nregions; k++) {
        const Region *g = &r->cpu->region[k];
        for (uint32_t t = 4; t + 24 < g->size; t += 4) {
            const uint8_t *d = g->image + t;
            if (be(d) || d[4] || d[5] || !(d[6] & 0x20) || (d[6] & 0x80)) continue;             /* version 0, C, holds its distance to the start */
            const uint32_t off = be(d + 12 + (d[10] || d[11] >> 1 ? 4 : 0));
            if (!off || off & 3 || off > t || off > 0x20000) continue;
            uint32_t a = t - off, bad = 0;
            for (; a < t; a += 4) if (r->mark[k][a >> 2] & 1 || ppc_decode(be(g->image + a)) == I_bad) bad++;
            if (bad > off / 64) continue;      /* not code: chance bytes */
            const int last = ppc_decode(be(d - 4));
            if (!ends(be(d - 4), last) && last != I_b && last != I_bcctr) continue;
            for (a = t - off; a < t; a += 4) r->mark[k][a >> 2] |= 1;
            add_fn(r, g->lo + t - off, g->lo + t);
        }
    }
}

typedef struct { uint32_t *a; int n, cap; } Stack;
static void push(Stack *s, uint32_t a) { if (s->n == s->cap) s->a = realloc(s->a, (size_t)(s->cap = s->cap ? 2 * s->cap : 1024) * 4); s->a[s->n++] = a; }

static bool whole(const Rec *r, uint32_t a)    /* only instructions from here to the next end, with branches that stay in the program */
{
    for (int i = 0; i < 0x1000; i++, a += 4) {
        const uint32_t op = word(r, a);
        const int id = ppc_decode(op);
        uint32_t t;
        if (!op || id == I_bad || (target(op, a, id, &t) && (region_of(r, t) < 0 || ppc_decode(word(r, t)) == I_bad))) return false;
        if (ends(op, id)) return true;
    }
    return false;
}

static void follow(Rec *r)                     /* code without a traceback table: assembly, start-up code, vectors */
{
    Stack s = { 0 };
    for (int i = 0; i < r->cpu->nentries; i++) push(&s, r->cpu->entry[i]);
    for (int i = 0; i < r->nfn; i++) for (uint32_t a = r->fn[i].lo; a < r->fn[i].end; a += 4) { const uint32_t op = word(r, a); uint32_t t; if (target(op, a, ppc_decode(op), &t)) push(&s, t); }
    for (int k = 0; k < r->cpu->nregions; k++) {                       /* pointers in the data to code nobody claims: behind a return or a gap */
        const Region *g = &r->cpu->region[k];
        for (uint32_t o = 0; o + 4 <= g->size; o += 4) {
            const uint32_t t = be(g->image + o);
            if (t & 3 || region_of(r, t) < 0 || t < 0x100 || *mark(r, t) & 1 || (*mark(r, o + g->lo) & 1)) continue;
            const uint32_t before = word(r, t - 4), first = word(r, t);
            if (!first || ppc_decode(first) == I_bad || (before && before != 0x4e800020 && before != 0x4e800420 && before != 0x4c000064)) continue;
            push(&s, t); *mark(r, t) |= 16;
        }
    }
    for (int k = 0; k < r->cpu->nregions; k++) {                       /* Fighting Wu-Shu's have no tables: a function begins where another ends, perhaps after zeros */
        const Region *g = &r->cpu->region[k];
        bool code = false;                     /* the last word that is not zero ends a function */
        for (uint32_t o = 0; o + 4 <= g->size; o += 4) {
            const uint32_t w = be(g->image + o);
            if (!w) continue;
            if (code && !(r->mark[k][o >> 2] & 1) && whole(r, g->lo + o)) push(&s, g->lo + o);
            const int id = ppc_decode(w);
            uint32_t t;
            code = id != I_bad && ends(w, id) && (!target(w, g->lo + o, id, &t) || region_of(r, t) >= 0);
        }
    }
    while (s.n) {
        uint32_t a = s.a[--s.n];
        while (region_of(r, a) >= 0 && !(*mark(r, a) & 3)) {
            const uint32_t op = word(r, a);
            const int id = ppc_decode(op);
            uint32_t t;
            if (id == I_bad || !op) break;
            *mark(r, a) |= 2;
            if (target(op, a, id, &t)) { push(&s, t); if (op & 1) *mark(r, t) |= 16; }
            if (ends(op, id)) { if (id == I_bcctr) push(&s, a + 4); break; }              /* the cases of a switch lie behind its jump */
            a += 4;
        }
    }
    free(s.a);
    for (int k = 0; k < r->cpu->nregions; k++) {
        const Region *g = &r->cpu->region[k];
        for (uint32_t o = 0; o < g->size; ) {
            if (!(r->mark[k][o >> 2] & 2)) { o += 4; continue; }
            const uint32_t b = o;
            do o += 4; while (o < g->size && r->mark[k][o >> 2] & 2 && !(r->mark[k][o >> 2] & 16) && o - b < 0x4000);
            add_fn(r, g->lo + b, g->lo + o);
        }
    }
    qsort(r->fn, (size_t)r->nfn, sizeof *r->fn, by_address);
}

static void blocks(Rec *r)
{
    for (int i = 0; i < r->cpu->nentries; i++) *mark(r, r->cpu->entry[i]) |= 4;
    for (int i = 0; i < r->nfn; i++) {
        const Fn *f = &r->fn[i];
        *mark(r, f->lo) |= 4;
        for (uint32_t a = f->lo; a < f->end; a += 4) {
            const uint32_t op = word(r, a);
            const int id = ppc_decode(op);
            uint32_t t;
            if (is_flow(id) && a + 4 < f->end) *mark(r, a + 4) |= 4;
            if (target(op, a, id, &t)) { *mark(r, t) |= 4; if (t <= a && t >= f->lo) *mark(r, t) |= 8; }
        }
    }
}

/* a block that begins with something only the interpreter does is no entry: the dispatcher would come back to it for ever */
static bool entry(const Rec *r, uint32_t a)
{
    if (!(*mark(r, a) & 4)) return false;
    const int id = ppc_decode(word(r, a));
    return !(id == I_bad || id == I_sc || id == I_rfi || id == I_rfci || id == I_tw || id == I_twi);
}

/* ---- C out ------------------------------------------------------------------------------------------------------------------------------- */
typedef struct { uint32_t r, f; uint8_t cr; bool lr, ctr, ca, so, ov, bc, fpscr, whole; } Uses;      /* what a function touches */

static void uses(Uses *u, uint32_t op, int id)
{
    const uint32_t d = op >> 21 & 31, a = op >> 16 & 31, b = op >> 11 & 31, x = op >> 6 & 31, prim = op >> 26;
    const bool rc = op & 1;
    switch (id) {
    case I_lswi: case I_stswi: case I_lswx: case I_stswx: case I_mcrxr: u->whole = true; return;
    case I_lmw: case I_stmw: for (uint32_t i = d; i < 32; i++) u->r |= 1u << i; u->r |= 1u << a; return;
    case I_b: if (rc) u->lr = true; return;
    case I_bc: case I_bclr: case I_bcctr:
        if (rc || id == I_bclr) u->lr = true;
        if (id == I_bcctr || !(d & 4)) u->ctr = true;
        if (!(d & 16)) u->cr |= 1u << (a >> 2);
        return;
    case I_mfcr: u->cr = 0xff; u->r |= 1u << d; return;
    case I_mtcrf: for (int i = 0; i < 8; i++) if (op & (0x80000u >> i)) u->cr |= 1u << i; u->r |= 1u << d; return;
    case I_crand: case I_cror: case I_crxor: case I_crnand: case I_crnor: case I_creqv: case I_crandc: case I_crorc: case I_mcrf: u->cr |= 1u << (d >> 2) | 1u << (a >> 2) | 1u << (b >> 2); return;
    case I_mfspr: case I_mtspr: case I_mftb: {
        const uint32_t n = a | b << 5;
        u->r |= 1u << d;
        if (n == 8) u->lr = true; else if (n == 9) u->ctr = true; else if (n == 1) u->ca = u->so = u->ov = u->bc = true;
        return; }
    case I_cmpwi: case I_cmplwi: case I_cmpw: case I_cmplw: u->cr |= 1u << (d >> 2); u->so = true; u->r |= 1u << a; if (prim == 31) u->r |= 1u << b; return;
    case I_fcmp: u->cr |= 1u << (d >> 2); u->fpscr = true; u->f |= 1u << a | 1u << b; return;
    case I_mffs: case I_mtfsf: case I_mtfsfi: case I_mtfsb0: case I_mtfsb1: case I_mcrfs: u->fpscr = true; u->f |= 1u << d | 1u << b; u->cr |= 2 | 1u << (d >> 2); return;
    case I_twi: u->r |= 1u << a; return;
    case I_tw: u->r |= 1u << a | 1u << b; return;
    case I_stwcxr: u->so = true; u->cr |= 1; break;
    }
    if (prim == 59 || prim == 63) { u->f |= 1u << d | 1u << a | 1u << b | 1u << x; if (rc) { u->cr |= 2; } u->fpscr = true; return; }
    if (prim >= 48) { u->f |= 1u << d; u->r |= 1u << a; return; }
    if (prim < 31) {
        u->r |= 1u << d | 1u << a; if (prim == 23) u->r |= 1u << b;
        if (prim == 8 || prim == 12 || prim == 13) u->ca = true;
        if (prim == 13 || prim == 28 || prim == 29 || ((prim == 20 || prim == 21 || prim == 23) && rc)) { u->cr |= 1; u->so = true; }
        return;
    }
    if (prim > 31) { u->r |= 1u << d | 1u << a; return; }
    if (id >= I_lfs && id <= I_stfiwx) { u->f |= 1u << d; u->r |= 1u << a | 1u << b; return; }
    u->r |= 1u << d | 1u << a | 1u << b;
    if (rc) { u->cr |= 1; u->so = true; }
    if (op & 0x400) u->ov = u->so = true;
    switch (id) { case I_addc: case I_adde: case I_addze: case I_addme: case I_subfc: case I_subfe: case I_subfze: case I_subfme: case I_sraw: case I_srawi: u->ca = true; }
}

static void save_load(FILE *o, const Uses *u, bool save)
{
    const char *a = save ? "c->g." : "L.", *b = save ? "L." : "c->g.";
    fputs("    ", o);
    for (int i = 0; i < 32; i++) if (u->r >> i & 1) fprintf(o, "%sr[%d] = %sr[%d]; ", a, i, b, i);
    for (int i = 0; i < 32; i++) if (u->f >> i & 1) fprintf(o, "%sf[%d] = %sf[%d]; ", a, i, b, i);
    for (int i = 0; i < 8; i++) if (u->cr >> i & 1) fprintf(o, "%scr[%d] = %scr[%d]; ", a, i, b, i);
    const struct { bool u; const char *n; } t[] = { { u->lr, "lr" }, { u->ctr, "ctr" }, { u->ca, "ca" }, { u->so, "so" }, { u->ov, "ov" }, { u->bc, "bc" }, { u->fpscr, "fpscr" } };
    for (int i = 0; i < 7; i++) if (t[i].u) fprintf(o, "%s%s = %s%s; ", a, t[i].n, b, t[i].n);
    fputc('\n', o);
}

static void go(FILE *o, const Fn *f, uint32_t t) { if (t >= f->lo && t < f->end) fprintf(o, "goto L_%08x;", t); else fprintf(o, "{ np = 0x%08xu; goto out; }", t); }

/* A loop of one block that only reads memory and compares spins until another CPU or an interrupt changes something, and neither can within this
 * slice: the rest of the slice is given up. Only for real memory and Cpu.still: reading another register can matter. */
static bool idle_loop(const Rec *r, uint32_t head, uint32_t end, char *cond, size_t n)
{
    uint32_t written = 0, bases = 0;
    cond[0] = 0;
    for (uint32_t a = head; a < end; a += 4) {
        const uint32_t op = word(r, a), d = op >> 21 & 31, ra = op >> 16 & 31, rb = op >> 11 & 31;
        char t[96] = "";
        switch (ppc_decode(op)) {
        case I_nop: case I_cmpwi: case I_cmplwi: case I_cmpw: case I_cmplw: break;
        case I_lwz: case I_lbz: case I_lhz: case I_lha: snprintf(t, sizeof t, " && ppc_still(c, %s + %du)", ra ? "g->r[%u]" : "0u", (int)(int16_t)op); { char u[96]; snprintf(u, sizeof u, t, ra); strcpy(t, u); } bases |= ra ? 1u << ra : 0; written |= 1u << d; break;
        case I_lwzx: case I_lbzx: case I_lhzx: if (ra) snprintf(t, sizeof t, " && ppc_still(c, g->r[%u] + g->r[%u])", ra, rb); else snprintf(t, sizeof t, " && ppc_still(c, g->r[%u])", rb); bases |= (ra ? 1u << ra : 0) | 1u << rb; written |= 1u << d; break;
        case I_andi: case I_rlwinm: case I_extsb: case I_extsh: written |= 1u << ra; break;
        case I_mtcrf: break;
        default: return false;
        }
        if (strlen(cond) + strlen(t) + 1 > n) return false;
        strcat(cond, t);
    }
    return cond[0] && !(written & bases);
}

/* "read the time base, take the start away, compare with the length, again if less": a delay. Its end is known, so the time in between is skipped,
 * as far as this slice goes */
static bool delay_loop(const Rec *r, uint32_t head, uint32_t last, char *cond, size_t n)
{
    if (last != head + 12) return false;
    const uint32_t a = word(r, head), b = word(r, head + 4), c = word(r, head + 8), br = word(r, last);
    const int ia = ppc_decode(a);
    const uint32_t spr = (a >> 16 & 31) | (a >> 6 & 0x3e0);
    if (!((ia == I_mftb && spr == 268) || (ia == I_mfspr && spr == 0x3dd)) || ppc_decode(b) != I_subf || (b & 0x401) || ppc_decode(c) != I_cmplw) return false;
    const uint32_t t = a >> 21 & 31, s = b >> 16 & 31, d = b >> 21 & 31, len = c >> 11 & 31, f = c >> 23 & 7;
    if ((b >> 11 & 31) != t || (c >> 16 & 31) != d || s == t || s == d || len == t || len == d || (br >> 21 & 31) != 12 || (br >> 16 & 31) != 4 * f) return false;
    snprintf(cond, n, "ppc_delay(c, g->r[%u] + g->r[%u]); ", s, len);
    return true;
}

static uint64_t hash(const Rec *r, const Fn *f) { uint64_t h = 0xcbf29ce484222325ull; for (uint32_t a = f->lo; a < f->end; a += 4) h = (h ^ word(r, a)) * 0x100000001b3ull; return h; }

static void emit(const Rec *r, FILE *o, const Fn *f)
{
    Uses u = { 0 };
    for (uint32_t a = f->lo; a < f->end; a += 4) { const uint32_t op = word(r, a); uses(&u, op, ppc_decode(op)); }
    fprintf(o, "\nuint32_t f_%s_%08x(Cpu *c, uint32_t np)\n{\n", r->cpu->name, f->lo);
    if (u.whole) fputs("    Regs *const g = &c->g;\n", o);
    else { fputs("    Regs L, *const g = &L;\n", o); save_load(o, &u, false); }
    fputs("    switch (np) {\n", o);
    for (uint32_t a = f->lo; a < f->end; a += 4) if (entry(r, a)) fprintf(o, "    case 0x%08xu: goto L_%08x;\n", a, a);
    fputs("    default: goto out;\n    }\n", o);
    for (uint32_t a = f->lo; a < f->end; ) {
        uint32_t e = a;                        /* the block: a .. e, its last instruction the only one that may branch */
        do e += 4; while (e < f->end && !(*mark(r, e) & 4));
        const uint32_t last = word(r, e - 4);
        const int lid = ppc_decode(last);
        const bool stop = lid == I_bad || lid == I_sc || lid == I_rfi || lid == I_rfci || lid == I_tw || lid == I_twi;       /* left to the interpreter */
        const uint32_t body = is_flow(lid) ? e - 4 : e;
        fprintf(o, "L_%08x:\n", a);
        if (*mark(r, a) & 8) fprintf(o, "    if (UNLIKELY(c->left <= 0)) { np = 0x%08xu; goto out; }\n", a);
        if (stop ? body > a : true) fprintf(o, "    c->left -= %u;\n", ((stop ? body : e) - a) / 4);
        for (uint32_t p = a; p < body; p += 4) {
            const uint32_t op = word(r, p);
            const int id = ppc_decode(op);
            if (id == I_nop) continue;
            if (id == I_lmw || id == I_stmw) {
                fprintf(o, "    { const uint32_t a = %s%u%s + %du;", op >> 16 & 31 ? "g->r[" : "", op >> 16 & 31, op >> 16 & 31 ? "]" : "u", (int)(int16_t)op);
                for (uint32_t i = op >> 21 & 31, k = 0; i < 32; i++, k += 4) { if (id == I_lmw) fprintf(o, " g->r[%u] = LD32(c, a + %u);", i, k); else fprintf(o, " ST32(c, a + %u, g->r[%u]);", k, i); }
                fputs(" }\n", o);
                continue;
            }
            fprintf(o, "    op_%s(c, g, 0x%08xu);\n", ppc_names[id], op);
        }
        const uint32_t p = e - 4;
        uint32_t t;
        if (stop) fprintf(o, "    np = 0x%08xu; goto stop;\n", p);
        else if (lid == I_b) { target(last, p, lid, &t); if (last & 1) fprintf(o, "    g->lr = 0x%08xu; ", e); else fputs("    ", o); go(o, f, t); fputc('\n', o); }
        else if (lid == I_bc) {
            char cond[512];
            target(last, p, lid, &t);
            fprintf(o, "    if (br_cond(g, 0x%08xu)) { ", last);
            if (last & 1) fprintf(o, "g->lr = 0x%08xu; ", e);
            if (t == a && !(last & 1) && (last >> 21 & 4) && idle_loop(r, a, p, cond, sizeof cond)) fprintf(o, "if (c->left > 0%s) c->left = 0; ", cond);
            else if (t == a && !(last & 1) && delay_loop(r, a, p, cond, sizeof cond)) fputs(cond, o);
            go(o, f, t); fputs(" }\n", o);
            if (last & 1) fprintf(o, "    g->lr = 0x%08xu;\n", e);
        } else if (lid == I_bclr || lid == I_bcctr) {
            const char *s = lid == I_bclr ? "lr" : "ctr";
            fprintf(o, "    { const uint32_t t = g->%s & ~3u; ", s);
            if (lid == I_bclr && always(last)) { if (last & 1) fprintf(o, "g->lr = 0x%08xu; ", e); fputs("np = t; goto out; }\n", o); }
            else { fprintf(o, "const bool y = br_cond(g, 0x%08xu); ", last); if (last & 1) fprintf(o, "g->lr = 0x%08xu; ", e); fprintf(o, "if (y) { np = %s; goto out; } }\n", lid == I_bclr ? "t" : "g->ctr & ~3u"); }
        }
        if (e >= f->end && !stop) fprintf(o, "    np = 0x%08xu; goto out;\n", e);
        a = e;
    }
    fputs("stop: __attribute__((unused));\nout:\n", o);
    if (!u.whole) save_load(o, &u, true);
    fputs("    return np;\n}\n", o);
}

int recompile(const RecCpu *cpu, const char *dir, int files, int *instructions)
{
    Rec r = { .cpu = cpu };
    char path[1024];
    uint32_t total = 0, done = 0;
    for (int i = 0; i < cpu->nregions; i++) r.mark[i] = calloc(cpu->region[i].size / 4 + 1, 1);
    from_tracebacks(&r);
    follow(&r);
    blocks(&r);
    for (int i = 0; i < r.nfn; i++) total += (r.fn[i].end - r.fn[i].lo) / 4;
    int k = 0;
    for (int i = 0; i < files; i++) {
        snprintf(path, sizeof path, "%s/%s_%d.c", dir, cpu->name, i);
        FILE *o = fopen(path, "w");
        if (!o) return -1;
        fputs("/* written by the recompiler: do not edit, do not distribute (it is the game's program) */\n#include \"ppc_ops.h\"\n", o);
        for (; k < r.nfn && (i == files - 1 || done < (uint64_t)total * (i + 1) / files); k++) { emit(&r, o, &r.fn[k]); done += (r.fn[k].end - r.fn[k].lo) / 4; }
        fclose(o);
    }
    snprintf(path, sizeof path, "%s/%s_table.c", dir, cpu->name);
    FILE *o = fopen(path, "w");
    if (!o) return -1;
    fputs("/* written by the recompiler: do not edit, do not distribute */\n#include \"ppc.h\"\n", o);
    if (cpu->game) fprintf(o, "const char rec_game[] = \"%s\";\n", cpu->game);
    for (int i = 0; i < r.nfn; i++) fprintf(o, "uint32_t f_%s_%08x(Cpu *, uint32_t);\n", cpu->name, r.fn[i].lo);
    for (int i = 0; i < r.nfn; i++) { fprintf(o, "static const uint32_t e_%d[] = {", i); for (uint32_t a = r.fn[i].lo; a < r.fn[i].end; a += 4) if (entry(&r, a)) fprintf(o, "0x%xu,", a); fputs("};\n", o); }
    fprintf(o, "const RecFunc rec_%s[] = {\n", cpu->name);
    for (int i = 0; i < r.nfn; i++) fprintf(o, "    { f_%s_%08x, 0x%08xu, %u, 0x%016llxull, e_%d, sizeof e_%d / 4 },\n", cpu->name, r.fn[i].lo, r.fn[i].lo, (r.fn[i].end - r.fn[i].lo) / 4, (unsigned long long)hash(&r, &r.fn[i]), i, i);
    fprintf(o, "};\nconst int rec_%s_n = %d;\n", cpu->name, r.nfn);
    fclose(o);
    for (int i = 0; i < cpu->nregions; i++) free(r.mark[i]);
    free(r.fn);
    if (instructions) *instructions = (int)total;
    return r.nfn;
}
