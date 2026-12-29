/* The game's videos with the Vita's own player (hardware decoding), from the MP4 files made by
 * recomp/pack_videos.py. The four functions of the game's Theora player are replaced:
 *   0047a6c0 open (ESI = which one) -> number of frames, -1 = no video
 *   0047a8a0 advance -> frames left, negative = over
 *   0047a9f0 draw (float alpha)
 *   0047ab40 close */
#include "host.h"
#include <malloc.h>
#include <psp2/audioout.h>
#include <psp2/avplayer.h>
#include <psp2/gxm.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/sysmodule.h>

static SceAvPlayerHandle player;
static SceUID sound = -1;
static volatile int closing;
static int open, over, seen_active, frames, position;
static uint64_t began, shown;
static unsigned drawn, got; /* for the log */
static volatile unsigned heard, heard_ms; /* sound blocks played, and the time stamp of the last one */

static void *plain_alloc(void *p, uint32_t alignment, uint32_t size) { (void)p; return memalign(alignment, size); }
static void plain_free(void *p, void *ptr) { (void)p; free(ptr); }
/* Frames are read by the graphics chip, and the decoder wants blocks of contiguous memory (11 MiB the
 * largest): that kind first (platform_vita.c leaves it free), video memory if it ever runs out. */
static void *frame_alloc(void *p, uint32_t alignment, uint32_t size) {
    (void)p; void *base = NULL;
    for (int k = 0; k < 2; k++) {
        uint32_t unit = k ? 256 * 1024 : 1024 * 1024, a = alignment > unit ? alignment : unit, bytes = (size + unit - 1) & ~(unit - 1);
        SceKernelAllocMemBlockOpt o = {.size = sizeof o, .attr = SCE_KERNEL_ALLOC_MEMBLOCK_ATTR_HAS_ALIGNMENT, .alignment = a};
        SceUID b = sceKernelAllocMemBlock("tbp_video", k ? SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW : SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW, bytes, k || alignment > unit ? &o : NULL); /* contiguous memory is 1 MiB aligned, and takes no options */
        if (b < 0) { trace("# video: %u KiB, alignment %u, %s memory: %08x", (unsigned)bytes / 1024, (unsigned)alignment, k ? "video" : "contiguous", (unsigned)b); continue; }
        sceKernelGetMemBlockBase(b, &base);
        sceGxmMapMemory(base, bytes, SCE_GXM_MEMORY_ATTRIB_RW);
        trace("video: %u KiB for frames, %s", (unsigned)bytes / 1024, k ? "video memory" : "contiguous memory");
        return base;
    }
    trace("# video: no memory for a frame of %u KiB", (unsigned)size / 1024);
    return NULL;
}
static void frame_free(void *p, void *ptr) {
    (void)p; SceUID b = sceKernelFindMemBlockByAddr(ptr, 0);
    if (b < 0) return;
    sceGxmUnmapMemory(ptr); sceKernelFreeMemBlock(b);
}

/* The player paces the pictures by the sound taken from it. */
static int sound_thread(SceSize n, void *arg) {
    static int16_t buffer[2][8192] __attribute__((aligned(64)));
    int port = -1, grain = 0, rate = 0, k = 0, volume = *(int *)arg; (void)n;
    while (!closing) {
        SceAvPlayerFrameInfo f; memset(&f, 0, sizeof f);
        if (!sceAvPlayerGetAudioData(player, &f)) { sceKernelDelayThread(2000); continue; }
        int channels = f.details.audio.channelCount, samples = channels ? (int)(f.details.audio.size / (2u * (unsigned)channels)) : 0;
        if (samples <= 0 || f.details.audio.size > sizeof buffer[0]) continue;
        SceAudioOutMode mode = channels == 1 ? SCE_AUDIO_OUT_MODE_MONO : SCE_AUDIO_OUT_MODE_STEREO;
        if (port < 0) {
            port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM, samples, (int)f.details.audio.sampleRate, mode);
            if (port < 0) { trace("# video: no audio port: %08x", (unsigned)port); break; }
            int v[2] = {volume, volume}; sceAudioOutSetVolume(port, SCE_AUDIO_VOLUME_FLAG_L_CH | SCE_AUDIO_VOLUME_FLAG_R_CH, v);
        } else if (samples != grain || (int)f.details.audio.sampleRate != rate) sceAudioOutSetConfig(port, samples, (int)f.details.audio.sampleRate, mode);
        grain = samples; rate = (int)f.details.audio.sampleRate;
        memcpy(buffer[k], f.pData, f.details.audio.size);
        heard++; heard_ms = (unsigned)f.timeStamp;
        sceAudioOutOutput(port, buffer[k]); k ^= 1;
    }
    if (port >= 0) { sceAudioOutOutput(port, NULL); sceAudioOutReleasePort(port); }
    return 0;
}

/* The game opens a video early (the introduction, at start-up) and only later asks for its first
 * frame: the player starts at that moment, so nothing sounds before. */
