/* eng_bind.c -- see eng_bind.h */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "eng_bind.h"

/* ---- gamepad inputs ------------------------------------------------------------------------------------------------------------- */
bool eb_src_parse(const char *t, eb_src *s)
{
    memset(s, 0, sizeof *s);
    if (*t == '+' || *t == '-') {
        const SDL_GameControllerAxis a = SDL_GameControllerGetAxisFromString(t + 1);
        if (a == SDL_CONTROLLER_AXIS_INVALID) return false;
        s->axis = 1; s->idx = (uint8_t)a; s->sign = *t == '+' ? 1 : -1;
        return true;
    }
    const SDL_GameControllerButton b = SDL_GameControllerGetButtonFromString(t);
    if (b == SDL_CONTROLLER_BUTTON_INVALID) return false;
    s->idx = (uint8_t)b;
    return true;
}
bool eb_src_same(const eb_src *a, const eb_src *b) { return a->axis == b->axis && a->idx == b->idx && (!a->axis || a->sign == b->sign); }
static void src_name(const eb_src *s, char *o, size_t n)              /* the settings file's */
{
    if (s->axis) snprintf(o, n, "%c%s", s->sign > 0 ? '+' : '-', SDL_GameControllerGetStringForAxis((SDL_GameControllerAxis)s->idx));
    else snprintf(o, n, "%s", SDL_GameControllerGetStringForButton((SDL_GameControllerButton)s->idx));
}
/* ---- which gamepad it is ---------------------------------------------------------------------------------------------------------- */
int eb_brand_of(SDL_GameController *c)
{
    if (!c) return EB_XBOX360;
    const int vid = SDL_GameControllerGetVendor(c), pid = SDL_GameControllerGetProduct(c);
    if (vid == 0x057E) switch (pid) {                                 /* Nintendo's own (SDL 2 does not know the Switch 2's) */
        case 0x2006: return EB_JOYCON_L;
        case 0x2007: return EB_JOYCON_R;
        case 0x2067: return EB_JOYCON_L;
        case 0x2066: return EB_JOYCON_R;
        case 0x2068: case 0x2069: case 0x2073: return EB_SWITCH2;     /* the pair, the Pro Controller 2, the GameCube pad of the Switch 2 */
        default: return EB_SWITCH;
    }
    switch ((int)SDL_GameControllerGetType(c)) {                      /* numbers: the last ones are newer than the oldest SDL we build with */
    case 1: return EB_XBOX360;
    case 2: return EB_XBOX;
    case 3: return EB_PS3;
    case 4: return EB_PS4;
    case 5: case 13: return EB_SWITCH;                                /* Pro Controller, a pair of Joy-Cons */
    case 7: return EB_PS5;
    case 11: return EB_JOYCON_L;
    case 12: return EB_JOYCON_R;
    default: break;
    }
    if (vid == 0x045E) return EB_XBOX;
    if (vid == 0x054C) return pid == 0x0CE6 || pid == 0x0DF2 ? EB_PS5 : pid == 0x0268 ? EB_PS3 : EB_PS4;
    const char *nm = SDL_GameControllerName(c);                       /* an adapter or a pad from gamecontrollerdb.txt: by its name */
    if (nm) {
        if (strstr(nm, "DualSense") || strstr(nm, "PS5")) return EB_PS5;
        if (strstr(nm, "DualShock 4") || strstr(nm, "DUALSHOCK 4") || strstr(nm, "PS4")) return EB_PS4;
        if (strstr(nm, "PS3") || strstr(nm, "PLAYSTATION(R)3")) return EB_PS3;
        if (strstr(nm, "Switch 2")) return EB_SWITCH2;
        if (strstr(nm, "Switch")) return EB_SWITCH;
        if (strstr(nm, "Xbox One") || strstr(nm, "Xbox Series")) return EB_XBOX;
    }
    return EB_XBOX360;
}
static SDL_JoystickID used = -1;                                      /* the pad used last */
static bool pad_last;                                                 /* it was used after the keyboard */
void eb_pad_event(const SDL_Event *e)
{
    if (e->type == SDL_CONTROLLERBUTTONDOWN) { used = e->cbutton.which; pad_last = true; }
    else if (e->type == SDL_CONTROLLERAXISMOTION && abs(e->caxis.value) > 20000) { used = e->caxis.which; pad_last = true; }
    else if (e->type == SDL_KEYDOWN) pad_last = false;
    else if (e->type == SDL_CONTROLLERDEVICEREMOVED && e->cdevice.which == used) used = -1;
}
int eb_brand(int slot)
{
    SDL_GameController *c = slot ? NULL : SDL_GameControllerFromInstanceID(used), *last = NULL;
    for (int j = 0, k = 0; !c && j < SDL_NumJoysticks(); j++) {
        SDL_GameController *g = SDL_IsGameController(j) ? SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(j)) : NULL;
        if (!g) continue;
        last = g; if (++k >= slot) c = g;
    }
    return eb_brand_of(c ? c : last);
}
static bool any_pad(void)
{
    for (int j = 0; j < SDL_NumJoysticks(); j++) if (SDL_IsGameController(j) && SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(j))) return true;
    return false;
}
const char *eb_brand_name(int b)
{
    static const char *const nm[EB_NBRAND] = { "Xbox 360 / XInput", "Xbox One / Series", "DualShock 3", "DualShock 4", "DualSense",
                                               "Switch", "Switch 2", "Joy-Con (left)", "Joy-Con (right)" };
    return b >= 0 && b < EB_NBRAND ? nm[b] : "?";
}
/* 0 = Xbox, 1 = PlayStation, 2 = Nintendo, 3 = one Joy-Con held sideways: its four buttons go by their place */
static int family(int b) { return b <= EB_XBOX ? 0 : b <= EB_PS5 ? 1 : b <= EB_SWITCH2 ? 2 : 3; }
static const char *const pad_names[] = { "A", "B", "X", "Y", "Back", "Guide", "Start", "L3", "R3", "LB", "RB", "D-pad up", "D-pad down", "D-pad left", "D-pad right",
                                         "Share", "P1", "P2", "P3", "P4", "Touchpad" };
