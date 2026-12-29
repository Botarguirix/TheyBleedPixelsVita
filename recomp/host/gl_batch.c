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
#define R(n) gl##n
#define VS_TYPE GL_CG_VERTEX_SHADER_EXT
#define FS_TYPE GL_CG_FRAGMENT_SHADER_EXT
#else
#include <SDL2/SDL.h>
#include <SDL2/SDL_opengl.h>
#define R(n) p_##n
#define VS_TYPE GL_VERTEX_SHADER
#define FS_TYPE GL_FRAGMENT_SHADER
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
    X(GLenum, GetError, void) \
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

#if !defined(TBP_SIN_PRIVADOS) && __has_include("effects.h")
#include "effects.h"
#else
#include "effects_public.h"
#define PUBLIC_EFFECTS
#endif
#ifndef __vita__
#define glScissor(a, b, c, d) ((void)0) /* experiments only exist in the Vita test build */
#define glDisable(a) ((void)0)
#ifndef GL_SCISSOR_TEST
#define GL_SCISSOR_TEST 0x0C11
#endif
#endif

/* The game always asks for 1280x720; the picture can be drawn at another size (Vita: 960x544). */
int screen_w = 1280, screen_h = 720;

/* -- state wanted by the game --------------------------------------------------------- */
typedef struct { float x, y, u, v; uint32_t color; } Vtx;
typedef struct { uint8_t known, min_nearest, mag_nearest, repeat_s, repeat_t, applied, empty; } Tex; /* applied = the four flags last sent + 1 */
typedef struct { uint32_t texture, program, target; uint16_t src, dst; } Key;
typedef struct { float a, b, c, d, x, y; } Mat; /* x' = a x + c y + x,  y' = b x + d y + y */
enum { MAX_TEX = 4096, MAX_VTX = 16384, MAX_IDX = MAX_VTX * 3 / 2, STACK = 64, MAX_PROG = 32 };
static Tex tex[MAX_TEX];
/* Picture memory, counted here because the emulator's own figures are wrong. */
static uint32_t tex_bytes[MAX_TEX], tex_total, tex_peak;
static void tex_size(uint32_t t, uint32_t bytes) {
    if (t >= MAX_TEX) return;
    tex_total += bytes - tex_bytes[t]; tex_bytes[t] = bytes; if (tex_total > tex_peak) tex_peak = tex_total;
}
/* The picture each texture holds: a death makes the game load the level's sheet again into the same
 * place, and reading it took a tenth of a second. */
static struct { uint16_t picture, w, h; } holds[MAX_TEX];
/* The frame around each level is a whole-screen picture that is empty in the middle: the chip would
 * still blend every one of those points. The empty rectangle, as texture coordinates. */
static struct { uint32_t tex; float box[4]; } hole[8];
static void find_hole(uint32_t t, const uint8_t *rgba, const uint8_t *index, int w, int h) {
    for (int k = 0; k < 8; k++) if (hole[k].tex == t) hole[k].tex = 0;
    if (!rgba || !t || w < 1024 || h < 512) return;
    /* the largest empty rectangle: column heights row by row, and a stack of the ones still growing */
    static int tall[2048], from[2049], high[2049];
    if (w > 2048) return;
    memset(tall, 0, (size_t)w * sizeof *tall);
    int x0 = 0, x1 = 0, y0 = 0, y1 = 0, best = 0;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) tall[x] = rgba[index ? (size_t)index[(size_t)y * w + x] * 4 + 3 : ((size_t)y * w + x) * 4 + 3] ? 0 : tall[x] + 1;
        for (int x = 0, n = 0; x <= w; x++) {
            int v = x < w ? tall[x] : 0, start = x;
            while (n && high[n - 1] >= v) { n--; start = from[n]; if (high[n] * (x - start) > best) { best = high[n] * (x - start); x0 = start; x1 = x - 1; y0 = y - high[n] + 1; y1 = y; } }
            from[n] = start; high[n++] = v;
        }
    }
    if (best < w * h / 6) return;
    for (int k = 0; k < 8; k++) if (!hole[k].tex) { /* two points in, where filtering cannot reach the frame */
        hole[k].tex = t; hole[k].box[0] = (float)(x0 + 2) / w; hole[k].box[1] = (float)(y0 + 2) / h;
        hole[k].box[2] = (float)(x1 - 1) / w; hole[k].box[3] = (float)(y1 - 1) / h;
        trace("texture %u: empty inside %d..%d x %d..%d", t, x0, x1, y0, y1); return;
    }
}
static uint32_t stride(int w) { return ((uint32_t)w + 7) & ~7u; }
static uint32_t bound[4], unit;                  /* textures of the game, per unit */
static Key want = {.src = GL_ONE, .dst = GL_ZERO}, batch;
static Mat m = {1, 0, 0, 1, 0, 0}, stack[STACK];
static int depth;
static uint32_t color = 0xFFFFFFFFu;
static Vtx vtx[MAX_VTX]; static uint16_t idx[MAX_IDX]; static unsigned nv, ni;
static GLuint vbo, ibo, basic;
static uint32_t on_unit[4], on_active, on_program = ~0u, on_target; static uint16_t on_src, on_dst; /* what the driver has */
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
enum { V_AUTO = -1, V_PLAIN, V_FX, V_CALM };
static uint32_t effect_program(uint32_t p, int variant);
static int effect_box(uint32_t p, float box[4]);
static void driver_target(uint32_t t) { if (on_target != t) { R(BindFramebuffer)(GL_FRAMEBUFFER, t); on_target = t; } }

