/* files.c -- see files.h. CHDs through libchdr, zips through the miniz inside it (third_party/libchdr) */
#include "files.h"
#include <stdlib.h>
#include <string.h>
#include "libchdr/chd.h"
#include "miniz.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

FILE *file_open(const char *path, const char *mode)
{
#ifdef _WIN32
    wchar_t p[1024], m[8];
    if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, p, 1024) || !MultiByteToWideChar(CP_UTF8, 0, mode, -1, m, 8)) return NULL;
    return _wfopen(p, m);
#else
    return fopen(path, mode);
#endif
}

enum { CACHE = 64 };
struct Disk { FILE *f; chd_file *chd; uint64_t size; uint32_t hunk; uint8_t *data; uint32_t have[CACHE], used[CACHE], clock; char sha1[41]; };

Disk *disk_open(const char *path)
{
    Disk *d = calloc(1, sizeof *d);
    if (!d) return NULL;
    char magic[8] = "";
    d->f = file_open(path, "rb");
    if (!d->f) { free(d); return NULL; }
    if (fread(magic, 1, 8, d->f) == 8 && !memcmp(magic, "MComprHD", 8)) {
        fseeko(d->f, 0, SEEK_SET);
        if (chd_open_file(d->f, CHD_OPEN_READ, NULL, &d->chd) != CHDERR_NONE) { fclose(d->f); free(d); return NULL; }
        const chd_header *h = chd_get_header(d->chd);
        d->size = h->logicalbytes; d->hunk = h->hunkbytes;
        d->data = malloc((size_t)CACHE * d->hunk);
        for (int i = 0; i < 20; i++) snprintf(d->sha1 + 2 * i, 3, "%02x", h->sha1[i]);
        for (int i = 0; i < CACHE; i++) d->have[i] = 0xffffffffu;
        if (!d->data) { disk_close(d); return NULL; }
    } else { fseeko(d->f, 0, SEEK_END); d->size = (uint64_t)ftello(d->f); }
    return d;
}

void disk_close(Disk *d) { if (!d) return; if (d->chd) chd_close(d->chd); if (d->f) fclose(d->f); free(d->data); free(d); }
uint64_t disk_size(const Disk *d) { return d->size; }
const char *disk_sha1(const Disk *d) { return d->sha1; }

static const uint8_t *hunk(Disk *d, uint32_t n)
{
    int old = 0;
    for (int i = 0; i < CACHE; i++) { if (d->have[i] == n) { d->used[i] = ++d->clock; return d->data + (size_t)i * d->hunk; } if (d->used[i] < d->used[old]) old = i; }
    uint8_t *p = d->data + (size_t)old * d->hunk;
    d->have[old] = 0xffffffffu;
    if (chd_read(d->chd, n, p) != CHDERR_NONE) return NULL;
    d->have[old] = n; d->used[old] = ++d->clock;
    return p;
}

bool disk_read(Disk *d, uint64_t at, void *buf, uint32_t n)
{
    if (at + n > d->size) return false;
    if (!d->chd) return !fseeko(d->f, (off_t)at, SEEK_SET) && fread(buf, 1, n, d->f) == n;
    for (uint8_t *o = buf; n; ) {
        const uint8_t *p = hunk(d, (uint32_t)(at / d->hunk));
        const uint32_t off = (uint32_t)(at % d->hunk), k = d->hunk - off < n ? d->hunk - off : n;
        if (!p) return false;
        memcpy(o, p + off, k);
        o += k; at += k; n -= k;
    }
    return true;
}

/* ---- the ROMs ---------------------------------------------------------------------------------------------------------------------------- */
enum { ROM = 0x80000 };
static size_t zip_read(void *u, mz_uint64 at, void *b, size_t n) { FILE *f = u; return fseeko(f, (off_t)at, SEEK_SET) ? 0 : fread(b, 1, n, f); }

