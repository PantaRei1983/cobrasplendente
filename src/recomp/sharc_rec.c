/* sharc_rec.c -- the static recompiler for the NWK-TR games' SHARC program: from the chip's memory, as the game filled it, to C. As recomp.c does for the
 * PowerPCs: it follows the program from its beginnings and writes one C function for each run of code, made of the functions the interpreter uses too
 * (src/nwk/sharc_ops.h) with the instruction as a constant.
 *
 * A branch may be delayed: the two instructions behind it are carried out first. The end of a hardware loop is an address, tested where a DO says one is. What is
 * rare or awkward (interrupts' ends, IDLE, the stacks, loops that end on a branch) is left to the interpreter, one instruction, and then goes on here. */
#include "recomp.h"
#include "../nwk/sharc_ops.h"
#include <stdio.h>
#include <stdlib.h>

enum { LO = 0x20000, N = 0x8000, LEAD = 1, SEEN = 2, HEAD = 4 /* reached backwards */, END = 8, UNTIL = 16, NOT = 32 /* left to the interpreter */ };

static const Sharc *chip; static uint8_t mark[N]; static uint32_t top_of[N];
static uint64_t at(uint32_t a) { return pm_get(chip, a); }
static bool in(uint32_t a) { return a - LO < N; }
static bool late(uint64_t op, int kind) { return op >> 46 != 3 && op >> 26 & 1 && (kind == S_JUMP || kind == S_CALL || kind == S_RTS || kind == S_RTI); }
static bool always(uint64_t op) { return BITS(op, 33, 5) == 31; }
static bool target(uint64_t op, uint32_t pc, uint32_t *t)               /* of a jump or call that says it itself */
{
    const uint32_t k = op >> 39 & 0x1ff;
    if (k >> 6 == 7 || k >> 1 == 9) *t = pc + (uint32_t)((int32_t)((uint32_t)(op >> 27) << 26) >> 26);
    else if (k >> 1 == 6) *t = (uint32_t)op & 0xffffff; else if (k >> 1 == 7) *t = pc + (uint32_t)((int32_t)((uint32_t)op << 8) >> 8); else return false;
    *t &= 0xffffff;
    return true;
}
static bool sets_mode1(uint64_t op) { const uint32_t k = op >> 39 & 0x1ff; return k >> 1 == 0x14 ? BITS(op, 32, 4) == 11 && BITS(op, 37, 3) < 3 : k >> 1 == 0x0f && BITS(op, 32, 8) == 0x7b; }
static bool reads(uint64_t op) { const uint32_t k = op >> 39 & 0x1ff; return k >> 6 == 1 || k >> 6 == 2 || k >> 5 == 6 || k >> 5 == 8; }     /* memory, through a pointer */

static struct { uint32_t a[N * 4]; int n; } todo;
static void lead(uint32_t a) { if (!in(a)) return; uint8_t *const m = &mark[a - LO]; if (*m & LEAD) return; *m |= LEAD; if (todo.n < N * 4) todo.a[todo.n++] = a; }

