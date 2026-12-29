/* Reproductor del banco convertido. Las curvas (posición, golpe recibido) salen de medir el motor de
 * sonido original en el PC. Efectos en memoria; la música se carga entera por pista, en ADPCM. */
#include "host.h"
#include "mixer.h"
#include <math.h>
#include <stdlib.h>

#define MAX_EVENTS 128
#define MAX_SOUNDS 160
#define VOICES 48
#define BLOCK 1024
#define CHUNK 512

typedef struct {
    char path[64]; uint8_t music, flags, layers, pad;
    float gain, st_lo, st_hi, st_base, st_per;
    uint16_t n[2], pad2; uint16_t pick[2][12];
} Event;
typedef struct { uint32_t offset, bytes, frames; uint8_t channels, codec, pad[2]; } Sound;
_Static_assert(sizeof(Event) == 144 && sizeof(Sound) == 16, "igual que en pack_sound.py");
enum { LOOP = 1, POSITIONAL = 2, DAMAGE = 4 };

typedef struct {
    int16_t *data; uint32_t frames; int channels, codec, sound;
    uint64_t pos;                 /* 32.32 */
    int block;                    /* bloque ADPCM descomprimido en cache */
    int16_t cache[BLOCK * 2];
} Layer;
typedef struct {
    uint32_t id; int event, live, stopping;
    float param[4], volume, random_st;
    float gain_l, gain_r;         /* lo aplicado en el último trozo, para no dar chasquidos */
    int fresh;
    Layer layer[2]; int layers;
    float z[2][2][2];             /* filtro: etapa, canal, estado */
} Voice;

static Event events[MAX_EVENTS];
static Sound sounds[MAX_SOUNDS];
static int16_t *loaded[MAX_SOUNDS];
static unsigned n_events, n_sounds, next_id = 1;
static Voice voices[VOICES];
static float bus_volume[2] = {1, 1};
static FILE *file;
static uint32_t rng = 0x2545F491u;
static uint64_t mix_us, mix_frames;
static int peak_voices;

static float random01(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (rng >> 8) * (1.0f / 16777216.0f); }

static int16_t *read_sound(unsigned i) {
    int16_t *p = malloc(sounds[i].bytes);
    if (p && (fseek(file, (long)sounds[i].offset, SEEK_SET) || fread(p, 1, sounds[i].bytes, file) != sounds[i].bytes)) { free(p); p = NULL; }
    if (!p) trace("# [RAM-bound] sound %u not loaded (%u KiB)", i, sounds[i].bytes / 1024);
    return p;
}

int mixer_init(const char *pack) {
    struct { char magic[4]; uint32_t events, sounds; } head;
    file = fopen(pack, "rb");
    if (!file) { trace("# no sound: %s is missing", pack); return 0; }
    if (fread(&head, sizeof head, 1, file) != 1 || memcmp(head.magic, "TBS1", 4) || head.events > MAX_EVENTS || head.sounds > MAX_SOUNDS
        || fread(events, sizeof *events, head.events, file) != head.events || fread(sounds, sizeof *sounds, head.sounds, file) != head.sounds) {
        trace("# no sound: %s is not a sound pack", pack); fclose(file); file = NULL; return 0;
    }
    n_events = head.events; n_sounds = head.sounds;
    for (unsigned e = 0; e < n_events; e++)
        for (int l = 0; l < 2; l++) for (int k = 0; k < 12; k++)
            if (events[e].layers > 2 || events[e].n[l] > 12 || (k < events[e].n[l] && events[e].pick[l][k] >= n_sounds)) {
                trace("# no sound: %s is damaged", pack); fclose(file); file = NULL; return 0;
            }
    uint8_t music[MAX_SOUNDS] = {0};
    for (unsigned e = 0; e < n_events; e++)
        if (events[e].music) for (int l = 0; l < 2; l++) for (int k = 0; k < events[e].n[l]; k++) music[events[e].pick[l][k]] = 1;
    uint32_t total = 0;
    for (unsigned i = 0; i < n_sounds; i++)
        if (!music[i] && (loaded[i] = read_sound(i))) total += sounds[i].bytes;
    trace("# sound: %u events, %u sounds, effects in memory %u KiB", n_events, n_sounds, total / 1024);
    audio_start();
    return 1;
}

