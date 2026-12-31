/* render.c -- the two Voodoos on the graphics card, at any size (OpenGL 3.0): what src/host/render_gl.h promises, for the NWK-TR games.
 *
 * What a Voodoo draws is kept as a list until it shows the picture; then the list is drawn at once. Its textures become ordinary ones, made again when their
 * memory, their palette or the way they are read changes. One shader does the chip's pixel pipeline, as raster.c does, but without its roundings to 8 bits
 * and 16 colours a component. Everything runs linearly over the screen, so the division by W is the shader's. */
#include <SDL2/SDL.h>
#include "../host/glf.h"
#include "../host/aa.h"
#include "../host/render_gl.h"
#include "../board.h"
#include "nwk.h"
#include "voodoo.h"
#include "render.h"
#include "scenery.h"
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const vs_text =
    "#version 130\n"
    "in vec3 pos; in vec3 uvw; in vec4 col; in vec4 box; centroid out vec3 tc; centroid out vec4 c; out vec4 lim; out float iw;\n"
    "void main() { gl_Position = vec4(pos.x / 256.0 - 1.0, 1.0 - pos.y / 200.0, 0.0, 1.0); tc = uvw; c = col; lim = box; iw = pos.z; }\n";
/* state: fbzColorPath, fogMode, alphaMode, what a texture's holes are (0 none, 1 the colour key exactly, 2 alpha under a half, then all of it is seen, 3 no alpha at all, 5 a sheet of
 * their own, over a blended shape, 6 the same over a solid one).
 * tex: 1 textured, 2 its coordinates divided by W, 4 single texels; its width, its height in texels, the depth bias. how: the alpha test's reference, a solid shape cut out by it: 1 at half, 2 softly */
static const char *const fs_text =
    "#version 130\n"
    "uniform sampler2D pic; uniform sampler2D there; uniform ivec4 state; uniform ivec4 tex; uniform vec4 col0; uniform vec4 col1; uniform vec4 fogc; uniform vec4 key; uniform vec2 fogt[64]; uniform vec3 pale; uniform vec2 how;\n"
    "centroid in vec3 tc; centroid in vec4 c; in vec4 lim; in float iw; out vec4 o;\n"
    "bool on(int v, int n) { return ((v >> n) & 1) != 0; }\n"
    "float unit(float a, float l, bool sub, float f, bool rev, float add, bool inv) { if (!rev) f = 255.0 - f; float v = clamp((sub ? a - l : a) * (f + 1.0) / 256.0 + add, 0.0, 255.0); return inv ? 255.0 - v : v; }\n"
    "vec3 unit3(vec3 a, vec3 l, bool sub, vec3 f, bool rev, vec3 add, bool inv) { if (!rev) f = 255.0 - f; vec3 v = clamp((sub ? a - l : a) * (f + 1.0) / 256.0 + add, 0.0, 255.0); return inv ? 255.0 - v : v; }\n"
    "bool pass(int f, float a, float r) { a = floor(a + 0.5); return f == 0 ? false : f == 1 ? a < r : f == 2 ? a == r : f == 3 ? a <= r : f == 4 ? a > r : f == 5 ? a != r : f == 6 ? a >= r : true; }\n"
    /* W as the chip's 16-bit floating depth */
    "float depth16(float w) { if (w >= 1.0) return 0.0; if (w < 1.6e-5) return 65535.0; float e = floor(-log2(w)), m = w * exp2(e + 1.0) - 1.0; if (m < 0.0) { e += 1.0; m = w * exp2(e + 1.0) - 1.0; } else if (m >= 1.0) { e -= 1.0; m = w * exp2(e + 1.0) - 1.0; } return (e + 1.0 - m) * 4096.0; }\n"
    "void main() {\n"
    "  int cp = state.x, fm = state.y, am = state.z;\n"
    "  vec4 it = clamp(c, 0.0, 255.0), t = vec4(0.0); float cut = 1.0, seen = 1.0;\n"
    "  if ((tex.x & 1) != 0) {\n"
    "    vec2 size = vec2(tex.yz), p = (tex.x & 2) != 0 ? tc.xy / (tc.z == 0.0 ? 1.0 : tc.z) : tc.xy;\n"
    "    p = clamp(p, lim.xy, lim.zw); if ((tex.x & 4) != 0) p = floor(p) + 0.5;\n"
    "    t = texture(pic, p / size) * 255.0;\n"
    "    if (state.w == 1) { if (all(lessThan(abs(t.rgb - key.rgb), vec3(0.5)))) discard; }\n"
    "    else if (state.w == 2) { if (how.y < 1.5) { if (t.a < 127.5) discard; } else { cut = clamp((t.a - 127.5) / max(fwidth(t.a), 2.0) + 0.5, 0.0, 1.0); if (cut < 0.004) discard; } t.a = 255.0; }\n"
    "    else if (state.w == 3 && t.a < 1.0) discard;\n"
    "    else if (state.w >= 5) { float m = texture(there, p / size).r; if (state.w == 5) { if (m < 0.004) discard; seen = m; }\n"
    "      else if (how.y < 1.5) { if (m < 0.5) discard; } else { cut = clamp((m - 0.5) / max(fwidth(m), 0.008) + 0.5, 0.0, 1.0); if (cut < 0.004) discard; } }\n"
    "  }\n"
    "  vec4 a = vec4(0.0), l; int k = cp & 3, n = (cp >> 2) & 3;\n"
    "  a.rgb = k == 0 ? it.rgb : k == 1 ? t.rgb : k == 2 ? col1.rgb : vec3(0.0);\n"
    "  a.a = n == 0 ? it.a : n == 1 ? t.a : n == 2 ? col1.a : 0.0;\n"
    "  l.rgb = (on(cp, 7) ? t.a >= 128.0 : on(cp, 4)) ? col0.rgb : it.rgb; n = (cp >> 5) & 3; l.a = n == 0 ? it.a : n == 1 ? col0.a : clamp(iw, 0.0, 255.0);\n"
    "  k = (cp >> 10) & 7; n = (cp >> 19) & 7; bool lc = on(cp, 14), la = on(cp, 15);\n"
    "  vec3 f = k == 1 ? l.rgb : vec3(k == 2 ? a.a : k == 3 ? l.a : k == 4 ? t.a : 0.0); if (k == 5) f = t.rgb;\n"
    "  vec4 r;\n"
    "  r.rgb = unit3(on(cp, 8) ? vec3(0.0) : a.rgb, l.rgb, on(cp, 9), f, on(cp, 13), lc && !la ? l.rgb : la && !lc ? vec3(l.a) : vec3(0.0), on(cp, 16));\n"
    "  r.a = unit(on(cp, 17) ? 0.0 : a.a, l.a, on(cp, 18), n == 1 || n == 3 ? l.a : n == 2 ? a.a : n == 4 ? t.a : 0.0, on(cp, 22), ((cp >> 23) & 3) != 0 ? l.a : 0.0, on(cp, 25));\n"
    "  if (on(am, 0)) {\n"
    "    if (how.y > 1.5) { cut *= clamp((r.a - how.x) / max(fwidth(r.a), 2.0) + 0.5, 0.0, 1.0); if (cut < 0.004) discard; }\n"
    "    else if (how.y > 0.5) { if (r.a < how.x) discard; }\n"
    "    else if (!pass((am >> 1) & 7, r.a, how.x)) discard;\n"
    "  }\n"
    "  float z = depth16(iw), zb = clamp(z + float(tex.w), 0.0, 65535.0);\n"
    "  if (on(fm, 0)) {\n"
    "    vec3 g = fogc.rgb;\n"
    "    if (on(fm, 5)) { if (!on(fm, 2)) g += r.rgb; }\n"
    "    else {\n"
    "      if (on(fm, 1)) g = vec3(0.0);\n"
    "      if (!on(fm, 2)) g -= r.rgb;\n"
    "      n = (fm >> 3) & 3; vec2 e = fogt[int(zb) >> 10]; float b = n == 0 ? e.x + e.y * mod(zb, 1024.0) / 4096.0 : n == 1 ? it.a : clamp(iw, 0.0, 255.0);\n"
    "      g *= (b + 1.0) / 256.0; if (!on(fm, 2)) g += r.rgb;\n"
    "    }\n"
    "    r.rgb = clamp(g, 0.0, 255.0);\n"
    "  }\n"
    "  if (how.y > 1.5) r.a = cut * 255.0; else r.a *= seen;\n"
    "  if (pale.y > 0.0) r.a = (pale.z > 0.5 ? 255.0 : r.a) * clamp((iw - pale.y) / (pale.x - pale.y), 0.0, 1.0);\n"
    "  o = r / 255.0; gl_FragDepth = floor(zb) / 65536.0;\n"
    "}\n";
/* a finished layer over the picture; enlarged, its pixels keep their shape with edges one screen pixel wide */
static const char *const vs_flat = "#version 130\nin vec3 pos; uniform vec4 part; uniform vec2 rows; out vec2 tc;\n"
    "void main() { float y = mix(rows.x, rows.y, pos.y); gl_Position = vec4((part.x + pos.x * part.y) * 2.0 - 1.0, 1.0 - y * 2.0, 0.0, 1.0); tc = vec2(part.z + pos.x * part.w, y); }\n";
static const char *const fs_flat =
    "#version 130\nuniform sampler2D pic; uniform vec2 screen; in vec2 tc; out vec4 o;\n"
    "void main() { vec2 p = tc * screen, w = max(fwidth(p), vec2(1e-5)), f = floor(p - 0.5) + 0.5; o = texture(pic, (f + clamp((p - f - 0.5) / w + 0.5, 0.0, 1.0)) / screen); }\n";

int rgl_light = 100, rgl_filter, rgl_look, rgl_drawcalls, rgl_lines = 384, rgl_aa, rgl_max_samples = 1, rgl_max_aniso;
float wide_k = 1; bool wide_edges = true;
#define ABOVE (ch - (int)(ch * (int64_t)rgl_lines / 400))        /* of the picture's own lines, those before the first one shown */
enum { A2C = 0x809E /* alpha to coverage */, FINAL = 2, WORK = 3 };
static GLuint prog, flat, layer_tex, fbo[4], color[4], depth;    /* each board's last picture, the finished one, room to work in */
static GLuint many[2]; static int samples;     /* with several samples a pixel, its own buffer and depth */
static GLint u_state, u_tex, u_col0, u_col1, u_fogc, u_key, u_fogt, u_how, u_pale, u_flat_screen, u_part, u_rows;
static int cw, ch, want_w = 512, want_h = 400;

