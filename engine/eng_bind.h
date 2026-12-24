/*
 * eng_bind.h -- REBINDABLE GAMEPAD AND MOUSE CONTROLS, shared by every game (HARD RULE 3): what an action is bound to on each of the three
 * devices, its names for the Controls page, its lines in the settings file, and the next key / button / click taken as a binding.
 *
 * The Controls page has one row "Set up controls for": Keyboard, Gamepad / wheel, Mouse (eb_view). The rows under it show and change the
 * bindings of THAT device only: Enter binds, Left clears, Right puts the defaults back.
 *
 * A gamepad binding is a list of buttons and stick / trigger halves in SDL's own names: "a,rightshoulder,+righttrigger", "-leftx,dpleft".
 * Settings file: gamepad_<action> and mouse_<action> ("none" = nothing, missing or empty = the defaults), key_<action> / key2_<action>.
 *
 * AN INPUT THE PLAYER BINDS IS TAKEN FROM THE ACTIONS STILL ON THEIR DEFAULTS (eb_resolve; GitHub #21): a button given a new job does not
 * keep its old one. Two actions the player bound himself may share an input.
 *
 * Users: engine/ss22_input.c, s23/src/eng/ss22_input.c, engine/twin_stick.c, raverace/src/rr_input.c, src/input.c (Prop Cycle).
 */
#ifndef ENG_BIND_H
#define ENG_BIND_H
#include <SDL2/SDL.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { EB_KEYBOARD, EB_GAMEPAD, EB_MOUSE, EB_NDEV };

/* ---- a gamepad input: a button, or one half of a stick axis / a trigger ---- */
typedef struct { uint8_t axis, idx; int8_t sign; } eb_src;            /* axis 0: button idx; axis 1: axis idx pushed the way of sign */
#define EB_NPAD 6
typedef struct { int n; eb_src s[EB_NPAD]; } eb_pad;
#define EB_ON 12000                                                   /* of 32767: a stick half or a trigger counts as pressed past this */

bool eb_src_parse(const char *t, eb_src *s);                          /* "a", "dpup", "-lefty", "+righttrigger" */
bool eb_src_same(const eb_src *a, const eb_src *b);
int  eb_src_value(const eb_src *s, SDL_GameController *c);            /* 0..32768: a stick half / trigger as far as it is pushed, a button 0 or 32767 */
void eb_pad_parse(eb_pad *p, const char *list);                       /* adds to p; unknown names are reported and left out */
void eb_pad_add_buttons(eb_pad *p, uint32_t mask);                    /* 1 << SDL_CONTROLLER_BUTTON_* */
bool eb_pad_button(const eb_pad *p, SDL_GameController *c);           /* one of its BUTTONS is down */
int  eb_pad_axis(const eb_pad *p, SDL_GameController *c);             /* its stick half / trigger pushed furthest, 0..32768 */
bool eb_pad_held(const eb_pad *p, SDL_GameController *c);             /* a button, or an axis past EB_ON */
/* the input behind a RAW joystick button number of this gamepad (settings of older versions) */
bool eb_src_from_raw(SDL_GameController *c, int button, eb_src *s);
/* a raw button / axis number of this gamepad that its layout names (the others are bound by number, as a joystick's: GitHub #21, #86) */
bool eb_raw_named(SDL_GameController *c, bool axis, int idx);

/* ---- WHICH GAMEPAD IT IS: the names and the icons of its own buttons ----
 * Told by SDL's controller type and the USB ids (Xbox 360 / One / Series, DualShock 3 / 4, DualSense, Switch and Switch 2). A pad SDL knows
 * by nothing but its layout, or one behind XInput, shows the Xbox letters. "A" is the button printed A on Nintendo's pads (SDL's default).
 * For the menus an input is one character: EE, 80 + pad, 80 + input (UTF-8, private use area), drawn by engine/eng_padicon.h. */