#define NBTN ((int)(sizeof pad_names / sizeof *pad_names))
const char *eb_input_name(int brand, int in)
{
    static const char *const face[4][4] = { { "A", "B", "X", "Y" }, { "Cross", "Circle", "Square", "Triangle" }, { "A", "B", "X", "Y" },
                                            { "Face right", "Face down", "Face up", "Face left" } };
    static const char *const sh[4][4] = { { "LB", "RB", "LT", "RT" }, { "L1", "R1", "L2", "R2" }, { "L", "R", "ZL", "ZR" }, { "SL", "SR", "ZL", "ZR" } };
    static const char *const back[EB_NBRAND]  = { "Back", "View", "Select", "Share", "Create", "-", "-", "-", "-" };
    static const char *const start[EB_NBRAND] = { "Start", "Menu", "Start", "Options", "Options", "+", "+", "-", "+" };
    static const char *const ax[8] = { "LS left", "LS right", "LS up", "LS down", "RS left", "RS right", "RS up", "RS down" };
    if (brand < 0 || brand >= EB_NBRAND) brand = EB_XBOX360;
    const int f = family(brand);
    if (in >= EB_IN_AXIS) { const int k = in - EB_IN_AXIS; return k < 8 ? ax[k] : k < 10 ? sh[f][2] : k < 12 ? sh[f][3] : "?"; }
    if (in < 4) return face[f][f >= 2 && !SDL_GetHintBoolean(SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS, SDL_TRUE) ? in ^ 1 : in];   /* (hint off: SDL's "a" is the lower button, printed B) */
    if (in == SDL_CONTROLLER_BUTTON_BACK) return back[brand];
    if (in == SDL_CONTROLLER_BUTTON_START) return start[brand];
    if (in == SDL_CONTROLLER_BUTTON_LEFTSHOULDER) return sh[f][0];
    if (in == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) return sh[f][1];
    if (in == 15) return brand == EB_PS5 ? "Mute" : f >= 2 ? "Capture" : "Share";      /* SDL_CONTROLLER_BUTTON_MISC1 */
    return in >= 0 && in < NBTN ? pad_names[in] : "?";
}
static int src_input(const eb_src *s) { return s->axis ? EB_IN_AXIS + s->idx * 2 + (s->sign > 0) : s->idx; }
static void icon(char *o, int brand, int in) { o[0] = (char)0xEE; o[1] = (char)(0x80 | brand); o[2] = (char)(0x80 | in); o[3] = 0; }
void eb_src_show(const eb_src *s, int slot, char *o, size_t n) { if (n >= 4) icon(o, eb_brand(slot), src_input(s)); else if (n) *o = 0; }
const char *eb_glyphs(const char *names)
{
    static char buf[8][32]; static int turn;
    char *o = buf[turn = (turn + 1) & 7]; size_t l = 0; const int b = eb_brand(0);
    while (*names && l + 8 < sizeof buf[0]) {
        size_t w = strcspn(names, " /");
        for (int i = 0; i < NBTN; i++) if (strlen(pad_names[i]) == w && !strncmp(names, pad_names[i], w)) { if (l) o[l++] = ' '; icon(o + l, b, i); l += 3; break; }
        names += w; names += strspn(names, " /");
    }
    o[l] = 0;
    return o;
}
char *eb_plain(char *t, size_t n)
{
    char o[512]; size_t l = 0; o[0] = 0;
    for (const char *p = t; *p && l + 1 < sizeof o; ) {
        if ((unsigned char)p[0] == 0xEE && p[1] && p[2]) { snprintf(o + l, sizeof o - l, "%s", eb_input_name(p[1] & 63, p[2] & 63)); l = strlen(o); p += 3; }
        else { o[l++] = *p++; o[l] = 0; }
    }
    snprintf(t, n, "%s", o);
    return t;
}
int eb_src_value(const eb_src *s, SDL_GameController *c)
{
    if (!c) return 0;
    if (!s->axis) return SDL_GameControllerGetButton(c, (SDL_GameControllerButton)s->idx) ? 32767 : 0;
    const int v = SDL_GameControllerGetAxis(c, (SDL_GameControllerAxis)s->idx) * s->sign;
    return v > 0 ? v : 0;
}
static void pad_add(eb_pad *p, const eb_src *s)
{
    for (int i = 0; i < p->n; i++) if (eb_src_same(&p->s[i], s)) return;
    if (p->n < EB_NPAD) p->s[p->n++] = *s;
}
/* the next word of a comma list into w; the rest of the list, or NULL at its end */
static const char *word(const char *l, char *w, size_t wn)
{
    while (*l == ',' || *l == ' ' || *l == '\t') l++;
    if (!*l || *l == '\n' || *l == '\r') return NULL;
    size_t k = 0;
    while (*l && *l != ',' && *l != '\n' && *l != '\r') { if (k + 1 < wn) w[k++] = *l; l++; }
    while (k && (w[k - 1] == ' ' || w[k - 1] == '\t')) k--;
    w[k] = 0;
    return l;
}
void eb_pad_parse(eb_pad *p, const char *list)
{
    char w[48]; eb_src s;
    while (list && (list = word(list, w, sizeof w))) {
        if (!strcmp(w, "none")) continue;
        if (eb_src_parse(w, &s)) pad_add(p, &s);
        else fprintf(stderr, "[INPUT] unknown gamepad input '%s'\n", w);
    }
}
void eb_pad_add_buttons(eb_pad *p, uint32_t mask)
{
    for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX; b++) if (mask >> b & 1u) { const eb_src s = { 0, (uint8_t)b, 0 }; pad_add(p, &s); }
}
bool eb_pad_button(const eb_pad *p, SDL_GameController *c)
{
    for (int i = 0; i < p->n; i++) if (!p->s[i].axis && eb_src_value(&p->s[i], c)) return true;
    return false;
}
int eb_pad_axis(const eb_pad *p, SDL_GameController *c)
{
    int best = 0;
    for (int i = 0; i < p->n; i++) if (p->s[i].axis) { const int v = eb_src_value(&p->s[i], c); if (v > best) best = v; }
    return best;
}
bool eb_pad_held(const eb_pad *p, SDL_GameController *c) { return eb_pad_button(p, c) || eb_pad_axis(p, c) > EB_ON; }
bool eb_src_from_raw(SDL_GameController *c, int button, eb_src *s)
{
    memset(s, 0, sizeof *s);
    for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX; b++) {
        const SDL_GameControllerButtonBind k = SDL_GameControllerGetBindForButton(c, (SDL_GameControllerButton)b);
        if (k.bindType == SDL_CONTROLLER_BINDTYPE_BUTTON && k.value.button == button) { s->idx = (uint8_t)b; return true; }
    }
    for (int a = 0; a < SDL_CONTROLLER_AXIS_MAX; a++) {               /* a pad whose triggers are plain buttons */
        const SDL_GameControllerButtonBind k = SDL_GameControllerGetBindForAxis(c, (SDL_GameControllerAxis)a);
        if (k.bindType == SDL_CONTROLLER_BINDTYPE_BUTTON && k.value.button == button) { s->axis = 1; s->idx = (uint8_t)a; s->sign = 1; return true; }
    }
    return false;
}
bool eb_raw_named(SDL_GameController *c, bool axis, int idx)
{
    const SDL_GameControllerBindType t = axis ? SDL_CONTROLLER_BINDTYPE_AXIS : SDL_CONTROLLER_BINDTYPE_BUTTON;
    for (int k = 0; k < SDL_CONTROLLER_BUTTON_MAX + SDL_CONTROLLER_AXIS_MAX; k++) {
        const SDL_GameControllerButtonBind b = k < SDL_CONTROLLER_BUTTON_MAX ? SDL_GameControllerGetBindForButton(c, (SDL_GameControllerButton)k)
                                             : SDL_GameControllerGetBindForAxis(c, (SDL_GameControllerAxis)(k - SDL_CONTROLLER_BUTTON_MAX));
        if (b.bindType == t && (axis ? b.value.axis : b.value.button) == idx) return true;
    }
    return false;
}