static void find(void)
{
    for (uint32_t v = 0; v < 32; v++) lead(LO + 4 * v);
    while (todo.n) {
        uint32_t a = todo.a[--todo.n];
        for (; in(a) && !(mark[a - LO] & SEEN); a++) {
            const uint64_t op = at(a); const int kind = sharc_kind(op); uint32_t t; mark[a - LO] |= SEEN;
            if (kind == S_BAD) break;
            const uint32_t k = op >> 39 & 0x1ff;
            if (kind == S_DATA) {              /* an address in a constant: where a computed jump goes */
                if (k >> 1 == 0x0f && in((uint32_t)op)) lead((uint32_t)op);
                continue;
            }
            if (kind == S_DO) {
                const uint32_t e = (a + (uint32_t)((int32_t)((uint32_t)op << 8) >> 8)) & 0xffffff;
                if (in(e)) { mark[e - LO] |= (op >> 40 & 15) == 14 ? UNTIL : END; top_of[e - LO] = a + 1; lead(a + 1); lead(e + 1); if (in(a + 1)) mark[a + 1 - LO] |= HEAD; }
                continue;
            }
            const uint32_t next = a + (late(op, kind) ? 3 : 1);
            if (target(op, a, &t) && in(t)) { lead(t); if (t <= a) mark[t - LO] |= HEAD; }
            lead(next);
            if (late(op, kind)) { for (uint32_t i = a + 1; i < next && in(i); i++) mark[i - LO] |= SEEN; }
            break;
        }
    }
}
static int whole(void)                         /* what the interpreter keeps */
{
    int n = 0;
    for (uint32_t i = 0; i < N; i++) {
        if (!(mark[i] & SEEN)) continue;
        const uint32_t a = LO + i; const uint64_t op = at(a); const int kind = sharc_kind(op); n++;
        const bool end = mark[i] & (END | UNTIL);
        if (kind == S_IDLE || kind == S_RTI || kind == S_STACKS || kind == S_BAD || (kind != S_DATA && end)) mark[i] |= NOT;
        if (kind == S_JUMP && op >> 46 != 3 && op >> 24 & 1) mark[i] |= NOT;
        if (sets_mode1(op) && (end || i + 1 >= N || mark[i + 1] & (LEAD | END | UNTIL) || sharc_kind(at(a + 1)) != S_DATA || sets_mode1(at(a + 1)))) mark[i] |= NOT;
        if (late(op, kind)) for (uint32_t k = 1; k < 3; k++) if (i + k >= N || sharc_kind(at(a + k)) != S_DATA || mark[i + k] & (END | UNTIL) || sets_mode1(at(a + k))) mark[i] |= NOT;
        if (mark[i] & UNTIL) {                 /* its condition is of three instructions ago */
            const uint32_t t = top_of[i]; bool ok = true;
            if (a - t > 2) for (uint32_t k = 0; k < 3; k++) { if (sharc_kind(at(a - k)) != S_DATA || (k < 2 && mark[i - k] & LEAD)) ok = false; }
            if (!ok) for (uint32_t k = t - LO; k <= i; k++) mark[k] |= NOT;
        }
    }
    return n;
}

static void go(FILE *o, uint32_t lo, uint32_t end, uint32_t t) { if (t >= lo && t < end && mark[t - LO] & LEAD) fprintf(o, "goto L_%05x;", t); else fprintf(o, "{ np = 0x%05x; goto out; }", t); }
/* ---- an instruction as calls of the functions that do its parts */
static const uint8_t alus[] = { 0x01, 0x02, 0x05, 0x06, 0x09, 0x0a, 0x21, 0x22, 0x25, 0x26, 0x29, 0x2a, 0x30, 0x40, 0x41, 0x42, 0x43, 0x61, 0x62, 0x63, 0x81, 0x82, 0x89, 0x8a, 0x91, 0x92, 0xa1, 0xa2, 0xa5, 0xad, 0xb0, 0xbd, 0xc1, 0xc4, 0xc5, 0xc9, 0xd9, 0xcd, 0xdd, 0xca, 0xda, 0xe0, 0xe1, 0xe2, 0xe3 },
    mpys[] = { 0x14, 0x16, 0x30, 0x40, 0x70, 0x74, 0x76, 0xb0, 0xb2, 0xb4, 0xb6 }, shifts[] = { 0x00, 0x01, 0x02, 0x08, 0x09, 0x10, 0x11, 0x12, 0x13, 0x19, 0x1b, 0x30, 0x31, 0x32, 0x33 };
