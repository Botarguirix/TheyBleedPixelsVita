/* Sound output on the Vita: its own thread, on a core the game does not use. */
#include "host.h"
#include "mixer.h"
#include <psp2/audioout.h>
#include <psp2/kernel/threadmgr.h>
#define GRAIN 512
static SceUID mutex = -1;
static int port = -1;
static int audio_thread(SceSize n, void *arg) {
    static int16_t buffer[2][GRAIN * 2] __attribute__((aligned(64)));
    (void)n; (void)arg;
    for (int k = 0;; k ^= 1) {
        mixer_render(buffer[k], GRAIN);
        sceAudioOutOutput(port, buffer[k]); /* returns when the previous block is being played */
    }
    return 0;
}
void audio_start(void) {
    mutex = sceKernelCreateMutex("tbp_audio", 0, 0, NULL);
    port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, GRAIN, 48000, SCE_AUDIO_OUT_MODE_STEREO);
    if (port < 0) { trace("# no audio port: %08x", (unsigned)port); return; }
    SceUID t = sceKernelCreateThread("tbp_mixer", audio_thread, 0x10000100 - 32, 0x8000, 0, SCE_KERNEL_CPU_MASK_USER_2, NULL);
    if (t >= 0) sceKernelStartThread(t, 0, NULL);
    else trace("# no audio thread: %08x", (unsigned)t);
}
void audio_lock(void) { if (mutex >= 0) sceKernelLockMutex(mutex, 1, NULL); }
void audio_unlock(void) { if (mutex >= 0) sceKernelUnlockMutex(mutex, 1); }
