/* ---- fh_hwwatch: hardware watchpoint for reverse engineering (developer command, not in fh_help) ----------
 * Included by version_proxy.c. Finds which instructions write (or read/write) a memory address, e.g. the clock
 * of the move a fighter is playing (step 3: move speed, 2026-12-08). Uses debug register DR0 on every thread of
 * the game and a vectored exception handler that only counts hits per instruction (no logging, no locks inside
 * the handler); the results are printed by "fh_hwwatch status" / "fh_hwwatch off".
 *   fh_hwwatch <address hex> [1|2|4|8] [w|rw]   watch (default 4 bytes, writes)
 *   fh_hwwatch status                          hits so far: instruction (rva), count, last value
 *   fh_hwwatch off                             stop (clears DR0 on every thread) and print the hits
 * Threads started after the watch was set are not covered ("fh_hwwatch status" adds them). */
#include "fhswitch.h"

#define HW_MAXRIP 48
static volatile LONG64 g_hw_rip[HW_MAXRIP];     /* instruction after the access (as reported by the CPU) */
static volatile LONG g_hw_cnt[HW_MAXRIP];
static volatile LONG64 g_hw_val[HW_MAXRIP];     /* value at the address after the last hit */
static volatile LONG g_hw_overflow, g_hw_on;
static uintptr_t g_hw_addr;
static int g_hw_len, g_hw_rw;
static PVOID g_hw_veh;

static volatile LONG g_mw_on, g_mw_caught;      /* fh_matchwatch (below): the first write of 3 is looked at closely */
static CONTEXT g_mw_ctx;
static uint64_t g_mw_stack[48];
static LONG CALLBACK hw_veh(EXCEPTION_POINTERS *ep) {
    if (ep->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP || !g_hw_on) return EXCEPTION_CONTINUE_SEARCH;
    CONTEXT *c = ep->ContextRecord;
    if (!(c->Dr6 & 1)) return EXCEPTION_CONTINUE_SEARCH;           /* not our DR0 */
    c->Dr6 = 0;
    LONG64 rip = (LONG64)c->Rip;
    LONG64 v = 0;
    memcpy(&v, (const void *)g_hw_addr, g_hw_len);
    if (g_mw_on && (v & 0xffffffff) == 3 && !g_mw_caught) {     /* the round was decided: who copies it, and from where */
        g_mw_ctx = *c;
        for (int i = 0; i < 48; i++) g_mw_stack[i] = rd_ok((void *)(c->Rsp + 8 * i), 8) ? *(uint64_t *)(c->Rsp + 8 * i) : 0;
        InterlockedExchange(&g_mw_caught, 1);
    }
    for (int i = 0; i < HW_MAXRIP; i++) {
        LONG64 cur = g_hw_rip[i];
        if (cur == rip || (!cur && InterlockedCompareExchange64(&g_hw_rip[i], rip, 0) == 0) || g_hw_rip[i] == rip) {
            InterlockedIncrement(&g_hw_cnt[i]);
            g_hw_val[i] = v;
            return EXCEPTION_CONTINUE_EXECUTION;
        }
    }
    InterlockedIncrement(&g_hw_overflow);
    return EXCEPTION_CONTINUE_EXECUTION;
}

/* sets (or clears, addr 0) DR0 on every thread of this process except the calling one (hw_apply_all runs it from a
 * helper thread, so every game thread is covered); returns threads changed */
static int hw_apply(uintptr_t addr, int len, int rw) {
    DWORD pid = GetCurrentProcessId(), me = GetCurrentThreadId();
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    THREADENTRY32 te; te.dwSize = sizeof(te);
    int n = 0;
    DWORD64 lenbits = len == 1 ? 0 : len == 2 ? 1 : len == 8 ? 2 : 3;
    DWORD64 rwbits = rw ? 3 : 1;                                   /* 01 = write, 11 = read/write */
    for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
        if (te.th32OwnerProcessID != pid || te.th32ThreadID == me) continue;
        HANDLE t = OpenThread(THREAD_GET_CONTEXT | THREAD_SET_CONTEXT | THREAD_SUSPEND_RESUME, FALSE, te.th32ThreadID);
        if (!t) continue;
        if (SuspendThread(t) != (DWORD)-1) {
            CONTEXT c; memset(&c, 0, sizeof(c));
            c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
            if (GetThreadContext(t, &c)) {
                c.Dr7 &= ~((DWORD64)3 | ((DWORD64)0xF << 16));         /* DR0 enable + its RW/LEN bits */
                if (addr) { c.Dr0 = addr; c.Dr7 |= 1 | (rwbits << 16) | (lenbits << 18); }
                else c.Dr0 = 0;
                c.Dr6 = 0;
                if (SetThreadContext(t, &c)) n++;
            }
            ResumeThread(t);
        }
        CloseHandle(t);
    }
    CloseHandle(snap);
    return n;
}

