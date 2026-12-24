/* eng_padicon.h -- THE GAMEPAD BUTTON ICONS of every menu (HARD RULE 3): engine/eng_console.h (System 21 / 22, Rave Racer's host, Prop Cycle,
 * the launcher) and s23/src/eng/eng_ui.c. The characters engine/eng_bind.h makes for an input (eb_show, eb_glyphs) are drawn as the button
 * of the pad in use: Xbox letters, PlayStation shapes, Nintendo letters, shoulders and triggers by their names, sticks and D-pad with the
 * direction. Drawn here from lines and circles, no pictures. Header-only: included after Nuklear. */
#ifndef ENG_PADICON_H
#define ENG_PADICON_H
#include <string.h>
#include "eng_bind.h"

typedef struct { struct nk_command_buffer *cv; const struct nk_user_font *text, *cap; float u; } epi_t;   /* cap: the small bold font in the icons */

static bool epi_has(const char *t) { return strchr(t, 0xEE) != NULL; }
static float epi_tw(const struct nk_user_font *f, const char *t, int n) { return f->width(f->userdata, f->height, t, n); }
static bool epi_button(int in, int *pic)                              /* a round button with a letter or a sign; pic: 1 cross 2 circle 3 square 4 triangle 5 minus 6 plus 7 view 8 menu */
{
    const int b = in >> 6, k = in & 63;
    *pic = 0;
    if (k < 4) { if (b >= EB_PS3 && b <= EB_PS5) *pic = k + 1; return true; }
    if (k == SDL_CONTROLLER_BUTTON_BACK || k == SDL_CONTROLLER_BUTTON_START) {
        const bool st = k == SDL_CONTROLLER_BUTTON_START;
        if (b == EB_XBOX) { *pic = st ? 8 : 7; return true; }
        if (b >= EB_SWITCH) { *pic = st && b != EB_JOYCON_L ? 6 : 5; return true; }
        return false;
    }
    return k == SDL_CONTROLLER_BUTTON_LEFTSTICK || k == SDL_CONTROLLER_BUTTON_RIGHTSTICK;
}
static float epi_icon_w(const epi_t *d, int in)
{
    const int k = in & 63; const float gh = 30 * d->u; int pic;
    if (epi_button(in, &pic) || (k >= SDL_CONTROLLER_BUTTON_DPAD_UP && k <= SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) return gh;
    if (k >= EB_IN_AXIS && k < EB_IN_AXIS + 8) return (k - EB_IN_AXIS) & 2 ? gh * 1.35f : gh * 1.5f;
    const char *n = eb_input_name(in >> 6, k); const float w = epi_tw(d->cap, n, (int)strlen(n)) + 18 * d->u;
    return w < gh * 1.2f ? gh * 1.2f : w;
}
static void epi_cap(const epi_t *d, float x, float y, float w, float h, const char *t, struct nk_color c)
{
    const float W = epi_tw(d->cap, t, (int)strlen(t));
    nk_draw_text(d->cv, nk_rect(x + (w - W) / 2, y + (h - d->cap->height) / 2, W + 2, d->cap->height), t, (int)strlen(t), d->cap, nk_rgba(0, 0, 0, 0), c);
}
static void epi_arrow(const epi_t *d, float cx, float cy, float s, int dx, int dy, struct nk_color c)
{
    if (dx) nk_fill_triangle(d->cv, cx + dx * s, cy, cx - dx * s * 0.6f, cy - s, cx - dx * s * 0.6f, cy + s, c);
    else nk_fill_triangle(d->cv, cx, cy + dy * s, cx - s, cy - dy * s * 0.6f, cx + s, cy - dy * s * 0.6f, c);
}
static void epi_icon(const epi_t *d, float x, float cy, int in)
{
    const int b = in >> 6, k = in & 63; const float u = d->u, gh = 30 * u, w = epi_icon_w(d, in), y = cy - gh / 2, cx = x + w / 2, t = 2.4f * u;
    const struct nk_color light = nk_rgb(225, 228, 235), dark = nk_rgb(14, 14, 18), body = nk_rgb(46, 51, 66), white = nk_rgb(255, 255, 255);
    struct nk_command_buffer *cv = d->cv; const char *n = eb_input_name(b, k); int pic;
    if (epi_button(in, &pic)) {
        const struct nk_rect r = nk_rect(x, y, gh, gh); const float q = gh * 0.23f;
        if (k < 4 && b <= EB_XBOX) {                                  /* green, red, blue, yellow */
            static const nk_byte c[4][3] = { { 96, 184, 72 }, { 214, 66, 58 }, { 64, 132, 220 }, { 232, 190, 50 } };
            nk_fill_circle(cv, r, nk_rgb(c[k][0], c[k][1], c[k][2])); epi_cap(d, x, y, gh, gh, n, white); return;
        }
        if (k < 4 && b >= EB_JOYCON_L) {                              /* a Joy-Con sideways: which of the four */
            const char p = n[5];                                      /* "Face right / down / up / left" */
            nk_fill_circle(cv, r, body);
            for (int i = 0; i < 4; i++) {
                const float px = cx + (i == 0) * gh * 0.27f - (i == 3) * gh * 0.27f, py = cy + (i == 1) * gh * 0.27f - (i == 2) * gh * 0.27f, s = gh * (p == "rdul"[i] ? 0.15f : 0.08f);
                nk_fill_circle(cv, nk_rect(px - s, py - s, 2 * s, 2 * s), p == "rdul"[i] ? white : nk_rgb(130, 137, 155));
            }
            return;
        }
        nk_fill_circle(cv, r, body);
        nk_stroke_circle(cv, nk_rect(x + u * 0.5f, y + u * 0.5f, gh - u, gh - u), 1.2f * u, nk_rgb(120, 128, 148));
        switch (pic) {
        case 1: nk_stroke_line(cv, cx - q, cy - q, cx + q, cy + q, t, nk_rgb(124, 178, 232)); nk_stroke_line(cv, cx - q, cy + q, cx + q, cy - q, t, nk_rgb(124, 178, 232)); break;
        case 2: nk_stroke_circle(cv, nk_rect(cx - q * 1.1f, cy - q * 1.1f, q * 2.2f, q * 2.2f), t, nk_rgb(255, 102, 102)); break;
        case 3: nk_stroke_rect(cv, nk_rect(cx - q, cy - q, 2 * q, 2 * q), 0, t, nk_rgb(255, 145, 210)); break;
        case 4: nk_stroke_triangle(cv, cx, cy - q * 1.25f, cx - q * 1.15f, cy + q * 0.8f, cx + q * 1.15f, cy + q * 0.8f, t, nk_rgb(64, 214, 176)); break;
        case 6: nk_fill_rect(cv, nk_rect(cx - t / 2, cy - q, t, 2 * q), 0, white);   /* and the minus */
        /* fall through */
        case 5: nk_fill_rect(cv, nk_rect(cx - q, cy - t / 2, 2 * q, t), 0, white); break;
        case 7: nk_stroke_rect(cv, nk_rect(cx - q, cy - q * 0.9f, q * 1.35f, q * 1.15f), 0, 1.6f * u, white);
                nk_fill_rect(cv, nk_rect(cx - q * 0.35f, cy - q * 0.25f, q * 1.35f, q * 1.15f), 0, body);
                nk_stroke_rect(cv, nk_rect(cx - q * 0.35f, cy - q * 0.25f, q * 1.35f, q * 1.15f), 0, 1.6f * u, white); break;
        case 8: for (int i = -1; i <= 1; i++) nk_fill_rect(cv, nk_rect(cx - q, cy + i * q * 0.8f - 0.9f * u, 2 * q, 1.8f * u), 0, white); break;
        default: epi_cap(d, x, y, gh, gh, n, white); break;
        }
        return;
    }
    if (k >= SDL_CONTROLLER_BUTTON_DPAD_UP && k <= SDL_CONTROLLER_BUTTON_DPAD_RIGHT) {   /* the cross, one arm lit */
        const float a = gh / 3; const int dx = k == SDL_CONTROLLER_BUTTON_DPAD_RIGHT ? 1 : k == SDL_CONTROLLER_BUTTON_DPAD_LEFT ? -1 : 0, dy = k == SDL_CONTROLLER_BUTTON_DPAD_DOWN ? 1 : k == SDL_CONTROLLER_BUTTON_DPAD_UP ? -1 : 0;
        const struct nk_color off = nk_rgb(98, 105, 124);
        nk_fill_rect(cv, nk_rect(x, cy - a / 2, gh, a), 2 * u, off); nk_fill_rect(cv, nk_rect(cx - a / 2, y, a, gh), 2 * u, off);
        nk_fill_rect(cv, nk_rect(cx + dx * a - a / 2, cy + dy * a - a / 2, a, a), 2 * u, white);
        return;
    }
    if (k >= EB_IN_AXIS && k < EB_IN_AXIS + 8) {                      /* a stick: L or R in a ring, the arrow beside it */
        const int i = k - EB_IN_AXIS, s = i & 1 ? 1 : -1; const bool vert = i & 2; const float g = vert ? gh * 0.8f : gh;
        const float ax = vert ? x + g + (w - g) / 2 : s > 0 ? x + g + (w - g) * 0.5f : x + (w - g) * 0.5f, rx = !vert && s < 0 ? x + w - g : x;
        nk_fill_circle(cv, nk_rect(rx, cy - g / 2, g, g), body); nk_stroke_circle(cv, nk_rect(rx + u, cy - g / 2 + u, g - 2 * u, g - 2 * u), 1.6f * u, light);
        epi_cap(d, rx, cy - g / 2, g, g, i < 4 ? "L" : "R", white);
        epi_arrow(d, ax, cy, 5.5f * u, vert ? 0 : s, vert ? s : 0, light);
        return;
    }
    if (k >= EB_IN_AXIS) {                                            /* a trigger: a cap with a round top */
        nk_fill_rect(cv, nk_rect(x, y, w, gh), gh * 0.34f, light); nk_fill_rect(cv, nk_rect(x, cy + gh * 0.1f, w, gh * 0.4f), 3 * u, light);
    } else nk_fill_rect(cv, nk_rect(x, y + (k == 9 || k == 10 ? 3 * u : 0), w, gh - (k == 9 || k == 10 ? 6 * u : 0)), 7 * u, light);
    epi_cap(d, x, y, w, gh, n, dark);
}
/* a text with icons in it; draw false: its width alone. More than max_w wide (> 0): the icons that do not fit are left out */
static float epi_text(const epi_t *d, float x, float y, float h, const char *t, struct nk_color c, bool draw, float max_w)
{
    float p = x;
    while (*t) {
        if ((unsigned char)t[0] == 0xEE) {
            if (!t[1] || !t[2]) break;
            const int in = (t[1] & 63) << 6 | (t[2] & 63); const float w = epi_icon_w(d, in);
            if (max_w > 0 && p + w > x + max_w) break;
            if (draw) epi_icon(d, p, y + h / 2, in);
            p += w; t += 3;
        } else {
            const char *e = strchr(t, 0xEE); const int n = e ? (int)(e - t) : (int)strlen(t); const float w = epi_tw(d->text, t, n);
            if (max_w > 0 && p + w > x + max_w) break;
            if (draw) nk_draw_text(d->cv, nk_rect(p, y + (h - d->text->height) / 2, w + 2, d->text->height), t, n, d->text, nk_rgba(0, 0, 0, 0), c);
            p += w; t += n;
        }
    }
    return p - x;
}
/* the same in a box: align 0 left, 1 centre, 2 right */
static float epi_text_in(const epi_t *d, float x, float y, float w, float h, const char *t, struct nk_color c, int align)
{
    const float W = epi_text(d, x, y, h, t, c, false, w), xx = align == 1 ? x + (w - W) / 2 : align == 2 ? x + w - W : x;
    epi_text(d, xx, y, h, t, c, true, w);
    return W;
}
#endif