static bool known(const uint8_t *t, size_t n, uint32_t v) { return memchr(t, (int)v, n) != NULL; }
static void shift(FILE *o, uint32_t op, const char *y, uint32_t rn, uint32_t rx) { if (known(shifts, sizeof shifts, op)) fprintf(o, "shf_%02x(g, %s, %u, %u); ", op, y, rn, rx); else fprintf(o, "sharc_bad(s, \"shift\", %u); ", op); }
static void compute(FILE *o, uint32_t op)
{
    const uint32_t fn = op >> 12 & 0xff, rn = op >> 8 & 15, rx = op >> 4 & 15, ry = op & 15, k = op >> 16 & 0x3f; char y[20];
    if (!op) return;
    if (op & 0x400000) {
        if (k <= 1) fprintf(o, "mul_mr(g, 0x%x); ", op); else if (k == 4 || k == 5) fprintf(o, "mul_int(g, 0x%x); ", op); else if (k >= 0x30) fprintf(o, "mul_addsub(g, 0x%x); ", op);
        else if (k >= 0x18 && k <= 0x1f) fprintf(o, "mul_%02x(g, 0x%x); ", k, op); else fprintf(o, "sharc_bad(s, \"multifunction\", 0x%x); ", op);
        return;
    }
    switch (op >> 20 & 3) {
    case 0: if (fn >= 0xf0 || (fn >= 0x70 && fn < 0x80)) { fprintf(o, "alu_addsub_%c(g, %u, %u, %u, %u); ", fn >= 0xf0 ? 'f' : 'i', rn, fn & 15, rx, ry); return; }
        if (known(alus, sizeof alus, fn)) { fprintf(o, "alu_%02x(g, %u, %u, %u); ", fn, rn, rx, ry); return; } break;
    case 1: if (known(mpys, sizeof mpys, fn)) { fprintf(o, "mpy_%02x(g, %u, %u, %u); ", fn, rn, rx, ry); return; } break;
    case 2: snprintf(y, sizeof y, "g->r[%u]", ry); shift(o, fn >> 2, y, rn, rx); return;
    }
    fprintf(o, "sharc_bad(s, \"compute\", 0x%x); ", op);
}
static const char *ureg(uint32_t u)            /* a register's value */
{
    static char t[4][60]; static int k; char *const c = t[k = (k + 1) & 3]; static const char *const set[5] = { "r", "i", "", "l", "b" };
    if (u < 0x50 && u >> 4 != 2) snprintf(c, 60, "g->%s[%u]", set[u >> 4], u & 15); else if (u >> 4 == 2 && !(u & 8)) snprintf(c, 60, "g->m[%u]", u & 15); else snprintf(c, 60, "UGET(s, g, 0x%02x)", u);
    return c;
}
static void set(FILE *o, uint32_t u, const char *v)
{
    static const char *const file[5] = { "r", "i", "m", "l", "b" };
    if (u < 0x40) fprintf(o, "g->%s[%u] = %s; ", file[u >> 4], u & 15, v); else if (u < 0x50) fprintf(o, "g->b[%u] = g->i[%u] = %s; ", u & 15, u & 15, v); else fprintf(o, "USET(s, g, 0x%02x, %s); ", u, v);
}
static bool cond(FILE *o, uint32_t k) { if (k == 31) return false; fprintf(o, "if (IF(s, g, %u)) { ", k); return true; }
static void move(FILE *o, bool prog, bool out, uint32_t u, const char *a, const char *v)      /* one register and memory; v: its value before the instruction */
{
    char t[200];
    if (prog && u == 0xdb) { if (out) fprintf(o, "PMW48(s, %s, g->px); s->loaded = true; ", a); else fprintf(o, "g->px = PMR48(s, %s); ", a); return; }
    if (out) { fprintf(o, "%s(s, %s, %s); ", prog ? "PMW" : "DMW", a, v); return; }
    snprintf(t, sizeof t, "%s(s, %s)", prog ? "PMR" : "DMR", a); set(o, u, t);
}
static void data(FILE *o, uint32_t pc)
{
    const uint64_t op = at(pc); const uint32_t k = op >> 39 & 0x1ff, cu = (uint32_t)op & 0x7fffff, c = BITS(op, 33, 5); char a[80];
    if (!op) return;
    fputs("    ", o);
    if (reads(op)) fprintf(o, "s->pc = 0x%05x; ", pc);
    if (k >> 6 == 1) {
        const uint32_t pd = BITS(op, 23, 4), dd = BITS(op, 33, 4), pi = BITS(op, 30, 3) + 8, pm = BITS(op, 27, 3) + 8, di = BITS(op, 41, 3), dm = BITS(op, 38, 3);
        fprintf(o, "{ const uint32_t vp = g->r[%u], vd = g->r[%u]; (void)vp; (void)vd; ", pd, dd); compute(o, cu);
        if (op >> 37 & 1) fprintf(o, "PMW(s, g->i[%u], vp); ", pi); else fprintf(o, "g->r[%u] = PMR(s, g->i[%u]); ", pd, pi);
        fprintf(o, "step(g, %u, g->m[%u]); ", pi, pm);
        if (op >> 44 & 1) fprintf(o, "DMW(s, g->i[%u], vd); ", di); else fprintf(o, "g->r[%u] = DMR(s, g->i[%u]); ", dd, di);
        fprintf(o, "step(g, %u, g->m[%u]); }", di, dm);
    } else if (k >> 6 == 2 || k >> 5 == 6) {
        const bool far_ = k >> 6 == 2, prog = far_ ? op >> 32 & 1 : op >> 40 & 1, out = far_ ? op >> 31 & 1 : op >> 39 & 1, post = far_ ? op >> 44 & 1 : op >> 38 & 1; const uint32_t i = BITS(op, 41, 3) + 8 * prog, m = BITS(op, 38, 3) + 8 * prog, u = far_ ? BITS(op, 23, 8) : BITS(op, 23, 4);
        char by[40]; if (far_) snprintf(by, sizeof by, "g->m[%u]", m); else snprintf(by, sizeof by, "0x%xu", (uint32_t)((int32_t)((uint32_t)(op >> 27) << 26) >> 26));
        const bool y = cond(o, c); fputs("{ ", o);
        const bool px = prog && u == 0xdb;
        if (out && !px) fprintf(o, "const uint32_t v = %s; ", ureg(u));
        compute(o, cu);
        fprintf(o, "const uint32_t by = %s, a = g->i[%u]%s; (void)by; ", by, i, post ? "" : " + by");
        move(o, prog, out, u, "a", "v");
        if (post) fprintf(o, "step(g, %u, by); ", i);
        fputs(y ? "} }" : "}", o);
    } else if (k >> 5 == 7) {
        const bool y = cond(o, BITS(op, 31, 5));
        fprintf(o, "{ const uint32_t v = %s; ", ureg(BITS(op, 36, 8))); compute(o, cu); set(o, BITS(op, 23, 8), "v"); fputs(y ? "} }" : "}", o);
    } else if (k >> 5 == 8) {
        const bool prog = op >> 32 & 1, out = op >> 31 & 1; const uint32_t i = BITS(op, 41, 3) + 8 * prog, m = BITS(op, 38, 3) + 8 * prog, d = BITS(op, 23, 4);
        const bool y = cond(o, c);
        if (out) fprintf(o, "{ const uint32_t v = g->r[%u]; ", d); else fputs("{ ", o);
        snprintf(a, sizeof a, "0x%x", BITS(op, 8, 8) | BITS(op, 27, 4) << 8); shift(o, BITS(op, 16, 6), a, BITS(op, 4, 4), BITS(op, 0, 4));
        snprintf(a, sizeof a, "g->i[%u]", i); move(o, prog, out, d, a, "v"); fprintf(o, "step(g, %u, g->m[%u]); ", i, m);
        fputs(y ? "} }" : "}", o);
    } else if (k >> 5 == 9) {
        const bool prog = op >> 37 & 1; const uint32_t i = BITS(op, 41, 3) + 8 * prog, m = BITS(op, 38, 3) + 8 * prog;
        fprintf(o, "%s(s, g->i[%u], 0x%xu); step(g, %u, g->m[%u]);", prog ? "PMW" : "DMW", i, (uint32_t)op, i, m);
    } else if (k >> 6 == 5) {
        const bool prog = op >> 44 & 1; const uint32_t i = BITS(op, 41, 3) + 8 * prog, u = BITS(op, 32, 8);
        snprintf(a, sizeof a, "g->i[%u] + 0x%xu", i, (uint32_t)op); move(o, prog, op >> 40 & 1, u, a, ureg(u));
    } else switch (k >> 1) {
    case 0x01: { const bool y = cond(o, c); compute(o, cu); if (y) fputs("}", o); break; }
    case 0x02: { const bool y = cond(o, c); snprintf(a, sizeof a, "0x%x", BITS(op, 8, 8) | BITS(op, 27, 4) << 8); shift(o, BITS(op, 16, 6), a, BITS(op, 4, 4), BITS(op, 0, 4)); if (y) fputs("}", o); break; }
    case 0x04: { const bool y = cond(o, c); const uint32_t w = op >> 38 & 1 ? 8 : 0; compute(o, cu); fprintf(o, "step(g, %u, g->m[%u]); ", BITS(op, 30, 3) + w, BITS(op, 27, 3) + w); if (y) fputs("}", o); break; }
    case 0x0f: snprintf(a, sizeof a, "0x%xu", (uint32_t)op); set(o, BITS(op, 32, 8), a); break;
    case 0x10: case 0x11: case 0x12: case 0x13: { const uint32_t u = BITS(op, 32, 8); snprintf(a, sizeof a, "0x%xu", (uint32_t)op); move(o, op >> 41 & 1, op >> 40 & 1, u, a, ureg(u)); break; }
    case 0x16: fprintf(o, "step(g, %u, 0x%xu);", BITS(op, 32, 3) + (op >> 38 & 1 ? 8 : 0), (uint32_t)op); break;
    case 0x00: break;
    default: fprintf(o, "sharc_data(s, g, 0x%012llxull);", (unsigned long long)op);
    }
    fputc('\n', o);
}
/* a branch: `y` says if it is taken, t where to, for one that is computed */
static void branch(FILE *o, uint32_t pc, int kind, bool fixed)
{
    const uint64_t op = at(pc); const uint32_t k = op >> 39 & 0x1ff, cu = (uint32_t)op & 0x7fffff, c = BITS(op, 33, 5); const bool with = k >> 1 >= 8, other = op >> 25 & 1;
    fputs("    { uint32_t t = 0; (void)t; ", o);
    if (c == 31) fputs("const bool y = true; ", o); else fprintf(o, "const bool y = IF(s, g, %u); ", c);
    if (k >> 7 == 3) {
        const uint32_t d = BITS(op, 23, 4), i = BITS(op, 41, 3), m = BITS(op, 38, 3);
        fputs("if (y) { ", o); if (!fixed) fprintf(o, "t = (g->i[%u] + g->m[%u]) & 0xffffff; ", 8 + BITS(op, 30, 3), 8 + BITS(op, 27, 3));
        fprintf(o, "} else { const uint32_t v = g->r[%u]; (void)v; ", d); compute(o, cu);
        if (op >> 44 & 1) fprintf(o, "DMW(s, g->i[%u], v); ", i); else fprintf(o, "g->r[%u] = DMR(s, g->i[%u]); ", d, i);
        fprintf(o, "step(g, %u, g->m[%u]); }\n", i, m);
        return;
    }
    if (with && other && cu) { fputs("if (!y) { ", o); compute(o, cu); fputs("} ", o); }
    fputs("if (y) { ", o);
    if (with && !other) compute(o, cu);
    if (kind == S_RTS) fputs("t = pop_pc(s, g); ", o); else if (!fixed) fprintf(o, "t = (g->i[%u] + g->m[%u]) & 0xffffff; ", 8 + BITS(op, 30, 3), 8 + BITS(op, 27, 3));
    if (kind == S_CALL) fprintf(o, "push_pc(s, g, 0x%05x); ", pc + (late(op, kind) ? 3 : 1));
    if (kind == S_JUMP && op >> 38 & 1) fputs("pop_pc(s, g); pop_loop(s, g); ", o);
    fputs("}\n", o);
}