#if defined(__vita__) && defined(TBP_TEST)
extern int perf_mode; extern uint64_t perf_draw_us;
unsigned perf_worst[8]; static unsigned perf_t[3]; /* after target, program, buffers */
#define PERF_STEP(k) perf_t[k] = (unsigned)(platform_ticks_us() - perf_t0); /* slowest draw:: us, program, vertices, box area %, texture */
#define PERF_BEGIN uint64_t perf_t0 = platform_ticks_us();
#define PERF_END perf_draw_us += platform_ticks_us() - perf_t0;
#else
enum { perf_mode = 0 };
#define PERF_BEGIN
#define PERF_END
#define PERF_STEP(k)
#endif
#if defined(__vita__) && defined(TBP_TEST)
static void trace_draw(void); /* one frame's draw list, to see what fills the screen */
static void trace_uniform(uint32_t p, int k);
#endif
/* Turns the pending full-screen quad into the strips around the box plus the box itself, last.
 * Returns 0 (and leaves it alone) if the quad is not a plain rectangle. */
static int split_screen(const float box[4]) {
    if (nv != 4 || ni != 6) return 0;
    Vtx q = vtx[0]; float x0 = q.x, x1 = q.x, y0 = q.y, y1 = q.y, u0 = 0, u1 = 0, v0 = 0, v1 = 0;
    for (int k = 1; k < 4; k++) { if (vtx[k].x < x0) x0 = vtx[k].x; if (vtx[k].x > x1) x1 = vtx[k].x; if (vtx[k].y < y0) y0 = vtx[k].y; if (vtx[k].y > y1) y1 = vtx[k].y; }
    for (int k = 0; k < 4; k++) {
        if ((vtx[k].x != x0 && vtx[k].x != x1) || (vtx[k].y != y0 && vtx[k].y != y1) || vtx[k].color != q.color) return 0;
        if (vtx[k].x == x0) u0 = vtx[k].u; else u1 = vtx[k].u;
        if (vtx[k].y == y0) v0 = vtx[k].v; else v1 = vtx[k].v;
    }
    for (int k = 0; k < 4; k++) if (vtx[k].u != (vtx[k].x == x0 ? u0 : u1) || vtx[k].v != (vtx[k].y == y0 ? v0 : v1)) return 0;
    if (u0 == u1 || v0 == v1) return 0;
    /* the box as fractions of the quad */
    float a = (box[0] - u0) / (u1 - u0), b = (box[2] - u0) / (u1 - u0), c = (box[1] - v0) / (v1 - v0), d = (box[3] - v0) / (v1 - v0), t;
    if (a > b) { t = a; a = b; b = t; }
    if (c > d) { t = c; c = d; d = t; }
    a = a < 0 ? 0 : a > 1 ? 1 : a; b = b < 0 ? 0 : b > 1 ? 1 : b; c = c < 0 ? 0 : c > 1 ? 1 : c; d = d < 0 ? 0 : d > 1 ? 1 : d;
    const float r[5][4] = {{0, 0, 1, c}, {0, d, 1, 1}, {0, c, a, d}, {b, c, 1, d}, {a, c, b, d}}; /* left, top, right, bottom */
    nv = ni = 0;
    for (int k = 0; k < 5; k++) {
        uint16_t base = (uint16_t)nv;
        const float p[4][2] = {{r[k][0], r[k][1]}, {r[k][2], r[k][1]}, {r[k][2], r[k][3]}, {r[k][0], r[k][3]}};
        for (int j = 0; j < 4; j++) vtx[nv++] = (Vtx){x0 + p[j][0] * (x1 - x0), y0 + p[j][1] * (y1 - y0), u0 + p[j][0] * (u1 - u0), v0 + p[j][1] * (v1 - v0), q.color};
        idx[ni++] = base; idx[ni++] = (uint16_t)(base + 1); idx[ni++] = (uint16_t)(base + 2); idx[ni++] = base; idx[ni++] = (uint16_t)(base + 2); idx[ni++] = (uint16_t)(base + 3);
    }
    return 1;
}
/* A very faint additive veil over the backgrounds, several screens of blending for almost nothing to
 * see, is the one thing the Vita leaves out (PC: TBP_NOHAZE=1 shows the same). */
