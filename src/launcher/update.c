/* update.c -- the launcher's new versions: the button under its version asks GitHub for the repository's releases; a newer one's zip (Linux: tar.gz) is
 * downloaded, checked, unpacked aside and put in the place of the files in this folder. The launcher then starts again as the new one. Started from an AppImage
 * (dist/AppRun says so), it takes the new AppImage instead, one file for another.
 *
 * Nothing is replaced before everything is there. What is replaced goes to _update/old first and comes back if anything fails; Windows lets a program that
 * runs be moved, not overwritten. Files that are not in the archive (roms, settings, the games) are not touched. */
#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "miniz.h"
#include "../files.h"
#include "work.h"

#define REPO "PantaRei1983/cobrasplendente"
#define API  "https://api.github.com/repos/" REPO "/releases?per_page=20"
#define FROM "https://github.com/" REPO "/releases/download/"        /* a release's files are nowhere else */
#define ME   "CobraSplendente" EXE
#ifdef _WIN32
#define SYSTEM "windows"                         /* in the name of the archive */
#define ENDS   ".zip"
#define SYSTEM_NAME "Windows"
#else
#define SYSTEM "linux"
#define ENDS   ".tar.gz"
#define SYSTEM_NAME "Linux"
#endif
enum { FILES_MOST = 400 };
static const char *appimage(void) { const char *const a = SDL_getenv("COBRA_APPIMAGE"); return a && *a ? a : NULL; }           /* the one this was started from */

Update update;

/* v0.21b: numbers, then letters; without letters it is the finished one, newer than its betas */
typedef struct { int n[3]; char tail[16]; } Ver;
static bool ver(const char *s, Ver *v)
{
    memset(v, 0, sizeof *v);
    if (*s == 'v' || *s == 'V') s++;
    if (*s < '0' || *s > '9') return false;
    for (int i = 0; i < 3 && *s >= '0' && *s <= '9'; i++) { char *e; v->n[i] = (int)strtol(s, &e, 10); s = *e == '.' ? e + 1 : e; if (*e != '.') break; }
    snprintf(v->tail, sizeof v->tail, "%s", s);
    return true;
}
static int newer(const Ver *a, const Ver *b)   /* > 0: a is newer than b */
{
    for (int i = 0; i < 3; i++) if (a->n[i] != b->n[i]) return a->n[i] - b->n[i];
    if (!*a->tail || !*b->tail) return !*a->tail - !*b->tail;
    return strcmp(a->tail, b->tail);
}

/* the text after "key": up to its closing quote. In GitHub's answer a quote inside a text is written \", so a key is never found in somebody's words */
static const char *text_of(const char *at, const char *end, const char *key, char *to, size_t n)
{
    char k[64];
    snprintf(k, sizeof k, "\"%s\":", key);
    const char *p = strstr(at, k);
    if (!p || p >= end) return NULL;
    for (p += strlen(k); *p == ' '; p++) ;
    size_t i = 0;
    if (*p != '"') { to[0] = 0; return p; }    /* null */
    for (p++; *p && *p != '"' && i + 1 < n; p++) { if (*p == '\\') return NULL; to[i++] = *p; }
    to[i] = 0;
    return *p == '"' ? p : NULL;
}
static bool has(const char *s, const char *word)      /* small and capital letters alike */
{
    const size_t n = strlen(word);
    for (; *s; s++) if (!SDL_strncasecmp(s, word, n)) return true;
    return false;
}

static bool ours(const char *u)                /* a file of a release: the one for this system, and in the form this one came in */
{
    const char *const name = strrchr(u, '/'), *const end = appimage() ? ".AppImage" : ENDS; const size_t l = strlen(u), k = strlen(end);
    return name && l > k && has(name, appimage() ? "x86_64" : SYSTEM) && !SDL_strcasecmp(u + l - k, end);
}
/* the newest release with a file for this system; false: none that can be read */
static bool newest(const char *json, const char *from, char *tag, size_t tn, char *url, size_t un, char *sum, size_t sn)
{
    Ver best; bool any = false;
    for (const char *r = strstr(json, "\"tag_name\":"), *next; r; r = next) {
        char t[40] = "", draft[8] = "";
        Ver v;
        next = strstr(r + 1, "\"tag_name\":");
        const char *const end = next ? next : r + strlen(r), *const d = strstr(r, "\"draft\":");
        if (d && d < end) { const char *q = d + 8; while (*q == ' ') q++; snprintf(draft, sizeof draft, "%.4s", q); }
        if (!text_of(r, end, "tag_name", t, sizeof t) || !strcmp(draft, "true") || !ver(t, &v) || (any && newer(&v, &best) <= 0)) continue;
        for (const char *a = r; ; ) {          /* its files: each has its digest, then its address */
            char u[400] = "", s[80] = "";
            const char *const e = text_of(a, end, "browser_download_url", u, sizeof u);
            if (!e) break;
            if (ours(u) && !strncmp(u, from, strlen(from))) {
                if (!text_of(a, e, "digest", s, sizeof s) || strncmp(s, "sha256:", 7)) s[0] = 0;
                snprintf(tag, tn, "%s", t); snprintf(url, un, "%s", u); snprintf(sum, sn, "%s", *s ? s + 7 : "");
                best = v; any = true;
                break;
            }
            a = e;
        }
    }
    return any;
}

