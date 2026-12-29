/* work.c -- see work.h */
#include "work.h"
#include "../files.h"
#include "../recomp/recomp.h"
#include "miniz.h"
#include <stdarg.h>
#include <SDL2/SDL.h>
#include <stdlib.h>
#include <string.h>

/* the C compiler: zig 0.16.0 as PyPI serves it, a zip. On Linux it compiles for an older C library than anybody has today (glibc 2.28, 2018) */
#ifdef _WIN32
#define ZIG_URL "https://files.pythonhosted.org/packages/a6/3c/baff40b3fc8ab4e83530246a52e8f3a5186c3606562712dfb58483b04f79/ziglang-0.16.0-py3-none-win_amd64.whl"
#define ZIG_SHA "089a16a4eb5a2f45151993342f8fabad24ff1a0723dc146642895c29208a3939"
#define ZIG  "temp/ziglang/zig.exe"
#define FOR_THIS "cc -target x86_64-windows-gnu -mcpu=x86_64_v2"
#define LINKED "-Wl,--subsystem,windows"
#define LIBRARIES "engine/icon.res engine/%s engine/libSDL2main.a engine/libSDL2.a -lgdi32 -lwinmm -limm32 -lole32 -loleaut32 -lversion -lsetupapi -ladvapi32 -lshell32 -luser32 -luuid -lcfgmgr32"
#define NOT_THERE " (not Program Files)"
#define CACHE "temp\\cache"
#else
#define ZIG_URL "https://files.pythonhosted.org/packages/3e/ed/7b79023aa27ceb5d461ecf761181e7c33c57bbc1a6256a39535d1c7083d2/ziglang-0.16.0-py3-none-manylinux_2_12_x86_64.manylinux2010_x86_64.musllinux_1_1_x86_64.whl"
#define ZIG_SHA "9fcda73f62b851dd72a54b710ad40a209896db14cfb13649e62191243556342b"
#define ZIG  "temp/ziglang/zig"
#define FOR_THIS "cc -target x86_64-linux-gnu.2.28 -mcpu=x86_64_v2"
#define LINKED ""
#define LIBRARIES "engine/%s engine/libSDL2.a -lm -ldl -lpthread"
#define NOT_THERE ""
#define CACHE "temp/cache"
#endif

Work work;

/* ---- the player's files --------------------------------------------------------------------------------------------------------------------- */
void work_choose(int g) { if (g == work.game || work.running) return; work.game = g; work.step = 0; work.done = false; work.error[0] = 0; }
void work_find(void)
{
    static const char *const d[] = { "roms", "." };
    for (int g = 0; g < GAMES; g++) for (int i = 0; i < 2; i++) files_find(&games[g], d[i], work.file[g].roms, sizeof work.file[g].roms, work.file[g].disk, sizeof work.file[g].disk);
}

bool work_complete(int g) { return *work.file[g].roms && (*work.file[g].disk || !games[g].chd); }
int work_id(const char *id) { for (int g = 0; g < GAMES; g++) if (!strcmp(id, games[g].id)) return g; return -1; }
void work_search(const char *dir) { for (int g = 0; g < GAMES; g++) files_search(&games[g], dir, work.file[g].roms, sizeof work.file[g].roms, work.file[g].disk, sizeof work.file[g].disk); }

void work_take(const char *path)
{
    static uint8_t t[3 * 0x80000];
    char why[200];
    Disk *d;
    const Game *g = roms_load(path, t, t + 0x80000, t + 0x100000, why, sizeof why);
    char why2[300];
    if (!g) g = nwk_load(path, NULL, why2, sizeof why2);
    if (g) { work_choose((int)(g - games)); snprintf(work.file[work.game].roms, sizeof work.file[0].roms, "%s", path); work.error[0] = 0; return; }
    d = disk_open(path);
    for (int i = 0; d && i < COBRA_GAMES; i++) if (!strcmp(disk_sha1(d), games[i].sha1)) { g = &games[i]; work_choose(i); snprintf(work.file[i].disk, sizeof work.file[i].disk, "%s", path); work.error[0] = 0; }
    if (g) ;
    else if (d && *disk_sha1(d)) snprintf(work.error, sizeof work.error, "This CHD is neither game's (%s, %s): %s", games[0].chd, games[1].chd, path);
    else snprintf(work.error, sizeof work.error, "Not one of the files needed: %s", path);
    disk_close(d);
}

