/* bigfix.c (included by version_proxy.c): a game bug that crashes matches with many fighters, and our own crash log.
 *
 * REVENGE LIST (found 2026-12-16, research/findings/big_match_crash.md). A fighter's simulation state holds a list of who hit
 * him lately ("RevengeEntries", for the revenge meter): 6 entries of { attacker id (8), time (4 + 4 unused) } and the count
 * (a byte at +0x60). FUN_1414fe590 adds an attacker at count * 16 and never checks that there is room: in a 4v4 a fighter
 * has at most 4 enemies, in a big match the 7th attacker within the time window is written over the count (the low byte of
 * his id becomes the count) and over the first 8 bytes of the next field of the state (a handle to another fighter: seen
 * as 0x7FF6_0002434C = the match clock 148300 over a pointer). Everything after that is luck. Crashes on 2026-11-06,
 * 2026-12-06 (24v24, the "broken handle" guard in version_proxy.c) and 2026-12-16 (32v32).
 * Fix: a full list loses its oldest attacker before a new one is added. Below 6 attackers nothing changes. */
#include "fhswitch.h"
#define RV_MAX 6
typedef uint64_t (*pfn_RevengeAdd)(uint8_t *list, uint8_t *hit, uint8_t *target, uint64_t a4, uint32_t time, uint64_t a6);
static pfn_RevengeAdd orig_RevengeAdd;
static volatile int g_rv_off;                      /* fh_revengetest noguard: the game's own code, to show the crash */
static volatile LONG g_rv_full;                    /* times a 7th attacker came (each one was a corrupted state before) */

static uint64_t rv_attacker(const uint8_t *hit) {  /* the id the game would add, as it finds it; 0 = none */
    const uint8_t *h = *(const uint8_t *const *)(hit + 0x98);
    void *obj = h && (*(const uint32_t *)(h + 0x10) & 0x100000) ? *(void *const *)(h + 8) : NULL;
    uint8_t *a = ((uint8_t *(*)(void *))(g_game_base + 0x01525CA8))(obj);
    return a ? *(uint64_t *)(a + 0x1C8) : 0;
}
static volatile LONG g_rv_size[RV_MAX + 1];        /* counted hits by how many attackers the list held after them */
static uint64_t hook_RevengeAdd(uint8_t *list, uint8_t *hit, uint8_t *target, uint64_t a4, uint32_t time, uint64_t a6) {
    if (list[0x60] < RV_MAX || g_rv_off) {
        uint64_t r = orig_RevengeAdd(list, hit, target, a4, time, a6);
        if (r & 0xFF) InterlockedIncrement(&g_rv_size[list[0x60] <= RV_MAX ? list[0x60] : 0]);
        return r;
    }
    uint64_t id = rv_attacker(hit);
    int old = 0;
    for (int i = 0; i < RV_MAX; i++) {
        if (*(uint64_t *)(list + 16 * i) == id) return orig_RevengeAdd(list, hit, target, a4, time, a6);   /* known: only his time changes */
        if (*(uint32_t *)(list + 16 * i + 8) < *(uint32_t *)(list + 16 * old + 8)) old = i;
    }
    uint8_t keep[0x61];
    memcpy(keep, list, sizeof(keep));              /* the game may still decide not to count this hit */
    memcpy(list + 16 * old, list + 16 * (RV_MAX - 1), 16);
    memset(list + 16 * (RV_MAX - 1), 0, 16);
    list[0x60] = RV_MAX - 1;
    uint64_t r = orig_RevengeAdd(list, hit, target, a4, time, a6);
    if (!(r & 0xFF)) { memcpy(list, keep, sizeof(keep)); return r; }
    LONG n = InterlockedIncrement(&g_rv_full);
    if (n == 1 || n % 500 == 0) conlog("guard: a fighter was hit by a 7th attacker at once, the oldest one is dropped from the revenge list (%ld so far; the game would have overwritten memory)", (long)n);
    return r;
}

static void rv_log(void) {                         /* main thread: how full the lists get in this match */
    static ULONGLONG at;
    static LONG last;
    LONG n = 0, v[RV_MAX + 1];
    for (int i = 0; i <= RV_MAX; i++) n += v[i] = g_rv_size[i];
    n += g_rv_full;
    ULONGLONG now = GetTickCount64();
    if (n == last || now - at < 20000) return;
    last = n; at = now;
    conlog("~ revenge lists: %ld hits counted since the start; attackers in the list after them: 1:%ld 2:%ld 3:%ld 4:%ld 5:%ld 6:%ld, a 7th came %ld times",
           (long)n, (long)v[1], (long)v[2], (long)v[3], (long)v[4], (long)v[5], (long)v[6], (long)g_rv_full);
}