/* ---- the mouse ------------------------------------------------------------------------------------------------------------------- */
static const struct { uint32_t bit; const char *name, *text; } mb[] = {
    { SDL_BUTTON_LMASK, "left", "Left button" }, { SDL_BUTTON_RMASK, "right", "Right button" }, { SDL_BUTTON_MMASK, "middle", "Middle button" },
    { SDL_BUTTON_X1MASK, "x1", "Side button 1" }, { SDL_BUTTON_X2MASK, "x2", "Side button 2" },
    { EB_WHEEL_UP, "wheelup", "Wheel up" }, { EB_WHEEL_DOWN, "wheeldown", "Wheel down" } };
#define NMB (sizeof mb / sizeof *mb)
uint32_t eb_mouse_parse(const char *list)
{
    uint32_t m = 0; char w[48];
    while (list && (list = word(list, w, sizeof w))) {
        if (!strcmp(w, "none")) continue;
        size_t i = 0; while (i < NMB && strcmp(w, mb[i].name)) i++;
        if (i < NMB) m |= mb[i].bit; else fprintf(stderr, "[INPUT] unknown mouse input '%s'\n", w);
    }
    return m;
}
static void join(char *o, size_t n, const char *sep, const char *t)
{
    const size_t l = strlen(o);
    if (l + 1 < n) snprintf(o + l, n - l, "%s%s", l ? sep : "", t);
}
static void mouse_name(uint32_t m, char *o, size_t n) { *o = 0; for (size_t i = 0; i < NMB; i++) if (m & mb[i].bit) join(o, n, ",", mb[i].name); }
void eb_mouse_text(uint32_t m, char *o, size_t n) { *o = 0; for (size_t i = 0; i < NMB; i++) if (m & mb[i].bit) join(o, n, " / ", mb[i].text); }
/* a notch is a press of 100 ms and a release of 60: the game sees each one; a fast spin keeps at most four waiting */
static struct { int q; Uint32 t0; bool on; } wheel[2];
void eb_event(const SDL_Event *e)
{
    eb_pad_event(e);
    if (e->type != SDL_MOUSEWHEEL || !e->wheel.y) return;
    const int d = e->wheel.y > 0 ? 0 : 1;
    wheel[d].q += abs(e->wheel.y); if (wheel[d].q > 4) wheel[d].q = 4;
    wheel[!d].q = 0;
}
uint32_t eb_wheel_state(void)
{
    uint32_t m = 0; const Uint32 now = SDL_GetTicks();
    for (int d = 0; d < 2; d++) {
        if (wheel[d].on && now - wheel[d].t0 >= 160) wheel[d].on = false;
        if (!wheel[d].on && wheel[d].q > 0) { wheel[d].q--; wheel[d].on = true; wheel[d].t0 = now; }
        if (wheel[d].on && now - wheel[d].t0 < 100) m |= d ? EB_WHEEL_DOWN : EB_WHEEL_UP;
    }
    return m;
}
uint32_t eb_mouse_state(void) { return (SDL_GetMouseState(NULL, NULL) & 0xFFFFu) | eb_wheel_state(); }

