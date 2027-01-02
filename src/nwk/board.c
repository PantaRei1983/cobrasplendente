/* board.c -- the NWK-TR board: memory, the video boards' glue (after MAME's konppc.cpp and nwk-tr.cpp, BSD-3-Clause, copyright Ville Linde), converter, clock, time.
 * Everything runs on one thread, in turns: the 403, the two SHARCs, the 68000. */
#include "nwk.h"
#include "voodoo.h"
#include "between.h"
#include "../board.h"
#include "../files.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

const NwkGame *nwk; NwkInputs nwk_in = { .wheel = 0x800 };
Cpu cpu_sub; Sharc sharc[2];
uint8_t nwk_ram[0x400000];
int64_t nwk_ticks; uint32_t nwk_frames; int nwk_shown; uint32_t nwk_model, nwk_list_words; int nwk_quick = 3; static uint32_t list_words; bool nwk_original, nwk_slow, nwk_sixty; bool (*nwk_draw_between)(bool begin); float nwk_wide = 1; char nwk_failure[400];
static uint8_t rom_prog[0x200000], rom_data[0x800000], rom_snd[0x80000], rom_clock[0x2000], rom_key[0x224]; static uint32_t rom_tex[0x200000];
static uint8_t nvram[0x2000], motor;
static bool logging;
enum { TICKS = 800000000, FRAME = 14490000, LINES = 450, SHOWN = 400, SLICE = 80000 };
static int64_t line_from, sharc_at[2]; static bool blank;

/* what the shared files of the Cobra ask for and is not here */
void board_log(const char *fmt, ...) { if (!logging) return; va_list a; va_start(a, fmt); vfprintf(stderr, fmt, a); va_end(a); fputc('\n', stderr); }
void board_jvs(uint8_t b) { (void)b; }

/* ---- a video board ------------------------------------------------------------------------------------------------------------------------------ */
typedef struct {
    Voodoo *v;
    uint32_t shared[2][0x4000], from_ppc[2], from_dsp[2]; int bank; uint8_t state; bool pci, out3d;
    uint32_t sel, fifo[0x200], ram[0x2000], bridge[0x40], data[0x100000], more[0x100000], rd, wr;
} Cg;
static Cg cg[2]; static int cg_id; static uint8_t sys7;

static uint32_t fifo_r(Cg *c, Sharc *s) { s->flag[1] = c->rd >= 0x100; s->flag[2] = c->rd < 0x1ff; const uint32_t v = c->fifo[c->rd]; c->rd = (c->rd + 1) & 0x1ff; return v; }
static void fifo_w(Cg *c, Sharc *s, uint32_t v) { s->flag[1] = c->wr < 0xff; s->flag[2] = 1; c->fifo[c->wr] = v; c->wr = (c->wr + 1) & 0x1ff; }

/* A wider screen: command 3 of the SHARC's lists places a view, in 16-bit words: its middle (x, y), half its width and height, the focal lengths across and
 * down (negative). A view as wide as the screen gets a shorter focal length across; the SHARC itself then draws, and leaves out, what a wider picture shows, and
 * the renderer gives it its real width. Smaller views are left alone: the renderer narrows them, like the rest of the 2D parts */
static uint32_t view_at[2];                    /* where in its program the command's words are read, one instruction each */
static void view_find(int b) { if (view_at[b] && pm_get(&sharc[b], view_at[b] + 4) == 0x587e070ca750ull) return; view_at[b] = 0; for (uint32_t a = 0x20100; a < 0x20200; a++) if (pm_get(&sharc[b], a + 4) == 0x587e070ca750ull && pm_get(&sharc[b], a + 5) == 0x887e271200aeull) view_at[b] = a; }
static uint32_t shared_r(const Cg *c, uint32_t a) { const uint32_t w = c->shared[c->bank ^ 1][a >> 1 & 0x3fff]; return a & 1 ? w & 0xffff : w >> 16; }
static uint32_t view_r(const Cg *c, uint32_t a, uint32_t n)
{
    const int v = (int16_t)shared_r(c, a), x = n == 0 ? v : (int16_t)shared_r(c, a - n), w = (int16_t)shared_r(c, a - n + 2);
    const bool all = x - w <= 0 && x + w >= 512;
    if (n == 4 && all) return (uint32_t)lroundf((float)v / nwk_wide) & 0xffff;
    return (uint32_t)v & 0xffff;
}

