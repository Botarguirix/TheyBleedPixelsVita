/* Window, events and pads of the guest on the PC, over the host's SDL2. */
#include "host.h"
#include <SDL2/SDL.h>
#include <stdlib.h>
#define R(v) ret_cdecl(c, (uint32_t)(v))
#define OBJ(n) object_get(ARG(c, n))
void gl_context_created(void);
static uint32_t temp_string(const char *s) { static uint32_t p; heap_free(p); return p = guest_strdup(s ? s : ""); }
API(Init) { R(SDL_Init(ARG(c, 0) | SDL_INIT_VIDEO)); }
API(GetError) { R(temp_string(SDL_GetError())); }
API(CreateWindow_) {
    trace("window \"%s\" %ux%u flags %x", STR(ARG(c, 0)), ARG(c, 3), ARG(c, 4), ARG(c, 5));
    uint32_t flags = ARG(c, 5) & ~(uint32_t)SDL_WINDOW_FULLSCREEN_DESKTOP;
    if (getenv("TBP_HIDDEN")) flags = (flags & ~(uint32_t)SDL_WINDOW_SHOWN) | SDL_WINDOW_HIDDEN;
    R(object_new(SDL_CreateWindow(STR(ARG(c, 0)), (int)ARG(c, 1), (int)ARG(c, 2), (int)ARG(c, 3), (int)ARG(c, 4), flags)));
}
API(CreateContext) { SDL_GLContext x = SDL_GL_CreateContext(OBJ(0)); gl_context_created(); R(object_new(x)); }
API(SwapInterval) { R(SDL_GL_SetSwapInterval(getenv("TBP_FAST") ? 0 : (int)ARG(c, 0))); }
API(SwapWindow) { host_frame(c); SDL_GL_SwapWindow(OBJ(0)); R(0); }
API(PollEvent) {
    SDL_Event e;
    int r = 1;
    if (!host_scripted_event(&e)) r = SDL_PollEvent(&e);
    if (r && ARG(c, 0)) memcpy(G(ARG(c, 0)), &e, 56);
    R(r);
}
API(GetModState) { R(SDL_GetModState()); }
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
void pad_mappings(uint32_t rw) {
    void *data = NULL; uint32_t n = rw_read_all(rw, &data);
    if (n) SDL_GameControllerAddMappingsFromRW(SDL_RWFromMem(data, (int)n), 1);
    free(data);
}
#define N(n, f) {"SDL_" n, f}
const ApiEntry api_sdl_sys[] = {
    N("Init", Init), N("GetError", GetError), N("CreateWindow", CreateWindow_), N("GL_CreateContext", CreateContext), N("GL_SetSwapInterval", SwapInterval), N("GL_SwapWindow", SwapWindow), N("PollEvent", PollEvent),
    N("GetModState", GetModState), N("GameControllerOpen", PadOpen), N("GameControllerClose", PadClose), N("GameControllerGetJoystick", PadJoystick), N("JoystickInstanceID", JoyId),
    N("GameControllerGetVendor", PadVendor), N("GameControllerGetProduct", PadProduct), N("GameControllerGetButton", PadButton), N("GameControllerGetAxis", PadAxis), N("GameControllerMapping", PadMapping), N("GameControllerRumble", PadRumble),
    {NULL, NULL}};