int mixer_event(const char *path) {
    for (unsigned e = 0; e < n_events; e++) if (!strcmp(events[e].path, path)) return (int)e;
    return -1;
}

/* La música no usada se suelta antes de cargar otra: como mucho hay dos pistas a la vez. */
static int16_t *music_data(unsigned i, const Voice *starting) {
    if (loaded[i]) return loaded[i];
    audio_lock();
    for (unsigned k = 0; k < n_events; k++) {
        if (!events[k].music) continue;
        for (int l = 0; l < 2; l++) for (int c = 0; c < events[k].n[l]; c++) {
            unsigned s = events[k].pick[l][c]; int used = 0;
            for (int j = 0; j < starting->layers; j++) used |= starting->layer[j].sound == (int)s; /* la que se está montando */
            for (int v = 0; v < VOICES; v++) if (voices[v].live) for (int j = 0; j < voices[v].layers; j++) used |= voices[v].layer[j].sound == (int)s;
            if (!used && loaded[s]) { free(loaded[s]); loaded[s] = NULL; }
        }
    }
    audio_unlock();
    return loaded[i] = read_sound(i);
}

static Voice *find(uint32_t id) {
    if (id) for (int v = 0; v < VOICES; v++) if (voices[v].live && voices[v].id == id) return &voices[v];
    return NULL;
}

uint32_t mixer_start(int e, const float param[4], float volume) {
    if (e < 0 || (unsigned)e >= n_events) return 0;
    const Event *ev = &events[e];
    Voice v;
    memset(&v, 0, sizeof v);
    v.event = e; v.live = 1; v.fresh = 1; v.volume = volume;
    memcpy(v.param, param, sizeof v.param);
    v.random_st = ev->st_lo + (ev->st_hi - ev->st_lo) * random01();
    for (int l = 0; l < ev->layers; l++) {
        if (!ev->n[l]) continue;
        unsigned s = ev->pick[l][(unsigned)(random01() * ev->n[l]) % ev->n[l]];
        Layer *y = &v.layer[v.layers];
        y->data = ev->music ? music_data(s, &v) : loaded[s];
        if (!y->data) continue;
        y->sound = (int)s; y->frames = sounds[s].frames; y->channels = sounds[s].channels; y->codec = sounds[s].codec; y->block = -1;
        v.layers++;
    }
    if (!v.layers) return 0;
    audio_lock();
    Voice *slot = NULL, *old = NULL;
    for (int i = 0; i < VOICES && !slot; i++) {
        if (!voices[i].live) slot = &voices[i];
        else if (!(events[voices[i].event].flags & LOOP) && (!old || voices[i].id < old->id)) old = &voices[i];
    }
    if (!slot) slot = old ? old : &voices[0];
    v.id = next_id++;
    *slot = v;
    audio_unlock();
    return v.id;
}

void mixer_stop(uint32_t id) { audio_lock(); Voice *v = find(id); if (v) v->stopping = 1; audio_unlock(); }
int mixer_playing(uint32_t id) { audio_lock(); Voice *v = find(id); int r = v && !v->stopping; audio_unlock(); return r; }
void mixer_set(uint32_t id, const float param[4], float volume) {
    audio_lock();
    Voice *v = find(id);
    if (v) { memcpy(v->param, param, sizeof v->param); v->volume = volume; }
    audio_unlock();
}
void mixer_bus(int music, float volume) { audio_lock(); bus_volume[music != 0] = volume; audio_unlock(); }

