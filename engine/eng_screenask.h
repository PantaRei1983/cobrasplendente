/* eng_screenask.h -- A NEW RESOLUTION IS NOT APPLIED WHILE IT IS BEING CHOSEN. The Resolution row only notes it; leaving the Display page (Back, another
 * page, closing the menu) with a new one asks whether to use it or keep the one in use. Then, for a new exclusive full-screen mode, the 15 s in which it
 * has to be kept (eng_modeguard.h), as a window over the menu too.
 *
 * Included by a menu file twice: first for the logic, then with SA_DRAW for the window, when the drawing functions exist. The including file defines:
 *   SA_NAV(k)  the menu's own step k (its numbers are ECM_UP .. ECM_CLOSE's)       SA_GOTO(t)  show page t       SA_ON_PAGE()  is Display shown?
 *   SA_LABEL(w, h, buf, n)  a resolution's name      SA_MODE(m)  a window mode's name      SA_FIXED()  the windows are placed by a layout
 *   and for SA_DRAW: SA_U SA_BOX SA_TEXT SA_CLICKED SA_HOVER SA_TITLE SA_BODY SA_SMALL (fonts) SA_PAD (a pad was used last) */
#ifndef SA_DRAW
#include "eng_screenask_api.h"
enum { SA_UP, SA_DOWN, SA_LEFT, SA_RIGHT, SA_OK, SA_BACK, SA_TABPREV, SA_TABNEXT, SA_CLOSE, SA_PAGE = 100 };
static bool sa_new; static int sa_w, sa_h, sa_m;             /* the resolution chosen and not applied yet; the window mode chosen with it (-1 = none) */
static int sa_state, sa_next = -1, sa_sel;                   /* 0 nothing, 1 "apply?", 2 "keep?"; the step that waits for the answer; the marked button */
static struct { char t[64]; int mode; } sa_b[3]; static int sa_nb;   /* the buttons: apply in this window mode, -1 = keep the old resolution */
static char sa_l1[160], sa_l2[160];

