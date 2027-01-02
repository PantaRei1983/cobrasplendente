/* board.c -- the Cobra's three boards wired together: memory maps, FIFOs, interrupts, clock.
 * Hardware facts and the glue's behaviour come from MAME's cobra.cpp (BSD-3-Clause, copyright Ville Linde) and its Racing Jam DX work
 * (mamedev/mame pull request 17119); see THIRD_PARTY.md. */
#include "board.h"
#include "files.h"
#include "wide.h"
#include "scene.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

Cpu cpu_main, cpu_sub, cpu_gfx;
#ifdef RECOMPILED
extern const RecFunc rec_main[], rec_sub[], rec_gfx[]; extern const int rec_main_n, rec_sub_n, rec_gfx_n; extern const char rec_game[];
#endif
const Game *game = &games[0];
void board_which(void)                         /* the program holds one game's code: that one */
{
#ifdef RECOMPILED
    for (unsigned i = 0; i < sizeof games / sizeof *games; i++) if (!strcmp(games[i].id, rec_game)) game = &games[i];
#endif
}
Inputs inputs;
uint8_t main_ram[0x800000], sub_ram[0x400000], gfx_ram0[0x400000], gfx_ram1[0x400000];
uint8_t rom_main[0x80000], rom_sub[0x80000], rom_gfx[0x80000];
bool board_vblank;
int64_t board_ticks;
uint32_t board_frames;
/* The 603 and the 604 finish more than one instruction per cycle; here one cycle is one instruction, so they get more cycles than the 100 MHz of
 * their clocks (the time base runs as it should). With one per cycle busy scenes take longer than a 60th of a second to draw and pictures are lost */
int board_main_x = 2, board_gfx_x = 3;

#define TICKS 800000000ll                      /* master clock: 8 ticks per main / graphics cycle, 25 per sub cycle */
#define VBLANK_PERCENT 5                       /* of a 60th: some 20 lines of 420. The programs show a picture at once when this has not ended yet, else at the next one, so a long
                                                * one (MAME's is 61 %, from a screen size that is only a placeholder) makes pictures come early or a frame late */
#define SLICE 14400                            /* 18 us: the CPUs take turns */
enum { INT_M2S = 1, INT_S2M = 2, INT_VBLANK = 4, INT_FRAME = 8 };
enum { MAILBOX = 0x3f7ffc };                   /* in the graphics board's second RAM bank */

typedef struct { uint8_t d[2048]; int n, r; } Fifo;
static Fifo m2s, s2m;
static uint8_t comram[2][0x40000], nvram[0x2000];
static int page;
static uint8_t main_int, m2s_mode, s2m_mode, vblank_en, s2m_en, m2s_en, frame_en, gfx_flag, sub_int;
static bool mail_posted;
/* The graphics CPU's stack is in the mailbox's page, so its reads go straight to memory there unless something waits in the box */
static void mail(bool posted) { mail_posted = posted; ppc_map_reads(&cpu_gfx, (0x07c00000u + MAILBOX) >> 16, posted ? NULL : gfx_ram1 + (MAILBOX & ~0xffff)); }
/* The CPUs take turns of 18 us, the main CPU first. What it sends to the sub CPU in its turn must not be there from the start of the sub CPU's: that would be before
 * it was sent, and the answer could come before the main CPU has gone one instruction further. The game counts on that: it sends "ready?", then notes that it
 * waits for the answer (16ae8). Now and then the turn ended between the two, and a race stopped for good at the finish */
static int m2s_new; static int64_t m2s_at;        /* bytes the sub CPU does not see yet; the time the first of them was sent */
static int64_t main_stall, vblank_end, next_vblank, rate_from; static uint32_t rate_n; static bool rate_was;
bool board_original;
static uint8_t motor; static bool motor_tested;
static struct { int cycle, adr, di, clk, out; uint32_t data; int64_t done; } adc;       /* ADC1038 */
static uint8_t gfx_win[0x10000];                  /* the chip's command windows, as the 604 wrote them */

void board_log(const char *fmt, ...)
{
    static unsigned n;
    if (n++ > 4000) return;
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "[%u] ", board_frames); vfprintf(stderr, fmt, ap); fputc('\n', stderr);
    va_end(ap);
}

static bool fpush(Fifo *f, uint8_t v) { if (f->n == 2048) return false; f->d[(f->r + f->n++) & 2047] = v; return true; }
static uint8_t fpop(Fifo *f, bool *emptied) { *emptied = false; if (!f->n) return 0; const uint8_t v = f->d[f->r]; f->r = (f->r + 1) & 2047; if (!--f->n) *emptied = true; return v; }
static uint8_t fstat(const Fifo *f) { return (uint8_t)((f->n >= 2048 ? 0 : 1) | (f->n ? 2 : 0) | (f->n > 1024 ? 0 : 4)); }        /* not full, not empty, not over half */