static int faint_veil(void) {
#ifndef __vita__
    static int on = -1; if (on < 0) on = getenv("TBP_NOHAZE") != NULL; if (!on) return 0;
#endif
    if (batch.program || batch.dst != GL_ONE || (vtx[0].color >> 24) > 0x1a) return 0;
    float area = 0; /* in screens */
    for (unsigned k = 0; k + 3 <= ni; k += 3) { const Vtx *a = &vtx[idx[k]], *b = &vtx[idx[k + 1]], *d = &vtx[idx[k + 2]];
        area += fabsf((b->x - a->x) * (d->y - a->y) - (d->x - a->x) * (b->y - a->y)) / 8.0f; }
    return area > 2;
}
static void flush(void) {
    if (!ni) return;
    if (faint_veil()) { nv = ni = 0; return; }
    PERF_BEGIN
    driver_target(batch.target);
    PERF_STEP(0)
    float box[4]; int split = 0;
    if (batch.program) { /* a screen effect: the costly shader only where a distortion is, the light one elsewhere */
        if (effect_box(batch.program, box)) split = split_screen(box);
        effect_program(batch.program, split ? V_CALM : V_AUTO);
    } else driver_program(0);
    if (!batch.program && batch.src == GL_SRC_ALPHA && batch.dst == GL_ONE_MINUS_SRC_ALPHA)
        for (int k = 0; k < 8; k++) if (batch.texture && hole[k].tex == batch.texture) { if (split_screen(hole[k].box)) ni -= 6; break; }
    if (batch.program) for (unsigned u = 1; u < 4; u++) driver_texture(u, bound[u]);
    driver_texture(0, batch.texture);
    PERF_STEP(1)
#if defined(__vita__) && defined(TBP_TEST)
    if (frame_count == 1700) trace_draw();
#endif
    if (on_src != batch.src || on_dst != batch.dst) { R(BlendFunc)(batch.src, batch.dst); on_src = batch.src; on_dst = batch.dst; }
    R(BufferData)(GL_ARRAY_BUFFER, (ptrdiff_t)(nv * sizeof(Vtx)), vtx, GL_STREAM_DRAW);
    R(BufferData)(GL_ELEMENT_ARRAY_BUFFER, (ptrdiff_t)(ni * 2), idx, GL_STREAM_DRAW);
    PERF_STEP(2)
    R(VertexAttribPointer)(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void *)0);
    R(VertexAttribPointer)(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void *)8);
    R(VertexAttribPointer)(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vtx), (void *)16);
    if (perf_mode == 2) { R(Enable)(GL_SCISSOR_TEST); glScissor(0, 0, 1, 1); } /* experiment: almost no pixels */
    if (perf_mode != 1) { /* 1: no drawing */
        R(DrawElements)(GL_TRIANGLES, (GLsizei)(split ? ni - 6 : ni), GL_UNSIGNED_SHORT, (void *)0);
        if (split) { effect_program(batch.program, V_AUTO); R(DrawElements)(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, (void *)((uintptr_t)(ni - 6) * 2)); }
    }
    if (perf_mode == 2) glDisable(GL_SCISSOR_TEST);
#if defined(__vita__) && defined(TBP_TEST)
    { unsigned took = (unsigned)(platform_ticks_us() - perf_t0);
      if (took > perf_worst[0]) { float box[4] = {0, 0, 0, 0}; if (batch.program) effect_box(batch.program, box); int area = box[2] > box[0] ? (int)((box[2] - box[0]) * (box[3] - box[1]) * 100) : 0;
          perf_worst[0] = took; perf_worst[1] = batch.program; perf_worst[2] = (unsigned)nv; perf_worst[3] = (unsigned)area; perf_worst[4] = batch.texture; perf_worst[5] = batch.target; perf_worst[6] = perf_t[0]; perf_worst[7] = perf_t[2]; } }