/* ---- curvas medidas en el motor original ------------------------------------------------------ */
static float curve(const float (*p)[2], int n, float x) {
    if (x <= p[0][0]) return p[0][1];
    for (int i = 1; i < n; i++)
        if (x <= p[i][0]) return p[i - 1][1] + (p[i][1] - p[i - 1][1]) * (x - p[i - 1][0]) / (p[i][0] - p[i - 1][0]);
    return p[n - 1][1];
}
static void position(float px, float py, float *l, float *r) {
    static const float near_[][2] = {{0.5f, 1}, {0.7f, 1.058f}, {0.85f, 1.208f}, {1, 1.321f}, {1.2f, 1.412f}, {1.3f, 1.431f},
                                     {1.4f, 0.988f}, {1.5f, 0.463f}, {1.75f, 0.054f}, {2, 0}};
    static const float far_[][2] = {{0.5f, 1}, {0.7f, 0.954f}, {0.85f, 0.762f}, {1, 0.549f}, {1.2f, 0.24f}, {1.3f, 0.08f}, {1.4f, 0}};
    static const float high[][2] = {{1, 1}, {1.1f, 0.62f}, {1.25f, 0.3f}, {1.4f, 0.145f}, {1.5f, 0.085f}, {1.75f, 0.011f}, {2, 0}};
    float ax = fabsf(px), up = curve(high, 7, fabsf(py)), n = curve(near_, 10, ax) * up, f = curve(far_, 7, ax) * up;
    *l = px > 0 ? f : n;
    *r = px > 0 ? n : f;
}
/* Al recibir daño la música se apaga: paso bajo de 4.º orden. */
static float cutoff(float damage) {
    static const float p[][2] = {{0, 24000}, {0.25f, 9500}, {0.5f, 4000}, {0.75f, 2200}, {1, 1300}};
    return curve(p, 5, damage);
}
static void lowpass(float *buf, int frames, float hz, float z[2][2][2]) {
    static const float q[2] = {0.5412f, 1.3066f};
    float w = 6.2831853f * hz / 48000.0f, cs = cosf(w), sn = sinf(w);
    for (int s = 0; s < 2; s++) {
        float alpha = sn / (2 * q[s]), a0 = 1 + alpha, b1 = (1 - cs) / a0, b0 = b1 * 0.5f, a1 = -2 * cs / a0, a2 = (1 - alpha) / a0;
        for (int ch = 0; ch < 2; ch++) {
            float z1 = z[s][ch][0], z2 = z[s][ch][1];
            for (int i = 0; i < frames; i++) {
                float x = buf[i * 2 + ch], y = b0 * x + z1;
                z1 = b1 * x - a1 * y + z2;
                z2 = b0 * x - a2 * y;
                buf[i * 2 + ch] = y;
            }
            z[s][ch][0] = z1; z[s][ch][1] = z2;
        }
    }
}