static void main_irq(void)
{
    const bool irq = (main_int & (INT_VBLANK | INT_FRAME)) || ((main_int & INT_S2M) && (s2m_en & 0x80)) || ((main_int & INT_M2S) && (m2s_en & 0x80));
    if (irq && !cpu_main.irq) ppc_attention(&cpu_main);
    cpu_main.irq = irq;
}

static void stall_main(int64_t ticks) { main_stall = board_ticks + ticks; }

/* ---- debug LEDs: the boot ROMs' progress as two 7-segment digits -------------------------------------------------------------------------- */
static int led(int v)
{
    static const uint8_t seg[16] = { 0x01, 0xcf, 0x92, 0x86, 0xcc, 0xa4, 0xa0, 0x8d, 0x80, 0x84, 0x88, 0xe0, 0xb1, 0xc2, 0xb0, 0xb8 };
    for (int i = 0; i < 16; i++) if (seg[i] == v) return i;
    return 0;
}
typedef struct { int v, n; const char *name; int last; } Leds;
static Leds led_main = { 0, 0, "main", 0 }, led_sub = { 0, 0, "sub", 0 }, led_gfx = { 0, 0, "gfx", 0 };
static int leds(Leds *l, bool high, uint8_t v)          /* returns the code once both digits are written, else -1 */
{
    l->v |= led(v) << (high ? 4 : 0);
    if (++l->n < 2) return -1;
    const int code = l->v;
    l->v = l->n = 0;
    if (code && code != l->last) { static int show = -1; if (show < 0) show = getenv("COBRA_LEDS") != NULL; if (show) board_log("%s: debug state %02x", l->name, code); }
    l->last = code;
    return code;
}

/* ---- the programs loaded from the disk: what is changed in them, checked word by word ------------------------------------------------------- */
static void apply(uint8_t *ram, const Patch *p, int n, const char *cpu)
{
    for (int i = 0; i < n; i++) {
        if (be32(ram + p[i].at) == p[i].was) pbe32(ram + p[i].at, p[i].now);
        else board_log("%s: patch %05x (%s): %08x found, %08x expected", cpu, p[i].at, p[i].what, be32(ram + p[i].at), p[i].was);
    }
}
static void loaded(void)
{
    apply(main_ram, game->patch_main, game->npatch_main, "main");
    apply(sub_ram, game->patch_sub, game->npatch_sub, "sub");
    apply(gfx_ram0, game->patch_gfx, game->npatch_gfx, "gfx");
}

/* ---- main CPU ------------------------------------------------------------------------------------------------------------------------------- */
static uint8_t main_reg_r(int reg)
{
    switch (reg) {
    case 0: return fstat(&m2s) | fstat(&s2m) << 4 | page << 7;
    case 2: { bool e; const uint8_t v = fpop(&s2m, &e); if (e) { main_int &= ~INT_S2M; main_irq(); } return v; }
    case 3: return (main_int & INT_FRAME ? 0 : 1) | (main_int & INT_S2M ? 0 : 2) | (gfx_flag & 0x80 ? 0 : 4) | (main_int & INT_M2S ? 0 : 8);
    }
    return 0;
}

static void main_reg_w(int reg, uint8_t v)
{
    switch (reg) {
    case 0: case 1: if (leds(&led_main, reg == 0, v) == 0x6b) loaded(); return;
    case 2:
        if (!m2s_mode) main_int &= ~INT_M2S;
        if (fpush(&m2s, v) && !m2s_new++) m2s_at = ppc_now(&cpu_main) * 8 / board_main_x;
        break;
    case 3:
        m2s_mode = v >> 3 & 1;
        if (m2s_mode ? m2s.n <= 1024 : !m2s.n) main_int |= INT_M2S; else main_int &= ~INT_M2S;
        if (page != v >> 7) {                  /* the shared RAM's halves change sides */
            page = v >> 7;
            ppc_map(&cpu_main, 0xfff80000u, 0x40000, comram[page], true);
            ppc_map(&cpu_sub, 0x70000000u, 0x40000, comram[page ^ 1], true);
            ppc_attention(&cpu_main);
        }
        break;
    case 4: vblank_en = v; if (!(v & 0x80)) main_int &= ~INT_VBLANK; break;
    case 5: s2m_en = v; if (!(v & 0x80)) main_int &= ~INT_S2M; break;
    case 6: m2s_en = v; if (!(v & 0x80)) main_int &= ~INT_M2S; break;
    case 7: frame_en = v; if (!(v & 0x80)) main_int &= ~INT_FRAME; break;
    }
    main_irq();
}