static void emit(FILE *o, uint32_t lo, uint32_t end)
{
    fprintf(o, "\nuint32_t sf_%05x(Sharc *s, uint32_t np)\n{\n    SRegs L = s->g, *const g = &L; uint32_t was __attribute__((unused)) = 0;\nagain:\n    switch (np) {\n", lo);
    for (uint32_t a = lo; a < end; a++) if (mark[a - LO] & LEAD && !(mark[a - LO] & NOT)) fprintf(o, "    case 0x%05x: goto L_%05x;\n", a, a);
    fputs("    default: goto out;\n    }\n", o);
    int n = 0; bool open = false;              /* instructions not yet counted; the last one goes on to the next */
#define COUNT() do { if (n) fprintf(o, "    SPENT(%d);\n", n); n = 0; } while (0)
    for (uint32_t a = lo; a < end; a++) {
        const uint8_t m = mark[a - LO]; const uint64_t op = at(a); const int kind = sharc_kind(op);
        if (m & LEAD) { COUNT(); fprintf(o, "L_%05x:\n", a); open = true; if (m & HEAD) fprintf(o, "    if (UNLIKELY(s->left <= 0)) { np = 0x%05x; goto out; }\n", a); }
        if (!open) continue;
        if (m & NOT || !(m & SEEN)) { COUNT(); fprintf(o, "    np = 0x%05x; goto out;\n", a); open = false; continue; }
        if (a + 2 < end && mark[a + 2 - LO] & UNTIL && a + 2 - top_of[a + 2 - LO] > 2) fputs("    was = g->astat;\n", o);
        if (m & (END | UNTIL)) {
            const uint32_t t = top_of[a - LO]; n++;
            if (m & END) fprintf(o, "    { const bool r = LOOP(s, g, 0x%05x);\n", a); else fprintf(o, "    { const bool r = LOOP_UNTIL(s, g, 0x%05x, %s);\n", a, a - t > 2 ? "was" : "g->astat");
            data(o, a); COUNT();
            fprintf(o, "    if (r) { if (LIKELY(top_pc(s) == 0x%05x)) ", t); go(o, lo, end, t); fputs(" np = top_pc(s); goto again; } }\n", o);
        } else if (kind == S_DATA) {
            data(o, a); n++;
            if (sets_mode1(op)) { a++; data(o, a); n++; fputs("    mode1_now(s, g);\n", o); }
        } else if (kind == S_DO) { fprintf(o, "    DO_LOOP(s, g, 0x%012llxull, 0x%05x);\n", (unsigned long long)op, a); n++; }
        else {
            const bool two = late(op, kind); uint32_t t; const bool fixed = target(op, a, &t);
            branch(o, a, kind, fixed); n++;
            if (two) { data(o, a + 1); data(o, a + 2); n += 2; }
            COUNT();
            fputs("    if (y) ", o); if (fixed) go(o, lo, end, t); else fputs("{ np = t; goto again; }", o); fputs(" }\n", o);
            if (two) { fprintf(o, "    "); go(o, lo, end, a + 3); fputc('\n', o); open = false; }
        }
        if (a + 1 >= end && open) { COUNT(); fprintf(o, "    np = 0x%05x; goto out;\n", a + 1); open = false; }
    }
    fputs("out: __attribute__((unused));\n    s->g = L;\n    return np;\n}\n", o);
}

