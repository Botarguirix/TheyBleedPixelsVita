/* The game's OpenGL 1.x (display lists, matrices, glBegin) on top of a small OpenGL ES 2 subset.
 * The game draws tile by tile: thousands of glTranslatef + glCallList per frame, always flat quads.
 * Here matrices are applied on the CPU and consecutive quads that share texture, blending, target
 * and program are joined into one draw call. State changes cost nothing until something is drawn.
 * Same code on PC and on the Vita (vitaGL); only the entry points at the top differ. */
#include "host.h"
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#ifdef __vita__
#include <vitaGL.h>
#define APIENTRY
#define R(n) gl##n
#else
#include <SDL2/SDL.h>
#include <SDL2/SDL_opengl.h>
#define R(n) p_##n
#define X(ret, n, ...) typedef ret (APIENTRY *t_##n)(__VA_ARGS__); static t_##n p_##n;
typedef const void *vp;
#define ENTRY_POINTS \
    X(void, ActiveTexture, GLenum) X(void, AttachShader, GLuint, GLuint) X(void, BindAttribLocation, GLuint, GLuint, const char *) \
    X(void, BindBuffer, GLenum, GLuint) X(void, BindFramebuffer, GLenum, GLuint) X(void, BindTexture, GLenum, GLuint) \
    X(void, BlendFunc, GLenum, GLenum) X(void, BufferData, GLenum, ptrdiff_t, vp, GLenum) X(GLenum, CheckFramebufferStatus, GLenum) \
    X(void, Clear, GLbitfield) X(void, ClearColor, float, float, float, float) X(void, CompileShader, GLuint) X(GLuint, CreateProgram, void) \
    X(GLuint, CreateShader, GLenum) X(void, DeleteFramebuffers, GLsizei, const GLuint *) X(void, DeleteProgram, GLuint) \
    X(void, DeleteShader, GLuint) X(void, DeleteTextures, GLsizei, const GLuint *) X(void, DrawElements, GLenum, GLsizei, GLenum, vp) \
    X(void, Enable, GLenum) X(void, EnableVertexAttribArray, GLuint) X(void, FramebufferTexture2D, GLenum, GLenum, GLenum, GLuint, GLint) \
    X(void, GenBuffers, GLsizei, GLuint *) X(void, GenFramebuffers, GLsizei, GLuint *) X(void, GenTextures, GLsizei, GLuint *) \
    X(void, GetActiveUniform, GLuint, GLuint, GLsizei, GLsizei *, GLint *, GLenum *, char *) X(GLenum, GetError, void) \
    X(void, GetProgramInfoLog, GLuint, GLsizei, GLsizei *, char *) X(void, GetProgramiv, GLuint, GLenum, GLint *) \
    X(void, GetShaderInfoLog, GLuint, GLsizei, GLsizei *, char *) X(void, GetShaderiv, GLuint, GLenum, GLint *) \
    X(GLint, GetUniformLocation, GLuint, const char *) X(void, LinkProgram, GLuint) X(void, PixelStorei, GLenum, GLint) \
    X(void, ShaderSource, GLuint, GLsizei, const char *const *, const GLint *) \
    X(void, TexImage2D, GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, vp) X(void, TexParameteri, GLenum, GLenum, GLint) \
    X(void, TexSubImage2D, GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, vp) X(void, Uniform1f, GLint, float) \
    X(void, Uniform1i, GLint, GLint) X(void, UseProgram, GLuint) X(void, VertexAttribPointer, GLuint, GLint, GLenum, GLboolean, GLsizei, vp) \
    X(void, Viewport, GLint, GLint, GLsizei, GLsizei)
ENTRY_POINTS
#undef X
#endif
#define I(n) ((GLint)ARG(c, n))
#define U(n) ARG(c, n)
#define F(n) argf(c, n)
#define P(n) PTR(ARG(c, n))
#define DONE(n) ret_stdcall(c, 0, n)

/* The game always asks for 1280x720; the picture can be drawn at another size (Vita: 960x544). */
int screen_w = 1280, screen_h = 720;