/* the PCI host bridge's configuration window (MPC105, map A, big-endian CPU): the registers are kept, nothing hangs from them */
static uint32_t pci_addr, pci_reg[64];

static uint64_t main_io_r(Cpu *c, uint32_t pa, int size)
{
    uint64_t v = 0;
    if ((pa & 0xfffffff8u) == 0xffff0000u) { for (int i = 0; i < size; i++) v = v << 8 | main_reg_r((pa & 7) + i); return v; }
    if ((pa & 0xfffffffcu) == 0x80000cf8u) return pci_addr;
    if ((pa & 0xfffffffcu) == 0x80000cfcu) {   /* little-endian data */
        const uint32_t w = (pci_addr & 0xffffff00u) == 0x80000000u ? pci_reg[pci_addr >> 2 & 63] : 0xffffffffu;
        for (int i = 0; i < size; i++) v = v << 8 | (w >> (8 * ((pa & 3) + i)) & 0xff);
        return v;
    }
    board_log("main: read%d %08x pc %08x", size * 8, pa, c->pc);
    return ~0ull >> (64 - 8 * size);
}

static void main_io_w(Cpu *c, uint32_t pa, uint64_t v, int size)
{
    if ((pa & 0xfffffff8u) == 0xffff0000u) { for (int i = 0; i < size; i++) main_reg_w((pa & 7) + i, (uint8_t)(v >> (8 * (size - 1 - i)))); return; }
    if ((pa & 0xfffffffcu) == 0x80000cf8u) { pci_addr = __builtin_bswap32((uint32_t)v); return; }
    if ((pa & 0xfffffffcu) == 0x80000cfcu) {
        if ((pci_addr & 0xffffff00u) != 0x80000000u) return;
        uint32_t *w = &pci_reg[pci_addr >> 2 & 63];
        for (int i = 0; i < size; i++) { const int s = 8 * ((pa & 3) + i); *w = (*w & ~(0xffu << s)) | (uint32_t)(v >> (8 * (size - 1 - i)) & 0xff) << s; }
        return;
    }
    board_log("main: write%d %08x = %llx pc %08x", size * 8, pa, (unsigned long long)v, c->pc);
}

static void main_dcbst(Cpu *c, uint32_t ea)    /* a value posted in the mailbox: the graphics CPU must see it before the next one */
{
    if ((ea & ~31u) == ((0xc7c00000u + MAILBOX) & ~31u)) { mail(true); stall_main(TICKS / 1000); ppc_stop_slice(c); }
}

/* ---- sub CPU -------------------------------------------------------------------------------------------------------------------------------- */
static uint32_t switches(void)                 /* LAN board, active low; bits 4-6 follow the video timing */
{
    uint32_t v = 0xffffffffu;
    const Inputs *i = &inputs;
    if (i->service) v &= ~0x00002000u;
    if (i->coin) v &= ~0x00004000u;
    if (i->test) v &= ~0x00008000u;
    if (i->gear_left) v &= ~0x01000000u;
    if (i->gear_right) v &= ~0x02000000u;
    if (i->gear_up) v &= ~0x04000000u;
    if (i->gear_down) v &= ~0x08000000u;
    if (i->view) v &= ~0x40000000u;
    if (i->start) v &= ~0x80000000u;
    return (v & ~0x70u) | (board_vblank ? 0x70 : 0);
}

uint8_t board_motor(void) { return motor; }
bool board_starting(void) { return game == &games[RACJAMDX] && gfx_frames < 120; }     /* (the test, then a hundred pictures in which it centres the wheel, hard) */
bool board_car(CarState *c)                    /* Racing Jam DX: fixed point, 16.16. Its physics are at 2a900-2f800 of the main program */
{
    *c = (CarState){ 0 };
    if (game != &games[RACJAMDX] || main_ram[0x18d878] != 4) return false;
    c->race = true;
    c->kmh = fabsf((float)(int32_t)be32(main_ram + 0x1b7680)) / 65536 / 17.4f;
    c->quick = be16(main_ram + 0x1b742c) != 0;
    c->turn = -(float)(int32_t)be32(main_ram + 0x1b73e8) / 65536 * (0x5d20 / 8) / 65536 * 360 / 65536 * 60;
    const float ahead = (float)(int32_t)be32(main_ram + 0x1b73fc), side = (float)(int32_t)be32(main_ram + 0x1b7408);
    c->forward = ahead >= 0;
    if (c->kmh > 5 && ahead > 0) c->slide = atan2f(side, ahead) * 57.3f;
    for (int i = 0; i < 2; i++) c->load += (float)(int32_t)be32(main_ram + 0x1b75b8 + 0x58 * i + 0xc) / 65536 / 5350;       /* a block for each wheel, the front ones first */
    return true;
}
void board_car_quick(void)                     /* what 2b440-2b454 does when the car gets fast */
{
    uint8_t *p = main_ram + 0x1b73c0;
    pbe16(p + 0x6c, 1); pbe16(p + 0x6e, 0); pbe16(p + 0x70, 0); pbe32(p + 0x74, 0); pbe32(p + 0x78, 0);
}
bool board_service(void)
{
    if (game == &games[BUJUTSU]) return main_ram[0x17861e] == 1;
    return main_ram[0x18d878] == 0x64 && main_ram[0x18d8bc] == 1;              /* the mode the game is in, and a flag set with it */
}