/* PRACTICE HELPER (Hero Tactics, found by the crash log 2026-12-16 15:49): LogicalIngredientMoveFeedback asks FUN_141812bec
 * about the move of a fighter. While he is guardbroken (move subtype 0x229, Bind_Guardbreak) it reads the state component
 * +0x8C (at 0x141812E89), which only bots have (FUN_1414ff154: agent type 5): a guardbroken player = a crash. Without the
 * component the answer is the game's own "still held" (3), as when the component has something in it. */
typedef uint64_t (*pfn_MoveFeedback)(uint8_t *agent, uint8_t *clip, uint32_t t, uint8_t *other, int a5, float a6, uint8_t *set, int *out);
static pfn_MoveFeedback orig_MoveFeedback;
static uint64_t hook_MoveFeedback(uint8_t *agent, uint8_t *clip, uint32_t t, uint8_t *other, int a5, float a6, uint8_t *set, int *out) {
    if (*(int *)(clip + 0x3A4) == 0x229 && *(int *)(other + 0x3A0) != 2 && *(uint32_t *)(set + 0x14) >= t) {
        uint8_t *sch = *(uint8_t **)(agent + 0x8F0);
        void *c = ((void *(*)(void *, void *, uint32_t))(g_game_base + 0x00BFD388))(sch, *(void **)(agent + 0x978), *(uint32_t *)(sch + 0x8C));
        if (!c) {
            static LONG told;
            if (!InterlockedExchange(&told, 1)) conlog("guard: the practice helper asked for a bot's data on a guardbroken player (the game would have crashed)");
            return ((void *(*)(uint8_t *, int, int))(g_game_base + 0x0144FD44))(clip, 0xB, -1) ? 5 : 3;
        }
    }
    return orig_MoveFeedback(agent, clip, t, other, a5, a6, set, out);
}

/* CRASH LOG: the game's own report is encrypted, so the first errors that would end the game are written to
 * fh_console.log (also with diagnostics off): where, registers, and the calls that led there (rvas of the game's exe). */
static volatile LONG g_crash_logged;
static volatile LONG g_closing;                  /* the game is closing: its console is gone (hook_ConsoleDown) */
static void crash_addr(char *b, size_t n, uint64_t a) {
    HMODULE m = NULL;
    char p[MAX_PATH];
    if (a >= (uint64_t)(uintptr_t)g_game_base && a < (uint64_t)(uintptr_t)g_game_base + 0x8000000) { snprintf(b, n, "%llx", (unsigned long long)(a - (uint64_t)(uintptr_t)g_game_base)); return; }
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)(uintptr_t)a, &m) && m && GetModuleFileNameA(m, p, sizeof(p))) {
        char *s = strrchr(p, '\\');
        snprintf(b, n, "%.40s+%llx", s ? s + 1 : p, (unsigned long long)(a - (uint64_t)(uintptr_t)m));
    } else snprintf(b, n, "?%llx", (unsigned long long)a);
}
static LONG CALLBACK crash_veh(EXCEPTION_POINTERS *e) {
    DWORD c = e->ExceptionRecord->ExceptionCode;
    if (c != EXCEPTION_ACCESS_VIOLATION && c != EXCEPTION_ILLEGAL_INSTRUCTION && c != EXCEPTION_BREAKPOINT && c != EXCEPTION_INT_DIVIDE_BY_ZERO && c != 0xC0000374)
        return EXCEPTION_CONTINUE_SEARCH;
    if (c == EXCEPTION_BREAKPOINT && IsDebuggerPresent()) return EXCEPTION_CONTINUE_SEARCH;
    if (g_closing) {                               /* the game's network thread still runs while everything is taken down: end quietly */
        conlog("~ the game closed (error %08lx at %llx while closing, ignored)", (unsigned long)c, (unsigned long long)(e->ContextRecord->Rip - (uint64_t)(uintptr_t)g_game_base));
        TerminateProcess(GetCurrentProcess(), 0);
    }
    if (InterlockedIncrement(&g_crash_logged) > 4) return EXCEPTION_CONTINUE_SEARCH;
    CONTEXT x = *e->ContextRecord;                 /* unwound below; the real one stays as it is */
    char at[80], tr[900];
    int n = 0;
    crash_addr(at, sizeof(at), x.Rip);
    conlog("! crash: error %08lx at %s (thread %lu), address %llx %s", (unsigned long)c, at, (unsigned long)GetCurrentThreadId(),
           (unsigned long long)(e->ExceptionRecord->NumberParameters > 1 ? e->ExceptionRecord->ExceptionInformation[1] : 0),
           c != EXCEPTION_ACCESS_VIOLATION ? "" : e->ExceptionRecord->ExceptionInformation[0] == 1 ? "written" : e->ExceptionRecord->ExceptionInformation[0] == 8 ? "run" : "read");
    conlog("! crash: rax %llx rbx %llx rcx %llx rdx %llx rsi %llx rdi %llx rbp %llx rsp %llx r8 %llx r9 %llx r10 %llx r11 %llx r12 %llx r13 %llx r14 %llx r15 %llx",
           x.Rax, x.Rbx, x.Rcx, x.Rdx, x.Rsi, x.Rdi, x.Rbp, x.Rsp, x.R8, x.R9, x.R10, x.R11, x.R12, x.R13, x.R14, x.R15);
    tr[0] = 0;
    for (int i = 0; i < 24 && n < (int)sizeof(tr) - 80; i++) {
        DWORD64 ib = 0, est = 0;
        void *hd = NULL;
        PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(x.Rip, &ib, NULL);
        if (f) RtlVirtualUnwind(UNW_FLAG_NHANDLER, ib, x.Rip, f, &x, &hd, &est, NULL);
        else {                                     /* a leaf (or a jump to nowhere): the return address is on top */
            if (!rd_ok((void *)(uintptr_t)x.Rsp, 8)) break;
            x.Rip = *(DWORD64 *)(uintptr_t)x.Rsp;
            x.Rsp += 8;
        }
        if (!x.Rip || !rd_ok((void *)(uintptr_t)x.Rsp, 8)) break;
        char a[80];
        crash_addr(a, sizeof(a), x.Rip);
        n += snprintf(tr + n, sizeof(tr) - n, " %s", a);
    }
    conlog("! crash: called from%s", tr);
    return EXCEPTION_CONTINUE_SEARCH;
}