/* A picture between two of the game's (between.h). When the 403 hands over a list, the video board's state is kept, and from then on what its memories held before
 * each write. In the next frame, with the list worked through, all goes back to where it was and the SHARC works through it again, with everything half way. After
 * that everything is again as the game's own picture left it */
static struct { Sharc s; Voodoo v; uint32_t sel, fifo[0x200], ram[0x2000], bridge[0x40], rd, wr, from_dsp[2]; } was, after;
static struct { uint32_t *at, old; int8_t unit; } *undo; static int nundo, room; static bool kept, again; static uint32_t kept_at;
static void keep(Voodoo *v, int unit, uint32_t *at)
{
    (void)v;
    if (nundo == room) { room = room ? 2 * room : 4096; void *const p = realloc(undo, (size_t)room * sizeof *undo); if (!p) { kept = false; voodoo_undo = NULL; room = nundo; return; } undo = p; }
    undo[nundo].at = at; undo[nundo].old = *at; undo[nundo++].unit = (int8_t)unit;
}
static void keep_not(Voodoo *v, int unit, uint32_t *at) { (void)v; (void)unit; (void)at; }             /* textures are the same in both */
#define ALL_OF(X) X(sel) X(fifo) X(ram) X(bridge) X(rd) X(wr) X(from_dsp)
#define TO(f) memcpy(&k->f, &c->f, sizeof c->f);
#define FRO(f) memcpy(&c->f, &k->f, sizeof c->f);
static void state(__typeof__(was) *k, bool back)
{
    Cg *const c = &cg[0];
    if (back) { const uint32_t n = sharc[0].loads; sharc[0] = k->s; if (n != k->s.loads) sharc[0].loaded = true; voodoo_back(c->v, &k->v); ALL_OF(FRO) } else { k->s = sharc[0]; k->v = *c->v; ALL_OF(TO) }
}
static void between_begin(void)                /* the 403 has just told the SHARC of a new list */
{
    kept = nwk_sixty && nwk_draw_between && between_knows(&sharc[0]);
    voodoo_undo = kept ? keep : NULL; nundo = 0;
    if (!kept) return;
    between_list(); state(&was, false); kept_at = nwk_frames;
}
static void far_begin(bool new);
static bool at_rest(const Sharc *s) { return s->idle && !s->pending && !(s->dma_status | (uint32_t)s->dma_start[0] | (uint32_t)s->dma_start[1]); }
static void between_draw(void)                 /* at the start of a frame */
{
    if (!kept || nwk_frames != kept_at + 1 || !at_rest(&sharc[0])) return;
    kept = false; voodoo_undo = NULL;
    between_work_out();
    state(&after, false);
    const int own = nundo;                     /* (each old value changes places with the one after it) */
    for (int i = nundo - 1; i >= 0; i--) { const uint32_t v = *undo[i].at; *undo[i].at = undo[i].old; undo[i].old = v; if (undo[i].unit >= 0 && voodoo_sink) voodoo_sink->texels(cg[0].v, undo[i].unit, (uint32_t)((uint8_t *)undo[i].at - cg[0].v->tmu[undo[i].unit].ram)); }
    if (nundo) after.v.texels++;
    state(&was, true); again = true; nwk_draw_between(true); far_begin(false); voodoo_undo = keep_not;
    for (int i = 0; i < 1000 && (!i || !at_rest(&sharc[0])); i++) sharc_run(&sharc[0], 20000);
    nwk_draw_between(false); again = false; state(&after, true); voodoo_undo = NULL;
    for (int i = nundo - 1; i >= own; i--) *undo[i].at = undo[i].old;                  /* the SHARC's results too are the game's own again: the 403 reads some */
    for (int i = 0; i < own; i++) if (undo[i].unit < 0) *undo[i].at = undo[i].old;
}