/* -- state wanted by the game --------------------------------------------------------- */
typedef struct { float x, y, u, v; uint32_t color; } Vtx;
typedef struct { uint8_t known, min_nearest, mag_nearest, repeat_s, repeat_t, applied; } Tex; /* applied = the four flags last sent + 1 */
typedef struct { uint32_t texture, program, target; uint16_t src, dst; } Key;
typedef struct { float a, b, c, d, x, y; } Mat; /* x' = a x + c y + x,  y' = b x + d y + y */
enum { MAX_TEX = 4096, MAX_VTX = 16384, MAX_IDX = MAX_VTX * 3 / 2, STACK = 64, MAX_UNI = 64, MAX_PROG = 32 };
static Tex tex[MAX_TEX];
static uint32_t bound[4], unit;                  /* textures of the game, per unit */
static Key want = {.src = GL_ONE, .dst = GL_ZERO}, batch;
static Mat m = {1, 0, 0, 1, 0, 0}, stack[STACK];
static int depth;
static uint32_t color = 0xFFFFFFFFu;
static Vtx vtx[MAX_VTX]; static uint16_t idx[MAX_IDX]; static unsigned nv, ni;
static GLuint vbo, ibo, basic;
static uint32_t on_unit[4], on_active, on_program = ~0u, on_target; static uint16_t on_src, on_dst; /* what the driver has */
static uint32_t uniform_bits[MAX_PROG][MAX_UNI]; static uint8_t uniform_set[MAX_PROG][MAX_UNI];
static unsigned st_draws, st_verts, st_calls;

static uint8_t flags_of(const Tex *t) { return (uint8_t)(1 + (t->min_nearest | t->mag_nearest << 1 | t->repeat_s << 2 | t->repeat_t << 3)); }
static void driver_bind(unsigned u, uint32_t t) {
    if (on_unit[u] == t) return;
    if (on_active != u) { R(ActiveTexture)(GL_TEXTURE0 + u); on_active = u; }
    R(BindTexture)(GL_TEXTURE_2D, t); on_unit[u] = t;
}
static void driver_texture(unsigned u, uint32_t t) {
    driver_bind(u, t);
    if (!t || t >= MAX_TEX) return;
    uint8_t f = flags_of(&tex[t]), old = tex[t].applied;
    if (f == old) return;
    if (on_active != u) { R(ActiveTexture)(GL_TEXTURE0 + u); on_active = u; }
    unsigned d = old ? (unsigned)((f - 1) ^ (old - 1)) : 15u;
    if (d & 1) R(TexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, tex[t].min_nearest ? GL_NEAREST : GL_LINEAR);
    if (d & 2) R(TexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, tex[t].mag_nearest ? GL_NEAREST : GL_LINEAR);
    if (d & 4) R(TexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, tex[t].repeat_s ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    if (d & 8) R(TexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, tex[t].repeat_t ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    tex[t].applied = f;
}
static void driver_program(uint32_t p) { if (!p) p = basic; if (on_program != p) { R(UseProgram)(p); on_program = p; } }
static void driver_target(uint32_t t) { if (on_target != t) { R(BindFramebuffer)(GL_FRAMEBUFFER, t); on_target = t; } }

static void flush(void) {
    if (!ni) return;
    driver_target(batch.target);
    driver_program(batch.program);
    if (batch.program) for (unsigned u = 1; u < 4; u++) driver_texture(u, bound[u]);
    driver_texture(0, batch.texture);
    if (on_src != batch.src || on_dst != batch.dst) { R(BlendFunc)(batch.src, batch.dst); on_src = batch.src; on_dst = batch.dst; }
    R(BufferData)(GL_ARRAY_BUFFER, (ptrdiff_t)(nv * sizeof(Vtx)), vtx, GL_STREAM_DRAW);
    R(BufferData)(GL_ELEMENT_ARRAY_BUFFER, (ptrdiff_t)(ni * 2), idx, GL_STREAM_DRAW);
    R(VertexAttribPointer)(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void *)0);
    R(VertexAttribPointer)(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void *)8);
    R(VertexAttribPointer)(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vtx), (void *)16);
    R(DrawElements)(GL_TRIANGLES, (GLsizei)ni, GL_UNSIGNED_SHORT, (void *)0);
    st_draws++; st_verts += nv; nv = ni = 0;
}
/* Pending quads that read texture t must be drawn before t changes. */
static void before_change(uint32_t t) { if (ni && (batch.texture == t || batch.program)) flush(); }
static void room(unsigned v, unsigned i) {
    want.texture = bound[0];
    if (ni && (nv + v > MAX_VTX || ni + i > MAX_IDX || memcmp(&want, &batch, sizeof want))) flush();
    if (!ni) batch = want;
}
static inline void put(float x, float y, float u, float v, uint32_t k) {
    vtx[nv++] = (Vtx){m.a * x + m.c * y + m.x, m.b * x + m.d * y + m.y, u, v, k};
}
typedef struct { float u, v, x, y; } Corner;
static void quads(const Corner *q, unsigned n) { /* n corners, 4 per quad */
    room(n, n / 2 * 3);
    for (unsigned k = 0; k + 4 <= n; k += 4, q += 4) {
        uint16_t b = (uint16_t)nv, *i = idx + ni;
        put(q[0].x, q[0].y, q[0].u, q[0].v, color); put(q[1].x, q[1].y, q[1].u, q[1].v, color);
        put(q[2].x, q[2].y, q[2].u, q[2].v, color); put(q[3].x, q[3].y, q[3].u, q[3].v, color);
        i[0] = b; i[1] = (uint16_t)(b + 1); i[2] = (uint16_t)(b + 2); i[3] = b; i[4] = (uint16_t)(b + 2); i[5] = (uint16_t)(b + 3);
        ni += 6;
    }
}
static void fan(const Corner *q, unsigned n) { /* polygon / triangle fan */
    if (n < 3 || n > 256) return;
    room(n, (n - 2) * 3);
    uint16_t b = (uint16_t)nv;
    for (unsigned k = 0; k < n; k++) put(q[k].x, q[k].y, q[k].u, q[k].v, color);
    for (unsigned k = 2; k < n; k++) { idx[ni++] = b; idx[ni++] = (uint16_t)(b + k - 1); idx[ni++] = (uint16_t)(b + k); }
}

