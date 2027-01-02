/* input.c -- see input.h. Keyboard, gamepad and mouse bindings are engine/eng_bind.c's; a wheel, a pedal set or a shifter (whatever SDL does not know
 * as a gamepad) is bound here, by moving it: every action can have one axis half, button or hat direction of one such device. */
#include "input.h"
#include "rec.h"
#include "steer.h"
#include "rumble.h"
#include "ffb_model.h"
#include "../board.h"
#include "eng_bind.h"
#include "eng_cfg.h"
#include "eng_ffb.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { A_LEFT, A_RIGHT, A_GAS, A_BRAKE, A_HAND, A_CLUTCH, A_UP, A_DOWN, A_G1, A_G2, A_G3, A_G4, A_G5, A_REV, A_VIEW, A_START, A_COIN, A_SERVICE, A_TEST, NDRIVE };
typedef struct { const char *label, *key; SDL_Scancode k1, k2; const char *pad; bool analog; int player; } Act;      /* player: 1 or 2 for the gamepad of that player, 0 any */
static const Act drive[NDRIVE] = {
    { "Steer left", "left", SDL_SCANCODE_LEFT, 0, "-leftx,dpleft", true }, { "Steer right", "right", SDL_SCANCODE_RIGHT, 0, "+leftx,dpright", true },
    { "Gas", "gas", SDL_SCANCODE_UP, SDL_SCANCODE_X, "+righttrigger", true }, { "Brake", "brake", SDL_SCANCODE_DOWN, SDL_SCANCODE_S, "+lefttrigger", true },
    { "Hand brake", "handbrake", SDL_SCANCODE_SPACE, 0, "a", true }, { "Clutch", "clutch", SDL_SCANCODE_C, 0, "", true },
    { "Gear up", "gear_up", SDL_SCANCODE_Z, 0, "rightshoulder", false }, { "Gear down", "gear_down", SDL_SCANCODE_A, 0, "leftshoulder", false },
    { "1st gear", "gear1", SDL_SCANCODE_KP_7, 0, "", false }, { "2nd gear", "gear2", SDL_SCANCODE_KP_1, 0, "", false }, { "3rd gear", "gear3", SDL_SCANCODE_KP_8, 0, "", false },
    { "4th gear", "gear4", SDL_SCANCODE_KP_2, 0, "", false }, { "5th gear", "gear5", SDL_SCANCODE_KP_9, 0, "", false }, { "Reverse", "reverse", SDL_SCANCODE_KP_3, 0, "", false },
    { "View change", "view", SDL_SCANCODE_V, 0, "y", false }, { "Start", "start", SDL_SCANCODE_RETURN, SDL_SCANCODE_1, "start", false }, { "Coin", "coin", SDL_SCANCODE_5, 0, "back", false },
    { "Service", "service", SDL_SCANCODE_9, 0, "", false }, { "Test", "test", SDL_SCANCODE_F2, 0, "", false } };