static void sa_drop(void) { sa_new = false; sa_m = -1; sa_state = 0; sa_next = -1; }
static void sa_res(int *w, int *h) { eng_scr_t c; if (sa_new) { *w = sa_w; *h = sa_h; return; } eng_scr_current(&c); *w = c.w; *h = c.h; }
static void sa_pick(int w, int h)                            /* the Resolution row */
{
    eng_scr_t c; eng_scr_current(&c);
    if (w == c.w && h == c.h) { sa_new = false; sa_m = -1; return; }
    if (!sa_new) sa_m = -1;
    sa_new = true; sa_w = w; sa_h = h;
}
static int sa_mode(void) { eng_scr_t c; if (sa_new && sa_m >= 0) return sa_m; eng_scr_current(&c); return c.mode; }
static void sa_pick_mode(int m) { if (sa_new) { sa_m = m; return; } eng_scr_t c; eng_scr_current(&c); eng_scr_apply(c.w, c.h, m); }   /* with a new resolution: both later */
static bool sa_busy(void)
{
    if (sa_state != 2 && eng_scr_guard_left()) { sa_state = 2; }
    return sa_state != 0;
}
static void sa_ask(void)
{
    eng_scr_t c; eng_scr_current(&c);
    char a[48], b[48]; SA_LABEL(c.w, c.h, a, sizeof a); SA_LABEL(sa_w, sa_h, b, sizeof b);
    const int ultra = eng_scr_ultrawide(sa_w, sa_h), has = ultra && eng_scr_has_mode(sa_w, sa_h);
    snprintf(sa_l1, sizeof sa_l1, "Current: %s.  New: %s.", a, b);
    sa_nb = 0;
    #define SA_B(m, ...) (snprintf(sa_b[sa_nb].t, sizeof sa_b[0].t, __VA_ARGS__), sa_b[sa_nb++].mode = (m))
    if (ultra && sa_m < 0 && !SA_FIXED()) {
        const bool desk = eng_scr_fills(sa_w, sa_h, 1);
        if (has) SA_B(2, "Apply in exclusive full screen");
        SA_B(1, "Apply in desktop full screen");
        snprintf(sa_l2, sizeof sa_l2, "%s", has && desk ? "Ultrawide: the picture fills the screen in both modes."
                                          : has ? "Exclusive fills the screen; desktop has bars above and below."
                                          : desk ? "Ultrawide: the picture fills the screen."
                                          : "Not a mode of this monitor: the whole picture, with bars.");
    } else {
        const int m = sa_m >= 0 ? sa_m : c.mode;
        SA_B(m, "Apply");
        if (sa_m >= 0) snprintf(sa_l2, sizeof sa_l2, "Window mode: %s.", SA_MODE(m));
        else snprintf(sa_l2, sizeof sa_l2, "%s", m == 2 ? "The monitor switches to the new resolution." : "The size of the window on the screen does not change.");
    }
    SA_B(-1, "Keep %s", a);
    #undef SA_B
    sa_sel = 0; sa_state = 1;
}
static void sa_go_on(void)                                   /* answered: the step that was waiting */
{
    const int k = sa_next; sa_state = 0; sa_next = -1;
    if (k >= SA_PAGE) SA_GOTO(k - SA_PAGE); else if (k >= 0) SA_NAV(k);
}
static bool sa_leave(int k)                                  /* step k leaves the Display page: true = asked first, the step waits */
{
    if (!sa_new || !SA_ON_PAGE()) return false;
    sa_ask(); sa_next = k; return true;
}
static bool sa_leaves(int k, bool on_rows)                   /* (the steps that leave a page) */
{
    return k == SA_CLOSE || k == SA_BACK || k == SA_TABPREV || k == SA_TABNEXT || (!on_rows && (k == SA_UP || k == SA_DOWN));
}
static void sa_answer(int i)
{
    const int m = i >= 0 && i < sa_nb ? sa_b[i].mode : -1, w = sa_w, h = sa_h;
    sa_new = false; sa_m = -1;
    if (m >= 0) eng_scr_apply(w, h, m);
    if (eng_scr_guard_left()) { sa_state = 2; return; }
    sa_go_on();
}
static void sa_key(int k)
{
    if (sa_state == 2) { if (k == SA_BACK || k == SA_CLOSE) eng_scr_guard_answer(0); return; }      /* (keep = Y, not Enter: easily pressed again on a black screen) */
    if (k == SA_UP || k == SA_LEFT) sa_sel = (sa_sel + sa_nb - 1) % sa_nb;
    else if (k == SA_DOWN || k == SA_RIGHT) sa_sel = (sa_sel + 1) % sa_nb;
    else if (k == SA_OK) sa_answer(sa_sel);
    else if (k == SA_BACK || k == SA_CLOSE) sa_answer(-1);
}
#else
static void sa_draw(int ww, int wh)                          /* over the menu, while sa_busy() */
{
    const float u = SA_U, bh = 50 * u, gap = 10 * u;
    const int left = eng_scr_guard_left();
    if (sa_state == 2 && !left) { sa_go_on(); return; }      /* kept, or gone back */
    const int n = sa_state == 2 ? 2 : sa_nb;
    char l1[160]; snprintf(l1, sizeof l1, "%s", sa_l1);
    if (sa_state == 2) snprintf(l1, sizeof l1, "The previous settings return in %d second%s.", left, left == 1 ? "" : "s");
    const float dw = 740 * u < ww - 40 ? 740 * u : (float)ww - 40, dh = 150 * u + n * (bh + gap) + 14 * u, dx = ((float)ww - dw) / 2, dy = ((float)wh - dh) / 2;
    SA_BOX(0, 0, (float)ww, (float)wh, 0, nk_rgba(0, 0, 0, 120));
    SA_BOX(dx, dy, dw, dh, 14 * u, nk_rgb(28, 33, 46)); SA_BOX(dx, dy, dw, 5 * u, 2 * u, nk_rgb(245, 170, 35));
    SA_TEXT(SA_TITLE, dx + 16 * u, dy + 24 * u, dw - 32 * u, 40 * u, sa_state == 2 ? "Keep this display mode?" : "Apply the new resolution?", nk_rgb(238, 240, 245), 1);
    SA_TEXT(SA_SMALL, dx + 16 * u, dy + 70 * u, dw - 32 * u, 28 * u, l1, nk_rgb(200, 206, 218), 1);
    SA_TEXT(SA_SMALL, dx + 16 * u, dy + 98 * u, dw - 32 * u, 28 * u, sa_state == 2 ? "Nothing is saved until you keep it." : sa_l2, nk_rgb(150, 158, 175), 1);
    for (int i = 0; i < n; i++) {
        const struct nk_rect r = nk_rect(dx + 60 * u, dy + 142 * u + i * (bh + gap), dw - 120 * u, bh);
        const bool on = sa_state == 2 ? i == 0 : i == sa_sel, hov = SA_HOVER(r);
        SA_BOX(r.x, r.y, r.w, r.h, 10 * u, on ? (hov ? nk_rgb(255, 200, 90) : nk_rgb(245, 170, 35)) : hov ? nk_rgb(80, 86, 100) : nk_rgb(60, 66, 80));
        char t[96];
        if (sa_state == 2) snprintf(t, sizeof t, i ? "%s  Go back" : "%s  Keep it", i ? (SA_PAD ? eb_glyphs("B") : "Esc") : (SA_PAD ? eb_glyphs("Y") : "Y"));
        else snprintf(t, sizeof t, "%s", sa_b[i].t);
        SA_TEXT(SA_BODY, r.x, r.y, r.w, r.h, t, on ? nk_rgb(14, 14, 18) : nk_rgb(238, 240, 245), 1);
        if (SA_CLICKED(r)) { if (sa_state == 2) eng_scr_guard_answer(i == 0); else sa_answer(i); return; }
    }
}
#endif