static char *read_all(const char *path)
{
    FILE *f = file_open(path, "rb");
    char *t = malloc((4 << 20) + 1);
    size_t n = 0;
    if (f && t) n = fread(t, 1, 4 << 20, f);
    if (f) fclose(f);
    if (t) t[n] = 0;
    return t;
}
static bool fail(const char *why) { snprintf(update.error, sizeof update.error, "%s", why); return false; }

/* ---- the question ---------------------------------------------------------------------------------------------------------------------------- */
static int check(void *u)
{
    (void)u;
    const char *const test = SDL_getenv("COBRA_UPDATE_URL");          /* tests: another server's answer */
    char why[300] = "", tag[40], from[200];
    Ver v, mine;
    bool ok = sys_mkdir("_update") && sys_download(test ? test : API, "_update/releases.json", &update.part, update.detail, sizeof update.detail, &update.stop, why, sizeof why);
    if (!ok) fail(*why ? why : "This folder cannot be written to.");
    char *const t = ok ? read_all("_update/releases.json") : NULL;
    snprintf(from, sizeof from, "%s", FROM);
    if (test) { snprintf(from, sizeof from, "%s", test); char *s = strrchr(from, '/'); if (s) s[1] = 0; }
    if (ok && (!t || !newest(t, from, tag, sizeof tag, update.url, sizeof update.url, update.sum, sizeof update.sum))) ok = fail("GitHub's answer has no version for " SYSTEM_NAME " in it. Look at github.com/" REPO "/releases");
    free(t);
    sys_remove_tree("_update");
    if (!ok) { update.state = U_FAILED; return 0; }
    ver(tag, &v); ver(VERSION, &mine);
    snprintf(update.version, sizeof update.version, "%s", tag);
    update.state = newer(&v, &mine) > 0 ? U_FOUND : U_NEWEST;
    return 0;
}

/* ---- the new version ------------------------------------------------------------------------------------------------------------------------- */
static size_t zread(void *u, mz_uint64 at, void *b, size_t n) { FILE *f = u; return fseeko(f, (off_t)at, SEEK_SET) ? 0 : fread(b, 1, n, f); }
static size_t zwrite(void *u, mz_uint64 at, const void *b, size_t n) { (void)at; return fwrite(b, 1, n, u); }
static void folders(char *p) { for (char *s = strchr(p, '/'); s; s = strchr(s + 1, '/')) { *s = 0; sys_mkdir(p); *s = '/'; } }

static char (*name)[260]; static int names;    /* the new files, from this folder */

