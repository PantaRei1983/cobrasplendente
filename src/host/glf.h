/* glf.h -- the OpenGL 3.0 functions of the renderer (and what every renderer needs) */
#ifndef GLF_H
#define GLF_H
#include "eng_gl.h"
#include <stdbool.h>
#include <stddef.h>
#ifndef APIENTRY
#define APIENTRY
#endif
enum { FB = 0x8D40, READ_FB = 0x8CA8, DRAW_FB = 0x8CA9, COLOR0 = 0x8CE0, DEPTH_AT = 0x821A /* depth and stencil */, FB_OK = 0x8CD5, R16UI = 0x8234, RED_INT = 0x8D94, DEPTH32F_S8 = 0x8CAD, DEPTH_STENCIL = 0x84F9, FLOAT_S8 = 0x8DAD, VS = 0x8B31, FS = 0x8B30, TEX0 = 0x84C0 };
#define FUNCS(F) F(GLuint, CreateShader, (GLenum)) F(void, ShaderSource, (GLuint, GLsizei, const char *const *, const GLint *)) F(void, CompileShader, (GLuint)) \
    F(void, GetShaderiv, (GLuint, GLenum, GLint *)) F(void, GetShaderInfoLog, (GLuint, GLsizei, GLsizei *, char *)) F(GLuint, CreateProgram, (void)) F(void, AttachShader, (GLuint, GLuint)) \
    F(void, BindAttribLocation, (GLuint, GLuint, const char *)) F(void, LinkProgram, (GLuint)) F(void, GetProgramiv, (GLuint, GLenum, GLint *)) F(void, UseProgram, (GLuint)) \
    F(GLint, GetUniformLocation, (GLuint, const char *)) F(void, Uniform1i, (GLint, GLint)) F(void, Uniform4i, (GLint, GLint, GLint, GLint, GLint)) F(void, Uniform2i, (GLint, GLint, GLint)) F(void, Uniform2f, (GLint, GLfloat, GLfloat)) F(void, Uniform3f, (GLint, GLfloat, GLfloat, GLfloat)) F(void, Uniform2fv, (GLint, GLsizei, const GLfloat *)) F(void, Uniform4f, (GLint, GLfloat, GLfloat, GLfloat, GLfloat)) \
    F(void, VertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *)) F(void, EnableVertexAttribArray, (GLuint)) F(void, DisableVertexAttribArray, (GLuint)) \
    F(void, ActiveTexture, (GLenum)) F(void, GenFramebuffers, (GLsizei, GLuint *)) F(void, BindFramebuffer, (GLenum, GLuint)) F(void, FramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint)) \
    F(GLenum, CheckFramebufferStatus, (GLenum)) F(void, BlitFramebuffer, (GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum)) F(void, BindBuffer, (GLenum, GLuint)) F(void, GenBuffers, (GLsizei, GLuint *)) F(void, BufferData, (GLenum, ptrdiff_t, const void *, GLenum)) \
    F(void, GenRenderbuffers, (GLsizei, GLuint *)) F(void, BindRenderbuffer, (GLenum, GLuint)) F(void, RenderbufferStorageMultisample, (GLenum, GLsizei, GLenum, GLsizei, GLsizei)) \
    F(void, FramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint)) F(void, DeleteRenderbuffers, (GLsizei, const GLuint *))
#define F(r, n, a) extern r (APIENTRY *p##n) a;
FUNCS(F)
#undef F
bool rgl_functions(void);                      /* finds them; after the context exists */
GLuint rgl_program(const char *vertex, const char *fragment);              /* attributes: 0 pos, 1 uvw, 2 col, 3 box; 0 = it does not compile */
GLuint rgl_texture(GLint internal, int w, int h, GLenum fmt, GLenum type, GLint filter);
#endif
