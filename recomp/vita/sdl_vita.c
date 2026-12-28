/* Window, events and pad of the guest on the Vita. The pad is announced as a Sony one, so the game
 * shows its own cross/square pictures. L and R repeat attack and jump unless the game maps them. */
#include "host.h"
#include <psp2/ctrl.h>
#include <stdlib.h>
#include <vitaGL.h>
#define R(v) ret_cdecl(c, (uint32_t)(v))
void gl_context_created(void);
void host_swap(void);
char *host_test_text(const char *name);
API(Init) { sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE); R(0); }
API(GetError) { static uint32_t s; if (!s) s = guest_strdup(""); R(s); }
API(CreateWindow_) { static int window; R(object_new(&window)); }
API(CreateContext) { static int context; gl_context_created(); R(object_new(&context)); }
API(SwapInterval) { vglWaitVblankStart(ARG(c, 0) != 0); R(0); }
API(SwapWindow) { host_frame(c); host_swap(); R(0); }
API(GetModState) { R(0); }

enum { EVENT_PAD_ADDED = 0x653 };
API(PollEvent) {
    static int announced; uint32_t e = ARG(c, 0);
    if (announced || !e) { R(0); return; }
    announced = 1; memset(G(e), 0, 56); wr32(e, EVENT_PAD_ADDED); R(1);
}
static struct { uint32_t buttons; int16_t axis[4]; } pad;
/* SDL order: A B X Y BACK GUIDE START LSTICK RSTICK LB RB UP DOWN LEFT RIGHT */
static const uint32_t button_mask[15] = {SCE_CTRL_CROSS, SCE_CTRL_CIRCLE, SCE_CTRL_SQUARE, SCE_CTRL_TRIANGLE, SCE_CTRL_SELECT, 0, SCE_CTRL_START, 0, 0,
    SCE_CTRL_LTRIGGER, SCE_CTRL_RTRIGGER, SCE_CTRL_UP, SCE_CTRL_DOWN, SCE_CTRL_LEFT, SCE_CTRL_RIGHT};
/* keys.txt of the test build: "300:start:4,360:cross" presses a button at a frame */
static uint32_t scripted(void) {
    static struct { uint32_t from, to, mask; } key[256]; static int n = -1; uint32_t r = 0;
    if (n < 0) {
        static const char *const name[15] = {"cross", "circle", "square", "triangle", "select", "", "start", "", "", "l", "r", "up", "down", "left", "right"};
        char *s = host_test_text("keys.txt"); n = 0;
        for (char *t = s ? strtok(s, ", \r\n") : NULL; t && n < 256; t = strtok(NULL, ", \r\n")) {
            char *a = strchr(t, ':'), *b = a ? strchr(a + 1, ':') : NULL; if (!a) continue;
            *a++ = 0; if (b) *b++ = 0;
            for (int k = 0; k < 15; k++) if (*name[k] && !strcmp(a, name[k])) { key[n].from = (uint32_t)atoi(t); key[n].to = key[n].from + (b ? (uint32_t)atoi(b) : 4); key[n++].mask = button_mask[k]; }
        }
        free(s); trace("# scripted presses: %d", n);
    }
    for (int k = 0; k < n; k++) if (frame_count >= key[k].from && frame_count < key[k].to) r |= key[k].mask;
    return r;
}
/* Dead zone of a worn stick: nothing below 25 %, full from 90 %. */
static int16_t stick(uint8_t v) {
    int d = (int)v - 128, a = d < 0 ? -d : d;
    if (a <= 32) return 0;
    a = (a - 32) * 32767 / (115 - 32); if (a > 32767) a = 32767;
    return (int16_t)(d < 0 ? -a : a);
}
static void sample(void) {
    static unsigned long long at = ~0ull; if (at == frame_count) return;
    at = frame_count; SceCtrlData d; memset(&d, 0, sizeof d);
    if (sceCtrlPeekBufferPositive(0, &d, 1) < 0) return;
    pad.buttons = d.buttons | scripted();
    pad.axis[0] = stick(d.lx); pad.axis[1] = stick(d.ly); pad.axis[2] = stick(d.rx); pad.axis[3] = stick(d.ry);
}
API(PadOpen) { static int p; R(object_new(&p)); }
API(PadClose) { R(0); }
API(PadJoystick) { R(ARG(c, 0)); }
API(JoyId) { R(1); }
API(PadVendor) { R(0x054C); }
API(PadProduct) { R(0x09CC); }
API(PadButton) { uint32_t b = ARG(c, 1); sample(); R(b < 15 && (pad.buttons & button_mask[b]) != 0); }
API(PadAxis) { uint32_t a = ARG(c, 1); sample(); R((uint16_t)(a < 4 ? pad.axis[a] : 0)); }
API(PadMapping) { R(guest_strdup("vita,PS Vita,a:b0,b:b1,x:b2,y:b3,")); }
API(PadRumble) { R(0); }
void pad_mappings(uint32_t rw) { (void)rw; }
#define N(n, f) {"SDL_" n, f}
const ApiEntry api_sdl_sys[] = {
    N("Init", Init), N("GetError", GetError), N("CreateWindow", CreateWindow_), N("GL_CreateContext", CreateContext), N("GL_SetSwapInterval", SwapInterval), N("GL_SwapWindow", SwapWindow), N("PollEvent", PollEvent),
    N("GetModState", GetModState), N("GameControllerOpen", PadOpen), N("GameControllerClose", PadClose), N("GameControllerGetJoystick", PadJoystick), N("JoystickInstanceID", JoyId),
    N("GameControllerGetVendor", PadVendor), N("GameControllerGetProduct", PadProduct), N("GameControllerGetButton", PadButton), N("GameControllerGetAxis", PadAxis), N("GameControllerMapping", PadMapping), N("GameControllerRumble", PadRumble),
    {NULL, NULL}};