/* one of the archive's files, put aside; false: its name is not one of ours */
static bool put_aside(const char *s, char *p, size_t n)
{
    if (!*s || *s == '/' || strstr(s, "..") || strpbrk(s, ":\\") || strlen(s) >= sizeof *name || names == FILES_MOST) return false;
    snprintf(p, n, "_update/new/%s", s);
    folders(p);
    snprintf(name[names++], sizeof *name, "%s", s);
    return true;
}
/* a tar.gz: gzip's head and foot by hand, what is between by miniz. In the tar each file has a block of 512 bytes before it: name, permissions, size, its folder */
static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static bool tar_name(const uint8_t *h, char *to, size_t n) { return snprintf(to, n, "%.155s%s%.100s", (const char *)h + 345, h[345] ? "/" : "", (const char *)h) < (int)n; }
static bool untar(FILE *f)
{
    fseeko(f, 0, SEEK_END);
    const size_t n = (size_t)ftello(f); size_t got = 0, at = 10;
    uint8_t *const z = n > 18 && n < 200u << 20 ? malloc(n) : NULL, *t = NULL;
    bool ok = z && !fseeko(f, 0, SEEK_SET) && fread(z, 1, n, f) == n && z[2] == 8 && !(z[3] & 0xe6);
    if (ok && z[3] & 8) { while (at < n && z[at]) at++; at++; }            /* the name of what was packed */
    if (ok && at + 8 < n) t = tinfl_decompress_mem_to_heap(z + at, n - at - 8, &got, 0);
    ok = t && le32(z + n - 4) == (uint32_t)got && le32(z + n - 8) == (uint32_t)mz_crc32(MZ_CRC32_INIT, t, got);
    char top[260] = "", s[300], p[600]; bool me = false;
    for (int pass = 0; pass < 2 && ok; pass++) {
        for (size_t a = 0; a + 512 <= got && t[a] && ok; ) {
            const uint8_t *const h = t + a; const size_t size = (size_t)strtoull((const char *)h + 124, NULL, 8); const char kind = (char)h[156];
            if (size > got - a - 512 || !tar_name(h, s, sizeof s)) { ok = false; break; }
            const char *const last = strrchr(s, '/');
            if (kind != '0' && kind) { if (kind != '5') ok = false; }      /* files and folders only: no links */
            else if (!pass) { if (!me && !strcmp(last ? last + 1 : s, ME)) { snprintf(top, sizeof top, "%.*s", last ? (int)(last + 1 - s) : 0, s); me = true; } }
            else if (!strncmp(s, top, strlen(top))) {
                if (update.stop || !put_aside(s + strlen(top), p, sizeof p)) { ok = false; break; }
                FILE *const o = file_open(p, "wb");
                ok = o && fwrite(h + 512, 1, size, o) == size;
                if (o && fclose(o)) ok = false;
                if (strtoul((const char *)h + 100, NULL, 8) & 0111) sys_runnable(p);
            }
            a += 512 + ((size + 511) & ~(size_t)511);
        }
        ok = ok && me;
    }
    free(z); mz_free(t);
    return ok;
}

/* the archive has everything in one folder, whatever its name: the one the launcher is in */
static bool unpack(const char *zip)
{
    mz_zip_archive z;
    char p[600], top[260] = "";
    bool ok = false, me = false;
    FILE *f = file_open(zip, "rb");
    if (!f) return false;
    names = 0;
    if (fgetc(f) == 0x1f && fgetc(f) == 0x8b) { ok = untar(f); fclose(f); return ok; }
    memset(&z, 0, sizeof z);
    z.m_pRead = zread; z.m_pIO_opaque = f;
    fseeko(f, 0, SEEK_END);
    if (mz_zip_reader_init(&z, (mz_uint64)ftello(f), 0)) {
        const mz_uint n = mz_zip_reader_get_num_files(&z);
        mz_zip_archive_file_stat st;
        for (mz_uint i = 0; i < n && !me; i++) if (mz_zip_reader_file_stat(&z, i, &st) && !st.m_is_directory) {
            const char *s = strrchr(st.m_filename, '/'); s = s ? s + 1 : st.m_filename;
            if (!strcmp(s, ME) && strlen(st.m_filename) < sizeof top) { snprintf(top, sizeof top, "%.*s", (int)(s - st.m_filename), st.m_filename); me = true; }
        }
        ok = me;
        for (mz_uint i = 0; i < n && ok; i++) {
            if (update.stop || !mz_zip_reader_file_stat(&z, i, &st)) { ok = false; break; }
            const char *const s = st.m_filename + strlen(top);
            if (st.m_is_directory || strncmp(st.m_filename, top, strlen(top))) continue;
            if (!put_aside(s, p, sizeof p)) { ok = false; break; }
            FILE *o = file_open(p, "wb");
            ok = o && mz_zip_reader_extract_to_callback(&z, i, zwrite, o, 0);           /* which checks the file's CRC too */
            if (o && fclose(o)) ok = false;
            if (!strcmp(s, ME) || (st.m_external_attr >> 16 & 0111)) sys_runnable(p);
        }
        mz_zip_reader_end(&z);
    }
    fclose(f);
    return ok;
}