static uint32_t adc_value(int ch)
{
    const uint16_t in[5] = { inputs.wheel, inputs.gas, inputs.brake, inputs.handbrake, inputs.clutch };
    if (ch > 4) return 0;
    int v = in[ch] & 0x3ff;
    if (ch && board_starting()) return 0;      /* pedals that have not moved yet may read as half pressed, and fail the test too */
    if (ch == 0 && !motor_tested && board_starting()) {         /* the start-up test: the motor turns a wheel nobody holds. Never the player's: where that is, or goes, would fail it */
        if (abs(v - 0x200) >= 0x20) v = 0x200;
        const int t = (motor & 15) * 40;       /* at 13, the most it gets, to the stops. The game takes how far it went, less 32, as full lock */
        v += motor & 0x10 ? t : -t;
        v = v < 0 ? 0 : v > 0x3ff ? 0x3ff : v;
    }
    return (uint32_t)v;
}

static void adc_poll(void) { if (adc.done && ppc_now(&cpu_sub) >= adc.done) { adc.done = 0; adc.data = adc_value(adc.adr); adc.out = adc.data >> 9 & 1; adc.cycle = 0; } }

void board_ata_irq(bool on) { if (on) sub_int &= ~0x80; else sub_int |= 0x80; }

static uint8_t sub_byte_r(uint32_t a)          /* byte registers */
{
    bool e;
    switch (a) {
    case 0x7e380000: {
        if (m2s.n <= m2s_new) return 0;
        const uint8_t v = fpop(&m2s, &e);
        if (m2s.n == m2s_new) p403_irq(&cpu_sub, 0x10, false);
        if (e) { if (!mail_posted) stall_main(TICKS / 1000000); main_int |= INT_M2S; main_irq(); } return v; }
    case 0x7e380001: { const Fifo f = { .n = m2s.n - m2s_new }; return fstat(&s2m) | fstat(&f) << 4 | page << 7; }
    case 0x7e200000: return 0xff;              /* switches */
    case 0x7e200002: return 0x02;              /* boot from the disk */
    case 0x7e200003: {
        uint8_t v = sub_int & ~3;
        adc_poll();
        v |= adc.out | (adc.done ? 2 : 0);
        if (!(sub_int & 0x20)) { sub_int |= 0x20; p403_irq(&cpu_sub, 1, false); }
        return v; }
    case 0x7e180001: return 1;
    case 0x7e000003: return game->lan || jvs_addressed() ? 0xfe : 0xff;
    }
    return a < 0x7e000004 ? 0xff : 0;
}

static void sub_byte_w(uint32_t a, uint8_t v)
{
    switch (a) {
    case 0x7e380000: fpush(&s2m, v); main_int |= INT_S2M; main_irq(); return;
    case 0x7e380001:
        s2m_mode = v & 1;
        if (s2m_mode ? s2m.n <= 1024 : !s2m.n) cpu_sub.dcr[0x40] |= 8; else cpu_sub.dcr[0x40] &= ~8u;
        return;
    case 0x7e200002: {
        const int clk = v >> 2 & 1;
        adc_poll();
        adc.di = v >> 7;
        if (clk && !adc.clk) { if (adc.cycle < 3) adc.adr = adc.cycle == 0 ? adc.di << 2 : adc.adr | adc.di << (2 - adc.cycle); adc.cycle++; }
        else if (!clk && adc.clk) {
            adc.data <<= 1; adc.out = adc.data >> 9 & 1;
            if (adc.cycle == 8 && !adc.done) adc.done = ppc_now(&cpu_sub) + 41 * 32 / 3;       /* 41 clocks at 3 MHz */
        }
        adc.clk = clk;
        return; }
    case 0x7e000000: case 0x7e000001: leds(&led_sub, a == 0x7e000000, v); return;
    case 0x7e180000: case 0x7e180001: sound_mixer_w(a & 1, v); return;
    }
}

