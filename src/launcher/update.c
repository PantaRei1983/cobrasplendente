/* update.c -- the launcher's new versions: the button under its version asks GitHub for the repository's releases; a newer one's zip is downloaded,
 * checked, unpacked aside and put in the place of the files in this folder. The launcher then starts again as the new one.
 *
 * Nothing is replaced before everything is there. What is replaced goes to _update/old first and comes back if anything fails; Windows lets a program that
 * runs be moved, not overwritten. Files that are not in the zip (roms, settings, the games) are not touched. */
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
#define SYSTEM "windows"                         /* in the name of the zip */
#define SYSTEM_NAME "Windows"
#else
#define SYSTEM "linux"
#define SYSTEM_NAME "Linux"
#endif
enum { FILES_MOST = 400 };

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

/* the newest release with a zip for this system; false: none that can be read */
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
            const char *const name = strrchr(u, '/');
            const size_t l = strlen(u);
            if (name && has(name, SYSTEM) && l > 4 && !SDL_strcasecmp(u + l - 4, ".zip") && !strncmp(u, from, strlen(from))) {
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

/* the zip has everything in one folder, whatever its name: the one the launcher is in */
static bool unpack(const char *zip)
{
    mz_zip_archive z;
    char p[600], top[260] = "";
    bool ok = false, me = false;
    FILE *f = file_open(zip, "rb");
    if (!f) return false;
    memset(&z, 0, sizeof z);
    z.m_pRead = zread; z.m_pIO_opaque = f;
    fseeko(f, 0, SEEK_END);
    names = 0;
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
            if (!*s || *s == '/' || strstr(s, "..") || strpbrk(s, ":\\") || strlen(s) >= sizeof *name || names == FILES_MOST) { ok = false; break; }
            snprintf(p, sizeof p, "_update/new/%s", s);
            folders(p);
            FILE *o = file_open(p, "wb");
            ok = o && mz_zip_reader_extract_to_callback(&z, i, zwrite, o, 0);           /* which checks the file's CRC too */
            if (o && fclose(o)) ok = false;
            if (!strcmp(s, ME) || (st.m_external_attr >> 16 & 0111)) sys_runnable(p);
            snprintf(name[names++], sizeof *name, "%s", s);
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

static bool get(void)
{
    char why[300] = "";
    sys_remove_tree("_update");
    if (!sys_mkdir("_update") || !sys_mkdir("_update/new") || !sys_mkdir("_update/old")) return fail("This folder cannot be written to.");
    if (!sys_download(update.url, "_update/new.zip", &update.part, update.detail, sizeof update.detail, &update.stop, why, sizeof why)) return fail(why);
    update.part = 1; snprintf(update.detail, sizeof update.detail, "checking and unpacking");
    if (*update.sum && !sha_is("_update/new.zip", update.sum)) return fail("The new version arrived damaged. Nothing was changed: try again.");
    if (!name && !(name = malloc(FILES_MOST * sizeof *name))) return fail("Not enough memory.");
    if (!unpack("_update/new.zip")) return fail(update.stop ? "Stopped." : "The new version could not be unpacked: is there enough room on the disk? Nothing was changed.");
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
bool update_restart(void) { return sys_spawn(ME); }

/* what the last update left: the launcher that did it may still be closing */
static int clean(void *u) { (void)u; for (int i = 0; i < 40 && sys_exists("_update/old") && !sys_remove_tree("_update"); i++) SDL_Delay(250); return 0; }
void update_clean(void) { if (sys_exists("_update/old")) SDL_DetachThread(SDL_CreateThread(clean, "clean", NULL)); }