/* all or nothing */
static bool replace(void)
{
    char a[600], b[600];
    int i, had[FILES_MOST];
    for (i = 0; i < names; i++) {
        snprintf(a, sizeof a, "%s", name[i]); folders(a);
        snprintf(b, sizeof b, "_update/old/%s", name[i]); folders(b);
        had[i] = sys_exists(a);
        if (had[i] && !sys_move(a, b)) break;
        snprintf(b, sizeof b, "_update/new/%s", name[i]);
        if (!sys_move(b, a)) { if (had[i]) { snprintf(b, sizeof b, "_update/old/%s", name[i]); sys_move(b, a); } break; }
    }
    if (i == names) return true;
    snprintf(update.error, sizeof update.error, "%s cannot be replaced: is it in use? Everything is as it was before.", name[i]);
    while (--i >= 0) {
        snprintf(a, sizeof a, "%s", name[i]); snprintf(b, sizeof b, "_update/new/%s", name[i]); sys_move(a, b);
        snprintf(b, sizeof b, "_update/old/%s", name[i]); if (had[i]) sys_move(b, a);
    }
    return false;
}

/* the AppImage: the new one arrives beside the old one, so that it takes its place at once and whole. The old one runs on until it is closed */
static bool get_appimage(void)
{
    char why[300] = "", to[4200], b[11] = ""; const char *const old = appimage(); bool ok;
    if (strlen(old) > 1000) return fail("The AppImage is too deep in its folders.");
    snprintf(to, sizeof to, "%s.new", old);
    if (!sys_download(update.url, to, &update.part, update.detail, sizeof update.detail, &update.stop, why, sizeof why)) { remove(to); return fail(why); }
    update.part = 1; snprintf(update.detail, sizeof update.detail, "checking");
    FILE *const f = file_open(to, "rb"); ok = f && fread(b, 1, sizeof b, f) == sizeof b && !memcmp(b, "\x7f""ELF", 4) && !memcmp(b + 8, "AI\2", 3); if (f) fclose(f);
    if (!ok || (*update.sum && !sha_is(to, update.sum))) { remove(to); return fail("The new version arrived damaged. Nothing was changed: try again."); }
    sys_runnable(to);
    update.state = U_REPLACING;
    if (sys_move(to, old)) return true;
    remove(to);
    return fail("The AppImage cannot be replaced: is its folder yours? Nothing was changed.");
}
static bool get(void)
{
    if (appimage()) return get_appimage();
    char why[300] = "";
    sys_remove_tree("_update");
    if (!sys_mkdir("_update") || !sys_mkdir("_update/new") || !sys_mkdir("_update/old")) return fail("This folder cannot be written to.");
    if (!sys_download(update.url, "_update/new.pack", &update.part, update.detail, sizeof update.detail, &update.stop, why, sizeof why)) return fail(why);
    update.part = 1; snprintf(update.detail, sizeof update.detail, "checking and unpacking");
    if (*update.sum && !sha_is("_update/new.pack", update.sum)) return fail("The new version arrived damaged. Nothing was changed: try again.");
    if (!name && !(name = malloc(FILES_MOST * sizeof *name))) return fail("Not enough memory.");
    if (!unpack("_update/new.pack")) return fail(update.stop ? "Stopped." : "The new version could not be unpacked: is there enough room on the disk? Nothing was changed.");
    update.state = U_REPLACING;
    return replace();
}
static int run(void *u)
{
    (void)u;
    const bool ok = get();
    if (!ok) sys_remove_tree("_update");
    update.state = ok ? U_READY : update.stop ? U_FOUND : U_FAILED;
    return 0;
}

static void start(int state, SDL_ThreadFunction f)
{
    update.part = 0; update.detail[0] = update.error[0] = 0; update.stop = false; update.state = state;
    SDL_Thread *t = SDL_CreateThread(f, "update", NULL);
    if (t) SDL_DetachThread(t); else { fail("The PC is out of memory."); update.state = U_FAILED; }
}
void update_check(void) { start(U_CHECKING, check); }
void update_start(void) { start(U_LOADING, run); }
bool update_restart(void) { return sys_spawn(appimage() ? appimage() : ME); }

/* what the last update left: the launcher that did it may still be closing */
static int clean(void *u) { (void)u; for (int i = 0; i < 40 && sys_exists("_update/old") && !sys_remove_tree("_update"); i++) SDL_Delay(250); return 0; }
void update_clean(void) { if (sys_exists("_update/old")) SDL_DetachThread(SDL_CreateThread(clean, "clean", NULL)); }