/* -- display lists -------------------------------------------------------------------- */
enum { OP_DRAW, OP_TRANSLATE, OP_SCALE, OP_ROTATE, OP_COLOR, OP_BIND, OP_BLEND, OP_PARAM, OP_PUSH, OP_POP, OP_CALL };
typedef struct { uint8_t op; uint32_t a, b, c; float f[4]; } Op; /* OP_DRAW: a = first corner, b = count, c = mode */
typedef struct { Op *op; Corner *corner; uint16_t nop, simple; unsigned ncorner; } List; /* simple: one run of quads */
static List *lists; static uint32_t list_cap, list_next = 1, recording;
static Op *rec_op; static Corner *rec_corner; static unsigned rec_nop, rec_ncorner, rec_opcap, rec_cornercap;
static uint32_t begin_mode, begin_first; static float cur_u, cur_v;
static Corner imm[4096]; static unsigned nimm; static int in_begin;

static void fail(const char *what) { static int n; if (n++ < 20) trace("# gl: %s", what); }
static Op *record(uint8_t op) {
    if (rec_nop == rec_opcap) rec_op = realloc(rec_op, sizeof(Op) * (rec_opcap = rec_opcap * 2 + 64));
    Op *o = &rec_op[rec_nop++]; memset(o, 0, sizeof *o); o->op = op; return o;
}
static void draw(uint32_t mode, const Corner *q, unsigned n) {
    if (mode == GL_QUADS) quads(q, n);
    else if (mode == GL_POLYGON || mode == GL_TRIANGLE_FAN) fan(q, n);
    else if (mode == GL_TRIANGLES) for (; n >= 3; n -= 3, q += 3) fan(q, 3);
    else if (mode == GL_TRIANGLE_STRIP) for (; n >= 3; n--, q++) fan(q, 3); /* no culling: winding does not matter */
    else if (mode == GL_QUAD_STRIP) for (; n >= 4; n -= 2, q += 2) { Corner k[4] = {q[0], q[1], q[3], q[2]}; quads(k, 4); }
    else fail("unsupported primitive");
}
static void translate(float x, float y) { m.x = m.a * x + m.c * y + m.x; m.y = m.b * x + m.d * y + m.y; }
static void scale(float x, float y) { m.a *= x; m.b *= x; m.c *= y; m.d *= y; }
static void rotate(float deg, float z) {
    float r = (z < 0 ? -deg : deg) * (float)(M_PI / 180.0), s = sinf(r), k = cosf(r); Mat o = m;
    m.a = o.a * k + o.c * s; m.b = o.b * k + o.d * s; m.c = o.c * k - o.a * s; m.d = o.d * k - o.b * s;
}
static void push(void) { if (depth < STACK) stack[depth++] = m; else fail("matrix stack overflow"); }
static void pop(void) { if (depth) m = stack[--depth]; }
static void param(uint32_t name, uint32_t value) {
    uint32_t t = bound[unit];
    if (!t || t >= MAX_TEX) return;
    Tex n = tex[t];
    if (name == GL_TEXTURE_MIN_FILTER) n.min_nearest = value == GL_NEAREST;
    else if (name == GL_TEXTURE_MAG_FILTER) n.mag_nearest = value == GL_NEAREST;
    else if (name == GL_TEXTURE_WRAP_S) n.repeat_s = value == GL_REPEAT;
    else if (name == GL_TEXTURE_WRAP_T) n.repeat_t = value == GL_REPEAT;
    if (flags_of(&n) == flags_of(&tex[t])) return;
    before_change(t); tex[t] = n;
}
static void bind(uint32_t t) { if (unit && ni && batch.program) flush(); bound[unit] = t; }
static void call_list(uint32_t id, int level) {
    if (id >= list_cap || level > 8) return;
    const List *l = &lists[id];
    if (l->simple) { quads(l->corner, l->ncorner); return; }
    for (unsigned k = 0; k < l->nop; k++) {
        const Op *o = &l->op[k];
        switch (o->op) {
        case OP_DRAW: draw(o->c, l->corner + o->a, o->b); break;
        case OP_TRANSLATE: translate(o->f[0], o->f[1]); break;
        case OP_SCALE: scale(o->f[0], o->f[1]); break;
        case OP_ROTATE: rotate(o->f[0], o->f[1]); break;
        case OP_COLOR: color = o->a; break;
        case OP_BIND: bind(o->a); break;
        case OP_BLEND: want.src = (uint16_t)o->a; want.dst = (uint16_t)o->b; break;
        case OP_PARAM: param(o->a, o->b); break;
        case OP_PUSH: push(); break;
        case OP_POP: pop(); break;
        case OP_CALL: call_list(o->a, level + 1); break;
        }
    }
}
static void lists_reserve(uint32_t n) {
    if (n <= list_cap) return;
    uint32_t cap = n + 4096;
    lists = realloc(lists, cap * sizeof *lists); memset(lists + list_cap, 0, (cap - list_cap) * sizeof *lists); list_cap = cap;
}
static void list_clear(uint32_t id) { if (id < list_cap) { free(lists[id].op); free(lists[id].corner); memset(&lists[id], 0, sizeof lists[id]); } }

