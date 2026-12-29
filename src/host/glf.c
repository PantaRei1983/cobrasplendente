/* glf.c -- see glf.h */
#include <SDL2/SDL.h>
#include "glf.h"
#include <stdio.h>

#define F(r, n, a) r (APIENTRY *p##n) a;
FUNCS(F)
#undef F

bool rgl_functions(void)
{
#define F(r, n, a) *(void **)&p##n = SDL_GL_GetProcAddress("gl" #n); if (!p##n) { fprintf(stderr, "[GL] no gl" #n "\n"); return false; }
    FUNCS(F)
#undef F
    return true;
}
static bool shader(GLuint p, GLenum kind, const char *text)
{
    const GLuint s = pCreateShader(kind);
    GLint ok = 0;
    pShaderSource(s, 1, &text, NULL); pCompileShader(s); pGetShaderiv(s, 0x8B81, &ok);
    if (!ok) { char log[2000] = ""; pGetShaderInfoLog(s, sizeof log, NULL, log); fprintf(stderr, "[GL] shader: %s\n", log); }
    pAttachShader(p, s);
    return ok;
}
GLuint rgl_program(const char *v, const char *f)
{
    const GLuint p = pCreateProgram();
    GLint ok = 0;
    if (!shader(p, VS, v) || !shader(p, FS, f)) return 0;
    pBindAttribLocation(p, 0, "pos"); pBindAttribLocation(p, 1, "uvw"); pBindAttribLocation(p, 2, "col"); pBindAttribLocation(p, 3, "box");
    pLinkProgram(p); pGetProgramiv(p, 0x8B82, &ok);
    return ok ? p : 0;
}
GLuint rgl_texture(GLint internal, int w, int h, GLenum fmt, GLenum type, GLint filter)
{
    GLuint t;
    glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, internal, w, h, 0, fmt, type, NULL);
    return t;
}