/* ---- the settings file the game reads: where the two files are, and which version built it ------------------------------------------------- */
static const char *built_txt(int g) { static char n[80]; snprintf(n, sizeof n, "%s_built.txt", games[g].base); return n; }
static bool cfg_get(int g, const char *key, char *v, size_t n)
{
    char l[1400];
    bool found = false;
    FILE *f = file_open(built_txt(g), "r");
    *v = 0;
    while (f && fgets(l, sizeof l, f)) { char *e = strchr(l, '='); if (!e) continue; *e = 0; if (strcmp(l, key)) continue; e++; e[strcspn(e, "\r\n")] = 0; snprintf(v, n, "%s", e); found = true; }
    if (f) fclose(f);
    return found;
}
bool work_present(int g) { return sys_exists(games[g].exe); }
static bool sha_hex(const char *path, char *hex);
static const char *engine(int g);
/* the player's files as the built game knows them; built and with both where they were: nothing to do */
static bool work_has_files(int g) { char a[1024], b[1024]; return cfg_get(g, "roms", a, sizeof a) && cfg_get(g, "disk", b, sizeof b) && *a && sys_exists(a) && (!games[g].chd || (*b && sys_exists(b))); }
static bool note(int g)
{
    FILE *f = file_open(built_txt(g), "w");
    if (!f) return false;
    fprintf(f, "version=%s\nengine=%s\nroms=%s\ndisk=%s\n", VERSION, engine(g), work.file[g].roms, work.file[g].disk);
    return fclose(f) == 0;
}
/* the game's other half, engine/libcobra.a or libnwk.a: a game linked with another one is to be built again, even when the version is the same (a test release) */
static const char *library(int g) { return games[g].nwk ? "libnwk.a" : "libcobra.a"; }
static const char *engine(int g)
{
    static char hex[2][65]; static bool did[2]; const int k = games[g].nwk;
    if (!did[k]) { char p[40]; did[k] = true; snprintf(p, sizeof p, "engine/%s", library(g)); if (!sha_hex(p, hex[k])) *hex[k] = 0; }
    return hex[k];
}
bool work_built(int g)
{
    char v[80];
    if (!work_present(g) || !cfg_get(g, "version", v, sizeof v) || strcmp(v, VERSION)) return false;
    return !*engine(g) || (cfg_get(g, "engine", v, sizeof v) && !strcmp(v, engine(g)));
}

