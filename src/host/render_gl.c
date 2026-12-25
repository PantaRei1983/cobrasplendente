/* render_gl.c -- see render_gl.h. The board's 4 MB of texture memory is one integer texture and the shader decodes texels itself, exactly as the
 * software rasteriser does (gfx.c): no texture is ever rebuilt when the game uploads. Texture coordinates and the depth 1/Z run linearly over the
 * screen, so the vertices go in as screen points and the division by w is the shader's. */
#include <SDL2/SDL.h>
#include "eng_gl.h"
#include "../gfx.h"
#include "render_gl.h"
#include "../wide.h"
#include <stdio.h>
#include <stdlib.h>

#ifndef APIENTRY
#define APIENTRY
#endif
enum { FB = 0x8D40, READ_FB = 0x8CA8, DRAW_FB = 0x8CA9, COLOR0 = 0x8CE0, DEPTH_AT = 0x8D00, FB_OK = 0x8CD5, R16UI = 0x8234, RED_INT = 0x8D94, DEPTH32F = 0x8CAC, VS = 0x8B31, FS = 0x8B30, TEX0 = 0x84C0 };
#define FUNCS(F) F(GLuint, CreateShader, (GLenum)) F(void, ShaderSource, (GLuint, GLsizei, const char *const *, const GLint *)) F(void, CompileShader, (GLuint)) \
    F(void, GetShaderiv, (GLuint, GLenum, GLint *)) F(void, GetShaderInfoLog, (GLuint, GLsizei, GLsizei *, char *)) F(GLuint, CreateProgram, (void)) F(void, AttachShader, (GLuint, GLuint)) \
    F(void, BindAttribLocation, (GLuint, GLuint, const char *)) F(void, LinkProgram, (GLuint)) F(void, GetProgramiv, (GLuint, GLenum, GLint *)) F(void, UseProgram, (GLuint)) \
    F(GLint, GetUniformLocation, (GLuint, const char *)) F(void, Uniform1i, (GLint, GLint)) F(void, Uniform4i, (GLint, GLint, GLint, GLint, GLint)) F(void, Uniform2i, (GLint, GLint, GLint)) F(void, Uniform2f, (GLint, GLfloat, GLfloat)) F(void, Uniform4f, (GLint, GLfloat, GLfloat, GLfloat, GLfloat)) \
    F(void, VertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *)) F(void, EnableVertexAttribArray, (GLuint)) F(void, DisableVertexAttribArray, (GLuint)) \
    F(void, ActiveTexture, (GLenum)) F(void, GenFramebuffers, (GLsizei, GLuint *)) F(void, BindFramebuffer, (GLenum, GLuint)) F(void, FramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint)) \
    F(GLenum, CheckFramebufferStatus, (GLenum)) F(void, BlitFramebuffer, (GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum)) F(void, BindBuffer, (GLenum, GLuint))
#define F(r, n, a) static r (APIENTRY *p##n) a;
FUNCS(F)
#undef F

static const char *const vs_text =
    "#version 130\n"
    "in vec3 pos; in vec3 uvw; in vec4 col; in vec4 box; out vec3 tc; out vec4 c; out vec4 lim; out float iz; uniform vec2 screen;\n"
    "void main() { gl_Position = vec4(pos.x / screen.x * 2.0 - 1.0, 1.0 - pos.y / screen.y * 2.0, 0.0, 1.0); tc = uvw; c = col; lim = box; iz = pos.z; }\n";