/* ---- the actions ----------------------------------------------------------------------------------------------------------------- */
static void use_default(eb_row *r, int dev)
{
    if (dev == EB_KEYBOARD) memcpy(r->key, r->dkey, sizeof r->key);
    else if (dev == EB_GAMEPAD) r->pad = r->dpad;
    else r->mouse = r->dmouse;
}
static bool has_key(const eb_row *r, SDL_Scancode k) { for (int i = 0; i < EB_NKEY; i++) if (r->key[i] == k) return true; return false; }
void eb_resolve(eb_row *r, int n)
{
    for (int i = 0; i < n; i++) {
        for (int d = 0; d < EB_NDEV; d++) if (!eb_changed(&r[i], d)) use_default(&r[i], d);
        for (int j = 0; j < n; j++) if (j != i) {
            if (!eb_changed(&r[i], EB_KEYBOARD) && eb_changed(&r[j], EB_KEYBOARD))
                for (int k = 0; k < EB_NKEY; k++) if (r[i].key[k] && has_key(&r[j], r[i].key[k])) r[i].key[k] = SDL_SCANCODE_UNKNOWN;
            if (!eb_changed(&r[i], EB_GAMEPAD) && eb_changed(&r[j], EB_GAMEPAD) && (r[i].slot == r[j].slot || !r[i].slot || !r[j].slot))
                for (int k = 0; k < r[i].pad.n; ) {
                    bool taken = false;
                    for (int q = 0; q < r[j].pad.n; q++) taken |= eb_src_same(&r[i].pad.s[k], &r[j].pad.s[q]);
                    if (taken) { memmove(&r[i].pad.s[k], &r[i].pad.s[k + 1], sizeof(eb_src) * (size_t)(r[i].pad.n - k - 1)); r[i].pad.n--; } else k++;
                }
            if (!eb_changed(&r[i], EB_MOUSE) && eb_changed(&r[j], EB_MOUSE)) r[i].mouse &= ~r[j].mouse;
        }
    }
}
void eb_defaults(eb_row *r, int n) { for (int i = 0; i < n; i++) r[i].own = 0; eb_resolve(r, n); }
bool eb_changed(const eb_row *r, int dev) { return r->own >> dev & 1; }

