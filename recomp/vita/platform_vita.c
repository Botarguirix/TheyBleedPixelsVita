/* Vita side of the host: clock, log, frame loop, screen start-up, reports.
 * Files looked at only by the test build (-DTBP_TEST), in ux0:data/theybleedpixels/:
 *   pad.txt   frame:button:hold,...   scripted pad (names in sdl_vita.c)
 *   shots.txt  a,b,c                   saves shot-<frame>.bmp
 *   novid.txt                        the game's own "videos off" */
#include "host.h"
#include "mixer.h"
#include <psp2/appmgr.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>
#include <stdlib.h>
#include <vitaGL.h>
#include <vitashark.h>

int _newlib_heap_size_user = 64 * 1024 * 1024; /* host mallocs: display lists, fonts, one packed picture at a time, sound (18 MiB of effects + music tracks of 6 MiB) */
unsigned int sceUserMainThreadStackSize = 2 * 1024 * 1024;

unsigned long long frame_count;
int host_test_file(const char *name);
extern int screen_w, screen_h;
static uint64_t work_us, wait_us, worst_us, frame_t0;

uint64_t platform_ticks_us(void) { return sceKernelGetProcessTimeWide(); }
int perf_mode; uint64_t perf_draw_us;       /* test build: where the frame goes */
static uint64_t perf_sleep_us;
static SceUID perf_main = -1;
void platform_sleep_ms(uint32_t ms) {
    uint64_t t = sceKernelGetProcessTimeWide();
    sceKernelDelayThread(ms * 1000u);
    if (sceKernelGetThreadId() == perf_main) perf_sleep_us += sceKernelGetProcessTimeWide() - t;
}
uint64_t game_ticks_us(void) { return platform_ticks_us(); }
void game_delay(uint32_t ms) { platform_sleep_ms(ms); }
int gl_direct(void) { return 0; }
void gl_init(void) {}
#ifdef TBP_TEST
void platform_log(const char *line) { sceClibPrintf("TBP| %s\n", line); }
#else
void platform_log(const char *line) { (void)line; }
#endif
int host_stats(void) { return 0; }

