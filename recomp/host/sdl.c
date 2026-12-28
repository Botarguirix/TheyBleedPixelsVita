/* SDL2 for the guest (cdecl): the part that is the same everywhere. Window, events and pad are in
 * sdl_pc.c and vita/sdl_vita.c. Objects cross as opaque handles. */
#include "host.h"
#include <stdlib.h>
#define R(v) ret_cdecl(c, (uint32_t)(v))
#define OBJ(n) object_get(ARG(c, n))

API(Zero) { R(0); }
API(InitSubSystem) { R(0); } /* only used for audio: fmod.c owns the output */
API(Quit) { R(0); }
API(GetTicks) { R(game_ticks_us() / 1000u); }
API(PerfCounter) { ret_cdecl64(c, game_ticks_us()); }
API(PerfFrequency) { ret_cdecl64(c, 1000000u); }
API(Delay) { game_delay(ARG(c, 0)); R(0); }
API(SetHint) { R(1); }
API(Log) { trace("SDL_Log: %s", STR(ARG(c, 0))); R(0); }
API(GetBasePath) { R(guest_strdup(guest_base_path)); }
API(MessageBox) { trace("# MESSAGE BOX %s: %s", STR(ARG(c, 1)), STR(ARG(c, 2))); R(0); }

API(Malloc) { R(heap_alloc(ARG(c, 0), 0)); }
API(Calloc) { R(heap_alloc(ARG(c, 0) * ARG(c, 1), 1)); }
API(Free) { heap_free(ARG(c, 0)); R(0); }
API(Memset) { memset(G(ARG(c, 0)), (int)ARG(c, 1), ARG(c, 2)); R(ARG(c, 0)); }
API(Strlen) { R(strlen(STR(ARG(c, 0)))); }
API(Atoi) { R(atoi(STR(ARG(c, 0)))); }
API(Strlcpy) { uint32_t n = ARG(c, 2); if (n) { strncpy(STR(ARG(c, 0)), STR(ARG(c, 1)), n - 1); wr8(ARG(c, 0) + n - 1, 0); } R(strlen(STR(ARG(c, 1)))); }
API(Wcslen) { uint32_t n = 0; while (rd16(ARG(c, 0) + 2 * n)) n++; R(n); }
API(IconvString) { /* only UTF-16 -> UTF-8, for the command line */
    uint32_t src = ARG(c, 2), n = ARG(c, 3), p = heap_alloc(n * 2 + 1, 1);
    for (uint32_t i = 0; i < n / 2; i++) wr8(p + i, (uint8_t)rd16(src + 2 * i));
    R(p);
}

/* video */
API(GetProcAddress_) { uint32_t p = api_address(STR(ARG(c, 0))); if (!p) trace("# GL function missing: %s", STR(ARG(c, 0))); R(p); }
static void put_mode(uint32_t p) { wr32(p, 0x16161804); wr32(p + 4, 1280); wr32(p + 8, 720); wr32(p + 12, 60); wr32(p + 16, 0); }
API(CurrentMode) { put_mode(ARG(c, 1)); R(0); }
API(DisplayMode) { put_mode(ARG(c, 2)); R(0); }
API(One) { R(1); }

/* surfaces: the window icon only */
API(FreeSurface) { uint32_t s = ARG(c, 0); if (heap_size(s) != 0xFFFFFFFFu) heap_free(s); R(0); }
API(SurfaceFrom) { uint32_t s = heap_alloc(96, 1); wr32(s + 8, ARG(c, 1)); wr32(s + 12, ARG(c, 2)); wr32(s + 16, ARG(c, 4)); wr32(s + 20, ARG(c, 0)); R(s); }

