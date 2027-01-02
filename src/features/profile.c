/* fh_profile <seconds> <ms> (2027-01-01): only what ran in frames that took longer than that many ms (hitches): the samples of a frame are kept until it is over. */
/* profile.c (included by version_proxy.c): fh_profile [seconds] (developer, 2026-12-16): where the game's time goes, and how
 * much of it is our code. A helper thread stops the busiest threads for a moment about 500 times a second, walks their
 * stack and lets them go on. Counted per function (start rva): "self" = it was running, "in" = it was running or had
 * called what ran. <game>\fh_profile.txt: T lines = threads (CPU share), F lines = functions, M = modules; names:
 * research/ghidra/profile_names.py. No allocation and no logging while a thread is stopped (it may hold the lock). */
#include <psapi.h>
#include <mmsystem.h>
#define PF_THREADS 6
#define PF_HASH 32768
#define PF_DEPTH 48
struct pf_fn { uint64_t key; uint32_t self, in, stamp; };      /* key = thread index << 56 | module << 48 | function start (offset) */
static struct pf_fn *g_pf;
static volatile LONG g_pf_on;
static int g_pf_secs, g_pf_ms;
#define PF_PEND 4096
static struct { uint8_t k, n, ours; uint64_t fn[PF_DEPTH]; } *g_pf_pend;
static DWORD g_pf_main;                                     /* the thread that runs the console (the game's main thread) */
static HMODULE g_pf_self;
static uint32_t g_pf_selfsize;

static struct pf_fn *pf_slot(uint64_t key) {
    uint64_t h = key * 0x9E3779B97F4A7C15ull;
    for (unsigned i = (unsigned)(h >> 49), n = 0; n < PF_HASH; i = (i + 1) & (PF_HASH - 1), n++) {
        if (g_pf[i].key == key) return &g_pf[i];
        if (!g_pf[i].key) { g_pf[i].key = key; return &g_pf[i]; }
    }
    return NULL;
}
static DWORD WINAPI profile_thread(void *p) {
    (void)p;
    static struct { HANDLE h; DWORD id; uint64_t cpu0; double share; uint32_t samples, ours; } th[PF_THREADS], all[256];
    int na = 0, nt = 0;
    DWORD me = GetCurrentThreadId(), pid = GetCurrentProcessId();
    HANDLE sn = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 te = { .dwSize = sizeof(te) };
    for (BOOL ok = Thread32First(sn, &te); ok && na < 256; ok = Thread32Next(sn, &te))
        if (te.th32OwnerProcessID == pid && te.th32ThreadID != me) {
            HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, te.th32ThreadID);
            if (h) { all[na].h = h; all[na].id = te.th32ThreadID; na++; }
        }
    CloseHandle(sn);
