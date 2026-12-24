/* recomp.h -- the static recompiler: PowerPC programs in, C files out */
#ifndef RECOMP_H
#define RECOMP_H
#include <stdbool.h>
#include <stdint.h>
#include "../games.h"

typedef struct { uint32_t lo, size; const uint8_t *image; } Region;    /* a piece of program at its run address, big-endian */
typedef struct {
    const char *name;                          /* "main": names the C files and the table it leaves, rec_main */
    Region region[4]; int nregions;
    const char *game;                          /* NULL, or the game's name, which goes with this CPU's table as rec_game */
    uint32_t entry[64]; int nentries;          /* where execution can begin, besides what the program itself shows */
} RecCpu;

/* writes NAME_0.c .. NAME_<files - 1>.c and NAME_table.c into dir; returns the number of functions, -1 if a file cannot be written */
int recompile(const RecCpu *cpu, const char *dir, int files, int *instructions);

int recomp_files(const Game *game, int cpu);   /* how many C files a CPU's program makes (0 main, 1 sub, 2 graphics) */

/* the game's programs, from the three ROMs (512 KB each) and a function that reads the disk */
typedef bool (*DiskRead)(void *user, uint64_t at, void *buf, uint32_t n);
int recompile_game(const Game *game, const uint8_t *rom_main, const uint8_t *rom_sub, const uint8_t *rom_gfx, DiskRead rd, void *user, const char *dir, void (*say)(const char *));
#endif
