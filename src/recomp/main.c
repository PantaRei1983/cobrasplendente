/* the recompiler as a program, for development: recomp ROMS DISK OUT_DIR */
#include "recomp.h"
#include "../files.h"
#include <stdio.h>
static void say(const char *s) { puts(s); }
static bool rd(void *d, uint64_t at, void *b, uint32_t n) { return disk_read(d, at, b, n); }
int main(int argc, char **argv)
{
    static uint8_t rom[3][0x80000];
    char why[200];
    if (argc != 2 && argc != 4) { fprintf(stderr, "recomp ROMS DISK OUT_DIR, or recomp ROMS: which game they are of\n"); return 2; }
    const Game *g = roms_load(argv[1], rom[0], rom[1], rom[2], why, sizeof why);
    if (!g) { fprintf(stderr, "%s: %s\n", argv[1], why); return 1; }
    if (argc == 2) { puts(g->id); return 0; }
    Disk *d = disk_open(argv[2]);
    if (!d) { fprintf(stderr, "cannot read %s\n", argv[2]); return 1; }
    return recompile_game(g, rom[0], rom[1], rom[2], rd, d, argv[3], say) < 0;
}