const Game *roms_load(const char *path, uint8_t *rom_main, uint8_t *rom_sub, uint8_t *rom_gfx, char *why, int whyn)
{
    uint8_t *const to[3] = { rom_main, rom_sub, rom_gfx };
    bool got[COBRA_GAMES][3] = { { false } };
    FILE *f = file_open(path, "rb");
    char magic[4] = "";
    if (f && fread(magic, 1, 4, f) == 4 && !memcmp(magic, "PK", 2)) {
        mz_zip_archive z;
        memset(&z, 0, sizeof z);
        z.m_pRead = zip_read; z.m_pIO_opaque = f;
        fseeko(f, 0, SEEK_END);
        if (mz_zip_reader_init(&z, (mz_uint64)ftello(f), 0)) {
            for (mz_uint i = 0; i < mz_zip_reader_get_num_files(&z); i++) {
                mz_zip_archive_file_stat st;
                if (!mz_zip_reader_file_stat(&z, i, &st) || st.m_uncomp_size != ROM) continue;
                for (int g = 0; g < COBRA_GAMES; g++) for (int k = 0; k < 3; k++) if (st.m_crc32 == games[g].rom[k].crc) got[g][k] = mz_zip_reader_extract_to_mem(&z, i, to[k], ROM, 0);
            }
            mz_zip_reader_end(&z);
        }
    } else for (int g = 0; g < COBRA_GAMES; g++) for (int k = 0; k < 3; k++) {       /* a folder with the three files */
        char p[1200];
        snprintf(p, sizeof p, "%s/%s", path, games[g].rom[k].name);
        FILE *r = file_open(p, "rb");
        if (!r) continue;
        got[g][k] = fread(to[k], 1, ROM, r) == ROM && mz_crc32(MZ_CRC32_INIT, to[k], ROM) == games[g].rom[k].crc;
        fclose(r);
    }
    if (f) fclose(f);
    int best = 0, most = 0;
    for (int g = 0; g < COBRA_GAMES; g++) {
        const int n = got[g][0] + got[g][1] + got[g][2];
        if (n == 3) return &games[g];
        if (n > most) { most = n; best = g; }
    }
    if (why && !most) snprintf(why, (size_t)whyn, "these are not the ROMs of %s or %s", games[0].title, games[1].title);
    else if (why) snprintf(why, (size_t)whyn, "%s, missing or different: %s %s %s", games[best].title, got[best][0] ? "" : games[best].rom[0].name, got[best][1] ? "" : games[best].rom[1].name, got[best][2] ? "" : games[best].rom[2].name);
    return NULL;
}

const Game *nwk_load(const char *path, void (*each)(const NwkRom *, const uint8_t *), char *why, int whyn)
{
    enum { N = GAMES - RACINGJ, ZIPS = N + 1 };
    char p[ZIPS][1200]; FILE *f[ZIPS] = { NULL }; mz_zip_archive z[ZIPS]; bool open[ZIPS] = { false };
    const Game *found = NULL; int most = 0; const char *miss = ""; int near_game = 0;
    size_t cut = strlen(path); while (cut && path[cut - 1] != '/' && path[cut - 1] != '\\') cut--;
    for (int i = 0; i < ZIPS; i++) {
        if (i) snprintf(p[i], sizeof p[i], "%.*s%s.zip", (int)cut, path, games[RACINGJ + i - 1].id); else snprintf(p[i], sizeof p[i], "%s", path);
        if (i && !open[0]) break;
        if (i && !strcmp(p[i], path)) continue;
        f[i] = file_open(p[i], "rb");
        if (!f[i]) continue;
        memset(&z[i], 0, sizeof z[i]); z[i].m_pRead = zip_read; z[i].m_pIO_opaque = f[i];
        fseeko(f[i], 0, SEEK_END);
        open[i] = mz_zip_reader_init(&z[i], (mz_uint64)ftello(f[i]), 0);
    }
    for (int g = 0; g < N && !found && open[0]; g++) {
        const NwkRom *const r = nwk_games[g].rom; int zip[12], at[12], own = 0, have = 0, all = 0; const char *m = "";
        for (; all < 12 && r[all].name; all++) {
            zip[all] = -1;
            for (int k = 0; k < ZIPS && zip[all] < 0; k++) for (mz_uint i = 0; open[k] && i < mz_zip_reader_get_num_files(&z[k]); i++) {
                mz_zip_archive_file_stat st;
                if (mz_zip_reader_file_stat(&z[k], i, &st) && st.m_crc32 == r[all].crc && st.m_uncomp_size == r[all].size) { zip[all] = k; at[all] = (int)i; if (!k) own++; break; }
            }
            if (zip[all] < 0) m = r[all].name; else have++;
        }
        /* its own program is what makes it this game: the rest can be shared */
        if (own && have > most) { most = have; miss = m; near_game = g; }
        if (have < all || zip[0]) continue;
        found = &games[RACINGJ + g];
        for (int k = 0; k < all && each; k++) {
            size_t n; void *const d = mz_zip_reader_extract_to_heap(&z[zip[k]], (mz_uint)at[k], &n, 0);
            if (!d) { found = NULL; most = 1; miss = r[k].name; near_game = g; break; }
            each(&r[k], d); free(d);
        }
        if (!found) break;
    }
    for (int i = 0; i < ZIPS; i++) { if (open[i]) mz_zip_reader_end(&z[i]); if (f[i]) fclose(f[i]); }
    if (!found && why) { if (most) snprintf(why, (size_t)whyn, "%s, missing or different: %s", games[RACINGJ + near_game].title, miss); else snprintf(why, (size_t)whyn, "not the ROMs of an NWK-TR game"); }
    return found;
}