/* ---- textures ------------------------------------------------------------------------------------------------------------------------------------ */
typedef struct { uint32_t start, mode, lod, key; uint64_t pal; uint8_t board, unit, holes, fine; uint32_t none; } Look;       /* all that says what it looks like, besides its memory */
typedef struct Tex { Look l; struct Tex *next; GLuint id, there; int w, h, aniso; bool fine; uint32_t bytes, stamp, used; } Tex;
enum { BUCKETS = 1024, PAGE = 10, PAGES = V_TEXMEM >> PAGE, KEEP = 400 /* frames */ };
static Tex *bucket[BUCKETS]; static uint32_t page_at[2][2][PAGES], clock_ = 1; static int ntex; static unsigned made;

/* for the log: how long the parts of a picture take here, in ms: textures made, the lists' corners sent, all of the lists' drawing, copies within it and after it, the
 * tilemap; the card's own time for the lists, asked for now and then */
double rgl_ms[RGL_PARTS], rgl_card_ms; int rgl_card_n, rgl_plays, rgl_made, rgl_shapes;
static uint64_t tick(void) { return SDL_GetPerformanceCounter(); }
static void spent(int part, uint64_t from) { rgl_ms[part] += (double)(tick() - from) * 1000 / (double)SDL_GetPerformanceFrequency(); }
static void s_texels(Voodoo *v, int unit, uint32_t at) { page_at[v->board][unit][at >> PAGE] = ++clock_; }

/* half the size; what cannot be seen does not colour what can */
static void halve(uint8_t *to, const uint8_t *s, int w, int h, bool holes)
{
    const int nw = w > 1 ? w / 2 : 1, nh = h > 1 ? h / 2 : 1, dx = w > 1, dy = h > 1;
    for (int y = 0; y < nh; y++) for (int x = 0; x < nw; x++) {
        const uint8_t *const p = s + 4 * ((y << dy) * w + (x << dx)), *const q[4] = { p, p + 4 * dx, p + 4 * w * dy, p + 4 * w * dy + 4 * dx }; uint32_t c[3] = { 0, 0, 0 }, a = 0, n = 0;
        for (int i = 0; i < 4; i++) { const uint32_t k = holes ? q[i][3] : 1; n += k; a += q[i][3]; for (int j = 0; j < 3; j++) c[j] += k * q[i][j]; }
        uint8_t *const o = to + 4 * (y * nw + x);
        for (int j = 0; j < 3; j++) o[j] = (uint8_t)(n ? (c[j] + n / 2) / n : (uint32_t)(q[0][j] + q[1][j] + q[2][j] + q[3][j]) / 4);
        o[3] = (uint8_t)((a + 2) / 4);
    }
}
static void fill_holes(uint8_t *p, int w, int h, bool rx, bool ry, const uint8_t *there)       /* what cannot be seen takes its neighbours' colour, for the points between it and them */
{
    static uint8_t t[256 * 256 * 4]; static bool seen[256 * 256], was[256 * 256];
    for (int i = 0; i < w * h; i++) seen[i] = there ? there[4 * i] != 0 : p[4 * i + 3] != 0;
    for (int pass = 0; pass < 3; pass++) {
        memcpy(t, p, (size_t)(w * h * 4)); memcpy(was, seen, (size_t)(w * h)); bool any = false;
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            if (was[y * w + x]) continue;
            int c[4] = { 0, 0, 0, 0 }, n = 0; const int parts = there ? 4 : 3;
            for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {
                int u = x + i, q = y + j; if (rx) u &= w - 1; if (ry) q &= h - 1;
                if (u < 0 || u >= w || q < 0 || q >= h || !was[q * w + u]) continue;
                const uint8_t *const s = t + 4 * (q * w + u); for (int k = 0; k < parts; k++) c[k] += s[k]; n++;
            }
            if (!n) { any = true; continue; }
            for (int k = 0; k < parts; k++) p[4 * (y * w + x) + k] = (uint8_t)(c[k] / n);
            seen[y * w + x] = true;
        }
        if (!any) break;
    }
}
static uint32_t rgba(const Tmu *t, uint32_t f, uint32_t at)              /* a texel, R first in memory */
{
    uint32_t c;
    if (f < 8) c = t->look[0][t->ram[at & (V_TEXMEM - 1)]];
    else {
        const uint8_t *const p = t->ram + (at & (V_TEXMEM - 2)); const uint32_t v = p[0] | (uint32_t)p[1] << 8;
        #define X5(x) (((x) & 31) << 3 | ((x) >> 2 & 7))
        c = f == 10 ? 0xff000000u | X5(v >> 11) << 16 | ((v >> 5 & 63) << 2 | (v >> 9 & 3)) << 8 | X5(v) : f == 11 ? (v >> 15 ? 0xff000000u : 0) | X5(v >> 10) << 16 | X5(v >> 5) << 8 | X5(v)
          : f == 12 ? (v >> 12) * 0x11000000u | (v >> 8 & 15) * 0x110000 | (v >> 4 & 15) * 0x1100 | (v & 15) * 0x11 : (t->look[0][v & 255] & 0xffffff) | (v >> 8) << 24;
    }
    return (c & 0xff00ff00u) | (c >> 16 & 255) | (c & 255) << 16;
}
static void make(Tex *x, const Tmu *t, const Look *l)
{
    static uint8_t p[2][256 * 256 * 4], m[2][256 * 256 * 4]; const uint32_t f = t->mode >> 8 & 15; int lo = t->lodmin >> 8, hi = t->lodmax >> 8, w = 1, h = 1; uint32_t bytes = 0;
    if (lo > 8) lo = 8;
    if (hi < lo) hi = lo;
    if (hi > 8) hi = 8;
    if (!x->id) glGenTextures(1, &x->id);
    if (l->holes == 5 && !x->there) glGenTextures(1, &x->there);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    const GLuint both[2] = { x->id, x->there }; const int sheets = l->holes == 5 ? 2 : 1;
    #define PUT(at) for (int i = 0; i < sheets; i++) { glBindTexture(GL_TEXTURE_2D, both[i]); glTexImage2D(GL_TEXTURE_2D, n, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, i ? m[at] : p[at]); }
    int n = 0;
    for (int k = lo; k <= hi; k++, n++) {
        w = (int)(t->wmask >> k) + 1; h = (int)(t->hmask >> k) + 1;
        if (k == lo) { x->w = w << lo; x->h = h << lo; }
        uint32_t *const to = (uint32_t *)p[0];
        for (int y = 0; y < h; y++) for (int i = 0; i < w; i++) to[y * w + i] = rgba(t, f, t->start[k] + (uint32_t)((y * w + i) << (f >= 8)));
        if (k == lo) bytes = (uint32_t)(w * h) << (f >= 8);
        if (l->holes == 2 || l->holes == 3) { const uint32_t key = (l->key & 0xff00) | (l->key >> 16 & 255) | (l->key & 255) << 16; for (int i = 0; i < w * h; i++) if ((to[i] & 0xffffff) == key) to[i] = key; }
        if (l->holes == 5) { const uint32_t key = (l->key & 0xff00) | (l->key >> 16 & 255) | (l->key & 255) << 16; for (int i = 0; i < w * h; i++) ((uint32_t *)m[0])[i] = (to[i] & 0xffffff) == key ? 0 : 0xffffffffu; }
        if (l->holes >= 2) fill_holes(p[0], w, h, !(l->mode & 0x40), !(l->mode & 0x80), l->holes == 5 ? m[0] : NULL);
        PUT(0)
    }
    if (l->fine) for (int s = 0; w > 1 || h > 1; n++, s ^= 1) { halve(p[s ^ 1], p[s], w, h, l->holes >= 2 && l->holes < 5); if (sheets == 2) halve(m[s ^ 1], m[s], w, h, false); if (w > 1) w /= 2; if (h > 1) h /= 2; PUT(s ^ 1) }
    for (int i = 0; i < sheets; i++) {
        glBindTexture(GL_TEXTURE_2D, both[i]);
        glTexParameteri(GL_TEXTURE_2D, 0x813D /* max level */, n - 1);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, n == 1 ? GL_LINEAR : l->fine ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR_MIPMAP_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, l->mode & 0x40 ? GL_CLAMP_TO_EDGE : GL_REPEAT); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, l->mode & 0x80 ? GL_CLAMP_TO_EDGE : GL_REPEAT);
    }
    x->fine = l->fine; x->aniso = 1; x->bytes = bytes; made++;
}
static uint32_t last_write(const Look *l, uint32_t bytes) { uint32_t m = 0; for (uint32_t p = l->start >> PAGE; p <= (l->start + bytes - 1) >> PAGE; p++) { const uint32_t c = page_at[l->board][l->unit][p & (PAGES - 1)]; if (c > m) m = c; } return m; }
static Tex *texture(Voodoo *v, int unit, int holes)
{
    static struct { uint32_t change, texels, key; uint64_t pal; int holes, fine; Tex *t; } now[2][2];
    Tmu *const t = &v->tmu[unit]; const bool fine = rgl_filter && t->mode & 6; const uint32_t f = t->mode >> 8 & 15, key = holes ? v->reg[V_CHROMAKEY] & 0xffffff : 0;
    if (t->dirty) { vtex_look(v, t); now[v->board][unit].pal = 0; }
    if (now[v->board][unit].t && now[v->board][unit].change == t->change && now[v->board][unit].texels == v->texels && now[v->board][unit].holes == holes && now[v->board][unit].fine == fine && now[v->board][unit].key == key) return now[v->board][unit].t;
    uint64_t pal = now[v->board][unit].pal;
    if (now[v->board][unit].change != t->change || !pal) { pal = 1; if (f < 8 || f == 9 || f == 14) { pal = 0xcbf29ce484222325ull; for (int i = 0; i < 256; i++) pal = (pal ^ t->look[0][i]) * 0x9e3779b97f4a7c15ull, pal ^= pal >> 29; pal |= 1; } }
    int lo = t->lodmin >> 8; if (lo > 8) lo = 8;
    const Look l = { t->start[lo], t->mode & 0xfc7, t->lod & 0x7fffff, holes >= 2 ? key : 0, pal, (uint8_t)v->board, (uint8_t)unit, (uint8_t)holes, fine, 0 };
    uint64_t h = l.start * 0x9e3779b97f4a7c15ull ^ l.pal ^ l.mode * 0x100000001b3ull ^ (uint64_t)l.lod << 20 ^ (uint64_t)l.board << 7; h ^= h >> 31;
    Tex **b = &bucket[(h ^ h >> 15) % BUCKETS], *x = *b;
    /* one drawn before keeps its look until it is not needed any more: the lists may still hold it */
    while (x && (memcmp(&x->l, &l, sizeof l) || x->stamp == 0 || last_write(&l, x->bytes) > x->stamp)) { if (!memcmp(&x->l, &l, sizeof l)) x->stamp = 0; x = x->next; }
    if (!x) { x = calloc(1, sizeof *x); if (!x) return NULL; x->l = l; x->next = *b; *b = x; ntex++; x->stamp = ++clock_; const uint64_t from = tick(); make(x, t, &l); spent(RGL_TEXTURES, from); rgl_made++; }
    x->used = nwk_frames;
    now[v->board][unit].change = t->change; now[v->board][unit].texels = v->texels; now[v->board][unit].holes = holes; now[v->board][unit].fine = fine; now[v->board][unit].key = key; now[v->board][unit].pal = pal; now[v->board][unit].t = x;
    return x;
}
static void far_gone(const Tex *t);
static void sweep(void)                        /* those not used for some seconds go */
{
    static int at;
    for (int n = 0; n < 32; n++, at = (at + 1) % BUCKETS) for (Tex **p = &bucket[at]; *p; ) { Tex *const x = *p; if (nwk_frames - x->used < KEEP || nwk_frames < x->used) { p = &x->next; continue; } far_gone(x); *p = x->next; glDeleteTextures(1, &x->id); if (x->there) glDeleteTextures(1, &x->there); free(x); ntex--; }
}

