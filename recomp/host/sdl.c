/* SDL2 for the guest (cdecl), over the host's SDL2. Objects cross as opaque handles. */
#include "host.h"
#include <SDL2/SDL.h>
#include <stdlib.h>
#define R(v) ret_cdecl(c, (uint32_t)(v))
#define OBJ(n) object_get(ARG(c, n))
void gl_context_created(void);
static uint32_t temp_string(const char *s) { static uint32_t p; heap_free(p); return p = guest_strdup(s ? s : ""); }

API(Zero) { R(0); }
API(Init) { R(SDL_Init(ARG(c, 0) | SDL_INIT_VIDEO)); }
API(InitSubSystem) { R(0); } /* only used for audio: fmod.c owns the output */
API(Quit) { R(0); }
API(GetError) { R(temp_string(SDL_GetError())); }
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
API(Strlcpy) { R(SDL_strlcpy(STR(ARG(c, 0)), STR(ARG(c, 1)), ARG(c, 2))); }
API(Wcslen) { uint32_t n = 0; while (rd16(ARG(c, 0) + 2 * n)) n++; R(n); }
API(IconvString) { /* only UTF-16 -> UTF-8, for the command line */
    uint32_t src = ARG(c, 2), n = ARG(c, 3), p = heap_alloc(n * 2 + 1, 1);
    for (uint32_t i = 0; i < n / 2; i++) wr8(p + i, (uint8_t)rd16(src + 2 * i));
    R(p);
}

/* video */
API(CreateWindow_) {
    trace("window \"%s\" %ux%u flags %x", STR(ARG(c, 0)), ARG(c, 3), ARG(c, 4), ARG(c, 5));
    uint32_t flags = ARG(c, 5) & ~(uint32_t)SDL_WINDOW_FULLSCREEN_DESKTOP;
    if (getenv("TBP_HIDDEN")) flags = (flags & ~(uint32_t)SDL_WINDOW_SHOWN) | SDL_WINDOW_HIDDEN;
    R(object_new(SDL_CreateWindow(STR(ARG(c, 0)), (int)ARG(c, 1), (int)ARG(c, 2), (int)ARG(c, 3), (int)ARG(c, 4), flags)));
}
API(CreateContext) { SDL_GLContext x = SDL_GL_CreateContext(OBJ(0)); gl_context_created(); R(object_new(x)); }
API(SwapInterval) { R(SDL_GL_SetSwapInterval(getenv("TBP_FAST") ? 0 : (int)ARG(c, 0))); }
API(SwapWindow) { host_frame(c); SDL_GL_SwapWindow(OBJ(0)); R(0); }
API(GetProcAddress_) { uint32_t p = api_address(STR(ARG(c, 0))); if (!p) trace("# GL function missing: %s", STR(ARG(c, 0))); R(p); }
static void put_mode(uint32_t p) { wr32(p, 0x16161804); wr32(p + 4, 1280); wr32(p + 8, 720); wr32(p + 12, 60); wr32(p + 16, 0); }
API(CurrentMode) { put_mode(ARG(c, 1)); R(0); }
API(DisplayMode) { put_mode(ARG(c, 2)); R(0); }
API(One) { R(1); }

/* surfaces: the window icon only */
API(FreeSurface) { uint32_t s = ARG(c, 0); if (heap_size(s) != 0xFFFFFFFFu) heap_free(s); R(0); }
API(SurfaceFrom) { uint32_t s = heap_alloc(96, 1); wr32(s + 8, ARG(c, 1)); wr32(s + 12, ARG(c, 2)); wr32(s + 16, ARG(c, 4)); wr32(s + 20, ARG(c, 0)); R(s); }

/* RWops and files */
API(RWFromFile) {
    char p[2100]; path_to_host(STR(ARG(c, 0)), STR(ARG(c, 1))[0] == 'w', p, sizeof p);
    SDL_RWops *r = SDL_RWFromFile(p, STR(ARG(c, 1)));
    trace("SDL_RWFromFile(%s) %s", STR(ARG(c, 0)), r ? "ok" : "missing"); R(object_new(r));
}
API(RWFromMem) { R(object_new(SDL_RWFromMem(G(ARG(c, 0)), (int)ARG(c, 1)))); }
API(RWread) { R(SDL_RWread((SDL_RWops *)OBJ(0), G(ARG(c, 1)), ARG(c, 2), ARG(c, 3))); }
API(RWwrite) { R(SDL_RWwrite((SDL_RWops *)OBJ(0), G(ARG(c, 1)), ARG(c, 2), ARG(c, 3))); }
API(RWclose) { SDL_RWops *r = OBJ(0); object_free(ARG(c, 0)); R(r ? SDL_RWclose(r) : 0); }
uint32_t rw_read_all(uint32_t h, void **data) {
    SDL_RWops *r = object_get(h);
    Sint64 n = r ? SDL_RWsize(r) : 0;
    if (n <= 0 || !(*data = malloc((size_t)n))) return 0;
    return (uint32_t)SDL_RWread(r, *data, 1, (size_t)n);
}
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