/* runs hw_apply from a helper thread, so the calling (game) thread is covered too */
struct hw_job { uintptr_t addr; int len, rw, n; };
static DWORD WINAPI hw_thread(LPVOID p) { struct hw_job *j = p; j->n = hw_apply(j->addr, j->len, j->rw); return 0; }
static int hw_apply_all(uintptr_t addr, int len, int rw) {
    struct hw_job j = { addr, len, rw, 0 };
    HANDLE t = CreateThread(NULL, 0, hw_thread, &j, 0, NULL);
    if (!t) return hw_apply(addr, len, rw);
    WaitForSingleObject(t, 10000);
    CloseHandle(t);
    return j.n;
}

static void hw_print(void *console) {
    char msg[200];
    int any = 0;
    for (int i = 0; i < HW_MAXRIP; i++) {
        LONG64 r = g_hw_rip[i];
        if (!r) continue;
        any = 1;
        uintptr_t rv = (uintptr_t)r - (uintptr_t)g_game_base;
        snprintf(msg, sizeof(msg), "  after 0x%llx (exe 0x%llx): %ld hit(s), value now 0x%llx",
                 (unsigned long long)r, (unsigned long long)(rv < 0x10000000 ? 0x140000000ull + rv : 0), (long)g_hw_cnt[i],
                 (unsigned long long)g_hw_val[i]);
        console_print(console, msg);
        conlog("~ hwwatch:%s", msg + 1);
    }
    if (!any) console_print(console, "  no hits yet");
    if (g_hw_overflow) { snprintf(msg, sizeof(msg), "  (+%ld hit(s) from more than %d places)", (long)g_hw_overflow, HW_MAXRIP); console_print(console, msg); }
}

/* fh_matchwatch 1 | 0 (developer, 2026-12-22): the hardware watch on the match state's MatchPhase (phase_record() +0x1c, which the
 * simulation sets to 3 = Resolution when a round is decided), moved along every frame if the record moves; the writers go to the
 * log when the round ends (hook_SessEvent). To find the code that decides an Elimination round. */
static void hw_log_hits(const char *why) {
    conlog("~ matchwatch: %s", why);
    for (int i = 0; i < HW_MAXRIP; i++) {
        LONG64 r = g_hw_rip[i];
        if (!r) continue;
        uintptr_t rv = (uintptr_t)r - (uintptr_t)g_game_base;
        conlog("~ matchwatch:  after exe 0x%llx: %ld write(s), value then 0x%llx", (unsigned long long)(rv < 0x10000000 ? 0x140000000ull + rv : r),
               (long)g_hw_cnt[i], (unsigned long long)g_hw_val[i]);
    }
}
static uintptr_t g_mw_src;                      /* the working copy's MatchPhase, once found */
static void matchwatch_tick(void) {
    if (!g_mw_on) return;
    uint8_t *rec = phase_record();
    if (g_mw_caught == 1) {                         /* log what the copy looked like; then watch its source */
        InterlockedExchange(&g_mw_caught, 2);
        CONTEXT *c = &g_mw_ctx;
        uintptr_t dst = g_hw_addr - 0x1c;
        conlog("~ matchwatch: the 3 came at exe 0x%llx; rcx %llx rdx %llx r8 %llx r9 %llx r10 %llx r11 %llx rsi %llx rdi %llx (record %p)",
               (unsigned long long)(c->Rip - (uintptr_t)g_game_base + 0x140000000ull), (unsigned long long)c->Rcx, (unsigned long long)c->Rdx,
               (unsigned long long)c->R8, (unsigned long long)c->R9, (unsigned long long)c->R10, (unsigned long long)c->R11,
               (unsigned long long)c->Rsi, (unsigned long long)c->Rdi, (void *)dst);
        char b[600]; int k = 0;
        for (int i = 0; i < 48 && k < (int)sizeof(b) - 24; i++) {
            uint64_t r = g_mw_stack[i] - (uint64_t)(uintptr_t)g_game_base;
            if (r > 0x1000 && r < 0x3400000) k += snprintf(b + k, sizeof(b) - k, " %llx", (unsigned long long)(r + 0x140000000ull));
        }
        conlog("~ matchwatch: exe addresses on the stack:%s", b);
        /* the source: a register that points into a block whose MatchPhase (at the same offset) is 3, or dst + a difference */
        uint64_t regs[] = { c->Rcx, c->Rdx, c->R8, c->R9, c->R10, c->R11, c->Rsi, c->Rdi, c->Rax };
        for (int i = 0; i < 9 && !g_mw_src; i++) {
            uint64_t cand[2] = { regs[i], (uint64_t)dst + regs[i] };
            for (int j = 0; j < 2 && !g_mw_src; j++)
                for (int64_t back = 0; back <= 0x40 && !g_mw_src; back += 4) {       /* the register may point a little past the field */
                    uintptr_t s = (uintptr_t)(cand[j] - back);
                    if (s == g_hw_addr || s < 0x10000 || !rd_ok((void *)s, 0x30)) continue;
                    if (((s - 0x1c) & 3) == 0 && *(uint32_t *)s == 3 && s - 0x1c != dst && rd_ok((void *)(s - 0x1c), 0x30)
                        && !memcmp((void *)(s - 0x1c), (void *)dst, 0x30)) g_mw_src = s;
                }
        }
        conlog(g_mw_src ? "~ matchwatch: its source copy %p: watching that from now on (next round)" : "~ matchwatch: no source copy found", (void *)g_mw_src);
        if (g_mw_src) {
            for (int i = 0; i < HW_MAXRIP; i++) { g_hw_rip[i] = 0; g_hw_cnt[i] = 0; g_hw_val[i] = 0; }
            g_hw_addr = g_mw_src;
            hw_apply_all(g_mw_src, 4, 0);
        }
        return;
    }
    if (g_mw_src) {                                 /* the source stays where it is: keep its watch, new threads too */
        static ULONGLONG t;
        if (GetTickCount64() - t > 2000) { t = GetTickCount64(); hw_apply_all(g_mw_src, 4, 0); }
        return;
    }
    uintptr_t want = rec ? (uintptr_t)(rec + 0x1c) : 0;
    static ULONGLONG last;
    ULONGLONG now = GetTickCount64();
    if (want && want == g_hw_addr && now - last > 2000) {      /* threads the match started since: cover them too */
        last = now;
        hw_apply_all(want, 4, 0);
    }
    if (want && want != g_hw_addr) {
        static LONG moves;
        last = now;
        g_hw_addr = want; g_hw_len = 4; g_hw_rw = 0; g_hw_on = 1;
        hw_apply_all(want, 4, 0);
        if (InterlockedIncrement(&moves) <= 6) conlog("~ matchwatch: watching %p (phase now %u)", (void *)want, *(uint32_t *)want);
    }
}
static void matchwatch_command(void *console, const char *a) {
    if (a && fh_is_on(a)) {
        if (!g_hw_veh) g_hw_veh = AddVectoredExceptionHandler(1, hw_veh);
        for (int i = 0; i < HW_MAXRIP; i++) { g_hw_rip[i] = 0; g_hw_cnt[i] = 0; g_hw_val[i] = 0; }
        g_hw_overflow = 0; g_hw_addr = 0; g_mw_src = 0; g_mw_caught = 0;
        g_mw_on = 1;
        console_print(console, "fh_matchwatch 1: the writers of the match phase go to the log when the round ends");
    } else {
        g_mw_on = 0; g_hw_on = 0;
        hw_apply_all(0, 4, 0);
        hw_log_hits("stopped");
        console_print(console, "fh_matchwatch 0 (the writers are in fh_console.log)");
    }
}

