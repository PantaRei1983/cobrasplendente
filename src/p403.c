/* p403.c -- the 403GA's own peripherals: interrupt controller, DMA, PIT / FIT timers, serial port (JVS).
 * Ported to C from MAME's ppccom.cpp (BSD-3-Clause, copyright Aaron Giles); see THIRD_PARTY.md. */
#include "board.h"

enum { EXISR = 0x40, EXIER = 0x42, IOCR = 0xa0, DMACR = 0xc0, DMACT, DMADA, DMASA, DMACC, DMASR = 0xe0 };
enum { CR_CE = 0x80000000u, CR_CIE = 0x40000000, CR_TD = 0x20000000, CR_PL = 0x10000000, CR_DAI = 0x02000000, CR_SAI = 0x01000000, CR_CH = 0x80 };
enum { IRQ_SPUR = 0x08000000, IRQ_SPUT = 0x04000000, IRQ_DMA0 = 0x00800000 };
enum { TCR_PIE = 0x04000000, TCR_FIE = 0x00800000, TCR_ARE = 0x00400000, TSR_PIS = 0x08000000, TSR_FIS = 0x04000000 };
enum { SPU_LS = 0, SPU_DIVH = 4, SPU_DIVL = 5, SPU_CTL = 6, SPU_RXC = 7, SPU_TXC = 8, SPU_BUF = 9 };
#define NEVER INT64_MAX

static struct { uint32_t irqstate, pit_reload; int64_t pit_at, fit_at, dma_at[4], dma_end[4], spu_at, spu_period; uint8_t spu[16], txbuf, rxbuf, fifo[512]; uint32_t fifo_in, fifo_out, dac_sent; } P;

void p403_irq(Cpu *c, uint32_t mask, bool on)
{
    const uint32_t old = P.irqstate;
    if (on) P.irqstate |= mask; else P.irqstate &= ~mask;
    if ((P.irqstate ^ old) & mask & P.irqstate) c->dcr[EXISR] |= mask;
    uint32_t level = 0x80000000u | 0x0f000000 | 0x00f00000;                 /* critical, serial, JTAG, DMA: level; the external ones as IOCR says */
    for (int i = 0; i < 5; i++) if (!(c->dcr[IOCR] & (0x80000000u >> (2 * i)))) level |= 0x10u >> i;
    c->dcr[EXISR] = (c->dcr[EXISR] & ~level) | (P.irqstate & level);
    const uint32_t tcr = c->spr[SPR_TCR], tsr = c->spr[SPR_TSR];
    const bool irq = (c->dcr[EXISR] & c->dcr[EXIER]) || ((tcr & TCR_FIE) && (tsr & TSR_FIS)) || ((tcr & TCR_PIE) && (tsr & TSR_PIS));
    if (irq && !c->irq) ppc_attention(c);
    c->irq = irq;
}

/* ---- DMA -------------------------------------------------------------------------------------------------------------------------------- */
static void dma_irqs(Cpu *c)
{
    for (int n = 0; n < 4; n++) {
        const uint32_t bits = (0x11u << (27 - n)) | (n ? 1u << (7 - n) : 0x00080000u);
        p403_irq(c, IRQ_DMA0 >> n, (c->dcr[DMACR + 8 * n] & CR_CIE) && (c->dcr[DMASR] & bits));
    }
}

static int64_t dma_time(Cpu *c, uint32_t count) { if (!count) count = 65536; return count > 100 ? (int64_t)count * c->hz / 44100 : 0; }

static bool dma_count(Cpu *c, int n)           /* one item done; true at the end of the block */
{
    uint32_t *d = c->dcr + 8 * n;
    if (--d[DMACT] & 0xffff) return false;
    if (d[DMACR] & CR_CH) {
        d[DMADA] = d[DMASA]; d[DMACT] = d[DMACC]; d[DMACR] &= ~CR_CH;
        c->dcr[DMASR] |= n ? 1u << (7 - n) : 0x00080000u;
        dma_irqs(c);
        P.dma_at[n] = (P.dma_at[n] == NEVER ? ppc_now(c) : P.dma_at[n]) + (int64_t)(d[DMACT] & 0xffff ? d[DMACT] & 0xffff : 65536) * c->hz / 44100;
    } else {
        c->dcr[DMASR] |= 0x80000000u >> n;
        dma_irqs(c);
        P.dma_end[n] = P.dma_at[n]; P.dma_at[n] = NEVER;
    }
    return true;
}