static uint64_t sub_io_r(Cpu *c, uint32_t pa, int size)
{
    uint64_t v = 0;
    switch (pa >> 16) {
    case 0x7804: for (int i = 0; i < size; i += 2) v = v << 16 | rf5c400_r(((pa & 0xffff) + i) >> 1); return size == 1 ? v & 0xff : v;
    case 0x7808: case 0x780c: {
        const int cs = pa >> 16 == 0x780c, reg = (pa & 15) >> 1;
        if (reg == 0 && !cs) return ata_r(0, 0, size);
        return size == 1 ? (pa & 1 ? 0 : ata_r(cs, reg, 1)) : size == 2 ? ata_r(cs, reg, 1) << 8 : (uint64_t)ata_r(cs, reg, 1) << 24 | ata_r(cs, reg + 1, 1) << 8; }
    case 0x7820: case 0x7821: case 0x7822: case 0x7823: case 0x7824: case 0x7825: case 0x7826: case 0x7827: return psac_r(pa, size);
    case 0x7828: for (int i = 0; i < size; i++) { const uint32_t o = (pa & 0xff) + i; v = v << 8 | (o == 0x0c || o == 0x0e ? 0x55 : 0); } return v;
    case 0x7830: if ((pa & 0xfffc) == 0) { const uint32_t w = switches(); return size == 4 ? w : w >> (8 * (4 - size - (pa & 3))) & (size == 2 ? 0xffff : 0xff); } return 0;
    case 0x7e04: for (int i = 0; i < size; i++) v = v << 8 | nvram[((pa & 0x1fff) + i) & 0x1fff]; return v;
    case 0x4000: for (int i = 0; i < size; i++) v = v << 8 | p403_spu_r(c, ((pa & 15) + i) & 15); return v;
    case 0x7e00: case 0x7e18: case 0x7e20: case 0x7e38: for (int i = 0; i < size; i++) v = v << 8 | sub_byte_r(pa + i); return v;
    case 0x7800: case 0x7e28: case 0x7e30: return 0;
    }
    board_log("sub: read%d %08x pc %08x", size * 8, pa, c->pc);
    return 0;
}

static void sub_io_w(Cpu *c, uint32_t pa, uint64_t v, int size)
{
    switch (pa >> 16) {
    case 0x7804: if (size == 4) { rf5c400_w((pa & 0xffff) >> 1, (uint16_t)(v >> 16)); rf5c400_w(((pa & 0xffff) >> 1) + 1, (uint16_t)v); } else if (size == 2) rf5c400_w((pa & 0xffff) >> 1, (uint16_t)v); return;
    case 0x7808: case 0x780c: {
        const int cs = pa >> 16 == 0x780c, reg = (pa & 15) >> 1;
        if (reg == 0 && !cs) ata_w(0, 0, (uint32_t)v, size);
        else if (size == 1) { if (!(pa & 1)) ata_w(cs, reg, (uint32_t)v, 1); }
        else if (size == 2) ata_w(cs, reg, (uint32_t)v >> 8, 1);
        else { ata_w(cs, reg, (uint32_t)v >> 24, 1); ata_w(cs, reg + 1, (uint32_t)v >> 8 & 0xff, 1); }
        return; }
    case 0x7820: case 0x7821: case 0x7822: case 0x7823: case 0x7824: case 0x7825: case 0x7826: case 0x7827: psac_w(pa, (uint32_t)v, size); return;
    case 0x7830: if ((pa & 0xffff) == 0) { const uint8_t m = (uint8_t)(v >> (8 * (size - 1))); if (motor == 0x1d && m == 0) motor_tested = true; motor = m; } return;
    case 0x7e04: for (int i = 0; i < size; i++) nvram[((pa & 0x1fff) + i) & 0x1fff] = (uint8_t)(v >> (8 * (size - 1 - i))); return;
    case 0x4000: for (int i = 0; i < size; i++) p403_spu_w(c, ((pa & 15) + i) & 15, (uint8_t)(v >> (8 * (size - 1 - i)))); return;
    case 0x7e00: case 0x7e18: case 0x7e20: case 0x7e38: for (int i = 0; i < size; i++) sub_byte_w(pa + i, (uint8_t)(v >> (8 * (size - 1 - i)))); return;
    case 0x7800: case 0x7828: case 0x7e28: case 0x7e30: return;
    }
    board_log("sub: write%d %08x = %llx pc %08x", size * 8, pa, (unsigned long long)v, c->pc);
}