static SDL_Scancode key_parse(const char *v) { return strcmp(v, "none") ? SDL_GetScancodeFromName(v) : SDL_SCANCODE_UNKNOWN; }
static void put(eb_row *r, int dev, const char *v)                    /* v: gamepad / mouse text, "" or NULL = defaults */
{
    r->own &= (uint8_t)~(1u << dev);
    if (!v || !*v) return;
    r->own |= (uint8_t)(1u << dev);
    if (dev == EB_GAMEPAD) { r->pad.n = 0; eb_pad_parse(&r->pad, v); }
    else r->mouse = eb_mouse_parse(v);
}
static void key_load(eb_row *r, int k, const char *v)                 /* key_<action>, key2_<action>; a name SDL does not know keeps the default */
{
    if (!v || !*v) return;
    const SDL_Scancode sc = key_parse(v);
    if (sc == SDL_SCANCODE_UNKNOWN && strcmp(v, "none")) return;
    if (!eb_changed(r, EB_KEYBOARD)) use_default(r, EB_KEYBOARD);
    r->key[k] = sc;
    r->own = (uint8_t)((r->own & ~1u) | (memcmp(r->key, r->dkey, sizeof r->key) ? 1u : 0u));
}
static const char *const pre[] = { "key_", "key2_", "gamepad_", "mouse_" };
static void set_one(eb_row *r, int p, const char *v) { if (p < 2) key_load(r, p, v); else put(r, p == 2 ? EB_GAMEPAD : EB_MOUSE, v); }
void eb_load(eb_row *r, int n, const char *(*get)(const char *))
{
    char k[96];
    for (int i = 0; i < n; i++) for (int p = 0; p < 4; p++) { snprintf(k, sizeof k, "%s%s", pre[p], r[i].name); set_one(&r[i], p, get(k)); }
    eb_resolve(r, n);
}
bool eb_load_line(eb_row *r, int n, const char *key, const char *val)
{
    for (int p = 0; p < 4; p++) {
        const size_t l = strlen(pre[p]);
        if (strncmp(key, pre[p], l)) continue;
        for (int i = 0; i < n; i++) if (!strcmp(key + l, r[i].name)) { set_one(&r[i], p, val); return true; }
    }
    return false;
}
void eb_write(const eb_row *r, int dev, char *o, size_t n)
{
    *o = 0;
    if (!eb_changed(r, dev)) return;
    if (dev == EB_GAMEPAD) { char t[48]; for (int i = 0; i < r->pad.n; i++) { src_name(&r->pad.s[i], t, sizeof t); join(o, n, ",", t); } }
    else if (dev == EB_MOUSE) mouse_name(r->mouse, o, n);
    else if (r->key[0]) snprintf(o, n, "%s", SDL_GetScancodeName(r->key[0]));
    if (!*o) snprintf(o, n, "none");
}
void eb_put(eb_row *r, int n, int i, int dev, const char *val, eb_save save)
{
    char k[96], v[256];
    if (dev == EB_KEYBOARD) {                                         /* one key; the second goes with the old choice */
        r[i].own &= (uint8_t)~1u;
        if (*val) { memset(r[i].key, 0, sizeof r[i].key); r[i].key[0] = key_parse(val); r[i].own |= 1u; }
    } else put(&r[i], dev, val);
    eb_resolve(r, n);
    eb_write(&r[i], dev, v, sizeof v);
    if (save) {
        snprintf(k, sizeof k, "%s%s", pre[dev == EB_KEYBOARD ? 0 : dev + 1], r[i].name); save(k, v);
        if (dev == EB_KEYBOARD) { snprintf(k, sizeof k, "key2_%s", r[i].name); save(k, *v ? "none" : ""); }
    }
    eb_text(&r[i], dev, v, sizeof v);
    fprintf(stderr, "[INPUT] %s = %s%s\n", r[i].name, v, eb_changed(&r[i], dev) ? "" : " (default)");
}
void eb_show(const eb_row *r, int dev, char *o, size_t n)
{
    if (!n) return;
    *o = 0;
    if (dev == EB_KEYBOARD) { for (int i = 0; i < EB_NKEY; i++) if (r->key[i]) join(o, n, " / ", SDL_GetScancodeName(r->key[i])); }
    else if (dev == EB_GAMEPAD) { char t[8]; for (int i = 0; i < r->pad.n; i++) { eb_src_show(&r->pad.s[i], r->slot, t, sizeof t); join(o, n, " / ", t); } }
    else eb_mouse_text(r->mouse, o, n);
    if (!*o) snprintf(o, n, "(none)");
}
void eb_text(const eb_row *r, int dev, char *o, size_t n) { if (n) { eb_show(r, dev, o, n); eb_plain(o, n); } }