#endif
    st_draws++; st_verts += nv; nv = ni = 0;
    PERF_END
}
#if defined(__vita__) && defined(TBP_TEST)
static void trace_draw(void) {
    float x0 = 1, y0 = 1, x1 = -1, y1 = -1, area = 0;
    for (unsigned k = 0; k < nv; k++) { if (vtx[k].x < x0) x0 = vtx[k].x; if (vtx[k].x > x1) x1 = vtx[k].x; if (vtx[k].y < y0) y0 = vtx[k].y; if (vtx[k].y > y1) y1 = vtx[k].y; }
    for (unsigned k = 0; k + 3 <= ni; k += 3) { const Vtx *a = &vtx[idx[k]], *b = &vtx[idx[k + 1]], *d = &vtx[idx[k + 2]];
        area += fabsf((b->x - a->x) * (d->y - a->y) - (d->x - a->x) * (b->y - a->y)) / 8.0f; }
    trace("draw: target %u program %u blend %x/%x tex %u (%u KiB), %u verts, box %.2f..%.2f %.2f..%.2f, screens %.2f, color %08x",
          batch.target, batch.program, batch.src, batch.dst, batch.texture, batch.texture < MAX_TEX ? tex_bytes[batch.texture] >> 10 : 0, nv, x0, x1, y0, y1, area, vtx[0].color);
    if (batch.program) for (int k = 0; k < 33; k++) trace_uniform(batch.program, k);
}
#endif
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
/* Control setup (screen 7) without its keyboard half: what lies wholly right of the gamepad column and
 * below the title is left out, except the "back" button in the bottom right corner. */
