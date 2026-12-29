/* The blood is the game's costliest work on the Vita (over a thousand drops). Two ways to keep 60:
 * - with artifacts/private/particles.h (derived from the game's code, never uploaded), its drawing
 *   loop and its two commonest updates are native. TBP_PCHECK=1 (PC) compares every result;
 * - without it (the converter of a release), everything runs as translated and there is a ceiling
 *   on the drops alive at once: fewer drops in the worst fights, the same game. */
#include "host.h"
#include <stdlib.h>
#include <string.h>
#if !defined(TBP_SIN_PRIVADOS) && __has_include("particles.h")
#include "particles.h"

#ifndef __vita__
#include <stdio.h>
static int checking(void) { static int on = -1; if (on < 0) on = getenv("TBP_PCHECK") != NULL; return on; }
static unsigned long long checked, differ;
static void verdict(const char *what, int bad) {
    { static int k[3]; int i = what[0] == 'f' ? 0 : what[2] == 'i' ? 1 : 2; static unsigned long long n[3], d[3]; n[i]++; if (bad) { d[i]++; differ++; } if (k[i]++ % 2000 == 0 || (i == 2 && k[i] % 100 == 1)) trace("particles: %s %llu checked, %llu different", what, n[i], d[i]); }
    if (++checked % 100000 == 0 || (*what == 'd' && what[1] == 'r' && what[2] == 'a' && checked % 100 < 2)) fprintf(stderr, "particles: %llu checked, %llu different\n", checked, differ);
}
enum { VERTS = 0x00a793a0u, UVS = 0x0098cd20u, SPAN = 8192 * 32 };
static struct { uint8_t verts[SPAN], uv[SPAN]; uint32_t ebx, esi, uvp, off, n, q; } before, after;
static void keep(Cpu *c, void *p) {
    __typeof__(before) *s = p;
    memcpy(s->verts, G(VERTS), SPAN); memcpy(s->uv, G(UVS), SPAN);
    s->ebx = c->ebx.d; s->esi = c->esi.d; s->uvp = rd32(c->ebp.d - 4); s->off = rd32(c->ebp.d - 8); s->n = rd32(0x0091d380u); s->q = rd32(0x0091d354u);
}
void particles_check(Cpu *c) { /* after the translated loop */
    static __typeof__(before) lifted; if (!checking()) return;
    keep(c, &lifted);
    int bad = memcmp(lifted.verts, after.verts, SPAN) || memcmp(lifted.uv, after.uv, SPAN) || lifted.ebx != after.ebx || lifted.uvp != after.uvp || lifted.n != after.n || lifted.q != after.q;
    verdict("drawing", bad);
}
#endif

/* Head of the translated dispatcher: 1 = done. */
int particles_dispatch(Cpu *c) { dispatch(c); return 1; }

/* Called at the head of the translated loop: 1 = done, skip it. */
int particles_draw(Cpu *c) {
    if (!the_fpu_mode(c)) return 0;
#ifndef __vita__
    if (checking()) {
        static int first = -1; uint32_t off = rd32(c->ebp.d - 8);
        if (off) return 0; /* the translated loop coming round */
        (void)first; keep(c, &before); draw_loop(c); keep(c, &after);
        memcpy(G(VERTS), before.verts, SPAN); memcpy(G(UVS), before.uv, SPAN);
        c->ebx.d = before.ebx; c->esi.d = before.esi; wr32(c->ebp.d - 4, before.uvp); wr32(c->ebp.d - 8, before.off);
        wr32(0x0091d380u, before.n); wr32(0x0091d354u, before.q);
        return 0;
    }
#endif
    draw_loop(c); return 1;
}

static void update(Cpu *c, uint32_t address, int (*native)(uint32_t)) {
    uint32_t p = ARG(c, 0);
    if (!the_fpu_mode(c)) { guest_lifted(address)(c); return; }
#ifndef __vita__
    if (checking()) {
        uint8_t was[0x30], mine[0x30]; uint32_t w = rd32(0x0091d2bcu), grid = rd32(0x0091d2c8u);
        int32_t x = (int32_t)((double)pf(p + 0x18) + (double)pf(p + 0x10)) >> 5, y = (int32_t)((double)pf(p + 0x1c) + (double)pf(p + 0x14)) >> 5;
        uint32_t at = x > 0 && y > 0 && x < (int32_t)w && y < (int32_t)rd32(0x0091d2c0u) ? grid + (w * (uint32_t)y + (uint32_t)x) * 4 : 0;
        uint32_t blood = at ? rd32(at) : 0;
        memcpy(was, G(p), 0x30);
        int done = native(p);
        memcpy(mine, G(p), 0x30); uint32_t blood_mine = at ? rd32(at) : 0;
        memcpy(G(p), was, 0x30); if (at) wr32(at, blood);
        guest_lifted(address)(c);
        if (done) verdict(address == 0x00444ea0u ? "flight" : "drip", memcmp(mine, G(p), 0x30) || (at && rd32(at) != blood_mine));
        return;
    }
#endif
    if (native(p)) c->esp.d += 4; /* the routine's own ret */
    else guest_lifted(address)(c);
}
static int drip_native(uint32_t p) { drip(p); return 1; }
static void u_fly(Cpu *c) { update(c, 0x00444ea0u, fly); }
static void u_drip(Cpu *c) { update(c, 0x00445cf0u, drip_native); }
void particles_native_init(void) { guest_intercept(0x00444ea0u, u_fly); guest_intercept(0x00445cf0u, u_drip); }

#else
#include <stdio.h>
/* The two tables of drops: 4096 slots of 0x30 bytes each, the first word 0 = free. */
static const uint32_t drops[2] = {0x00a070a0u, 0x009d5b40u};
static int ceiling = 300;

int particles_dispatch(Cpu *c) { /* head of the translated dispatcher: trim, and let it run */
    (void)c; static unsigned frames, most, cut; int alive = 0;
    for (int t = 0; t < 2; t++)
        for (uint32_t s = drops[t]; s < drops[t] + 0x30000u; s += 0x30) {
            __builtin_prefetch(G(s + 8 * 0x30));
            if (rd32(s) && ++alive > ceiling) { wr32(s, 0); cut++; }
        }
    if ((unsigned)alive > most) most = (unsigned)alive;
    if (++frames % 300 == 0) { trace("blood: %u drops at most, %u left out, ceiling %d", most, cut, ceiling); most = cut = 0; }
    return 0;
}
int particles_draw(Cpu *c) { (void)c; return 0; }
#ifndef __vita__
void particles_check(Cpu *c) { (void)c; }
#endif
void particles_native_init(void) { /* sangre.txt next to the data changes the ceiling */
    char path[1200]; snprintf(path, sizeof path, "%s/sangre.txt", host_data_dir);
    FILE *f = fopen(path, "rb");
#ifndef __vita__
    const char *e = getenv("TBP_BLOOD"); if (e) ceiling = atoi(e);
#endif
    if (f) { if (fscanf(f, "%d", &ceiling) != 1) ceiling = 300; fclose(f); }
}
#endif