static void look(const Game *g, const char *path, char *roms, int romsn, char *disk, int diskn)
{
    const size_t n = strlen(path);
    if (n < 4) return;
    const char *e = path + n - 4;
    if (g->nwk) {
        if ((!strcmp(e, ".zip") || !strcmp(e, ".ZIP")) && !*roms && nwk_load(path, NULL, NULL, 0) == g) snprintf(roms, (size_t)romsn, "%s", path);
    } else if (!strcmp(e, ".zip") || !strcmp(e, ".ZIP")) {
        uint8_t *t = *roms ? NULL : malloc(3 * ROM);
        if (t && roms_load(path, t, t + ROM, t + 2 * ROM, NULL, 0) == g) snprintf(roms, (size_t)romsn, "%s", path);
        free(t);
    } else if ((!strcmp(e, ".chd") || !strcmp(e, ".CHD")) && !*disk) {
        Disk *d = disk_open(path);
        if (d && !strcmp(disk_sha1(d), g->sha1)) snprintf(disk, (size_t)diskn, "%s", path);
        disk_close(d);
    }
}

/* every entry of a folder, and of the folders in it down to a depth; false = the caller has seen enough */
static bool walk(const char *dir, int depth, bool (*each)(void *u, const char *path, const char *name, bool folder), void *u)
{
    char p[2048];
    bool on = true;
#ifdef _WIN32
    wchar_t w[1024];
    WIN32_FIND_DATAW f;
    snprintf(p, sizeof p, "%s\\*", *dir ? dir : ".");
    if (!MultiByteToWideChar(CP_UTF8, 0, p, -1, w, 1024)) return true;
    const HANDLE h = FindFirstFileW(w, &f);
    if (h == INVALID_HANDLE_VALUE) return true;
    do {
        char name[1024];
        if (!WideCharToMultiByte(CP_UTF8, 0, f.cFileName, -1, name, sizeof name, NULL, NULL) || !strcmp(name, ".") || !strcmp(name, "..")) continue;
        snprintf(p, sizeof p, "%s\\%s", *dir ? dir : ".", name);
        const bool folder = f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY;
        on = each(u, p, name, folder);
        if (on && folder && depth > 0 && !(f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) on = walk(p, depth - 1, each, u);
    } while (on && FindNextFileW(h, &f));
    FindClose(h);
#else
    DIR *d = opendir(*dir ? dir : ".");
    if (!d) return true;
    for (struct dirent *e; on && (e = readdir(d)); ) {
        struct stat st;
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        snprintf(p, sizeof p, "%s/%s", *dir ? dir : ".", e->d_name);
        const bool folder = !lstat(p, &st) && S_ISDIR(st.st_mode);
        on = each(u, p, e->d_name, folder);
        if (on && folder && depth > 0) on = walk(p, depth - 1, each, u);
    }
    closedir(d);
#endif
    return on;
}

typedef struct { const Game *g; char *roms, *disk; int romsn, diskn; bool by_name; } Find;
static bool same_name(const char *a, const char *b, size_t n) { for (size_t i = 0; i < n; i++) if ((a[i] | 32) != (b[i] | 32)) return false; return !a[n]; }
static bool found_one(void *u, const char *path, const char *name, bool folder)
{
    const Find *f = u;
    const size_t id = strlen(f->g->id);
    if (folder) {                              /* the ROMs unpacked, in a folder of the game's name */
        uint8_t *t = *f->roms || f->g->nwk || !same_name(name, f->g->id, id) ? NULL : malloc(3 * ROM);
        if (t && roms_load(path, t, t + ROM, t + 2 * ROM, NULL, 0) == f->g) snprintf(f->roms, (size_t)f->romsn, "%s", path);
        free(t);
    } else if (!f->by_name || (f->g->chd && same_name(name, f->g->chd, strlen(f->g->chd))) || (strlen(name) == id + 4 && !strncmp(name, f->g->id, id))) look(f->g, path, f->roms, f->romsn, f->disk, f->diskn);
    return !*f->roms || (f->g->chd && !*f->disk);
}

void files_find(const Game *g, const char *dir, char *roms, int romsn, char *disk, int diskn) { Find f = { g, roms, disk, romsn, diskn, false }; walk(dir, 0, found_one, &f); }
void files_search(const Game *g, const char *dir, char *roms, int romsn, char *disk, int diskn)
{
    Find f = { g, roms, disk, romsn, diskn, true };
    if (walk(dir, 4, found_one, &f)) { f.by_name = false; walk(dir, 4, found_one, &f); }                    /* under other names: every zip and CHD is opened */
}