/* RWops over a file or over guest memory */
typedef struct { FILE *f; uint32_t mem, size, at; } Rw;
API(RWFromFile) {
    char p[2100]; path_to_host(STR(ARG(c, 0)), STR(ARG(c, 1))[0] == 'w', p, sizeof p);
    FILE *f = fopen(p, STR(ARG(c, 1))); Rw *r = f ? calloc(1, sizeof *r) : NULL;
    if (r) r->f = f;
    trace("SDL_RWFromFile(%s) %s", STR(ARG(c, 0)), r ? "ok" : "missing"); R(object_new(r));
}
API(RWFromMem) { Rw *r = calloc(1, sizeof *r); r->mem = ARG(c, 0); r->size = ARG(c, 1); R(object_new(r)); }
API(RWread) {
    Rw *r = OBJ(0); uint32_t size = ARG(c, 2), n = ARG(c, 3);
    if (!r || !size) { R(0); return; }
    if (r->f) { R(fread(G(ARG(c, 1)), size, n, r->f)); return; }
    if (n > (r->size - r->at) / size) n = (r->size - r->at) / size;
    memcpy(G(ARG(c, 1)), G(r->mem + r->at), n * size); r->at += n * size; R(n);
}
API(RWwrite) { Rw *r = OBJ(0); R(r && r->f ? fwrite(G(ARG(c, 1)), ARG(c, 2), ARG(c, 3), r->f) : 0); }
static void rw_close(uint32_t h) { Rw *r = object_get(h); object_free(h); if (r && r->f) fclose(r->f); free(r); }
API(RWclose) { rw_close(ARG(c, 0)); R(0); }
uint32_t rw_read_all(uint32_t h, void **data) {
    Rw *r = object_get(h); size_t n;
    if (!r) return 0;
    if (r->f) { fseek(r->f, 0, SEEK_END); n = (size_t)ftell(r->f); fseek(r->f, 0, SEEK_SET); } else n = r->size;
    if (!n || !(*data = malloc(n))) return 0;
    if (r->f) return (uint32_t)fread(*data, 1, n, r->f);
    memcpy(*data, G(r->mem), n); return (uint32_t)n;
}
API(AddMappings) { pad_mappings(ARG(c, 0)); rw_close(ARG(c, 0)); R(1); }
API(LoadFile) {
    char p[2100]; path_to_host(STR(ARG(c, 0)), 0, p, sizeof p);
    FILE *f = fopen(p, "rb");
    trace("SDL_LoadFile(%s) %s", STR(ARG(c, 0)), f ? "ok" : "missing");
    if (!f) { R(0); return; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint32_t m = heap_alloc((uint32_t)n + 1, 0);
    if (m) { n = (long)fread(G(m), 1, (size_t)n, f); wr8(m + (uint32_t)n, 0); if (ARG(c, 1)) wr32(ARG(c, 1), (uint32_t)n); }
    fclose(f); R(m);
}

API(Clipboard) { R(guest_strdup("")); }
API(CreateMutex_) { static int m[8], n; R(object_new(&m[n++ & 7])); }

#define N(n, f) {"SDL_" n, f}
const ApiEntry api_sdl[] = {
    N("InitSubSystem", InitSubSystem), N("Quit", Quit), N("GetTicks", GetTicks),
    N("GetPerformanceCounter", PerfCounter), N("GetPerformanceFrequency", PerfFrequency), N("Delay", Delay),
    N("SetHintWithPriority", SetHint), N("Log", Log), N("GetBasePath", GetBasePath), N("ShowSimpleMessageBox", MessageBox),
    N("malloc", Malloc), N("calloc", Calloc), N("free", Free), N("memset", Memset), N("strlen", Strlen), N("atoi", Atoi),
    N("strlcpy", Strlcpy), N("wcslen", Wcslen), N("iconv_string", IconvString), N("getenv", Zero), N("SetMainReady", Zero),
    N("GL_GetProcAddress", GetProcAddress_), N("GetCurrentDisplayMode", CurrentMode),
    N("GetDisplayMode", DisplayMode), N("GetNumDisplayModes", One), N("GetWindowDisplayIndex", Zero), N("SetWindowIcon", Zero),
    N("SetWindowSize", Zero), N("SetWindowPosition", Zero), N("SetWindowFullscreen", Zero), N("ShowCursor", Zero),
    N("CreateRGBSurfaceFrom", SurfaceFrom), N("FreeSurface", FreeSurface), N("RWFromFile", RWFromFile), N("RWFromMem", RWFromMem),
    N("RWFromConstMem", RWFromMem), N("RWread", RWread), N("RWwrite", RWwrite), N("RWclose", RWclose), N("LoadFile", LoadFile),
    N("GetClipboardText", Clipboard), N("StartTextInput", Zero),
    N("StopTextInput", Zero), N("GameControllerAddMappingsFromRW", AddMappings), N("CreateMutex", CreateMutex_), N("LockMutex", Zero), N("UnlockMutex", Zero), N("DestroyMutex", Zero),
    N("GetNumAudioDevices", One), N("GetAudioDeviceName", Zero), N("OpenAudioDevice", Zero), N("CloseAudioDevice", Zero),
    N("PauseAudioDevice", Zero), {NULL, NULL}};
