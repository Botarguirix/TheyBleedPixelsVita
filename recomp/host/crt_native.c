/* Native replacements for the statically linked MSVC memcpy / memmove / memset (cdecl). */
#include "host.h"
static void crt_memmove(Cpu *c) {
    uint32_t dst = ARG(c, 0), n = ARG(c, 2);
    if (n) memmove(G(dst), G(ARG(c, 1)), n);
    ret_cdecl(c, dst);
}
static void crt_memset(Cpu *c) {
    uint32_t dst = ARG(c, 0), n = ARG(c, 2);
    if (n) memset(G(dst), (int)(ARG(c, 1) & 0xFF), n);
    ret_cdecl(c, dst);
}
void crt_native_init(void) {
    guest_intercept(0x004977d0u, crt_memmove);
    guest_intercept(0x0049b7a0u, crt_memmove);
    guest_intercept(0x0049a910u, crt_memset);
}
/* objects */
static void *objects[1024];
uint32_t object_new(void *p) {
    if (!p) return 0;
    for (unsigned i = 1; i < 1024; i++) if (objects[i] == p) return GUEST_HANDLE_BASE + i * 16;
    for (unsigned i = 1; i < 1024; i++) if (!objects[i]) { objects[i] = p; return GUEST_HANDLE_BASE + i * 16; }
    return 0;
}
void *object_get(uint32_t h) {
    uint32_t i = (h - GUEST_HANDLE_BASE) / 16;
    return h > GUEST_HANDLE_BASE && i < 1024 ? objects[i] : NULL;
}
void object_free(uint32_t h) {
    uint32_t i = (h - GUEST_HANDLE_BASE) / 16;
    if (h > GUEST_HANDLE_BASE && i < 1024) objects[i] = NULL;
}
