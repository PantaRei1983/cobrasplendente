/* the recompiler as a program, for development: recomp ROM_DIR DISK_IMAGE OUT_DIR */
#include "recomp.h"
#include <stdio.h>
#include <stdlib.h>
static void say(const char *s) { puts(s); }
static bool rd(void *f, uint64_t at, void *b, uint32_t n) { return !fseeko(f, (off_t)at, SEEK_SET) && fread(b, 1, n, f) == n; }
int main(int argc, char **argv)
{
    static uint8_t rom[3][0x80000];
    static const char *const name[3] = { "676a01.33d", "676a02.24r", "676a03.u17" };
    if (argc < 4) { fprintf(stderr, "recomp ROM_DIR DISK_IMAGE OUT_DIR\n"); return 2; }
    for (int i = 0; i < 3; i++) { char p[1024]; snprintf(p, sizeof p, "%s/%s", argv[1], name[i]); FILE *f = fopen(p, "rb"); if (!f || fread(rom[i], 1, sizeof rom[i], f) != sizeof rom[i]) { fprintf(stderr, "cannot read %s\n", p); return 1; } fclose(f); }
    FILE *d = fopen(argv[2], "rb");
    if (!d) { fprintf(stderr, "cannot read %s\n", argv[2]); return 1; }
    return recompile_game(rom[0], rom[1], rom[2], rd, d, argv[3], say) < 0;
}