/* ---- SHA-256 ------------------------------------------------------------------------------------------------------------------------------- */
static void sha_block(uint32_t *h, const uint8_t *p)
{
    static uint32_t k[64];
    if (!k[0]) {                               /* the constants: fractions of the cube roots of the first 64 primes */
        int n = 0;
        for (int q = 2; n < 64; q++) { bool prime = true; for (int d = 2; d * d <= q; d++) if (q % d == 0) prime = false; if (prime) { const long double c = SDL_pow(q, 1.0 / 3); long double x = c; for (int i = 0; i < 4; i++) x -= (x * x * x - q) / (3 * x * x); k[n++] = (uint32_t)((x - (long)x) * 4294967296.0L); } }
    }
    uint32_t w[64], a[8];
#define R(x, n) ((x) >> (n) | (x) << (32 - (n)))
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[4 * i] << 24 | p[4 * i + 1] << 16 | p[4 * i + 2] << 8 | p[4 * i + 3];
    for (int i = 16; i < 64; i++) w[i] = w[i - 16] + (R(w[i - 15], 7) ^ R(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (R(w[i - 2], 17) ^ R(w[i - 2], 19) ^ w[i - 2] >> 10);
    memcpy(a, h, 32);
    for (int i = 0; i < 64; i++) {
        const uint32_t t1 = a[7] + (R(a[4], 6) ^ R(a[4], 11) ^ R(a[4], 25)) + ((a[4] & a[5]) ^ (~a[4] & a[6])) + k[i] + w[i], t2 = (R(a[0], 2) ^ R(a[0], 13) ^ R(a[0], 22)) + ((a[0] & a[1]) ^ (a[0] & a[2]) ^ (a[1] & a[2]));
        memmove(a + 1, a, 28); a[4] += t1; a[0] = t1 + t2;
    }
    for (int i = 0; i < 8; i++) h[i] += a[i];
}
static bool sha_hex(const char *path, char *hex)          /* hex: 65 bytes */
{
    uint32_t h[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
    static uint8_t b[1 << 16];
    uint8_t last[128] = { 0 };
    uint64_t total = 0;
    size_t n, r = 0;
    FILE *f = file_open(path, "rb");
    if (!f) return false;
    while ((n = fread(b, 1, sizeof b, f)) > 0) { total += n; for (r = 0; r + 64 <= n; r += 64) sha_block(h, b + r); if (n < sizeof b) { memcpy(last, b + r, n - r); r = n - r; break; } r = 0; }
    fclose(f);
    last[r] = 0x80;
    const int blocks = r >= 56 ? 2 : 1;
    for (int i = 0; i < 8; i++) last[64 * blocks - 1 - i] = (uint8_t)(total * 8 >> (8 * i));
    for (int i = 0; i < blocks; i++) sha_block(h, last + 64 * i);
    for (int i = 0; i < 8; i++) snprintf(hex + 8 * i, 9, "%08x", h[i]);
    return true;
}
bool sha_is(const char *path, const char *want) { char hex[65]; return sha_hex(path, hex) && !strcmp(hex, want); }

#define GAME (&games[work.game])
#define FILES (work.file[work.game])
/* ---- the steps ------------------------------------------------------------------------------------------------------------------------------- */
static bool fail(const char *fmt, ...) { va_list a; va_start(a, fmt); vsnprintf(work.error, sizeof work.error, fmt, a); va_end(a); return false; }

static size_t zread(void *u, mz_uint64 at, void *b, size_t n) { FILE *f = u; return fseeko(f, (off_t)at, SEEK_SET) ? 0 : fread(b, 1, n, f); }
static size_t zwrite(void *u, mz_uint64 at, const void *b, size_t n) { (void)at; return fwrite(b, 1, n, u); }

/* what building for this system never touches */
static bool wanted(const char *n)
{
#ifdef _WIN32
    static const char *const no[] = { "/libc/glibc/", "/libc/musl/", "/libc/darwin/", "/libc/wasi/", "/libc/freebsd/", "/libc/netbsd/", "/libc/openbsd/", "/libcxx", "/libtsan/", "/libunwind/", "/docs/", "linux", "darwin", "macos", "wasm", "freebsd", "netbsd", "openbsd", "musl", "glibc" };
#else
    static const char *const no[] = { "/libc/mingw/", "/libc/musl/", "/libc/darwin/", "/libc/wasi/", "/libc/freebsd/", "/libc/netbsd/", "/libc/openbsd/", "/libcxx", "/libtsan/", "/docs/", "windows", "darwin", "macos", "wasm", "freebsd", "netbsd", "openbsd", "musl" };
#endif
    if (strncmp(n, "ziglang/", 8)) return false;
    if (strstr(n, "/lib/std/") || strstr(n, "/lib/compiler") || strstr(n, "/lib/include/")) return true;
    for (unsigned i = 0; i < sizeof no / sizeof *no; i++) if (strstr(n, no[i])) return false;
    return true;
}

static bool unpack(const char *zip, const char *dir)
{
    mz_zip_archive z;
    char p[1400];
    bool ok = false;
    FILE *f = file_open(zip, "rb");
    if (!f) return false;
    memset(&z, 0, sizeof z);
    z.m_pRead = zread; z.m_pIO_opaque = f;
    fseeko(f, 0, SEEK_END);
    if (mz_zip_reader_init(&z, (mz_uint64)ftello(f), 0)) {
        const mz_uint n = mz_zip_reader_get_num_files(&z);
        ok = true;
        for (mz_uint i = 0; i < n && ok && !work.stop; i++) {
            mz_zip_archive_file_stat st;
            if (!mz_zip_reader_file_stat(&z, i, &st)) { ok = false; break; }
            if (st.m_is_directory || !wanted(st.m_filename) || strstr(st.m_filename, "..")) continue;
            snprintf(p, sizeof p, "%s/%s", dir, st.m_filename);
            for (char *s = strchr(p + strlen(dir) + 1, '/'); s; s = strchr(s + 1, '/')) { *s = 0; sys_mkdir(p); *s = '/'; }
            FILE *o = file_open(p, "wb");
            ok = o && mz_zip_reader_extract_to_callback(&z, i, zwrite, o, 0);
            if (o && fclose(o)) ok = false;
            if (i % 64 == 0) { work.part = 0.8f + 0.2f * i / n; snprintf(work.detail, sizeof work.detail, "unpacking, %d%%", (int)(100ull * i / n)); }
        }
        mz_zip_reader_end(&z);
    }
    fclose(f);
    return ok;
}

static bool tools(void)
{
    if (sys_exists("temp/ziglang/ready.txt")) return true;
    const char *own = SDL_getenv("COBRA_ZIG_PACKAGE");                    /* tests: the package already here (or, below, on another server) */
    if (!own && !(sys_exists("temp/compiler.zip") && sha_is("temp/compiler.zip", ZIG_SHA))) {
        char why[300] = "";
        if (!sys_download(SDL_getenv("COBRA_ZIG_URL") ? SDL_getenv("COBRA_ZIG_URL") : ZIG_URL, "temp/compiler.zip", &work.part, work.detail, sizeof work.detail, &work.stop, why, sizeof why)) return fail("%s", why);
        snprintf(work.detail, sizeof work.detail, "checking");
        if (!sha_is("temp/compiler.zip", ZIG_SHA)) return fail("The compiler arrived damaged. Try again.");
    }
    if (!unpack(own ? own : "temp/compiler.zip", "temp")) return fail(work.stop ? "Stopped." : "The compiler could not be unpacked: is there enough room on the disk (about 400 MB)?");
    sys_runnable(ZIG);
    FILE *f = file_open("temp/ziglang/ready.txt", "w");
    if (f) fclose(f);
    if (!own) { char n[] = "temp/compiler.zip"; remove(n); }
    return f != NULL;
}

/* temp/ID/gen, temp/ID/obj: each game has its own */
static const char *folder(const char *of) { static char n[2][80]; char *p = n[*of == 'g']; snprintf(p, 80, "temp/%s/%s", GAME->id, of); return p; }
static void say(const char *s) { snprintf(work.detail, sizeof work.detail, "%s", s); work.part += 0.3f; }
static bool rd(void *d, uint64_t at, void *b, uint32_t n) { return disk_read(d, at, b, n); }

static bool translate(void)
{
    if (GAME->nwk) {
        say("the game starts once, unseen"); work.part = 0.1f;
        return recompile_nwk(GAME, FILES.roms, folder("gen"), say) > 0 || fail("The programs could not be translated: %s", work.detail);
    }
    uint8_t *t = malloc(3 * 0x80000);
    char why[200] = "";
    Disk *d = disk_open(FILES.disk);
    bool ok = false;
    if (!t || !d) fail("%s cannot be read.", FILES.disk);
    else if (roms_load(FILES.roms, t, t + 0x80000, t + 0x100000, why, sizeof why) != GAME) fail("%s: %s", FILES.roms, *why ? why : "not this game's");
    else ok = recompile_game(GAME, t, t + 0x80000, t + 0x100000, rd, d, folder("gen"), say) > 0 || fail("The programs could not be translated: %s", work.detail);
    free(t); disk_close(d);
    return ok;
}

/* the generated files, compiled by as many compilers at once as there are processors */
static struct { char name[64]; } unit[64]; static int nunits; static SDL_atomic_t next_unit, units_done, units_bad;
static int compiler(void *u)
{
    (void)u;
    for (int i; !work.stop && (i = SDL_AtomicAdd(&next_unit, 1)) < nunits; ) {
        char cmd[600], log[64];
        snprintf(log, sizeof log, "temp/log_%02d.txt", i);
        snprintf(cmd, sizeof cmd, ZIG " " FOR_THIS " -std=gnu11 -O2 -Wno-everything -fno-sanitize=undefined -Iengine -c temp/%s/gen/%s.c -o temp/%s/obj/%s.o", GAME->id, unit[i].name, GAME->id, unit[i].name);
        if (sys_run(cmd, ".", log) != 0) SDL_AtomicAdd(&units_bad, 1);
        const int n = SDL_AtomicAdd(&units_done, 1) + 1;
        work.part = (float)n / nunits;
        snprintf(work.detail, sizeof work.detail, "%d of %d files", n, nunits);
    }
    return 0;
}

static bool compile(void)
{
    static const char *const cpu[3] = { "main", "sub", "gfx" }, *const nwk[2] = { "sub", "sharc" };
    nunits = 0;
    if (GAME->nwk) for (int i = 0; i < 2; i++) { for (int k = 0; k < nwk_rec_files[i]; k++) snprintf(unit[nunits++].name, sizeof unit[0].name, "%s_%d", nwk[i], k); snprintf(unit[nunits++].name, sizeof unit[0].name, "%s_table", nwk[i]); }
    else for (int i = 0; i < 3; i++) { for (int k = 0; k < recomp_files(GAME, i); k++) snprintf(unit[nunits++].name, sizeof unit[0].name, "%s_%d", cpu[i], k); snprintf(unit[nunits++].name, sizeof unit[0].name, "%s_table", cpu[i]); }
    SDL_AtomicSet(&next_unit, 0); SDL_AtomicSet(&units_done, 0); SDL_AtomicSet(&units_bad, 0);
    snprintf(work.detail, sizeof work.detail, "0 of %d files", nunits);
    SDL_Thread *t[64];
    int n = SDL_GetCPUCount(); const int by_ram = SDL_GetSystemRAM() / 700;
    if (n > by_ram) n = by_ram;
    n = n < 1 ? 1 : n > 32 ? 32 : n;
    for (int i = 0; i < n; i++) t[i] = SDL_CreateThread(compiler, "compile", NULL);
    for (int i = 0; i < n; i++) SDL_WaitThread(t[i], NULL);
    if (work.stop) return fail("Stopped.");
    return !SDL_AtomicGet(&units_bad) || fail("The compiler failed on %d files: the reason is in temp/log_*.txt.", SDL_AtomicGet(&units_bad));
}

static bool link_game(void)
{
    static char cmd[8000];
    size_t n = (size_t)snprintf(cmd, sizeof cmd, ZIG " " FOR_THIS " -s " LINKED " -o temp/game" EXE);
    for (int i = 0; i < nunits; i++) n += (size_t)snprintf(cmd + n, sizeof cmd - n, " temp/%s/obj/%s.o", GAME->id, unit[i].name);
    snprintf(cmd + n, sizeof cmd - n, " " LIBRARIES, library(work.game));
    work.part = 0.2f; snprintf(work.detail, sizeof work.detail, "a moment");
    if (sys_run(cmd, ".", "temp/log_link.txt") != 0) return fail("The game could not be put together: the reason is in temp/log_link.txt.");
    work.part = 0.8f;
    sys_mkdir("fonts");
    static const char *const font[] = { "Poppins-Regular.ttf", "Poppins-Medium.ttf", "Poppins-Bold.ttf", "OFL-Poppins.txt" };
    for (int i = 0; i < 4; i++) { char a[80], b[80]; snprintf(a, sizeof a, "engine/fonts/%s", font[i]); snprintf(b, sizeof b, "fonts/%s", font[i]); sys_copy(a, b); }
    if (!sys_copy("temp/game" EXE, GAME->exe)) return fail("%s cannot be written: is the game open?", GAME->exe);
    if (!note(work.game)) return fail("%s cannot be written.", built_txt(work.game));
    sys_new_icons();
    return true;
}

static int thread(void *u)
{
    (void)u;
    bool (*const f[S_COUNT])(void) = { NULL, tools, translate, compile, link_game };
    char own[80];
    snprintf(own, sizeof own, "temp/%s", GAME->id);
    if (!sys_mkdir("temp") || !sys_mkdir(own) || !sys_mkdir(folder("gen")) || !sys_mkdir(folder("obj"))) fail("This folder cannot be written to: move the launcher to a folder of yours" NOT_THERE ".");
    else for (work.step = S_FILES; work.step < S_COUNT; work.step++) {
        work.part = 0; work.detail[0] = 0;
        if (f[work.step] && !f[work.step]()) break;
    }
    work.done = work.step == S_COUNT;
    work.running = false;
    return 0;
}

static void begin(void)
{
    SDL_setenv("ZIG_GLOBAL_CACHE_DIR", CACHE, 1); SDL_setenv("ZIG_LOCAL_CACHE_DIR", CACHE, 1);       /* nothing is left elsewhere on the PC */
    work.running = true; work.done = work.stop = false; work.error[0] = 0; work.step = 0;
}
void work_start(void)
{
    if (work.running) return;
    begin();
    SDL_DetachThread(SDL_CreateThread(thread, "work", NULL));
}

/* ---- without a window, for RecompLauncher (recomplauncher.json, "prepare") ------------------------------------------------------------------
 * CobraSplendente --prepare --files=FOLDER builds every game whose files are in the folder (or beside the launcher, or in roms/) and is not built yet. It
 * prints "progress 0..1 what", at the end what went wrong; "wrong-input game why" when the folder is to be chosen again. 0 = there is a game to play */
static int prepared(const char *say) { FILE *f = file_open("prepared.txt", "w"); if (f) { fprintf(f, "version=%s\n", VERSION); fclose(f); } sys_print(say); return 0; }      /* the file RecompLauncher looks for */
int work_prepare(const char *dir)
{
    static const float at[S_COUNT + 1] = { 0, 0, 0.25f, 0.35f, 0.95f, 1 };          /* where each step begins, of a game's share */
    static const char *const what[S_COUNT] = { "Starting", "Getting the C compiler", "Translating", "Compiling", "Putting together" };
    int todo[GAMES], n = 0, ready = 0;
    char line[1200];
    sys_print("progress 0 Looking for the games' files");
    work_find();
    if (dir && *dir) work_search(dir);
    for (int g = 0; g < GAMES; g++) {
        const bool roms = *work.file[g].roms, disk = *work.file[g].disk || !games[g].chd;
        if (work_built(g) && ((roms && disk) || work_has_files(g))) { if (roms && disk) note(g); ready++; }          /* the folder may be another one than last time */
        else if (roms && disk) todo[n++] = g;
        else if ((roms || disk) && games[g].chd) { snprintf(line, sizeof line, "%s: %s is there, %s%s is not.", games[g].title, roms ? "its ROMs' zip" : games[g].chd, roms ? "" : games[g].id, roms ? games[g].chd : ".zip"); sys_print(line); }
    }
    if (!n && ready) return prepared("progress 1 Already built");
    if (!n) {
        sys_print("wrong-input game No game is complete in that folder. They need: racjamdx.zip and 676a04.chd; bujutsu.zip and 645c04.chd; racingj.zip; racingj2.zip; thrilld.zip.");
        return 1;
    }
    { char old[] = "prepared.txt"; remove(old); }
    for (int i = 0; i < n; i++) {
        work_choose(todo[i]); begin();
        SDL_Thread *t = SDL_CreateThread(thread, "work", NULL);
        char last[1200] = "";
        for (bool on = true; on; SDL_Delay(200)) {
            on = work.running;
            const int s = work.step < S_COUNT ? work.step : S_COUNT - 1;
            float p = work.part < 0 ? 0 : work.part > 1 ? 1 : work.part;
            if (!on) p = work.done ? 1 : 0;
            snprintf(line, sizeof line, "progress %.3f %s: %s%s%s", (i + at[s] + (at[s + 1] - at[s]) * p) / n, GAME->title, what[s], *work.detail && on ? ", " : "", on ? work.detail : "");
            if (on && strcmp(line, last)) { sys_print(line); snprintf(last, sizeof last, "%s", line); }
        }
        SDL_WaitThread(t, NULL);
        if (!work.done) { snprintf(line, sizeof line, "%s could not be built. %s", GAME->title, work.error); sys_print(line); return 1; }           /* temp/ stays: the logs are there */
        ready++;
    }
    work_tidy();
    return prepared("progress 1 Ready to play");
}
/* starts a game built before, as Play does; the files may have moved with their folder. False: the window is needed */
bool work_play_now(const char *id, const char *dir)
{
    const int g = work_id(id);
    if (g < 0) return false;
    work_choose(g);
    if (!work_built(g)) return false;
    if (!work_has_files(g)) { if (dir && *dir) work_search(dir); if (work_complete(g)) note(g); }
    return work_play();
}

bool work_leftovers(void) { return sys_exists("temp"); }
double work_leftover_mb(void) { return sys_tree_mb("temp"); }
bool work_tidy(void) { return sys_remove_tree("temp"); }
bool work_play(void) { return sys_spawn(GAME->exe); }