/* tex: width, height, address in texels, format; mode: textured, alpha test, samples along the footprint, fog */
static const char *const fs_text =
    "#version 130\n"
    "uniform usampler2D mem; uniform ivec4 tex; uniform ivec4 mode; uniform ivec2 wrap; uniform vec4 fog; in vec3 tc; in vec4 c; in vec4 lim; in float iz; out vec4 o;\n"
    "int at(int u, int w, int how) { return how == 0 ? u & (w - 1) : how == 1 ? ((u & w) != 0 ? ~u : u) & (w - 1) : clamp(u, 0, w - 1); }\n"
    "vec4 texel(int u, int v) {\n"
    "  int a = (tex.z + at(v, tex.y, wrap.y) * tex.x + at(u, tex.x, wrap.x)) & 0x1fffff;\n"
    "  int t = int(texelFetch(mem, ivec2(a & 2047, a >> 11), 0).r);\n"
    "  if (tex.w == 6) return vec4((t >> 12) & 15, (t >> 8) & 15, (t >> 4) & 15, t & 15) / 15.0;\n"
    "  return vec4((t >> 11) & 31, (t >> 6) & 31, (t >> 1) & 31, (t & 1) * 31) / 31.0;\n"
    "}\n"
    "vec4 bil(vec2 p) {\n"
    "  p = clamp(p, lim.xy, lim.zw) - 0.5; vec2 f = floor(p), l = p - f; int u = int(f.x), v = int(f.y);\n"
    "  return mix(mix(texel(u, v), texel(u + 1, v), l.x), mix(texel(u, v + 1), texel(u + 1, v + 1), l.x), l.y);\n"
    "}\n"
    "void main() {\n"
    "  vec4 k = vec4(max(c.rgb, 0.0), clamp(c.a, 0.0, 1.0));\n"
    "  if (mode.x != 0) {\n"
    "    vec2 p = tc.xy / (tc.z == 0.0 ? 1.0 : tc.z) * vec2(tex.xy);\n"
    "    vec4 t;\n"
    "    if (mode.z != 0) {\n"
    "      vec2 dx = dFdx(p), dy = dFdy(p); float lx = length(dx), ly = length(dy);\n"
    "      int nx = clamp(int(ceil(lx)), 1, 8), ny = clamp(int(ceil(ly)), 1, 8);\n"
    "      t = vec4(0.0);\n"
    "      for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++)\n"
    "        t += bil(p + dx * ((float(i) + 0.5) / float(nx) - 0.5) + dy * ((float(j) + 0.5) / float(ny) - 0.5));\n"
    "      t /= float(nx * ny);\n"
    "    } else t = bil(p);\n"
    "    if (mode.y != 0 && t.a < 0.004) discard;\n"
    "    k *= t;\n"
    "  }\n"
    "  k = min(k, 1.0);\n"
    "  if (mode.w != 0) k = vec4(mix(fog.rgb, k.rgb, clamp(c.a, 0.0, 1.0)), 1.0);\n"
    "  o = k; gl_FragDepth = iz / (1.0 + iz);\n"
    "}\n";
/* a finished layer over the picture; enlarged, its pixels keep their shape with edges one screen pixel wide */
static const char *const vs_flat = "#version 130\nin vec3 pos; uniform vec4 part; uniform vec2 rows; out vec2 tc;\n"
    "void main() { float y = mix(rows.x, rows.y, pos.y); gl_Position = vec4((part.x + pos.x * part.y) * 2.0 - 1.0, 1.0 - y * 2.0, 0.0, 1.0); tc = vec2(part.z + pos.x * part.w, y); }\n";
static const char *const fs_flat =
    "#version 130\nuniform sampler2D pic; uniform vec2 screen; in vec2 tc; out vec4 o;\n"
    "void main() { vec2 p = tc * screen, w = max(fwidth(p), vec2(1e-5)), f = floor(p - 0.5) + 0.5; o = texture(pic, (f + clamp((p - f - 0.5) / w + 0.5, 0.0, 1.0)) / screen); }\n";

int rgl_light = 100, rgl_filter, rgl_drawcalls, rgl_lines = 384;
#define BELOW (ch - (int)(ch * (int64_t)rgl_lines / 400))        /* of the picture's own lines, those under the last one shown */
static GLuint prog, flat, memtex, layer_tex, fbo[3], color[3], depth;    /* 0 back, 1 front (two buffers that change places), 2 the finished picture */
static GLint u_screen, u_tex, u_mode, u_wrap, u_fog, u_flat_screen, u_part, u_rows;
static int cw, ch, want_w = 512, want_h = 400, back;
static bool front_valid;
static uint32_t dirty_lo = 0, dirty_hi = 0x100000;

typedef struct { float x, y, z, u, v, w, c[4], box[4]; } Gv;          /* box: the texels a shape may show, from middle to middle */
enum { MAXV = 24576 };
static Gv *vb; static int nv; static Draw cur; static bool cur_line, have;

