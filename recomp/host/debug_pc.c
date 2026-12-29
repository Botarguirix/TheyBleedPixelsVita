/* PC test driver. Environment:
 *   TBP_FRAMES=n        stop after n frames        TBP_FAST=1    no vsync
 *   TBP_SHOTS=a,b,c     save frame-<n>.bmp         TBP_HIDDEN=1  hidden window
 *   TBP_KEYS=frame:key:hold,...   scripted keyboard (SDL key names) */
#include "host.h"
#include <SDL2/SDL.h>
#include <stdlib.h>
unsigned long long frame_count;
/* Time seen by the game. With TBP_FAST it is simulated: 1/60 s per frame plus the delays it
 * asks for (and 1 us per query, so that waiting loops end). Runs are then repeatable. */
static uint64_t extra_us;
static int fast(void) { static int f = -1; if (f < 0) f = getenv("TBP_FAST") != NULL; return f; }
uint64_t game_ticks_us(void) { return fast() ? frame_count * 50000u / 3u + extra_us++ : platform_ticks_us(); }
void game_delay(uint32_t ms) { if (!fast()) platform_sleep_ms(ms); }
void gl_read(int w, int h, void *px);
void hash_frame(void);
typedef struct { unsigned long long frame; SDL_Keycode key; int down, sent; } Key;
static Key keys[512]; static int nkeys = -1;
static void load_keys(void) {
    nkeys = 0;
    char *s = getenv("TBP_KEYS"); if (!s) return;
    s = strdup(s);
    for (char *t = strtok(s, ","); t && nkeys < 510; t = strtok(NULL, ",")) {
        char *a = strchr(t, ':'), *b = a ? strchr(a + 1, ':') : NULL; if (!a) continue;
        *a++ = 0; if (b) *b++ = 0;
        unsigned long long at = strtoull(t, NULL, 10), hold = b ? strtoull(b, NULL, 10) : 4;
        SDL_Keycode k = SDL_GetKeyFromName(a); if (!k) { trace("# unknown key %s", a); continue; }
        keys[nkeys++] = (Key){at, k, 1, 0}; keys[nkeys++] = (Key){at + hold, k, 0, 0};
    }
}
int host_scripted_event(void *out) {
    if (nkeys < 0) load_keys();
    for (int i = 0; i < nkeys; i++)
        if (!keys[i].sent && keys[i].frame <= frame_count) {
            SDL_Event *e = out; memset(e, 0, sizeof *e);
            e->type = keys[i].down ? SDL_KEYDOWN : SDL_KEYUP;
            e->key.state = (Uint8)keys[i].down; e->key.keysym.sym = keys[i].key;
            e->key.keysym.scancode = SDL_GetScancodeFromKey(keys[i].key);
            keys[i].sent = 1; return 1;
        }
    return 0;
}
#ifdef _WIN32
/* TBP_PROFILE=from:to  samples where the game thread is, between those frames, into profile.txt. */
#include <windows.h>
static HANDLE prof_main; static volatile int prof_on;
static DWORD WINAPI prof_thread(LPVOID unused) {
    (void)unused; FILE *f = fopen("profile.txt", "w"); if (!f) return 0;
    LARGE_INTEGER hz, a, b; QueryPerformanceFrequency(&hz);
    for (;;) {
        QueryPerformanceCounter(&a); do QueryPerformanceCounter(&b); while (b.QuadPart - a.QuadPart < hz.QuadPart / 10000);
        if (prof_on < 0) break;
        if (!prof_on) continue;
        CONTEXT c = {0}; c.ContextFlags = CONTEXT_CONTROL;
        if (SuspendThread(prof_main) == (DWORD)-1) continue;
        DWORD64 ip = GetThreadContext(prof_main, &c) ? c.Rip : 0; ResumeThread(prof_main);
        HMODULE m = NULL; char name[260] = "?";
        if (ip && GetModuleHandleExA(6 /* from address, no reference */, (LPCSTR)ip, &m)) GetModuleFileNameA(m, name, sizeof name);
        const char *base = strrchr(name, '\\'); fprintf(f, "%s %llx\n", base ? base + 1 : name, (unsigned long long)(ip - (DWORD64)m));
    }
    fclose(f); return 0;
}
static void profile_frame(void) {
    static int from = -1, to; static HANDLE t;
    if (from < 0) { const char *e = getenv("TBP_PROFILE"); from = 0; if (e) sscanf(e, "%d:%d", &from, &to); }
    if (!from) return;
    if (frame_count == (unsigned)from) {
        DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &prof_main, 0, FALSE, DUPLICATE_SAME_ACCESS);
        prof_on = 1; t = CreateThread(NULL, 0, prof_thread, NULL, 0, NULL);
    } else if (frame_count == (unsigned)to && t) { prof_on = -1; WaitForSingleObject(t, 5000); }
}
#else
static void profile_frame(void) {}
#endif
void host_frame(Cpu *c) {
    static uint64_t t0; static char line[128];
    frame_count++;
    profile_frame();
    hash_frame();
    gl_frame_stats(line, sizeof line);
    if (frame_count % 300 == 0) {
        uint64_t t = platform_ticks_us();
        trace("frame %llu: %.1f fps, last frame %s, state %u, heap live %u KiB peak %u KiB", frame_count, 300e6 / (double)(t - t0), line,
              rd32(0x91d060), heap_live_bytes() / 1024, heap_used() / 1024);
        t0 = t;
    }
    const char *s = getenv("TBP_SHOTS");
    for (; s && *s; s = strchr(s, ',') ? strchr(s, ',') + 1 : "")
        if (strtoull(s, NULL, 10) == frame_count) {
            extern int screen_w, screen_h; int w = screen_w, h = screen_h;
            SDL_Surface *f = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ABGR8888);
            uint8_t *px = malloc((size_t)(w * h * 4)); gl_read(w, h, px);
            for (int y = 0; y < h; y++) memcpy((uint8_t *)f->pixels + y * f->pitch, px + (h - 1 - y) * w * 4, (size_t)w * 4);
            char n[64]; snprintf(n, sizeof n, "frame-%llu.bmp", frame_count); SDL_SaveBMP(f, n); SDL_FreeSurface(f); free(px);
        }
    const char *m = getenv("TBP_FRAMES");
    if (m && frame_count >= strtoull(m, NULL, 10)) host_exit(c, 0, "frame limit reached");
}
