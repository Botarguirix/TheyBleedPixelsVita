#include "host.h"
#include <SDL2/SDL.h>
void platform_log(const char *line) { (void)line; }
uint64_t platform_ticks_us(void) {
    static uint64_t start, f;
    if (!f) { f = SDL_GetPerformanceFrequency(); start = SDL_GetPerformanceCounter(); }
    uint64_t t = SDL_GetPerformanceCounter() - start;
    return t / f * 1000000u + t % f * 1000000u / f;
}
void platform_sleep_ms(uint32_t ms) { SDL_Delay(ms); }
int host_stats(void) { return 1; }