/* fh_revengetest <ms> [noguard] | off (developer, 2026-12-16): a 7th attacker inside the game's time window (its value is
 * ActorManager data +0x90, ms) is rare; a long window fills every list within seconds, so one bot match tests the fix.
 * noguard = without the fix (the game then overwrites its memory and crashes). */
static void revengetest_command(void *console, const char *a) {
    static uint32_t own;
    char w[16] = "", g[16] = "", m[200];
    uint8_t *d = ((uint8_t *(*)(void))(g_game_base + 0x01588440))();
    sscanf(a, "%15s %15s", w, g);
    if (!rd_ok(d, 0x94)) { console_print(console, "fh_revengetest: in a match only"); return; }
    uint32_t *win = (uint32_t *)(d + 0x90);
    if (!own) own = *win;
    int ms = atoi(w);
    if (fh_is_off(w)) { *win = own; g_rv_off = 0; }
    else if (ms > 0) { *win = (uint32_t)ms; g_rv_off = !_stricmp(g, "noguard"); }
    snprintf(m, sizeof(m), "fh_revengetest: window %u ms (the game's: %u), fix %s, a 7th attacker came %ld times", *win, own, g_rv_off ? "OFF" : "on", (long)g_rv_full);
    console_print(console, m);
}

/* EVENT QUEUE (found 2026-12-22): the game's timed events go into one sorted list (FUN_140bf131c -> FUN_140c1c75c ->
 * FUN_140c1cc38: queue = first argument +0x40, count +0x20, low 14 bits), which holds at most 16383 and is not checked. The main
 * loop's FUN_141b151a8 posts event 0xa780193d for the local fighter every frame; while the simulation stands still (the pause menu
 * of Hero Tactics, training, the story) nothing takes them out: at 190 fps the list is full after about 85 s and the game crashes
 * (c0000005 at 14030dbe1, tested 2026-12-22 in a Hero Tactics match without any mod: 80 s). Fix: a nearly full list takes no
 * more events (the caller gets -1, "not queued", which the game handles), and it fills up only while the game stands still. */
typedef int (*pfn_EventPost)(uint8_t *self, void *target, uint32_t type, void *data);
static pfn_EventPost orig_EventPost;
static volatile LONG g_evq_dropped;
static int hook_EventPost(uint8_t *self, void *target, uint32_t type, void *data) {
    uint8_t *q = rd_ok(self, 0x48) ? *(uint8_t **)(self + 0x40) : NULL;
    uint32_t n = q && rd_ok(q + 0x20, 4) ? (*(uint32_t *)(q + 0x20) & 0x3fff) : 0;
    if (n >= 0x3fe0) {
        if (InterlockedIncrement(&g_evq_dropped) == 1)
            conlog("guard: the game's event list is full (%u, the game stands still?): new events are dropped until it empties", n);
        return -1;
    }
    if (g_evq_dropped && n < 0x3000) conlog("guard: the event list empties again (%ld events dropped)", (long)InterlockedExchange(&g_evq_dropped, 0));
    return orig_EventPost(self, target, type, data);
}