enum { EB_XBOX360, EB_XBOX, EB_PS3, EB_PS4, EB_PS5, EB_SWITCH, EB_SWITCH2, EB_JOYCON_L, EB_JOYCON_R, EB_NBRAND };
#define EB_IN_AXIS 32                                                 /* an icon's input: a button's number, or this + axis * 2 + (positive half) */
int  eb_brand_of(SDL_GameController *c);
int  eb_brand(int slot);                                              /* slot 0: the pad used last (else the first one), 1 / 2: that player's */
const char *eb_brand_name(int brand);
const char *eb_input_name(int brand, int input);                      /* "Cross", "R1", "ZR", "LS left" */
void eb_pad_event(const SDL_Event *e);                                /* every event (more than once does no harm): which pad is in use */
void eb_src_show(const eb_src *s, int slot, char *o, size_t n);       /* the icon of an input */
const char *eb_glyphs(const char *names);                             /* "A", "LB / RB", "R3" -> the icons of the pad in use, for a menu's hints */
char *eb_plain(char *t, size_t n);                                    /* icons -> names, in place */

/* ---- the mouse: SDL_BUTTON() bits and the wheel's two directions ---- */
#define EB_WHEEL_UP   (1u << 16)
#define EB_WHEEL_DOWN (1u << 17)
uint32_t eb_mouse_parse(const char *list);                            /* "left,right,middle,x1,x2,wheelup,wheeldown" */
void eb_mouse_text(uint32_t m, char *o, size_t n);
void eb_event(const SDL_Event *e);                                    /* every event, menu open or not: the wheel's notches */
uint32_t eb_mouse_state(void);                                        /* the buttons down now, and the wheel (a notch = a press of ~6 frames) */
uint32_t eb_wheel_state(void);                                        /* the wheel alone */

/* ---- the actions of a game ---- */
#define EB_NKEY 2
typedef struct {
    const char *name;                                                 /* the settings file's <action> */
    int slot;                                                         /* the player it belongs to when each has his own pad (0 = every pad) */
    SDL_Scancode dkey[EB_NKEY]; eb_pad dpad; uint32_t dmouse;         /* the defaults */
    SDL_Scancode key[EB_NKEY];  eb_pad pad;  uint32_t mouse;          /* in force */
    uint8_t own;                                                      /* 1 << EB_*: the player's own choice on that device */
} eb_row;
typedef void (*eb_save)(const char *key, const char *val);
void eb_defaults(eb_row *r, int n);                                   /* everything on its defaults */
void eb_load(eb_row *r, int n, const char *(*get)(const char *));     /* the settings file, by key */
bool eb_load_line(eb_row *r, int n, const char *key, const char *val);   /* or line by line (then eb_resolve); false = not ours */
void eb_resolve(eb_row *r, int n);
bool eb_changed(const eb_row *r, int dev);                            /* on this device: the player's own choice */
void eb_put(eb_row *r, int n, int i, int dev, const char *val, eb_save save);   /* val: the setting's text; "none" clears, "" = the defaults */
void eb_write(const eb_row *r, int dev, char *o, size_t n);           /* the setting's text ("" while on the defaults) */
void eb_show(const eb_row *r, int dev, char *o, size_t n);            /* for the menu: "Space / Return", "Left button", a pad's as icons; "(none)" */
void eb_text(const eb_row *r, int dev, char *o, size_t n);            /* the same in words: "Cross / R1" */

/* ---- the Controls page ---- */
int  eb_view(void);                                                   /* the device being set up */
void eb_view_set(int dev);
void eb_view_step(int dir);                                           /* Left / Right / Enter on the row */
#define EB_VIEW_LABEL "Set up controls for"
const char *eb_view_name(void);
const char *eb_prompt(bool analog);                                   /* what to do now, while a row waits for its input */
void eb_notes(void (*line)(const char *fmt, ...));                    /* the lines under the rows */

/* the next input, for the device being set up. A pad press is taken on the Keyboard view too (a Steam Deck has no keyboard): it binds the
 * gamepad and moves the view there. The right stick's click is left out: it opens the menu. */
typedef struct { int dev; char val[48]; SDL_Scancode key; } eb_got;    /* val: what eb_put takes */
void eb_capture_begin(void);                                          /* remembers what is held: the press that opened the row does not count */
int  eb_capture(const SDL_Event *e, eb_got *g);                       /* 1 = got one, -1 = cancelled (Esc, or e NULL), 0 = nothing yet */
#endif
