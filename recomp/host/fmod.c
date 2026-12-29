/* FMOD Studio 1.10 surface (stdcall) over our own player (mixer.c). Without the converted sound
 * pack it stays silent but keeps the states the game asks about. User PCM streams (the videos'
 * audio) are drained at their real rate so the queue never grows. */
#include "host.h"
#include "mixer.h"
#include <stdlib.h>
typedef struct { uint32_t cb, user, rate, channels, buffer, playing; uint64_t t0, sent; } Sound;
typedef struct { char path[96]; int mix; uint64_t starts; } Event;
typedef struct { Event *ev; int playing; uint32_t voice; float volume, param[4]; } Inst;
typedef struct { Inst *inst; int which; } Param;
static const char *const param_names[4] = {"PosX", "PosY", "Pitch", "Damage"};
static int sound_on;
static Sound *sounds[8];
static Event events[256];
static float bus_volume[2] = {1, 1};
#define OK(n) ret_stdcall(c, 0, n)
API(ok1) { OK(1); } API(ok2) { OK(2); } API(ok4) { OK(4); }
API(Create) { static int sys; wr32(ARG(c, 0), object_new(&sys)); OK(2); }
API(GetLowLevel) { static int low; wr32(ARG(c, 1), object_new(&low)); OK(2); }
API(Initialize) {
    static int done;
    if (!done) {
        done = 1;
        char path[1100];
        const char *p = getenv("TBP_SOUND");    /* PC tests: the game folder is read only */
        if (!p) { snprintf(path, sizeof path, "%s/sound.tbs", host_data_dir); p = path; }
        sound_on = mixer_init(p);
    }
    OK(5);
}
API(GetNumDrivers) { wr32(ARG(c, 1), 1); OK(2); }
API(GetDriverInfo) { /* sys, id, name, len, guid, rate, mode, channels */
    if (ARG(c, 2)) snprintf(STR(ARG(c, 2)), ARG(c, 3), "Vita");
    if (ARG(c, 5)) wr32(ARG(c, 5), 48000);
    if (ARG(c, 6)) wr32(ARG(c, 6), 3);
    if (ARG(c, 7)) wr32(ARG(c, 7), 2);
    OK(8);
}
API(RegisterOutput) { wr32(ARG(c, 2), 1); OK(3); }
API(LoadBankFile) { static int bank[8]; static int n; trace("bank %s", STR(ARG(c, 1))); wr32(ARG(c, 3), object_new(&bank[n++ & 7])); OK(4); }
API(GetBus) { wr32(ARG(c, 2), object_new(&bus_volume[strstr(STR(ARG(c, 1)), "Music") != NULL])); OK(3); }
API(BusGetVolume) { float *v = object_get(ARG(c, 0)); if (ARG(c, 1)) memcpy(G(ARG(c, 1)), v, 4); if (ARG(c, 2)) memcpy(G(ARG(c, 2)), v, 4); OK(3); }
API(BusSetVolume) { float *v = object_get(ARG(c, 0)); if (v) { *v = argf(c, 1); mixer_bus(v == &bus_volume[1], *v); } OK(2); }
API(GetEvent) {
    const char *p = STR(ARG(c, 1));
    for (int i = 0; i < 256; i++) {
        if (!events[i].path[0]) { snprintf(events[i].path, sizeof events[i].path, "%s", p); events[i].mix = sound_on ? mixer_event(p) : -1; }
        if (!strcmp(events[i].path, p)) { wr32(ARG(c, 2), object_new(&events[i])); break; }
    }
    OK(3);
}
API(CreateInstance) {
    Inst *i = calloc(1, sizeof *i); i->ev = object_get(ARG(c, 0)); i->volume = 1;
    i->param[0] = i->param[1] = -2; /* PosX, PosY: el banco los deja fuera de pantalla (mudo) hasta que el juego los pone */
    wr32(ARG(c, 1), object_new(i)); OK(2);
}
/* A released instance keeps sounding until it ends, as in FMOD. */
static Param *params[64];
API(InstRelease) {
    Inst *i = object_get(ARG(c, 0)); object_free(ARG(c, 0));
    for (int k = 0; k < 64; k++) if (params[k] && params[k]->inst == i) params[k]->inst = NULL;
    free(i); OK(1);
}
API(InstStart) {
    Inst *i = object_get(ARG(c, 0));
    if (i) {
        i->playing = strstr(i->ev->path, "MUSIC") != NULL; i->ev->starts++;
        if (sound_on) { mixer_stop(i->voice); i->voice = mixer_start(i->ev->mix, i->param, i->volume); }
        trace("frame %llu: start %s", frame_count, i->ev->path);
    }
    OK(1);
}
API(InstStop) { Inst *i = object_get(ARG(c, 0)); if (i) { i->playing = 0; mixer_stop(i->voice); i->voice = 0; } OK(2); }
API(InstState) { /* 0 playing, 2 stopped */
    Inst *i = object_get(ARG(c, 0));
    int on = i && (sound_on ? mixer_playing(i->voice) : i->playing);
    wr32(ARG(c, 1), on ? 0 : 2); OK(2);
}
API(InstSetVolume) { Inst *i = object_get(ARG(c, 0)); if (i) { i->volume = argf(c, 1); mixer_set(i->voice, i->param, i->volume); } OK(2); }
API(InstGetParameter) {
    Inst *i = object_get(ARG(c, 0)); const char *name = STR(ARG(c, 1));
    int which = 0, k;
    while (which < 3 && strcmp(name, param_names[which])) which++;
    for (k = 0; k < 63 && params[k] && params[k]->inst && !(params[k]->inst == i && params[k]->which == which); k++) {}
    if (!params[k]) params[k] = calloc(1, sizeof **params);
    params[k]->inst = i; params[k]->which = which;
    static uint32_t handles[64];
    if (!handles[k]) handles[k] = object_new(params[k]);
    wr32(ARG(c, 2), handles[k]); OK(3);
}
API(ParamSetValue) {
    Param *p = object_get(ARG(c, 0));
    if (p && p->inst) { p->inst->param[p->which] = argf(c, 1); mixer_set(p->inst->voice, p->inst->param, p->inst->volume); }
    OK(2);
}
API(CreateSound) { /* sys, name, mode, exinfo, out */
    uint32_t x = ARG(c, 3); Sound *s = calloc(1, sizeof *s);
    s->channels = rd32(x + 12); s->rate = rd32(x + 16); s->cb = rd32(x + 44); s->user = rd32(x + 68);
    s->buffer = heap_alloc(16384, 1);
    for (int i = 0; i < 8; i++) if (!sounds[i]) { sounds[i] = s; break; }
    trace("frame %llu: user stream %u Hz, %u channels", frame_count, s->rate, s->channels);
    wr32(ARG(c, 4), object_new(s)); OK(5);
}
API(SoundRelease) { Sound *s = object_get(ARG(c, 0)); object_free(ARG(c, 0)); for (int i = 0; i < 8; i++) if (sounds[i] == s) sounds[i] = NULL; if (s) { heap_free(s->buffer); free(s); } OK(1); }
API(SoundGetUserData) { Sound *s = object_get(ARG(c, 0)); wr32(ARG(c, 1), s ? s->user : 0); OK(2); }
API(PlaySound) { Sound *s = object_get(ARG(c, 1)); if (s) { s->playing = 1; s->t0 = game_ticks_us(); s->sent = 0; } wr32(ARG(c, 4), ARG(c, 1)); OK(5); }
API(Update) { fmod_update(c); OK(1); }
void fmod_update(Cpu *c) {
    for (int i = 0; i < 8; i++) {
        Sound *s = sounds[i];
        if (!s || !s->playing || !s->channels) continue;
        uint64_t due = (game_ticks_us() - s->t0) * s->rate / 1000000u;
        while (sounds[i] == s && s->sent + 512 <= due) {
            uint32_t a[3] = {object_new(s), s->buffer, 512 * 4 * s->channels};
            guest_invoke(c, s->cb, 3, a);
            s->sent += 512;
        }
    }
}
#define S(n) "FMOD_Studio_" n
const ApiEntry api_fmod[] = {
    {"FMOD_System_PlaySound", PlaySound}, {"FMOD_Sound_Release", SoundRelease}, {"FMOD_System_GetNumDrivers", GetNumDrivers},
    {"FMOD_System_SetOutputByPlugin", ok2}, {"FMOD_System_GetDriverInfo", GetDriverInfo}, {"FMOD_System_RegisterOutput", RegisterOutput},
    {"FMOD_System_CreateSound", CreateSound}, {"FMOD_Sound_GetUserData", SoundGetUserData}, {"FMOD_System_SetDriver", ok2},
    {"FMOD_Channel_SetVolume", ok2}, {S("EventInstance_Release"), InstRelease}, {S("EventInstance_Stop"), InstStop},
    {S("System_GetLowLevelSystem"), GetLowLevel}, {S("EventInstance_GetParameter"), InstGetParameter},
    {S("ParameterInstance_SetValue"), ParamSetValue}, {S("EventInstance_SetVolume"), InstSetVolume}, {S("System_GetBus"), GetBus},
    {S("EventInstance_GetPlaybackState"), InstState}, {S("EventDescription_CreateInstance"), CreateInstance},
    {S("System_GetEvent"), GetEvent}, {S("System_Initialize"), Initialize}, {S("Bus_GetVolume"), BusGetVolume},
    {S("System_Create"), Create}, {S("System_Release"), ok1}, {S("EventInstance_Start"), InstStart},
    {S("System_Update"), Update}, {S("System_LoadBankFile"), LoadBankFile}, {S("Bus_SetVolume"), BusSetVolume}, {NULL, NULL}};