/* ---- the Controls page ----------------------------------------------------------------------------------------------------------- */
static int view = -1;                                                 /* -1: not shown yet -- then the device used last */
int  eb_view(void) { if (view < 0) view = pad_last ? EB_GAMEPAD : EB_KEYBOARD; return view; }
void eb_view_set(int dev) { view = dev; }
void eb_view_step(int dir) { view = (eb_view() + (dir < 0 ? EB_NDEV - 1 : 1)) % EB_NDEV; }
const char *eb_view_name(void)                                        /* "Gamepad: DualSense" with one connected */
{
    static char t[64];
    if (eb_view() != EB_GAMEPAD) return view == EB_KEYBOARD ? "Keyboard" : "Mouse";
    if (!any_pad()) return "Gamepad / wheel";
    snprintf(t, sizeof t, "Gamepad: %s", eb_brand_name(eb_brand(0)));
    return t;
}
const char *eb_prompt(bool analog)
{
    return eb_view() == EB_KEYBOARD ? "press a key..." : view == EB_MOUSE ? "click a button or turn the wheel..."
         : analog ? "press a button or move a stick, wheel or pedal..." : "press a button or a trigger...";
}
void eb_notes(void (*line)(const char *fmt, ...))
{
    line("%s: Keyboard, Gamepad / wheel or Mouse -- the rows below show and change that device.", EB_VIEW_LABEL);
    line("Enter: then press the new key, button, trigger or mouse button (Esc cancels). Left clears a row, Right puts its defaults back.");
}