static void hwwatch_command(void *console, const char *a) {
    char w[32] = "", lenw[8] = "", rww[8] = "", msg[200];
    int nf = sscanf(a, "%31s %7s %7s", w, lenw, rww);
    if (nf < 1 || !_stricmp(w, "status")) {
        if (!g_hw_on) { console_print(console, "fh_hwwatch: off. Usage: <address hex> [1|2|4|8] [w|rw] | status | 0"); return; }
        int n = hw_apply_all(g_hw_addr, g_hw_len, g_hw_rw);            /* also covers threads started since */
        snprintf(msg, sizeof(msg), "fh_hwwatch: watching 0x%llx (%d bytes) on %d thread(s):", (unsigned long long)g_hw_addr, g_hw_len, n);
        console_print(console, msg);
        hw_print(console);
        return;
    }
    if (fh_is_off(w)) {
        g_hw_on = 0;
        int n = hw_apply_all(0, 4, 0);
        snprintf(msg, sizeof(msg), "fh_hwwatch: off (cleared on %d thread(s)). Hits:", n);
        console_print(console, msg);
        hw_print(console);
        return;
    }
    char *e;
    unsigned long long addr = _strtoui64(w, &e, 16);
    int len = nf >= 2 ? atoi(lenw) : 4;
    int rw = nf >= 3 && !_stricmp(rww, "rw");
    if (*e || addr < 0x10000 || addr > 0x7FFFFFFFFFFFull || (len != 1 && len != 2 && len != 4 && len != 8) || (addr & (len - 1))) {
        console_print(console, "Usage: fh_hwwatch <address hex> [1|2|4|8] [w|rw] | status | 0");
        return;
    }
    if (!rd_ok((const void *)(uintptr_t)addr, len)) { console_print(console, "fh_hwwatch: that address is not readable"); return; }
    if (!g_hw_veh) g_hw_veh = AddVectoredExceptionHandler(1, hw_veh);
    g_hw_on = 0;
    for (int i = 0; i < HW_MAXRIP; i++) { g_hw_rip[i] = 0; g_hw_cnt[i] = 0; g_hw_val[i] = 0; }
    g_hw_overflow = 0;
    g_hw_addr = (uintptr_t)addr; g_hw_len = len; g_hw_rw = rw;
    g_hw_on = 1;
    int n = hw_apply_all(g_hw_addr, len, rw);
    snprintf(msg, sizeof(msg), "fh_hwwatch: watching 0x%llx (%d bytes, %s) on %d thread(s)",
             addr, len, rw ? "read/write" : "write", n);
    console_print(console, msg);
    conlog("~ %s", msg);
}
