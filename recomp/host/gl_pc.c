/* OpenGL for the guest (stdcall) on the PC: each call is forwarded to the driver. */
#include "host.h"
#define GL_GLEXT_PROTOTYPES
#include <SDL2/SDL.h>
#include <SDL2/SDL_opengl.h>
#include <stdlib.h>
static unsigned long long calls, verts;
#define I(n) ((GLint)ARG(c, n))
#define F(n) argf(c, n)
#define P(n) PTR(ARG(c, n))
/* TBP_GLDUMP=n or a-b: writes every GL call of frame n to gldump.txt */
static void dump(const char *name, int n, Cpu *c) {
    static FILE *f; static long long at = -2, last;
    if (at == -2) { const char *e = getenv("TBP_GLDUMP"); at = e ? atoll(e) : -1; last = e && strchr(e, '-') ? atoll(strchr(e, '-') + 1) : at; }
    if (at < 0 || (long long)frame_count < at || (long long)frame_count > last) return;
    if (!f) f = fopen("gldump.txt", "w");
    fprintf(f, "%s", name);
    for (int k = 0; k < n; k++) { uint32_t v = ARG(c, k); float g; memcpy(&g, &v, 4); if (g > 1e-6f && g < 1e7f) fprintf(f, " %g", g); else if (g < -1e-6f && g > -1e7f) fprintf(f, " %g", g); else fprintf(f, " %x", v); }
    fputc('\n', f); if (n == 0) fflush(f);
}
#define GL(name, nargs, ...) API(g_##name) { calls++; dump(#name, nargs, c); name##_(__VA_ARGS__); check(#name, c); ret_stdcall(c, 0, nargs); }
#define GLR(name, nargs, ...) API(g_##name) { calls++; uint32_t r = (uint32_t)name##_(__VA_ARGS__); ret_stdcall(c, r, nargs); }
#define T(name, ret, ...) typedef ret (APIENTRY *name##_t)(__VA_ARGS__); static name##_t name##_;
typedef GLint i; typedef GLfloat f; typedef void *p;
T(ActiveTexture, void, i) T(AttachShader, void, i, i) T(Begin, void, i) T(BindAttribLocation, void, i, i, p)
T(BindFramebufferEXT, void, i, i) T(BindRenderbufferEXT, void, i, i) T(BindTexture, void, i, i) T(BlendFunc, void, i, i)
T(CallList, void, i) T(CheckFramebufferStatusEXT, i, i) T(Clear, void, i) T(ClearColor, void, f, f, f, f) T(Color3f, void, f, f, f)
T(Color4f, void, f, f, f, f) T(CompileShader, void, i) T(CreateProgram, i, void) T(CreateShader, i, i) T(DeleteFramebuffersEXT, void, i, p)
T(DeleteLists, void, i, i) T(DeleteProgram, void, i) T(DeleteShader, void, i) T(DeleteTextures, void, i, p) T(DetachShader, void, i, i)
T(Disable, void, i) T(DisableClientState, void, i) T(DrawArrays, void, i, i, i) T(DrawElements, void, i, i, i, p) T(Enable, void, i)
T(EnableClientState, void, i) T(End, void, void) T(EndList, void, void) T(FramebufferRenderbufferEXT, void, i, i, i, i)
T(FramebufferTexture2DEXT, void, i, i, i, i, i) T(GenFramebuffersEXT, void, i, p) T(GenLists, i, i) T(GenRenderbuffersEXT, void, i, p)
T(GenTextures, void, i, p) T(GetActiveUniform, void, i, i, i, p, p, p, p) T(GetError, i, void) T(GetProgramInfoLog, void, i, i, p, p)
T(GetProgramiv, void, i, i, p) T(GetShaderInfoLog, void, i, i, p, p) T(GetShaderiv, void, i, i, p) T(GetShaderSource, void, i, i, p, p)
T(GetString, const char *, i) T(GetUniformLocation, i, i, p) T(LinkProgram, void, i) T(NewList, void, i, i)
T(Ortho, void, double, double, double, double, double, double) T(PixelStorei, void, i, i) T(PopMatrix, void, void) T(PushMatrix, void, void)
T(RenderbufferStorageEXT, void, i, i, i, i) T(Rotatef, void, f, f, f, f) T(Scalef, void, f, f, f) T(ShaderSource, void, i, i, p, p)
T(TexCoord2f, void, f, f) T(TexCoordPointer, void, i, i, i, p) T(TexEnvf, void, i, i, f) T(TexImage2D, void, i, i, i, i, i, i, i, i, p)
T(TexParameterf, void, i, i, f) T(TexParameteri, void, i, i, i) T(TexSubImage2D, void, i, i, i, i, i, i, i, i, p) T(Translatef, void, f, f, f)
T(Uniform1f, void, i, f) T(Uniform1i, void, i, i) T(UseProgram, void, i) T(ValidateProgram, void, i) T(Vertex2f, void, f, f)
T(Vertex3f, void, f, f, f) T(VertexPointer, void, i, i, i, p) T(Viewport, void, i, i, i, i) T(GetTexParameteriv, void, i, i, p)
T(ReadPixels, void, i, i, i, i, i, i, p)
/* TBP_GLCHECK=1: names the call behind each GL error (not inside glBegin/glEnd) */
static void check(const char *name, Cpu *c) {
    static int on = -1, inside;
    if (on < 0) on = getenv("TBP_GLCHECK") != NULL;
    if (!on) return;
    if (!strcmp(name, "Begin")) inside = 1;
    if (!strcmp(name, "End")) inside = 0;
    GLint e = inside ? 0 : GetError_();
    if (e) trace("# gl%s(%x, %x, %x) -> error %x, called from %08x", name, ARG(c, 0), ARG(c, 1), ARG(c, 2), e, rd32(c->esp.d));
}

