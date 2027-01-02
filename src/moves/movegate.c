/* ---- moves of another hero in a LAN match: from the same step on every PC (2027-01-01) -----------------------------
 * Included from moves.c before the parts that use it. A replaced move, a private copy, an added button or a whole moveset needs the other
 * hero's moves, and every PC loads them in its own time. Before the first round that doesn't matter; but a hero can also come in later (a wave of
 * survival, a bot, a player who changes his hero), and then one PC already did the other move while the slower one still did the old one:
 * "Players out of sync". So each pair (the hero who gets something, the hero it comes from) has a time of the simulation:
 *   1. a pass asks for the pair (mvg_want) and says if all of it is loaded here
 *   2. a PC that has all says so, with a number for what it made: "FHU1|MOVEOK|<match>,<PC>|<pair>,<number>|..."
 *   3. when all have the same, the host sets the time: 1 before the match runs, else a little ahead ("FHU1|MOVEON|<match>,<PC>|<pair>,<time>|...")
 *   4. whoever asks in the simulation (mvg_open) gets yes from that time on; what is written into the moves (links, animations) is written then
 * A PC that can't load it: nobody gets it. Without another PC everything is open at once (number 0). */
#define MVG_MAX 1024
#define MVG_LEAD 1500                              /* ms from the message to its time */
#define MVG_LINKS 0x8000000000000000ull            /* pairs of their own: copied links ... */
#define MVG_ANIMS 0x4000000000000000ull            /* ... and animations (they don't always load the other hero) */
#define MVG_OLD   0x2000000000000000ull            /* a player's whole old moveset (features/oldmoves.c says itself when it is ready: own) */
struct mvg { uint64_t dst, src; volatile uint32_t on; int own; int seen, miss, done; volatile LONG ready; uint32_t ok, sig; };      /* ok: host, the PCs that have it (bits); sig: what was made here */
static struct mvg g_mvg[MVG_MAX];
static volatile LONG g_mvg_n, g_mvg_no;            /* no: the host's number of this match (matchno.c) */
static volatile ULONGLONG g_mvg_at;                /* this match began to load */
static LONG g_mvg_prev;                            /* the number before */
static struct { uint32_t id; volatile ULONGLONG at; } g_mvg_heard[LINK_PEERS];      /* host: a PC of this session (it says MOVEOK all the time). By a number of its own: one PC can come from two addresses (LAN and VPN) */
#define MVG_GONE 90000                             /* ms: nothing heard from it: it left without a word (a loading screen can be long) */
static uint32_t mvg_id(void) { static uint32_t id; if (!id) id = ((uint32_t)(GetTickCount64() * 2654435761u) ^ GetCurrentProcessId() << 16 ^ (uint32_t)(uintptr_t)&id) | 1; return id; }
static int mvg_lan(void) {
    if (g_link_role == 2) return 1;
    ULONGLONG now = GetTickCount64();
    for (int p = 0; g_link_role == 1 && p < LINK_PEERS; p++) if (g_mvg_heard[p].at && now - g_mvg_heard[p].at < MVG_GONE) return 1;
    return 0;
}
static int g_mvg_slow;                             /* developer (fh_move slow <ms>): this PC needs so much longer to have a pair */
static ULONGLONG g_mvg_first[MVG_MAX];
static uint32_t g_mvg_psig[MVG_MAX][LINK_PEERS];   /* host: what the others made */
static LONG mvg_match(void);                       /* moves.c: the number of the match, as the host said it last */
static int mvg_find(uint64_t dst, uint64_t src) { for (LONG i = 0; i < g_mvg_n; i++) if (g_mvg[i].dst == dst && g_mvg[i].src == src) return (int)i; return -1; }
static SRWLOCK g_mvg_lock = SRWLOCK_INIT;          /* adding one (main thread, link thread) */
static int mvg_get(uint64_t dst, uint64_t src) {
    int i = mvg_find(dst, src);
    if (i >= 0) return i;
    AcquireSRWLockExclusive(&g_mvg_lock);
    i = mvg_find(dst, src);
    if (i < 0 && g_mvg_n < MVG_MAX) {
        i = g_mvg_n;
        memset(&g_mvg[i], 0, sizeof(g_mvg[i])); g_mvg[i].dst = dst; g_mvg[i].src = src; g_mvg_first[i] = 0;
        MemoryBarrier(); InterlockedIncrement(&g_mvg_n);
    }
    ReleaseSRWLockExclusive(&g_mvg_lock);
    return i;
}
/* ---- in a pass (main thread): begin, want for everything wanted that is here, end */
static uint32_t g_mvg_sum[MVG_MAX];
static void mvg_begin(void) { for (LONG i = 0; i < g_mvg_n; i++) g_mvg[i].seen = g_mvg[i].miss = 0, g_mvg_sum[i] = 0; }
/* the pair's number for the tables: 0 = open at once, -1 = never (no room) */
static int mvg_want(uint64_t dst, uint64_t src, int have, uint32_t sig) {      /* sig: must be the same on every PC; added up (once for a line) */
    if (dst == src || !mvg_lan()) return 0;
    int i = mvg_get(dst, src);
    if (i < 0) return -1;
    g_mvg[i].seen = 1;
    if (!have) g_mvg[i].miss = 1;
    g_mvg_sum[i] += sig;
    return i + 1;
}
static void mvg_end(void) {
    ULONGLONG now = GetTickCount64();
    for (LONG i = 0; i < g_mvg_n; i++) {
        if (g_mvg[i].own) continue;
        int all = g_mvg[i].seen && !g_mvg[i].miss;
        if (!all) g_mvg_first[i] = 0; else if (!g_mvg_first[i]) g_mvg_first[i] = now;
        g_mvg[i].sig = g_mvg_sum[i];
        g_mvg[i].ready = all && now - g_mvg_first[i] >= (ULONGLONG)g_mvg_slow;
    }
}
/* may it be used in this step? (the simulation; outside of it: now) */
static inline int mvg_open(int g) {
    if (!g) return 1;
    uint32_t on = g > 0 ? g_mvg[g - 1].on : 0, t;
    if (!on) return 0;
    t = sim_time();
    return on == 1 || (t ? t : sim_seen()) >= on;
}
static int mvg_open_now(int g) { return !g || (g > 0 && g_mvg[g - 1].on && (g_mvg[g - 1].on == 1 || sim_seen() >= g_mvg[g - 1].on)); }      /* for what a pass writes */
/* a match loads (main thread): the numbers stay, the tables have them */
/* a match runs, or is loading: then other heroes' moves are loaded behind the loading screen and not in the first seconds of the fight */
static int mvg_match_on(void) { return mods_in_match() || (g_mvg_at && !sim_seen() && GetTickCount64() - g_mvg_at < 180000); }
static void mvg_forget(void) { for (LONG i = 0; i < g_mvg_n; i++) { g_mvg[i].on = 0; g_mvg[i].ok = 0; g_mvg[i].done = 0; } }
static void mvg_reset(void) {
    mvg_forget();
    for (LONG i = 0; i < g_mvg_n; i++) { g_mvg[i].ready = 0; g_mvg_first[i] = 0; }
    g_mvg_at = GetTickCount64(); g_mvg_prev = g_mvg_no; g_mvg_no = mvg_match();
    g_mv_dirty = 1;
}
/* main thread, every frame */
static void mvg_tick(void) {
    static ULONGLONG next, sent;
    ULONGLONG now = GetTickCount64();
    static LONG role;
    if (role == 2 && g_link_role != 2) { char b[60]; int n = snprintf(b, sizeof(b), "FHU1|MOVEOK|-1,%x", mvg_id()); for (int i = 0; i < 3; i++) link_send_all(b, n); }      /* this PC leaves */
    role = g_link_role;
    if (now < next || !mvg_lan() || (!g_mvg_n && g_link_role != 2)) return;
    next = now + 100;
    uint32_t sim = sim_seen();
    int run = sim > 0;                             /* its first step was done (not: is it running at this moment) */
    if (g_link_role == 2 && mvg_match() != g_mvg_no && (!g_mvg_no || now - g_mvg_at < 30000)) { g_mvg_no = mvg_match(); mvg_forget(); }      /* the host's match began after ours: the times so far are those of his match before */
    char m[1400]; int k = 0, c = 0, soon = 0;
    if (g_link_role != 2) {
        uint32_t want = 0;                         /* the PCs asked */
        for (int p = 0; p < LINK_PEERS; p++) if (g_mvg_heard[p].at && now - g_mvg_heard[p].at < MVG_GONE) want |= 1u << p;
        for (LONG i = 0; i < g_mvg_n; i++) {
            struct mvg *e = &g_mvg[i];
            int same = 1;
            for (int p = 0; p < LINK_PEERS; p++) if (want >> p & 1 && e->ok >> p & 1 && g_mvg_psig[i][p] != e->sig) same = 0;
            if (!e->on && e->ready && (e->ok & want) == want && !same) {
                static int told; if (told++ < 10) conlog("! moves: LAN: not the same moves of %llx for %llx on every PC: left out", (unsigned long long)e->src, (unsigned long long)e->dst);
            } else if (!e->on && e->ready && (e->ok & want) == want) {
                e->on = run ? sim + MVG_LEAD : 1;
                if (run) conlog("~ moves: LAN: every PC has the moves of %llx for %llx, used from %u", (unsigned long long)e->src, (unsigned long long)e->dst, e->on);
            }
            soon |= e->on && !e->done;
        }
    }
    for (LONG i = 0; i < g_mvg_n; i++) if (g_mvg[i].on && !g_mvg[i].done && mvg_open_now((int)i + 1)) { g_mvg[i].done = 1; g_mv_dirty = 1; }
    if (now - sent < (soon ? 100u : 400u)) return;
    sent = now;
    for (LONG i = 0; i <= g_mvg_n; i++) {          /* (the last turn only sends what is left) */
        struct mvg *e = i < g_mvg_n ? &g_mvg[i] : NULL;
        if (!k) k = snprintf(m, sizeof(m), g_link_role == 2 ? "FHU1|MOVEOK|%ld,%x" : "FHU1|MOVEON|%ld,%x", (long)g_mvg_no, mvg_id());
        if (e && g_link_role == 2 && e->ready) { k += snprintf(m + k, sizeof(m) - k, "|%llx,%llx,%u", (unsigned long long)e->dst, (unsigned long long)e->src, e->sig); c++; }
        if (e && g_link_role != 2 && e->on) { k += snprintf(m + k, sizeof(m) - k, "|%llx,%llx,%u", (unsigned long long)e->dst, (unsigned long long)e->src, e->on); c++; }
        if (c >= 24 || (!e && (c || g_link_role == 2))) { link_send_all(m, k); k = c = 0; }
    }
}
/* link thread: the rest of "FHU1|MOVEOK|" (host) or "FHU1|MOVEON|" (a PC that joined) */
static void mvg_recv(const char *t) {
    int host = g_link_role != 2, peer = -1;
    long no = 0; unsigned id = 0;
    if (sscanf(t, "%ld,%x", &no, &id) < 2 || !id) return;
    if (host && no == -1) { for (int p = 0; p < LINK_PEERS; p++) if (g_mvg_heard[p].id == id) g_mvg_heard[p].at = 0; return; }
    if (host && (no == g_mvg_no || no == g_mvg_prev)) {
        int old = 0;
        for (int p = 0; p < LINK_PEERS; p++) { if (g_mvg_heard[p].id == id) peer = p; if (g_mvg_heard[p].at < g_mvg_heard[old].at) old = p; }
        if (peer < 0) { peer = old; g_mvg_heard[peer].id = id; for (LONG i = 0; i < g_mvg_n; i++) InterlockedAnd((volatile LONG *)&g_mvg[i].ok, ~(1L << peer)); }
        g_mvg_heard[peer].at = GetTickCount64();
    }
    if (no != g_mvg_no || (host && peer < 0)) return;      /* another match */
    for (const char *p = strchr(t, '|'); p; p = strchr(p + 1, '|')) {
        unsigned long long d, s; unsigned on = 0;
        if (sscanf(p + 1, "%llx,%llx,%u", &d, &s, &on) < 3) continue;
        int i = host ? mvg_find(d, s) : mvg_get(d, s);
        if (i < 0) continue;
        if (host) { g_mvg_psig[i][peer] = on; MemoryBarrier(); InterlockedOr((volatile LONG *)&g_mvg[i].ok, 1L << peer); }
        else if (on && !g_mvg[i].on) {
            if (on > 1 && sim_seen() >= on) conlog("! moves: LAN: the host's message came late (%u, now %u)", on, sim_seen());
            g_mvg[i].on = on;
        }
    }
}