static bool shader(GLuint p, GLenum kind, const char *text)
{
    const GLuint s = pCreateShader(kind);
    GLint ok = 0;
    pShaderSource(s, 1, &text, NULL); pCompileShader(s); pGetShaderiv(s, 0x8B81, &ok);
    if (!ok) { char log[2000] = ""; pGetShaderInfoLog(s, sizeof log, NULL, log); fprintf(stderr, "[GL] shader: %s\n", log); }
    pAttachShader(p, s);
    return ok;
}
static GLuint program(const char *v, const char *f)
{
    const GLuint p = pCreateProgram();
    GLint ok = 0;
    if (!shader(p, VS, v) || !shader(p, FS, f)) return 0;
    pBindAttribLocation(p, 0, "pos"); pBindAttribLocation(p, 1, "uvw"); pBindAttribLocation(p, 2, "col"); pBindAttribLocation(p, 3, "box");
    pLinkProgram(p); pGetProgramiv(p, 0x8B82, &ok);
    return ok ? p : 0;
}
static GLuint texture(GLint internal, int w, int h, GLenum fmt, GLenum type, GLint filter)
{
    GLuint t;
    glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, internal, w, h, 0, fmt, type, NULL);
    return t;
}

static void targets(void)
{
    if (cw == want_w && ch == want_h) return;
    if (cw) { glDeleteTextures(3, color); glDeleteTextures(1, &depth); }
    cw = want_w; ch = want_h;
    for (int i = 0; i < 3; i++) color[i] = texture(GL_RGBA8, cw, ch, GL_RGBA, GL_UNSIGNED_BYTE, GL_LINEAR);
    depth = texture(DEPTH32F, cw, ch, GL_DEPTH_COMPONENT, GL_FLOAT, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);
    for (int i = 0; i < 3; i++) {
        pBindFramebuffer(FB, fbo[i]);
        pFramebufferTexture2D(FB, COLOR0, GL_TEXTURE_2D, color[i], 0);
        if (i < 2) pFramebufferTexture2D(FB, DEPTH_AT, GL_TEXTURE_2D, depth, 0);
        if (pCheckFramebufferStatus(FB) != FB_OK) fprintf(stderr, "[GL] a %dx%d picture cannot be drawn into\n", cw, ch);
        glViewport(0, 0, cw, ch); glDisable(GL_SCISSOR_TEST); glDepthMask(GL_TRUE); glClearDepth(0); glClearColor(0, 0, 0, i < 2 ? 1 : 0);
        glClear(GL_COLOR_BUFFER_BIT | (i < 2 ? GL_DEPTH_BUFFER_BIT : 0));
    }
}

static void upload(void)
{
    static uint16_t t[0x200000];
    if (dirty_hi <= dirty_lo) return;
    const uint32_t r0 = dirty_lo >> 10, r1 = (dirty_hi + 1023) >> 10;                     /* rows of 2048 texels */
    for (uint32_t i = r0 << 10; i < r1 << 10; i++) { t[2 * i] = (uint16_t)(gfx_tex[i] >> 16); t[2 * i + 1] = (uint16_t)gfx_tex[i]; }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, (GLint)r0, 2048, (GLsizei)(r1 - r0), RED_INT, GL_UNSIGNED_SHORT, t + ((size_t)r0 << 11));
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    dirty_lo = 0x100000; dirty_hi = 0;
}

static GLenum blend(uint32_t code, bool source)
{
    static const GLenum f[10] = { GL_ZERO, GL_ONE, GL_SRC_COLOR, GL_ONE_MINUS_SRC_COLOR, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_DST_COLOR, GL_ONE_MINUS_DST_COLOR, GL_ONE, GL_ZERO };
    return code < 10 ? f[code] : source ? GL_ONE : GL_ZERO;
}

static void flush(void)
{
    if (!nv) return;
    upload();
    const Draw *d = &cur;
    uint32_t s = d->blend >> 20 & 15, t = d->blend >> 12 & 15;
    if (!d->blend) { s = d->textured ? 4 : 1; t = d->textured ? 5 : 0; }
    if (s == 1 && t == 0) glDisable(GL_BLEND); else { glEnable(GL_BLEND); glBlendFunc(blend(s, true), blend(t, false)); }
    glDepthFunc(d->zmode == 7 ? GL_ALWAYS : GL_GEQUAL);
    glDepthMask(d->depth_write);
    pUniform4i(u_tex, 1 << (d->format >> 28), 1 << (d->format >> 24 & 15), (int)(d->address << 1 & 0x1fffff), d->format >> 2 & 7);
    pUniform4i(u_mode, d->textured, d->alpha_test, rgl_filter && d->zmode != 7, d->fog != 0);
    pUniform2i(u_wrap, d->wrap >> 17 & 7, d->wrap >> 14 & 7);
    if (d->fog) pUniform4f(u_fog, (d->fog >> 16 & 255) / 255.0f, (d->fog >> 8 & 255) / 255.0f, (d->fog & 255) / 255.0f, 1);
    pVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Gv), &vb->x); pVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Gv), &vb->u); pVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(Gv), vb->c); pVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(Gv), vb->box);
    pEnableVertexAttribArray(3);
    glDrawArrays(cur_line ? GL_LINES : GL_TRIANGLES, 0, nv);
    pDisableVertexAttribArray(3);
    rgl_drawcalls++;
    nv = 0;
}