/* -- entry points --------------------------------------------------------------------- */
#define E(name) static void b_##name(Cpu *c)
E(GenLists) { uint32_t n = U(0), first = list_next; list_next += n; lists_reserve(list_next); ret_stdcall(c, first, 1); }
E(NewList) { recording = U(0); lists_reserve(recording + 1); rec_nop = rec_ncorner = 0; DONE(2); }
E(EndList) {
    List *l = &lists[recording]; list_clear(recording);
    l->nop = (uint16_t)rec_nop; l->ncorner = rec_ncorner;
    if (rec_ncorner) { l->corner = malloc(rec_ncorner * sizeof(Corner)); memcpy(l->corner, rec_corner, rec_ncorner * sizeof(Corner)); }
    int simple = rec_nop > 0;
    for (unsigned k = 0; k < rec_nop; k++) simple &= rec_op[k].op == OP_DRAW && rec_op[k].c == GL_QUADS && rec_op[k].b % 4 == 0;
    l->simple = (uint16_t)simple;
    if (!simple && rec_nop) { l->op = malloc(rec_nop * sizeof(Op)); memcpy(l->op, rec_op, rec_nop * sizeof(Op)); }
    recording = 0; DONE(0);
}
E(DeleteLists) { for (uint32_t k = 0; k < U(1); k++) list_clear(U(0) + k); DONE(2); }
E(CallList) { st_calls++; if (recording) record(OP_CALL)->a = U(0); else call_list(U(0), 0); DONE(1); }
E(Begin) { begin_mode = U(0); begin_first = rec_ncorner; nimm = 0; in_begin = 1; DONE(1); }
E(TexCoord2f) { cur_u = F(0); cur_v = F(1); DONE(2); }
static void vertex(float x, float y) {
    Corner k = {cur_u, cur_v, x, y};
    if (recording) {
        if (rec_ncorner == rec_cornercap) rec_corner = realloc(rec_corner, sizeof(Corner) * (rec_cornercap = rec_cornercap * 2 + 256));
        rec_corner[rec_ncorner++] = k;
    } else if (nimm < sizeof imm / sizeof imm[0]) imm[nimm++] = k;
    else fail("glBegin too long");
}
E(Vertex2f) { vertex(F(0), F(1)); DONE(2); }
E(Vertex3f) { vertex(F(0), F(1)); DONE(3); }
E(End) {
    in_begin = 0;
    if (recording) { Op *o = record(OP_DRAW); o->a = begin_first; o->b = rec_ncorner - begin_first; o->c = begin_mode; }
    else draw(begin_mode, imm, nimm);
    DONE(0);
}
static uint8_t unorm(float f) { return f <= 0 ? 0 : f >= 1 ? 255 : (uint8_t)(f * 255.0f + 0.5f); }
static void set_color(float r, float g, float b, float a) {
    uint32_t k = unorm(r) | (uint32_t)unorm(g) << 8 | (uint32_t)unorm(b) << 16 | (uint32_t)unorm(a) << 24;
    if (in_begin && (recording || nimm)) fail("color change inside glBegin");
    if (recording) record(OP_COLOR)->a = k; else color = k;
}
E(Color3f) { set_color(F(0), F(1), F(2), 1); DONE(3); }
E(Color4f) { set_color(F(0), F(1), F(2), F(3)); DONE(4); }
E(Translatef) { st_calls++; float x = F(0), y = F(1); if (recording) { Op *o = record(OP_TRANSLATE); o->f[0] = x; o->f[1] = y; } else translate(x, y); DONE(3); }
E(Scalef) { float x = F(0), y = F(1); if (recording) { Op *o = record(OP_SCALE); o->f[0] = x; o->f[1] = y; } else scale(x, y); DONE(3); }
E(Rotatef) {
    if (F(1) != 0 || F(2) != 0) fail("rotation not around z");
    if (recording) { Op *o = record(OP_ROTATE); o->f[0] = F(0); o->f[1] = F(3); } else rotate(F(0), F(3));
    DONE(4);
}
E(PushMatrix) { if (recording) record(OP_PUSH); else push(); DONE(0); }
E(PopMatrix) { if (recording) record(OP_POP); else pop(); DONE(0); }
E(Ortho) {
    double l = argd(c, 0), r = argd(c, 2), b = argd(c, 4), t = argd(c, 6);
    float tx = (float)(-(r + l) / (r - l)), ty = (float)(-(t + b) / (t - b));
    translate(tx, ty); scale((float)(2 / (r - l)), (float)(2 / (t - b))); DONE(12);
}
E(BindTexture) { if (recording) record(OP_BIND)->a = U(1); else bind(U(1)); DONE(2); }
E(BlendFunc) { if (recording) { Op *o = record(OP_BLEND); o->a = U(0); o->b = U(1); } else { want.src = (uint16_t)U(0); want.dst = (uint16_t)U(1); } DONE(2); }
E(TexParameteri) { if (recording) { Op *o = record(OP_PARAM); o->a = U(1); o->b = U(2); } else param(U(1), U(2)); DONE(3); }
E(TexParameterf) { param(U(1), (uint32_t)F(2)); DONE(3); }
E(GetTexParameteriv) {
    const Tex *t = &tex[bound[unit] % MAX_TEX]; uint32_t n = U(1);
    wr32(U(2), n == GL_TEXTURE_MIN_FILTER ? (t->min_nearest ? GL_NEAREST : GL_LINEAR) : n == GL_TEXTURE_MAG_FILTER ? (t->mag_nearest ? GL_NEAREST : GL_LINEAR)
         : (n == GL_TEXTURE_WRAP_S ? t->repeat_s : t->repeat_t) ? GL_REPEAT : 0x2900 /* GL_CLAMP */);
    DONE(3);
}
E(ActiveTexture) { unit = (U(0) - GL_TEXTURE0) & 3; DONE(1); }
E(GenTextures) {
    R(GenTextures)((GLsizei)U(0), P(1));
    for (uint32_t k = 0; k < U(0); k++) { uint32_t t = rd32(U(1) + 4 * k); if (t < MAX_TEX) tex[t] = (Tex){.known = 1, .repeat_s = 1, .repeat_t = 1}; else fail("texture id too high"); }
    DONE(2);
}
E(DeleteTextures) {
    flush();
    for (uint32_t k = 0; k < U(0); k++) {
        uint32_t t = rd32(U(1) + 4 * k);
        for (unsigned u = 0; u < 4; u++) { if (bound[u] == t) bound[u] = 0; if (on_unit[u] == t) on_unit[u] = 0; }
    }
    R(DeleteTextures)((GLsizei)U(0), P(1)); DONE(2);
}
E(TexImage2D) {
    uint32_t t = bound[unit]; before_change(t); driver_texture(unit, t);
    if (on_active != unit) { R(ActiveTexture)(GL_TEXTURE0 + unit); on_active = unit; }
    trace("texture %dx%d internal %x format %x type %x%s", I(3), I(4), I(2), I(6), I(7), U(8) ? "" : " (empty)");
    int w = I(3), h = I(4);
    if (!U(8) && w == 1280 && h == 720) { w = screen_w; h = screen_h; } /* the canvases the effects read */
    R(TexImage2D)(GL_TEXTURE_2D, I(1), I(2), w, h, 0, U(6), U(7), P(8)); DONE(9);
}
E(TexSubImage2D) {
    uint32_t t = bound[unit]; before_change(t); driver_texture(unit, t);
    if (on_active != unit) { R(ActiveTexture)(GL_TEXTURE0 + unit); on_active = unit; }
    R(TexSubImage2D)(GL_TEXTURE_2D, I(1), I(2), I(3), I(4), I(5), U(6), U(7), P(8)); DONE(9);
}
E(Clear) { flush(); driver_target(want.target); R(Clear)(GL_COLOR_BUFFER_BIT); DONE(1); }
E(ClearColor) { R(ClearColor)(F(0), F(1), F(2), F(3)); DONE(4); }
E(Viewport) { flush(); driver_target(want.target); R(Viewport)(I(0) * screen_w / 1280, I(1) * screen_h / 720, I(2) * screen_w / 1280, I(3) * screen_h / 720); DONE(4); }
E(Enable) { if (U(0) == GL_BLEND) R(Enable)(GL_BLEND); else if (U(0) != GL_TEXTURE_2D) fail("glEnable of something else"); DONE(1); }
E(Disable) { fail("glDisable"); DONE(1); }
/* client arrays: only 2D float positions and coordinates with 16-bit triangle indices */
static uint32_t array_pos, array_uv, stride_pos, stride_uv;
E(VertexPointer) { if (U(0) != 2 || U(1) != GL_FLOAT) fail("vertex array format"); stride_pos = U(2) ? U(2) : 8; array_pos = U(3); DONE(4); }
E(TexCoordPointer) { if (U(0) != 2 || U(1) != GL_FLOAT) fail("texcoord array format"); stride_uv = U(2) ? U(2) : 8; array_uv = U(3); DONE(4); }
static uint32_t index_at(uint32_t base, uint32_t type, uint32_t k) { return type == GL_UNSIGNED_INT ? rd32(base + 4 * k) : rd16(base + 2 * k); }
E(DrawElements) {
    uint32_t n = U(1), type = U(2), base = U(3), step = U(0) == GL_QUADS ? 4 : 3;
    if ((type != GL_UNSIGNED_SHORT && type != GL_UNSIGNED_INT) || (U(0) != GL_TRIANGLES && step != 4)) { fail("glDrawElements format"); DONE(4); return; }
    for (uint32_t k = 0; k + step <= n; k += step) {
        Corner q[4]; uint32_t e[4];
        for (unsigned j = 0; j < step; j++) { e[j] = index_at(base, type, k + j); memcpy(&q[j].x, G(array_pos + e[j] * stride_pos), 8); memcpy(&q[j].u, G(array_uv + e[j] * stride_uv), 8); }
        if (step == 4) { quads(q, 4); continue; }
        if (k + 6 <= n && index_at(base, type, k + 3) == e[0] && index_at(base, type, k + 4) == e[2]) { /* two triangles of one quad: 4 vertices, not 6 */
            uint32_t l = index_at(base, type, k + 5);
            memcpy(&q[3].x, G(array_pos + l * stride_pos), 8); memcpy(&q[3].u, G(array_uv + l * stride_uv), 8);
            quads(q, 4); k += 3;
        } else fan(q, 3);
    }
    DONE(4);
}
E(DrawArrays) {
    static Corner q[4096]; uint32_t n = U(2) > 4096 ? 4096 : U(2);
    for (uint32_t k = 0; k < n; k++) { memcpy(&q[k].x, G(array_pos + (U(1) + k) * stride_pos), 8); memcpy(&q[k].u, G(array_uv + (U(1) + k) * stride_uv), 8); }
    draw(U(0), q, n); DONE(3);
}
E(none1) { DONE(1); } E(none2) { DONE(2); } E(none3) { DONE(3); } E(none4) { DONE(4); }
E(GetError) { DONE(0); }
/* framebuffers (depth buffers are never used) */
E(GenFramebuffers) { R(GenFramebuffers)((GLsizei)U(0), P(1)); DONE(2); }
E(GenRenderbuffers) { static uint32_t n; for (uint32_t k = 0; k < U(0); k++) wr32(U(1) + 4 * k, ++n); DONE(2); }
E(BindFramebuffer) { want.target = U(1); DONE(2); }
E(DeleteFramebuffers) { flush(); driver_target(0); R(DeleteFramebuffers)((GLsizei)U(0), P(1)); DONE(2); }
E(FramebufferTexture2D) { flush(); driver_target(want.target); R(FramebufferTexture2D)(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, U(3), 0); DONE(5); }
E(CheckFramebufferStatus) { flush(); driver_target(want.target); uint32_t s = R(CheckFramebufferStatus)(GL_FRAMEBUFFER); trace("framebuffer %u: status %x", want.target, s); ret_stdcall(c, s, 1); }