/* TWO AMD GRAPHICS CHIPS (2026-12-31, a player's log: c0000005 at a8b0a0, two seconds after the start): the game's SystemDetector goes through the graphics cards (FUN_140e01358). For each
 * one of AMD it takes AMD's library down (FUN_140a8b080) and up again (FUN_140a8af60), so for the second one, e.g. the chip in the processor beside a Radeon card, it is taken down for the first
 * time: the interface at +0x78 was never set, and the game calls through it without a look. The same function, which only gives back what is there. */
static void *orig_AmdDown;
static void hook_AmdDown(uint8_t *c) {
    if (!c) return;
    int none = 0;
    for (int at = 0x70; at <= 0x78; at += 8) {
        void ***o = *(void ****)(c + at);
        if (o) ((void (*)(void *))(*o)[1])(o); else none++;      /* Release */
        *(void **)(c + at) = NULL;
    }
    if (none) conlog("guard: a second AMD graphics chip: the game would have crashed here");
    ((uint32_t (*)(uint8_t *))(g_game_base + 0x00A8ACD0))(c);
}

static void bigfix_install(uint8_t *base) {
    /* test rcx,rcx / je +0x33 (the way to the original is never used: the je would go wrong there) */
    static const uint8_t am_x[] = { 0x48, 0x85, 0xC9, 0x74, 0x33 };
    orig_AmdDown = install_detour_to(&orig_AmdDown, base + 0x00A8B080, am_x, sizeof(am_x), (void *)hook_AmdDown, "AmdDown");
    AddVectoredExceptionHandler(0, crash_veh);     /* last: our own handlers (debug commands) come first */
    /* mov rax,rsp / mov [rax+8],rbx / mov [rax+0x10],rbp */
    static const uint8_t rv_x[] = { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x68, 0x10 };
    orig_RevengeAdd = (pfn_RevengeAdd)install_detour_to((void **)&orig_RevengeAdd, base + 0x014FE590, rv_x, sizeof(rv_x), (void *)hook_RevengeAdd, "RevengeAdd");
    /* mov [rsp+8],rbx / mov [rsp+0x10],rbp */
    static const uint8_t mf_x[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10 };
    orig_MoveFeedback = (pfn_MoveFeedback)install_detour_to((void **)&orig_MoveFeedback, base + 0x01812BEC, mf_x, sizeof(mf_x), (void *)hook_MoveFeedback, "MoveFeedback");
    conlog(orig_RevengeAdd ? "guard: revenge list limit installed (big matches)" : "! guard: revenge list limit NOT installed (unexpected game code)");
    static const uint8_t ev_x[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10 };    /* mov [rsp+8],rbx / mov [rsp+0x10],rsi */
    orig_EventPost = (pfn_EventPost)install_detour_to((void **)&orig_EventPost, base + 0x00BF131C, ev_x, sizeof(ev_x), (void *)hook_EventPost, "EventPost");
    conlog(orig_EventPost ? "guard: event list limit installed (long pauses)" : "! guard: event list limit NOT installed (unexpected game code)");
}

/* A PC that stood still for some seconds during a LAN match (loading, another program) can't catch up with the fight: the game ends the match with "Simulation frame span too long" and would go back to the menu.
 * But first it writes a report for Ubisoft (FUN_140f071c8(reporter, 1, "FrameSpanTooLong", ..), by a crash made on purpose), and its reporter program closes the game after that. The same for "DeadLock", when a
 * frame takes very long. Nobody gets these reports offline, so these two are left out and the game goes on (12-27). */
typedef int (*pfn_Report)(void *rep, int kind, const char *what, const char *text, uint64_t a, uint64_t b, uint64_t c, uint64_t d);
static pfn_Report orig_Report;
static int hook_Report(void *rep, int kind, const char *what, const char *text, uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
    if (kind == 1 && what && (!strcmp(what, "FrameSpanTooLong") || !strcmp(what, "DeadLock"))) { conlog("! guard: this PC stood still for a while (%s): no report, the game goes on", what); return 0; }
    return orig_Report(rep, kind, what, text, a, b, c, d);
}
static void report_guard_install(uint8_t *base) {
    static const uint8_t e[] = { 0x4C, 0x89, 0x4C, 0x24, 0x20, 0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57 };
    orig_Report = (pfn_Report)install_detour_to((void **)&orig_Report, base + 0x00F071C8, e, sizeof(e), (void *)hook_Report, "Report");
}
