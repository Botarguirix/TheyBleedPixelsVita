/* PNG files are decoded with libpng, straight into the buffer the game asked for. The game's own
 * decoder (LodePNG) keeps the file, the inflated data and the image in memory at once: 107 MiB for
 * scr_03_selection.png. Returns the same RGBA bytes: no gamma, no premultiplying. */
#include "host.h"
#ifdef __vita__
#include <psp2/io/fcntl.h>
#endif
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

/* -- packed images (recomp/pack_images.py) ----------------------------------------------------
 * 0x439ad0 loads any picture: error = load(edx = original w*, ecx = h*; stack: out**, w*, folder, name, original h*).
 * When <data>/packed/<folder><name>.tbt exists the game gets a small token instead of the pixels;
 * the drawing layer uploads the file when it sees the token. No picture ever enters the guest heap. */
enum { TOKEN = 0x4B544254u /* "TBTK" */ };
static char packed_name[128][96];
static FILE *packed_open(const char *name) {
    char path[1300]; const char *dir = getenv("TBP_PACKED"); /* PC tests: the game folder is never written */
    if (dir) snprintf(path, sizeof path, "%s/%s.tbt", dir, name); else snprintf(path, sizeof path, "%s/packed/%s.tbt", host_data_dir, name);
    return fopen(path, "rb");
}
/* The pixels, after the 16 bytes of header. On the Vita the C library reads a few KiB at a time
 * (about 4 MB/s); one call to the system for the whole block is several times faster. */
static size_t read_whole(const char *name, FILE *f, void *to, size_t n) {
#ifdef __vita__
    char path[1300]; snprintf(path, sizeof path, "%s/packed/%s.tbt", host_data_dir, name);
    SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    if (fd >= 0) { int got = sceIoPread(fd, to, n, 16); sceIoClose(fd); if (got > 0) return (size_t)got; }
#endif
    (void)name; return fread(to, 1, n, f);
}
static void load_image(Cpu *c) {
    static int next; static GuestFn original;
    char name[96]; uint32_t head[4];
    snprintf(name, sizeof name, "%s%s", STR(ARG(c, 2)), STR(ARG(c, 3)));
    for (char *q = name; *q; q++) if (*q == '\\') *q = '/';
    if (!strncmp(name, "Content/", 8)) memmove(name, name + 8, strlen(name) - 7); /* the prefix comes in either part */
    FILE *f = gl_direct() ? NULL : packed_open(name);
    if (!f || fread(head, 4, 4, f) != 4) {
        if (f) fclose(f);
        trace("image %s: not packed", name);
        if (!original) original = guest_lifted(0x00439ad0u);
        original(c); return;
    }
    fclose(f);
    int k = 0; while (k < next && strcmp(packed_name[k], name)) k++;
    if (k == next && next < 127) snprintf(packed_name[next++], sizeof packed_name[0], "%s", name);
    uint32_t t = heap_alloc(32, 1);
    wr32(t, TOKEN); wr32(t + 4, (uint32_t)k); wr32(t + 8, head[2]); wr32(t + 12, head[3]);
    wr32(ARG(c, 0), t); wr32(ARG(c, 1), head[2]); wr32(c->ecx.d, head[3]); wr32(c->edx.d, head[2]); wr32(ARG(c, 4), head[3]);
    ret_cdecl(c, 0);
}
/* Which packed picture the pixels stand for (1 and up), 0 if they are ordinary pixels. */
int image_packed_number(uint32_t guest_pixels) {
    return guest_pixels && rd32(guest_pixels) == TOKEN ? 1 + (int)(rd32(guest_pixels + 4) & 127) : 0;
}
/* The pixels behind a token: *indexed says palette (1024 bytes) + indices, or plain RGBA. free() it. */
void *image_packed(uint32_t guest_pixels, uint32_t w, uint32_t h, int *indexed) {
    if (!guest_pixels || rd32(guest_pixels) != TOKEN || rd32(guest_pixels + 8) != w || rd32(guest_pixels + 12) != h) return NULL;
    const char *name = packed_name[rd32(guest_pixels + 4) & 127]; uint32_t head[4];
    FILE *f = packed_open(name); if (!f) return NULL;
    void *px = NULL; size_t n = 0;
    if (fread(head, 4, 4, f) == 4) {
        *indexed = head[1] == 1; n = (size_t)w * h * (*indexed ? 1 : 4) + (*indexed ? 1024 : 0);
        px = malloc(n);
        if (px && read_whole(name, f, px, n) != n) { free(px); px = NULL; }
    }
    fclose(f);
    if (!px) trace("# image %s: cannot read %u bytes", name, (unsigned)n);
    return px;
}
void image_native_init(void) { guest_intercept(0x00437cc0u, decode_file); guest_intercept(0x00439ad0u, load_image); }
