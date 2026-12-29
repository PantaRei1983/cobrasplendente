/* the recompiler as a program, for development: recomp ROMS DISK OUT_DIR; for an NWK-TR game recomp ROMS - OUT_DIR */
#include "recomp.h"
#include "../files.h"
#include <stdio.h>
static void say(const char *s) { puts(s); }
static bool rd(void *d, uint64_t at, void *b, uint32_t n) { return disk_read(d, at, b, n); }
int main(int argc, char **argv)
{
    static uint8_t rom[3][0x80000];
    char why[200], why2[200];
    if (argc != 2 && argc != 4) { fprintf(stderr, "recomp ROMS DISK OUT_DIR, or recomp ROMS: which game they are of\n"); return 2; }
    const Game *g = roms_load(argv[1], rom[0], rom[1], rom[2], why, sizeof why);
    if (!g) g = nwk_load(argv[1], NULL, why2, sizeof why2);
    if (!g) { fprintf(stderr, "%s: %s; %s\n", argv[1], why, why2); return 1; }
    if (argc == 2) { puts(g->id); return 0; }
    if (g->nwk) return recompile_nwk(g, argv[1], argv[3], say) < 0;
    Disk *d = disk_open(argv[2]);
    if (!d) { fprintf(stderr, "cannot read %s\n", argv[2]); return 1; }
    return recompile_game(g, rom[0], rom[1], rom[2], rd, d, argv[3], say) < 0;
}
