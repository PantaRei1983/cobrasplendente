/* ata.c -- the hard disk: a raw image read through a small ATA register model (PIO only). Writes stay in memory: the image is never touched. */
#include "board.h"
#include <stdio.h>
#include <stdlib.h>

enum { ST_ERR = 1, ST_DRQ = 8, ST_SEEK = 0x10, ST_RDY = 0x40, ST_BSY = 0x80 };
static struct { FILE *f; uint32_t sectors; uint8_t status, error, feature, count, sector, cyl_l, cyl_h, dev, ctl, cmd; uint8_t buf[512 * 256]; uint32_t pos, len, lba, left, multiple, block; bool irq, write; int64_t at; } A;
typedef struct Dirty { struct Dirty *next; uint32_t lba; uint8_t d[512]; } Dirty;
static Dirty *dirty[256];
enum { SECTOR_TICKS = 48000, COMMAND_TICKS = 40000, SEEK_TICKS = 1600000 };    /* 60 us a sector, 50 us a command, 2 ms to go elsewhere, on the 800 MHz clock.
                                                  An instant disk is no good: the boot ROM's hand-over of the shared RAM counts on its slowness */

bool ata_open(const char *image)
{
    A.f = fopen(image, "rb");
    if (!A.f) return false;
    fseeko(A.f, 0, SEEK_END);
    A.sectors = (uint32_t)(ftello(A.f) / 512);
    return A.sectors > 0;
}

static void irq(bool on) { A.irq = on; board_ata_irq(on && !(A.ctl & 2)); }

void ata_reset(void)
{
    A.status = ST_RDY | ST_SEEK; A.error = 1; A.count = A.sector = 1; A.cyl_l = A.cyl_h = A.dev = 0; A.pos = A.len = A.left = 0; A.multiple = 0; A.at = 0; A.ctl = 0;
    irq(false);
}

static void read_sector(uint32_t lba, uint8_t *d)
{
    for (const Dirty *w = dirty[lba & 255]; w; w = w->next) if (w->lba == lba) { memcpy(d, w->d, 512); return; }
    if (lba >= A.sectors || fseeko(A.f, (off_t)lba * 512, SEEK_SET) || fread(d, 1, 512, A.f) != 512) memset(d, 0, 512);
}

static void write_sector(uint32_t lba, const uint8_t *d)
{
    Dirty *w = dirty[lba & 255];
    while (w && w->lba != lba) w = w->next;
    if (!w) { w = malloc(sizeof *w); w->lba = lba; w->next = dirty[lba & 255]; dirty[lba & 255] = w; }
    memcpy(w->d, d, 512);
}

static void put16(int word, uint32_t v) { A.buf[word * 2] = (uint8_t)v; A.buf[word * 2 + 1] = (uint8_t)(v >> 8); }
static void text(int word, int words, const char *s) { for (int i = 0; i < words * 2; i++) { const char ch = *s ? *s++ : ' '; A.buf[word * 2 + (i ^ 1)] = (uint8_t)ch; } }

static void identify(void)
{
    memset(A.buf, 0, 512);
    const uint32_t cyl = A.sectors / (255 * 63);
    put16(0, 0x045a); put16(1, cyl); put16(3, 255); put16(6, 63);
    text(10, 10, "COBRA"); text(23, 4, "1.0"); text(27, 20, "COBRASPLENDENTE DISK");
    put16(47, 0x8010); put16(49, 0x0f00); put16(51, 0x0200); put16(52, 0x0200); put16(53, 7);
    put16(54, cyl); put16(55, 255); put16(56, 63); put16(57, A.sectors); put16(58, A.sectors >> 16); put16(59, 0x100 | A.multiple);
    put16(60, A.sectors); put16(61, A.sectors >> 16); put16(63, 7); put16(64, 3); put16(65, 0x78); put16(66, 0x78);
    put16(67, 0x01e0);                         /* the boot ROM fails without this value and that of word 51 (found by MAME) */
    put16(68, 0x78); put16(80, 0x1e); put16(88, 0);
}

static uint32_t lba(void)
{
    if (A.dev & 0x40) return (uint32_t)(A.dev & 15) << 24 | (uint32_t)A.cyl_h << 16 | (uint32_t)A.cyl_l << 8 | A.sector;
    return (((uint32_t)A.cyl_h << 8 | A.cyl_l) * 255 + (A.dev & 15)) * 63 + A.sector - 1;
}
static void set_lba(uint32_t v)                /* the task file follows the transfer */
{
    if (A.dev & 0x40) { A.dev = (A.dev & 0xf0) | (v >> 24 & 15); A.cyl_h = v >> 16; A.cyl_l = v >> 8; A.sector = v; }
    else { A.sector = v % 63 + 1; v /= 63; A.dev = (A.dev & 0xf0) | v % 255 % 16; v /= 255; A.cyl_l = v; A.cyl_h = v >> 8; }
}