int recompile_sharc(const Sharc *program, const char *dir, int files, int *instructions)
{
    typedef struct { uint32_t lo, end; } Run;
    static Run run[4096]; int nrun = 0; char path[1024];
    chip = program; memset(mark, 0, sizeof mark); todo.n = 0;
    /* the tables of the program's own commands: addresses of code in data memory */
    for (uint32_t i = 0x8000; i < 0x10000; i++) { const uint32_t v = program->block[1][i & 0x7fff]; if (in(v) && sharc_kind(at(v)) != S_BAD && at(v) && i - 0x8000 >= 0x200 && i - 0x8000 < 0x400) lead(v); }
    find();
    const int total = whole();
    for (uint32_t i = 0; i < N; ) {
        if (!(mark[i] & SEEN)) { i++; continue; }
        const uint32_t b = i; uint32_t cut = 0;
        while (i < N && mark[i] & SEEN) {
            if (i > b && mark[i] & LEAD) { const uint64_t p = at(LO + i - 1), q = i > 2 ? at(LO + i - 3) : 0; const int kp = sharc_kind(p), kq = sharc_kind(q);
                if ((kp == S_JUMP || kp == S_RTS || kp == S_RTI) && always(p) && !late(p, kp) || (kq == S_JUMP || kq == S_RTS) && always(q) && late(q, kq)) cut = i;
                if (cut == i && i - b > 400) break;
            }
            if (i - b >= 1600 && mark[i] & LEAD) break;
            i++;
        }
        run[nrun++] = (Run){ LO + b, LO + i };
        if (nrun == 4096) break;
    }
    int k = 0; long done = 0;
    for (int f = 0; f < files; f++) {
        snprintf(path, sizeof path, "%s/sharc_%d.c", dir, f);
        FILE *const o = fopen(path, "w"); if (!o) return -1;
        fputs("/* written by the recompiler: do not edit, do not distribute (it is the game's program) */\n#include \"sharc_ops.h\"\n", o);
        for (; k < nrun && (f == files - 1 || done < (long)total * (f + 1) / files); k++) { emit(o, run[k].lo, run[k].end); done += run[k].end - run[k].lo; }
        fclose(o);
    }
    snprintf(path, sizeof path, "%s/sharc_table.c", dir);
    FILE *const o = fopen(path, "w"); if (!o) return -1;
    fputs("/* written by the recompiler: do not edit, do not distribute */\n#include \"sharc.h\"\n", o);
    for (int i = 0; i < nrun; i++) fprintf(o, "uint32_t sf_%05x(Sharc *, uint32_t);\n", run[i].lo);
    for (int i = 0; i < nrun; i++) { fprintf(o, "static const uint32_t e_%d[] = {", i); int n = 0; for (uint32_t a = run[i].lo; a < run[i].end; a++) if (mark[a - LO] & LEAD && !(mark[a - LO] & NOT)) { fprintf(o, "0x%x,", a); n++; } fprintf(o, "0};\nenum { n_%d = %d };\n", i, n); }
    fputs("const SharcFunc rec_sharc[] = {\n", o);
    for (int i = 0; i < nrun; i++) { uint64_t h = 0xcbf29ce484222325ull; for (uint32_t a = run[i].lo; a < run[i].end; a++) h = (h ^ at(a)) * 0x100000001b3ull; fprintf(o, "    { sf_%05x, 0x%05x, %u, 0x%016llxull, e_%d, n_%d },\n", run[i].lo, run[i].lo, run[i].end - run[i].lo, (unsigned long long)h, i, i); }
    fprintf(o, "};\nconst int rec_sharc_n = %d;\n", nrun);
    fclose(o);
    if (instructions) *instructions = total;
    return nrun;
}