/* Thrill Drive's far scenery (scenery.c, render.c). The program keeps what belongs to a view from 28220 on: 18 how near, 19 how far one sees, 32000 units */
enum { VIEW = 0x28220, LOOK = 0x29c64 /* the camera of the scene, as the program has set it up: nwk_view */ };
int nwk_reach = 1; struct NwkFar nwk_far_list; void (*nwk_far)(int what, bool between); static struct NwkFar far_now; static int far_n, far_at;
static uint32_t *view_of(int i) { return &sharc[0].block[1][VIEW - 0x28000 + i]; }
static float constant(int i) { float f; memcpy(&f, view_of(i), 4); return f; }
float nwk_view_width, nwk_view_at[4], nwk_view[12];
static void far_begin(bool new)
{
    if (new) {
        far_now = nwk_far_list; nwk_far_list.from = nwk_far_list.to = 0;
        const float f = constant(25), much = -4e6f, usual = -32000; const bool more = nwk_reach && far_now.from;
        if (f == usual && more) memcpy(view_of(25), &much, 4); else if (f == much && !more) memcpy(view_of(25), &usual, 4);
    }
    far_at = far_n = 0; if (nwk_far) nwk_far(FAR_LIST, !new);
}
static inline void far_look(const Sharc *s, uint32_t h)
{
    if (!far_now.from || far_at > 1 || h < far_now.from) return;
    if (!far_at) { far_at = 1; nwk_view_width = constant(26); { const float at[4] = { constant(18) / 16, 400 - constant(19) / 16, constant(20) / -16, constant(22) / -16 }; memcpy(nwk_view_at, at, sizeof at); } memcpy(nwk_view, view_of(LOOK - VIEW), sizeof nwk_view); nwk_far(FAR_HERE, again); }
    if (h >= far_now.to) { far_at = 2; nwk_far(FAR_PAST, again); } else if (s->pc == 0x20dd9) nwk_far(far_n++, again);
}
static uint32_t dsp_r(Sharc *s, uint32_t a)
{
    Cg *const c = &cg[s->board];
    if (nwk_far && a < 0x420000 && a >= 0x400000 && !s->board) far_look(s, a & 0x7fff);
    if (a < 0x420000 && a >= 0x400000 && (s->pc == 0x20dd9 || s->pc == 0x20d4c)) nwk_model = shared_r(c, a);
    if (a < 0x420000 && a >= 0x400000 && s->board == 0) { uint32_t v; if (again) { if (between_read(a, &v)) return v; } else if (kept) between_note(s->pc, a, c->shared[c->bank ^ 1]); }
    if (a < 0x420000 && a >= 0x400000) { if (nwk_wide != 1 && view_at[s->board] && s->pc - view_at[s->board] < 5) return view_r(c, a, s->pc - view_at[s->board]); return shared_r(c, a); }
    if (a >= 0x500000 && a < 0x600000) return c->data[a & 0xfffff] & 0xffff;
    if (a >= 0x1400000 && a < 0x1500000) return c->more[a & 0xfffff];
    if (a >= 0x2400000 && a < 0x2800000) { const uint32_t o = a & 0x3fffff; return c->sel == 4 && o >= 0x100000 && o < 0x200000 ? c->ram[o & 0x1fff] : voodoo_r(c->v, o); }
    if (a >= 0x3400000 && a < 0x3400100) return c->from_ppc[a & 1];
    if (a >= 0x3500000 && a < 0x3500100) return c->sel & 1 ? fifo_r(c, s) : c->pci ? (a & 0xff) < 0x40 ? voodoo_pci_r(c->v, a & 0x3f) : 0xffffffffu : c->bridge[a & 0x3f];
    if (a >= 0x3600000 && a < 0x3800000) return c->sel & 8 ? 0 : rom_tex[a & 0x1fffff];
    board_log("sharc %d: read %08x pc %05x", s->board, a, s->pc);
    return 0;
}
static void dsp_w(Sharc *s, uint32_t a, uint32_t v)
{
    Cg *const c = &cg[s->board];
    if (a >= 0x2400000 && a < 0x2800000) {
        const uint32_t o = a & 0x3fffff;
        if (c->sel & 1) fifo_w(c, s, v); else if (c->sel & 2) c->ram[((o >> 8) << 9 | (o & 0xff)) & 0x1fff] = v; else voodoo_w(c->v, o, v);
    } else if (a < 0x420000 && a >= 0x400000) { uint32_t *const w = &c->shared[c->bank ^ 1][a >> 1 & 0x3fff]; if (voodoo_undo && !s->board) keep(NULL, -1, w); *w = a & 1 ? (*w & 0xffff0000u) | (v & 0xffff) : (*w & 0xffff) | v << 16; }
    else if (a >= 0x500000 && a < 0x600000) { if (voodoo_undo && !s->board) keep(NULL, -1, &c->data[a & 0xfffff]); c->data[a & 0xfffff] = v; }
    else if (a >= 0x1400000 && a < 0x1500000) { if (voodoo_undo && !s->board) keep(NULL, -1, &c->more[a & 0xfffff]); c->more[a & 0xfffff] = v; }
    else if (a >= 0x3400000 && a < 0x3400100) { if (a & 1) { c->sel = v; if (v & 0x11) s->flag[1] = 1; } c->from_dsp[a & 1] = v; }
    else if (a >= 0x3500000 && a < 0x3500100) { if (!c->pci) c->bridge[a & 0x3f] = v; else if ((a & 0xff) < 0x40) voodoo_pci_w(c->v, a & 0x3f, v); }
    else board_log("sharc %d: write %08x = %08x pc %05x", s->board, a, v, s->pc);
}