static int keyboard_half(const Vtx *v) {
    float left = v[0].x, top = v[0].y;
    for (int k = 1; k < 4; k++) { if (v[k].x < left) left = v[k].x; if (v[k].y > top) top = v[k].y; }
    return left > -0.30f && top < 0.76f && !(left > 0.70f && top < -0.70f);
}
static void quads(const Corner *q, unsigned n) { /* n corners, 4 per quad */
    room(n, n / 2 * 3);
    int controls = vita_ui() && rd32(0x0091D4B8u) == 7;
    for (unsigned k = 0; k + 4 <= n; k += 4, q += 4) {
        uint16_t b = (uint16_t)nv, *i = idx + ni;
        put(q[0].x, q[0].y, q[0].u, q[0].v, color); put(q[1].x, q[1].y, q[1].u, q[1].v, color);
        put(q[2].x, q[2].y, q[2].u, q[2].v, color); put(q[3].x, q[3].y, q[3].u, q[3].v, color);
        i[0] = b; i[1] = (uint16_t)(b + 1); i[2] = (uint16_t)(b + 2); i[3] = b; i[4] = (uint16_t)(b + 2); i[5] = (uint16_t)(b + 3);
        ni += 6;
        if (controls && keyboard_half(vtx + b)) nv -= 4, ni -= 6;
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
#ifdef __vita__
/* A video frame over the whole screen (video_vita.c). The texture points at the player's own picture:
 * no copy, and the chip turns it into colours. frame NULL = the last one; alpha < 0 = forget it. */
void batch_video(const void *frame, int w, int h, float alpha) {
    static GLuint id; static SceGxmTexture *picture; static int ready;
    if (alpha < 0) { flush(); glFinish(); ready = 0; return; }
    if (!id) {
        R(GenTextures)(1, &id); if (id >= MAX_TEX) return;
        R(ActiveTexture)(GL_TEXTURE0); on_active = 0; R(BindTexture)(GL_TEXTURE_2D, id); on_unit[0] = id;
        R(TexImage2D)(GL_TEXTURE_2D, 0, GL_RGBA, 8, 8, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        picture = vglGetGxmTexture(GL_TEXTURE_2D);
        tex[id] = (Tex){.known = 1}; tex[id].applied = flags_of(&tex[id]); /* set here, not through the driver */
    }
    if (frame) {
        flush();
        sceGxmTextureInitLinear(picture, frame, SCE_GXM_TEXTURE_FORMAT_YVU420P2_CSC1, (unsigned)w, (unsigned)h, 0);
        sceGxmTextureSetMinFilter(picture, SCE_GXM_TEXTURE_FILTER_LINEAR); sceGxmTextureSetMagFilter(picture, SCE_GXM_TEXTURE_FILTER_LINEAR);
        sceGxmTextureSetUAddrMode(picture, SCE_GXM_TEXTURE_ADDR_CLAMP); sceGxmTextureSetVAddrMode(picture, SCE_GXM_TEXTURE_ADDR_CLAMP);
        ready = 1;
    }
    if (!ready) return;
    uint32_t keep_texture = bound[0], keep_color = color, keep_program = want.program;
    static const Corner whole[4] = {{0, 0, 0, 0}, {1, 0, 1280, 0}, {1, 1, 1280, 720}, {0, 1, 0, 720}};
    bound[0] = id; color = 0x00FFFFFFu | (uint32_t)unorm(alpha) << 24; want.program = 0;
    quads(whole, 4); flush();
    bound[0] = keep_texture; color = keep_color; want.program = keep_program;
}
#endif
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
    for (uint32_t k = 0; k < U(0); k++) { uint32_t t = rd32(U(1) + 4 * k); tex_size(t, 0); if (t < MAX_TEX) tex[t] = (Tex){.known = 1, .repeat_s = 1, .repeat_t = 1}; else fail("texture id too high"); }
    DONE(2);
}
E(DeleteTextures) {
    flush();
    for (uint32_t k = 0; k < U(0); k++) {
        uint32_t t = rd32(U(1) + 4 * k);
        if (t < MAX_TEX) holds[t].picture = 0;
        for (unsigned u = 0; u < 4; u++) { if (bound[u] == t) bound[u] = 0; if (on_unit[u] == t) on_unit[u] = 0; }
    }
    R(DeleteTextures)((GLsizei)U(0), P(1)); DONE(2);
}
static uint32_t select_texture(void) {
    uint32_t t = bound[unit]; before_change(t); driver_texture(unit, t);
    if (on_active != unit) { R(ActiveTexture)(GL_TEXTURE0 + unit); on_active = unit; }
    return t;
}
/* A converted picture (image_native.c) for the bound texture; 0 = the pixels are ordinary ones. */
static int packed_upload(uint32_t t, uint32_t pixels, int w, int h) {
    int number = image_packed_number(pixels);
    if (t < MAX_TEX) {
        if (number && holds[t].picture == number && holds[t].w == w && holds[t].h == h) return 1;
        holds[t].picture = 0;
    }
    uint64_t began = platform_ticks_us();
    int indexed = 0; uint8_t *px = image_packed(pixels, (uint32_t)w, (uint32_t)h, &indexed);
    if (!px) return 0;
    uint64_t was_read = platform_ticks_us();
    find_hole(t, px, indexed ? px + 1024 : NULL, w, h);
    if (!indexed) R(TexImage2D)(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    else {
#ifdef __vita__
        glCompressedTexImage2D(GL_TEXTURE_2D, 0, GL_PALETTE8_RGBA8_OES, w, h, 0, 1024 + w * h, px);
#else
        uint32_t *full = malloc((size_t)w * h * 4), *pal = (uint32_t *)px;
        for (int k = 0; k < w * h; k++) full[k] = pal[px[1024 + k]];
        R(TexImage2D)(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, full); free(full);
#endif
    }
    trace("picture %dx%d: read %u us, to the chip %u us", w, h, (unsigned)(was_read - began), (unsigned)(platform_ticks_us() - was_read));
    if (t < MAX_TEX) holds[t].picture = (uint16_t)number, holds[t].w = (uint16_t)w, holds[t].h = (uint16_t)h;
    tex_size(t, stride(w) * (uint32_t)h * (indexed ? 1 : 4) + (indexed ? 1024 : 0)); free(px); return 1;
}
E(TexImage2D) {
    uint32_t t = select_texture(); int w = I(3), h = I(4);
    trace("texture %u: %dx%d internal %x format %x type %x%s", t, w, h, I(2), I(6), I(7), U(8) ? "" : " (empty)");
    if (t < MAX_TEX) tex[t].empty = !U(8);
#ifdef __vita__
    if (!U(8)) { DONE(9); return; } /* created when it becomes a canvas or gets its first pixels */
#endif
    if (!packed_upload(t, U(8), w, h)) {
        find_hole(t, U(8) && U(6) == GL_RGBA && U(7) == GL_UNSIGNED_BYTE && !I(1) ? P(8) : NULL, NULL, w, h);
        R(TexImage2D)(GL_TEXTURE_2D, I(1), I(2), w, h, 0, U(6), U(7), P(8));
        tex_size(t, stride(w) * (uint32_t)h * (U(6) == GL_RGBA ? 4 : 1));
    }
    DONE(9);
}
E(TexSubImage2D) {
    uint32_t t = select_texture();
    if (!I(2) && !I(3) && packed_upload(t, U(8), I(4), I(5))) { if (t < MAX_TEX) tex[t].empty = 0; DONE(9); return; } /* chapter covers */
#ifdef __vita__
    if (t < MAX_TEX && tex[t].empty) { /* a video plane: one byte per pixel is enough */
        tex[t].empty = 0; tex_size(t, stride(I(4)) * U(5));
        R(TexImage2D)(GL_TEXTURE_2D, 0, I(6), I(4), I(5), 0, U(6), U(7), P(8)); DONE(9); return;
    }
#endif
    if (t < MAX_TEX) holds[t].picture = 0;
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
E(FramebufferTexture2D) {
    flush();
    if (U(3) < MAX_TEX && tex[U(3)].empty) { /* a canvas: as large as the screen, not 1280x720 */
        uint32_t t = bound[unit]; bound[unit] = U(3); select_texture();
        R(TexImage2D)(GL_TEXTURE_2D, 0, GL_RGBA, screen_w, screen_h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        bound[unit] = t; tex[U(3)].empty = 0; tex_size(U(3), stride(screen_w) * (uint32_t)screen_h * 4);
    }
    driver_target(want.target); R(FramebufferTexture2D)(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, U(3), 0); DONE(5); }
E(CheckFramebufferStatus) { flush(); driver_target(want.target); uint32_t s = R(CheckFramebufferStatus)(GL_FRAMEBUFFER); trace("framebuffer %u: status %x", want.target, s); ret_stdcall(c, s, 1); }

/* -- programs -------------------------------------------------------------------------
 * The game's GLSL is not compiled: each program is recognised by its source and replaced by the
 * equivalent in effects.h, which has a light version for the frames without distortions. */
enum { K_NONE, K_PLAIN, K_OVERLAY, K_VIDEO, KINDS, S_COUNT = 64 };
static const char *const uniform_name[] = {"RenderTexture", "OverlayTexture", "FlameTexture", "OverlayTimer", "index", "scaleX", "scaleY",
    "ripple_timer", "ripple_size", "ripple_x", "ripple_y", "swirl_timer", "swirl_x", "swirl_y", "ring_timer", "ring_x", "ring_y",
    "explosion_timer", "explosion_x", "explosion_y", "teleport_timer", "teleport_x", "teleport_y", "flame_timer", "flame_intensity",
    "flame_x", "flame_y", "flame_frame_x", "flame_frame_y", "samp0", "samp1", "samp2", "fade"};
enum { UNIFORMS = sizeof uniform_name / sizeof uniform_name[0], U_RIPPLE = 7, U_SWIRL = 11, U_RING = 14, U_EXPLOSION = 17, U_TELEPORT = 20, U_FLAME = 23 };
typedef struct { GLuint id; GLint loc[UNIFORMS]; uint32_t sent[UNIFORMS]; } Real;
static struct { uint8_t used, kind; union { float f; uint32_t u; int32_t i; } value[UNIFORMS]; } program[MAX_PROG];
static uint8_t shader_kind[S_COUNT];
static Real real[KINDS][3];
enum { U_OVERLAY_TIMER = 3, U_SCALE_X = 5, U_SCALE_Y = 6 };
static int is_sampler(int k) { return k < 3 || (k >= 29 && k < 32); }

static GLuint compile(GLenum type, const char *defines, const char *text) {
    GLint ok = 0; char log[600] = ""; GLuint s = R(CreateShader)(type);
    const char *parts[] = {FX_HEAD, defines, text}; char *all = malloc(strlen(FX_HEAD) + strlen(defines) + strlen(text) + 1);
    strcpy(all, parts[0]); strcat(all, parts[1]); strcat(all, parts[2]);
    const char *one = all; R(ShaderSource)(s, 1, &one, NULL); R(CompileShader)(s); free(all);
    R(GetShaderiv)(s, GL_COMPILE_STATUS, &ok); if (!ok) R(GetShaderInfoLog)(s, 599, NULL, log);
    trace("%sshader %u compiled=%d %s", ok ? "" : "# ", s, ok, log); return s;
}
static GLuint build(const char *defines, const char *vertex, const char *fragment) {
    uint64_t t0 = platform_ticks_us(); GLint ok = 0;
    GLuint p = R(CreateProgram)(); R(AttachShader)(p, compile(VS_TYPE, defines, vertex)); R(AttachShader)(p, compile(FS_TYPE, defines, fragment));
    R(BindAttribLocation)(p, 0, "a_pos"); R(BindAttribLocation)(p, 1, "a_uv"); R(BindAttribLocation)(p, 2, "a_col");
    R(LinkProgram)(p); R(GetProgramiv)(p, GL_LINK_STATUS, &ok);
    trace("%sprogram %u linked=%d in %u ms %s", ok ? "" : "# ", p, ok, (unsigned)((platform_ticks_us() - t0) / 1000), defines); return p;
}
static void real_build(int kind, int variant) {
    static const char *const defines[3] = {"", "#define FX\n", "#define CALM\n"};
    Real *r = &real[kind][variant]; if (r->id) return;
    char all[64]; snprintf(all, sizeof all, "%s%s", kind == K_OVERLAY ? "#define OVERLAY\n" : "", defines[variant]);
#ifdef PUBLIC_EFFECTS
    int overlay = kind == K_OVERLAY;
    const char *vertex = vs_text, *fragment = fs_video;
    if (kind != K_VIDEO) {
        if (game_vs[overlay]) vertex = effects_translate(game_vs[overlay], 1, 0);
        fragment = variant == V_CALM || !game_fs[overlay] ? fs_light : effects_translate(game_fs[overlay], 0, variant == V_PLAIN);
        if (!vertex) vertex = vs_text;
        if (!fragment) fragment = fs_light;
    }
    r->id = build(all, vertex, fragment);
    GLint linked = 0; R(GetProgramiv)(r->id, GL_LINK_STATUS, &linked);
    if (!linked && kind != K_VIDEO) r->id = build(all, vs_text, fs_light); /* the game's text did not translate: no effects, but a picture */
#else
    r->id = build(all, vs_text, kind == K_VIDEO ? fs_video : fs_effect);
#endif
    for (int k = 0; k < UNIFORMS; k++) { r->loc[k] = R(GetUniformLocation)(r->id, uniform_name[k]); r->sent[k] = 0xFFFFFFFFu; }
}
#if defined(__vita__) && defined(TBP_TEST)
static void trace_uniform(uint32_t p, int k) {
    if (p < MAX_PROG && program[p].value[k].u) trace("draw:   %s = %g (%u)", uniform_name[k], program[p].value[k].f, program[p].value[k].u);
}
#endif
#define V(k) program[p].value[k].f
static int has_fx(uint32_t p) { return program[p].kind != K_VIDEO && (V(U_RIPPLE) < 1 || V(U_SWIRL) < 1 || V(U_RING) < 1 || V(U_EXPLOSION) < 1 || V(U_TELEPORT) > 0 || V(U_FLAME) > 0); }
/* Smallest box, in the picture's own 0..1 coordinates, that holds every active distortion.
 * The radii come from the conditions in the shader. Returns 0 when there is none. */
static void box_add(float box[4], float x, float y, float rx, float ry) {
    if (x - rx < box[0]) box[0] = x - rx;
    if (y - ry < box[1]) box[1] = y - ry;
    if (x + rx > box[2]) box[2] = x + rx;
    if (y + ry > box[3]) box[3] = y + ry;
}
static void box_circle(uint32_t p, float box[4], int at, float r) {
    float sx = V(U_SCALE_X), sy = V(U_SCALE_Y); if (sx <= 0 || sy <= 0) { box_add(box, 0.5f, 0.5f, 1, 1); return; }
    box_add(box, V(at), V(at + 1), (r + 0.005f) / sx, (r + 0.005f) / sy);
}
static int effect_box(uint32_t p, float box[4]) {
    if (p >= MAX_PROG || !has_fx(p)) return 0;
    box[0] = box[1] = 9; box[2] = box[3] = -9;
    if (V(U_RIPPLE) < 1) box_add(box, V(U_RIPPLE + 2), V(U_RIPPLE + 3), V(U_RIPPLE + 1) + 0.005f, 0.065f);
    if (V(U_SWIRL) < 1) box_circle(p, box, U_SWIRL + 1, 0.1f);
    if (V(U_RING) < 1) { float t = V(U_RING) > 0.5f ? 1 - V(U_RING) : V(U_RING), r = sqrtf(t > 0 ? t * 1.2f / 25 : 0); box_circle(p, box, U_RING + 1, r < 0.3f ? r : 0.3f); }
    if (V(U_EXPLOSION) < 1) { float t = V(U_EXPLOSION), r = sqrtf(t > 0 ? t * 1.2f : 0); box_circle(p, box, U_EXPLOSION + 1, r < 0.3f ? r : 0.3f); }
    if (V(U_TELEPORT) > 0) box_circle(p, box, U_TELEPORT + 1, 1.0f / 30);
    if (V(U_FLAME) > 0) box_circle(p, box, U_FLAME + 2, 0.087f * V(U_FLAME));
    return 1;
}
/* The driver's program for program p of the game, with its uniforms up to date. */
static uint32_t effect_program(uint32_t p, int variant) {
    if (p >= MAX_PROG || !program[p].kind) { driver_program(0); return 0; }
    int kind = program[p].kind;
    if (variant == V_AUTO) variant = has_fx(p) ? V_FX : V_PLAIN;
    if (variant != V_FX && kind != K_VIDEO) variant = V(U_OVERLAY_TIMER) == 0 ? V_CALM : V_PLAIN;
    Real *r = &real[kind][variant]; if (!r->id) real_build(kind, variant);
    driver_program(r->id);
    for (int k = 0; k < UNIFORMS; k++) {
        uint32_t v = program[p].value[k].u;
        if (r->loc[k] < 0 || r->sent[k] == v) continue;
        r->sent[k] = v;
        if (is_sampler(k)) R(Uniform1i)(r->loc[k], (GLint)v); else R(Uniform1f)(r->loc[k], program[p].value[k].f);
    }
    return r->id;
}
E(ShaderSource) {
    int kind = 0;
#ifdef PUBLIC_EFFECTS
    { /* the text comes in pieces */
        static char whole[16384]; size_t at = 0;
        for (int k = 0; k < I(1); k++) { const char *t = STR(rd32(U(2) + 4 * (uint32_t)k)); size_t n = strlen(t); if (at + n < sizeof whole) memcpy(whole + at, t, n), at += n; }
        whole[at] = 0; trace("gl: shader in %d pieces, %u characters", I(1), (unsigned)at); effects_keep(whole);
    }
#endif
    for (int k = 0; k < I(1); k++) {
        const char *t = STR(rd32(U(2) + 4 * (uint32_t)k));
        if (strstr(t, "samp0")) kind = K_VIDEO; else if (strstr(t, "OverlayTexture")) kind = K_OVERLAY; else if (strstr(t, "RenderTexture")) kind = K_PLAIN;
    }
    if (U(0) < S_COUNT) shader_kind[U(0)] = (uint8_t)kind;
    DONE(4);
}
E(CreateShader) { static uint32_t n; if (++n >= S_COUNT) fail("too many shaders"); ret_stdcall(c, n, 1); }
E(CreateProgram) {
    uint32_t p = 1; while (p < MAX_PROG - 1 && program[p].used) p++;
    memset(&program[p], 0, sizeof program[p]); program[p].used = 1; ret_stdcall(c, p, 0);
}
E(AttachShader) { if (U(0) < MAX_PROG && U(1) < S_COUNT && shader_kind[U(1)]) program[U(0)].kind = shader_kind[U(1)]; DONE(2); }
E(LinkProgram) {
    uint32_t p = U(0);
    if (p < MAX_PROG && program[p].kind) { real_build(program[p].kind, V_PLAIN); if (program[p].kind != K_VIDEO) { real_build(program[p].kind, V_FX); real_build(program[p].kind, V_CALM); } }
    else fail("program not recognised");
    DONE(1);
}
E(DeleteProgram) { flush(); if (U(0) < MAX_PROG) program[U(0)].used = 0; DONE(1); }
E(UseProgram) { want.program = U(0); DONE(1); }
static void uniform(uint32_t k, uint32_t bits) {
    uint32_t p = want.program;
    if (!p || p >= MAX_PROG || k >= UNIFORMS || program[p].value[k].u == bits) return;
    if (ni && batch.program == p) flush();
    program[p].value[k].u = bits;
}
E(Uniform1f) { uniform(U(0), U(1)); DONE(2); }
E(Uniform1i) { uniform(U(0), U(1)); DONE(2); }
E(GetUniformLocation) {
    uint32_t r = 0xFFFFFFFFu;
    for (uint32_t k = 0; k < UNIFORMS; k++) if (!strcmp(uniform_name[k], STR(U(1)))) r = k;
    if (r == 0xFFFFFFFFu) trace("# gl: unknown uniform %s", STR(U(1)));
    ret_stdcall(c, r, 2);
}
E(GetActiveUniform) { if (U(3)) wr32(U(3), 0); if (I(2) > 0) wr8(U(6), 0); DONE(7); }
static uint32_t object_state(uint32_t name) { return name == GL_LINK_STATUS || name == GL_COMPILE_STATUS || name == 0x8B83 /* GL_VALIDATE_STATUS */; }
E(GetProgramiv) { wr32(U(2), object_state(U(1))); DONE(3); }
E(GetShaderiv) { wr32(U(2), object_state(U(1))); DONE(3); }
E(GetProgramInfoLog) { if (U(2)) wr32(U(2), 0); if (I(1) > 0) wr8(U(3), 0); DONE(4); }
E(GetShaderInfoLog) { if (U(2)) wr32(U(2), 0); if (I(1) > 0) wr8(U(3), 0); DONE(4); }
E(GetShaderSource) { if (U(2)) wr32(U(2), 0); if (I(1) > 0) wr8(U(3), 0); DONE(4); }
E(GetString) { static uint32_t s; if (!s) s = guest_strdup("2.1 GL_ARB_shader_objects GL_EXT_framebuffer_object"); ret_stdcall(c, s, 1); }

#define A(n) {"gl" #n, b_##n}
#define AE(n) {"gl" #n "EXT", b_##n}
const ApiEntry api_gl_batch[] = {A(ActiveTexture), A(AttachShader), A(Begin), {"glBindAttribLocation", b_none3}, AE(BindFramebuffer), {"glBindRenderbufferEXT", b_none2},
    A(BindTexture), A(BlendFunc), A(CallList), AE(CheckFramebufferStatus), A(Clear), A(ClearColor), A(Color3f), A(Color4f), {"glCompileShader", b_none1},
    A(CreateProgram), A(CreateShader), AE(DeleteFramebuffers), A(DeleteLists), A(DeleteProgram), {"glDeleteShader", b_none1}, A(DeleteTextures),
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
    basic = build("", vs_text, fs_basic);
}
void batch_flush(void) { flush(); driver_target(want.target); }
void batch_frame_stats(char *out, size_t n) { snprintf(out, n, "pictures %u/%u KiB, %u draws, %u vertices, %u game calls", tex_total >> 10, tex_peak >> 10, st_draws, st_verts, st_calls); st_draws = st_verts = st_calls = 0; }