#define CPU(h, v) do { FILETIME f_c, f_e, f_k, f_u; if (GetThreadTimes(h, &f_c, &f_e, &f_k, &f_u)) v = (((uint64_t)f_k.dwHighDateTime << 32) | f_k.dwLowDateTime) + (((uint64_t)f_u.dwHighDateTime << 32) | f_u.dwLowDateTime); } while (0)
    for (int i = 0; i < na; i++) CPU(all[i].h, all[i].cpu0);
    Sleep(1000);
    for (int i = 0; i < na; i++) { uint64_t c = 0; CPU(all[i].h, c); all[i].share = (double)(c - all[i].cpu0) / 1e7; }
    for (int k = 0; k < PF_THREADS; k++) {                  /* the main thread, then the busiest ones (over 10 % of a core) */
        int best = -1;
        for (int i = 0; i < na; i++) {
            if (!all[i].h) continue;
            if (!k && all[i].id == g_pf_main) { best = i; break; }
            if (k && all[i].share > 0.10 && (best < 0 || all[i].share > all[best].share)) best = i;
        }
        if (best < 0) { if (!k) continue; break; }
        th[nt] = all[best]; th[nt].samples = th[nt].ours = 0; CPU(th[nt].h, th[nt].cpu0);
        all[best].h = NULL; nt++;
    }
    memset(g_pf, 0, sizeof(*g_pf) * PF_HASH);
    LARGE_INTEGER q, t0, t;
    QueryPerformanceFrequency(&q); QueryPerformanceCounter(&t0);
    LONG fr0 = overlay_present_count();
    uint32_t stamp = 0, lost = 0, slow = 0; int np = 0; LONG frame = g_frame_no;
    timeBeginPeriod(1);
    do {
        Sleep(g_pf_ms ? 1 : 2);
        if (g_pf_ms && g_frame_no != frame) {                /* the frame is over: was it a slow one? */
            int keep = g_frame_no == frame + 1 && g_frame_ms >= g_pf_ms;
            frame = g_frame_no; slow += keep;
            for (int j = 0; keep && j < np; j++) {
                int k = g_pf_pend[j].k;
                th[k].samples++; th[k].ours += g_pf_pend[j].ours; stamp++;
                for (int i = 0; i < g_pf_pend[j].n; i++) {
                    struct pf_fn *s = pf_slot((uint64_t)(k + 1) << 56 | g_pf_pend[j].fn[i]);
                    if (!s) continue;
                    if (!i) s->self++;
                    if (s->stamp != stamp) { s->stamp = stamp; s->in++; }
                }
            }
            np = 0;
        }
        for (int k = 0; k < nt; k++) {
            uint64_t fn[PF_DEPTH]; int n = 0, ours = 0;
            CONTEXT x;
            x.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
            if (SuspendThread(th[k].h) == (DWORD)-1) continue;
            if (GetThreadContext(th[k].h, &x)) {
                ULONG_PTR lo = 0, hi = 0;                   /* stay on that thread's own stack */
                MEMORY_BASIC_INFORMATION mi;
                if (VirtualQuery((void *)(uintptr_t)x.Rsp, &mi, sizeof(mi))) { lo = (ULONG_PTR)mi.BaseAddress; hi = lo + mi.RegionSize; }
                while (n < PF_DEPTH && x.Rip && x.Rsp >= lo && x.Rsp + 8 <= hi) {
                    DWORD64 ib = 0, est = 0;
                    void *hd = NULL;
                    PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(x.Rip, &ib, NULL);
                    uint64_t mod = ib == (DWORD64)(uintptr_t)g_game_base ? 1 : ib == (DWORD64)(uintptr_t)g_pf_self ? 2 : 3;
                    if (!ib && x.Rip >= (DWORD64)(uintptr_t)g_pf_self && x.Rip < (DWORD64)(uintptr_t)g_pf_self + g_pf_selfsize) { mod = 2; ib = (DWORD64)(uintptr_t)g_pf_self; }
                    if (mod == 2) ours = 1;
                    fn[n++] = mod << 48 | (mod == 3 ? (x.Rip >> 16 & 0xFFFFFFFF) : f ? f->BeginAddress : (uint32_t)(x.Rip - ib));
                    if (f) RtlVirtualUnwind(UNW_FLAG_NHANDLER, ib, x.Rip, f, &x, &hd, &est, NULL);
                    else { x.Rip = *(DWORD64 *)(uintptr_t)x.Rsp; x.Rsp += 8; }
                }
            }
            ResumeThread(th[k].h);
            if (!n) { lost++; continue; }
            if (g_pf_ms) {
                if (np < PF_PEND) { g_pf_pend[np].k = (uint8_t)k; g_pf_pend[np].n = (uint8_t)n; g_pf_pend[np].ours = (uint8_t)ours; memcpy(g_pf_pend[np].fn, fn, sizeof(fn[0]) * n); np++; }
                continue;
            }
            th[k].samples++; th[k].ours += ours; stamp++;
            for (int i = 0; i < n; i++) {
                struct pf_fn *s = pf_slot((uint64_t)(k + 1) << 56 | fn[i]);
                if (!s) continue;
                if (!i) s->self++;
                if (s->stamp != stamp) { s->stamp = stamp; s->in++; }   /* recursion counts once */
            }
        }
        QueryPerformanceCounter(&t);
    } while ((t.QuadPart - t0.QuadPart) < (LONGLONG)g_pf_secs * q.QuadPart);
    timeEndPeriod(1);
    double secs = (double)(t.QuadPart - t0.QuadPart) / q.QuadPart;
    LONG fr = overlay_present_count() - fr0;
    char p1[MAX_PATH];
    GetModuleFileNameA(NULL, p1, sizeof(p1));
    char *sl = strrchr(p1, '\\');
    FILE *f = NULL;
    if (sl) { strcpy(sl + 1, "fh_profile.txt"); f = fopen(p1, "w"); }
    char sum[400]; int m = 0;
    if (f) fprintf(f, "# %.1f s, %ld frames (%.1f fps), %u samples lost; threads: index id cpu%% samples ours\n", secs, (long)fr, fr / secs, lost);
    for (int k = 0; k < nt; k++) {
        uint64_t c = 0;
        CPU(th[k].h, c);
        double cpu = (c - th[k].cpu0) / 1e5 / secs;
        if (f) fprintf(f, "T %d %lu %.0f %u %u%s\n", k + 1, (unsigned long)th[k].id, cpu, th[k].samples, th[k].ours, th[k].id == g_pf_main ? " main" : "");
        if (m < 300) m += snprintf(sum + m, sizeof(sum) - m, " %s %.0f%% cpu, ours %.1f%%;", th[k].id == g_pf_main ? "main" : "thread", cpu, th[k].samples ? 100.0 * th[k].ours / th[k].samples : 0.0);
        CloseHandle(th[k].h);
    }
    for (int i = 0; i < na; i++) if (all[i].h) CloseHandle(all[i].h);
    if (f) {
        fprintf(f, "# function: thread module(1 game 2 ours 3 other, address >> 16) start self in\n");
        for (int i = 0; i < PF_HASH; i++)
            if (g_pf[i].key && g_pf[i].in > 1)
                fprintf(f, "F %d %d %x %u %u\n", (int)(g_pf[i].key >> 56), (int)(g_pf[i].key >> 48 & 0xFF), (unsigned)(g_pf[i].key & 0xFFFFFFFF), g_pf[i].self, g_pf[i].in);
        HMODULE mods[512]; DWORD need = 0;                  /* to name the module 3 addresses */
        if (EnumProcessModules(GetCurrentProcess(), mods, sizeof(mods), &need))
            for (DWORD i = 0; i < need / sizeof(mods[0]) && i < 512; i++) {
                MODULEINFO mi; char nm[MAX_PATH] = "";
                if (GetModuleInformation(GetCurrentProcess(), mods[i], &mi, sizeof(mi)) && GetModuleBaseNameA(GetCurrentProcess(), mods[i], nm, sizeof(nm)))
                    fprintf(f, "M %llx %lx %s\n", (unsigned long long)(uintptr_t)mi.lpBaseOfDll >> 16 & 0xFFFFFFFF, (unsigned long)mi.SizeOfImage >> 16, nm);
            }
        fclose(f);
    }
    if (g_pf_ms) conlog("fh_profile: %u frames over %d ms in %.0f s", slow, g_pf_ms, secs);
    conlog("fh_profile: %.0f s, %.1f fps;%s details in fh_profile.txt", secs, fr / secs, sum);
    InterlockedExchange(&g_pf_on, 0);
    return 0;