static void comm_w(uint32_t v, uint32_t mask)                             /* the 403's word to the chosen board */
{
    if (cg_id > 1) return;
    Cg *const c = &cg[cg_id]; Sharc *const s = &sharc[cg_id];
    if (mask & 0xff000000u) {
        c->bank = v >> 24 & 1; if (v >> 31) c->state |= 0x10; c->pci = v >> 29 & 1;
        sharc_reset(s, v >> 28 & 1);
        if (v >> 25 & 1) sharc_irq(s, 0, true);
        if (v >> 26 & 1) { sharc_irq(s, 1, true); if (!cg_id) { nwk_list_words = list_words; list_words = 0; between_begin(); far_begin(true); } }
    }
    if (mask & 0x00ff0000) c->out3d = v >> 22 & 1;
    if (mask & 0xff) c->from_ppc[0] = v & 0xff;
}

/* ---- the converter behind the wheel and the pedals (ADC12138) ------------------------------------------------------------------------------------ */
static struct { uint32_t in, out; int n; bool di, clk, cs, eoc, sign; } adc;
static void adc_w(uint8_t v)
{
    const bool cs = v >> 3 & 1, conv = v >> 2 & 1, clk = v & 1;
    if (cs && !adc.cs) {
        if (adc.n >= 8) {
            const uint32_t m = adc.in >> (adc.n - 8) & 0xff;
            if (!(m & 15)) {
                static const uint8_t ch[16] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 4, 6, 1, 3, 5, 7 };
                const uint16_t a[8] = { nwk_in.wheel, nwk_in.gas, nwk_in.brake, nwk_in.handbrake, nwk_in.clutch, 0, 0, 0 };
                const int x = a[ch[m >> 4]], bits = adc.sign ? 13 : 12;        /* 0..4095: the thirteenth bit is the sign */
                adc.out = 0; for (int i = 0; i < bits; i++) if (x >> (bits - 1 - i) & 1) adc.out |= 1u << i;
            } else if (m == 0x8d) adc.sign = true;
        }
        adc.n = 0; adc.in = 0; adc.eoc = false;
    }
    adc.cs = cs;
    if (conv) adc.eoc = true;
    adc.di = v >> 1 & 1;
    if (clk && !adc.clk) { adc.in = adc.in << 1 | adc.di; adc.n++; }
    if (!clk && adc.clk) adc.out >>= 1;        /* the next bit comes when the clock falls: Thrill Drive reads before it rises, the Racing Jams after */
    adc.clk = clk;
}

