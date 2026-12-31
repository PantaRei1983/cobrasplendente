/* sound68.c -- the sound side: a 68000 with 512 KB of ROM and 64 KB of RAM, the RF5C400 (../sound.c), and the K056800 through which the 403 speaks to it. After MAME's
 * k056800.cpp (BSD-3-Clause, copyright Fabio Priuli and others); see THIRD_PARTY.md. */
#include "nwk.h"
#include "m68k.h"
#include "m68k_dec.h"
#include "../board.h"
#include <stdio.h>

static const uint8_t *rom; static uint8_t ram[0x10000];
static M68k cpu; static Ins kept[M68K_KEPT];
static uint8_t to_snd[4], to_host[2]; static bool int_on, int_now, timer_on, timer_now;
static int64_t next_timer, done;
enum { PER = 500 };                            /* ticks of 800 MHz an instruction: ten cycles at 16 MHz */

uint32_t m68k_rd8(uint32_t a)
{
    a &= 0xffffff;
    if (a < 0x80000) return rom[a];
    if (a >= 0x100000 && a < 0x110000) return ram[a & 0xffff];
    const uint32_t v = m68k_rd16(a & ~1u); return a & 1 ? v & 0xff : v >> 8;
}
uint32_t m68k_rd16(uint32_t a)
{
    a &= 0xffffff;
    if (a < 0x7ffff) return be16(rom + a);
    if (a >= 0x100000 && a < 0x10ffff) return be16(ram + (a & 0xffff));
    if (a >= 0x200000 && a < 0x201000) return rf5c400_r((a & 0xfff) >> 1);
    if (a >= 0x300000 && a < 0x300020) { const uint32_t r = a >> 1 & 7; return r < 4 ? to_snd[r] : 0; }
    return 0;
}
uint32_t m68k_rd32(uint32_t a) { return m68k_rd16(a) << 16 | m68k_rd16(a + 2); }
void m68k_wr16(uint32_t a, uint32_t v)
{
    a &= 0xffffff;
    if (a >= 0x100000 && a < 0x10ffff) { pbe16(ram + (a & 0xffff), (uint16_t)v); return; }
    if (a >= 0x200000 && a < 0x201000) { rf5c400_w((a & 0xfff) >> 1, (uint16_t)v); return; }
    if (a >= 0x300000 && a < 0x300020) { const uint32_t r = a >> 1 & 7; if (r < 2) to_host[r] = (uint8_t)v; else if (r == 4) { int_on = v & 1; if (!int_on) int_now = false; } return; }
    if (a == 0x500000) timer_on = !(v & 1); else if (a == 0x600000) timer_now = false;
}
void m68k_wr8(uint32_t a, uint32_t v) { a &= 0xffffff; if (a >= 0x100000 && a < 0x110000) ram[a & 0xffff] = (uint8_t)v; else m68k_wr16(a & ~1u, a & 1 ? v & 0xff : (v & 0xff) << 8 | (v & 0xff)); }
void m68k_wr32(uint32_t a, uint32_t v) { m68k_wr16(a, v >> 16); m68k_wr16(a + 2, v & 0xffff); }
void m68k_poll(M68k *c, uint32_t pc) { (void)c; (void)pc; }
void m68k_returned(M68k *c) { (void)c; }
static bool stopped;
void m68k_stopped(M68k *c, uint32_t pc) { (void)c; (void)pc; stopped = true; }
void m68k_strange(M68k *c, uint32_t pc, uint32_t op) { (void)c; fprintf(stderr, "[68000] unknown instruction %04x at %06x\n", op, pc); }

uint8_t snd_host_r(int r) { return r < 2 ? to_host[r] : 0; }
void snd_host_w(int r, uint8_t v) { if (r < 4) to_snd[r] = v; else if (r == 7 && int_on) int_now = true; }

void snd_init(const uint8_t *r) { rom = r; memset(kept, 0, sizeof kept); m68k_keep(kept, 0x80000); }
void snd_reset(void)
{
    memset(ram, 0, sizeof ram); memset(&cpu, 0, sizeof cpu); memset(to_snd, 0, sizeof to_snd); memset(to_host, 0, sizeof to_host);
    int_on = int_now = timer_on = timer_now = false; stopped = false; next_timer = done = 0;
    cpu.old = true; cpu.s = 1; cpu.ipl = 7; cpu.a[7] = m68k_rd32(0); cpu.pc = m68k_rd32(4);
}
void snd_run(int64_t until)
{
    while (done < until) {
        if (done >= next_timer) { next_timer += 2321995; if (timer_on) timer_now = true; }       /* 44100 / 128 times a second */
        const uint32_t level = int_now ? 2 : timer_now ? 1 : 0;
        if (level > cpu.ipl) { cpu.pc = m68k_exception(&cpu, 24 + (int)level, cpu.pc, cpu.pc); cpu.ipl = level; stopped = false; }
        if (stopped) { done += PER; continue; }
        cpu.pc = m68k_step(&cpu, cpu.pc);
        done += PER;
    }
}
