/* files.h -- the player's own dumps: the disk (a MAME CHD, or a raw image) and the boot ROMs (MAME's zip, or a folder). Paths are UTF-8 */
#ifndef FILES_H
#define FILES_H
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "games.h"

FILE *file_open(const char *path, const char *mode);
typedef struct Disk Disk;
Disk *disk_open(const char *path);
void disk_close(Disk *d);
uint64_t disk_size(const Disk *d);
bool disk_read(Disk *d, uint64_t at, void *buf, uint32_t n);
const char *disk_sha1(const Disk *d);          /* of a CHD, as its header says (what MAME lists); "" for a raw image */
/* the three 512 KB ROMs, told by their CRC whatever their names, and the game they are of; NULL: the message says what is missing */
const Game *roms_load(const char *path, uint8_t *rom_main, uint8_t *rom_sub, uint8_t *rom_gfx, char *why, int whyn);
/* an NWK-TR game's ROMs in a zip, told by their CRC; those that are not in it may be in the zip of another of these games in the same folder, as in some
 * collections. each: called for every file once all are found, with its content; NULL: only looks */
const Game *nwk_load(const char *path, void (*each)(const NwkRom *r, const uint8_t *data), char *why, int whyn);
/* looks through a folder for the zip with a game's ROMs and its disk's CHD; each is filled only when found */
void files_find(const Game *g, const char *dir, char *roms, int romsn, char *disk, int diskn);
void files_search(const Game *g, const char *dir, char *roms, int romsn, char *disk, int diskn);               /* the same, and in the folders inside it: a whole MAME collection */
#endif
