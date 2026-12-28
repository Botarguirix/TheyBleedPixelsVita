/* SDL2_ttf surface used by the game (cdecl), over FreeType. Glyphs come out as an ARGB
 * surface in guest memory with the text colour and coverage in alpha. */
#include "host.h"
#include <stdlib.h>
#include <ft2build.h>
#include FT_FREETYPE_H
static FT_Library lib;
typedef struct { FT_Face face; void *data; int ascent, height; } Font;
extern uint32_t rw_read_all(uint32_t rw, void **data); /* sdl.c */
API(Init) { ret_cdecl(c, FT_Init_FreeType(&lib) ? 0xFFFFFFFFu : 0); }
API(OpenFontRW) {
    Font *f = calloc(1, sizeof *f);
    uint32_t n = rw_read_all(ARG(c, 0), &f->data);
    if (!n || FT_New_Memory_Face(lib, f->data, (FT_Long)n, 0, &f->face)) { free(f->data); free(f); ret_cdecl(c, 0); return; }
    FT_Set_Char_Size(f->face, 0, (FT_F26Dot6)ARG(c, 2) * 64, 0, 0);
    FT_Fixed s = f->face->size->metrics.y_scale;
    f->ascent = (int)((FT_MulFix(f->face->ascender, s) + 63) >> 6);
    f->height = (int)((FT_MulFix(f->face->ascender - f->face->descender, s) + 63) >> 6);
    ret_cdecl(c, object_new(f));
}
API(CloseFont) { Font *f = object_get(ARG(c, 0)); object_free(ARG(c, 0)); if (f) { FT_Done_Face(f->face); free(f->data); free(f); } ret_cdecl(c, 0); }
static uint32_t next_char(uint32_t *p, int wide) {
    if (wide) { uint32_t ch = rd16(*p); *p += 2; return ch; }
    uint32_t ch = rd8((*p)++);
    if (ch >= 0xC0) { int m = ch >= 0xF0 ? 3 : ch >= 0xE0 ? 2 : 1; ch &= 0x3Fu >> m; while (m-- && (rd8(*p) & 0xC0) == 0x80) ch = ch << 6 | (rd8((*p)++) & 63); }
    return ch;
}
/* pixels == NULL measures */
static int layout(Font *f, uint32_t text, int wide, uint32_t *pixels, int w, int h, uint32_t rgb, int *min_x) {
    int x = 0, lo = 0, hi = 0, start = pixels ? -*min_x : 0;
    FT_UInt prev = 0;
    for (uint32_t ch; (ch = next_char(&text, wide));) {
        if (ch == 0xFEFF || ch == 0xFFFE) continue;
        FT_UInt g = FT_Get_Char_Index(f->face, ch);
        FT_Vector k = {0, 0};
        if (prev) FT_Get_Kerning(f->face, prev, g, FT_KERNING_DEFAULT, &k);
        x += (int)(k.x >> 6);
        if (FT_Load_Glyph(f->face, g, FT_LOAD_DEFAULT | (pixels ? FT_LOAD_RENDER : 0))) continue;
        FT_GlyphSlot s = f->face->glyph;
        int left = (int)(s->metrics.horiBearingX >> 6), right = (int)((s->metrics.horiBearingX + s->metrics.width + 63) >> 6);
        if (x + left < lo) lo = x + left;
        if (x + right > hi) hi = x + right;
        if (pixels)
            for (int r = 0; r < (int)s->bitmap.rows; r++)
                for (int q = 0; q < (int)s->bitmap.width; q++) {
                    int px = start + x + s->bitmap_left + q, py = f->ascent - s->bitmap_top + r;
                    uint32_t a = s->bitmap.buffer[r * s->bitmap.pitch + q];
                    if (px >= 0 && px < w && py >= 0 && py < h && a > pixels[py * w + px] >> 24) pixels[py * w + px] = a << 24 | rgb;
                }
        x += (int)(s->advance.x >> 6);
        if (x > hi) hi = x;
        prev = g;
    }
    if (!pixels) *min_x = lo;
    return hi - lo;
}
static void size(Cpu *c, int wide) {
    Font *f = object_get(ARG(c, 0)); int lo = 0;
    int w = f ? layout(f, ARG(c, 1), wide, NULL, 0, 0, 0, &lo) : 0;
    if (ARG(c, 2)) wr32(ARG(c, 2), (uint32_t)w);
    if (ARG(c, 3)) wr32(ARG(c, 3), f ? (uint32_t)f->height : 0);
    ret_cdecl(c, f ? 0 : 0xFFFFFFFFu);
}
API(SizeUNICODE) { size(c, 1); }
API(SizeUTF8) { size(c, 0); }
static void render(Cpu *c, int wide) {
    Font *f = object_get(ARG(c, 0)); int lo = 0;
    int w = f ? layout(f, ARG(c, 1), wide, NULL, 0, 0, 0, &lo) : 0;
    if (w <= 0) { ret_cdecl(c, 0); return; }
    uint32_t col = ARG(c, 2), rgb = (col & 0xFF) << 16 | (col & 0xFF00) | (col >> 16 & 0xFF);
    uint32_t s = heap_alloc(96 + (uint32_t)(w * f->height) * 4, 1), px = s + 96;
    uint32_t *p = (uint32_t *)G(px);
    for (int i = 0; i < w * f->height; i++) p[i] = rgb;
    layout(f, ARG(c, 1), wide, p, w, f->height, rgb, &lo);
    wr32(s + 8, (uint32_t)w); wr32(s + 12, (uint32_t)f->height); wr32(s + 16, (uint32_t)w * 4); wr32(s + 20, px); wr32(s + 56, 1);
    ret_cdecl(c, s);
}
API(RenderUNICODE) { render(c, 1); }
API(RenderUTF8) { render(c, 0); }
const ApiEntry api_ttf[] = {{"TTF_Init", Init}, {"TTF_OpenFontRW", OpenFontRW}, {"TTF_CloseFont", CloseFont},
    {"TTF_SizeUNICODE", SizeUNICODE}, {"TTF_SizeUTF8", SizeUTF8}, {"TTF_RenderUNICODE_Blended", RenderUNICODE},
    {"TTF_RenderUTF8_Blended", RenderUTF8}, {NULL, NULL}};
