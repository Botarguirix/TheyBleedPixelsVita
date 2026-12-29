/* Sound output on the PC. TBP_AUDIO_DUMP=<file> also writes what is played (raw 48 kHz stereo);
 * TBP_MUTE=1 keeps the speakers quiet (automated runs). */
#include "mixer.h"
#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static SDL_AudioDeviceID device;
static FILE *dump;
static void fill(void *u, Uint8 *stream, int bytes) {
    (void)u;
    mixer_render((int16_t *)stream, bytes / 4);
    if (dump) fwrite(stream, 1, (size_t)bytes, dump);
    if (getenv("TBP_MUTE")) memset(stream, 0, (size_t)bytes);
}
void audio_start(void) {
    const char *path = getenv("TBP_AUDIO_DUMP");
    if (path) dump = fopen(path, "wb");
    SDL_AudioSpec want = {.freq = 48000, .format = AUDIO_S16SYS, .channels = 2, .samples = 512, .callback = fill};
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) || !(device = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0))) return;
    SDL_PauseAudioDevice(device, 0);
}
void audio_lock(void) { if (device) SDL_LockAudioDevice(device); }
void audio_unlock(void) { if (device) SDL_UnlockAudioDevice(device); }
