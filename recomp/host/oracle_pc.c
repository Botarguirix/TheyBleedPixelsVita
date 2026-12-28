/* Reference run (PC, TBP_ORACLE=<path of unicorn.dll>): the ORIGINAL x86 bytes run in the
 * Unicorn emulator over the same guest memory and the same host functions as the translated
 * code. TBP_HASH=<file> writes a hash of the game's memory per frame in either mode; equal
 * files mean both computed the same.
 * Not emulated: memcpy/memmove/memset (native in both) and the CRT routines with
 * transcendental x87 instructions, which QEMU only computes in double precision: those run
 * translated, and are checked against the real FPU by recomp/tests/x87_native_test.c.
 * The PNG/JPG loader also runs translated, because emulating it takes most of an hour;
 * TBP_ORACLE_ALL=1 emulates it too, to check the images on their own. */
#include "host.h"
#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
#include <unicorn/unicorn.h>
#include <unicorn/x86.h>

#define U(n) static __typeof__(uc_##n) *p_##n;
U(open) U(mem_map_ptr) U(mem_map) U(hook_add) U(reg_write) U(reg_read) U(emu_start) U(strerror) U(mem_write)
enum { STUB_BASE = 0x7E800000 };
enum { IMAGE_LOADER = 0x439ad0 }; /* last in the list */
static const uint32_t native[] = {0x4977d0, 0x49b7a0, 0x49a910, 0x486ee0, 0x4a7b98, 0x4a7cc8, 0x4a7fdd, 0x4a8268, 0x4a8508,
                                  0x4a8678, 0x4a8ed0, 0x4aa833, 0x4aaf8c, IMAGE_LOADER};

static const int gpr[8] = {UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_EBX, UC_X86_REG_ESP, UC_X86_REG_EBP, UC_X86_REG_ESI, UC_X86_REG_EDI};
static void fpu_in(uc_engine *uc, Cpu *c) {
    uint16_t cw, sw, tag;
    p_reg_read(uc, UC_X86_REG_FPCW, &cw); p_reg_read(uc, UC_X86_REG_FPSW, &sw); p_reg_read(uc, UC_X86_REG_FPTAG, &tag);
    x87_set_cw(c, cw);
    c->fpu.sw = sw & (uint16_t)~0x3800; c->fpu.top = (sw >> 11) & 7; c->fpu.tag_empty = 0;
    for (int i = 0; i < 8; i++) {
        long double v = 0;
        p_reg_read(uc, UC_X86_REG_FP0 + i, &v);
        c->fpu.st[i] = v;
        if ((tag >> (2 * i) & 3) == 3) c->fpu.tag_empty |= (uint8_t)(1 << i);
    }
}
static void fpu_out(uc_engine *uc, Cpu *c) {
    uint16_t cw = x87_get_cw(c), sw = x87_get_sw(c), tag = 0;
    p_reg_write(uc, UC_X86_REG_FPCW, &cw); p_reg_write(uc, UC_X86_REG_FPSW, &sw);
    for (int i = 0; i < 8; i++) {
        if (c->fpu.tag_empty & (1 << i)) tag |= (uint16_t)(3 << (2 * i));
        p_reg_write(uc, UC_X86_REG_FP0 + i, &c->fpu.st[i]);
    }
    p_reg_write(uc, UC_X86_REG_FPTAG, &tag);
}
/* Runs the host function in place, without stopping the emulator: the instruction at every
 * fake address is a plain `ret`, which finds the return address where the function left esp. */
static Cpu *cpu_state;
static void on_fake(uc_engine *uc, uint64_t address, uint32_t size, void *user) {
    (void)size; (void)user;
    Cpu *c = cpu_state;
    uint32_t pc = (uint32_t)address, stub = pc - STUB_BASE, target = stub < 0x1000 ? native[stub / 16] : pc;
    void *r[8] = {&c->eax.d, &c->ecx.d, &c->edx.d, &c->ebx.d, &c->esp.d, &c->ebp.d, &c->esi.d, &c->edi.d};
    for (int i = 0; i < 8; i++) p_reg_read(uc, gpr[i], r[i]);
    uint32_t back = rd32(c->esp.d), flags;
    p_reg_read(uc, UC_X86_REG_EFLAGS, &flags);
    set_eflags(c, flags); /* the x87 routines take flags from their caller */
    int fpu = stub < 0x1000 && stub / 16 >= 4;
    if (fpu) fpu_in(uc, c);
    guest_call(c, target);
    if (fpu) fpu_out(uc, c);
    push32(c, back);
    if (fpu) { flags = get_eflags(c); p_reg_write(uc, UC_X86_REG_EFLAGS, &flags); }
    for (int i = 0; i < 8; i++) p_reg_write(uc, gpr[i], r[i]);
}
static void need(uc_err e, const char *what) { if (e) { fprintf(stderr, "oracle: %s: %s\n", what, p_strerror(e)); exit(4); } }

