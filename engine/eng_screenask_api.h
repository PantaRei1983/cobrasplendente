/* eng_screenask_api.h -- what the menu (eng_screenask.h) asks of the display file (eng_screenmode.h) */
#ifndef ENG_SCREENASK_API_H
#define ENG_SCREENASK_API_H
typedef struct { int w, h, mode, wide, shape; } eng_scr_t;   /* the render size (0 x 0 = native), 0 windowed / 1 desktop / 2 exclusive, widescreen, its shape (eng_reslist.h) */
void eng_scr_current(eng_scr_t *s);
void eng_scr_apply(int w, int h, int mode);
int  eng_scr_has_mode(int w, int h);
int  eng_scr_ultrawide(int w, int h);                        /* 0 no, 2 21:9, 3 32:9 */
int  eng_scr_fills(int w, int h, int mode);
int  eng_scr_guard_left(void);
void eng_scr_guard_answer(int keep);
#endif
