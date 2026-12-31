/* modguard.c (2026-12-19): one bad mod must not take the game down. Included by fhu_core.inc.c (and by tests/unit/test_modguard.c).
 *
 * Every call into a mod (its init, events, commands, screens, HUDs) goes through fhx_guard_call. It notes the place it would return to
 * (RtlCaptureContext). When the mod's own code fails (a bad pointer, a division by zero ...; also inside a C library function the mod
 * called) the exception handler puts the thread back there: the call ends, the mod is switched off for this session, the game goes on.
 *
 * A failure in the game's or Unchained's code while a mod runs (a wrong id given to the API, say), or in a thread of the mod's own, takes its
 * normal way: the game may be half way through something. The log then names the mod, nothing more. */
#define MG_MAX 32
struct mg_mod { char name[64]; uint8_t *base; size_t size; volatile LONG off, tell; char why[200]; };
static struct mg_mod g_mg[MG_MAX];
static volatile LONG g_mg_n;
struct mg_guard { CONTEXT ctx; volatile LONG crashed; struct mg_mod *mod; const char *what; void (*call)(void *); struct mg_guard *up; };
int fhx_guard_call(const void *fn, const char *what, void (*call)(void *), void *arg);
static DWORD g_mg_tls = TLS_OUT_OF_INDEXES;

static struct mg_mod *mg_of(const void *addr) {
    const uint8_t *a = addr;
    for (LONG i = 0; i < g_mg_n; i++) if (a >= g_mg[i].base && a < g_mg[i].base + g_mg[i].size) return &g_mg[i];
    return NULL;
}
static int mg_system(uint64_t a, int *probe) {   /* in a Windows / C library DLL? *probe = in IsBadReadPtr & co. */
    HMODULE m = NULL;
    char p[MAX_PATH], w[MAX_PATH];
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)(uintptr_t)a, &m) || !m) return 0;
    if (!GetModuleFileNameA(m, p, sizeof(p))) return 0;
    UINT n = GetWindowsDirectoryA(w, sizeof(w));
    char *s = strrchr(p, '\\');
    *probe = s && (!_stricmp(s, "\\kernelbase.dll") || !_stricmp(s, "\\kernel32.dll"));
    return n && !_strnicmp(p, w, n);
}