/* ---- the lists ------------------------------------------------------------------------------------------------------------------------------------- */
typedef struct { float x, y, w, u, v, q, c[4], box[4]; } Gv;          /* box: the texels a flat shape may show, from middle to middle */
typedef struct { uint32_t cp, fz, am, fm, za, c0, c1, key, cx, cy; int holes, tex, model; uint32_t fogc; int fog; bool pale, flat, small, cabin; Tex *t; } State;          /* pale: scenery, that fades with the distance; small: a view smaller than the screen; cabin: the inside of the car */
typedef struct { State s; int first, n, kind; } Batch;                 /* kind 0 triangles, 1 a fill */
typedef struct { Batch *b; Gv *v; GLfloat (*fog)[64][2]; int nb, nv, nf, rb, rv, rf; uint32_t fogs; bool ready, scene; int far_b, far_n; } List;         /* scene: something in three dimensions is in it; far_b: before which batch the kept scenery belongs, -1 none; far_n: its batches */
static List list[2][2]; static int now[2];     /* of each board: the one being made, the last whole one */
static List middle; static bool between;       /* a picture between two (between.h) */
static List *making(const Voodoo *v) { return between ? &middle : &list[v->board][now[v->board]]; }

static void *room(void *p, int n, int *r, size_t size) { if (n < *r) return p; const int want = 2 * *r + 1024 + n; void *const q = realloc(p, (size_t)want * size); if (!q) { fprintf(stderr, "[GL] no memory\n"); exit(1); } *r = want; return q; }
static State state(Voodoo *v, List *l)
{
    const uint32_t *const R = v->reg; State s; memset(&s, 0, sizeof s);
    s.cp = R[V_FBZCP]; s.fz = R[V_FBZMODE] & 0x1a06fe; s.am = R[V_ALPHAMODE]; s.fm = R[V_FOGMODE] & 0x3f; s.cx = R[V_CLIPX]; s.cy = R[V_CLIPY];
    if (R[V_FBZMODE] >> 16 & 1) s.za = R[V_ZACOLOR] & 0xffff;
    s.c0 = R[V_COLOR0]; s.c1 = R[V_COLOR1]; s.fogc = s.fm & 1 ? R[V_FOGCOLOR] : 0;
    if (!(R[V_FBZMODE] & 1)) { s.cx = v->row; s.cy = 400; }
    if (game == &games[THRILLD]) {             /* the inside of each car, by the numbers of its models */
        static const uint16_t in[] = { 0x2c9, 0x2ca, 0x2f5, 0x2f6, 0x325, 0x326, 0x357, 0x358, 0x380, 0x38a, 0x3b5, 0x3e0 };
        for (unsigned i = 0; i < sizeof in / sizeof *in; i++) if (nwk_model == in[i]) { s.cabin = true; s.model = nwk_model; }
    }
    s.small = s.cx >> 16 & 1023 || (s.cx & 1023) < 512;
    if (s.fm & 1) {
        if (!l->nf || l->fogs != v->fogs) { l->fog = room(l->fog, l->nf, &l->rf, sizeof *l->fog); for (int i = 0; i < 64; i++) { l->fog[l->nf][i][0] = v->fog[i]; l->fog[l->nf][i][1] = v->fogdelta[i]; } l->fogs = v->fogs; l->nf++; }
        s.fog = l->nf - 1;
    }
    return s;
}
/* A small view, a mirror, a car to choose, on a wider screen: it keeps its shape, as the tilemap round it does. Thrill Drive's mirror is a little off its frame */
static float small_x(const State *s, float x) { return 256 + (x - 256 - (game == &games[THRILLD] && s->cx == (128u << 16 | 384) ? 3 : 0)) / wide_k; }
/* On a wider screen. The SHARC draws its views as wide as they are shown (board.c); what the program gives in points of the screen, the map, the needles, comes
 * here for the 4:3 picture: it is narrowed to its own shape, in the middle, and during a race moved to the edge it is near to, as the panels of the tilemap are
 * (layer()). Such figures have a depth of their own, one for all */
static uint32_t race_at[2];                    /* when each board last drew the figures of a race */
bool render_race(void) { const uint32_t n = game == &games[THRILLD] ? 10 : 60; return nwk_frames > 60 && (nwk_frames - race_at[0] < n || nwk_frames - race_at[1] < n); }
static bool edges(void) { return wide_edges && wide_k > 1 && render_race(); }
static void place(Voodoo *v, List *l, Gv *g, const State *s)
{
    const bool drive = game == &games[THRILLD]; float lo = 1e9f, hi = -1e9f;
    const bool figure = drive ? g[0].w == 0.08f || fabsf(g[0].w - 0.04f) < 1e-5f : g[0].w >= 0.99f, panel = drive && !figure && (s->fz >> 5 & 7) == 7 && (g[0].y < 70 || g[0].y > 320);       /* Thrill Drive's boxes and dial come through a view: they are narrow already */
    if (!figure && !panel) return;
    if (panel) {                               /* four triangles over the whole screen, a fade: no panel is as high */
        float top = 1e9f, end = -1e9f;
        for (int i = 0; i < 3; i++) { if (g[i].y < top) top = g[i].y; if (g[i].y > end) end = g[i].y; }
        if (end - top > 300) return;
    }
    /* Thrill Drive draws its results with such figures too: only the rev counter's needle says that it is a race */
    if (figure && (drive ? g[0].y > 330 && g[1].y > 330 && g[2].y > 330 && g[0].x < 100 : g[0].w > 1.1f)) race_at[v->board] = nwk_frames;      /* a rev counter's needle, a car on the map */
    if (wide_k == 1) return;
    if (panel) for (int i = 0; i < 3; i++) g[i].x = 256 + (g[i].x - 256) * wide_k;
    for (int i = 0; i < 3; i++) { if (g[i].x < lo) lo = g[i].x; if (g[i].x > hi) hi = g[i].x; }
    if (lo <= 0 && hi >= 512) { if (!s->t || l->scene) return; }          /* over the whole screen: it stays so, but for a picture with nothing behind it */
    else if (edges()) { const float by = hi <= 170 ? 256 * (1 - wide_k) : lo >= 342 ? 256 * (wide_k - 1) : 0; for (int i = 0; i < 3; i++) g[i].x += by; }
    for (int i = 0; i < 3; i++) g[i].x = 256 + (g[i].x - 256) / wide_k;
}
static int alpha_at(uint32_t cp, uint32_t c0, uint32_t ta)               /* what a texture's alpha becomes */
{
    const uint32_t n = cp >> 2 & 3, f = cp >> 19 & 7, a = n == 1 ? ta : 255, l = cp >> 5 & 3 ? c0 : 255; uint32_t k = f == 1 || f == 3 ? l : f == 2 ? a : f == 4 ? ta : 0;
    if (!(cp >> 22 & 1)) k ^= 255;
    int r = ((int)(cp >> 17 & 1 ? 0 : a) - (int)(cp >> 18 & 1 ? l : 0)) * (int)(k + 1) / 256 + (int)(cp >> 23 & 3 ? l : 0); r = r < 0 ? 0 : r > 255 ? 255 : r;
    return cp >> 25 & 1 ? 255 - r : r;
}

/* ---- Thrill Drive's far scenery ------------------------------------------------------------------------------------------------------------------- */
/* What the SHARC makes of a far piece hardly changes from one picture to the next, but costs it as much each time. So the triangles it has made are kept, taken
 * back from the screen into the course's space, and shown again from the camera of each later picture. A piece is made anew when the camera has come nearer or
 * looks at it from another side, and every few seconds */