static uint64_t rd_n(Cpu *c, uint32_t a, int w) { return w == 1 ? LD8(c, a) : w == 2 ? LD16(c, a) : LD32(c, a); }
static void wr_n(Cpu *c, uint32_t a, uint64_t v, int w) { if (w == 1) ST8(c, a, (uint32_t)v); else if (w == 2) ST16(c, a, (uint32_t)v); else ST32(c, a, (uint32_t)v); }

/* DMA 0 is the music, a block of 0.74 s at a time: it is heard while the block goes by, not when the program hears that it is over */
void p403_dac(void)
{
    Cpu *const c = &cpu_sub; const uint32_t *d = c->dcr;
    if (P.dma_at[0] == NEVER || (d[DMACR] & (CR_CE | CR_TD)) != CR_CE || ((d[DMACR] >> 26) & 3) != 2) return;
    const int64_t left = (P.dma_at[0] - ppc_now(c)) * 44100 / c->hz, count = d[DMACT] & 0xffff ? d[DMACT] & 0xffff : 65536;
    for (const uint32_t inc = (d[DMACR] & CR_DAI) ? 4 : 0; P.dac_sent < count - (left > 0 ? left : 0); P.dac_sent++) board_dac(LD32(c, d[DMADA] + P.dac_sent * inc));
}

static void dma_buffered(Cpu *c, int n)        /* the peripheral's turn is over: the whole block moves */
{
    uint32_t *d = c->dcr + 8 * n;
    static const uint8_t width[4] = { 1, 2, 4, 16 };
    const int w = width[(d[DMACR] >> 26) & 3];
    const uint32_t inc = (d[DMACR] & CR_DAI) ? w : 0;
    if (w > 4) return;
    uint32_t i = 0;
    do {
        if (d[DMACR] & CR_TD) wr_n(c, d[DMADA], 0, w);
        else { const uint32_t v = (uint32_t)rd_n(c, d[DMADA], w); if (n == 0 && i++ >= P.dac_sent) board_dac(v); }
        d[DMADA] += inc;
    } while (!dma_count(c, n));
    if (n == 0) P.dac_sent = 0;
}

static void dma_exec(Cpu *c, int n)
{
    uint32_t *d = c->dcr + 8 * n;
    static const uint8_t width[4] = { 1, 2, 4, 16 };
    const int w = width[(d[DMACR] >> 26) & 3], mode = (d[DMACR] >> 21) & 3;
    if (mode == 0) {
        /* a block of music that follows another: the converter never stopped, so its time counts from the other's end, not from the program's answer to it */
        const int64_t now = ppc_now(c), since = now - P.dma_end[n];
        if (n == 0) P.dac_sent = 0;
        if (!(d[DMACR] & CR_PL)) P.dma_at[n] = (P.dma_end[n] && P.dma_end[n] != NEVER && since >= 0 && since < c->hz / 200 ? P.dma_end[n] : now) + dma_time(c, d[DMACT] & 0xffff);
        return;                                /* with PL the serial port asks for each byte */
    }
    if (mode != 2) { board_log("403: DMA mode %d", mode); return; }
    const uint32_t si = (d[DMACR] & CR_SAI) ? w : 0, di = (d[DMACR] & CR_DAI) ? w : 0;
    do {
        if (w == 16) { for (int i = 0; i < 16; i += 8) ST64(c, d[DMADA] + i, LD64(c, d[DMASA] + i)); }
        else wr_n(c, d[DMADA], rd_n(c, d[DMASA], w), w);
        d[DMASA] += si; d[DMADA] += di;
    } while (!dma_count(c, n));
}