static float box[4];
static void add(const Vtx *p) { const float k = 1 / 255.0f; vb[nv++] = (Gv){ p->x, p->y, p->z, p->u, p->v, p->w, { p->r * k, p->g * k, p->b * k, p->a * k }, { box[0], box[1], box[2], box[3] } }; }

/* A letter: a small flat rectangle cut out of a page of them. Enlarged, its edges would show a little of the neighbours on the page */
static void find_box(const Draw *d, const Vtx *v, int n)
{
    static const float all[4] = { -1e9f, -1e9f, 1e9f, 1e9f };
    const float w = (float)(1 << (d->format >> 28)), h = (float)(1 << (d->format >> 24 & 15));
    float b[4] = { 1e9f, 1e9f, -1e9f, -1e9f };
    memcpy(box, all, sizeof box);
    if (n != 4 || !d->textured) return;
    for (int i = 0; i < 4; i++) {
        if (v[i].z != 1 || v[i].w != 1) return;
        const float x = v[i].u * w, y = v[i].v * h;
        if (x < b[0]) b[0] = x;
        if (y < b[1]) b[1] = y;
        if (x > b[2]) b[2] = x;
        if (y > b[3]) b[3] = y;
    }
    if (b[2] - b[0] > 48 || b[3] - b[1] > 48 || b[2] - b[0] < 2 || b[3] - b[1] < 2) return;
    box[0] = b[0] + 0.5f; box[1] = b[1] + 0.5f; box[2] = b[2] - 0.5f; box[3] = b[3] - 0.5f;
}


static void s_draw(const Draw *d, const Vtx *v, int n, int kind)
{
    const bool line = kind != 0;
    Draw k = *d;
    if (line) { k.textured = false; k.blend = 0x00100000; k.depth_write = false; k.zmode = 7; k.fog = 0; }
    if (!k.textured) { k.format = k.address = k.wrap = 0; k.alpha_test = false; }
    if (!have || line != cur_line || memcmp(&k, &cur, sizeof k) || nv + 3 * n + 4 > MAXV) { flush(); cur = k; cur_line = line; have = true; }
    find_box(&k, v, n);
    if (kind == 0) for (int i = 2; i < n; i++) { add(&v[i - 2]); add(&v[i - 1]); add(&v[i]); }
    else {
        for (int i = 0; i + (kind == 3) < n; i += kind == 3 ? 2 : 1) {
            Vtx a = v[i], b = kind == 3 ? v[i + 1] : v[i];
            a.r = a.g = a.b = a.a = b.r = b.g = b.b = b.a = 255;
            if (kind == 2) b.x += 1;
            add(&a); add(&b);
        }
    }
}

static void set_up(void)                       /* the state for the chip's commands */
{
    pBindFramebuffer(FB, fbo[back]);
    glViewport(0, 0, cw, ch);
    pUseProgram(prog);
    pUniform2f(u_screen, 512, 400);
    pActiveTexture(TEX0); glBindTexture(GL_TEXTURE_2D, memtex);
    if (pBindBuffer) pBindBuffer(0x8892, 0);
    for (int i = 0; i < 3; i++) pEnableVertexAttribArray(i);
    glEnable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_SCISSOR_TEST); glDisable(GL_ALPHA_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
    glLineWidth(ch >= 800 ? ch / 400.0f : 1.0f);
}
static void set_down(void)
{
    for (int i = 0; i < 3; i++) pDisableVertexAttribArray(i);
    pUseProgram(0);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE); glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDepthMask(GL_TRUE); glBindTexture(GL_TEXTURE_2D, 0);
}

