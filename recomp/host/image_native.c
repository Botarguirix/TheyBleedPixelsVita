/* PNG files are decoded with libpng, straight into the buffer the game asked for. The game's own
 * decoder (LodePNG) keeps the file, the inflated data and the image in memory at once: 107 MiB for
 * scr_03_selection.png. Returns the same RGBA bytes: no gamma, no premultiplying. */
#include "host.h"
#include <png.h>
#include <setjmp.h>
#include <stdlib.h>
static jmp_buf png_failed; /* loads happen on the game's only thread */
static void on_error(png_structp p, png_const_charp m) { (void)p; trace("# png: %s", m); longjmp(png_failed, 1); }
static void on_warning(png_structp p, png_const_charp m) { (void)p; (void)m; }

/* 0x437cc0: error = decode32_file(edi = out**, ecx = name, stack: w*, h*) */
static void decode_file(Cpu *c) {
    char path[1024];
    path_to_host(STR(c->ecx.d), 0, path, sizeof path);
    uint32_t out = c->edi.d, pw = ARG(c, 0), ph = ARG(c, 1);
    FILE *f = fopen(path, "rb");
    if (!f) { trace("# png: cannot open %s", path); wr32(out, 0); ret_cdecl(c, 78); return; } /* LodePNG error 78: cannot open */
    static png_structp p; static png_infop info; static uint32_t px;
    px = 0; info = NULL;
    p = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, on_error, on_warning);
    if (setjmp(png_failed)) {
        png_destroy_read_struct(&p, &info, NULL); fclose(f);
        if (px) heap_free(px);
        wr32(out, 0); ret_cdecl(c, 28); return;
    }
    info = png_create_info_struct(p);
    png_init_io(p, f);
    png_read_info(p, info);
    uint32_t w = png_get_image_width(p, info), h = png_get_image_height(p, info);
    png_set_expand(p); png_set_strip_16(p); png_set_gray_to_rgb(p); png_set_add_alpha(p, 0xFF, PNG_FILLER_AFTER);
    int passes = png_set_interlace_handling(p);
    png_read_update_info(p, info);
    px = heap_alloc(w * h * 4, 0);
    if (!px) png_error(p, "out of memory");
    for (int k = 0; k < passes; k++)
        for (uint32_t y = 0; y < h; y++) png_read_row(p, G(px + y * w * 4), NULL);
    png_read_end(p, NULL);
    png_destroy_read_struct(&p, &info, NULL); fclose(f);
    wr32(out, px); wr32(pw, w); wr32(ph, h);
    ret_cdecl(c, 0);
}
void image_native_init(void) { guest_intercept(0x00437cc0u, decode_file); }