/* programs: the sources of the game use the fixed-function names; they are replaced by our attributes */
static void check_program(GLuint p) {
    GLint ok = 0; char log[600] = ""; R(GetProgramiv)(p, GL_LINK_STATUS, &ok); R(GetProgramInfoLog)(p, 599, NULL, log);
    trace("%sprogram %u linked=%d %s", ok ? "" : "# ", p, ok, log);
}
static void link(GLuint p) {
    R(BindAttribLocation)(p, 0, "a_pos"); R(BindAttribLocation)(p, 1, "a_uv"); R(BindAttribLocation)(p, 2, "a_col");
    R(LinkProgram)(p); check_program(p);
}
static void compile(GLuint s, const char *text) {
    GLint ok = 0; char log[600] = ""; R(ShaderSource)(s, 1, &text, NULL); R(CompileShader)(s);
    R(GetShaderiv)(s, GL_COMPILE_STATUS, &ok); R(GetShaderInfoLog)(s, 599, NULL, log);
    trace("%sshader %u compiled=%d %s", ok ? "" : "# ", s, ok, log);
}
static char *replace_all(char *s, const char *from, const char *to) {
    size_t lf = strlen(from), lt = strlen(to), n = 0;
    for (char *p = s; (p = strstr(p, from)); p += lf) n++;
    char *out = malloc(strlen(s) + n * lt + 1), *o = out;
    for (char *p = s, *q;; p = q + lf) {
        q = strstr(p, from); size_t k = q ? (size_t)(q - p) : strlen(p);
        memcpy(o, p, k); o += k; if (!q) break; memcpy(o, to, lt); o += lt;
    }
    *o = 0; free(s); return out;
}
E(ShaderSource) {
    size_t n = 1; for (int k = 0; k < I(1); k++) n += strlen(STR(rd32(U(2) + 4 * (uint32_t)k)));
    char *s = malloc(n); *s = 0; for (int k = 0; k < I(1); k++) strcat(s, STR(rd32(U(2) + 4 * (uint32_t)k)));
    GLint type = 0; R(GetShaderiv)(U(0), GL_SHADER_TYPE, &type);
    s = replace_all(s, "#version 110", "");
    s = replace_all(s, "gl_TexCoord[0]", "v_tc"); s = replace_all(s, "gl_MultiTexCoord0", "vec4(a_uv, 0.0, 1.0)");
    s = replace_all(s, "ftransform()", "vec4(a_pos, 0.0, 1.0)");
    const char *head = type == GL_VERTEX_SHADER ? "#version 110\nattribute vec2 a_pos;attribute vec2 a_uv;varying vec4 v_tc;\n" : "#version 110\nvarying vec4 v_tc;\n";
    char *t = malloc(strlen(head) + strlen(s) + 1); strcpy(t, head); strcat(t, s); free(s);
    compile(U(0), t); free(t); DONE(4);
}
E(CreateProgram) { ret_stdcall(c, R(CreateProgram)(), 0); }
E(CreateShader) { ret_stdcall(c, R(CreateShader)(U(0)), 1); }
E(AttachShader) { R(AttachShader)(U(0), U(1)); DONE(2); }
E(LinkProgram) { link(U(0)); if (U(0) < MAX_PROG) memset(uniform_set[U(0)], 0, MAX_UNI); DONE(1); }
E(DeleteProgram) { flush(); R(DeleteProgram)(U(0)); on_program = ~0u; DONE(1); }
E(DeleteShader) { R(DeleteShader)(U(0)); DONE(1); }
E(UseProgram) { want.program = U(0); DONE(1); }
static int uniform_changes(uint32_t loc, uint32_t bits) {
    uint32_t p = want.program;
    if (!p || (int32_t)loc < 0) return 0;
    if (p < MAX_PROG && loc < MAX_UNI) {
        if (uniform_set[p][loc] && uniform_bits[p][loc] == bits) return 0;
        uniform_set[p][loc] = 1; uniform_bits[p][loc] = bits;
    }
    if (ni && batch.program == p) flush();
    driver_program(p); return 1;
}
E(Uniform1f) { if (uniform_changes(U(0), U(1))) R(Uniform1f)(I(0), F(1)); DONE(2); }
E(Uniform1i) { if (uniform_changes(U(0), U(1))) R(Uniform1i)(I(0), I(1)); DONE(2); }
E(GetUniformLocation) { ret_stdcall(c, (uint32_t)R(GetUniformLocation)(U(0), P(1)), 2); }
E(GetActiveUniform) { R(GetActiveUniform)(U(0), U(1), I(2), P(3), P(4), P(5), P(6)); DONE(7); }
E(GetProgramiv) { R(GetProgramiv)(U(0), U(1), P(2)); DONE(3); }
E(GetShaderiv) { R(GetShaderiv)(U(0), U(1), P(2)); DONE(3); }
E(GetProgramInfoLog) { if (U(2)) wr32(U(2), 0); if (I(1) > 0) wr8(U(3), 0); DONE(4); }
E(GetShaderInfoLog) { if (U(2)) wr32(U(2), 0); if (I(1) > 0) wr8(U(3), 0); DONE(4); }
E(GetShaderSource) { if (U(2)) wr32(U(2), 0); if (I(1) > 0) wr8(U(3), 0); DONE(4); }
E(GetString) { static uint32_t s; if (!s) s = guest_strdup("2.1 GL_ARB_shader_objects GL_EXT_framebuffer_object"); ret_stdcall(c, s, 1); }

