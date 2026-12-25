/* aa.c -- see aa.h. FXAA is written after the idea of Timothy Lottes's (find where the brightness jumps, follow the edge to both ends, move the reading
 * point towards the other side by how near the end is). SMAA is its authors' own shader (third_party/smaa), at its ultra setting. */
#include <SDL2/SDL.h>
#include "aa.h"
#include "../../third_party/smaa/smaa_text.h"
#include "../../third_party/smaa/AreaTex.h"
#include "../../third_party/smaa/SearchTex.h"
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { RG8 = 0x822B, R8 = 0x8229, RG = 0x8227 };
static const char *const vs = "#version 130\nin vec3 pos; out vec2 at;\nvoid main() { at = pos.xy; gl_Position = vec4(pos.xy * 2.0 - 1.0, 0.0, 1.0); }\n";

static const char *const fxaa =
    "#version 130\nuniform sampler2D pic; uniform vec4 size; in vec2 at; out vec4 o;\n"
    "float L(vec2 p) { return dot(textureLod(pic, p, 0.0).rgb, vec3(0.299, 0.587, 0.114)); }\n"
    "void main() {\n"
    "  vec2 e = size.xy; vec4 m = textureLod(pic, at, 0.0); float M = dot(m.rgb, vec3(0.299, 0.587, 0.114));\n"
    "  float N = L(at + vec2(0.0, -e.y)), S = L(at + vec2(0.0, e.y)), W = L(at + vec2(-e.x, 0.0)), E = L(at + vec2(e.x, 0.0));\n"
    "  float hi = max(M, max(max(N, S), max(W, E))), lo = min(M, min(min(N, S), min(W, E))), jump = hi - lo;\n"
    "  if (jump < max(0.0312, hi * 0.125)) { o = m; return; }\n"
    "  float NW = L(at - e), SE = L(at + e), NE = L(at + vec2(e.x, -e.y)), SW = L(at + vec2(-e.x, e.y));\n"
    "  float ver = abs(NW + NE - 2.0 * N) + 2.0 * abs(W + E - 2.0 * M) + abs(SW + SE - 2.0 * S);\n"      /* the bend from side to side: a standing edge */
    "  float hor = abs(NW + SW - 2.0 * W) + 2.0 * abs(N + S - 2.0 * M) + abs(NE + SE - 2.0 * E);\n"
    "  bool flat_ = hor >= ver;\n"                                                                          /* the edge lies */
    "  float a = flat_ ? N : W, b = flat_ ? S : E, ga = abs(a - M), gb = abs(b - M), g = max(ga, gb) * 0.25;\n"
    "  float away = flat_ ? e.y : e.x; if (ga >= gb) away = -away;\n"
    "  float mean = 0.5 * ((ga >= gb ? a : b) + M);\n"
    "  vec2 p = at + (flat_ ? vec2(0.0, away * 0.5) : vec2(away * 0.5, 0.0)), d = flat_ ? vec2(e.x, 0.0) : vec2(0.0, e.y);\n"
    "  vec2 p0 = p, p1 = p; float l0 = 0.0, l1 = 0.0; bool e0 = false, e1 = false;\n"
    "  for (int i = 0; i < 12 && !(e0 && e1); i++) {\n"
    "    float k = i < 5 ? 1.0 : i < 6 ? 1.5 : i < 10 ? 2.0 : i < 11 ? 4.0 : 8.0;\n"
    "    if (!e0) { p0 -= d * k; l0 = L(p0) - mean; e0 = abs(l0) >= g; }\n"
    "    if (!e1) { p1 += d * k; l1 = L(p1) - mean; e1 = abs(l1) >= g; }\n"
    "  }\n"
    "  float s0 = flat_ ? at.x - p0.x : at.y - p0.y, s1 = flat_ ? p1.x - at.x : p1.y - at.y, near = min(s0, s1);\n"
    "  bool under = M < mean, end = (s0 < s1 ? l0 : l1) < 0.0;\n"
    "  float move = end != under ? 0.5 - near / (s0 + s1) : 0.0;\n"
    "  float sub = clamp(abs((2.0 * (N + S + W + E) + NW + NE + SW + SE) / 12.0 - M) / jump, 0.0, 1.0); sub = sub * sub * (3.0 - 2.0 * sub);\n"   /* single points */
    "  move = max(move, sub * sub * 0.75);\n"
    "  o = vec4(textureLod(pic, at + (flat_ ? vec2(0.0, move * away) : vec2(move * away, 0.0)), 0.0).rgb, m.a);\n"
    "}\n";

