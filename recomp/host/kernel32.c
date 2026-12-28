/* KERNEL32 for the recompiled game: what its CRT start-up and file code need.
 * Portable C. Derived from Touhou123Vita (MIT, see licencias/). */
#include "host.h"
#include <ctype.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <time.h>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#define mkdir_host(p) _mkdir(p)
#define trunc_host(f) _chsize(_fileno(f), ftell(f))
#else
#include <unistd.h>
#define mkdir_host(p) mkdir(p, 0755)
#define trunc_host(f) ftruncate(fileno(f), ftell(f))
#endif
enum { TLS_SLOTS = 64, TIB_TLS = 0xE10, HEAP_HANDLE = 0x7E000000, HEAP_ZERO = 8 };
static uint8_t tls_used[TLS_SLOTS];

static void put_wide(uint32_t dst, const char *s) { uint32_t i = 0; do wr16(dst + 2 * i, (uint8_t)s[i]); while (s[i++]); }
static void get_wide(uint32_t src, char *out, size_t n) {
    size_t i = 0;
    for (; i + 1 < n && rd16(src + 2 * (uint32_t)i); i++) out[i] = (char)rd16(src + 2 * (uint32_t)i);
    out[i] = 0;
}
static uint32_t wide_strdup(const char *s) { uint32_t p = heap_alloc(2 * (uint32_t)strlen(s) + 2, 0); put_wide(p, s); return p; }