/* input */
API(PollEvent) {
    SDL_Event e;
    int r = 1;
    if (!host_scripted_event(&e)) r = SDL_PollEvent(&e);
    if (r && ARG(c, 0)) memcpy(G(ARG(c, 0)), &e, 56);
    R(r);
}
API(GetModState) { R(SDL_GetModState()); }
API(Clipboard) { R(guest_strdup("")); }
API(AddMappings) { SDL_RWops *r = OBJ(0); object_free(ARG(c, 0)); R(r ? SDL_GameControllerAddMappingsFromRW(r, 1) : -1); }
API(PadOpen) { R(object_new(SDL_GameControllerOpen((int)ARG(c, 0)))); }
API(PadClose) { SDL_GameController *g = OBJ(0); object_free(ARG(c, 0)); if (g) SDL_GameControllerClose(g); R(0); }
API(PadJoystick) { R(object_new(SDL_GameControllerGetJoystick(OBJ(0)))); }
API(JoyId) { R(SDL_JoystickInstanceID(OBJ(0))); }
API(PadVendor) { R(SDL_GameControllerGetVendor(OBJ(0))); }
API(PadProduct) { R(SDL_GameControllerGetProduct(OBJ(0))); }
API(PadButton) { R(SDL_GameControllerGetButton(OBJ(0), (SDL_GameControllerButton)ARG(c, 1))); }
API(PadAxis) { R((uint16_t)SDL_GameControllerGetAxis(OBJ(0), (SDL_GameControllerAxis)ARG(c, 1))); }
API(PadMapping) { char *m = SDL_GameControllerMapping(OBJ(0)); R(m ? guest_strdup(m) : 0); SDL_free(m); }
API(PadRumble) { R(SDL_GameControllerRumble(OBJ(0), (Uint16)ARG(c, 1), (Uint16)ARG(c, 2), ARG(c, 3))); }
API(CreateMutex_) { static int m[8], n; R(object_new(&m[n++ & 7])); }

#define N(n, f) {"SDL_" n, f}
const ApiEntry api_sdl[] = {
    N("Init", Init), N("InitSubSystem", InitSubSystem), N("Quit", Quit), N("GetError", GetError), N("GetTicks", GetTicks),
    N("GetPerformanceCounter", PerfCounter), N("GetPerformanceFrequency", PerfFrequency), N("Delay", Delay),
    N("SetHintWithPriority", SetHint), N("Log", Log), N("GetBasePath", GetBasePath), N("ShowSimpleMessageBox", MessageBox),
    N("malloc", Malloc), N("calloc", Calloc), N("free", Free), N("memset", Memset), N("strlen", Strlen), N("atoi", Atoi),
    N("strlcpy", Strlcpy), N("wcslen", Wcslen), N("iconv_string", IconvString), N("getenv", Zero), N("SetMainReady", Zero),
    N("CreateWindow", CreateWindow_), N("GL_CreateContext", CreateContext), N("GL_SetSwapInterval", SwapInterval),
    N("GL_SwapWindow", SwapWindow), N("GL_GetProcAddress", GetProcAddress_), N("GetCurrentDisplayMode", CurrentMode),
    N("GetDisplayMode", DisplayMode), N("GetNumDisplayModes", One), N("GetWindowDisplayIndex", Zero), N("SetWindowIcon", Zero),
    N("SetWindowSize", Zero), N("SetWindowPosition", Zero), N("SetWindowFullscreen", Zero), N("ShowCursor", Zero),
    N("CreateRGBSurfaceFrom", SurfaceFrom), N("FreeSurface", FreeSurface), N("RWFromFile", RWFromFile), N("RWFromMem", RWFromMem),
    N("RWFromConstMem", RWFromMem), N("RWread", RWread), N("RWwrite", RWwrite), N("RWclose", RWclose), N("LoadFile", LoadFile),
    N("PollEvent", PollEvent), N("GetModState", GetModState), N("GetClipboardText", Clipboard), N("StartTextInput", Zero),
    N("StopTextInput", Zero), N("GameControllerAddMappingsFromRW", AddMappings), N("GameControllerOpen", PadOpen),
    N("GameControllerClose", PadClose), N("GameControllerGetJoystick", PadJoystick), N("JoystickInstanceID", JoyId),
    N("GameControllerGetVendor", PadVendor), N("GameControllerGetProduct", PadProduct), N("GameControllerGetButton", PadButton),
    N("GameControllerGetAxis", PadAxis), N("GameControllerMapping", PadMapping), N("GameControllerRumble", PadRumble),
    N("CreateMutex", CreateMutex_), N("LockMutex", Zero), N("UnlockMutex", Zero), N("DestroyMutex", Zero),
    N("GetNumAudioDevices", One), N("GetAudioDeviceName", Zero), N("OpenAudioDevice", Zero), N("CloseAudioDevice", Zero),
    N("PauseAudioDevice", Zero), {NULL, NULL}};
