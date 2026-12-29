/* Reproductor propio del banco de sonido convertido (recomp/pack_sound.py). Salida: 48 kHz estéreo.
 * El juego da órdenes desde su hilo; mixer_render corre en el hilo de sonido. */
#ifndef TBP_MIXER_H
#define TBP_MIXER_H
#include <stdint.h>

int mixer_init(const char *pack);                 /* 0 = sin sonido (no está el archivo) */
int mixer_event(const char *path);                /* -1 si no existe */
uint32_t mixer_start(int event, const float param[4], float volume);  /* parámetros: PosX, PosY, Pitch, Damage */
void mixer_stop(uint32_t voice);
int mixer_playing(uint32_t voice);
void mixer_set(uint32_t voice, const float param[4], float volume);
void mixer_bus(int music, float volume);
void mixer_render(int16_t *out, int frames);
void mixer_report(char *out, int size);           /* voces y tiempo de mezcla desde el último informe */

/* De la plataforma: un candado y un hilo que llama a mixer_render y lo manda a los altavoces. */
void audio_start(void);
void audio_lock(void);
void audio_unlock(void);
#endif
