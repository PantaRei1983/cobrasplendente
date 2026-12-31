/* linux.c -- the launcher's system side on Linux (win.c is Windows'). What a desktop has anyway does the rest, as programs of their own: curl or wget
 * downloads, kdialog or zenity asks for a file */
#ifdef __linux__
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <SDL2/SDL.h>
#include "work.h"

/* starts a program. out, err: descriptors for it, -1 = as ours. tool: one of the system's (or the compiler), for which Steam's own libraries, should
 * Steam have started us, are the wrong ones */
static pid_t start(char *const *argv, int out, int err, bool tool, bool gentle)
{
    extern char **environ;
    int n = 0, k = 0;
    while (environ[n]) n++;
    char **env = malloc((size_t)(n + 1) * sizeof *env);                      /* made before the fork: other threads are at work */
    if (!env) return -1;
    for (int i = 0; i < n; i++) if (!tool || (strncmp(environ[i], "LD_LIBRARY_PATH=", 16) && strncmp(environ[i], "LD_PRELOAD=", 11))) env[k++] = environ[i];
    env[k] = NULL;
    const pid_t p = fork();
    if (p) { free(env); return p; }
    const int none = open("/dev/null", O_RDWR);
    dup2(none, 0);
    if (out >= 0) dup2(out, 1);
    if (err >= 0) dup2(err, 2);
    for (int i = 3; i < 256; i++) close(i);
    if (gentle && nice(5) < 0) {}
    signal(SIGPIPE, SIG_DFL);
    execvpe(argv[0], argv, env);
    _exit(127);
}
static int result(int status) { return WIFEXITED(status) ? WEXITSTATUS(status) : WIFSIGNALED(status) ? 128 + WTERMSIG(status) : 1; }
static int wait_for(pid_t p) { int s = 0; while (waitpid(p, &s, 0) < 0) if (errno != EINTR) return -1; return result(s); }

static bool have(const char *program)
{
    const char *p = getenv("PATH");
    char t[1200];
    for (p = p ? p : "/usr/bin:/bin"; *p; ) {
        const size_t n = strcspn(p, ":");
        snprintf(t, sizeof t, "%.*s/%s", (int)n, p, program);
        if (n && !access(t, X_OK)) return true;
        p += n; if (*p) p++;
    }
    return false;
}