GL(ActiveTexture, 1, I(0)) GL(AttachShader, 2, I(0), I(1)) GL(Begin, 1, I(0)) GL(BindAttribLocation, 3, I(0), I(1), P(2))
GL(BindFramebufferEXT, 2, I(0), I(1)) GL(BindRenderbufferEXT, 2, I(0), I(1)) GL(BindTexture, 2, I(0), I(1)) GL(BlendFunc, 2, I(0), I(1))
GL(CallList, 1, I(0)) GLR(CheckFramebufferStatusEXT, 1, I(0)) GL(Clear, 1, I(0)) GL(ClearColor, 4, F(0), F(1), F(2), F(3))
GL(Color3f, 3, F(0), F(1), F(2)) GL(Color4f, 4, F(0), F(1), F(2), F(3)) API(g_CompileShader) {
    CompileShader_(I(0)); GLint ok = 0; char log[900] = ""; GetShaderiv_(I(0), GL_COMPILE_STATUS, &ok); GetShaderInfoLog_(I(0), 899, NULL, log);
    trace("%sshader %d compiled=%d %s", ok ? "" : "# ", I(0), ok, log); ret_stdcall(c, 0, 1);
} GLR(CreateProgram, 0)
GLR(CreateShader, 1, I(0)) GL(DeleteFramebuffersEXT, 2, I(0), P(1)) GL(DeleteLists, 2, I(0), I(1)) GL(DeleteProgram, 1, I(0))
GL(DeleteShader, 1, I(0)) GL(DeleteTextures, 2, I(0), P(1)) GL(DetachShader, 2, I(0), I(1)) GL(Disable, 1, I(0))
GL(DisableClientState, 1, I(0)) GL(DrawArrays, 3, I(0), I(1), I(2)) GL(DrawElements, 4, I(0), I(1), I(2), P(3)) GL(Enable, 1, I(0))
GL(EnableClientState, 1, I(0)) GL(End, 0) GL(EndList, 0) GL(FramebufferRenderbufferEXT, 4, I(0), I(1), I(2), I(3))
GL(FramebufferTexture2DEXT, 5, I(0), I(1), I(2), I(3), I(4)) GL(GenFramebuffersEXT, 2, I(0), P(1)) GLR(GenLists, 1, I(0))
GL(GenRenderbuffersEXT, 2, I(0), P(1)) GL(GenTextures, 2, I(0), P(1)) GL(GetActiveUniform, 7, I(0), I(1), I(2), P(3), P(4), P(5), P(6))
GL(GetProgramInfoLog, 4, I(0), I(1), P(2), P(3)) GL(GetProgramiv, 3, I(0), I(1), P(2)) GL(GetShaderInfoLog, 4, I(0), I(1), P(2), P(3))
GL(GetShaderiv, 3, I(0), I(1), P(2)) GL(GetShaderSource, 4, I(0), I(1), P(2), P(3)) GLR(GetUniformLocation, 2, I(0), P(1))
API(g_LinkProgram) {
    LinkProgram_(I(0)); GLint ok = 0; char log[900] = ""; GetProgramiv_(I(0), GL_LINK_STATUS, &ok); GetProgramInfoLog_(I(0), 899, NULL, log);
    trace("%sprogram %d linked=%d %s", ok ? "" : "# ", I(0), ok, log); ret_stdcall(c, 0, 1);
} GL(NewList, 2, I(0), I(1)) GL(Ortho, 12, argd(c, 0), argd(c, 2), argd(c, 4), argd(c, 6), argd(c, 8), argd(c, 10))
GL(PixelStorei, 2, I(0), I(1)) GL(PopMatrix, 0) GL(PushMatrix, 0) GL(RenderbufferStorageEXT, 4, I(0), I(1), I(2), I(3))
GL(Rotatef, 4, F(0), F(1), F(2), F(3)) GL(Scalef, 3, F(0), F(1), F(2)) GL(TexCoord2f, 2, F(0), F(1)) GL(TexCoordPointer, 4, I(0), I(1), I(2), P(3))
GL(TexEnvf, 3, I(0), I(1), F(2)) GL(TexParameterf, 3, I(0), I(1), F(2)) GL(TexParameteri, 3, I(0), I(1), I(2))
GL(TexSubImage2D, 9, I(0), I(1), I(2), I(3), I(4), I(5), I(6), I(7), P(8)) GL(Translatef, 3, F(0), F(1), F(2)) GL(Uniform1f, 2, I(0), F(1))
GL(Uniform1i, 2, I(0), I(1)) GL(UseProgram, 1, I(0)) GL(ValidateProgram, 1, I(0)) GL(Vertex3f, 3, F(0), F(1), F(2))
GL(VertexPointer, 4, I(0), I(1), I(2), P(3)) GL(Viewport, 4, I(0), I(1), I(2), I(3)) GL(GetTexParameteriv, 3, I(0), I(1), P(2))
API(g_Vertex2f) { dump("Vertex2f", 2, c); calls++; verts++; Vertex2f_(F(0), F(1)); ret_stdcall(c, 0, 2); }
API(g_GetError) { GLint e = GetError_(); static int n; if (e && n++ < 20) trace("# GL error %x in frame %llu", e, frame_count); ret_stdcall(c, (uint32_t)e, 0); }
API(g_GetString) { static uint32_t s[4]; unsigned k = ARG(c, 0) & 3; if (!s[k]) s[k] = guest_strdup(GetString_(I(0)) ? GetString_(I(0)) : ""); ret_stdcall(c, s[k], 1); }
API(g_TexImage2D) { dump("TexImage2D", 9, c);
    uint32_t sum = 0;
    if (getenv("TBP_HASH") && ARG(c, 8) && I(7) == GL_UNSIGNED_BYTE && I(6) == GL_RGBA)
        for (uint32_t k = 0, n = ARG(c, 3) * ARG(c, 4); k < n; k++) sum = sum * 31 + rd32(ARG(c, 8) + 4 * k);
    trace("texture %dx%d internal %x format %x type %x sum %08x%s", I(3), I(4), I(2), I(6), I(7), sum, ARG(c, 8) ? "" : " (empty)");
    TexImage2D_(I(0), I(1), I(2), I(3), I(4), I(5), I(6), I(7), P(8)); ret_stdcall(c, 0, 9);
}
API(g_ShaderSource) {
    GLint n = I(1); const char **s = malloc(sizeof *s * (size_t)(n + 1));
    for (GLint k = 0; k < n; k++) s[k] = STR(rd32(ARG(c, 2) + 4 * (uint32_t)k));
    if (getenv("TBP_GLDUMP")) { char nm[40]; snprintf(nm, 40, "shader%d.glsl", I(0)); FILE *f = fopen(nm, "w"); for (GLint k = 0; k < n; k++) fputs(s[k], f); fclose(f); }
    ShaderSource_(I(0), n, (void *)s, P(3)); free(s); ret_stdcall(c, 0, 4);
}
#define A(n) {"gl" #n, g_##n}
const ApiEntry api_gl[] = {A(ActiveTexture), A(AttachShader), A(Begin), A(BindAttribLocation), A(BindFramebufferEXT), A(BindRenderbufferEXT),
    A(BindTexture), A(BlendFunc), A(CallList), A(CheckFramebufferStatusEXT), A(Clear), A(ClearColor), A(Color3f), A(Color4f), A(CompileShader),
    A(CreateProgram), A(CreateShader), A(DeleteFramebuffersEXT), A(DeleteLists), A(DeleteProgram), A(DeleteShader), A(DeleteTextures),
    A(DetachShader), A(Disable), A(DisableClientState), A(DrawArrays), A(DrawElements), A(Enable), A(EnableClientState), A(End), A(EndList),
    A(FramebufferRenderbufferEXT), A(FramebufferTexture2DEXT), A(GenFramebuffersEXT), A(GenLists), A(GenRenderbuffersEXT), A(GenTextures),
    A(GetActiveUniform), A(GetError), A(GetProgramInfoLog), A(GetProgramiv), A(GetShaderInfoLog), A(GetShaderiv), A(GetShaderSource), A(GetString),
    A(GetUniformLocation), A(LinkProgram), A(NewList), A(Ortho), A(PixelStorei), A(PopMatrix), A(PushMatrix), A(RenderbufferStorageEXT), A(Rotatef),
    A(Scalef), A(ShaderSource), A(TexCoord2f), A(TexCoordPointer), A(TexEnvf), A(TexImage2D), A(TexParameterf), A(TexParameteri), A(TexSubImage2D),
    A(Translatef), A(Uniform1f), A(Uniform1i), A(UseProgram), A(ValidateProgram), A(Vertex2f), A(Vertex3f), A(VertexPointer), A(Viewport),
    A(GetTexParameteriv), {NULL, NULL}};