API(GetCurrentProcessId) { ret_stdcall(c, 0x1000, 0); }
API(GetCurrentThreadId) { ret_stdcall(c, 0x1004, 0); }
API(GetCurrentProcess) { ret_stdcall(c, 0xFFFFFFFFu, 0); }
API(IsDebuggerPresent) { ret_stdcall(c, 0, 0); }
API(SetUnhandledExceptionFilter) { ret_stdcall(c, 0, 1); }
API(GetLastError) { ret_stdcall(c, last_error, 0); }
API(SetLastError) { last_error = ARG(c, 0); ret_stdcall(c, 0, 1); }
API(ExitProcess) { host_exit(c, ARG(c, 0), "ExitProcess"); }
API(TerminateProcess) { host_exit(c, ARG(c, 1), "TerminateProcess"); }
API(GetTickCount) { ret_stdcall(c, (uint32_t)(game_ticks_us() / 1000u), 0); }
API(QueryPerformanceCounter) {
    wr64(ARG(c, 0), game_ticks_us()); /* 1 MHz counter */
    ret_stdcall(c, 1, 1);
}
API(GetSystemTimeAsFileTime) {
    /* FILETIME: 100 ns since 1601; a fixed date in the repeatable test runs */
    uint64_t t = ((uint64_t)(getenv("TBP_FAST") ? 1767225600 : time(NULL)) + 11644473600ull) * 10000000ull;
    wr64(ARG(c, 0), t);
    ret_stdcall(c, 0, 1);
}
API(HeapCreate) { ret_stdcall(c, HEAP_HANDLE, 3); }
API(HeapDestroy) { ret_stdcall(c, 1, 1); }
API(GetProcessHeap) { ret_stdcall(c, HEAP_HANDLE, 0); }
API(HeapAlloc) { ret_stdcall(c, heap_alloc(ARG(c, 2), ARG(c, 1) & HEAP_ZERO), 3); }
API(HeapReAlloc) { ret_stdcall(c, heap_realloc(ARG(c, 2), ARG(c, 3), ARG(c, 1) & HEAP_ZERO), 4); }
API(VirtualAlloc) { ret_stdcall(c, virtual_alloc(ARG(c, 0), ARG(c, 1)), 4); }
API(VirtualFree) { ret_stdcall(c, 1, 3); }
API(TlsAlloc) {
    for (unsigned i = 0; i < TLS_SLOTS; i++) {
        if (!tls_used[i]) {
            tls_used[i] = 1;
            wr32(c->fs_base + TIB_TLS + 4 * i, 0);
            ret_stdcall(c, i, 0);
            return;
        }
    }
    ret_stdcall(c, 0xFFFFFFFFu, 0);
}
API(TlsFree) { if (ARG(c, 0) < TLS_SLOTS) tls_used[ARG(c, 0)] = 0; ret_stdcall(c, 1, 1); }
API(TlsGetValue) {
    uint32_t i = ARG(c, 0);
    last_error = 0;
    ret_stdcall(c, i < TLS_SLOTS ? rd32(c->fs_base + TIB_TLS + 4 * i) : 0, 1);
}
API(TlsSetValue) {
    uint32_t i = ARG(c, 0);
    if (i < TLS_SLOTS)
        wr32(c->fs_base + TIB_TLS + 4 * i, ARG(c, 1));
    ret_stdcall(c, i < TLS_SLOTS, 2);
}
API(FreeEnvironmentStrings) { ret_stdcall(c, 1, 1); }
API(InterlockedIncrement) {
    uint32_t p = ARG(c, 0);
    ret_stdcall(c, __atomic_add_fetch((uint32_t *)G(p), 1, __ATOMIC_SEQ_CST), 1);
}
API(InterlockedDecrement) {
    uint32_t p = ARG(c, 0);
    ret_stdcall(c, __atomic_sub_fetch((uint32_t *)G(p), 1, __ATOMIC_SEQ_CST), 1);
}
API(InterlockedExchange) {
    ret_stdcall(c, __atomic_exchange_n((uint32_t *)G(ARG(c, 0)), ARG(c, 1), __ATOMIC_SEQ_CST), 2);
}
API(InterlockedCompareExchange) {
    uint32_t expected = ARG(c, 2);
    __atomic_compare_exchange_n((uint32_t *)G(ARG(c, 0)), &expected, ARG(c, 1), 0,
                                __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    ret_stdcall(c, expected, 3);
}
API(SetStdHandle) { ret_stdcall(c, 1, 2); }
API(SetHandleCount) { ret_stdcall(c, ARG(c, 0), 1); }
API(GetStringTypeW) {
    /* CT_CTYPE1 classification for ASCII; other characters are reported as alpha. */
    uint32_t src = ARG(c, 1), out = ARG(c, 3);
    int32_t len = (int32_t)ARG(c, 2);
    if (len < 0)
        for (len = 0; rd16(src + 2 * len); len++) {}
    for (int32_t i = 0; i < len; i++) {
        uint16_t ch = rd16(src + 2 * i), t = 0;
        if (ch < 0x80) {
            if (ch >= 'A' && ch <= 'Z') t |= 0x101;  /* UPPER | ALPHA */
            if (ch >= 'a' && ch <= 'z') t |= 0x102;  /* LOWER | ALPHA */
            if (ch >= '0' && ch <= '9') t |= 0x004 | 0x080; /* DIGIT | XDIGIT */
            if ((ch >= 'A' && ch <= 'F') || (ch >= 'a' && ch <= 'f')) t |= 0x080;
            if (ch == ' ' || (ch >= 9 && ch <= 13)) t |= 0x008; /* SPACE */
            if (ch == ' ' || ch == '\t') t |= 0x040; /* BLANK */
            if (ch < 32 || ch == 127) t |= 0x020;  /* CNTRL */
            if (ch > 32 && ch < 127 && !(t & 0x107)) t |= 0x010; /* PUNCT */
        } else {
            t = 0x100;
        }
        wr16(out + 2 * i, t);
    }
    ret_stdcall(c, 1, 4);
}
API(LCMapStringW) {
    /* Used by the CRT for case tables: identity copy of the source. */
    uint32_t src = ARG(c, 2), dst = ARG(c, 4), cap = ARG(c, 5);
    int32_t len = (int32_t)ARG(c, 3);
    if (len < 0) {
        for (len = 0; rd16(src + 2 * len); len++) {}
        len++;
    }
    uint32_t flags = ARG(c, 1);
    if (cap) {
        if ((uint32_t)len > cap) { ret_stdcall(c, 0, 6); return; }
        for (int32_t i = 0; i < len; i++) {
            uint16_t ch = rd16(src + 2 * i);
            if ((flags & 0x100) && ch >= 'A' && ch <= 'Z') ch += 32;   /* LCMAP_LOWERCASE */
            if ((flags & 0x200) && ch >= 'a' && ch <= 'z') ch -= 32;   /* LCMAP_UPPERCASE */
            wr16(dst + 2 * i, ch);
        }
    }
    ret_stdcall(c, (uint32_t)len, 6);
}
API(FlushFileBuffers) {
    FILE *f = handle_get(ARG(c, 0), H_FILE);
    if (f) fflush(f);
    ret_stdcall(c, 1, 1);
}
static int fold(int ch) { return ch >= 'A' && ch <= 'Z' ? ch + 32 : ch; }
static uint32_t compare_units(uint32_t flags, const void *a, int32_t na, const void *b, int32_t nb, int wide) {
    for (int32_t i = 0; ; i++) {
        int ea = wide ? i >= na : i >= na || ((const uint8_t *)a)[i] == 0 ? 1 : 0;
        int eb = wide ? i >= nb : i >= nb || ((const uint8_t *)b)[i] == 0 ? 1 : 0;
        if (ea || eb) return ea && eb ? 2 : ea ? 1 : 3;
        int x = wide ? ((const uint16_t *)a)[i] : ((const uint8_t *)a)[i];
        int y = wide ? ((const uint16_t *)b)[i] : ((const uint8_t *)b)[i];
        if (flags & 1 /* NORM_IGNORECASE */) { x = fold(x); y = fold(y); }
        if (x != y) return x < y ? 1 : 3;
    }
}
API(CompareStringW) {
    const uint16_t *a = (const uint16_t *)G(ARG(c, 2)), *b = (const uint16_t *)G(ARG(c, 4));
    int32_t na = (int32_t)ARG(c, 3), nb = (int32_t)ARG(c, 5);
    if (na < 0) for (na = 0; a[na]; na++) {}
    if (nb < 0) for (nb = 0; b[nb]; nb++) {}
    ret_stdcall(c, compare_units(ARG(c, 1), a, na, b, nb, 1), 6);
}
API(GetConsoleMode) { ret_stdcall(c, 0, 2); }
API(RaiseException) {
    trace("RaiseException(code=%08x, flags=%u, args=%u)", ARG(c, 0), ARG(c, 1), ARG(c, 2));
    host_exit(c, 0xE06D7363u, "RaiseException (C++ throw): SEH unwinding is not implemented");
}

API(Sleep) { platform_sleep_ms(ARG(c, 0)); ret_stdcall(c, 0, 1); }
API(HeapFree) { heap_free(ARG(c, 2)); ret_stdcall(c, 1, 3); }
API(HeapSize) { ret_stdcall(c, heap_size(ARG(c, 2)), 3); }
API(LocalFree) { heap_free(ARG(c, 0)); ret_stdcall(c, 0, 1); }
API(True1) { ret_stdcall(c, 1, 1); }
API(True2) { ret_stdcall(c, 1, 2); }
API(HeapSetInformation) { ret_stdcall(c, 1, 4); }
API(IsProcessorFeaturePresent) { ret_stdcall(c, 0, 1); } /* no SSE2: the CRT keeps its x87 paths */
API(Identity) { ret_stdcall(c, ARG(c, 0), 1); }           /* EncodePointer / DecodePointer */
API(GetTimeZoneInformation) { memset(G(ARG(c, 0)), 0, 172); ret_stdcall(c, 0, 1); }

/* modules */
API(GetModuleHandleW) {
    char s[64] = "";
    if (ARG(c, 0)) get_wide(ARG(c, 0), s, sizeof s);
    ret_stdcall(c, !ARG(c, 0) ? guest_image_base : !_stricmp(s, "kernel32.dll") ? FAKE_MODULE_KERNEL32 : 0, 1);
}
API(LoadLibraryW) { last_error = 126; ret_stdcall(c, 0, 1); }
API(GetProcAddress) {
    uint32_t r = ARG(c, 1) >= 0x10000 ? api_address(STR(ARG(c, 1))) : 0;
    if (!r) last_error = 127;
    ret_stdcall(c, r, 2);
}
static const char exe_name[] = "C:\\TBP\\They Bleed Pixels PC.exe", command[] = "\"C:\\TBP\\They Bleed Pixels PC.exe\"";
API(GetModuleFileNameA) { snprintf(STR(ARG(c, 1)), ARG(c, 2), "%s", exe_name); ret_stdcall(c, sizeof exe_name - 1, 3); }
API(GetModuleFileNameW) { if (ARG(c, 2) > sizeof exe_name) put_wide(ARG(c, 1), exe_name); ret_stdcall(c, sizeof exe_name - 1, 3); }
API(GetCommandLineA) { static uint32_t p; if (!p) p = guest_strdup(command); ret_stdcall(c, p, 0); }
API(GetCommandLineW) { static uint32_t p; if (!p) p = wide_strdup(command); ret_stdcall(c, p, 0); }
API(CommandLineToArgvW) {
    uint32_t p = heap_alloc(8 + 2 * sizeof exe_name, 1);
    wr32(p, p + 8);
    put_wide(p + 8, exe_name);
    wr32(ARG(c, 1), 1);
    ret_stdcall(c, p, 2);
}
API(GetStartupInfoW) { memset(G(ARG(c, 0)), 0, 68); wr32(ARG(c, 0), 68); ret_stdcall(c, 0, 1); }
API(GetEnvironmentStringsW) { ret_stdcall(c, heap_alloc(4, 1), 0); }

/* critical sections: the guest runs on one host thread */
API(CriticalSection1) { ret_stdcall(c, 0, 1); }

/* code page 1252, treated as Latin-1; 65001 is UTF-8 */
API(GetACP) { ret_stdcall(c, 1252, 0); }
API(GetCPInfo) { uint32_t p = ARG(c, 1); memset(G(p), 0, 20); wr32(p, 1); wr8(p + 4, '?'); ret_stdcall(c, 1, 2); }
API(MultiByteToWideChar) {
    uint32_t src = ARG(c, 2), dst = ARG(c, 4), cap = ARG(c, 5), n = ARG(c, 3), o = 0;
    if (n == 0xFFFFFFFFu) n = (uint32_t)strlen(STR(src)) + 1;
    for (uint32_t i = 0; i < n;) {
        uint32_t ch = rd8(src + i++);
        if (ARG(c, 0) == 65001 && ch >= 0xC0) {
            int more = ch >= 0xF0 ? 3 : ch >= 0xE0 ? 2 : 1;
            ch &= 0x3Fu >> more;
            while (more-- && i < n) ch = ch << 6 | (rd8(src + i++) & 0x3F);
        }
        if (cap) { if (o >= cap) { last_error = 122; ret_stdcall(c, 0, 6); return; } wr16(dst + 2 * o, (uint16_t)ch); }
        o++;
    }
    ret_stdcall(c, o, 6);
}
API(WideCharToMultiByte) {
    uint32_t src = ARG(c, 2), dst = ARG(c, 4), cap = ARG(c, 5), n = ARG(c, 3), o = 0;
    if (n == 0xFFFFFFFFu) { for (n = 0; rd16(src + 2 * n); n++) {} n++; }
    if (ARG(c, 7)) wr32(ARG(c, 7), 0);
    for (uint32_t i = 0; i < n; i++) {
        uint32_t ch = rd16(src + 2 * i), k = 1; uint8_t b[3] = {(uint8_t)ch};
        if (ARG(c, 0) == 65001 && ch >= 0x80) {
            if (ch < 0x800) { b[0] = (uint8_t)(0xC0 | ch >> 6); b[1] = (uint8_t)(0x80 | (ch & 63)); k = 2; }
            else { b[0] = (uint8_t)(0xE0 | ch >> 12); b[1] = (uint8_t)(0x80 | (ch >> 6 & 63)); b[2] = (uint8_t)(0x80 | (ch & 63)); k = 3; }
        } else if (ch > 255) b[0] = '?';
        if (cap) { if (o + k > cap) { last_error = 122; ret_stdcall(c, 0, 8); return; } memcpy(G(dst + o), b, k); }
        o += k;
    }
    ret_stdcall(c, o, 8);
}

/* files */
API(GetStdHandle) { static uint32_t h; if (!h) h = handle_new(H_STD, NULL, 0); ret_stdcall(c, h, 1); }
API(GetFileType) { ret_stdcall(c, handle_get(ARG(c, 0), H_FILE) ? 1 : 2, 1); }
static uint32_t create_file(const char *name, uint32_t access, uint32_t disposition) {
    char path[2100];
    int write = (access & 0x40000000u) != 0;
    FILE *f = NULL;
    path_to_host(name, write, path, sizeof path);
    if (!write) f = fopen(path, "rb");
    else if (disposition == 1 || disposition == 2 || disposition == 5) f = fopen(path, "w+b");
    else {
        f = fopen(path, "r+b");
        if (!f) { /* the original stays untouched: work on a copy in the save directory */
            char from[2100];
            path_to_host(name, 0, from, sizeof from);
            FILE *in = fopen(from, "rb");
            if (in || disposition == 4) f = fopen(path, "w+b");
            if (in && f) { char b[4096]; size_t k; while ((k = fread(b, 1, sizeof b, in)) > 0) fwrite(b, 1, k, f); fseek(f, 0, SEEK_SET); }
            if (in) fclose(in);
        }
    }
    uint32_t h = f ? handle_new(H_FILE, f, 0) : 0xFFFFFFFFu;
    last_error = f ? 0 : 2;
    trace("CreateFile(%s, %s) = %08x", name, write ? "write" : "read", h);
    return h;
}
API(CreateFileA) { ret_stdcall(c, create_file(STR(ARG(c, 0)), ARG(c, 1), ARG(c, 4)), 7); }
API(CreateFileW) { char n[1024]; get_wide(ARG(c, 0), n, sizeof n); ret_stdcall(c, create_file(n, ARG(c, 1), ARG(c, 4)), 7); }
API(ReadFile) {
    FILE *f = handle_get(ARG(c, 0), H_FILE);
    uint32_t n = f ? (uint32_t)fread(G(ARG(c, 1)), 1, ARG(c, 2), f) : 0;
    if (ARG(c, 3)) wr32(ARG(c, 3), n);
    ret_stdcall(c, f != NULL, 5);
}
API(WriteFile) {
    uint32_t n = ARG(c, 2); FILE *f = handle_get(ARG(c, 0), H_FILE);
    if (f) n = (uint32_t)fwrite(G(ARG(c, 1)), 1, n, f);
    else trace("stdout: %.*s", (int)n, STR(ARG(c, 1)));
    if (ARG(c, 3)) wr32(ARG(c, 3), n);
    ret_stdcall(c, 1, 5);
}
API(WriteConsoleW) { if (ARG(c, 3)) wr32(ARG(c, 3), ARG(c, 2)); ret_stdcall(c, 1, 5); }
API(SetFilePointer) {
    FILE *f = handle_get(ARG(c, 0), H_FILE);
    if (!f || fseek(f, (int32_t)ARG(c, 1), (int)ARG(c, 3))) { last_error = 131; ret_stdcall(c, 0xFFFFFFFFu, 4); return; }
    if (ARG(c, 2)) wr32(ARG(c, 2), 0);
    last_error = 0;
    ret_stdcall(c, (uint32_t)ftell(f), 4);
}
API(SetEndOfFile) { FILE *f = handle_get(ARG(c, 0), H_FILE); if (f) { fflush(f); trunc_host(f); } ret_stdcall(c, f != NULL, 1); }
API(CloseHandle) { handle_close(ARG(c, 0)); ret_stdcall(c, 1, 1); }
API(CreateDirectoryA) {
    char p[2100]; path_to_host(STR(ARG(c, 0)), 1, p, sizeof p);
    int ok = mkdir_host(p) == 0;
    if (!ok) last_error = 183;
    trace("CreateDirectory(%s) = %d", STR(ARG(c, 0)), ok);
    ret_stdcall(c, (uint32_t)ok, 2);
}
API(DeleteFileA) { char p[2100]; path_to_host(STR(ARG(c, 0)), 1, p, sizeof p); int ok = remove(p) == 0; if (!ok) last_error = 2; ret_stdcall(c, (uint32_t)ok, 1); }
API(MoveFileA) {
    char a[2100], b[2100]; path_to_host(STR(ARG(c, 0)), 1, a, sizeof a); path_to_host(STR(ARG(c, 1)), 1, b, sizeof b);
    int ok = rename(a, b) == 0; if (!ok) last_error = 2; ret_stdcall(c, (uint32_t)ok, 2);
}
API(UnhandledExceptionFilter) { host_exit(c, 0xC0000409u, "fatal CRT error in the game (UnhandledExceptionFilter)"); }

#define E(n) {#n, n}
const ApiEntry api_kernel32[] = {
    E(GetCurrentProcessId), E(GetCurrentThreadId), E(GetCurrentProcess), E(IsDebuggerPresent), E(SetUnhandledExceptionFilter),
    E(GetLastError), E(SetLastError), E(ExitProcess), E(TerminateProcess), E(GetTickCount),
    E(QueryPerformanceCounter), E(GetSystemTimeAsFileTime), E(HeapCreate), E(HeapDestroy), E(GetProcessHeap),
    E(HeapAlloc), E(HeapReAlloc), E(VirtualAlloc), E(VirtualFree), E(TlsAlloc),
    E(TlsFree), E(TlsGetValue), E(TlsSetValue), E(InterlockedIncrement), E(InterlockedDecrement),
    E(InterlockedExchange), E(InterlockedCompareExchange), E(SetStdHandle), E(SetHandleCount), E(GetStringTypeW),
    E(LCMapStringW), E(FlushFileBuffers), E(CompareStringW), E(GetConsoleMode), E(RaiseException),
    E(Sleep), E(HeapFree), E(HeapSize), E(LocalFree), E(HeapSetInformation),
    E(IsProcessorFeaturePresent), E(GetTimeZoneInformation), E(GetModuleHandleW), E(LoadLibraryW), E(GetProcAddress),
    E(GetModuleFileNameA), E(GetModuleFileNameW), E(GetCommandLineA), E(GetCommandLineW), E(CommandLineToArgvW),
    E(GetStartupInfoW), E(GetEnvironmentStringsW), E(GetACP), E(GetCPInfo), E(MultiByteToWideChar),
    E(WideCharToMultiByte), E(GetStdHandle), E(GetFileType), E(CreateFileA), E(CreateFileW),
    E(ReadFile), E(WriteFile), E(WriteConsoleW), E(SetFilePointer), E(SetEndOfFile),
    E(CloseHandle), E(CreateDirectoryA), E(DeleteFileA), E(MoveFileA), E(UnhandledExceptionFilter),
    {"FreeEnvironmentStringsW", FreeEnvironmentStrings}, {"EncodePointer", Identity}, {"DecodePointer", Identity},
    {"InitializeCriticalSectionAndSpinCount", True2}, {"IsValidCodePage", True1},
    {"DeleteCriticalSection", CriticalSection1}, {"EnterCriticalSection", CriticalSection1},
    {"LeaveCriticalSection", CriticalSection1}, {"GetOEMCP", GetACP}, {"GetConsoleCP", GetACP},
    {"GetConsoleOutputCP", GetACP}, {NULL, NULL}};
