/* game.c -- where Racing Jam DX's programs are on the disk and in the ROMs, for the recompiler */
#include "recomp.h"
#include "../patches.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void put(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static uint32_t get(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static bool change(uint8_t *image, uint32_t base, const Patch *p, int n) { for (int i = 0; i < n; i++) { if (get(image + p[i].at - base) != p[i].was) return false; put(image + p[i].at - base, p[i].now); } return true; }

int recompile_game(const uint8_t *rom_main, const uint8_t *rom_sub, const uint8_t *rom_gfx, DiskRead rd, void *user, const char *dir, void (*say)(const char *))
{
    enum { MAIN = 0x5b400, SUB = 0x18c00, GFX = 0x49600, LOADER = 0x9800, ROM = 0x20000 };
    uint8_t *m = malloc(MAIN), *s = malloc(SUB), *g = malloc(GFX), *l = malloc(LOADER), *rm = malloc(ROM), *rs = malloc(ROM), *rg = malloc(ROM);
    int result = -1, total = 0, n;
    char t[200];
    memcpy(rm, rom_main, ROM); memcpy(rs, rom_sub + 0x60000, ROM); memcpy(rg, rom_gfx, ROM);
    for (int i = 0; i < COUNT(patch_rom_sub); i++) put(rs + patch_rom_sub[i] - 0x60000, 0x60000000);
    for (int i = 0; i < COUNT(patch_rom_gfx); i++) put(rg + patch_rom_gfx[i], 0x60000000);
    if (!rd(user, 0x400000, m, MAIN) || !rd(user, 0x800000, s, SUB) || !rd(user, 0x2800, g, 0x800) || !rd(user, 0x3800, g + 0x800, GFX - 0x800) || !rd(user, 0x80000, l, LOADER)) { say("The disk cannot be read."); goto end; }
    if (!change(m, 0, patch_main, COUNT(patch_main)) || !change(s, 0, patch_sub, COUNT(patch_sub)) || !change(l, 0x380000, patch_gfx, COUNT(patch_gfx))) { say("The disk does not hold the programs expected."); goto end; }
    {
        RecCpu cm = { "main", { { 0, MAIN, m }, { 0xfff00000u, ROM, rm } }, 2, { 0, 0xfff00100u }, 2 };
        RecCpu cs = { "sub", { { 0x80000000u, SUB, s }, { 0xfffe0000u, ROM, rs } }, 2, { 0x80000000u, 0x80000040u, 0xfffe0000u, 0xfffffffcu }, 4 };
        RecCpu cg = { "gfx", { { 0, GFX, g }, { 0x380000, LOADER, l }, { 0xfff00000u, ROM, rg } }, 3, { 0x380000, 0xfff00100u }, 2 };
        for (uint32_t v = 0x200; v < 0x1500; v += 0x100) { cm.entry[cm.nentries++] = v; cg.entry[cg.nentries++] = v; if (v < 0xf00) { cm.entry[cm.nentries++] = 0xfff00000u + v; cg.entry[cg.nentries++] = 0xfff00000u + v; } cs.entry[cs.nentries++] = 0x80000000u + v; cs.entry[cs.nentries++] = 0xfffe0000u + v; }
        cm.entry[cm.nentries++] = 0x100; cg.entry[cg.nentries++] = 0x100; cs.entry[cs.nentries++] = 0x80000100u; cs.entry[cs.nentries++] = 0xfffe0100u; cs.entry[cs.nentries++] = 0x80001010u; cs.entry[cs.nentries++] = 0xfffe1010u;
        const RecCpu *all[3] = { &cm, &cs, &cg };
        static const int files[3] = { 12, 6, 12 };
        for (int i = 0; i < 3; i++) {
            const int f = recompile(all[i], dir, files[i], &n);
            if (f < 0) { say("The C files cannot be written."); goto end; }
            snprintf(t, sizeof t, "%s: %d functions, %d instructions", all[i]->name, f, n); say(t);
            total += n;
        }
    }
    result = total;
end:
    free(m); free(s); free(g); free(l); free(rm); free(rs); free(rg);
    return result;
}