static bool dma_byte(Cpu *c, int n, uint8_t *b, bool receive)
{
    uint32_t *d = c->dcr + 8 * n;
    if (!(d[DMACR] & CR_CE) || !(d[DMACT] & 0xffff)) return false;
    if (receive) ST8(c, d[DMADA]++, *b); else *b = (uint8_t)LD8(c, d[DMADA]++);
    dma_count(c, n);
    return true;
}

/* ---- serial port ------------------------------------------------------------------------------------------------------------------------ */
static void spu_irqs(Cpu *c)
{
    const uint8_t ls = P.spu[SPU_LS], rx = P.spu[SPU_RXC], tx = P.spu[SPU_TXC];
    p403_irq(c, IRQ_SPUR, ((rx & 0x60) == 0x20 && (ls & 0x80)) || ((rx & 0x10) && (ls & 0x78)));
    p403_irq(c, IRQ_SPUT, ((tx & 0x60) == 0x20 && (ls & 4)) || ((tx & 0x10) && (ls & 2)));
}

static void spu_timer(Cpu *c)
{
    if (!((P.spu[SPU_RXC] | P.spu[SPU_TXC]) & 0x80)) { P.spu_at = NEVER; return; }
    const int64_t div = ((P.spu[SPU_DIVH] * 256 + P.spu[SPU_DIVL]) & 0xfff) + 1, bits = 7 + ((P.spu[SPU_CTL] >> 3) & 1) + 1 + (P.spu[SPU_CTL] & 1);
    P.spu_period = div * 16 * bits * c->hz / ((c->dcr[IOCR] & 2) ? 7372800 : c->hz);
    if (P.spu_period < 1) P.spu_period = 1;
    P.spu_at = ppc_now(c) + P.spu_period;
}

void p403_spu_receive(uint8_t b) { if (P.fifo_in - P.fifo_out < sizeof P.fifo) P.fifo[P.fifo_in++ % sizeof P.fifo] = b; }

static void spu_tick(Cpu *c)                   /* the time of one character has passed */
{
    if ((P.spu[SPU_RXC] & 0x80) && P.fifo_in != P.fifo_out) {
        const int mode = (P.spu[SPU_RXC] >> 5) & 3;
        if (mode >= 2) { uint8_t b = P.fifo[P.fifo_out % sizeof P.fifo]; if (dma_byte(c, mode, &b, true)) P.fifo_out++; }
        else if (!(P.spu[SPU_LS] & 0x80)) { P.rxbuf = P.fifo[P.fifo_out++ % sizeof P.fifo]; P.spu[SPU_LS] |= 0x80; }
    }
    if (P.spu[SPU_TXC] & 0x80) {
        const int mode = (P.spu[SPU_TXC] >> 5) & 3;
        if (!(P.spu[SPU_LS] & 4)) { board_jvs(P.txbuf); P.spu[SPU_LS] = (P.spu[SPU_LS] | 4) & ~2; }
        else P.spu[SPU_LS] |= 2;
        if (mode >= 2 && dma_byte(c, mode, &P.txbuf, false)) P.spu[SPU_LS] &= ~4;
    }
    spu_irqs(c);
}

uint8_t p403_spu_r(Cpu *c, int reg)
{
    if (reg == SPU_BUF) { P.spu[SPU_LS] &= ~0x80; spu_irqs(c); return P.rxbuf; }
    return P.spu[reg];
}

void p403_spu_w(Cpu *c, int reg, uint8_t v)
{
    const uint8_t old = P.spu[reg];
    switch (reg) {
    case SPU_LS: P.spu[SPU_LS] &= ~(v & 0xf8); spu_irqs(c); return;
    case SPU_RXC: case SPU_TXC: {
        const uint8_t was = P.spu[SPU_RXC] | P.spu[SPU_TXC];
        P.spu[reg] = v;
        if ((was ^ (P.spu[SPU_RXC] | P.spu[SPU_TXC])) & 0x80) spu_timer(c);
        spu_irqs(c);
        return; }
    case SPU_BUF: P.txbuf = v; P.spu[SPU_LS] &= ~4; return;
    }
    P.spu[reg] = v;
    if (old != v && (reg == SPU_DIVH || reg == SPU_DIVL || (reg == SPU_CTL && ((old ^ v) & 9)))) spu_timer(c);
}

