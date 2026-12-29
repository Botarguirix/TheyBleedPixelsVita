/* Host side of the recompiled game: every import is a GuestFn behind a fake address
 * written into the IAT. Derived from Touhou123Vita (MIT, see licencias/). */
#ifndef TBP_HOST_H
#define TBP_HOST_H
#include "guest.h"
#include <stdio.h>
#ifndef _WIN32
#include <strings.h>
#define _stricmp strcasecmp
#define _strnicmp strncasecmp
#endif

/* Guest memory map. The image is 33 MiB (0x00400000-0x0257F000), mostly zeroed globals. */
enum {
    GUEST_STACK_BASE = 0x00110000u, GUEST_STACK_SIZE = 0x00200000u,
    GUEST_TIB = 0x02580000u, GUEST_PEB = 0x02581000u,
    GUEST_VIRTUAL_BASE = 0x02600000u, GUEST_VIRTUAL_SIZE = 0x00200000u,
    GUEST_HEAP_BASE = 0x02800000u, GUEST_HEAP_SIZE = GUEST_WINDOW - 0x02800000u,
    GUEST_FAKE_BASE = 0x7F000000u, GUEST_HANDLE_BASE = 0x7D000000u,
    FAKE_MODULE_KERNEL32 = 0x7C800000u,
};
#define ARG(c, n) rd32((c)->esp.d + 4u + 4u * (n))
#define STR(a) ((char *)G(a))
#define PTR(a) ((a) ? (void *)G(a) : NULL)
static inline float argf(Cpu *c, unsigned n) { float f; memcpy(&f, G(c->esp.d + 4u + 4u * n), 4); return f; }
static inline double argd(Cpu *c, unsigned n) { double f; memcpy(&f, G(c->esp.d + 4u + 4u * n), 8); return f; }
static inline void ret_stdcall(Cpu *c, uint32_t v, unsigned nargs) { c->eax.d = v; c->esp.d += 4u + 4u * nargs; }
static inline void ret_cdecl(Cpu *c, uint32_t v) { c->eax.d = v; c->esp.d += 4u; }
static inline void ret_cdecl64(Cpu *c, uint64_t v) { c->edx.d = (uint32_t)(v >> 32); ret_cdecl(c, (uint32_t)v); }

#define API(name) static void name(Cpu *c)
typedef struct { const char *name; GuestFn fn; } ApiEntry;
extern const ApiEntry api_kernel32[], api_sdl[], api_sdl_sys[], api_ttf[], api_fmod[], api_steam[], api_gl[], api_gl_batch[];
int gl_direct(void);                 /* PC, TBP_GL=direct: every call goes to the driver, as the original */
void batch_init(void);
void batch_flush(void);
void batch_frame_stats(char *out, size_t n);
int imports_init(void);
uint32_t api_address(const char *name);
const char *api_name(uint32_t fake);

void trace(const char *fmt, ...);
void trace_summary(void);
void trace_close(void);
extern char trace_path[256];
extern unsigned long long import_calls;
_Noreturn void host_exit(Cpu *c, uint32_t code, const char *why);

uint32_t heap_alloc(uint32_t size, int zero);
void heap_free(uint32_t p);
uint32_t heap_size(uint32_t p);
uint32_t heap_realloc(uint32_t p, uint32_t size, int zero);
uint32_t heap_used(void);
uint32_t heap_live_bytes(void);
uint32_t virtual_used(void);
uint32_t guest_strdup(const char *s);
uint32_t virtual_alloc(uint32_t address, uint32_t size);

extern char host_data_dir[1024], host_save_dir[1024];
extern const char *guest_base_path;
void path_to_host(const char *guest_path, int write, char *out, size_t size);

enum { H_FILE = 1, H_STD };
uint32_t handle_new(int type, void *host, uint32_t extra);   /* Win32 handles */
void *handle_get(uint32_t h, int type);
void handle_close(uint32_t h);
extern uint32_t last_error;

void pad_mappings(uint32_t rw);        /* the game's gamecontrollerdb.txt */
uint32_t rw_read_all(uint32_t rw, void **data);
uint32_t object_new(void *host);     /* opaque host pointers seen by the guest */
void *object_get(uint32_t h);
void object_free(uint32_t h);

void platform_log(const char *line);
uint64_t platform_ticks_us(void);
void platform_sleep_ms(uint32_t ms);
int host_stats(void);
uint64_t game_ticks_us(void);           /* the clock the game sees */
void game_delay(uint32_t ms);

void crt_native_init(void);
void image_native_init(void);
void particles_native_init(void);
/* What the Vita version hides or changes in the menus (PC: TBP_VITAUI=1 shows the same). */
int vita_ui(void);
void video_native_init(void);        /* Vita: the game's videos with the console's player */
void batch_video(const void *frame, int w, int h, float alpha);
int image_packed_number(uint32_t guest_pixels);
void *image_packed(uint32_t guest_pixels, uint32_t w, uint32_t h, int *indexed);
void fmod_update(Cpu *c);
void host_frame(Cpu *c);             /* once per SwapWindow: limits, captures, scripted input */
int host_scripted_event(void *sdl_event);
void gl_init(void);
void gl_frame_stats(char *out, size_t n);
extern unsigned long long frame_count;
#endif