typedef struct { State s; int first, n; } FarPart;
typedef struct { FarPart *part; Gv *v; int np, nv, rp, rv; float to[3], size; uint32_t at; bool any, part_of; } FarKept;       /* part_of: some of it was perhaps beside the picture, and is missing */
static FarKept far_kept[FAR_MOST], far_new; static FarList far_now; static int far_piece = -1, far_filter; static bool far_whole, far_begun; static State far_onto;
enum { FAR_AGE = 420 };                        /* frames */
void far_forget(void) { for (int i = 0; i < FAR_MOST; i++) far_kept[i].any = false; far_piece = -1; }
static void far_gone(const Tex *t) { for (int i = 0; i < FAR_MOST; i++) if (far_kept[i].any) for (int k = 0; k < far_kept[i].np; k++) if (far_kept[i].part[k].s.t == t) far_kept[i].any = false; }
float far_staleness(int i, const float to[3], float size)
{
    const FarKept *const k = i < FAR_MOST ? &far_kept[i] : NULL;
    if (!k || !k->any || far_filter != rgl_look) return -1;
    for (int p = 0; p < k->np; p++) if (k->part[p].s.t && !k->part[p].s.t->stamp) return -1;       /* its textures have changed in the board's memory */
    const float side = 1 - (to[0] * k->to[0] + to[1] * k->to[1] + to[2] * k->to[2]), near_ = size / k->size, age = (float)(nwk_frames - k->at) / (k->part_of ? FAR_AGE / 14 : FAR_AGE);
    const float a = side / 0.0035f, b = near_ > 1 ? (near_ - 1) / 0.35f : (1 / near_ - 1) / 1.5f;               /* 5 degrees; a third larger */
    return a > b ? a > age ? a : age : b > age ? b : age;
}
static int far_way(const State *s);
static void far_take(const State *s, const Gv *g)      /* a triangle of the piece the SHARC is at */
{
    FarKept *const k = &far_new; const FarView *const e = &far_now.v; int32_t o[3]; far_place(far_now.sent[far_piece], o);
    if (!k->np || memcmp(&k->part[k->np - 1].s, s, sizeof *s)) { k->part = room(k->part, k->np, &k->rp, sizeof *k->part); k->part[k->np++] = (FarPart){ *s, k->nv, 0 }; }
    k->v = room(k->v, k->nv + 3, &k->rv, sizeof *k->v);
    for (int i = 0; i < 3; i++) {
        Gv *const p = &k->v[k->nv++]; *p = g[i];
        if (s->small || far_way(s) && ((s->cp & 3) != 1 || far_way(s) == 1 && s->c0) || g[i].x < 0.6f || g[i].x > 511.4f || g[i].y < 16.6f || g[i].y > 399.4f || g[i].w <= 0) far_whole = false;              /* cut at the picture's edge */
        const float z = 4 / g[i].w, x = (g[i].x - nwk_view_at[0]) / nwk_view_at[2] * z, y = (nwk_view_at[1] - g[i].y) / nwk_view_at[3] * z;
        for (int j = 0; j < 3; j++) (&p->x)[j] = (float)(e->at[j] - o[j]) + x * e->side[j] + y * e->up[j] + z * e->ahead[j];
        p->u /= g[i].w; p->v /= g[i].w; p->q /= g[i].w;
    }
    k->part[k->np - 1].n += 3;
}
static void far_done(void)                     /* and that was all of it */
{
    if (far_piece < 0) return;
    const int id = far_now.sent[far_piece]; FarKept *const k = &far_kept[id];
    if (far_whole && id < FAR_MOST) {
        const FarKept old = *k; int32_t o[3]; float l = 0, d = 0; far_place(id, o);
        *k = far_new; far_new = old; k->any = true; k->at = nwk_frames - (uint32_t)(id * 7 % 90);            /* not all of them again at once */
        for (int j = 0; j < 3; j++) { k->to[j] = (float)(far_now.v.at[j] - o[j]); l += k->to[j] * k->to[j]; d -= k->to[j] * far_now.v.ahead[j]; }
        l = sqrtf(l) + 1; for (int j = 0; j < 3; j++) k->to[j] /= l;
        float x = 0; for (int j = 0; j < 3; j++) x -= k->to[j] * l * far_now.v.side[j];
        k->size = far_radius(id) / (d + 1); k->part_of = !k->np || d < 1 || (fabsf(x) + far_radius(id)) * nwk_view_at[2] > d * 256;
    }
    far_new.np = far_new.nv = 0; far_piece = -1;
}
typedef struct { const FarPart *f; int first, shift; bool blend; float d; } FarPut;
static int far_order(const void *a, const void *b)     /* what is alike together, so that it is drawn at once; what one sees through last, and the farthest of it first */
{
    const FarPut *const x = a, *const y = b;
    if (x->blend != y->blend) return x->blend - y->blend;
    if (x->blend) return x->d > y->d ? -1 : x->d < y->d;
    if (x->f->s.t != y->f->s.t) return x->f->s.t < y->f->s.t ? -1 : 1;
    return memcmp(&x->f->s, &y->f->s, offsetof(State, fogc));
}
static bool far_alike(const State *a, const State *b) { return a->t == b->t && !memcmp(a, b, offsetof(State, fogc)); }
static void far_show(List *l, const FarView *e)
{
    static Gv *v; static int rv; static FarPut *put; static int rp; int nv = 0, np = 0;
    const float mx = nwk_view_at[0], my = nwk_view_at[1], fx = nwk_view_at[2], fy = nwk_view_at[3]; const State onto = far_onto; l->far_b = l->nb; l->far_n = 0;
    for (int i = 0; i < far_now.nkept; i++) {
        const FarKept *const k = &far_kept[far_now.kept[i]]; if (!k->any) continue;
        int32_t o[3]; far_place(far_now.kept[i], o); const float c[3] = { (float)(o[0] - e->at[0]), (float)(o[1] - e->at[1]), (float)(o[2] - e->at[2]) };
        v = room(v, nv + k->nv, &rv, sizeof *v); Gv *const to = v + nv; bool behind = false;
        for (int j = 0; j < k->nv; j++) {
            const Gv *const f = &k->v[j]; Gv *const p = &to[j]; *p = *f;
            const float x = f->x + c[0], y = f->y + c[1], z = f->w + c[2], a = x * e->ahead[0] + y * e->ahead[1] + z * e->ahead[2];
            if (a < 50) { behind = true; break; }
            p->w = 4 / a; p->x = mx + fx * (x * e->side[0] + y * e->side[1] + z * e->side[2]) / a; p->y = my - fy * (x * e->up[0] + y * e->up[1] + z * e->up[2]) / a;
            if (onto.small) p->x = small_x(&onto, p->x);
            p->u = f->u * p->w; p->v = f->v * p->w; p->q = f->q * p->w;
        }
        if (behind) continue;
        put = room(put, np + k->np, &rp, sizeof *put);
        for (int p = 0; p < k->np; p++) { const State *const s = &k->part[p].s; put[np++] = (FarPut){ &k->part[p], nv + k->part[p].first, 0, s->am >> 4 & 1 && !((s->am >> 8 & 15) == 4 && !(s->am >> 12 & 15)), 1 / to->w }; if (s->t) s->t->used = nwk_frames; }
        nv += k->nv;
    }
    qsort(put, (size_t)np, sizeof *put, far_order);
    l->v = room(l->v, l->nv + nv, &l->rv, sizeof *l->v);
    for (int i = 0; i < np; i++) {
        const FarPart *const f = put[i].f;
        State want = f->s; want.cx = onto.cx; want.cy = onto.cy; want.small = onto.small;
        if (!l->far_n || !far_alike(&l->b[l->nb - 1].s, &want)) { l->b = room(l->b, l->nb, &l->rb, sizeof *l->b); l->b[l->nb++] = (Batch){ want, l->nv, 0, 0 }; l->far_n++; }
        memcpy(l->v + l->nv, v + put[i].first, (size_t)f->n * sizeof *v); l->nv += f->n; l->b[l->nb - 1].n += f->n;
    }
}
/* The fog may have changed since, and there is lightning: for some moments a colour is added to all that is solid (color0) while its own light goes down, and at its
 * height nothing is left of the textures (color1 instead). What is kept gets all this from what the SHARC draws after it, by the two ways in which its shapes are coloured */
