/* crashmod.c: a mod that fails on purpose, for test_modguard.c (never shipped) */
#include <windows.h>
#include <string.h>
static volatile int zero; static char *volatile nul; static void (*volatile nofn)(void);
__declspec(dllexport) void ok(void *p) { *(int *)p += 1; }
__declspec(dllexport) void bad_read(void *p) { *(int *)p += 1; *(int *)p += *nul; }
__declspec(dllexport) void bad_write(void *p) { (void)p; *nul = 1; }
__declspec(dllexport) void bad_div(void *p) { *(int *)p /= zero; }
__declspec(dllexport) void bad_lib(void *p) { char b[8]; memcpy(b, nul + 1, (size_t)*(int *)p + 5); *(int *)p = b[0]; }
__declspec(dllexport) void bad_call(void *p) { (void)p; nofn(); }
__declspec(dllexport) void deep(void *p) { volatile char pad[3000]; pad[0] = 1; if (*(int *)p < 20) { *(int *)p += 1; deep(p); pad[1] = pad[0]; } else *nul = 2; }
__declspec(dllexport) void probe(void *p) { *(int *)p = IsBadReadPtr((void *)8, 4) ? 7 : 0; }
__declspec(dllexport) void host(void *p) { void (**f)(void) = p; (*f)(); }        /* calls into the "game" */
