/* sound.c -- the RF5C400 (32 voices from 16 MB of sample RAM) and the DAC the 403 feeds by DMA (streamed music), mixed at 44.1 kHz.
 * Ported to C from MAME's rf5c400.cpp (BSD-3-Clause, copyright Ville Linde); see THIRD_PARTY.md. */
#include "board.h"
#include <stdlib.h>

enum { NONE, ATTACK, DECAY, RELEASE };
typedef struct {
    uint16_t start_h, start_l, end_l, end_h_loop_h, loop_l, pan, effect, volume, attack, decay, release;
    uint64_t pos, step;
    uint8_t phase;
    double level, rate;
} Voice;
static Voice v[32];
static uint16_t *ram, status, mem_data;
static uint32_t mem_at, asked;
static float vol_t[256], pan_t[256];
static double ar[0x9f], dr[0x9f], rr[0x9f];
enum { RATE = 44100, FRAME = RATE / 60, DAC = 65536, SPARE = 512 };
static int16_t dac[DAC][2]; static uint32_t dac_w, dac_r, dac_wait;
static int16_t out[4096][2]; static int out_n;
static int64_t made;                           /* samples made since reset */
bool sound_ok = true;

static void ramp(double *t, double speed, int lo, int hi, double first, double sign)
{
    const double r = sign / (speed * RATE);
    for (int i = 0; i < 0x9f; i++) t[i] = i < lo ? (first ? first : r) : i < hi ? r * (hi - i) / (hi - lo) : 0;
}

void sound_reset(void)
{
    if (!ram) ram = calloc(0x800000, 2);
    if (!ram) { sound_ok = false; return; }
    double m = 255.0;
    for (int i = 0; i < 256; i++) { vol_t[i] = (float)(uint16_t)m; m /= pow(10.0, 4.5 / 16 / 20); pan_t[i] = i < 0x48 ? sqrtf((0x47 - i) / (float)0x47) : 0; }
    ramp(ar, 0.1, 0x02, 0x80, 1.0, 1.0); ramp(dr, 2.0, 0x20, 0x73, 0, -5.0); ramp(rr, 0.7, 0x20, 0x54, 0, -5.0);
    memset(v, 0, sizeof v);
    dac_w = dac_r = dac_wait = 0; out_n = 0; made = 0;
}

void sound_rom(uint32_t at, const uint8_t *p, uint32_t n) { for (uint32_t i = 0; ram && i < n && at + i < 0x800000; i++) ram[at + i] = (uint16_t)(p[2 * i] | p[2 * i + 1] << 8); }

static int code(uint16_t x) { const int c = x >> 8; const int i = c & 0x80 ? (c & 0x7f) + 0x1f : c; return i < 0x9f ? i : 0x9e; }

void board_dac(uint32_t s) { if (dac_w - dac_r < DAC) { dac[dac_w % DAC][0] = (int16_t)(s >> 16); dac[dac_w % DAC][1] = (int16_t)s; dac_w++; } }