/* ---- the 403's registers ------------------------------------------------------------------------------------------------------------------------- */
int64_t nwk_clock;
static uint8_t clock_r(uint32_t a)             /* the PC's clock, in the last eight bytes of the settings memory */
{
    const time_t t = nwk_clock ? (time_t)(nwk_clock + nwk_ticks / TICKS) : time(NULL); const struct tm *const m = nwk_clock ? gmtime(&t) : localtime(&t);
    const int x[8] = { -1, m->tm_sec % 60, m->tm_min, m->tm_hour, m->tm_wday + 1, m->tm_mday, m->tm_mon + 1, m->tm_year % 100 };
    return a & 7 ? (uint8_t)(x[a & 7] / 10 << 4 | x[a & 7] % 10) : nvram[0x1ff8];
}
/* The sound's volume goes through two digital potentiometers of 64 steps, always set alike: 64 steps down, then as many up as the bar of the test mode's sound options
 * says, 42 for the 20 of 30 all three games come with. That is the sound as it is made; how the others sound on the machine is not known: here in proportion */
static struct { bool clk; int at; } pot; enum { POT_USUAL = 42 };
static void pot_volume(void) { sound_volume(nwk->loud * (float)pot.at / POT_USUAL); }
static void pot_w(uint8_t v)                   /* bit 0: the clock, bit 2: down. (Bits 4 and 6: the other one) */
{
    const bool clk = v & 1;
    if (clk && !pot.clk) { pot.at += v & 4 ? -1 : 1; if (pot.at < 0) pot.at = 0; if (pot.at > 63) pot.at = 63; pot_volume(); }
    pot.clk = clk;
}
static uint8_t sys_r(uint32_t a)
{
    const NwkInputs *const i = &nwk_in;
    switch (a & 7) {
    case 0: return (uint8_t)~(i->start << 7 | i->gear_up << 6 | i->gear_down << 5 | i->gear_left << 4 | i->gear_right << 3);
    case 1: return 0xff;
    case 2: return (uint8_t)~(i->coin << 7 | i->service << 5 | i->test << 4);
    case 3: return (uint8_t)((adc.out & 1) | adc.eoc << 2);
    case 4: return 0x3f;                       /* the switches: no long self-test, no wheel test at the start */
    }
    return 0;
}
static void sys_w(uint32_t a, uint8_t v)
{
    switch (a & 7) {
    case 2: motor = v; break;
    case 4: lan_restart(v >> 6 & 1); adc_w(v); break;
    case 5: pot_w(v); break;
    case 7:
        sys7 = v;
        if (v & 0x80) p403_irq(&cpu_sub, 0x08, false);
        if (v & 0x40) p403_irq(&cpu_sub, 0x10, false);
        cg_id = v >> 4 & 3; nwk_shown = v & 1;
        break;
    }
}
uint8_t nwk_motor(void) { return motor; }
Voodoo *nwk_voodoo(int i) { return cg[i].v; }