static char path[1200];
static int playing;
static void shut(void) {
    if (!open) return;
    open = 0;
    if (!playing) return;
    playing = 0;
    trace("video: closed after %u ms, %u draws, %u pictures", (unsigned)((platform_ticks_us() - began) / 1000), drawn, got);
    batch_video(NULL, 0, 0, -1); /* the chip must finish with the last frame before it is freed */
    closing = 1;
    if (sound >= 0) { sceKernelWaitThreadEnd(sound, NULL, NULL); sceKernelDeleteThread(sound); sound = -1; }
    sceAvPlayerStop(player); sceAvPlayerClose(player);
}
static int start(uint32_t which) {
    if (!rd32(0x004D248Cu) || which - 1 > 9) return -1;
    shut();
    char name[64];
    snprintf(name, sizeof name, "%s", STR(rd32(0x004D289Cu + which * 4)));
    char *dot = strrchr(name, '.'); if (dot) *dot = 0;
    snprintf(path, sizeof path, "%s/video/%s.mp4", host_data_dir, name);
    FILE *file = fopen(path, "rb"); if (!file) { trace("# video: missing %s", path); return -1; }
    fclose(file);
    open = 1; over = seen_active = position = 0; drawn = got = 0; heard = heard_ms = 0;
    frames = (int)rd32(0x004BDF9Cu + which * 4);
    trace("video %s: %d frames", name, frames);
    return frames;
}
static int begin(void) {
    static int loaded; if (!loaded) { loaded = 1; sceSysmoduleLoadModule(SCE_SYSMODULE_AVPLAYER); }
    SceAvPlayerInitData d; memset(&d, 0, sizeof d);
    d.memoryReplacement = (SceAvPlayerMemReplacement){NULL, plain_alloc, plain_free, frame_alloc, frame_free};
    d.basePriority = 0xA0; d.numOutputVideoFrameBuffers = 3; d.autoStart = SCE_TRUE;
    player = sceAvPlayerInit(&d);
    if (!player || ((unsigned)player & 0xFFFF0000u) == 0x806A0000u) { trace("# video: no player: %08x", (unsigned)player); return 0; }
    int r = sceAvPlayerAddSource(player, path);
    if (r < 0) { trace("# video: cannot play %s: %08x", path, (unsigned)r); sceAvPlayerClose(player); return 0; }
    playing = 1; closing = 0; began = platform_ticks_us();
    static int volume; volume = rd32(0x004D7418u) ? (int)(SCE_AUDIO_VOLUME_0DB * 0.5076f) : 0; /* the game's own video volume */
    sound = sceKernelCreateThread("tbp_video_sound", sound_thread, 0x10000100 - 32, 0x4000, 0, SCE_KERNEL_CPU_MASK_USER_2, NULL);
    if (sound >= 0) sceKernelStartThread(sound, sizeof volume, &volume);
    return 1;
}
static int advance(void) {
    if (!open || over) return -1;
    if (!playing && !begin()) { over = 1; return -1; }
    uint64_t ms = (platform_ticks_us() - began) / 1000;
    int active = sceAvPlayerIsActive(player);
    seen_active |= active;
    /* by the clock, as the original: counted from the first picture, the player takes a moment to start */
    if (got) position = (int)((platform_ticks_us() - shown) * 30 / 1000000);
    if ((seen_active && !active) || (!got && ms > 3000) || position >= frames) {
        over = 1; position = frames; trace("video: over after %u ms, %u draws, %u pictures", (unsigned)ms, drawn, got); return 0;
    }
    static unsigned calls; calls++;
    if (calls % (ms < 8000 ? 60 : 300) == 0) trace("video: %u ms, %u draws, %u pictures, %u sounds (at %u ms)", (unsigned)ms, drawn, got, heard, heard_ms);
    return frames - position;
}

static void v_start(Cpu *c) { ret_cdecl(c, (uint32_t)start(c->esi.d)); }
static void v_advance(Cpu *c) { ret_cdecl(c, (uint32_t)advance()); }
static void v_draw(Cpu *c) {
    if (open && playing) {
        float alpha = argf(c, 0); SceAvPlayerFrameInfo f; memset(&f, 0, sizeof f);
        drawn++;
        if (sceAvPlayerGetVideoData(player, &f)) {
            if (!got++) { shown = platform_ticks_us(); trace("video: first picture %ux%u at %p", (unsigned)f.details.video.width, (unsigned)f.details.video.height, f.pData); }
            batch_video(f.pData, (int)f.details.video.width, (int)f.details.video.height, alpha);
        } else batch_video(NULL, 0, 0, alpha);
    }
    ret_cdecl(c, 0);
}
static void v_close(Cpu *c) { shut(); ret_cdecl(c, 0); }
void video_native_init(void) {
    guest_intercept(0x0047a6c0u, v_start); guest_intercept(0x0047a8a0u, v_advance);
    guest_intercept(0x0047a9f0u, v_draw); guest_intercept(0x0047ab40u, v_close);
}