static void make(int n)
{
    static float mix[4096][2];
    if (n > 4096 - out_n) n = 4096 - out_n;
    if (n <= 0 || !ram) return;
    memset(mix, 0, (size_t)n * sizeof *mix);
    for (int c = 0; c < 32; c++) {
        Voice *p = &v[c];
        const uint64_t start = (uint32_t)(p->start_h & 0xff00) << 8 | p->start_l, end = (uint32_t)(p->end_h_loop_h & 0xff) << 16 | p->end_l, loop = (uint32_t)(p->end_h_loop_h & 0xff00) << 8 | p->loop_l;
        if (start == end || p->phase == NONE) continue;
        const float vol = vol_t[p->volume & 0xff] / 512, l = pan_t[p->pan & 0xff], r = pan_t[p->pan >> 8];
        const int type = p->volume >> 8 & 0xc0;
        for (int i = 0; i < n && p->phase != NONE; i++) {
            const uint16_t t = ram[p->pos >> 16 & 0x7fffff];
            int s = type == 0 ? (int16_t)t : type == 0x40 ? (int16_t)(t << 8) : type == 0x80 ? (int16_t)(t & 0xff00) : 0;
            if (s < 0) s = (int16_t)(s ^ 0x7fff);            /* sign and magnitude */
            p->level += p->rate;
            if (p->phase == ATTACK) { if (p->level >= 1.0) { p->phase = DECAY; p->level = 1.0; p->rate = (p->decay & 0x80) || p->decay == 0x100 ? 0.0 : dr[code(p->decay)]; } }
            else if (p->level <= 0.0) { p->phase = NONE; p->level = p->rate = 0; }
            const float f = s * vol * (float)p->level;
            mix[i][0] += f * l; mix[i][1] += f * r;
            p->pos += p->step;
            if (p->pos >> 16 > end) { p->pos = (p->pos - (loop << 16)) & 0xffffff0000ull; if (p->pos < start << 16) p->pos = start << 16; }
        }
    }
    for (int i = 0; i < n; i++) {
        /* the music comes in whole blocks, each at its end and not to the sample: it starts SPARE samples late, so that no block comes too late */
        if (dac_r == dac_w) dac_wait = SPARE;
        else if (dac_wait) dac_wait--;
        else { mix[i][0] += dac[dac_r % DAC][0]; mix[i][1] += dac[dac_r % DAC][1]; dac_r++; }
        for (int k = 0; k < 2; k++) { const float f = mix[i][k] * 0.5f; out[out_n][k] = (int16_t)(f > 32767 ? 32767 : f < -32768 ? -32768 : f); }      /* half: room for both sources */
        out_n++;
    }
    made += n;
}

void sound_sync(void) { const int64_t want = (int64_t)((double)ppc_now(&cpu_sub) * RATE / cpu_sub.hz); if (want > made) make((int)(want - made > 4096 ? 4096 : want - made)); if (want - made > 4096) made = want; }

int sound_take(int16_t (**p)[2]) { sound_sync(); *p = out; const int n = out_n; out_n = 0; return n; }

uint16_t rf5c400_r(uint32_t reg)
{
    if (reg == 0) return status;
    if (reg == 9) { sound_sync(); const Voice *p = &v[asked]; return p->phase == NONE ? 0 : (uint16_t)(((p->pos >> 16) - ((uint32_t)(p->start_h & 0xff00) << 8 | p->start_l)) >> 6); }
    if (reg == 0x13) return ram ? ram[mem_at & 0x7fffff] : 0;
    return 0;
}

void rf5c400_w(uint32_t reg, uint16_t d)
{
    if (reg < 0x400) {
        switch (reg) {
        case 0x00: status = d; return;
        case 0x01: {
            Voice *p = &v[d & 31];
            sound_sync();
            if ((d & 0x60) == 0x60) { p->pos = (uint64_t)((uint32_t)(p->start_h & 0xff00) << 8 | p->start_l) << 16; p->phase = ATTACK; p->level = 0; p->rate = ar[code(p->attack)]; }
            else if ((d & 0x60) == 0x40) { if (p->phase != NONE) { p->phase = RELEASE; p->rate = p->release & 0x80 ? 0 : rr[code(p->release)]; } }
            else { p->phase = NONE; p->level = p->rate = 0; }
            return; }
        case 0x08: asked = d & 31; return;
        case 0x09: case 0x11: mem_at = (mem_at & ~0xffffu) | d; return;
        case 0x12: mem_at = (mem_at & 0xffff) | (uint32_t)d << 16; return;
        case 0x13: mem_data = d; return;
        case 0x14: if ((d & 3) == 3 && ram) ram[mem_at & 0x7fffff] = mem_data; return;
        }
        return;
    }
    Voice *p = &v[reg >> 5 & 31];
    sound_sync();
    switch (reg & 31) {
    case 0x00: p->start_h = d; break;
    case 0x01: p->start_l = d; break;
    case 0x02: p->step = (uint64_t)((uint32_t)(d & 0x1fff) << (d >> 13)) * 4; break;
    case 0x03: p->end_l = d; break;
    case 0x04: p->end_h_loop_h = d; break;
    case 0x05: p->loop_l = d; break;
    case 0x06: p->pan = d; break;
    case 0x07: p->effect = d; break;
    case 0x08: p->volume = d; break;
    case 0x09: p->attack = d; break;
    case 0x0c: p->decay = d; break;
    case 0x0e: p->release = d; break;
    }
}