static int far_way(const State *s) { return (s->cp & ~3u) == 0xc006c14 ? 1 : (s->cp & ~3u) == 0xc002c14 ? 2 : 0; }
static void far_light(List *l)
{
    if (l->far_b < 0) return;
    const State *fog = NULL, *way[3] = { NULL }; const int end = l->far_b + l->far_n; const bool small = l->far_n && l->b[l->far_b].s.small;
    for (int i = end; i < l->nb && !(fog && way[1] && way[2]); i++) {
        const State *const s = &l->b[i].s; if (l->b[i].kind || s->flat || s->cabin || s->small != small) continue;
        if (!fog && s->fm & 1) fog = s;
        if (far_way(s) && !way[far_way(s)]) way[far_way(s)] = s;
    }
    for (int k = l->far_b; k < end; k++) {
        State *const s = &l->b[k].s; const State *const w = way[far_way(s)];
        if (!fog) s->fm &= ~1u; else if (s->fm & 1) { s->fog = fog->fog; s->fogc = fog->fogc; }
        if (!far_way(s) || !w) continue;
        s->cp = w->cp; s->c0 = w->c0; s->c1 = w->c1;
        if (far_way(s) == 1 && s->c0) { const float light = 1 - (float)(s->c0 >> 16 & 255) / 116; for (int i = l->b[k].first; i < l->b[k].first + l->b[k].n; i++) l->v[i].c[3] *= light > 0 ? light : 0; }
    }
    l->far_b = -1;
}
/* The camera as the SHARC has it: from behind the car it leans with the car, which the 403 does not keep, and in a picture between two it is half way */
static bool far_look_from(FarView *e)
{
    const float *const m = nwk_view + 3; float like = 0, *const row[3] = { e->side, e->up, e->ahead }; double at[3] = { 0, 0, 0 };
    for (int i = 0; i < 3; i++) like -= m[3 * i + 2] * e->ahead[i];
    if (!(like > 0.9f && like < 1.1f)) return false;
    for (int r = 0; r < 3; r++) for (int i = 0; i < 3; i++) { const float v = m[3 * i + r]; at[i] -= (double)v * nwk_view[r]; row[r][i] = r == 2 ? -v : v; }
    for (int i = 0; i < 3; i++) if (fabs(at[i] - e->at[i]) > 5000) return false;
    for (int i = 0; i < 3; i++) e->at[i] = (int32_t)lrint(at[i]);
    return true;
}
static void far_step(int what, bool in_between)
{
    if (what == FAR_LIST) {
        far_begun = false;
        if (in_between) return;
        far_done(); far_now = far_making; far_making.any = false;
        if (far_filter != rgl_look) { far_forget(); far_filter = rgl_look; }
        return;
    }
    if (!far_now.any) return;
    if (what == FAR_HERE) { FarView v = far_now.v; if (!far_look_from(&v)) { far_now.any = in_between && far_now.any; } else { List *const l = in_between ? &middle : &list[0][now[0]]; far_begun = true; far_onto = state(nwk_voodoo(0), l); if (!in_between) far_now.v = v; far_show(l, &v); } return; }
    if (in_between) return;
    far_done();
    if (what >= 0 && what < far_now.nsent) { far_piece = what; far_whole = true; }
}
static void s_triangle(Voodoo *v)
{
    List *const l = making(v);
    if ((v->reg[V_FBZMODE] >> 14 & 3) != 1 || l->nv > 600000) return;
    State s = state(v, l); const Tmu *t = NULL; Tex *x = NULL;
    if (s.cp >> 27 & 1) {
        const uint32_t m = v->tmu[0].mode; const int unit = m >> 12 & 1 && !(m >> 23 & 7) && m >> 21 & 1 ? 0 : 1;      /* these games let one unit do all, the other passes it on */
        const uint32_t f = v->tmu[unit].mode >> 8 & 15; const bool alpha = f == 2 || f == 4 || f >= 8 && f != 10 && f != 13, seen = s.am & 1 && (s.am >> 1 & 7) != 7 || s.am >> 4 & 1;
        t = &v->tmu[unit];
        /* 4: only a texture's own alpha; 5: it has both, and what has no alpha of its own is seen all the same: a car's windows */
        const bool glass = alpha && alpha_at(s.cp, s.c0 >> 24, 0) > 0;
        s.holes = s.fz >> 1 & 1 && (s.cp & 3) == 1 ? !rgl_filter ? 1 : !alpha ? 2 : glass ? 5 : 3 : rgl_filter && alpha && seen && !glass ? 4 : 0;
        x = texture(v, unit, s.holes);
        s.key = s.holes ? v->reg[V_CHROMAKEY] & 0xffffff : 0; s.tex = 1 | (t->mode & 1) << 1 | (t->mode & 6 ? 0 : 4); s.t = x;
        s.flat = !t->dx.w && !t->dy.w;
    } else s.flat = !v->wdx && !v->wdy;
    const int32_t X[3] = { v->ax, v->bx, v->cx }, Y[3] = { v->ay, v->by, v->cy };
    s.pale = far_begun && !v->board && !s.flat;
    if (!l->nb || l->b[l->nb - 1].kind || memcmp(&l->b[l->nb - 1].s, &s, sizeof s)) { l->b = room(l->b, l->nb, &l->rb, sizeof *l->b); l->b[l->nb++] = (Batch){ s, l->nv, 0, 0 }; }
    l->v = room(l->v, l->nv + 3, &l->rv, sizeof *l->v);
    Gv *const g = l->v + l->nv;
    for (int i = 0; i < 3; i++) {
        /* how far from the first corner's centre: in 1/16 */
        const double dx = (X[i] - (v->ax & ~15) - 8) / 16.0, dy = (Y[i] - (v->ay & ~15) - 8) / 16.0;
        Gv *const p = &g[i]; memset(p, 0, sizeof *p);
        p->x = X[i] / 16.0f; p->y = s.fz >> 17 & 1 ? (float)(v->yorigin + 1) - Y[i] / 16.0f : Y[i] / 16.0f;
        p->w = (float)(((double)v->w + dx * (double)v->wdx + dy * (double)v->wdy) / 4294967296.0);
        for (int k = 0; k < 4; k++) p->c[k] = (float)((v->c[k] + dx * v->cdx[k] + dy * v->cdy[k]) / 4096.0);
        if (t) {
            p->u = (float)(((double)t->at.s + dx * (double)t->dx.s + dy * (double)t->dy.s) / 4294967296.0); p->v = (float)(((double)t->at.t + dx * (double)t->dx.t + dy * (double)t->dy.t) / 4294967296.0);
            p->q = (float)(((double)t->at.w + dx * (double)t->dx.w + dy * (double)t->dy.w) / 4294967296.0);
        }
        p->box[0] = p->box[1] = -1e9f; p->box[2] = p->box[3] = 1e9f;
    }
    /* A letter, a piece of a panel: half of a flat rectangle cut out of a page of them. Enlarged, its edges would show a little of the neighbours on the page */
    if (t && s.flat && g[0].q > 0) {
        const float q = s.tex & 2 ? g[0].q : 1; float a[2] = { 1e9f, 1e9f }, b[2] = { -1e9f, -1e9f }; int level[2] = { 0, 0 };
        for (int i = 0; i < 3; i++) { const float w[2] = { g[i].u / q, g[i].v / q }; const int j = (i + 1) % 3; level[0] += X[i] == X[j]; level[1] += Y[i] == Y[j]; for (int k = 0; k < 2; k++) { if (w[k] < a[k]) a[k] = w[k]; if (w[k] > b[k]) b[k] = w[k]; } }
        const float one = (float)(1 << (t->lodmin >> 8));               /* a texel of the size in use, in those of the largest */
        if (level[0] && level[1] && b[0] - a[0] >= 2 * one && b[1] - a[1] >= 2 * one) for (int i = 0; i < 3; i++) for (int k = 0; k < 2; k++) {
            g[i].box[k] = (floorf(a[k] / one + 0.05f) + 0.5f) * one; g[i].box[k + 2] = (ceilf(b[k] / one - 0.05f) - 0.5f) * one;
        }
    }
    if (s.small) for (int i = 0; i < 3; i++) g[i].x = small_x(&s, g[i].x);
    if (!s.flat) l->scene = true; else if (!s.small) place(v, l, g, &s);
    if (far_piece >= 0 && !between && !v->board && !s.flat) far_take(&s, g);
    l->nv += 3; l->b[l->nb - 1].n += 3;
}
static void s_fill(Voodoo *v)
{
    List *const l = making(v);
    if ((v->reg[V_FBZMODE] >> 14 & 3) != 1) return;
    const State s = state(v, l);
    l->b = room(l->b, l->nb, &l->rb, sizeof *l->b); l->b[l->nb++] = (Batch){ s, 0, 0, 1 }; l->b[l->nb - 1].s.za = v->reg[V_ZACOLOR];
}

/* ---- drawing ---------------------------------------------------------------------------------------------------------------------------------------- */
static int want_samples(void) { const int n = rgl_aa < AA_MSAA2 ? 0 : 2 << (rgl_aa - AA_MSAA2); return n > rgl_max_samples ? (rgl_max_samples > 1 ? rgl_max_samples : 0) : n; }
static void play(int board, const List *l);
static void targets(void)
{
    enum { RB = 0x8D41 };
    if (cw == want_w && ch == want_h && samples == want_samples()) return;
    if (cw) { glDeleteTextures(4, color); if (samples) pDeleteRenderbuffers(2, many); else glDeleteTextures(1, &depth); }
    cw = want_w; ch = want_h; samples = want_samples();
    fprintf(stderr, "[GL] picture %d x %d, %d samples a pixel\n", cw, ch, samples ? samples : 1);
    for (int i = 0; i < 4; i++) if (i != WORK || !samples) color[i] = rgl_texture(GL_RGBA8, cw, ch, GL_RGBA, GL_UNSIGNED_BYTE, GL_LINEAR); else color[i] = 0;
    if (!samples) depth = rgl_texture(DEPTH32F_S8, cw, ch, DEPTH_STENCIL, FLOAT_S8, GL_NEAREST);
    else {
        pGenRenderbuffers(2, many);
        for (int i = 0; i < 2; i++) { pBindRenderbuffer(RB, many[i]); pRenderbufferStorageMultisample(RB, samples, i ? DEPTH32F_S8 : GL_RGBA8, cw, ch); }
        pBindRenderbuffer(RB, 0);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    for (int i = 0; i < 4; i++) {
        pBindFramebuffer(FB, fbo[i]);
        if (i == WORK && samples) { pFramebufferTexture2D(FB, DEPTH_AT, GL_TEXTURE_2D, 0, 0); pFramebufferRenderbuffer(FB, COLOR0, RB, many[0]); pFramebufferRenderbuffer(FB, DEPTH_AT, RB, many[1]); }
        else { pFramebufferTexture2D(FB, COLOR0, GL_TEXTURE_2D, color[i], 0); if (i == WORK) pFramebufferTexture2D(FB, DEPTH_AT, GL_TEXTURE_2D, depth, 0); }
        if (pCheckFramebufferStatus(FB) != FB_OK) {
            fprintf(stderr, "[GL] a %dx%d picture with %d samples cannot be drawn into\n", cw, ch, samples);
            if (samples) { rgl_max_samples = samples / 2; targets(); return; }      /* the card's memory: fewer */
        }
        glViewport(0, 0, cw, ch); glDisable(GL_SCISSOR_TEST); glDepthMask(GL_TRUE); glClearDepth(1); glClearColor(0, 0, 0, i == FINAL ? 0 : 1);
        glClear(GL_COLOR_BUFFER_BIT | (i == WORK ? GL_DEPTH_BUFFER_BIT : 0));
    }
    for (int b = 0; b < 2; b++) if (list[b][now[b] ^ 1].ready) play(b, &list[b][now[b] ^ 1]);
}

static GLenum factor(uint32_t f, bool src)
{
    switch (f) { case 1: return GL_SRC_ALPHA; case 2: return src ? GL_DST_COLOR : GL_SRC_COLOR; case 4: return GL_ONE; case 5: return GL_ONE_MINUS_SRC_ALPHA; case 6: return src ? GL_ONE_MINUS_DST_COLOR : GL_ONE_MINUS_SRC_COLOR; case 3: return GL_ONE; case 15: return src ? GL_ZERO : GL_SRC_COLOR; }
    return GL_ZERO;                            /* 3 and 7, the picture's alpha: there is none, it counts as 1 */
}
enum { VERTICES = 0x8892, STREAM = 0x88E0 };
static GLuint corners;                         /* the corners of the list that is drawn, on the card: sent once, not with every shape */
static void set_up(void)
{
    pBindFramebuffer(FB, fbo[WORK]); glViewport(0, 0, cw, ch); pUseProgram(prog); pActiveTexture(TEX0);
    pBindBuffer(VERTICES, corners);
    #define AT(i, n, f) pEnableVertexAttribArray(i); pVertexAttribPointer(i, n, GL_FLOAT, GL_FALSE, sizeof(Gv), (const void *)offsetof(Gv, f));
    AT(0, 3, x) AT(1, 3, u) AT(2, 4, c) AT(3, 4, box)
    #undef AT
    glEnable(GL_DEPTH_TEST); glEnable(GL_SCISSOR_TEST); glDisable(GL_CULL_FACE); glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
}
static void set_down(void)
{
    for (int i = 0; i < 4; i++) pDisableVertexAttribArray(i);
    pBindBuffer(VERTICES, 0); pUseProgram(0); glDisable(A2C); glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE); glDisable(GL_DEPTH_TEST); glDisable(GL_SCISSOR_TEST); glDisable(GL_BLEND); glDepthMask(GL_TRUE); glBindTexture(GL_TEXTURE_2D, 0);
}
static void blit(GLuint from, GLuint to, int x0, int y0, int x1, int y1)
{
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > cw) x1 = cw; if (y1 > ch) y1 = ch;
    if (x1 <= x0 || y1 <= y0) return;
    const uint64_t t = tick(); pBindFramebuffer(READ_FB, from); pBindFramebuffer(DRAW_FB, to); pBlitFramebuffer(x0, y0, x1, y1, x0, y0, x1, y1, GL_COLOR_BUFFER_BIT, GL_NEAREST); spent(RGL_COPIES, t);
}
static void clip(const State *s)               /* left and right, below and above, from the origin of the shapes (400 lines up) */
{
    int x0 = (int)(s->cx >> 16 & 1023) * cw / 512, x1 = ((int)(s->cx & 1023) * cw + 511) / 512, y0 = (int)(s->cy >> 16 & 1023), y1 = (int)(s->cy & 1023);
    if (s->small) { x0 = (int)lroundf(small_x(s, (float)(s->cx >> 16 & 1023)) * (float)cw / 512); x1 = (int)lroundf(small_x(s, (float)(s->cx & 1023)) * (float)cw / 512); }
    if (!(s->fz >> 17 & 1)) { const int t = 400 - y1; y1 = 400 - y0; y0 = t; }
    y0 = y0 * ch / 400; y1 = (y1 * ch + 399) / 400;
    glScissor(x0, y0, x1 > x0 ? x1 - x0 : 0, y1 > y0 ? y1 - y0 : 0);
}
static void rgbf(GLint u, uint32_t c) { pUniform4f(u, (float)(c >> 16 & 255), (float)(c >> 8 & 255), (float)(c & 255), (float)(c >> 24)); }
/* What the program has been told already is not told again: a picture has some five hundred batches, and most differ in one thing or two. A driver takes its time
 * for each call, and the Racing Jams make sixty such pictures a second */