static uint8_t byte_r(uint32_t a)
{
    switch (a >> 16 & 0xff) {
    case 0: return sys_r(a); case 2: a &= 0x1fff; return a >= 0x1ff8 ? clock_r(a) : nvram[a]; case 3: return snd_host_r(a & 7);
    case 4: return lan_r(0, a & 0xffff); case 5: return lan_r(1, a & 0xffff);
    }
    return 0;
}
static uint64_t io_r(Cpu *c, uint32_t pa, int size)
{
    pa &= 0x7fffffff;
    uint32_t v = 0;
    if (pa >> 24 == 0x7d) { for (int i = 0; i < size; i++) v = v << 8 | byte_r(pa + (uint32_t)i); return v; }
    if (pa >> 19 == 0x74000000 >> 19) return cg_id == 1 ? 0 : psac_r(pa, size);
    if (pa >> 24 == 0x78) {
        if (cg_id > 1) return 0;
        Cg *const g = &cg[cg_id];
        const uint32_t w = (pa & 0xff0000) == 0 ? g->shared[g->bank][pa >> 2 & 0x3fff] : (pa & 0xfffffc) == 0x0c0000 ? g->from_dsp[0] | (uint32_t)g->state << 16 : 0;
        return size == 4 ? w : w >> (8 * (4 - size - (int)(pa & 3))) & (size == 2 ? 0xffff : 0xff);
    }
    if (pa >> 24 == 0x40 && size == 1 && (pa & 15) < 10) return p403_spu_r(c, (int)(pa & 15));
    board_log("403: read%d %08x pc %08x", size * 8, pa, c->pc);
    return 0;
}
static void io_w(Cpu *c, uint32_t pa, uint64_t d, int size)
{
    pa &= 0x7fffffff;
    if (pa >> 24 == 0x7d) {
        for (int i = 0; i < size; i++) {
            const uint32_t a = pa + (uint32_t)i; const uint8_t b = (uint8_t)(d >> (8 * (size - 1 - i)));
            switch (a >> 16 & 0xff) {
            case 1: sys_w(a, b); break; case 2: nvram[a & 0x1fff] = b; break; case 3: snd_host_w(a & 7, b); break;
            case 4: lan_w(0, a & 0xffff, b); break; case 5: lan_w(1, a & 0xffff, b); break;
            }
        }
        return;
    }
    if (pa >> 19 == 0x74000000 >> 19) { if (cg_id != 1) psac_w(pa, (uint32_t)d, size); return; }
    if (pa >> 24 == 0x78) {
        const int sh = 8 * (4 - size - (int)(pa & 3)); const uint32_t m = size == 4 ? 0xffffffffu : (size == 2 ? 0xffffu : 0xffu) << sh, v = (uint32_t)d << sh;
        if (cg_id > 1) return;
        if (!(pa & 0xff0000)) { if (!cg_id && (pa >> 2 & 0x3fff) > list_words) list_words = pa >> 2 & 0x3fff; Cg *const g = &cg[cg_id]; uint32_t *const w = &g->shared[g->bank][pa >> 2 & 0x3fff]; *w = (*w & ~m) | (v & m); return; }
        if ((pa & 0xfffffc) == 0x0c0000) { comm_w(v, m); return; }
    }
    if (pa >> 24 == 0x40 && size == 1 && (pa & 15) < 10) { p403_spu_w(c, (int)(pa & 15), (uint8_t)d); return; }
    board_log("403: write%d %08x = %08x pc %08x", size * 8, pa, (uint32_t)d, c->pc);
}

