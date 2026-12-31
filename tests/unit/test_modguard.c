/* test_modguard.c: src/features/modguard.c with a real mod DLL that fails in every way (crashmod.c). Run by run_tests.bat. */
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>
static char g_last[600];
static void conlog(const char *f, ...) { va_list a; va_start(a, f); vsnprintf(g_last, sizeof(g_last), f, a); va_end(a); }
static int rd_ok(const void *p, size_t n) { MEMORY_BASIC_INFORMATION m; (void)n; return (uintptr_t)p > 0x10000 && VirtualQuery(p, &m, sizeof(m)) && m.State == MEM_COMMIT && !(m.Protect & (PAGE_NOACCESS | PAGE_GUARD)); }
#include "modguard.c"
static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAILED: " __VA_ARGS__); printf("  (%s)\n", g_last); } } while (0)
static char *volatile nul;

static LONG g_seen;
static void *g_resume;
static void game_code(void);
static LONG CALLBACK last(EXCEPTION_POINTERS *e) {           /* stands for "the game ends": skips the failing instruction's function */
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || e->ContextRecord->Rip - (DWORD64)(uintptr_t)game_code > 16) return EXCEPTION_CONTINUE_SEARCH;
    g_seen++;
    e->ContextRecord->Rcx = (DWORD64)(uintptr_t)&g_resume;    /* game_code reads through rcx: now it can */
    return EXCEPTION_CONTINUE_EXECUTION;
}
__attribute__((naked, noinline)) static void game_code(void) { __asm__("xorl %ecx, %ecx\n1: movq (%rcx), %rax\n ret\n"); }
int main(void) {
    (void)nul;
    char dll[MAX_PATH], msg[300];
    GetFullPathNameA("..\\..\\build\\tests\\crashmod.dll", sizeof(dll), dll, NULL);
    HMODULE h = LoadLibraryA(dll);
    if (!h) { printf("FAILED: crashmod.dll\n"); return 1; }
    mg_add("crashmod", h);
    AddVectoredExceptionHandler(0, last);
    static const char *const bad[] = { "bad_read", "bad_write", "bad_div", "bad_lib", "bad_call", "deep" };
    struct mg_mod *m = &g_mg[0];
    int v = 0;
    void (*fn)(void *) = (void (*)(void *))(void *)GetProcAddress(h, "ok");
    CHECK(fhx_guard_call((void *)fn, "ok", fn, &v) == 1 && v == 1, "a good call");
    for (int round = 0; round < 3; round++)
        for (int i = 0; i < 6; i++) {
            volatile double keep = 1.5 + i;
            volatile int kept = 12345 + i;
            v = 1;
            fn = (void (*)(void *))(void *)GetProcAddress(h, bad[i]);
            m->off = m->tell = 0;
            CHECK(fhx_guard_call((void *)fn, bad[i], fn, &v) == 0, "%s was not caught", bad[i]);
            CHECK(m->off && (strstr(m->why, "crashmod.dll+") || strstr(m->why, "empty pointer")) && strstr(m->why, bad[i]), "%s: wrong report: %s", bad[i], m->why);
            CHECK(keep == 1.5 + i && kept == 12345 + i && !TlsGetValue(g_mg_tls), "%s: state after it", bad[i]);
            CHECK(mg_tick(msg, sizeof(msg)) == 1 && strstr(msg, "crashmod") && !mg_tick(msg, sizeof(msg)), "%s: told once", bad[i]);
        }
    CHECK(!g_seen, "a caught failure still reached the game");
    fn = (void (*)(void *))(void *)GetProcAddress(h, "ok"); v = 0;
    CHECK(fhx_guard_call((void *)fn, "ok", fn, &v) == 0 && v == 0, "a switched-off mod is not called");
    m->off = m->tell = 0;
    fn = (void (*)(void *))(void *)GetProcAddress(h, "probe");
    CHECK(fhx_guard_call((void *)fn, "probe", fn, &v) == 1 && v == 7 && !m->off, "IsBadReadPtr in a mod");
    /* a failure in the game's code while the mod runs: goes its normal way, the mod is noted */
    void (*gc)(void) = game_code;
    fn = (void (*)(void *))(void *)GetProcAddress(h, "host");
    CHECK(fhx_guard_call((void *)fn, "its test", fn, &gc) == 1 && g_seen == 1 && !m->off, "the game's own failure is left alone (seen %ld)", g_seen);
    CHECK(strstr(g_last, "the mod crashmod: bad memory access in the game's code while the mod was in its test"), "named in the log: %s", g_last);
    if (!fails) printf("OK: a failing mod is caught and switched off\n");
    return fails != 0;
}