#define MAXP 8
static struct { SDL_JoystickID id; bool held[SDL_CONTROLLER_BUTTON_MAX]; int base[SDL_CONTROLLER_AXIS_MAX]; } snap[MAXP];
static int nsnap;
static int snap_of(SDL_JoystickID id) { for (int i = 0; i < nsnap; i++) if (snap[i].id == id) return i; return -1; }
void eb_capture_begin(void)
{
    eb_view(); nsnap = 0; memset(wheel, 0, sizeof wheel);
    SDL_GameControllerUpdate();
    for (int j = 0; j < SDL_NumJoysticks() && nsnap < MAXP; j++) {
        SDL_GameController *c = SDL_IsGameController(j) ? SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(j)) : NULL;
        if (!c) continue;
        snap[nsnap].id = SDL_JoystickGetDeviceInstanceID(j);
        for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX; b++) snap[nsnap].held[b] = SDL_GameControllerGetButton(c, (SDL_GameControllerButton)b) != 0;
        for (int a = 0; a < SDL_CONTROLLER_AXIS_MAX; a++) snap[nsnap].base[a] = SDL_GameControllerGetAxis(c, (SDL_GameControllerAxis)a);
        nsnap++;
    }
}
static int got_pad(eb_got *g, const eb_src *s) { view = g->dev = EB_GAMEPAD; src_name(s, g->val, sizeof g->val); return 1; }
int eb_capture(const SDL_Event *e, eb_got *g)
{
    memset(g, 0, sizeof *g);
    if (!e) return -1;
    if (e->type == SDL_KEYDOWN) {
        if (e->key.repeat) return 0;
        if (e->key.keysym.scancode == SDL_SCANCODE_ESCAPE) return -1;
        const char *nm = SDL_GetScancodeName(e->key.keysym.scancode);
        if (view != EB_KEYBOARD || !*nm) return 0;
        g->dev = EB_KEYBOARD; g->key = e->key.keysym.scancode; snprintf(g->val, sizeof g->val, "%s", nm);
        return 1;
    }
    if (view == EB_MOUSE) {
        const uint32_t m = e->type == SDL_MOUSEBUTTONDOWN && e->button.button >= 1 && e->button.button <= 5 ? SDL_BUTTON(e->button.button)
                         : e->type == SDL_MOUSEWHEEL && e->wheel.y ? (e->wheel.y > 0 ? EB_WHEEL_UP : EB_WHEEL_DOWN) : 0;
        if (!m) return 0;
        g->dev = EB_MOUSE; mouse_name(m, g->val, sizeof g->val);
        return 1;
    }
    if (e->type == SDL_CONTROLLERBUTTONUP) { const int d = snap_of(e->cbutton.which); if (d >= 0) snap[d].held[e->cbutton.button] = false; return 0; }
    if (e->type == SDL_CONTROLLERBUTTONDOWN) {
        const int d = snap_of(e->cbutton.which), b = e->cbutton.button;
        if ((d >= 0 && snap[d].held[b]) || b == SDL_CONTROLLER_BUTTON_RIGHTSTICK || b == SDL_CONTROLLER_BUTTON_GUIDE) return 0;
        const eb_src s = { 0, (uint8_t)b, 0 };
        return got_pad(g, &s);
    }
    if (e->type == SDL_CONTROLLERAXISMOTION && e->caxis.axis < SDL_CONTROLLER_AXIS_MAX) {
        const int d = snap_of(e->caxis.which), v = e->caxis.value;
        if (d >= 0 && abs(snap[d].base[e->caxis.axis]) > 12000) {      /* pushed when the row opened: let go first */
            if (abs(v) < 8000) snap[d].base[e->caxis.axis] = 0;
            return 0;
        }
        if (abs(v) < 20000) return 0;
        const eb_src s = { 1, e->caxis.axis, (int8_t)(v > 0 ? 1 : -1) };
        return got_pad(g, &s);
    }
    return 0;
}