/* ---- the handler ---- */
static int mg_same_fn(uint64_t a, const void *fn) {
    DWORD64 ib = 0, ib2 = 0;
    PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(a, &ib, NULL), h = RtlLookupFunctionEntry((DWORD64)(uintptr_t)fn, &ib2, NULL);
    return f && f == h;
}
static const char *mg_code(DWORD c) {
    return c == EXCEPTION_ACCESS_VIOLATION ? "bad memory access" : c == EXCEPTION_INT_DIVIDE_BY_ZERO ? "division by zero" :
           c == EXCEPTION_ILLEGAL_INSTRUCTION || c == EXCEPTION_PRIV_INSTRUCTION ? "bad instruction" : NULL;
}
static LONG CALLBACK mg_veh(EXCEPTION_POINTERS *e) {
    const char *kind = mg_code(e->ExceptionRecord->ExceptionCode);
    if (!kind || !g_mg_n) return EXCEPTION_CONTINUE_SEARCH;
    struct mg_guard *g = TlsGetValue(g_mg_tls);
    CONTEXT x = *e->ContextRecord;
    struct mg_mod *m = NULL;                     /* whose code: the first caller that isn't a Windows DLL */
    uint64_t at = 0;
    for (int i = 0; i < 24 && !m; i++) {
        int probe = 0;
        if ((m = mg_of((void *)(uintptr_t)x.Rip))) { at = x.Rip; break; }
        int sys = mg_system(x.Rip, &probe), known = rd_ok((void *)(uintptr_t)x.Rip, 1);
        if (probe && !i) return EXCEPTION_CONTINUE_SEARCH;       /* IsBadReadPtr: handled there */
        if (known && !sys) {                     /* the game's or Unchained's code */
            /* a jump to nowhere straight under the guard: the mod's last act was a call through an empty function pointer */
            if (i == 1 && g && !rd_ok((void *)(uintptr_t)e->ContextRecord->Rip, 1) &&
                (mg_same_fn(x.Rip, (void *)g->call) || mg_same_fn(x.Rip, (void *)fhx_guard_call))) m = g->mod;
            break;
        }
        DWORD64 ib = 0, est = 0;
        void *hd = NULL;
        PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(x.Rip, &ib, NULL);
        if (f) RtlVirtualUnwind(UNW_FLAG_NHANDLER, ib, x.Rip, f, &x, &hd, &est, NULL);
        else {                                   /* a leaf, or a call to nowhere: the return address is on top */
            if (!rd_ok((void *)(uintptr_t)x.Rsp, 8)) break;
            x.Rip = *(DWORD64 *)(uintptr_t)x.Rsp;
            x.Rsp += 8;
        }
        if (!x.Rip) break;
    }
    struct mg_mod *who = m ? m : g ? g->mod : NULL;
    if (!who) return EXCEPTION_CONTINUE_SEARCH;
    int back = g && m && g->mod == m;
    if (InterlockedCompareExchange(&who->tell, 1, 0) == 0) {
        if (m && !at) snprintf(who->why, sizeof(who->why), "a call through an empty pointer in %s", g->what);
        else if (m) snprintf(who->why, sizeof(who->why), "%s at %s.dll+%llx in %s", kind, who->name, (unsigned long long)(at - (uint64_t)(uintptr_t)m->base), g && g->mod == m ? g->what : "a thread of its own");
        else snprintf(who->why, sizeof(who->why), "%s in the game's code while the mod was in %s", kind, g->what);
    }
    if (back) {
        InterlockedExchange(&m->off, 1);
        g->crashed = 1;
        *e->ContextRecord = g->ctx;              /* right behind RtlCaptureContext in fhx_guard_call */
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    static volatile LONG said;
    if (InterlockedIncrement(&said) <= 4) conlog("! mods api: the mod %s: %s", who->name, who->why);
    return EXCEPTION_CONTINUE_SEARCH;
}

/* call(arg) for the mod that owns fn; what = for the log ("its command fh_x"). 1 = done, 0 = the mod is off or failed now */
DECLSPEC_IMPORT VOID NTAPI RtlCaptureContext(PCONTEXT) __attribute__((returns_twice));
__attribute__((noinline)) int fhx_guard_call(const void *fn, const char *what, void (*call)(void *), void *arg) {
    struct mg_mod *m = mg_of(fn);
    if (!m || g_mg_tls == TLS_OUT_OF_INDEXES) { call(arg); return 1; }
    if (m->off) return 0;
    struct mg_guard g;
    g.crashed = 0; g.mod = m; g.what = what; g.call = call;
    g.up = TlsGetValue(g_mg_tls);
    RtlCaptureContext(&g.ctx);
    if (g.crashed) {                             /* back from the handler */
        TlsSetValue(g_mg_tls, g.up);
        return 0;
    }
    TlsSetValue(g_mg_tls, &g);
    call(arg);
    TlsSetValue(g_mg_tls, g.up);
    return 1;
}

static void mg_short(const char *file, char *o, size_t n) {      /* "x\x.dll" / "x.dll" -> "x" */
    const char *s = strrchr(file, '\\');
    snprintf(o, n, "%s", s ? s + 1 : file);
    char *d = strrchr(o, '.');
    if (d) *d = 0;
}
static void mg_add(const char *name, HMODULE h) {
    if (g_mg_tls == TLS_OUT_OF_INDEXES) { g_mg_tls = TlsAlloc(); AddVectoredExceptionHandler(1, mg_veh); }
    if (g_mg_n >= MG_MAX) return;
    struct mg_mod *m = &g_mg[g_mg_n];
    memset(m, 0, sizeof(*m));
    snprintf(m->name, sizeof(m->name), "%s", name);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)((uint8_t *)h + ((IMAGE_DOS_HEADER *)h)->e_lfanew);
    m->base = (uint8_t *)h;
    m->size = nt->OptionalHeader.SizeOfImage;
    MemoryBarrier();
    g_mg_n++;
}
/* main thread, every frame: says what happened (a screen fails on the render thread) */
static int mg_tick(char *msg, size_t n) {        /* 1 = msg is for the console */
    for (LONG i = 0; i < g_mg_n; i++)
        if (g_mg[i].off && g_mg[i].tell == 1) {
            g_mg[i].tell = 2;
            conlog("! mods api: %s failed: %s. It is switched off until the next start", g_mg[i].name, g_mg[i].why);
            snprintf(msg, n, "The mod %s crashed and is off until the next start (%s).", g_mg[i].name, g_mg[i].why);
            return 1;
        }
    return 0;
}