int oracle_run(Cpu *c, uint32_t entry) {
    const char *dll = getenv("TBP_ORACLE");
    if (!dll) return 0;
    HMODULE m = LoadLibraryA(dll);
    if (!m) { fprintf(stderr, "oracle: cannot load %s\n", dll); exit(4); }
#define L(n) *(void **)&p_##n = (void *)GetProcAddress(m, "uc_" #n);
    L(open) L(mem_map_ptr) L(mem_map) L(hook_add) L(reg_write) L(reg_read) L(emu_start) L(strerror) L(mem_write)
    uc_engine *uc; uc_hook h;
    need(p_open(UC_ARCH_X86, UC_MODE_32, &uc), "open");
    guest_map(GUEST_VIRTUAL_BASE, GUEST_VIRTUAL_SIZE); guest_map(GUEST_HEAP_BASE, GUEST_HEAP_SIZE);
    static const uint32_t regions[][2] = {{GUEST_STACK_BASE, GUEST_STACK_SIZE}, {GUEST_TIB, 0x2000},
                                          {GUEST_VIRTUAL_BASE, GUEST_VIRTUAL_SIZE}, {GUEST_HEAP_BASE, GUEST_HEAP_SIZE}};
    need(p_mem_map_ptr(uc, guest_image_base, (guest_image_size + 0xFFF) & ~0xFFFu, UC_PROT_ALL, G(guest_image_base)), "image");
    for (int i = 0; i < 4; i++) need(p_mem_map_ptr(uc, regions[i][0], regions[i][1], UC_PROT_ALL, G(regions[i][0])), "region");
    need(p_mem_map(uc, GUEST_FAKE_BASE, 0x10000, UC_PROT_ALL), "imports");
    need(p_mem_map(uc, STUB_BASE, 0x1000, UC_PROT_ALL), "stubs");
    static uint8_t rets[0x10000]; memset(rets, 0xC3, sizeof rets);
    need(p_mem_write(uc, GUEST_FAKE_BASE, rets, sizeof rets), "imports"); need(p_mem_write(uc, STUB_BASE, rets, 0xF00), "stubs");
    need(p_hook_add(uc, &h, UC_HOOK_CODE, (void *)on_fake, NULL, (uint64_t)STUB_BASE, (uint64_t)GUEST_FAKE_BASE + 0xFFFF), "hook");
    for (unsigned i = 0; i < sizeof native / 4 - (getenv("TBP_ORACLE_ALL") != NULL); i++) { /* jmp stub, only in this run's copy of the code */
        wr8(native[i], 0xE9);
        wr32(native[i] + 1, STUB_BASE + 16 * i - (native[i] + 5));
    }
    /* fs: -> TIB through a small GDT kept in the stub page */
    uint32_t b = c->fs_base, code = 0x08, flat = 0x10, sel = 0x18;
    uint64_t gdt[4] = {0, 0x00CF9B000000FFFFull, 0x00CF93000000FFFFull, 0xFFFFu | (uint64_t)(b & 0xFFFFFF) << 16 | (uint64_t)0x93 << 40 | (uint64_t)0xCF << 48 | (uint64_t)(b >> 24) << 56};
    uc_x86_mmr gdtr = {0, STUB_BASE + 0xF00, sizeof gdt - 1, 0};
    need(p_mem_write(uc, STUB_BASE + 0xF00, gdt, sizeof gdt), "gdt");
    need(p_reg_write(uc, UC_X86_REG_GDTR, &gdtr), "gdtr"); need(p_reg_write(uc, UC_X86_REG_FS, &sel), "fs");
    p_reg_write(uc, UC_X86_REG_SS, &flat); p_reg_write(uc, UC_X86_REG_DS, &flat); p_reg_write(uc, UC_X86_REG_ES, &flat);
    p_reg_write(uc, UC_X86_REG_CS, &code);
    push32(c, GUEST_RETURN_SENTINEL);
    for (int i = 0; i < 8; i++) p_reg_write(uc, gpr[i], &(&c->eax)[i].d);
    fpu_out(uc, c);
    cpu_state = c;
    trace("# reference run: original code under Unicorn");
    uc_err e = p_emu_start(uc, entry, GUEST_RETURN_SENTINEL, 0, 0);
    if (e) {
        static char t[120]; uint32_t pc = 0;
        p_reg_read(uc, UC_X86_REG_EIP, &pc);
        snprintf(t, sizeof t, "oracle: %s at %08x", p_strerror(e), pc);
        host_exit(c, 0xFA17, t);
    }
    return 1;
}
#else
int oracle_run(Cpu *c, uint32_t entry) { (void)c; (void)entry; return 0; }
#endif

static uint64_t hash(uint32_t a, uint32_t end) {
    uint64_t h[4] = {1, 2, 3, 4};
    for (; a + 32 <= end; a += 32)
        for (int k = 0; k < 4; k++) h[k] = (h[k] ^ rd64(a + 8 * (uint32_t)k)) * 0x9E3779B97F4A7C15u, h[k] ^= h[k] >> 29;
    return h[0] ^ h[1] * 3 ^ h[2] * 5 ^ h[3] * 7;
}
void hash_frame(void) {
    static FILE *f; static int on = -1;
    if (on < 0) { const char *p = getenv("TBP_HASH"); on = p != NULL; if (p) f = fopen(p, "w"); }
    if (!on) return;
    fprintf(f, "%llu %016llx", frame_count, (unsigned long long)hash(0x004D1000, 0x0253B000));
    if (frame_count % 10 == 0) fprintf(f, " heap %u %016llx", heap_used(), (unsigned long long)hash(GUEST_HEAP_BASE, GUEST_HEAP_BASE + heap_used()));
    fputc('\n', f); fflush(f);
    const char *d = getenv("TBP_DUMP"); /* dump the globals at one frame, to locate a difference */
    if (d && strtoull(d, NULL, 10) == frame_count) { FILE *o = fopen("globals.bin", "wb"); fwrite(G(0x004D1000), 1, 0x0253B000 - 0x004D1000, o); fclose(o); }
}