static struct { GLint state[4], tex[4]; float how[2], pale[3]; uint32_t col0, col1, key, fogc; int fog; GLuint pic, there; } told; static bool told_any;
#define SAY(what, ...) { const __typeof__(told.what) x_ = { __VA_ARGS__ }; if (!told_any || memcmp(x_, told.what, sizeof x_)) { memcpy(told.what, x_, sizeof x_);
#define SAID } }
#define SAY1(what, v) if (!told_any || told.what != (v)) { told.what = (v);
static void (APIENTRY *qBegin)(GLenum, GLuint), (APIENTRY *qEnd)(GLenum), (APIENTRY *qGen)(GLsizei, GLuint *), (APIENTRY *qInt)(GLuint, GLenum, GLint *), (APIENTRY *qLong)(GLuint, GLenum, uint64_t *);
enum { ELAPSED = 0x88BF, RESULT = 0x8866, THERE = 0x8867, ASKS = 4 }; static GLuint ask[ASKS]; static bool asked[ASKS]; static int ask_at;
static bool clock_begin(void)
{
    static unsigned n; if (!qLong || ++n % 31) return false;               /* now and then: asking may hold a driver up that works in a thread of its own */
    if (asked[ask_at]) { GLint there = 0; uint64_t t = 0; qInt(ask[ask_at], THERE, &there); if (!there) return false; qLong(ask[ask_at], RESULT, &t); rgl_card_ms += (double)t / 1e6; rgl_card_n++; asked[ask_at] = false; }
    qBegin(ELAPSED, ask[ask_at]); return true;
}
static void clock_end(void) { qEnd(ELAPSED); asked[ask_at] = true; ask_at = (ask_at + 1) % ASKS; }
static void clock_find(void)
{
    if (!SDL_GL_ExtensionSupported("GL_ARB_timer_query")) return;
    *(void **)&qBegin = SDL_GL_GetProcAddress("glBeginQuery"); *(void **)&qEnd = SDL_GL_GetProcAddress("glEndQuery"); *(void **)&qGen = SDL_GL_GetProcAddress("glGenQueries"); *(void **)&qInt = SDL_GL_GetProcAddress("glGetQueryObjectiv");
    if (qBegin && qEnd && qGen && qInt) { *(void **)&qLong = SDL_GL_GetProcAddress("glGetQueryObjectui64v"); qGen(ASKS, ask); }
}
static void play_(int board, const List *l);
static void play(int board, const List *l)
{
    const uint64_t from = tick(); const bool clock = clock_begin();
    play_(board, l); rgl_plays++;
    if (clock) clock_end();
    spent(RGL_LISTS, from);
}
static void play_(int board, const List *l)
{
    static const GLenum cmp[8] = { GL_NEVER, GL_LESS, GL_EQUAL, GL_LEQUAL, GL_GREATER, GL_NOTEQUAL, GL_GEQUAL, GL_ALWAYS };
    const bool filter = rgl_aa == AA_FXAA || rgl_aa == AA_SMAA; bool scene = false, smoothed = false; float late[4] = { 1e9f, 1e9f, -1e9f, -1e9f };
    if (!corners) pGenBuffers(1, &corners);
    const uint64_t from = tick(); pBindBuffer(VERTICES, corners); pBufferData(VERTICES, (ptrdiff_t)sizeof(Gv) * (l->nv ? l->nv : 1), l->nv ? l->v : NULL, STREAM); spent(RGL_CORNERS, from); rgl_shapes += l->nb;
    set_up(); told_any = false;
    if (!l->nb || l->b[0].kind != 1) { set_down(); blit(fbo[board], fbo[WORK], 0, 0, cw, ch); set_up(); }          /* it goes on over the last one */
    for (int i = 0; i < l->nb; i++) {
        const Batch *const b = &l->b[i]; const State *const s = &b->s;
        clip(s);
        if (b->kind) {
            glDepthMask(GL_TRUE); glClearDepth((s->za & 0xffff) / 65536.0); glClearColor((s->c1 >> 16 & 255) / 255.0f, (s->c1 >> 8 & 255) / 255.0f, (s->c1 & 255) / 255.0f, 1);
            if (!i) glDisable(GL_SCISSOR_TEST);
            glClear((s->fz >> 9 & 1 ? GL_COLOR_BUFFER_BIT : 0) | (s->fz >> 10 & 1 ? GL_DEPTH_BUFFER_BIT : 0)); glEnable(GL_SCISSOR_TEST);
            continue;
        }
        if (!s->flat) scene = true;
        else if (filter && scene && !smoothed) {     /* the scene is there and something flat comes next, the writing over it: now its edges are smoothed, and only its */
            set_down(); aa_run(rgl_aa, color[WORK], cw, ch, fbo[FINAL]); blit(fbo[FINAL], fbo[WORK], 0, 0, cw, ch); set_up(); clip(s); smoothed = true; told_any = false;
        }
        if (!s->flat && smoothed) for (int k = b->first; k < b->first + b->n; k++) { const Gv *const p = &l->v[k]; if (p->x < late[0]) late[0] = p->x; if (p->y < late[1]) late[1] = p->y; if (p->x > late[2]) late[2] = p->x; if (p->y > late[3]) late[3] = p->y; }
        const bool blend = s->am >> 4 & 1; const uint32_t sf = s->am >> 8 & 15, df = s->am >> 12 & 15, af = s->am >> 1 & 7; const bool solid = !blend || sf == 4 && df == 0;
        if (solid) glDisable(GL_BLEND); else { glEnable(GL_BLEND); glBlendFunc(factor(sf, true), factor(df, false)); }
        glDepthFunc(s->fz >> 4 & 1 ? cmp[s->fz >> 5 & 7] : GL_ALWAYS); glDepthMask(s->fz >> 10 & 1);
        /* shapes cut out of a texture: the board shows a point as soon as anything of it is there; with finer textures it is cut at half, with several samples a pixel softly */
        const bool cut = s->am & 1 && (af >= 4 && af <= 6) && solid && s->tex && rgl_filter && s->holes; const float ref = (float)(s->am >> 24); const bool soft = solid && samples && (cut || s->holes == 2 || s->holes == 5);
        if (soft) glEnable(A2C); else glDisable(A2C);
        SAY(state, (GLint)s->cp, (GLint)s->fm, (GLint)s->am, s->holes == 4 ? 0 : s->holes == 5 && (solid || s->fz >> 10 & 1) ? 6 : s->holes) pUniform4i(u_state, x_[0], x_[1], x_[2], x_[3]); SAID          /* 5: a soft edge would let the sky through, when it keeps what is behind out by its depth */
        SAY(tex, s->t ? s->tex : 0, s->t ? s->t->w : 1, s->t ? s->t->h : 1, (int16_t)s->za) pUniform4i(u_tex, x_[0], x_[1], x_[2], x_[3]); SAID
        SAY(how, cut && ref < 1 ? 127.5f : ref, soft ? 2 : cut ? 1 : 0) pUniform2f(u_how, x_[0], x_[1]); SAID
        const bool pale = s->pale && far_fade[nwk_reach][1] > 0; if (pale && solid && !soft) { glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); }
        SAY(pale, pale ? 4 / far_fade[nwk_reach][0] : 0, pale ? 4 / far_fade[nwk_reach][1] : 0, pale && solid && !soft) pUniform3f(u_pale, x_[0], x_[1], x_[2]); SAID
        SAY1(col0, s->c0) rgbf(u_col0, s->c0); } SAY1(col1, s->c1) rgbf(u_col1, s->c1); } SAY1(key, s->key) rgbf(u_key, s->key); }
        if (!told_any) told.fog = -1, told.fogc = ~s->fogc;
        if (s->fm & 1) { if (told.fogc != s->fogc) rgbf(u_fogc, told.fogc = s->fogc); if (told.fog != s->fog) pUniform2fv(u_fogt, 64, l->fog[told.fog = s->fog][0]); }
        if (!told_any) told.pic = told.there = 0;
        if (s->t) {
            const int want = s->t->fine && rgl_max_aniso ? rgl_filter < rgl_max_aniso ? rgl_filter : rgl_max_aniso : 1; const bool other = s->t->aniso != want;
            if (s->holes == 5 && (told.there != s->t->there || other)) { pActiveTexture(TEX0 + 1); glBindTexture(GL_TEXTURE_2D, told.there = s->t->there); if (other) glTexParameterf(GL_TEXTURE_2D, 0x84FE, (float)want); pActiveTexture(TEX0); }
            if (told.pic != s->t->id || other) glBindTexture(GL_TEXTURE_2D, told.pic = s->t->id);
            if (other) { glTexParameterf(GL_TEXTURE_2D, 0x84FE, (float)want); s->t->aniso = want; }
        }
        told_any = true;
        glDrawArrays(GL_TRIANGLES, b->first, b->n);
        rgl_drawcalls++;
    }
    set_down();
    if (!filter) blit(fbo[WORK], fbo[board], 0, 0, cw, ch);
    else if (scene && !smoothed) aa_run(rgl_aa, color[WORK], cw, ch, fbo[board]);
    else {
        blit(fbo[WORK], fbo[board], 0, 0, cw, ch);
        /* what was drawn in three dimensions after the writing, a mirror */
        const int x0 = (int)(late[0] * cw / 512) + 1, x1 = (int)(late[2] * cw / 512) - 1, y0 = ch - ((int)(late[3] * ch / 400) - 1), y1 = ch - ((int)(late[1] * ch / 400) + 1);
        if (late[2] > late[0] && x1 - x0 >= 8 && y1 - y0 >= 8) { aa_run(rgl_aa, color[WORK], cw, ch, fbo[FINAL]); blit(fbo[FINAL], fbo[board], x0, y0, x1, y1); }
    }
    pBindFramebuffer(FB, 0);
}
/* Thrill Drive from the driver's seat: the inside of the car was made for a 4:3 picture and ends a little outside it. On a wider one it goes on from there to the
 * screen's edges: what crosses the 4:3 picture's side is cut there and drawn out, each piece (the pillar, the dashboard) along the lines its own outline has */