/* driver entry points are resolved on first use of the context */
static void resolve(void) {
#define L(n) n##_ = (n##_t)SDL_GL_GetProcAddress("gl" #n); if (!n##_) trace("# driver lacks gl" #n);
    L(ActiveTexture) L(AttachShader) L(Begin) L(BindAttribLocation) L(BindFramebufferEXT) L(BindRenderbufferEXT) L(BindTexture) L(BlendFunc) L(CallList)
    L(CheckFramebufferStatusEXT) L(Clear) L(ClearColor) L(Color3f) L(Color4f) L(CompileShader) L(CreateProgram) L(CreateShader) L(DeleteFramebuffersEXT)
    L(DeleteLists) L(DeleteProgram) L(DeleteShader) L(DeleteTextures) L(DetachShader) L(Disable) L(DisableClientState) L(DrawArrays) L(DrawElements) L(Enable)
    L(EnableClientState) L(End) L(EndList) L(FramebufferRenderbufferEXT) L(FramebufferTexture2DEXT) L(GenFramebuffersEXT) L(GenLists) L(GenRenderbuffersEXT)
    L(GenTextures) L(GetActiveUniform) L(GetError) L(GetProgramInfoLog) L(GetProgramiv) L(GetShaderInfoLog) L(GetShaderiv) L(GetShaderSource) L(GetString)
    L(GetUniformLocation) L(LinkProgram) L(NewList) L(Ortho) L(PixelStorei) L(PopMatrix) L(PushMatrix) L(RenderbufferStorageEXT) L(Rotatef) L(Scalef)
    L(ShaderSource) L(TexCoord2f) L(TexCoordPointer) L(TexEnvf) L(TexImage2D) L(TexParameterf) L(TexParameteri) L(TexSubImage2D) L(Translatef) L(Uniform1f)
    L(Uniform1i) L(UseProgram) L(ValidateProgram) L(Vertex2f) L(Vertex3f) L(VertexPointer) L(Viewport) L(GetTexParameteriv) L(ReadPixels)
}
void gl_init(void) {}
int gl_direct(void) { const char *e = getenv("TBP_GL"); return e && !strcmp(e, "direct"); }
void gl_context_created(void) { resolve(); if (!gl_direct()) batch_init(); }
void gl_frame_stats(char *out, size_t n) { if (!gl_direct()) { batch_flush(); batch_frame_stats(out, n); return; } snprintf(out, n, "%llu GL calls, %llu vertices", calls, verts); calls = verts = 0; }
void gl_read(int w, int h, void *px) {
    while (GetError_()) {}
    memset(px, 0, (size_t)w * (size_t)h * 4); /* a failed read gives a black picture, not old memory */
    ReadPixels_(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
    GLint e = GetError_(); if (e) trace("# gl: capture of frame %llu failed, error %x", frame_count, e);
}
