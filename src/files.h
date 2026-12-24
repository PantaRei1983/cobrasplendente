/* files.h -- the player's own dumps: the disk (a MAME CHD, or a raw image) and the boot ROMs (MAME's zip, or a folder). Paths are UTF-8 */
#ifndef FILES_H
#define FILES_H
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

FILE *file_open(const char *path, const char *mode);
typedef struct Disk Disk;
Disk *disk_open(const char *path);
void disk_close(Disk *d);
uint64_t disk_size(const Disk *d);
bool disk_read(Disk *d, uint64_t at, void *buf, uint32_t n);
const char *disk_sha1(const Disk *d);          /* of a CHD, as its header says (what MAME lists); "" for a raw image */
/* the three 512 KB ROMs, told by their CRC whatever their names; the message says what is missing */
bool roms_load(const char *path, uint8_t *rom_main, uint8_t *rom_sub, uint8_t *rom_gfx, char *why, int whyn);
/* looks through a folder for the zip with the ROMs and the disk's CHD; each is filled only when found */
void files_find(const char *dir, char *roms, int romsn, char *disk, int diskn);
#define DISK_SHA1 "8e89d3e5099e871b99fccba13adaa3cf8a6b71f0"
#endif