/* Fighting Wu-Shu 2nd!: two players, each a lever and three buttons, SHOT1 to 3 for the machine; and pairs of them on one button */
enum { F_UP, F_DOWN, F_LEFT, F_RIGHT, F_GUARD, F_PUNCH, F_KICK, F_GP, F_PK, F_GK, F_START, F_COIN, F_EACH, F_SERVICE = 2 * F_EACH, F_TEST, NFIGHT };
#define K(x) SDL_SCANCODE_##x
#define PLAYER(n, N, up, down, left, right, g, g2, p, p2, k, k2, start, start2, coin) \
    { N " up", "p" #n "_up", K(up), 0, "dpup,-lefty", false, n }, { N " down", "p" #n "_down", K(down), 0, "dpdown,+lefty", false, n }, \
    { N " left", "p" #n "_left", K(left), 0, "dpleft,-leftx", false, n }, { N " right", "p" #n "_right", K(right), 0, "dpright,+leftx", false, n }, \
    { N " guard", "p" #n "_guard", K(g), K(g2), "x", false, n }, { N " punch", "p" #n "_punch", K(p), K(p2), "y", false, n }, { N " kick", "p" #n "_kick", K(k), K(k2), "b", false, n }, \
    { N " guard + punch", "p" #n "_guard_punch", 0, 0, "leftshoulder", false, n }, { N " punch + kick", "p" #n "_punch_kick", 0, 0, "a", false, n }, { N " guard + kick", "p" #n "_guard_kick", 0, 0, "rightshoulder", false, n }, \
    { N " start", "p" #n "_start", K(start), K(start2), "start", false, n }, { N " coin", "p" #n "_coin", K(coin), 0, "back", false, n }
static const Act fight[NFIGHT] = {
    PLAYER(1, "1P", UP, DOWN, LEFT, RIGHT, Z, KP_1, X, KP_2, C, KP_3, RETURN, 1, 5), PLAYER(2, "2P", W, S, A, D, G, UNKNOWN, H, UNKNOWN, J, UNKNOWN, 2, UNKNOWN, 6),
    { "Service", "service", SDL_SCANCODE_9, 0, "", false, 0 }, { "Test", "test", SDL_SCANCODE_F2, 0, "", false, 0 } };
#undef K
#undef PLAYER
enum { MAXACT = 32 };
_Static_assert(NDRIVE <= MAXACT && NFIGHT <= MAXACT, "actions");
static const Act *act = drive; static int nact = NDRIVE;
#define FIGHT (act == fight)
#ifdef NWK
extern int nwk_cabinet;
static int cabinet(void) { return game->handbrake ? 1 : nwk_cabinet; }
#else
static int cabinet(void) { return 2; }
#endif
static bool lacks(int a) { return cabinet() < 2 && (a == A_CLUTCH || (a >= A_G1 && a <= A_REV) || (a == A_HAND && cabinet() < 1)); }        /* this cabinet has no such thing */

static eb_row bind[MAXACT];
typedef struct { char guid[40]; int axes, buttons, kind, idx, dir, rest, nth; } Raw;       /* kind 0 none, 1 axis, 2 button, 3 hat (dir = its mask); rest: where the axis stands untouched;
                                                                nth: of several devices of one make, counted from 0 */
static Raw raw[MAXACT];
enum { MAXDEV = 12 };
static struct { SDL_GameController *gc; SDL_Joystick *js; SDL_JoystickID id; char guid[40]; } dev[MAXDEV];       /* js: only a device that is no gamepad */
static int steer_range = 100, steer_curve = 15, stick_speed = 1, stick_lock = 100, stick_dead = 12, stick_help = 0, ffb = 60, shake = 100, auto_clutch = 1;
static bool ffb_rev, ffb_enhanced; static int wheel_calm;      /* ffb_model.h instead of the cabinet's motor; 0 .. 2: how much calmer the wheel's middle is */
enum { M_PAD, M_WHEEL, M_CUSTOM };             /* how a stick or the keys steer. A real wheel always goes straight through */
enum { LOCK = 479, STOP = 511 };               /* the game's full lock and the end of the arcade wheel's turn, from its middle */
enum { SENS = 150, HAND = 100 };
static int mode, pad_sens = SENS, hand_sens = HAND; static bool quick_bends = true;
static void wheel_view(void) { while (mode == M_WHEEL && eb_view() != EB_GAMEPAD) eb_view_step(1); }          /* who steers with a wheel sets that up first, not the keys */
static void set_mode(int m) { mode = m; eng_cfg_set_int("steer_mode", m); wheel_view(); }
static int rebinding = -1;
/* A wheel has one steering axis, not a left and a right: it has a row of its own. "Steer left" and "Steer right" are for a gamepad's stick and buttons, and keys */
static bool axis_row(void) { return !FIGHT && eb_view() == EB_GAMEPAD; }
static bool taking_axis;                       /* the input being waited for is the steering axis */
static bool steers(int a) { return !FIGHT && (a == A_LEFT || a == A_RIGHT); }
static int shown_n(void) { int n = 0; for (int a = 0; a < nact; a++) n += !lacks(a); return n; }
static int shown_at(int n) { int a = 0; for (; a < nact; a++) if (!lacks(a) && !n--) break; return a; }
static int first_pad;                          /* who gets the first gamepad: 0 player 1, 1 player 2 */

/* ---- devices ------------------------------------------------------------------------------------------------------------------------------ */
static void scan(void)
{
    for (int i = 0; i < MAXDEV; i++) {
        if (dev[i].gc && !SDL_GameControllerGetAttached(dev[i].gc)) { SDL_GameControllerClose(dev[i].gc); dev[i].gc = NULL; }
        if (dev[i].js && !SDL_JoystickGetAttached(dev[i].js)) { eng_ffb_forget(dev[i].id); SDL_JoystickClose(dev[i].js); dev[i].js = NULL; }
    }
    for (int j = 0; j < SDL_NumJoysticks(); j++) {
        const SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(j);
        int slot = -1;
        for (int i = MAXDEV - 1; i >= 0; i--) { if (!dev[i].gc && !dev[i].js) { if (slot != -2) slot = i; } else if (dev[i].id == id) slot = -2; }
        if (slot < 0) continue;
        dev[slot].id = id;
        if (SDL_IsGameController(j)) { dev[slot].gc = SDL_GameControllerOpen(j); if (dev[slot].gc) fprintf(stderr, "[INPUT] gamepad: %s\n", SDL_GameControllerName(dev[slot].gc)); }
        else if ((dev[slot].js = SDL_JoystickOpen(j))) {
            SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(dev[slot].js), dev[slot].guid, sizeof dev[slot].guid);
            fprintf(stderr, "[INPUT] wheel / joystick: %s, %d axes, %d buttons\n", SDL_JoystickName(dev[slot].js), SDL_JoystickNumAxes(dev[slot].js), SDL_JoystickNumButtons(dev[slot].js));
        }
    }
}

/* One wheel can be several devices with one GUID (a Fanatec CSL DD: 12 axes and 63 buttons, 8 axes and 108 buttons): they are told apart by their axes and buttons, and only
 * those alike in these too by their order. */
static bool alike(int i, const Raw *r) { return dev[i].js && !strcmp(dev[i].guid, r->guid) && SDL_JoystickNumAxes(dev[i].js) == r->axes && SDL_JoystickNumButtons(dev[i].js) == r->buttons; }
static SDL_Joystick *raw_js(const Raw *r)
{
    if (!r->kind) return NULL;
    int k = 0;
    for (int i = 0; i < MAXDEV; i++) if (alike(i, r) && k++ == r->nth) return dev[i].js;
    k = 0;                                     /* up to v0.50b the order was saved among all those with the GUID: a binding of then is still good */
    for (int i = 0; i < MAXDEV; i++) if (dev[i].js && !strcmp(dev[i].guid, r->guid) && k++ == r->nth) return alike(i, r) ? dev[i].js : NULL;
    return NULL;
}

static float raw_value(int a)                  /* 0..1 */
{
    const Raw *r = &raw[a];
    SDL_Joystick *js = raw_js(r);
    if (!js) return 0;
    if (r->kind == 2) return SDL_JoystickGetButton(js, r->idx);
    if (r->kind == 3) return (SDL_JoystickGetHat(js, r->idx) & r->dir) != 0;
    const float v = (float)(SDL_JoystickGetAxis(js, r->idx) - r->rest) * r->dir / (r->rest ? 65535.0f : 32767.0f);
    return v < 0 ? 0 : v > 1 ? 1 : v;
}

static void raw_save(int a)
{
    char k[48], v[160] = "";
    const Raw *r = &raw[a];
    snprintf(k, sizeof k, "wheel_%s", act[a].key);
    if (r->kind) snprintf(v, sizeof v, "%s %d %d %s %d %d %d %d", r->guid, r->axes, r->buttons, r->kind == 1 ? "axis" : r->kind == 2 ? "button" : "hat", r->idx, r->dir, r->rest, r->nth);
    eng_cfg_set(k, v);
}
static void raw_load(int a)
{
    char k[48], kind[16];
    Raw r = { 0 };
    snprintf(k, sizeof k, "wheel_%s", act[a].key);
    const char *v = eng_cfg_get(k);
    raw[a].kind = 0;
    if (!v || sscanf(v, "%39s %d %d %15s %d %d %d %d", r.guid, &r.axes, &r.buttons, kind, &r.idx, &r.dir, &r.rest, &r.nth) < 7) return;
    r.kind = !strcmp(kind, "axis") ? 1 : !strcmp(kind, "button") ? 2 : 3;
    raw[a] = r;
}

/* ---- binding a wheel by moving it --------------------------------------------------------------------------------------------------------- */
static int base[MAXDEV][32];
static bool held[MAXDEV][128];
static void capture_begin(int a)
{
    rebinding = a; taking_axis = false;
    eb_capture_begin();
    for (int i = 0; i < MAXDEV; i++) if (dev[i].js) {
        for (int k = 0; k < SDL_JoystickNumAxes(dev[i].js) && k < 32; k++) base[i][k] = SDL_JoystickGetAxis(dev[i].js, k);
        for (int k = 0; k < SDL_JoystickNumButtons(dev[i].js) && k < 128; k++) held[i][k] = SDL_JoystickGetButton(dev[i].js, k);
    }
}
static void raw_take(int a, int i, int kind, int idx, int dir, int rest)
{
    Raw r = { .axes = SDL_JoystickNumAxes(dev[i].js), .buttons = SDL_JoystickNumButtons(dev[i].js), .kind = kind, .idx = idx, .dir = dir, .rest = rest };
    memcpy(r.guid, dev[i].guid, sizeof r.guid);
    for (int k = 0; k < i; k++) r.nth += alike(k, &r);
    raw[a] = r; raw_save(a);
    if (!FIGHT && kind == 1 && (a == A_LEFT || a == A_RIGHT)) { r.dir = -dir; raw[a ^ 1] = r; raw_save(a ^ 1); set_mode(M_WHEEL); }        /* one axis steers both ways */
}
static void save(const char *k, const char *v) { eng_cfg_set(k, v); }

static bool capture(const SDL_Event *e, void *u)
{
    (void)u;
    const int a = rebinding;
    if (!e) { rebinding = -1; return true; }
    if (taking_axis && e->type != SDL_JOYAXISMOTION) {          /* the steering axis: nothing but an axis will do; Esc, or a gamepad's B, gives it up */
        if (!(e->type == SDL_KEYDOWN && e->key.keysym.scancode == SDL_SCANCODE_ESCAPE) && !(e->type == SDL_CONTROLLERBUTTONDOWN && e->cbutton.button == SDL_CONTROLLER_BUTTON_B)) return false;
        rebinding = -1; return true;
    }
    if (e->type == SDL_JOYAXISMOTION || e->type == SDL_JOYBUTTONDOWN || e->type == SDL_JOYBUTTONUP || e->type == SDL_JOYHATMOTION) {
        const SDL_JoystickID id = e->type == SDL_JOYAXISMOTION ? e->jaxis.which : e->type == SDL_JOYHATMOTION ? e->jhat.which : e->jbutton.which;
        for (int i = 0; i < MAXDEV; i++) if (dev[i].js && dev[i].id == id) {
            if (!taking_axis && steers(a) && raw[a].kind == 1) return false;              /* a wheel is set: half of its axis is not to be replaced */
            if (e->type == SDL_JOYBUTTONUP) { if (e->jbutton.button < 128) held[i][e->jbutton.button] = false; return false; }
            if (e->type == SDL_JOYBUTTONDOWN) { if (e->jbutton.button < 128 && held[i][e->jbutton.button]) return false; raw_take(a, i, 2, e->jbutton.button, 1, 0); rebinding = -1; return true; }
            if (e->type == SDL_JOYHATMOTION) { if (!e->jhat.value) return false; raw_take(a, i, 3, e->jhat.hat, e->jhat.value & -e->jhat.value, 0); rebinding = -1; return true; }
            if (e->jaxis.axis >= 32) return false;
            const int b = base[i][e->jaxis.axis], d = e->jaxis.value - b;
            if (abs(d) < 9000) return false;
            const bool steer = FIGHT || a == A_LEFT || a == A_RIGHT;
            raw_take(a, i, 1, e->jaxis.axis, d > 0 ? 1 : -1, steer ? 0 : b > 16000 ? 32767 : b < -16000 ? -32768 : 0);
            rebinding = -1;
            return true;
        }
    }
    eb_got g;
    const int r = eb_capture(e, &g);
    if (!r) return false;
    if (r > 0) eb_put(bind, nact, a, g.dev, g.val, save);
    rebinding = -1;
    return true;
}

/* ---- the menu's Controls page ------------------------------------------------------------------------------------------------------------- */
enum { R_MODE, R_SENS, R_HAND, R_BENDS, R_HELP, R_CURVE, R_SPEED, R_LOCK, R_DEAD, R_RANGE, R_CALM, R_SHAKE, R_CLUTCH, R_FIRST, R_RESET, R_VIEW, R_AXIS, R_ACT };
static int row(int n)                          /* the page's nth row: each way of steering has its own */
{
    static const int8_t at[4][11] = { { R_MODE, R_SENS, R_HAND, R_BENDS, R_DEAD, R_SHAKE, R_CLUTCH, R_RESET, R_VIEW, -1 }, { R_MODE, R_RANGE, R_CALM, R_DEAD, R_SHAKE, R_CLUTCH, R_RESET, R_VIEW, -1 },
        { R_MODE, R_CURVE, R_SPEED, R_LOCK, R_HELP, R_DEAD, R_SHAKE, R_CLUTCH, R_RESET, R_VIEW, -1 }, { R_FIRST, R_RESET, R_VIEW, -1 } };
    const int m = FIGHT ? 3 : mode;
    int i = 0;
    for (int k = 0; at[m][k] >= 0; k++) {
        const int r = at[m][k];
        if (game->nwk && (r == R_BENDS || r == R_HAND || (r == R_CLUTCH && cabinet() < 2))) continue;       /* (what they change is Racing Jam DX's) */
        if (i++ == n) return r;
    }
    if (axis_row() && i++ == n) return R_AXIS;
    return R_ACT + shown_at(n - i);
}
static int pg_n(void) { int n = 0; while (row(n) < R_ACT) n++; return n + shown_n(); }
static bool pg_val(int r) { return row(r) != R_RESET; }
static bool any_wheel(void) { for (int i = 0; i < MAXDEV; i++) if (dev[i].js && eng_ffb_capable(dev[i].js)) return true; return false; }
static bool any_shaker(void) { for (int i = 0; i < MAXDEV; i++) if (dev[i].gc && SDL_GameControllerHasRumble(dev[i].gc)) return true; return false; }
static void pg_text(int r, char *l, size_t ln, char *v, size_t vn)
{
    *v = 0; r = row(r);
    switch (r) {
    case R_MODE: snprintf(l, ln, "Steering"); snprintf(v, vn, "%s", mode == M_PAD ? "Gamepad (made for a stick)" : mode == M_WHEEL ? "Wheel (1:1, as the arcade's)" : "Custom"); return;
    case R_HAND: snprintf(l, ln, "Hand brake sensitivity"); snprintf(v, vn, "%d%%", hand_sens); return;
    case R_BENDS: snprintf(l, ln, "Slow bends"); snprintf(v, vn, "%s", quick_bends ? "Quick (as at speed)" : "Original (heavy car)"); return;
    case R_SENS: snprintf(l, ln, "Sensitivity"); snprintf(v, vn, "%d%%", pad_sens); return;
    case R_CALM: snprintf(l, ln, "Steering response"); snprintf(v, vn, "%s", wheel_calm == 0 ? "Direct" : wheel_calm == 1 ? "Calmer in the middle" : "Much calmer in the middle"); return;
    case R_SHAKE: snprintf(l, ln, "Gamepad vibration"); if (shake) snprintf(v, vn, "%d%%%s", shake, any_shaker() ? "" : " (no such gamepad connected)"); else snprintf(v, vn, "OFF"); return;
    case R_CLUTCH: snprintf(l, ln, "Clutch"); snprintf(v, vn, "%s", auto_clutch ? "by itself with Gear up / down" : "always the player's"); return;
    case R_RANGE: snprintf(l, ln, "Steering range"); snprintf(v, vn, "%d%% of the wheel's turn is full lock", steer_range); return;
    case R_CURVE: snprintf(l, ln, "Stick steering"); snprintf(v, vn, "%s", steer_curve <= 10 ? "Linear" : steer_curve <= 15 ? "Medium" : steer_curve <= 20 ? "Smooth" : "Very smooth"); return;
    case R_HELP: snprintf(l, ln, "Stick / keys: steering help"); snprintf(v, vn, "%s", stick_help == 0 ? "OFF" : stick_help == 1 ? "Light" : "Strong"); return;
    case R_SPEED: snprintf(l, ln, "Stick steering speed"); snprintf(v, vn, "%s", stick_speed == 0 ? "Slow" : stick_speed == 1 ? "Medium" : "Fast"); return;
    case R_LOCK: snprintf(l, ln, "Stick / keys: most steering"); snprintf(v, vn, "%d%% of full lock", stick_lock); return;
    case R_DEAD: snprintf(l, ln, "Stick deadzone"); snprintf(v, vn, "%d%%", stick_dead); return;
    case R_FIRST: snprintf(l, ln, "The first gamepad is"); snprintf(v, vn, "%s", first_pad ? "player 2's" : "player 1's"); return;
    case R_RESET: snprintf(l, ln, "Reset to defaults (keys, buttons, axes)"); return;
    case R_VIEW: snprintf(l, ln, EB_VIEW_LABEL); snprintf(v, vn, "%s", eb_view_name()); return;
    }
    if (r == R_AXIS) {
        const Raw *const w = raw[A_RIGHT].kind ? &raw[A_RIGHT] : &raw[A_LEFT];
        snprintf(l, ln, "Steering axis (wheel)");
        if (taking_axis && rebinding == A_RIGHT) snprintf(v, vn, "turn the wheel to the RIGHT... (Esc / B: cancel)");
        else if (!w->kind) snprintf(v, vn, "not set");
        else if (!raw_js(w)) snprintf(v, vn, "wheel axis %d (not connected)", w->idx);
        else {
            const int now = (int)lroundf((raw_value(A_RIGHT) - raw_value(A_LEFT)) * 100);
            snprintf(v, vn, "%s %d, now %d%% %s", w->kind == 1 ? "wheel axis" : "wheel button", w->idx, abs(now), now < 0 ? "left" : now > 0 ? "right" : "(middle)");
        }
        return;
    }
    const int a = r - R_ACT;
    snprintf(l, ln, "%s%s", act[a].label, steers(a) && eb_view() == EB_GAMEPAD ? " (gamepad)" : "");
    if (rebinding == a && !taking_axis) { snprintf(v, vn, "%s", eb_prompt(act[a].analog)); return; }
    eb_show(&bind[a], eb_view(), v, vn);
    if (eb_view() == EB_GAMEPAD && raw[a].kind && !(steers(a) && raw[a].kind == 1)) {
        char w[64];
        snprintf(w, sizeof w, raw[a].kind == 1 ? "%s axis %d%s" : raw[a].kind == 2 ? "%s button %d" : "%s hat %d", FIGHT ? "stick" : "wheel", raw[a].idx, raw[a].dir > 0 ? " +" : " -");
        const size_t n = strlen(v);
        snprintf(v + n, vn - n, "%s%s%s", n ? " / " : "", w, raw_js(&raw[a]) ? "" : " (not connected)");
    }
}
static int step(int v, int dir, int by, int lo, int hi) { v = dir ? v + dir * by : v >= hi ? lo : v + by; return v < lo ? lo : v > hi ? hi : v; }
static void pg_change(int r, int dir)
{
    r = row(r);
    switch (r) {
    case R_MODE: set_mode((mode + (dir < 0 ? 2 : 1)) % 3); return;
    case R_BENDS: quick_bends = !quick_bends; eng_cfg_set_int("quick_bends", quick_bends); return;
    case R_HAND: hand_sens = dir ? step(hand_sens, dir, 10, 40, 200) : HAND; eng_cfg_set_int("hand_sensitivity", hand_sens); return;
    case R_SENS: pad_sens = dir ? step(pad_sens, dir, 10, 60, 200) : SENS; eng_cfg_set_int("pad_sensitivity", pad_sens); return;
    case R_CALM: wheel_calm = (wheel_calm + (dir < 0 ? 2 : 1)) % 3; eng_cfg_set_int("wheel_response", wheel_calm); return;
    case R_SHAKE: shake = step(shake, dir, 10, 0, 200); eng_cfg_set_int("pad_vibration", shake); return;
    case R_CLUTCH: auto_clutch = !auto_clutch; eng_cfg_set_int("auto_clutch", auto_clutch); return;
    case R_RANGE: steer_range = step(steer_range, dir, 5, 10, 100); eng_cfg_set_int("steer_range", steer_range); return;
    case R_CURVE: steer_curve = step(steer_curve, dir, 5, 10, 25); eng_cfg_set_int("stick_curve", steer_curve); return;
    case R_HELP: stick_help = dir < 0 ? (stick_help + 2) % 3 : (stick_help + 1) % 3; eng_cfg_set_int("stick_help", stick_help); return;
    case R_SPEED: stick_speed = dir < 0 ? (stick_speed + 2) % 3 : (stick_speed + 1) % 3; eng_cfg_set_int("stick_speed", stick_speed); return;
    case R_LOCK: stick_lock = step(stick_lock, dir, 5, 30, 100); eng_cfg_set_int("stick_lock", stick_lock); return;
    case R_DEAD: stick_dead = step(stick_dead, dir, 2, 4, 40); eng_cfg_set_int("stick_deadzone", stick_dead); return;
    case R_RESET: if (dir) return; for (int a = 0; a < nact; a++) { for (int d = 0; d < EB_NDEV; d++) if (eb_changed(&bind[a], d)) eb_put(bind, nact, a, d, "", save); if (raw[a].kind) { raw[a].kind = 0; raw_save(a); } } return;
    case R_FIRST: first_pad = !first_pad; eng_cfg_set_int("first_pad", first_pad); return;
    case R_VIEW: eb_view_step(dir); return;
    }
    if (r == R_AXIS) {
        if (!dir) { capture_begin(A_RIGHT); taking_axis = true; eng_ui_capture_input(capture, NULL); return; }
        for (int k = A_LEFT; k <= A_RIGHT; k++) if (raw[k].kind) { raw[k].kind = 0; raw_save(k); }
        return;
    }
    const int a = r - R_ACT;
    if (dir) {                                 /* Left clears, Right puts the defaults back */
        if (eb_view() == EB_GAMEPAD && raw[a].kind && !(steers(a) && raw[a].kind == 1)) { raw[a].kind = 0; raw_save(a); }
        eb_put(bind, nact, a, eb_view(), dir < 0 ? "none" : "", save);
        return;
    }
    capture_begin(a);
    eng_ui_capture_input(capture, NULL);
}
static void pg_notes(void (*line)(const char *fmt, ...))
{
    eb_notes(line);
    if (FIGHT) {
        line("Guard, punch and kick are the machine's SHOT1, SHOT2 and SHOT3. In its service mode guard chooses.");
        line("Two gamepads: one for each player. A second player can join in at any time with a coin and 2P start.");
        line("An arcade stick that is no gamepad: choose the row (gamepad), press Enter and push the lever or the button.");
        return;
    }
    if (mode == M_PAD && game->nwk) line("Gamepad: at speed the stick's end is a smaller turn of the wheel; all of it at walking pace and with the hand brake.");
    else if (mode == M_PAD) {
        line("Gamepad: the stick says how fast the car turns; the wheel is turned for you, against a slide too.");
        line("Hand brake sensitivity: the same while the hand brake is pulled: lower for a calmer slide, higher to turn round.");
        line("Slow bends: under 75 km/h the game's cars are heavy, slow to turn and to stop turning. Quick: they answer as they do at speed.");
    }
    else if (mode == M_WHEEL) line("Wheel: where the wheel, or the stick, is, there the arcade's wheel is. Arcade wheels usually turn about 270 degrees: with a 900 degree one try a range of 30%%.");
    else line("Steering help: at speed the stick's last part steers no further, all of it with the hand brake or against a slide.");
    line("A wheel, pedals or a shifter: choose the row, press Enter and move it. Steering axis: turn the wheel to the right. A pedal's rest is learned.");
    line("Steer left / right (gamepad) are for a stick or buttons. With a wheel connected and set, the wheel steers.");
    line("Gear up / down work the gate for you; the gears one by one are for an H-pattern shifter (none held = neutral).");
}
/* ---- the menu's Force feedback page ------------------------------------------------------------------------------------------------------- */
enum { F_MODE, F_STRENGTH, F_REV, F_TUNE };                   /* then a row for each of these, and the reset */
/* the upper limits: with them and enough damping a wheel let go comes to rest, with any of the other values */
static const struct { const char *label, *key; int *v; const int *def; int lo, hi, by; const char *unit; } tune[] = {
    { "Self-aligning torque", "ffb_align", &ffb_tune.align, &ffb_tune_default.align, 0, 140, 10, "%" },
    { "Heaviest at", "ffb_peak", &ffb_tune.peak, &ffb_tune_default.peak, 14, 30, 1, " degrees of tyre slip" },
    { "Weight kept in a slide", "ffb_slide", &ffb_tune.slide, &ffb_tune_default.slide, 0, 100, 5, "%" },
    { "Cornering weight", "ffb_weight", &ffb_tune.weight, &ffb_tune_default.weight, 0, 200, 20, "%" },
    { "Centring at low speed", "ffb_centre", &ffb_tune.centre, &ffb_tune_default.centre, 0, 200, 10, "%" },
    { "Damping", "ffb_damping", &ffb_tune.damp, &ffb_tune_default.damp, 0, 160, 10, "%" },
    { "Hits (walls and cars)", "ffb_hits", &ffb_tune.hit, &ffb_tune_default.hit, 0, 180, 10, "%" },
    { "Scraping along a wall", "ffb_scrape", &ffb_tune.scrape, &ffb_tune_default.scrape, 0, 300, 20, "%" } };
enum { NTUNE = sizeof tune / sizeof *tune, F_RESET = F_TUNE + NTUNE };
static int ff(int n) { return game->nwk ? n + 1 : n; }         /* (the other games' physics are not known: their motor only) */
static int ff_n(void) { return game->nwk ? F_TUNE - 1 : ffb_enhanced ? F_RESET + 1 : F_TUNE; }
static bool ff_val(int r) { return ff(r) != F_RESET; }
static void ff_text(int r, char *l, size_t ln, char *v, size_t vn)
{
    *v = 0; r = ff(r);
    if (r == F_MODE) { snprintf(l, ln, "Mode"); snprintf(v, vn, "%s", ffb_enhanced ? "ENHANCED (the tyres' own forces)" : "ARCADE (the cabinet's motor)"); }
    else if (r == F_STRENGTH) { snprintf(l, ln, "Strength"); if (ffb) snprintf(v, vn, "%d%%%s", ffb, any_wheel() ? "" : " (no such wheel connected)"); else snprintf(v, vn, "OFF"); }
    else if (r == F_REV) { snprintf(l, ln, "Direction"); snprintf(v, vn, "%s", ffb_rev ? "reversed" : "normal"); }
    else if (r == F_RESET) snprintf(l, ln, "Reset the ENHANCED values");
    else { const int i = r - F_TUNE; snprintf(l, ln, "%s", tune[i].label); if (*tune[i].v) snprintf(v, vn, "%d%s", *tune[i].v, tune[i].unit); else snprintf(v, vn, "OFF"); }
}
static void ff_set(int i, int to) { *tune[i].v = to; eng_cfg_set_int(tune[i].key, to); }
static void ff_change(int r, int dir)
{
    r = ff(r);
    if (r == F_MODE) { ffb_enhanced = !ffb_enhanced; eng_cfg_set_int("ffb_enhanced", ffb_enhanced); ffb_model_reset(); }
    else if (r == F_STRENGTH) { ffb = step(ffb, dir, 10, 0, 100); eng_cfg_set_int("ffb_strength", ffb); }
    else if (r == F_REV) { ffb_rev = !ffb_rev; eng_cfg_set_int("ffb_invert", ffb_rev); }
    else if (r == F_RESET) { if (!dir) for (int i = 0; i < NTUNE; i++) ff_set(i, *tune[i].def); }
    else { const int i = r - F_TUNE; ff_set(i, dir ? step(*tune[i].v, dir, tune[i].by, tune[i].lo, tune[i].hi) : *tune[i].def); }          /* Enter: as it was made */
}
static void ff_notes(int r, void (*line)(const char *fmt, ...))
{
    static const char *const about[NTUNE][2] = {
        { "The main force: the front tyres pull the wheel towards where the car is going. In a slide that is into the opposite lock.", "More: heavier steering and a stronger pull in slides." },
        { "How far the front tyres must slip before the wheel is at its heaviest. An angle, not a strength, so it has no zero.", "Fewer degrees: a firm, quick middle. More: a soft middle that builds up slowly." },
        { "How much of the pull stays when the front tyres are far past their grip.", "100%: as heavy as at the limit. Less: the wheel goes light and tells you the grip is gone." },
        { "Extra weight in fast bends, the more the harder the car turns. It only ever pushes towards the middle.", "More: fast bends are heavier to hold." },
        { "Brings the wheel back to the middle when the car is slow or stands. It fades out by about 50 km/h.", "OFF: the wheel is loose at the start line." },
        { "Resists quick turning of the wheel, like thick oil. It calms twitches and stops the wheel from overshooting.", "Less: livelier and quicker." },
        { "The knock when you hit a wall or another car: a push and a swing back.", "More: harder knocks." },
        { "The steady push while the car scrapes along a wall or a car, after the first knock.", "More: a stronger push." } };
    r = ff(r);
    if (r == F_MODE) { line("ENHANCED: forces from the tyres, worked out from the game's own physics, with the values below."); line("ARCADE: the cabinet's steering motor, with its 15 strengths, as the game drives it."); }
    else if (r == F_STRENGTH) { line("How strong everything is together, in both modes."); line("If strong bends and hits all feel the same, the wheel is at its limit: lower this."); }
    else if (r == F_REV) line("Reverse it only if the wheel pulls away from the middle instead of back to it.");
    else if (r == F_RESET) line("Puts all the ENHANCED values back. Mode, strength and direction stay.");
    else {
        const int i = r - F_TUNE;
        line("%s", about[i][0]); line("%s", about[i][1]);
        if (tune[i].v == &ffb_tune.damp && ffb_tune.damp < 70) line("Under 70%% the wheel can swing from side to side by itself when you let go of it: keep hold of it.");
        line("Left / Right change it, Enter puts back its default: %d%s.", *tune[i].def, tune[i].unit);
    }
}
static const eng_ui_page ffb_page = { "Force feedback", 560, 200, 24, ff_n, ff_val, NULL, ff_text, ff_change, NULL, 0, ff_notes };
const eng_ui_page *input_ffb_page(void) { return FIGHT ? NULL : &ffb_page; }

static const eng_ui_page page = { "Controls", 560, 200, 24, pg_n, pg_val, NULL, pg_text, pg_change, pg_notes, 0 };
const eng_ui_page *input_page(void) { return &page; }

/* ---- every frame -------------------------------------------------------------------------------------------------------------------------- */
static bool pad_of(int i, int a)               /* does this gamepad work this action? */
{
    if (!dev[i].gc) return false;
    if (!act[a].player) return true;
    int k = 0;
    for (int j = 0; j < i; j++) k += dev[j].gc != NULL;
    return k < 2 && (k ^ first_pad) == act[a].player - 1;
}
static float pad_axis(int a) { int b = 0; for (int i = 0; i < MAXDEV; i++) if (pad_of(i, a)) { const int v = eb_pad_axis(&bind[a].pad, dev[i].gc); if (v > b) b = v; } return b > 32767 ? 1 : b / 32767.0f; }
static bool pad_button(int a) { for (int i = 0; i < MAXDEV; i++) if (pad_of(i, a) && eb_pad_button(&bind[a].pad, dev[i].gc)) return true; return false; }
static bool key(int a, uint32_t mouse) { const uint8_t *k = SDL_GetKeyboardState(NULL); for (int i = 0; i < EB_NKEY; i++) if (bind[a].key[i] && k[bind[a].key[i]]) return true; return (bind[a].mouse & mouse) != 0; }

void input_init(void)
{
    memset(bind, 0, sizeof bind);
    if (!game->lan) { act = fight; nact = NFIGHT; }
    for (int a = 0; a < nact; a++) { bind[a].name = act[a].key; bind[a].dkey[0] = act[a].k1; bind[a].dkey[1] = act[a].k2; bind[a].slot = act[a].player; eb_pad_parse(&bind[a].dpad, act[a].pad); raw_load(a); }
    eb_load(bind, nact, eng_cfg_get);
    first_pad = eng_cfg_int("first_pad", 0) != 0;
    ffb = eng_cfg_int("ffb_strength", 60); ffb_rev = eng_cfg_int("ffb_invert", 0); ffb_enhanced = eng_cfg_int("ffb_enhanced", 0) != 0;
    for (int i = 0; i < NTUNE; i++) { const int v = eng_cfg_int(tune[i].key, *tune[i].def); *tune[i].v = v < tune[i].lo || v > tune[i].hi ? *tune[i].def : v; }
    wheel_calm = eng_cfg_int("wheel_response", 0); if (wheel_calm < 0 || wheel_calm > 2) wheel_calm = 0; shake = eng_cfg_int("pad_vibration", 100); if (shake < 0 || shake > 200) shake = 100; auto_clutch = eng_cfg_int("auto_clutch", 1);
    steer_range = eng_cfg_int("steer_range", 100); steer_curve = eng_cfg_int("stick_curve", 15);
    stick_speed = eng_cfg_int("stick_speed", 1); if (stick_speed < 0 || stick_speed > 2) stick_speed = 1;
    stick_help = eng_cfg_int("stick_help", 0); if (stick_help < 0 || stick_help > 2) stick_help = 0;
    stick_lock = eng_cfg_int("stick_lock", 100); if (stick_lock < 30 || stick_lock > 100) stick_lock = 100;
    stick_dead = eng_cfg_int("stick_deadzone", 12); if (stick_dead < 4 || stick_dead > 40) stick_dead = 12;
    mode = eng_cfg_int("steer_mode", raw[A_LEFT].kind || raw[A_RIGHT].kind ? M_WHEEL : M_PAD); if (mode < M_PAD || mode > M_CUSTOM) mode = M_PAD;
    pad_sens = eng_cfg_int("pad_sensitivity", SENS); if (pad_sens < 60 || pad_sens > 200) pad_sens = SENS;
    hand_sens = eng_cfg_int("hand_sensitivity", HAND); if (hand_sens < 40 || hand_sens > 200) hand_sens = HAND;
    quick_bends = eng_cfg_int("quick_bends", 1) != 0;
    if (steer_range < 10 || steer_range > 100) steer_range = 100;
    wheel_view();
    scan();
    input_neutral();
}

void input_event(const SDL_Event *e)
{
    eb_event(e); eb_pad_event(e);
    if (e->type == SDL_JOYDEVICEADDED || e->type == SDL_JOYDEVICEREMOVED || e->type == SDL_CONTROLLERDEVICEADDED) scan();
}

static float wheel, pedal[4];                  /* -1..1; gas, brake, hand brake, clutch 0..1 */
static int gear, shifting; static bool gate_used;

void input_neutral(void)
{
    memset(&inputs, 0, sizeof inputs);
    inputs.wheel = 0x200; wheel = 0; memset(pedal, 0, sizeof pedal);
    eng_ffb_force_f(0, ffb, false); ffb_model_reset();
    for (int i = 0; i < MAXDEV; i++) if (dev[i].gc) rumble_send(dev[i].gc, 0, 0);
}

/* Steering help: what of full lock a stick or a key may give. The game wants an arcade wheel, which is hardly turned at speed: at 150 km/h full lock turns
 * the nose 46 degrees in a third of a second and the car round. So there is a most, which falls as the speed rises (light: 43% at 150 km/h, strong: 28%). Below
 * it the stick does what it always does: only its last part is cut off, nothing is made less sensitive. All of it with the hand brake pulled; and the more the
 * car slides, the more is given against the slide */
static float help(float to)
{
    static const float at[3] = { 0, 65, 42 };
    CarState c;
    if (!stick_help || !board_car(&c) || pedal[2] > 0.3f || c.kmh <= at[stick_help]) return to;
    float most = at[stick_help] / c.kmh;
    if (to * c.slide < 0) most += fabsf(c.slide) / 20;
    return fabsf(to) <= most ? to : copysignf(most, to);
}

static float ramp(float v, float to, float by) { return v < to ? (v + by > to ? to : v + by) : (v - by < to ? to : v - by); }

static void fight_update(void)
{
    const uint32_t mouse = eb_mouse_state();
    Inputs n = { .wheel = 0x200 };
    for (int p = 0; p < 2; p++) {
        bool on[F_EACH];
        for (int i = 0; i < F_EACH; i++) { const int a = p * F_EACH + i; on[i] = key(a, mouse) || pad_button(a) || pad_axis(a) > 0.38f || raw_value(a) > 0.38f; }
        Pad *d = &n.pad[p];
        d->up = on[F_UP] && !on[F_DOWN]; d->down = on[F_DOWN] && !on[F_UP]; d->left = on[F_LEFT] && !on[F_RIGHT]; d->right = on[F_RIGHT] && !on[F_LEFT];
        d->button[0] = on[F_GUARD] || on[F_GP] || on[F_GK]; d->button[1] = on[F_PUNCH] || on[F_GP] || on[F_PK]; d->button[2] = on[F_KICK] || on[F_PK] || on[F_GK];
        d->start = on[F_START];
        *(p ? &n.coin2 : &n.coin) = on[F_COIN];
    }
    n.pad[0].service = key(F_SERVICE, mouse) || pad_button(F_SERVICE) || raw_value(F_SERVICE) > 0.5f;
    n.test = key(F_TEST, mouse) || pad_button(F_TEST) || raw_value(F_TEST) > 0.5f;
    inputs = n;
}

void input_update(void)
{
    if (FIGHT) { fight_update(); return; }
    const uint32_t mouse = eb_mouse_state();
    bool on[NDRIVE], fall[NDRIVE]; float an[NDRIVE];
    static bool before[NDRIVE];
    for (int a = 0; a < nact; a++) {
        const bool dig = key(a, mouse) || pad_button(a);
        an[a] = pad_axis(a);
        const float r = raw_value(a);
        on[a] = dig || an[a] > 0.37f || r > 0.5f;
        fall[a] = on[a] && !before[a]; before[a] = on[a];
    }
    /* steering: a wheel's axis goes straight through; a stick or a key as the player chose */
    const bool real = raw_js(&raw[A_LEFT]) || raw_js(&raw[A_RIGHT]);
    const float turned = raw_value(A_RIGHT) - raw_value(A_LEFT);               /* the wheel itself, which is what the force works on */
    if (real) {                                /* calmer: less for the first part of the turn, full lock stays full lock */
        const float k = 0.25f * wheel_calm; float x = turned * 100 / steer_range;
        x = x < -1 ? -1 : x > 1 ? 1 : x; wheel = x * (1 - k + k * x * x);
    }
    else {
        const float s = an[A_RIGHT] - an[A_LEFT], dz = stick_dead / 100.0f, most = stick_lock / 100.0f;
        static const float fast[3] = { 0.045f, 0.075f, 0.16f };              /* of full lock in a 60th: the arcade's wheel takes a third of a second to get there */
        float m = fabsf(s) <= dz ? 0 : (fabsf(s) - dz) / (1 - dz); if (m > 1) m = 1;
        const bool kl = key(A_LEFT, mouse) || pad_button(A_LEFT), kr = key(A_RIGHT, mouse) || pad_button(A_RIGHT);
        if (mode == M_PAD) {
            static Steer pad;
            CarState c;
            const bool hand = pedal[2] > 0.3f;
            board_car(&c);
            if (quick_bends && c.race && !c.quick && c.forward && c.kmh > 25 && fabsf(c.slide) < 12) { rec_quick = true; c.quick = true; }
            pad.wheel = wheel;
            if (game->nwk) wheel = steer_speed(&pad, kl != kr ? (kr ? 1 : -1) : copysignf(m, s), kl != kr, hand, c.race ? c.kmh : 0, pad_sens * (game->handbrake ? 0.8f : 1.2f) / 100);
            else wheel = steer_pad(&pad, kl != kr ? (kr ? 1 : -1) : copysignf(m, s), kl != kr, hand, &c, (hand ? hand_sens : pad_sens) / 100.0f);
        }
        else if (mode == M_WHEEL && kl == kr) wheel = copysignf(m, s);
        else if (mode == M_WHEEL) wheel = ramp(wheel, kr ? 1 : -1, 0.045f);
        else if (kl != kr) wheel = ramp(wheel, help(kr ? most : -most), 0.045f);
        else if (m > 0) wheel = ramp(wheel, help(copysignf(most * powf(m, steer_curve / 10.0f), s)), fast[stick_speed]);
        else wheel = ramp(wheel, 0, 0.09f);
    }
    wheel = wheel < -1 ? -1 : wheel > 1 ? 1 : wheel;
    /* the service mode's menus: "gear shift up / down" chooses. There the two buttons, the arrow keys and the cross are a lever that springs back */
    const bool service = board_service();
    bool up = on[A_UP], down = on[A_DOWN], arrow = false;
    if (service) {
        const uint8_t *k = SDL_GetKeyboardState(NULL);
        arrow = k[SDL_SCANCODE_UP] || k[SDL_SCANCODE_DOWN];
        up |= k[SDL_SCANCODE_UP]; down |= k[SDL_SCANCODE_DOWN];
        for (int i = 0; i < MAXDEV; i++) if (dev[i].gc) { up |= SDL_GameControllerGetButton(dev[i].gc, SDL_CONTROLLER_BUTTON_DPAD_UP); down |= SDL_GameControllerGetButton(dev[i].gc, SDL_CONTROLLER_BUTTON_DPAD_DOWN); }
        gear = shifting = 0;
    }
    static const int pa[4] = { A_GAS, A_BRAKE, A_HAND, A_CLUTCH };
    for (int i = 0; i < 4; i++) {
        const int a = pa[i];
        const float r = raw_value(a), x = an[a] > r ? an[a] : r;
        const bool dig = (key(a, mouse) && !arrow) || pad_button(a);
        pedal[i] = dig ? ramp(pedal[i], 1, 0.12f) : x > 0.02f ? x : ramp(pedal[i], 0, 0.2f);
        if (pedal[i] > 1) pedal[i] = 1;
    }
    /* the gate (1 3 5 over 2 4 R): a real one says which gear is in; the two buttons walk through R, N, 1 .. 5 with the clutch down on the way */
    int h = 0;
    for (int g = 0; g < 5; g++) if (on[A_G1 + g]) h = g + 1;
    if (on[A_REV]) h = -1;
    if (h) { gate_used = true; gear = h; } else if (gate_used) gear = 0;
    if (service) ;
    else if (fall[A_UP] && gear < 5) { gate_used = false; gear++; shifting = 14; }
    else if (fall[A_DOWN] && gear > -1) { gate_used = false; gear--; shifting = 14; }
    if (shifting) shifting--;
    const int in = shifting > 9 ? 0 : gear < 0 ? 6 : gear;       /* neutral for a moment between two gears */
    Inputs n = { .start = on[A_START], .view = on[A_VIEW], .coin = on[A_COIN], .service = on[A_SERVICE], .test = on[A_TEST] };
    n.gear_left = in == 1 || in == 2; n.gear_right = in == 5 || in == 6; n.gear_up = in & 1; n.gear_down = in && !(in & 1);
    if (service && !h) { n.gear_up = up; n.gear_down = down && !up; }
    if (cabinet() < 2 && !service) { n.gear_left = n.gear_right = false; n.gear_up = on[A_UP]; n.gear_down = on[A_DOWN] && !on[A_UP]; }
    n.wheel = (uint16_t)(0x200 + wheel * (real || mode == M_WHEEL || game->nwk ? STOP : LOCK)); n.gas = (uint16_t)(pedal[0] * 0x3ff); n.brake = (uint16_t)(pedal[1] * 0x3ff); n.handbrake = (uint16_t)(pedal[2] * 0x3ff);
    n.clutch = (uint16_t)((shifting && auto_clutch ? 1 : pedal[3]) * 0x3ff);
    inputs = n;

    SDL_Joystick *cand[MAXDEV + 1]; int nc = 0;
    SDL_Joystick *w = raw_js(&raw[A_LEFT]) ? raw_js(&raw[A_LEFT]) : raw_js(&raw[A_RIGHT]);
    if (w) cand[nc++] = w;
    for (int i = 0; i < MAXDEV; i++) if (dev[i].js && dev[i].js != w && w && !strcmp(dev[i].guid, raw[A_LEFT].guid)) cand[nc++] = dev[i].js;
    if (ffb && eng_ffb_device_from(cand, nc)) {
        const uint8_t m = board_motor();
        const double f = (m & 15) / 15.0;
        CarState k; double out = m & 0x10 ? -f : f;              /* outside of a race the motor is the machine's */
        if (board_starting()) { out = 0; ffb_model_reset(); }    /* up to 13 of the motor's 15 strengths, from lock to lock: dangerous on a strong wheel */
        else if (ffb_enhanced && board_car(&k)) { const FfbCar t = { k.kmh, k.turn, k.forward ? k.slide : 0, k.load }; out = -ffb_model(&t, turned, wheel, m, NULL); }
        else ffb_model_reset();
        eng_ffb_force_f(out, ffb, (raw[A_LEFT].dir > 0) != ffb_rev);
    }
    CarState c; uint16_t low = 0, high = 0;    /* (not the start-up test, and not next to a wheel that has the force itself) */
    if (!real && board_car(&c)) rumble_levels(board_motor(), shake, &low, &high);
    for (int i = 0; i < MAXDEV; i++) if (dev[i].gc) rumble_send(dev[i].gc, low, high);
}

void input_close(void) { eng_ffb_close(); }