/* ---- timers and registers --------------------------------------------------------------------------------------------------------------- */
static void fit_set(Cpu *c)
{
    if (!(c->spr[SPR_TCR] & TCR_FIE)) { P.fit_at = NEVER; return; }
    const uint32_t t = (uint32_t)ppc_timebase(c), iv = 0x200u << (4 * ((c->spr[SPR_TCR] >> 24) & 3));
    P.fit_at = ppc_now(c) + (uint32_t)(((t + iv) & ~(iv - 1)) + 1 - t);
}

static void pit_set(Cpu *c, bool fired)
{
    if ((c->spr[SPR_TCR] & TCR_PIE) && P.pit_reload && (!fired || (c->spr[SPR_TCR] & TCR_ARE))) P.pit_at = (fired ? P.pit_at : ppc_now(c)) + P.pit_reload;
    else P.pit_at = NEVER;
}

static void mtspr4(Cpu *c, int n, uint32_t v)
{
    const uint32_t old = c->spr[n];
    if (n == SPR_TSR) { c->spr[n] &= ~v; p403_irq(c, 0, false); }
    else if (n == SPR_TCR) {
        c->spr[n] = v | (old & 0x30000000);
        if ((old ^ v) & (TCR_FIE | 0x03000000)) fit_set(c);
        if ((old ^ v) & TCR_PIE) pit_set(c, false);
        p403_irq(c, 0, false);
    } else { c->spr[n] = P.pit_reload = v; pit_set(c, false); }
}

static uint32_t mfdcr(Cpu *c, int n) { return n < 256 ? c->dcr[n] : 0; }

static void mtdcr(Cpu *c, int n, uint32_t v)
{
    if (n > 255) return;
    switch (n) {
    case EXISR: c->dcr[n] &= ~v; p403_irq(c, 0, false); return;
    case EXIER: c->dcr[n] = v; p403_irq(c, 0, false); return;
    case DMASR: c->dcr[n] &= ~(v & 0xfff80070); dma_irqs(c); return;
    case DMACR: case DMACR + 8: case DMACR + 16: case DMACR + 24:
        if (n == DMACR) sound_sync();          /* (what was heard of the block before) */
        c->dcr[n] = v;
        if (v & CR_CE) dma_exec(c, (n - DMACR) / 8);
        dma_irqs(c);
        return;
    case IOCR: { const uint32_t old = c->dcr[n]; c->dcr[n] = v; if ((old ^ v) & 2) spu_timer(c); return; }
    }
    c->dcr[n] = v;
}

void p403_tick(Cpu *c)
{
    const int64_t now = ppc_now(c);
    if (now >= P.pit_at) { c->spr[SPR_TSR] |= TSR_PIS; pit_set(c, true); p403_irq(c, 0, false); }
    if (now >= P.fit_at) { c->spr[SPR_TSR] |= TSR_FIS; fit_set(c); p403_irq(c, 0, false); }
    while (now >= P.spu_at) { P.spu_at += P.spu_period; spu_tick(c); }
    for (int i = 0; i < 4; i++) if (now >= P.dma_at[i]) dma_buffered(c, i);
}

void p403_reset(Cpu *c)
{
    memset(&P, 0, sizeof P);
    P.pit_at = P.fit_at = P.spu_at = NEVER;
    for (int i = 0; i < 4; i++) P.dma_at[i] = NEVER;
    P.spu[SPU_LS] = 6;
    memset(c->dcr, 0, sizeof c->dcr);
    c->mfdcr = mfdcr; c->mtdcr = mtdcr; c->mtspr4 = mtspr4;
}
