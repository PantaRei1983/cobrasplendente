/* work.h -- the launcher's work, away from its window: find the player's files, get the C compiler, translate, compile, link, tidy up */
#ifndef WORK_H
#define WORK_H
#include <stdbool.h>
#include <stdint.h>

#include "../games.h"

#define VERSION "0.50b"                              /* a game built by another version is offered to be built again */

enum { S_FILES, S_TOOLS, S_TRANSLATE, S_COMPILE, S_LINK, S_COUNT };
typedef struct {
    int game;                                  /* the one on the window, and the one being built */
    struct { char roms[1024], disk[1024]; } file[GAMES];                      /* the player's files for each, "" = not found; an NWK-TR game has no disk */
    volatile int step;                         /* the one running, S_COUNT = finished */
    volatile float part;                       /* of the step, 0..1 */
    char detail[200], error[600];
    volatile bool running, done, stop;
} Work;
extern Work work;

void work_choose(int g);                       /* another game */
bool work_complete(int g);                     /* its files were found */
int work_id(const char *id);                   /* the game with MAME's name; -1 = none */
void work_find(void);                          /* looks beside the launcher and in roms/ */
void work_take(const char *path);              /* a file the player chose or dropped: it may be of another game, which then comes to the window */
bool work_built(int g);                        /* the game is there, and of this version */
bool work_present(int g);                      /* the game is there */
void work_start(void);                         /* on a thread of its own */
bool work_leftovers(void);                     /* temp/ exists */
double work_leftover_mb(void);
bool work_tidy(void);                          /* deletes temp/ */
bool work_play(void);
void work_search(const char *dir);             /* looks through a folder and those inside it */
int work_prepare(const char *dir);             /* for RecompLauncher, without a window: builds what is to be built, prints how far it is; the exit code */
bool work_play_now(const char *id, const char *dir);                         /* starts a game without the window; false: it is not built */

/* update.c: the launcher's own new versions */
enum { U_NONE, U_CHECKING, U_NEWEST, U_FOUND, U_LOADING, U_REPLACING, U_READY, U_FAILED };
typedef struct {
    volatile int state;
    volatile float part;                       /* of the download, 0..1 */
    volatile bool stop;
    char version[40], url[400], sum[80], detail[200], error[400];             /* the newest one's tag, file and SHA-256 */
} Update;
extern Update update;
void update_check(void);                       /* on a thread: U_CHECKING, then U_NEWEST, U_FOUND or U_FAILED */
void update_start(void);                       /* on a thread: U_LOADING, U_REPLACING, then U_READY or U_FAILED */
bool update_restart(void);                     /* the new launcher; this one is to close */
void update_clean(void);                       /* at the start: the old files go */
bool sha_is(const char *path, const char *want);                             /* a file's SHA-256, in small letters */

/* win.c, linux.c: what only the system can do. Paths are UTF-8; http_get reports 0..1 and stops when asked */
bool sys_download(const char *url, const char *to, volatile float *part, char *detail, int dn, volatile bool *stop, char *why, int wn);
int sys_run(const char *cmd, const char *dir, const char *log);        /* waits; the exit code, -1 = did not start */
bool sys_spawn(const char *exe);
int sys_wait(void);                     /* for the end of what was started; its exit code */
void sys_print(const char *line);       /* to whoever started the launcher and listens */
void sys_hand_over(void);               /* waits for the window of what was started, and puts it in front */
bool sys_open_dialog(const char *title, const char *filter, char *path, int n);
bool sys_mkdir(const char *path);
bool sys_exists(const char *path);
bool sys_remove_tree(const char *path);
double sys_tree_mb(const char *path);
bool sys_copy(const char *from, const char *to);
bool sys_move(const char *from, const char *to);
void sys_runnable(const char *path);           /* Linux: a file out of an archive is no program until it is said to be one */
void sys_new_icons(void);                      /* Explorer keeps old icons for programs it has seen: look again */
#endif