/* ---- set-up -------------------------------------------------------------------------------------------------------------------------------------- */
static void __attribute__((format(printf, 1, 2))) failed(const char *fmt, ...) { va_list a; va_start(a, fmt); vsnprintf(nwk_failure, sizeof nwk_failure, fmt, a); va_end(a); fprintf(stderr, "%s\n", nwk_failure); }
static void place(const NwkRom *r, const uint8_t *p)                      /* a chip's bytes to where they belong */
{
    switch (r->what) {
    case R_PROG: for (uint32_t i = 0; i < r->size; i++) rom_prog[i] = p[i ^ 1]; break;
    case R_SOUND: for (uint32_t i = 0; i < r->size; i++) rom_snd[i] = p[i ^ 1]; break;
    case R_DATA: for (uint32_t i = 0; i < r->size; i++) rom_data[(r->at & ~2u) + (i >> 1) * 4 + (r->at & 2) + (i & 1)] = p[i ^ 1]; break;
    case R_TEX: for (uint32_t i = 0; i < r->size / 2; i++) { const uint32_t w = (uint32_t)p[2 * i] | (uint32_t)p[2 * i + 1] << 8; rom_tex[i] = r->at ? (rom_tex[i] & 0xffff0000u) | w : (rom_tex[i] & 0xffff) | w << 16; } break;
    case R_PCM: sound_rom(r->at / 2, p, r->size / 2); break;
    case R_CLOCK: memcpy(rom_clock, p, sizeof rom_clock); break;
    case R_KEY: memcpy(rom_key, p, sizeof rom_key); break;
    }
}
bool nwk_init(const char *zip)
{
    logging = getenv("NWK_LOG") != NULL; if (getenv("NWK_TIME")) nwk_clock = atoll(getenv("NWK_TIME"));
    sound_reset();
    /* the launcher starts one game after another, to translate them: nothing of the one before may be left. (It once found the SHARC's program there already, took the
     * new game for started and translated what little it had unpacked by then) */
    memset(sharc, 0, sizeof sharc); memset(rom_prog, 0, sizeof rom_prog); memset(rom_data, 0, sizeof rom_data); memset(rom_snd, 0, sizeof rom_snd); memset(rom_tex, 0, sizeof rom_tex); memset(rom_key, 0, sizeof rom_key);
    char why[300]; const Game *const g = nwk_load(zip, place, why, sizeof why);
    if (!g) { failed("%s: %s", zip, why); return false; }
    nwk = &nwk_games[g - games - RACINGJ];
    memcpy(nvram, rom_clock, sizeof nvram);
    ppc_init(&cpu_sub, "sub", CPU_403, 32000000, 1);
#ifdef RECOMPILED
    { extern const RecFunc rec_sub[]; extern const int rec_sub_n; ppc_add_code(&cpu_sub, rec_sub, rec_sub_n);
      fprintf(stderr, "[HOST] translated program: %d functions%s\n", rec_sub_n, rec_sub_n < NWK_FUNCTIONS ? ": NOT WHOLE, the game will be slow. Build it again" : ""); }
#endif
    cpu_sub.io_r = io_r; cpu_sub.io_w = io_w;
    ppc_map(&cpu_sub, 0, sizeof nwk_ram, nwk_ram, true);
    ppc_map(&cpu_sub, 0x7e000000u, sizeof rom_data, rom_data, false);
    ppc_map(&cpu_sub, 0x7f000000u, sizeof rom_prog, rom_prog, false);
    ppc_map(&cpu_sub, 0x7fe00000u, sizeof rom_prog, rom_prog, false);
    snd_init(rom_snd); lan_init(nwk->lan_b ? rom_key : NULL, nwk->lan_b);
    for (int i = 0; i < 2; i++) { sharc[i].board = i; sharc[i].ext_r = dsp_r; sharc[i].ext_w = dsp_w; if (!cg[i].v) cg[i].v = voodoo_new(i); }
#ifdef RECOMPILED
    { extern const SharcFunc rec_sharc[]; extern const int rec_sharc_n; for (int i = 0; i < 2; i++) sharc_add_code(&sharc[i], rec_sharc, rec_sharc_n); }
#endif
    nwk_reset();
    return true;
}
void nwk_reset(void)
{
    memset(nwk_ram, 0, sizeof nwk_ram);
    for (int i = 0; i < 2; i++) { Voodoo *const v = cg[i].v; memset(&cg[i], 0, sizeof cg[i]); cg[i].v = v; cg[i].state = 0x80; sharc_reset(&sharc[i], false); sharc[i].ran = 0; sharc_at[i] = 0; voodoo_reset(v); }
    cg_id = nwk_shown = 0; memset(&adc, 0, sizeof adc); adc.sign = true; motor = 0;
    nwk_ticks = line_from = 0; nwk_frames = 0; blank = false;
    cpu_sub.t0 = 0; p403_reset(&cpu_sub); ppc_reset(&cpu_sub);
    psac_555 = true; psac_reset(); sound_reset(); snd_reset(); lan_reset();
    pot.clk = false; pot.at = POT_USUAL; pot_volume();
}
void nwk_nvram(const char *file, bool save)
{
    static uint8_t kept[sizeof nvram]; static bool have;
    if (save && have && !memcmp(kept, nvram, 0x1ff8)) return;
    FILE *const f = file ? fopen(file, save ? "wb" : "rb") : NULL; uint8_t t[sizeof nvram];
    if (!f) return;
    if (save) { fwrite(nvram, 1, sizeof nvram, f); memcpy(kept, nvram, sizeof kept); have = true; }
    else if (fread(t, 1, sizeof t, f) == sizeof t) { memcpy(nvram, t, sizeof t); memcpy(kept, t, sizeof t); have = true; }
    fclose(f);
}