typedef struct { float y[2], s[2]; } Span;     /* on a side: from line to line, and how the outline goes there */
static bool crossing(const Gv *g, float e, Span *to, Gv at[2])           /* where a triangle crosses a vertical line, the upper point first */
{
    int n = 0;
    for (int i = 0; i < 3; i++) {
        const Gv *const a = &g[i], *const b = &g[(i + 1) % 3];
        if ((a->x < e) == (b->x < e) || n == 2) continue;
        const float t = (e - a->x) / (b->x - a->x); const float *const p = &a->x, *const q = &b->x; float *const o = &at[n].x;
        for (int k = 0; k < 10; k++) o[k] = p[k] + t * (q[k] - p[k]);
        memcpy(at[n].box, a->box, sizeof a->box); at[n].x = e; to->y[n] = at[n].y; to->s[n++] = (b->y - a->y) / (b->x - a->x);
    }
    if (n < 2) return false;
    if (to->y[0] > to->y[1]) { const Span o = *to; const Gv h = at[0]; *to = (Span){ { o.y[1], o.y[0] }, { o.s[1], o.s[0] } }; at[0] = at[1]; at[1] = h; }
    return true;
}
static int cut(const Gv *in, int n, float e, bool right, Gv *out)        /* what lies on one side of a vertical line */
{
    int m = 0;
    for (int i = 0; i < n; i++) {
        const Gv *const a = &in[i], *const b = &in[(i + 1) % n]; const bool ia = right ? a->x >= e : a->x <= e, ib = right ? b->x >= e : b->x <= e;
        if (ia) out[m++] = *a;
        if (ia == ib) continue;
        const float t = (e - a->x) / (b->x - a->x); const float *const p = &a->x, *const q = &b->x; float *const o = &out[m].x;
        for (int k = 0; k < 10; k++) o[k] = p[k] + t * (q[k] - p[k]);
        memcpy(out[m++].box, a->box, sizeof a->box);
    }
    return m;
}
/* The bus's pillar on the left is narrow and stands almost upright just there: it ends, and is not drawn out; the road is seen through the window beside it */
static bool ends(const State *s, const Gv *g, int d) { return s->model == 0x3e0 && !d && (g[0].y < 300 || g[1].y < 300 || g[2].y < 300); }
static void cockpit(List *l)
{
    /* The view: 0 the driver's. The program changes it at once, but the pictures it has already asked for still come from the old one */
    static uint32_t inside; static bool seated;
    if (game != &games[THRILLD] || wide_k <= 1.01f) return;
    if (!nwk_ram[0x251468] && !nwk_ram[0x251469]) inside = nwk_frames;
    if (nwk_frames - inside > 6) { seated = false; return; }
    const float e[2] = { 256 - 256 / wide_k, 256 + 256 / wide_k }, end[2] = { 0, 512 }; Span span[2][256], c; Gv at[2]; int ns[2] = { 0, 0 }, nslit[2] = { 0, 0 }; float slit[2][8][2];
    for (int i = 0; i < l->nb; i++) {
        const Batch *const b = &l->b[i];
        if (!b->kind && b->s.cabin && !b->s.small) for (int k = b->first; k < b->first + b->n; k += 3) for (int d = 0; d < 2; d++) if (ns[d] < 256 && !ends(&b->s, &l->v[k], d) && crossing(&l->v[k], e[d], &c, at)) span[d][ns[d]++] = c;
    }
    for (int d = 0; d < 2; d++) {              /* those that touch become one; then, those with only a slit between them, which is closed */
        Span *const p = span[d]; int n = ns[d];
        for (int pass = 0; pass < 2; pass++) for (int i = 0; i < n; i++) for (int k = i + 1; k < n; k++) if (p[k].y[0] <= p[i].y[1] + (pass ? 12 : 1) && p[i].y[0] <= p[k].y[1] + (pass ? 12 : 1)) {
            const bool under = p[k].y[0] > p[i].y[1];
            if ((under || p[i].y[0] > p[k].y[1]) && nslit[d] < 8) { slit[d][nslit[d]][0] = under ? p[i].y[1] : p[k].y[1]; slit[d][nslit[d]++][1] = under ? p[k].y[0] : p[i].y[0]; }
            if (p[k].y[0] < p[i].y[0]) { p[i].y[0] = p[k].y[0]; p[i].s[0] = p[k].s[0]; }
            if (p[k].y[1] > p[i].y[1]) { p[i].y[1] = p[k].y[1]; p[i].s[1] = p[k].s[1]; }
            p[k] = p[--n]; k = i;
        }
        for (int i = 0; i < n; i++) {
            const bool top = p[i].y[0] <= 17, foot = p[i].y[1] >= 399;
            for (int k = 0; k < 2; k++) p[i].s[k] = p[i].s[k] > 2 ? 2 : p[i].s[k] < -2 ? -2 : p[i].s[k];
            if (!top && !foot) p[i].s[0] = p[i].s[1] = (p[i].s[0] + p[i].s[1]) / 2;
            if (top) p[i].s[0] = 0;
            if (foot) p[i].s[1] = 0;
        }
        ns[d] = n;
    }
    /* only from the seat: at the start the camera comes in from behind, and then nothing of it reaches the picture's foot on both sides */
    bool foot[2] = { false, false }; for (int d = 0; d < 2; d++) for (int i = 0; i < ns[d]; i++) foot[d] |= span[d][i].y[1] >= 399;
    if (!ns[0] && !ns[1]) seated = false;
    if (!foot[0] || !foot[1]) { if (!seated) return; } else seated = true;       /* once in the seat, a bump may lift it a little */
    for (int i = 0; i < l->nb; i++) {
        Batch *const b = &l->b[i];
        if (b->kind || !b->s.cabin || b->s.small) continue;
        const int from = b->first, n = b->n, first = l->nv;
        for (int k = from; k < from + n; k += 3) {
            l->v = room(l->v, l->nv + 48, &l->rv, sizeof *l->v);
            Gv *const g = &l->v[k], *o = &l->v[l->nv];
            for (int j = 0; j < 3; j++) g[j].w *= 10;                 /* before everything: a wall the car scrapes along comes nearer than that at the sides */
            Gv p[8], q[8]; const int m = cut(p, cut(g, 3, ends(&b->s, g, 0) ? -1e9f : e[0], true, p), e[1], false, q);
            for (int j = 2; j < m; j++) { *o++ = q[0]; *o++ = q[j - 1]; *o++ = q[j]; }
            for (int d = 0; d < 2; d++) if (!ends(&b->s, g, d) && crossing(g, e[d], &c, at)) for (int j = 0; j < ns[d]; j++) {
                const Span *const s = &span[d][j]; Gv end_at[2]; const float by = end[d] - e[d], a = s->y[0] + s->s[0] * by; float z = s->y[1] + s->s[1] * by;
                if (c.y[0] < s->y[0] - 0.01f || c.y[1] > s->y[1] + 0.01f) continue;
                if (z < a) z = a;
                for (int h = 0; h < 2; h++) { float y = at[h].y; for (int u = 0; u < nslit[d]; u++) if (fabsf(y - slit[d][u][0]) < 0.05f) y = slit[d][u][1]; end_at[h] = at[h]; end_at[h].x = end[d]; end_at[h].y = a + (y - s->y[0]) / (s->y[1] - s->y[0] + 1e-6f) * (z - a); }
                *o++ = at[0]; *o++ = at[1]; *o++ = end_at[0]; *o++ = end_at[0]; *o++ = at[1]; *o++ = end_at[1];
                break;
            }
            l->nv = (int)(o - l->v);
        }
        b->first = first; b->n = l->nv - first;
    }
}
static bool fresh, scenes;
static void s_swap(Voodoo *v)
{
    const int b = v->board; List *const l = &list[b][now[b]];
    if (between) return;
    if (l->nb) {
        cockpit(l); far_light(l); l->ready = true; list[b][now[b] ^ 1].ready = false; now[b] ^= 1;
        targets(); play(b, l); fresh = true; scenes |= l->scene;
        List *const n = &list[b][now[b]]; n->nb = n->nv = n->nf = 0; n->scene = false; n->far_b = -1;
    }
    if (!b) sweep();
}
static bool draw_between(bool begin)
{
    between = begin;
    if (begin) { middle.nb = middle.nv = middle.nf = 0; middle.scene = false; middle.far_b = -1; return true; }
    /* most pictures begin with the whole screen cleared; Thrill Drive's in Japan with the sky, over all that was there */
    const List *const last = &list[0][now[0] ^ 1];
    if (!middle.nb || middle.b[0].kind != 1 && !(last->ready && last->nb && last->b[0].kind == middle.b[0].kind && middle.scene)) return false;
    cockpit(&middle); far_light(&middle); targets(); play(0, &middle); fresh = true; scenes |= middle.scene;
    return true;
}
static const VoodooSink sink = { s_triangle, s_fill, s_swap, s_texels };