/* ---- lectura de muestras ---------------------------------------------------------------------- */
static void decode(Layer *y, int block) {
    static const int16_t steps[89] = {7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66,
        73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
        876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894,
        6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
    static const int8_t moves[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
    int ch = y->channels;
    const uint8_t *base = (const uint8_t *)y->data + (size_t)block * ch * (4 + BLOCK / 2);
    for (int c = 0; c < ch; c++) {
        const uint8_t *h = base + c * 4, *d = base + ch * 4 + c * (BLOCK / 2);
        int pred = (int16_t)(h[0] | (h[1] << 8)), index = h[2];
        for (int k = 0; k < BLOCK; k++) {
            int code = (d[k >> 1] >> ((k & 1) * 4)) & 15, step = steps[index];
            int delta = step >> 3;
            if (code & 4) delta += step;
            if (code & 2) delta += step >> 1;
            if (code & 1) delta += step >> 2;
            pred += code & 8 ? -delta : delta;
            pred = pred < -32768 ? -32768 : pred > 32767 ? 32767 : pred;
            index += moves[code & 7];
            index = index < 0 ? 0 : index > 88 ? 88 : index;
            y->cache[k * ch + c] = (int16_t)pred;
        }
    }
    y->block = block;
}
static inline void frame_at(Layer *y, uint32_t i, int *l, int *r) {
    const int16_t *p;
    if (y->codec) {
        int block = (int)(i / BLOCK);
        if (block != y->block) decode(y, block);
        p = y->cache + (i % BLOCK) * y->channels;
    } else {
        p = y->data + (size_t)i * y->channels;
    }
    *l = p[0];
    *r = p[y->channels - 1];
}

/* Suma la capa en buf; devuelve 0 cuando se acaba. Sin volumen solo avanza. */
static int layer_mix(Layer *y, float *buf, int frames, uint64_t step, int loop, float gl, float gr, float dl, float dr) {
    uint64_t end = (uint64_t)y->frames << 32;
    if (gl == 0 && gr == 0 && dl == 0 && dr == 0) {
        y->pos += step * (uint64_t)frames;
        if (y->pos >= end) { if (!loop) return 0; y->pos %= end; }
        return 1;
    }
    for (int i = 0; i < frames; i++, gl += dl, gr += dr) {
        if (y->pos >= end) { if (!loop) return 0; y->pos -= end; }
        uint32_t at = (uint32_t)(y->pos >> 32), frac = (uint32_t)y->pos;
        int l, r;
        frame_at(y, at, &l, &r);
        if (frac) {
            int l2 = l, r2 = r;
            if (at + 1 < y->frames) frame_at(y, at + 1, &l2, &r2);
            else if (loop) frame_at(y, 0, &l2, &r2);
            float t = (float)(frac >> 8) * (1.0f / 16777216.0f);
            buf[i * 2] += ((float)l + (float)(l2 - l) * t) * gl;
            buf[i * 2 + 1] += ((float)r + (float)(r2 - r) * t) * gr;
        } else {
            buf[i * 2] += (float)l * gl;
            buf[i * 2 + 1] += (float)r * gr;
        }
        y->pos += step;
    }
    return 1;
}

static void voice_mix(Voice *v, float *out, int frames) {
    const Event *ev = &events[v->event];
    float l = 1, r = 1, g = ev->gain * v->volume * bus_volume[ev->music];
    if (ev->flags & POSITIONAL) position(v->param[0], v->param[1], &l, &r);
    l *= g; r *= g;
    if (v->stopping) l = r = 0;
    if (v->fresh) { v->gain_l = l; v->gain_r = r; v->fresh = 0; }
    float st = v->random_st;
    if (ev->st_per != 0) st += ev->st_base + ev->st_per * v->param[2];
    uint64_t step = st == 0 ? 1ull << 32 : (uint64_t)(powf(2.0f, st / 12.0f) * 4294967296.0f);
    float dl = (l - v->gain_l) / (float)frames, dr = (r - v->gain_r) / (float)frames;
    static float own[CHUNK * 2];
    float *buf = out, hz = (ev->flags & DAMAGE) ? cutoff(v->param[3]) : 24000;
    int filtered = hz < 20000;
    if (filtered) { memset(own, 0, (size_t)frames * 2 * sizeof *own); buf = own; }
    else memset(v->z, 0, sizeof v->z);
    int alive = 0;
    for (int i = 0; i < v->layers; i++) {
        Layer *y = &v->layer[i];
        if (!y->frames) continue;
        if (layer_mix(y, buf, frames, step, ev->flags & LOOP, v->gain_l, v->gain_r, dl, dr)) alive = 1;
        else y->frames = 0;
    }
    if (filtered) {
        lowpass(own, frames, hz, v->z);
        for (int i = 0; i < frames * 2; i++) out[i] += own[i];
    }
    v->gain_l = l; v->gain_r = r;
    if (!alive || v->stopping) v->live = 0;
}

void mixer_render(int16_t *out, int total) {
    static float sum[CHUNK * 2];
    uint64_t t0 = platform_ticks_us();
    while (total > 0) {
        int frames = total < CHUNK ? total : CHUNK, count = 0;
        memset(sum, 0, (size_t)frames * 2 * sizeof *sum);
        audio_lock();
        for (int v = 0; v < VOICES; v++) if (voices[v].live) { voice_mix(&voices[v], sum, frames); count++; }
        audio_unlock();
        if (count > peak_voices) peak_voices = count;
        for (int i = 0; i < frames * 2; i++) {
            float s = sum[i];
            out[i] = (int16_t)(s > 32767 ? 32767 : s < -32768 ? -32768 : s);
        }
        out += frames * 2; total -= frames; mix_frames += (unsigned)frames;
    }
    mix_us += platform_ticks_us() - t0;
}

void mixer_report(char *out, int size) {
    /* tiempo de mezcla repartido por imagen de 1/60 s (800 muestras) */
    float ms = mix_frames ? (float)mix_us / 1000.0f * 800.0f / (float)mix_frames : 0;
    snprintf(out, (size_t)size, "audio %.2f ms/frame, %d voices", ms, peak_voices);
    mix_us = mix_frames = 0; peak_voices = 0;
}