static void clear_back(void) { glDepthMask(GL_TRUE); glClearDepth(0); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); }
static void s_swap(void) { flush(); front_valid = true; back ^= 1; pBindFramebuffer(FB, fbo[back]); clear_back(); }
static void s_tex(uint32_t word, uint32_t n)
{
    flush();                                   /* what was drawn so far used the old texels */
    if (word + n > 0x100000) { dirty_lo = 0; dirty_hi = 0x100000; return; }
    if (word < dirty_lo) dirty_lo = word;
    if (word + n > dirty_hi) dirty_hi = word + n;
}
static const GfxSink sink = { s_draw, s_swap, s_tex };

bool rgl_init(void)
{
#define F(r, n, a) *(void **)&p##n = SDL_GL_GetProcAddress("gl" #n); if (!p##n) { fprintf(stderr, "[GL] no gl" #n "\n"); return false; }
    FUNCS(F)
#undef F
    vb = malloc(MAXV * sizeof *vb);
    prog = program(vs_text, fs_text); flat = program(vs_flat, fs_flat);
    if (!vb || !prog || !flat) return false;
    u_screen = pGetUniformLocation(prog, "screen"); u_tex = pGetUniformLocation(prog, "tex"); u_mode = pGetUniformLocation(prog, "mode");  u_wrap = pGetUniformLocation(prog, "wrap"); u_fog = pGetUniformLocation(prog, "fog"); u_flat_screen = pGetUniformLocation(flat, "screen"); u_part = pGetUniformLocation(flat, "part"); u_rows = pGetUniformLocation(flat, "rows");
    pUseProgram(prog); pUniform1i(pGetUniformLocation(prog, "mem"), 0); pUseProgram(flat); pUniform1i(pGetUniformLocation(flat, "pic"), 0); pUseProgram(0);
    memtex = texture(R16UI, 2048, 1024, RED_INT, GL_UNSIGNED_SHORT, GL_NEAREST);
    layer_tex = texture(GL_RGBA8, 512, 400, GL_RGBA, GL_UNSIGNED_BYTE, GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D, 0);
    pGenFramebuffers(3, fbo);
    targets();
    pBindFramebuffer(FB, 0);
    if (glGetError()) { fprintf(stderr, "[GL] set-up error\n"); return false; }
    gfx_sink = &sink;
    return true;
}

void rgl_size(int w, int h) { h = (h * 400 + rgl_lines / 2) / rgl_lines; want_w = w < 64 ? 64 : w > 8192 ? 8192 : w; want_h = h < 50 ? 50 : h > 8192 ? 8192 : h; }
void rgl_begin(void) { rgl_drawcalls = 0; targets(); set_up(); }

/* Part of a 512x400 layer over the picture. On a wider one it stands in the middle, at its own shape */
static void part(int x0, int x1, int y0, int y1, float shift)
{
    pUniform4f(u_part, (256 + (x0 + shift - 256) / wide_k) / 512, (x1 - x0) / wide_k / 512, x0 / 512.0f, (x1 - x0) / 512.0f);
    pUniform2f(u_rows, y0 / 400.0f, y1 / 400.0f);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

/* In a race its left and right parts go out to the screen's edges, row of tiles by row of tiles: one with something across the border between two parts stays whole */
enum { EDGE_L = 146, EDGE_R = 352, ROWS = 50 };
static bool whole[ROWS];
static void find_whole(const uint32_t *p)
{
    for (int r = 0; r < ROWS; r++) { whole[r] = false; for (int y = 8 * r; y < 8 * r + 8; y++) for (int e = 0; e < 2; e++) { const uint32_t *q = p + 512 * y + (e ? EDGE_R : EDGE_L); if (q[-1] >> 24 && q[0] >> 24) whole[r] = true; } }
}

static void layer(bool front, bool redraw)
{
    static const float unit[12] = { 0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0 };
    static uint32_t p[512 * 400];
    static bool was;
    if (redraw || was != front) {
        memset(p, 0, sizeof p);
        psac_draw(p, 512, 512, 400, front);
        for (int i = 0; i < 512 * 400; i++) p[i] = __builtin_bswap32(p[i]) >> 8 | (p[i] & 0xff000000u);      /* ARGB -> RGBA in memory */
        glBindTexture(GL_TEXTURE_2D, layer_tex);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 512, 400, GL_RGBA, GL_UNSIGNED_BYTE, p);
        find_whole(p);
        was = front;
    }
    pUseProgram(flat); pUniform2f(u_flat_screen, 512, 400);
    glBindTexture(GL_TEXTURE_2D, layer_tex);
    glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    pEnableVertexAttribArray(0); pVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, unit);
    if (wide_k == 1 || !front || !wide_edges || !wide_race()) part(0, 512, 0, 400, 0);
    else {
        const float d = 256 * (wide_k - 1);
        for (int r = 0, e; r < ROWS; r = e) {
            for (e = r + 1; e < ROWS && whole[e] == whole[r]; ) e++;
            if (whole[r]) part(0, 512, 8 * r, 8 * e, 0);
            else { part(0, EDGE_L, 8 * r, 8 * e, -d); part(EDGE_L, EDGE_R, 8 * r, 8 * e, 0); part(EDGE_R, 512, 8 * r, 8 * e, d); }
        }
    }
    pDisableVertexAttribArray(0); pUseProgram(0); glBindTexture(GL_TEXTURE_2D, 0);
}