#undef CPU
}
static void profile_command(void *console, const char *a) {
    int s = atoi(a), lim = 0;
    sscanf(a, "%*d %d", &lim);
    g_pf_secs = s >= 2 && s <= 120 ? s : 20;
    g_pf_main = GetCurrentThreadId();
    if (InterlockedCompareExchange(&g_pf_on, 1, 0)) { console_print(console, "fh_profile: already measuring"); return; }
    g_pf_ms = lim > 0 ? lim : 0;
    if (g_pf_ms && !g_pf_pend) g_pf_pend = VirtualAlloc(NULL, sizeof(*g_pf_pend) * PF_PEND, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!g_pf_pend) g_pf_ms = 0;
    if (!g_pf) g_pf = VirtualAlloc(NULL, sizeof(*g_pf) * PF_HASH, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    MODULEINFO mi = { 0 };
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)(void *)profile_command, &g_pf_self);
    GetModuleInformation(GetCurrentProcess(), g_pf_self, &mi, sizeof(mi));
    g_pf_selfsize = mi.SizeOfImage;
    HANDLE t = g_pf ? CreateThread(NULL, 0, profile_thread, NULL, 0, NULL) : NULL;
    if (!t) { InterlockedExchange(&g_pf_on, 0); console_print(console, "fh_profile: could not start"); return; }
    SetThreadPriority(t, THREAD_PRIORITY_TIME_CRITICAL);
    CloseHandle(t);
    char m[100];
    snprintf(m, sizeof(m), "fh_profile: measuring for %d s (then see fh_profile.txt)", g_pf_secs);
    console_print(console, m);
}