#define A(n) {"gl" #n, b_##n}
#define AE(n) {"gl" #n "EXT", b_##n}
const ApiEntry api_gl_batch[] = {A(ActiveTexture), A(AttachShader), A(Begin), {"glBindAttribLocation", b_none3}, AE(BindFramebuffer), {"glBindRenderbufferEXT", b_none2},
    A(BindTexture), A(BlendFunc), A(CallList), AE(CheckFramebufferStatus), A(Clear), A(ClearColor), A(Color3f), A(Color4f), {"glCompileShader", b_none1},
    A(CreateProgram), A(CreateShader), AE(DeleteFramebuffers), A(DeleteLists), A(DeleteProgram), A(DeleteShader), A(DeleteTextures),
    {"glDetachShader", b_none2}, A(Disable), {"glDisableClientState", b_none1}, A(DrawArrays), A(DrawElements), A(Enable), {"glEnableClientState", b_none1}, A(End), A(EndList),
    {"glFramebufferRenderbufferEXT", b_none4}, AE(FramebufferTexture2D), AE(GenFramebuffers), A(GenLists), AE(GenRenderbuffers), A(GenTextures),
    A(GetActiveUniform), A(GetError), A(GetProgramInfoLog), A(GetProgramiv), A(GetShaderInfoLog), A(GetShaderiv), A(GetShaderSource), A(GetString),
    A(GetUniformLocation), A(LinkProgram), A(NewList), A(Ortho), {"glPixelStorei", b_none2}, A(PopMatrix), A(PushMatrix), {"glRenderbufferStorageEXT", b_none4}, A(Rotatef),
    A(Scalef), A(ShaderSource), A(TexCoord2f), A(TexCoordPointer), {"glTexEnvf", b_none3}, A(TexImage2D), A(TexParameterf), A(TexParameteri), A(TexSubImage2D),
    A(Translatef), A(Uniform1f), A(Uniform1i), A(UseProgram), {"glValidateProgram", b_none1}, A(Vertex2f), A(Vertex3f), A(VertexPointer), A(Viewport),
    A(GetTexParameteriv), {NULL, NULL}};