static void later(uint32_t sectors)
{
    static uint32_t next;
    A.status = ST_BSY;
    A.at = board_ticks + COMMAND_TICKS + (int64_t)sectors * SECTOR_TICKS;
    if (sectors) { if (A.lba != next) A.at += SEEK_TICKS; next = A.lba + sectors; }
}

static void command(uint8_t c)
{
    A.cmd = c; A.error = 0; A.write = false; irq(false);
    const uint32_t n = A.count ? A.count : 256;
    switch (c) {
    case 0x20: case 0x21: case 0xc4: A.lba = lba(); A.left = n; A.block = c == 0xc4 && A.multiple ? A.multiple : 1; later(A.block < n ? A.block : n); return;
    case 0x30: case 0x31: case 0xc5: A.lba = lba(); A.left = n; A.block = c == 0xc5 && A.multiple ? A.multiple : 1; A.write = true; A.len = 512 * (A.block < n ? A.block : n); A.pos = 0; A.status = ST_RDY | ST_SEEK | ST_DRQ; return;
    case 0xec: case 0xc6: case 0xef: case 0x91: case 0x10: case 0x40: case 0x41: case 0x70: case 0xe0: case 0xe1: case 0xe2: case 0xe3: case 0xe5: case 0xe7: case 0x90: later(0); return;
    default: board_log("ata: command %02x", c); later(0); return;
    }
}

void ata_tick(int64_t now)                     /* the command's result is there */
{
    if (!A.at || now < A.at) return;
    A.at = 0;
    A.status = ST_RDY | ST_SEEK;
    switch (A.cmd) {
    case 0x20: case 0x21: case 0xc4: {
        const uint32_t n = A.block < A.left ? A.block : A.left;
        for (uint32_t i = 0; i < n; i++) read_sector(A.lba + i, A.buf + 512 * i);
        A.pos = 0; A.len = 512 * n; A.status |= ST_DRQ;
        set_lba(A.lba + n - 1); A.lba += n; A.left -= n; A.count = (uint8_t)A.left;
        break; }
    case 0x30: case 0x31: case 0xc5: if (A.left) { A.pos = 0; A.len = 512 * (A.block < A.left ? A.block : A.left); A.status |= ST_DRQ; } break;
    case 0xec: identify(); A.pos = 0; A.len = 512; A.left = 0; A.status |= ST_DRQ; break;
    case 0xc6: A.multiple = A.count; break;
    case 0x90: A.error = 1; break;
    case 0xe5: A.count = 0xff; break;
    case 0x91: case 0xef: case 0x10: case 0x40: case 0x41: case 0x70: case 0xe0: case 0xe1: case 0xe2: case 0xe3: case 0xe7: break;
    default: A.status |= ST_ERR; A.error = 4; break;
    }
    irq(true);
}

uint32_t ata_r(int cs, int reg, int size)
{
    if (cs) return reg == 6 ? A.status : 0xff;
    switch (reg) {
    case 0: {
        uint32_t v = 0;
        for (int i = 0; i < size; i++) v = v << 8 | (A.pos < A.len ? A.buf[A.pos++] : 0);
        if ((A.status & ST_DRQ) && A.pos >= A.len && !A.write) { A.status &= ~ST_DRQ; if (A.left) later(A.block < A.left ? A.block : A.left); }
        return v; }
    case 1: return A.error;
    case 2: return A.count;
    case 3: return A.sector;
    case 4: return A.cyl_l;
    case 5: return A.cyl_h;
    case 6: return A.dev | 0xa0;
    default: irq(false); return (A.dev & 0x10) ? 0 : A.status;       /* no second drive */
    }
}

void ata_w(int cs, int reg, uint32_t v, int size)
{
    if (cs) { if (reg == 6) { const uint8_t old = A.ctl; if ((old & 4) && !(v & 4)) ata_reset(); A.ctl = (uint8_t)v; irq(A.irq); } return; }
    switch (reg) {
    case 0:
        for (int i = size - 1; i >= 0; i--) if (A.pos < A.len) A.buf[A.pos++] = (uint8_t)(v >> (8 * i));
        if ((A.status & ST_DRQ) && A.write && A.pos >= A.len) {
            const uint32_t n = A.len / 512;
            for (uint32_t i = 0; i < n; i++) write_sector(A.lba + i, A.buf + 512 * i);
            A.lba += n; A.left -= n; A.count = (uint8_t)A.left; later(n);
        }
        return;
    case 1: A.feature = (uint8_t)v; return;
    case 2: A.count = (uint8_t)v; return;
    case 3: A.sector = (uint8_t)v; return;
    case 4: A.cyl_l = (uint8_t)v; return;
    case 5: A.cyl_h = (uint8_t)v; return;
    case 6: A.dev = (uint8_t)v; return;
    case 7: if (!(A.dev & 0x10) || v == 0x90) command((uint8_t)v); return;
    }
}