static const char *const smaa_head = "#version 130\n#define SMAA_GLSL_3 1\n#define SMAA_PRESET_ULTRA 1\nuniform vec4 size;\n#define SMAA_RT_METRICS size\n";
static const char *const smaa_main[3] = {
    "uniform sampler2D pic; in vec2 at; out vec4 o;\nvoid main() { vec4 f[3]; SMAAEdgeDetectionVS(at, f); o = vec4(SMAAColorEdgeDetectionPS(at, f, pic), 0.0, 1.0); }\n",
    "uniform sampler2D pic, area, search; in vec2 at; out vec4 o;\nvoid main() { vec4 f[3]; vec2 p; SMAABlendingWeightCalculationVS(at, p, f); o = SMAABlendingWeightCalculationPS(at, p, f, pic, area, search, vec4(0.0)); }\n",
    "uniform sampler2D pic, area; in vec2 at; out vec4 o;\nvoid main() { vec4 f; SMAANeighborhoodBlendingVS(at, f); o = SMAANeighborhoodBlendingPS(at, f, pic, area); }\n" };

static GLuint prog[4], fbo[2], step_tex[2], area, search; static int tw, th; static bool tried, ok;

static GLuint make(const char *head, const char *body, const char *tail)
{
    const size_t n = strlen(head) + strlen(body) + strlen(tail) + 1;
    char *t = malloc(n);
    if (!t) return 0;
    snprintf(t, n, "%s%s%s", head, body, tail);
    const GLuint p = rgl_program(vs, t);
    free(t);
    if (!p) return 0;
    static const char *const name[3] = { "pic", "area", "search" };
    pUseProgram(p);
    for (int i = 0; i < 3; i++) { const GLint u = pGetUniformLocation(p, name[i]); if (u >= 0) pUniform1i(u, i); }
    pUseProgram(0);
    return p;
}

static void prepare(void)
{
    tried = true;
    prog[0] = make(fxaa, "", "");
    for (int i = 0; i < 3; i++) prog[1 + i] = make(smaa_head, smaa_text, smaa_main[i]);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    area = rgl_texture(RG8, AREATEX_WIDTH, AREATEX_HEIGHT, RG, GL_UNSIGNED_BYTE, GL_LINEAR);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, AREATEX_WIDTH, AREATEX_HEIGHT, RG, GL_UNSIGNED_BYTE, areaTexBytes);
    search = rgl_texture(R8, SEARCHTEX_WIDTH, SEARCHTEX_HEIGHT, GL_RED, GL_UNSIGNED_BYTE, GL_NEAREST);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, SEARCHTEX_WIDTH, SEARCHTEX_HEIGHT, GL_RED, GL_UNSIGNED_BYTE, searchTexBytes);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glBindTexture(GL_TEXTURE_2D, 0);
    pGenFramebuffers(2, fbo);
    ok = prog[0] && prog[1] && prog[2] && prog[3];
    if (!ok) fprintf(stderr, "[GL] the edge filters do not compile\n");
}

static void pass(GLuint p, GLuint to, GLuint a, GLuint b, GLuint c, bool clear)
{
    static const float unit[12] = { 0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0 };
    const GLuint t[3] = { a, b, c };
    pBindFramebuffer(FB, to);
    glViewport(0, 0, tw, th);
    if (clear) { glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT); }
    pUseProgram(p);
    pUniform4f(pGetUniformLocation(p, "size"), 1.0f / tw, 1.0f / th, (float)tw, (float)th);
    for (int i = 2; i >= 0; i--) { pActiveTexture(TEX0 + i); glBindTexture(GL_TEXTURE_2D, t[i]); }
    pEnableVertexAttribArray(0); pVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, unit);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    pDisableVertexAttribArray(0);
}

void aa_run(int kind, GLuint picture, int w, int h, GLuint to)
{
    if (!tried) prepare();
    glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST); glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    if (w != tw || h != th) {
        if (tw) glDeleteTextures(2, step_tex);
        tw = w; th = h;
        for (int i = 0; i < 2; i++) { step_tex[i] = rgl_texture(GL_RGBA8, w, h, GL_RGBA, GL_UNSIGNED_BYTE, GL_LINEAR); pBindFramebuffer(FB, fbo[i]); pFramebufferTexture2D(FB, COLOR0, GL_TEXTURE_2D, step_tex[i], 0); }
    }
    if (!ok || kind == AA_FXAA) pass(prog[0], to, picture, 0, 0, false);
    else {
        pass(prog[1], fbo[0], picture, 0, 0, true);
        pass(prog[2], fbo[1], step_tex[0], area, search, true);
        pass(prog[3], to, picture, step_tex[1], 0, false);
    }
    for (int i = 2; i >= 0; i--) { pActiveTexture(TEX0 + i); glBindTexture(GL_TEXTURE_2D, 0); }
    pUseProgram(0);
}
