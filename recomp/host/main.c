/* Loads the user's executable, fills its IAT with host functions, builds the thread
 * environment and runs the CRT entry point.  usage: tbp_host <exe> <data dir> <save dir> */
#include "host.h"
#include <stdlib.h>
#include <time.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <windows.h>
#endif

extern const GuestEntry t123_lifted[];
extern const unsigned t123_lifted_count;
int oracle_run(Cpu *c, uint32_t entry); /* oracle_pc.c */
static jmp_buf finished;
static uint32_t exit_code;
static const char *exit_reason = "returned";
static uint64_t started;

int vita_ui(void) {
#ifdef __vita__
    return 1;
#else
    static int on = -1; if (on < 0) on = getenv("TBP_VITAUI") != NULL; return on;
#endif
}
static void trace_ring(void) {
    trace("# last guest functions entered (oldest first):");
    for (unsigned k = 0; k < 64; k++) {
        uint32_t f = guest_trace_ring[(guest_trace_pos + k) & 63];
        if (f) trace("#   %08x", f);
    }
}
#ifdef _WIN32
static LONG WINAPI access_violation(EXCEPTION_POINTERS *info) {
    if (info->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) return EXCEPTION_CONTINUE_SEARCH;
    uintptr_t host = (uintptr_t)info->ExceptionRecord->ExceptionInformation[1], base = (uintptr_t)guest_base;
    if ((host < base || host >= base + ((uintptr_t)1 << 32)) && getenv("TBP_ORACLE")) return EXCEPTION_CONTINUE_SEARCH; /* Unicorn commits its buffers this way */
    if (host < base || host >= base + ((uintptr_t)1 << 32)) {
        trace("# host fault at %p accessing %p", info->ExceptionRecord->ExceptionAddress, (void *)host);
    } else {
        trace("# guest memory fault: %s %08x", info->ExceptionRecord->ExceptionInformation[0] ? "write" : "read",
              (unsigned)(host - base));
    }
    trace_ring(); trace_summary(); trace_close();
    fprintf(stderr, "memory fault, see %s\n", trace_path);
    ExitProcess(0xFA17);
}
#endif
_Noreturn void host_exit(Cpu *c, uint32_t code, const char *why) {
    (void)c;
    static char text[200];
    snprintf(text, sizeof text, "%s", why);
    exit_code = code; exit_reason = text;
    if (code) trace_ring();
    if (getenv("TBP_ORACLE")) { /* called from inside the emulator: its frames cannot be unwound */
        trace("# end: %s, code %08x, %llu frames", text, code, frame_count);
        trace_close();
        _Exit((int)code);
    }
    longjmp(finished, 1);
}
static void thread_environment(Cpu *c) {
    guest_map(GUEST_STACK_BASE, GUEST_STACK_SIZE);
    guest_map(GUEST_TIB, 0x2000);
    memset(G(GUEST_TIB), 0, 0x2000);
    wr32(GUEST_TIB + 0x00, 0xFFFFFFFFu);
    wr32(GUEST_TIB + 0x04, GUEST_STACK_BASE + GUEST_STACK_SIZE);
    wr32(GUEST_TIB + 0x08, GUEST_STACK_BASE);
    wr32(GUEST_TIB + 0x18, GUEST_TIB);
    wr32(GUEST_TIB + 0x20, 0x1000);
    wr32(GUEST_TIB + 0x24, 0x1004);
    wr32(GUEST_TIB + 0x2C, GUEST_TIB + 0xE10);
    wr32(GUEST_TIB + 0x30, GUEST_PEB);
    wr32(GUEST_PEB + 0x08, guest_image_base);
    memset(c, 0, sizeof *c);
    x87_reset(c);
    x87_set_cw(c, 0x027F); /* MSVC process default: 53-bit precision, round to nearest */
    c->fs_base = GUEST_TIB;
    c->esp.d = GUEST_STACK_BASE + GUEST_STACK_SIZE - 16;
}
#ifdef __vita__
void platform_finish(int code);
int host_test_file(const char *name);
#define DATA "ux0:data/theybleedpixels"
#endif
int main(int argc, char **argv) {
#ifdef __vita__
    /* the game's own files: next to the program, or in the data folder while testing */
    char *vita_args[] = {"tbp", "app0:data/They Bleed Pixels PC.exe", "app0:data", DATA "/save", NULL};
    FILE *probe = fopen(DATA "/game/They Bleed Pixels PC.exe", "rb");
    if (probe) { fclose(probe); vita_args[1] = DATA "/game/They Bleed Pixels PC.exe"; vita_args[2] = DATA "/game"; }
    mkdir("ux0:data", 0777); mkdir(DATA, 0777); mkdir(DATA "/save", 0777); mkdir(DATA "/save/savedata", 0777);
#ifdef TBP_TEST /* the build to play writes nothing while playing */
    snprintf(trace_path, sizeof trace_path, "%s", DATA "/log.txt");
#endif
    argc = 4; argv = vita_args;
#endif
    if (argc < 4) { fprintf(stderr, "usage: %s <game exe> <data dir> <save dir>\n", argv[0]); return 2; }
    snprintf(host_data_dir, sizeof host_data_dir, "%s", argv[2]);
    snprintf(host_save_dir, sizeof host_save_dir, "%s", argv[3]);
    if (guest_mem_init() || guest_load_pe(argv[1])) { trace("# cannot load the game executable %s (%08x)", argv[1], (unsigned)guest_mem_error); fprintf(stderr, "cannot load the game executable\n"); return 2; }
    uint32_t entry = guest_image_base + rd32(guest_image_base + rd32(guest_image_base + 0x3C) + 40);
    if (entry != 0x00498445u) { fprintf(stderr, "unsupported game build (entry %08x)\n", entry); return 2; }
    guest_register(t123_lifted, t123_lifted_count);
    crt_native_init();
    image_native_init();
    particles_native_init();
    if (vita_ui()) wr32(0x004D2B68u, 0); /* control setup: the cursor starts on the gamepad column, the only one there */
#ifdef __vita__
    video_native_init();
#endif
    gl_init();
    imports_init();
#ifdef _WIN32
    AddVectoredExceptionHandler(1, access_violation);
#endif
    static Cpu cpu;
    thread_environment(&cpu);
#ifdef __vita__
    if (host_test_file("novid.txt")) wr32(0x004D248Cu, 0);
#endif
    if (getenv("TBP_NOVIDEO")) wr32(0x004D248Cu, 0); /* test only: the game's own "videos on" flag */
    started = platform_ticks_us();
    static jmp_buf fault;
    guest_fault_trap = &fault;
    if (setjmp(finished) == 0) {
        if (setjmp(fault) == 0) {
#ifndef __vita__
            if (!oracle_run(&cpu, entry))
#endif
            {
                push32(&cpu, GUEST_RETURN_SENTINEL);
                guest_call(&cpu, entry);
            }
            exit_code = cpu.eax.d;
        } else {
            exit_reason = guest_fault_text; exit_code = 0xFA17;
            trace_ring();
        }
    }
    trace_summary();
    char line[512];
    snprintf(line, sizeof line, "end: %s, code %08x, %llu frames, %llu ms, heap peak %u KiB, live %u KiB", exit_reason,
             exit_code, frame_count, (unsigned long long)((platform_ticks_us() - started) / 1000), heap_used() / 1024,
             heap_live_bytes() / 1024);
    trace("# %s", line);
    trace_close();
    printf("%s\n", line);
#ifdef __vita__
    platform_finish(exit_code != 0);
#endif
    return exit_code ? 1 : 0;
}