/* Raises the clocks only when they are below the normal maximum: the user sets 500 MHz outside. */
static void clocks(void) {
    int arm = scePowerGetArmClockFrequency();
    if (arm < 444) scePowerSetArmClockFrequency(444);
    if (scePowerGetBusClockFrequency() < 222) scePowerSetBusClockFrequency(222);
    if (scePowerGetGpuClockFrequency() < 222) scePowerSetGpuClockFrequency(222);
    if (scePowerGetGpuXbarClockFrequency() < 166) scePowerSetGpuXbarClockFrequency(166);
    trace("# clocks: arm %d (was %d), bus %d, gpu %d, xbar %d MHz", scePowerGetArmClockFrequency(), arm, scePowerGetBusClockFrequency(),
          scePowerGetGpuClockFrequency(), scePowerGetGpuXbarClockFrequency());
}
static void memory(const char *when) {
    SceKernelFreeMemorySizeInfo i; memset(&i, 0, sizeof i); i.size = sizeof i; sceKernelGetFreeMemorySize(&i);
    trace("# free %s: user %u KiB, cdram %u KiB, phycont %u KiB", when, (unsigned)i.size_user / 1024, (unsigned)i.size_cdram / 1024,
          (unsigned)i.size_phycont / 1024);
}
#ifdef TBP_TEST
static void shader_log(const char *text, shark_log_level level, int line) { trace("%sshader message, line %d: %s", level == SHARK_LOG_ERROR ? "# " : "", line, text); }
#endif
void gl_context_created(void) {
    clocks(); memory("before the screen");
    screen_w = 960; screen_h = 544;
    vglSetupRuntimeShaderCompiler(SHARK_OPT_FAST, SHARK_ENABLE, SHARK_ENABLE, SHARK_ENABLE);
    /* Only what is needed: 40 MiB of ordinary memory for vertices, shaders and overflow; 8 + 92 of the 112 MiB of video memory
     * (asking for more than what is left makes the whole request fail); almost none of the third kind,
     * which the video decoder needs (video_vita.c). */
    vglSetDisplayBufferCount(3); vglSetParamBufferSize(8 << 20);
    vglInitWithCustomSizes(0, 960, 544, 40 << 20, 92 << 20, 1 << 20, 0, SCE_GXM_MULTISAMPLE_NONE);
    memory("after the screen");
#ifdef TBP_TEST
    shark_install_log_cb(shader_log);
#endif
    batch_init();
}
#ifdef TBP_TEST
static char *read_text(const char *name) {
    char p[160]; snprintf(p, sizeof p, "ux0:data/theybleedpixels/%s", name);
    FILE *f = fopen(p, "rb"); if (!f) return NULL;
    char *s = calloc(1, 8192); fread(s, 1, 8191, f); fclose(f); return s;
}
static void shot(void) {
    int w = screen_w, h = screen_h; uint8_t *px = malloc((size_t)w * h * 4); char n[160];
    if (!px) { trace("# no memory for a capture"); return; }
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
    snprintf(n, sizeof n, "ux0:data/theybleedpixels/shot-%llu.bmp", frame_count);
    FILE *f = fopen(n, "wb");
    if (f) {
        uint32_t size = (uint32_t)(w * h * 3), head[13] = {54 + size, 0, 54, 40, (uint32_t)w, (uint32_t)h, 0x00180001u, 0, size, 2835, 2835, 0, 0};
        fwrite("BM", 1, 2, f); fwrite(head, 4, 13, f);
        for (int k = 0; k < w * h; k++) { uint8_t r = px[k * 4], g = px[k * 4 + 1], b = px[k * 4 + 2]; px[k * 3] = b; px[k * 3 + 1] = g; px[k * 3 + 2] = r; }
        fwrite(px, 1, size, f); fclose(f); trace("# capture %s", n);
    }
    free(px);
}
#endif
int host_test_file(const char *name) {
#ifdef TBP_TEST
    char *s = read_text(name); free(s); return s != NULL;
#else
    (void)name; return 0;
#endif
}
char *host_test_text(const char *name) {
#ifdef TBP_TEST
    return read_text(name);
#else
    (void)name; return NULL;
#endif
}
/* Called before every swap. Times are measured here: "work" is everything except waiting for the screen. */
void host_frame(Cpu *c) {
    static uint64_t t0; char line[160];
    (void)c; frame_count++;
    if (perf_main < 0) perf_main = sceKernelGetThreadId();
    batch_flush();
#ifdef TBP_TEST
    static char *shots; static int asked; if (!asked) { asked = 1; shots = read_text("shots.txt"); }
    for (const char *s = shots; s && *s; s = strchr(s, ',') ? strchr(s, ',') + 1 : "") if (strtoull(s, NULL, 10) == frame_count) shot();
#endif
    uint64_t now = platform_ticks_us();
    if (frame_t0) { uint64_t w = now - frame_t0; work_us += w; if (w > worst_us) worst_us = w; }
#ifdef TBP_TEST
    /* the slow pictures one by one, written with the next report so the writing does not add to them */
    extern unsigned perf_worst[8]; static struct { unsigned frame, work, draw, worst[8]; } slow[300]; static int nslow, late; static uint64_t draw_seen;
    { uint64_t d = perf_draw_us - draw_seen, w = frame_t0 ? now - frame_t0 : 0; draw_seen = perf_draw_us;
      if (w > 15500 && frame_count > 330) { late++; if (nslow < 300) { slow[nslow].frame = (unsigned)frame_count; slow[nslow].work = (unsigned)w; slow[nslow].draw = (unsigned)d; memcpy(slow[nslow].worst, perf_worst, sizeof perf_worst); nslow++; } }
      perf_worst[0] = 0; }
#endif
    batch_frame_stats(line, sizeof line);
    if (frame_count % 300 == 0) {
        trace("frame %llu: %.1f fps, work %.2f ms (worst %.1f), wait %.2f ms, %s, state %u, heap %u/%u KiB", frame_count, 300e6 / (double)(now - t0), (double)work_us / 300e3,
              (double)worst_us / 1e3, (double)wait_us / 300e3, line, (unsigned)rd32(0x91d060), (unsigned)heap_live_bytes() / 1024, (unsigned)heap_used() / 1024);
        char sound[80]; mixer_report(sound, sizeof sound); trace("frame %llu: %s", frame_count, sound);
        if (frame_count % 1800 == 300) memory("now");
#ifdef TBP_TEST
        trace("frame %llu: mode %d, per frame: draw %.2f ms, sleep %.2f ms, game %.2f ms", frame_count, perf_mode, (double)perf_draw_us / 300e3,
              (double)perf_sleep_us / 300e3, (double)(work_us - perf_draw_us - perf_sleep_us) / 300e3);
        perf_draw_us = perf_sleep_us = 0;
        draw_seen = 0;
        trace("frame %llu: %d slow pictures (over 15.5 ms) in these 300", frame_count, late);
        for (int k = 0; k < nslow; k++) trace("slow %u: %u us, draw %u, worst %u prog %u verts %u box %u%% tex %u target %u, target ready at %u, data ready at %u", slow[k].frame, slow[k].work, slow[k].draw, slow[k].worst[0], slow[k].worst[1], slow[k].worst[2], slow[k].worst[3], slow[k].worst[4], slow[k].worst[5], slow[k].worst[6], slow[k].worst[7]);
        nslow = late = 0;
        /* From frame 1800, with the scene still: 600 frames of each experiment (perf.txt turns them on). */
        static int experiments = -1; if (experiments < 0) experiments = host_test_file("perf.txt");
        if (experiments && frame_count >= 1800) {
            int mode = (int)((frame_count - 1800) / 600 + 1) % 4;
            if (mode != perf_mode) { perf_mode = mode; vglWaitVblankStart(mode != 3); }
        }
#endif
        work_us = wait_us = worst_us = 0; t0 = now;
    }
}
void host_swap(void) {
    uint64_t t = platform_ticks_us();
    vglSwapBuffers(GL_FALSE);
    frame_t0 = platform_ticks_us(); wait_us += frame_t0 - t;
}
void platform_finish(int code) { sceKernelDelayThread(300 * 1000); sceKernelExitProcess(code); }