/* ---- graphics CPU --------------------------------------------------------------------------------------------------------------------------- */
static uint8_t pagetable[0x10000], gfx_pci[256];                         /* its host bridge's configuration registers: kept, without effect */

static uint64_t gfx_io_r(Cpu *c, uint32_t pa, int size)
{
    if (pa >> 16 == 0x07ff) {                  /* the page with the mailbox */
        const uint8_t *p = gfx_ram1 + (pa & 0x3fffff);
        if (mail_posted && pa < 0x07c00000u + MAILBOX + 4 && pa + size > 0x07c00000u + MAILBOX) { mail(false); main_stall = 0; }
        return size == 1 ? *p : size == 2 ? be16(p) : size == 4 ? be32(p) : be64(p);
    }
    if ((pa & ~15u) == 0xffff0010u) { if (size == 8) { const uint64_t h = gfx_out_r(); return h << 32 | gfx_out_r(); } return gfx_out_r(); }
    if ((pa & ~7u) == 0xffff0000u) return gfx_status_r(pa, size);
    if ((pa & ~0xffu) == 0xf8fff000u) { uint64_t v = 0; for (int i = 0; i < size; i++) v = v << 8 | gfx_pci[(pa + i) & 0xff]; return v; }
    if (pa == 0xfff80003u) return 0;
    board_log("gfx: read%d %08x pc %08x", size * 8, pa, c->pc);
    return 0;
}

static void gfx_io_w(Cpu *c, uint32_t pa, uint64_t v, int size)
{
    const uint32_t top = pa >> 24;
    if (pa >> 16 == 0x07ff) { uint8_t *p = gfx_ram1 + (pa & 0x3fffff); if (size == 1) *p = (uint8_t)v; else if (size == 2) pbe16(p, (uint16_t)v); else if (size == 4) pbe32(p, (uint32_t)v); else pbe64(p, v); return; }
    if (top == 0x10 || top == 0x18 || top == 0x1e) {
        uint8_t *w = gfx_win + (pa & (top == 0x10 ? 0xffff : 0x7ff));
        for (int i = 0; i < size; i++) w[i] = (uint8_t)(v >> (8 * (size - 1 - i)));
        return;
    }
    if ((pa & ~7u) == 0x20000000u) { if (size == 8) gfx_request(v); else board_log("gfx: request of %d bytes", size); return; }
    if ((pa & ~7u) == 0xffff0000u) { gfx_status_w(pa, v, size); return; }
    if ((pa & ~7u) == 0xfff80000u) {
        for (int i = 0; i < size; i++) {
            const uint8_t b = (uint8_t)(v >> (8 * (size - 1 - i)));
            const int at = (pa & 7) + i;
            if (at == 2) { gfx_flag = b; if ((b & 0x80) && (vblank_en & 0x80)) { main_int |= INT_VBLANK; main_irq(); } }
            else if (at < 2) leds(&led_gfx, at == 0, b);
        }
        return;
    }
    if ((pa & ~0xffu) == 0xf8fff000u) { for (int i = 0; i < size; i++) gfx_pci[(pa + i) & 0xff] = (uint8_t)(v >> (8 * (size - 1 - i))); return; }
    board_log("gfx: write%d %08x = %llx pc %08x", size * 8, pa, (unsigned long long)v, c->pc);
}

static void gfx_dcbst(Cpu *c, uint32_t ea)     /* a cache line of commands goes out */
{
    const uint32_t top = ea >> 24;
    (void)c;
    if (top == 0x10 || top == 0x18 || top == 0x1e) {
        const uint8_t *const p = gfx_win + (ea & (top == 0x10 ? 0xffe0 : 0x7e0));
        uint32_t w[8];
        for (int i = 0; i < 8; i++) w[i] = be32(p + 4 * i);
        gfx_fifo_push(w, 8, top == 0x10 ? 2 : top == 0x18 ? 0 : 1);
    }
}

/* ---- set-up ---------------------------------------------------------------------------------------------------------------------------------- */
static void rom_patch(uint8_t *rom, uint32_t a, uint32_t base)   /* one word turned into nop, and the ROM's checksum corrected */
{
    uint32_t sum = 0;
    pbe32(rom + a, 0x60000000);
    for (uint32_t i = 0; i < 0x20000; i++) if (i < 0x1fff0 || i >= 0x1fff8) sum += rom[base + i];
    sum += 4 * 0xff;                           /* the bytes of the words sum and ~sum themselves */
    pbe32(rom + base + 0x1fff0, sum);
    pbe32(rom + base + 0x1fff4, ~sum);
}