bool rgl_init(void)
{
    if (!rgl_functions()) return false;
    prog = rgl_program(vs_text, fs_text); flat = rgl_program(vs_flat, fs_flat);
    if (!prog || !flat) return false;
#define U(n) u_##n = pGetUniformLocation(prog, #n);
    U(state) U(tex) U(col0) U(col1) U(fogc) U(key) U(fogt) U(how) U(pale)
#undef U
    u_flat_screen = pGetUniformLocation(flat, "screen"); u_part = pGetUniformLocation(flat, "part"); u_rows = pGetUniformLocation(flat, "rows");
    pUseProgram(prog); pUniform1i(pGetUniformLocation(prog, "pic"), 0); pUniform1i(pGetUniformLocation(prog, "there"), 1); pUseProgram(flat); pUniform1i(pGetUniformLocation(flat, "pic"), 0); pUseProgram(0);
    layer_tex = rgl_texture(GL_RGBA8, 512, 400, GL_RGBA, GL_UNSIGNED_BYTE, GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D, 0);
    while (glGetError()) { }
    { GLint n = 0; GLfloat a = 0; glGetIntegerv(0x8D57, &n); glGetFloatv(0x84FF, &a); while (glGetError()) { } rgl_max_samples = n > 8 ? 8 : n; rgl_max_aniso = a >= 2 ? (int)a : 0; }
    fprintf(stderr, "[GL] up to %d samples a pixel, anisotropy %d\n", rgl_max_samples, rgl_max_aniso);
    pGenFramebuffers(4, fbo);
    targets();
    pBindFramebuffer(FB, 0);
    if (glGetError()) { fprintf(stderr, "[GL] set-up error\n"); return false; }
    clock_find();
    voodoo_sink = &sink; nwk_draw_between = draw_between; if (game == &games[THRILLD]) { nwk_far = far_step; far_keeps = true; }
    return true;
}
void rgl_size(int w, int h) { h = (h * 400 + rgl_lines / 2) / rgl_lines; want_w = w < 64 ? 64 : w > 8192 ? 8192 : w; want_h = h < 50 ? 50 : h > 8192 ? 8192 : h; }
void rgl_again(void) { const int w = cw, h = ch, s = samples; targets(); if (w == cw && h == ch && s == samples) for (int b = 0; b < 2; b++) if (list[b][now[b] ^ 1].ready) play(b, &list[b][now[b] ^ 1]); }
int rgl_samples(void) { return samples; }
void rgl_begin(void) { rgl_drawcalls = 0; targets(); }
bool render_fresh(void) { const bool f = fresh; fresh = false; return f; }
bool render_scene(void) { const bool f = scenes; scenes = false; return f; }
void render_say(void) { fprintf(stderr, "[GL] %d textures, %u made, %d draw calls\n", ntex, made, rgl_drawcalls); }

/* Part of a 512x400 layer over the picture. On a wider one it stands in the middle, at its own shape */
static void part(int x0, int x1, int y0, int y1, float shift)
{
    pUniform4f(u_part, (256 + (x0 + shift - 256) / wide_k) / 512, (x1 - x0) / wide_k / 512, x0 / 512.0f, (x1 - x0) / 512.0f);
    pUniform2f(u_rows, y0 / 400.0f, y1 / 400.0f);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}
/* In a race the panels at its left and right go out to the screen's edges, in bands from line to line: up to where the left ones reach, from where the right ones
 * begin. Between them, and wherever it is wider than its place, a writing (TIME IS UP!) is whole and in the middle: a band is moved or left as one */
typedef struct { int y0, y1, l, r; } Band;
static const Band bands[3][5] = {
    { { 0, 95, 138, 350 }, { 95, 128, 0, 512 }, { 128, 208, 0, 384 }, { 208, 280, 0, 512 }, { 280, 400, 160, 356 } },
    { { 0, 95, 138, 400 }, { 95, 280, 110, 512 }, { 280, 400, 160, 356 }, { 400, 400, 0, 0 }, { 400, 400, 0, 0 } },
    { { 0, 110, 124, 400 }, { 110, 325, 0, 512 }, { 325, 400, 170, 396 }, { 400, 400, 0, 0 }, { 400, 400, 0, 0 } } };
static bool apart[5];
static bool ink(const uint32_t *p, int x0, int x1, int y0, int y1) { for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) if (p[512 * y + x] >> 24) return true; return false; }
static bool across(const uint32_t *p, int x, int y0, int y1) { if (x <= 0 || x >= 512) return false; for (int y = y0; y < y1; y++) if (p[512 * y + x - 1] >> 24 && p[512 * y + x] >> 24) return true; return false; }
static void find_apart(const uint32_t *p)
{
    const Band *const b = bands[game - games - RACINGJ];
    for (int i = 0; i < 5; i++) apart[i] = !across(p, b[i].l, b[i].y0, b[i].y1) && !across(p, b[i].r, b[i].y0, b[i].y1);
    /* Racing Jam's gymkhana: a large writing begins where its panel does, so the places the panel leaves empty tell which it is */
    if (game == &games[RACINGJ]) apart[2] = ink(p, 386, 432, 152, 176) && !ink(p, 386, 436, 128, 144) && !ink(p, 386, 512, 184, 192);
}

static void layer(bool redraw)
{
    static const float unit[12] = { 0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0 };
    static uint32_t p[512 * 400];
    glBindTexture(GL_TEXTURE_2D, layer_tex);
    if (redraw) {
        memset(p, 0, sizeof p);
        psac_draw(p, 512, 512, 400, true);
        for (int i = 0; i < 512 * 400; i++) p[i] = __builtin_bswap32(p[i]) >> 8 | (p[i] & 0xff000000u);      /* ARGB -> RGBA in memory */
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 512, 400, GL_RGBA, GL_UNSIGNED_BYTE, p);
        find_apart(p);
    }
    pUseProgram(flat); pUniform2f(u_flat_screen, 512, 400);
    glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    pEnableVertexAttribArray(0); pVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, unit);
    if (!edges()) part(0, 512, 0, 400, 0);
    else for (int i = 0; i < 5; i++) {
        const Band *const b = &bands[game - games - RACINGJ][i]; const float d = 256 * (wide_k - 1); const int x0 = apart[i] ? b->l : 0, x1 = apart[i] ? b->r : 512;
        if (b->y0 == b->y1) continue;
        if (x0 > 0) part(0, x0, b->y0, b->y1, -d);
        part(x0, x1, b->y0, b->y1, 0);
        if (x1 < 512) part(x1, 512, b->y0, b->y1, d);
    }
    pDisableVertexAttribArray(0); pUseProgram(0); glBindTexture(GL_TEXTURE_2D, 0); glDisable(GL_BLEND);
}
void rgl_compose(void)
{
    pBindFramebuffer(FB, fbo[FINAL]); glViewport(0, 0, cw, ch); glDisable(GL_SCISSOR_TEST);
    if (nwk_voodoo(nwk_shown)->reg[V_INIT1] >> 12 & 1) { glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT); } else blit(fbo[nwk_shown], fbo[FINAL], 0, 0, cw, ch);
    pBindFramebuffer(FB, fbo[FINAL]);
    const uint64_t from = tick(); layer(psac_changed()); spent(RGL_TILEMAP, from);
}
void rgl_black(int ww, int wh) { pBindFramebuffer(FB, 0); glDisable(GL_SCISSOR_TEST); glViewport(0, 0, ww, wh); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT); }
void rgl_show(int ww, int wh, int x, int y, int w, int h, bool sharp)
{
    rgl_black(ww, wh);
    pBindFramebuffer(READ_FB, fbo[FINAL]); pBindFramebuffer(DRAW_FB, 0);
    pBlitFramebuffer(0, 0, cw, ch - ABOVE, x, wh - y - h, x + w, wh - y, GL_COLOR_BUFFER_BIT, sharp || (w == cw && h == ch - ABOVE) ? GL_NEAREST : GL_LINEAR);
    pBindFramebuffer(FB, 0);
}
void rgl_picture_size(int *w, int *h) { *w = cw; *h = ch - ABOVE; }
bool rgl_read(unsigned char *rgb)
{
    const int h = ch - ABOVE; unsigned char *const t = malloc((size_t)cw * h * 3);
    if (!t) return false;
    pBindFramebuffer(FB, fbo[FINAL]);
    glPixelStorei(GL_PACK_ALIGNMENT, 1); glReadPixels(0, 0, cw, h, GL_RGB, GL_UNSIGNED_BYTE, t);
    pBindFramebuffer(FB, 0);
    for (int y = 0; y < h; y++) memcpy(rgb + (size_t)y * cw * 3, t + (size_t)(h - 1 - y) * cw * 3, (size_t)cw * 3);
    free(t);
    return true;
}
