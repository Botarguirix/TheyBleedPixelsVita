/* Toca un evento con el reproductor propio y escribe el PCM: mixer_bench <sound.tbs> <salida> <segundos> <evento> [PosX PosY Pitch Damage] */
#include "host.h"
#include "mixer.h"
#include <stdarg.h>
#include <stdlib.h>
void trace(const char *fmt, ...) { va_list a; va_start(a, fmt); vfprintf(stderr, fmt, a); va_end(a); fputc('\n', stderr); }
uint64_t platform_ticks_us(void) { return 0; }
void audio_start(void) {}
void audio_lock(void) {}
void audio_unlock(void) {}
int main(int argc, char **argv) {
    if (argc < 5 || !mixer_init(argv[1])) return 2;
    float p[4] = {0};
    for (int i = 0; i < 4 && 5 + i < argc; i++) p[i] = (float)atof(argv[5 + i]);
    if (!mixer_start(mixer_event(argv[4]), p, 1)) return 3;
    FILE *f = fopen(argv[2], "wb");
    static int16_t b[512 * 2];
    for (int left = atoi(argv[3]) * 48000; left > 0; left -= 512) { mixer_render(b, 512); fwrite(b, 4, 512, f); }
    fclose(f);
    return 0;
}