static void nvram_default(void)
{
    memcpy(nvram, game->nvram, 14);
    uint16_t sum = 0;
    for (int i = 0; i < 14; i += 2) sum += be16(nvram + i);
    pbe16(nvram + 14, sum ^ 0xffff);
}

void board_nvram(const char *file, bool save)
{
    static uint8_t kept[sizeof nvram]; static bool have;                      /* what the file holds: it is only written when that changes */
    if (save && have && !memcmp(kept, nvram, sizeof nvram)) return;
    FILE *f = file ? fopen(file, save ? "wb" : "rb") : NULL;
    if (!f) return;
    if (save) { have = fwrite(nvram, 1, sizeof nvram, f) == sizeof nvram; memcpy(kept, nvram, sizeof kept); }
    else { static uint8_t t[sizeof nvram]; if (fread(t, 1, sizeof t, f) == sizeof t) { memcpy(nvram, t, sizeof t); memcpy(kept, t, sizeof t); have = true; } }
    fclose(f);
}

char board_failure[400];
static void __attribute__((format(printf, 1, 2))) board_error(const char *fmt, ...) { va_list a; va_start(a, fmt); vsnprintf(board_failure, sizeof board_failure, fmt, a); va_end(a); fprintf(stderr, "%s\n", board_failure); }

bool board_init(const char *roms, const char *disk)
{
    char why[200];
    const Game *g = roms_load(roms, rom_main, rom_sub, rom_gfx, why, sizeof why);
#ifdef RECOMPILED
    board_which();
    if (g && g != game) { snprintf(why, sizeof why, "these are the ROMs of %s", g->title); g = NULL; }
#else
    if (g) game = g;
#endif
    if (!g) { board_error("%s: %s", roms, why); return false; }
    if (!ata_open(disk)) { board_error("%s cannot be opened as a disk", disk); return false; }
    for (int i = 0; i < 2; i++) { if (game->rom_sub_nop[i]) rom_patch(rom_sub, game->rom_sub_nop[i], 0x60000); if (game->rom_gfx_nop[i]) rom_patch(rom_gfx, game->rom_gfx_nop[i], 0); }
    nvram_default();
    if (getenv("COBRA_SPEED")) sscanf(getenv("COBRA_SPEED"), "%d,%d", &board_main_x, &board_gfx_x);
    ppc_init(&cpu_main, "main", CPU_603, 100000000u * board_main_x, 6 * board_main_x);
    ppc_init(&cpu_gfx, "gfx", CPU_604, 100000000u * board_gfx_x, 6 * board_gfx_x);
    ppc_init(&cpu_sub, "sub", CPU_403, 32000000, 1);
    cpu_main.io_r = main_io_r; cpu_main.io_w = main_io_w; cpu_main.dcbst = main_dcbst;
    cpu_sub.io_r = sub_io_r; cpu_sub.io_w = sub_io_w;
    cpu_gfx.still = 0xffff0000u;               /* the status with the vblank bits, which it waits for before showing a picture */
    cpu_gfx.io_r = gfx_io_r; cpu_gfx.io_w = gfx_io_w; cpu_gfx.dcbst = gfx_dcbst;
    ppc_map(&cpu_main, 0, sizeof main_ram, main_ram, true);
    ppc_map(&cpu_main, 0x07c00000u, 0x400000, main_ram + 0x400000, true);
    ppc_map(&cpu_main, 0xc0000000u, 0x400000, gfx_ram0, true);
    ppc_map(&cpu_main, 0xc7c00000u, 0x400000, gfx_ram1, true);
    ppc_map(&cpu_main, 0xfff00000u, 0x80000, rom_main, false);
    ppc_map(&cpu_main, 0xfff80000u, 0x40000, comram[0], true);
    ppc_map(&cpu_sub, 0, sizeof sub_ram, sub_ram, true);
    ppc_map(&cpu_sub, 0x70000000u, 0x40000, comram[1], true);
    ppc_map(&cpu_sub, 0x7ff80000u, 0x80000, rom_sub, false);
    ppc_map(&cpu_gfx, 0, sizeof gfx_ram0, gfx_ram0, true);
    ppc_map(&cpu_gfx, 0x07c00000u, 0x400000, gfx_ram1, true);             /* the mailbox's page: mail() */
    ppc_map(&cpu_gfx, 0x7f000000u, 0x10000, pagetable, true);
    ppc_map(&cpu_gfx, 0xfff00000u, 0x80000, rom_gfx, false);
    cpu_gfx.wrr[0x1000] = gfx_win;             /* a busy picture writes 115,000 times to this one: straight there, not through gfx_io_w */
    pbe64(pagetable + 0x80, 0x80000100200001a8ull);       /* the page the 604 asks its answers through (MAME's guess of what maps there) */
#ifdef RECOMPILED
    ppc_add_code(&cpu_main, rec_main, rec_main_n);
    ppc_add_code(&cpu_sub, rec_sub, rec_sub_n);
    ppc_add_code(&cpu_gfx, rec_gfx, rec_gfx_n);
    wide_install(&cpu_main); queue_install(&cpu_main); scene_install(&cpu_main);
#endif
    board_reset();
    return true;
}