void batch_init(void) {
#ifndef __vita__
#define X(ret, n, ...) p_##n = (t_##n)SDL_GL_GetProcAddress("gl" #n); if (!p_##n) trace("# driver lacks gl" #n);
    ENTRY_POINTS
#undef X
    const char *size = getenv("TBP_RES"); /* PC: 960x544 shows what the Vita will */
    if (size) sscanf(size, "%dx%d", &screen_w, &screen_h);
#endif
    R(GenBuffers)(1, &vbo); R(GenBuffers)(1, &ibo);
    R(BindBuffer)(GL_ARRAY_BUFFER, vbo); R(BindBuffer)(GL_ELEMENT_ARRAY_BUFFER, ibo);
    for (GLuint k = 0; k < 3; k++) R(EnableVertexAttribArray)(k);
    R(PixelStorei)(GL_UNPACK_ALIGNMENT, 1);
    GLuint v = R(CreateShader)(GL_VERTEX_SHADER), f = R(CreateShader)(GL_FRAGMENT_SHADER);
    compile(v, "#version 110\nattribute vec2 a_pos;attribute vec2 a_uv;attribute vec4 a_col;varying vec2 v_uv;varying vec4 v_col;"
               "void main(){gl_Position=vec4(a_pos,0.0,1.0);v_uv=a_uv;v_col=a_col;}");
    compile(f, "#version 110\nuniform sampler2D t;varying vec2 v_uv;varying vec4 v_col;void main(){gl_FragColor=texture2D(t,v_uv)*v_col;}");
    basic = R(CreateProgram)(); R(AttachShader)(basic, v); R(AttachShader)(basic, f); link(basic);
}
void batch_flush(void) { flush(); driver_target(want.target); }
void batch_frame_stats(char *out, size_t n) { snprintf(out, n, "%u draws, %u vertices, %u game calls", st_draws, st_verts, st_calls); st_draws = st_verts = st_calls = 0; }