/* ---- downloads: the file grows on the disk, the server's headers in another one beside it say how long it will be ------------------------------ */
static double size_of(const char *path) { struct stat s; return stat(path, &s) ? 0 : (double)s.st_size; }
static double length_in(const char *path)      /* the last Content-Length: the ones before are of addresses that sent us on */
{
    char l[2000];
    double n = 0;
    FILE *f = fopen(path, "r");
    while (f && fgets(l, sizeof l, f)) {
        const char *p = l; while (*p == ' ') p++;
        if (!strncasecmp(p, "HTTP/", 5)) n = 0;
        if (!strncasecmp(p, "Content-Length:", 15)) n = atof(p + 15);
    }
    if (f) fclose(f);
    return n;
}
bool sys_download(const char *url, const char *to, volatile float *part, char *detail, int dn, volatile bool *stop, char *why, int wn)
{
    char head[1100], says[1100];
    snprintf(head, sizeof head, "%s.head", to); snprintf(says, sizeof says, "%s.says", to);
    remove(to); remove(head); remove(says);
    char *const curl[] = { "curl", "-fsSL", "--connect-timeout", "30", "-A", "CobraSplendente", "-D", head, "-o", (char *)to, "--", (char *)url, NULL };
    char *const wget[] = { "wget", "-nv", "-S", "-t", "2", "-T", "30", "-U", "CobraSplendente", "-o", head, "-O", (char *)to, "--", (char *)url, NULL };
    const bool c = have("curl");
    if (!c && !have("wget")) { snprintf(why, (size_t)wn, "Downloading needs the program curl or wget: install one of them and try again."); return false; }
    const int err = open(says, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (err < 0) { snprintf(why, (size_t)wn, "%s cannot be written.", to); return false; }
    const pid_t p = start(c ? curl : wget, err, err, true, false);
    close(err);
    if (p < 0) { snprintf(why, (size_t)wn, "The download could not start."); return false; }
    int status = 0;
    bool stopped = false;
    while (waitpid(p, &status, WNOHANG) == 0) {
        const double got = size_of(to), size = length_in(head);
        if (*stop && !stopped) { stopped = true; kill(p, SIGTERM); }
        if (size > 0 && got > 0) { *part = (float)(got / size); snprintf(detail, (size_t)dn, "%.0f of %.0f MB", got / 1e6, size / 1e6); }
        else if (got > 0) snprintf(detail, (size_t)dn, "%.1f MB", got / 1e6);
        SDL_Delay(100);
    }
    const int code = result(status);
    const double size = length_in(head);
    bool ok = !stopped && code == 0 && size_of(to) > 0;
    if (stopped) snprintf(why, (size_t)wn, "Stopped.");
    else if (ok && size > 0 && size_of(to) != size) { ok = false; snprintf(why, (size_t)wn, "The download was interrupted. Try again."); }
    else if (!ok) {
        char l[240] = "";
        FILE *f = fopen(c ? says : head, "r");
        while (f && fgets(l, sizeof l, f)) if (c) break;                     /* curl: its one line; wget: the last */
        if (f) fclose(f);
        l[strcspn(l, "\r\n")] = 0;
        snprintf(why, (size_t)wn, "The download did not work (%s %d%s%s). Check the internet connection and try again.", c ? "curl" : "wget", code, *l ? ": " : "", l);
    }
    remove(head); remove(says);
    if (!ok) remove(to);
    return ok;
}

/* ---- programs ----------------------------------------------------------------------------------------------------------------------------------- */
int sys_run(const char *cmd, const char *dir, const char *log)         /* words with spaces between them: every path in them is ours, from this folder */
{
    (void)dir;
    char *c = strdup(cmd), **argv = calloc(strlen(cmd) / 2 + 2, sizeof *argv), *save = NULL;
    int n = 0, code = -1;
    for (char *w = c ? strtok_r(c, " ", &save) : NULL; w && argv; w = strtok_r(NULL, " ", &save)) argv[n++] = w;
    const int o = open(log, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
    if (n) { const pid_t p = start(argv, o, o, true, true); if (p > 0) code = wait_for(p); }
    if (o >= 0) close(o);
    free(argv); free(c);
    return code == 127 ? -1 : code;
}

static pid_t game_is;
bool sys_spawn(const char *exe)
{
    if (access(exe, X_OK)) return false;
    char here[4200];
    snprintf(here, sizeof here, "%s%s", strchr(exe, '/') ? "" : "./", exe);                /* a name alone would be looked for among the system's programs */
    char *const argv[] = { here, NULL };
    const int none = open("/dev/null", O_RDWR | O_CLOEXEC);                  /* no terminal: the game keeps its log beside it */
    game_is = start(argv, none, none, false, false);
    close(none);
    return game_is > 0;
}
/* the window manager gives a new window the foreground by itself. The launcher stays until the game's is likely there, so that no other window comes up between */
void sys_hand_over(void)
{
    if (game_is <= 0) return;
    for (int t = 0; t < 75 && !SDL_HasEvent(SDL_QUIT); t++) { siginfo_t i = { 0 }; if (!waitid(P_PID, (id_t)game_is, &i, WEXITED | WNOHANG | WNOWAIT) && i.si_pid) break; SDL_PumpEvents(); SDL_Delay(20); }
}
int sys_wait(void) { return game_is > 0 ? wait_for(game_is) : 1; }
void sys_print(const char *line) { printf("%s\n", line); fflush(stdout); }

/* ---- a file to choose --------------------------------------------------------------------------------------------------------------------------- */
bool sys_open_dialog(const char *title, const char *filter, char *path, int n)
{
    const char *const desk = getenv("XDG_CURRENT_DESKTOP"), *const home = getenv("HOME");
    const bool k = have("kdialog"), z = have("zenity"), kde = k && (!z || (desk && strstr(desk, "KDE")));
    char f[4][160], all[700] = "";
    int nf = 0, fd[2];
    if (!k && !z) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "CobraSplendente", "Choosing a file needs the program zenity or kdialog, and neither is installed.\n\nDrop the file on this window instead, or put it in the roms folder and start the launcher again.", SDL_GetKeyboardFocus());
        return false;
    }
    for (const char *p = filter; *p && nf < 4; nf++) {                       /* pairs of strings, each ended by a zero */
        const char *const name = p, *const what = p + strlen(p) + 1;
        p = what + strlen(what) + 1;
        const char *const w = !strcmp(what, "*.*") ? "*" : what;
        char up[40]; snprintf(up, sizeof up, "%s", w); for (char *c = up; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
        const bool two = strcmp(up, w);
        if (kde) { const size_t l = strlen(all); snprintf(all + l, sizeof all - l, "%s%s%s%s|%s", l ? "\n" : "", w, two ? " " : "", two ? up : "", !strcmp(w, "*") ? "All files" : name); }
        else snprintf(f[nf], sizeof f[nf], "--file-filter=%s | %s%s%s", !strcmp(w, "*") ? "All files" : name, w, two ? " " : "", two ? up : "");
    }
    char *argv[12];
    int a = 0;
    if (kde) { argv[a++] = "kdialog"; argv[a++] = "--title"; argv[a++] = (char *)title; argv[a++] = "--getopenfilename"; argv[a++] = (char *)(home ? home : "."); argv[a++] = all; }
    else { static char t[300]; snprintf(t, sizeof t, "--title=%s", title); argv[a++] = "zenity"; argv[a++] = "--file-selection"; argv[a++] = t; for (int i = 0; i < nf; i++) argv[a++] = f[i]; }
    argv[a] = NULL;
    if (pipe2(fd, O_CLOEXEC)) return false;
    fcntl(fd[0], F_SETFL, O_NONBLOCK);
    const pid_t p = start(argv, fd[1], -1, true, false);
    close(fd[1]);
    int got = 0, status = 0;
    char b[4200];
    for (bool on = p > 0; on; ) {              /* the desktop must not think that this window hangs */
        on = waitpid(p, &status, WNOHANG) == 0;
        for (ssize_t r; got < (int)sizeof b - 1 && (r = read(fd[0], b + got, sizeof b - 1 - (size_t)got)) > 0; ) got += (int)r;
        SDL_PumpEvents(); SDL_FlushEvents(SDL_KEYDOWN, SDL_MOUSEWHEEL);
        if (on) SDL_Delay(20);
    }
    close(fd[0]);
    b[got] = 0; b[strcspn(b, "\r\n")] = 0;
    if (p <= 0 || result(status) || !*b || strlen(b) >= (size_t)n) return false;
    snprintf(path, (size_t)n, "%s", b);
    return true;
}

/* ---- files ---------------------------------------------------------------------------------------------------------------------------------------- */
void sys_new_icons(void) {}
void sys_runnable(const char *path) { struct stat s; if (!stat(path, &s)) chmod(path, s.st_mode | ((s.st_mode & 0444) >> 2)); }
bool sys_mkdir(const char *path) { return !mkdir(path, 0755) || errno == EEXIST; }
bool sys_exists(const char *path) { return !access(path, F_OK); }
bool sys_move(const char *from, const char *to) { return !rename(from, to); }
bool sys_copy(const char *from, const char *to)                         /* beside it first, then in its place: a program that runs keeps its old file */
{
    char p[1100], b[1 << 15];
    struct stat s;
    FILE *const i = fopen(from, "rb");
    snprintf(p, sizeof p, "%s.part", to);
    FILE *const o = i ? fopen(p, "wb") : NULL;
    bool ok = o != NULL;
    for (size_t n; ok && (n = fread(b, 1, sizeof b, i)) > 0; ) ok = fwrite(b, 1, n, o) == n;
    if (i && (ferror(i) || fstat(fileno(i), &s))) ok = false;
    if (i) fclose(i);
    if (o && fclose(o)) ok = false;
    if (ok) ok = !chmod(p, s.st_mode & 0777) && !rename(p, to);
    if (!ok && o) remove(p);
    return ok;
}

static bool walk(const char *dir, bool del, double *mb)                 /* a link: never what it points to */
{
    char p[2048];
    bool ok = true;
    struct stat s;
    if (lstat(dir, &s)) return false;
    if (!S_ISDIR(s.st_mode)) { if (mb) *mb += (double)s.st_size / 1e6; return !del || !unlink(dir); }
    DIR *const d = opendir(dir);
    if (!d) return false;
    for (struct dirent *e; (e = readdir(d)); ) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        if ((size_t)snprintf(p, sizeof p, "%s/%s", dir, e->d_name) >= sizeof p) { ok = false; continue; }
        ok &= walk(p, del, mb);
    }
    closedir(d);
    return ok && (!del || !rmdir(dir));
}
bool sys_remove_tree(const char *path) { return walk(path, true, NULL); }
double sys_tree_mb(const char *path) { double mb = 0; walk(path, false, &mb); return mb; }
#endif