void board_reset(void)                         /* the power switch */
{
    memset(main_ram, 0, sizeof main_ram); memset(sub_ram, 0, sizeof sub_ram); memset(gfx_ram0, 0, sizeof gfx_ram0); memset(gfx_ram1, 0, sizeof gfx_ram1); memset(comram, 0, sizeof comram);
    pci_addr = 0; memset(pci_reg, 0, sizeof pci_reg); memset(gfx_pci, 0, sizeof gfx_pci);
    m2s_new = 0; memset(&m2s, 0, sizeof m2s); memset(&s2m, 0, sizeof s2m);
    page = 0; main_int = m2s_mode = s2m_mode = vblank_en = s2m_en = m2s_en = frame_en = gfx_flag = 0;
    sub_int = 0xff; mail(false); main_stall = 0; motor = 0; motor_tested = false;
    memset(&adc, 0, sizeof adc);
    board_ticks = 0; board_frames = 0; board_vblank = false; vblank_end = 0; next_vblank = TICKS / 60; rate_from = 0; rate_n = 1; rate_was = false;
    ppc_map(&cpu_main, 0xfff80000u, 0x40000, comram[0], true);
    ppc_map(&cpu_sub, 0x70000000u, 0x40000, comram[1], true);
    cpu_main.t0 = cpu_sub.t0 = cpu_gfx.t0 = 0;
    ppc_reset(&cpu_main); p403_reset(&cpu_sub); ppc_reset(&cpu_sub); ppc_reset(&cpu_gfx);
    ata_reset(); gfx_reset(); psac_reset(); sound_reset(); sound_mixer_reset(game->lan); jvs_reset();
}

static void slice(int64_t until)
{
    /* a stopped main CPU only lets time go by, and wakes up as soon as the reason is over */
    if (main_stall > board_ticks) { const int64_t w = main_stall < until ? main_stall : until; const int64_t n = w * board_main_x / 8 - cpu_main.t0; if (n > 0) cpu_main.t0 += n; }
    const int64_t m = until * board_main_x / 8 - cpu_main.t0;
    if (m > 0) ppc_run(&cpu_main, (int32_t)m);
    p403_tick(&cpu_sub);
    if (m2s_new) {                             /* up to when the main CPU's message was sent, then with it */
        const int64_t s = (m2s_at < until ? m2s_at : until) / 25 - cpu_sub.t0;
        if (s > 0) ppc_run(&cpu_sub, (int32_t)s);
        m2s_new = 0;
        p403_irq(&cpu_sub, 0x10, true); cpu_sub.dcr[0x40] |= 0x10;
    }
    const int64_t s = until / 25 - cpu_sub.t0;
    if (s > 0) ppc_run(&cpu_sub, (int32_t)s);
    const int64_t g = until * board_gfx_x / 8 - cpu_gfx.t0;
    if (g > 0) ppc_run(&cpu_gfx, (int32_t)g);
    board_ticks = until;
    ata_tick(until);
}

void board_frame(void)
{
    for (;;) {
        int64_t until = board_ticks + SLICE;
        if (until > next_vblank) until = next_vblank;
        if (board_vblank && until > vblank_end) until = vblank_end;
        slice(until);
        if (board_vblank && until >= vblank_end) board_vblank = false;
        if (until >= next_vblank) break;
    }
    board_vblank = true; gfx_vblank();
    vblank_end = next_vblank + TICKS / 60 * VBLANK_PERCENT / 100;
    if (board_original != rate_was) { rate_was = board_original; rate_from = next_vblank; rate_n = 0; }
    rate_n++;
    next_vblank = rate_from + (rate_was ? (int64_t)BOARD_FRAME_TICKS * rate_n : TICKS * rate_n / 60);
    board_frames++; jvs_coins();
    sub_int &= ~0x20;
    p403_irq(&cpu_sub, 1, true);
    if (vblank_en & 0x80) { main_int |= INT_VBLANK; gfx_flag = 0x80; }
    if (frame_en & 0x80) main_int |= INT_FRAME;
    main_irq();
}