void nwk_identity(int cabinet, int region)
{
    static const char kind[3] = { 'Q', 'M', 'N' }, *const land[4] = { "UAA", "EAA", "JAA", "AAA" };
    if (nwk->lan_b || nvram[0] != 'G' || cabinet < 0 || cabinet > 2 || region < 0 || region > 3) return;
    nvram[1] = (uint8_t)kind[cabinet]; memcpy(nvram + 10, land[region], 3);
    uint32_t sum = 0; for (int i = 0; i < 14; i += 2) sum += (uint32_t)nvram[i] << 8 | nvram[i + 1];
    nvram[14] = (uint8_t)(~sum >> 8); nvram[15] = (uint8_t)~sum;
}

/* ---- time ---------------------------------------------------------------------------------------------------------------------------------------- */
/* The SHARCs run at 36 MHz; in Thrill Drive that is not always enough for a picture, and it slows down. At 60 Hz they get three times the time, once the tests
 * at the start are over and the program that draws is in */
static void run(int64_t until)
{
    while (nwk_ticks < until) {
        const int64_t t = nwk_ticks + SLICE < until ? nwk_ticks + SLICE : until;
        voodoo_line = (int)((nwk_ticks - line_from) * LINES / FRAME) % LINES;
        p403_tick(&cpu_sub);
        const int64_t p = t / 25 - cpu_sub.t0; if (p > 0) ppc_run(&cpu_sub, (int32_t)p);
        for (int i = 0; i < 2; i++) { const int64_t n = t * 9 / 200 - sharc_at[i]; if (n > 0) { sharc_run(&sharc[i], (int32_t)(nwk_slow || !view_at[i] ? n : nwk_quick * n)); sharc_at[i] = t * 9 / 200; } }
        snd_run(t);
        nwk_ticks = t;
    }
}
void nwk_frame(void)
{
    const int64_t len = nwk_original ? FRAME : TICKS / 60, from = line_from;
    for (int i = 0; i < 2; i++) view_find(i);
    between_draw();
    /* the blank first, then the picture: a frame ends where the next blank begins */
    blank = true;
    for (int i = 0; i < 2; i++) voodoo_vblank(cg[i].v, true);
    p403_irq(&cpu_sub, 0x10, true); p403_irq(&cpu_sub, 0x08, true);
    run(from + len * (LINES - SHOWN) / LINES);
    blank = false;
    for (int i = 0; i < 2; i++) voodoo_vblank(cg[i].v, false);
    p403_irq(&cpu_sub, 0x10, false); p403_irq(&cpu_sub, 0x08, false);
    run(from + len);
    line_from = from + len; nwk_frames++;
}