static void light(void)                        /* the 3D picture times rgl_light %, before the 2D goes over it */
{
    if (rgl_light <= 100) return;
    const float k = (rgl_light - 100) / 100.0f;
    const Gv v[4] = { { 0, 0, 0, 0, 0, 1, { k, k, k, 1 } }, { 0, 400, 0, 0, 0, 1, { k, k, k, 1 } }, { 512, 0, 0, 0, 0, 1, { k, k, k, 1 } }, { 512, 400, 0, 0, 0, 1, { k, k, k, 1 } } };
    pUseProgram(prog); pUniform2f(u_screen, 512, 400); pUniform4i(u_mode, 0, 0, 0, 0);
    glDisable(GL_DEPTH_TEST); glEnable(GL_BLEND); glBlendFunc(GL_DST_COLOR, GL_ONE);
    for (int i = 0; i < 3; i++) pEnableVertexAttribArray(i);
    pVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Gv), &v->x); pVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Gv), &v->u); pVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(Gv), v->c);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    for (int i = 0; i < 3; i++) pDisableVertexAttribArray(i);
    pUseProgram(0); glDisable(GL_BLEND);
}

void rgl_compose(void)
{
    flush(); set_down();
    const int shown = gfx_shows_front() ? back ^ 1 : back;
    glDisable(GL_SCISSOR_TEST);
    if (front_valid || !gfx_shows_front()) {
        pBindFramebuffer(READ_FB, fbo[shown]); pBindFramebuffer(DRAW_FB, fbo[2]);
        pBlitFramebuffer(0, 0, cw, ch, 0, 0, cw, ch, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        pBindFramebuffer(FB, fbo[2]); glViewport(0, 0, cw, ch);
        light();
    } else { pBindFramebuffer(FB, fbo[2]); glViewport(0, 0, cw, ch); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT); layer(false, true); }
    layer(true, psac_changed());
}

void rgl_show(int ww, int wh, int x, int y, int w, int h, bool sharp)
{
    pBindFramebuffer(FB, 0);
    glDisable(GL_SCISSOR_TEST); glViewport(0, 0, ww, wh); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    pBindFramebuffer(READ_FB, fbo[2]); pBindFramebuffer(DRAW_FB, 0);
    pBlitFramebuffer(0, BELOW, cw, ch, x, wh - y - h, x + w, wh - y, GL_COLOR_BUFFER_BIT, sharp || (w == cw && h == ch - BELOW) ? GL_NEAREST : GL_LINEAR);
    pBindFramebuffer(FB, 0);
}

void rgl_black(int ww, int wh)
{
    pBindFramebuffer(FB, 0);
    glDisable(GL_SCISSOR_TEST); glViewport(0, 0, ww, wh); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
}

void rgl_picture_size(int *w, int *h) { *w = cw; *h = ch - BELOW; }
bool rgl_read(unsigned char *rgb)
{
    const int h = ch - BELOW;
    unsigned char *t = malloc((size_t)cw * h * 3);
    if (!t) return false;
    pBindFramebuffer(FB, fbo[2]);
    glPixelStorei(GL_PACK_ALIGNMENT, 1); glReadPixels(0, BELOW, cw, h, GL_RGB, GL_UNSIGNED_BYTE, t);
    pBindFramebuffer(FB, 0);
    for (int y = 0; y < h; y++) memcpy(rgb + (size_t)y * cw * 3, t + (size_t)(h - 1 - y) * cw * 3, (size_t)cw * 3);
    free(t);
    return true;
}
