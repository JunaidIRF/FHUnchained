/* featlan.c (included by featanim.c, 2026-12-24): another hero's own move for a given feat (the carrier, see there) in a LAN match. A move has its length, so every PC
 * has to change to it in the same simulation step, and only when all of them have it loaded:
 *   1. the host picks a carrier: "FHU1|CARRY|<nr>|<root set>|<carrier>|<feat>|<from>|<on>", again and again. From simulation time <from> on nobody's feat is done with
 *      the carrier's own animation any more.
 *   2. FAL_REST later (whoever was still in it is done) every PC loads the other hero's move and puts it in the carrier's place: still nothing uses it.
 *   3. a PC that has it says so: "FHU1|CARRYOK|<bits of the numbers>". When all have, the host sets <on>.
 *   4. from simulation time <on> the feat is done with it (fal_step, in the simulation of every PC).
 * A PC that can't load it never says so, and everybody stays with the hero's own animations. Nothing is given back before the match ends. */
#define FAL_MAX 16
#define FAL_LEAD 1500                              /* ms from the message to its time */
#define FAL_REST 5000
struct fal { uint64_t rootset; const uint8_t *own; int carrier, feat; volatile uint32_t from, on; int put; volatile LONG ready; };
static struct fal g_fal[FAL_MAX];
static volatile LONG g_fal_n;
static volatile LONG g_fal_ok[LINK_PEERS];         /* host: what each PC has */
static int g_fal_alone;                            /* developer (fh_feat anim 3): the same way without another PC */

static int fal_active(void) { return g_fal_alone || mv_lan_active(); }
/* is this animation of the hero's kept for something else? In the simulation: from its time on */
static int fal_taken(const uint8_t *own, int n, uint32_t now) {
    for (LONG i = 0; i < g_fal_n; i++) if (g_fal[i].own == own && g_fal[i].carrier == n && now >= g_fal[i].from) return 1;
    return 0;
}
/* the carrier that stands for feat n at this moment of the simulation, 0 = none */
static int fal_step(const uint8_t *own, int n, uint32_t now) {
    for (LONG i = 0; n && i < g_fal_n; i++) if (g_fal[i].own == own && g_fal[i].feat == n && g_fal[i].on && now >= g_fal[i].on) return g_fal[i].carrier;
    return 0;
}
/* host, main thread: feat n is wanted by a hero with these animations; carrier = the one to use. 1 = asked for */
static int fal_ask(const uint8_t *own, int carrier, int n) {
    for (LONG i = 0; i < g_fal_n; i++) if (g_fal[i].own == own && (g_fal[i].feat == n || g_fal[i].carrier == carrier)) return 0;
    if (g_fal_n >= FAL_MAX || !carrier) return 0;
    struct fal *e = &g_fal[g_fal_n];
    memset(e, 0, sizeof(*e));
    e->rootset = fa_rootset(own); e->own = own; e->carrier = carrier; e->feat = n; e->from = sim_seen() + FAL_LEAD;
    MemoryBarrier();
    InterlockedIncrement(&g_fal_n);
    conlog("~ feats: LAN: FEAT%05d from another hero in place of FEAT%05d, once every PC has it", n, carrier);
    return 1;
}
/* every PC, main thread, a few times a second */
static void fal_tick(void) {
    uint32_t now = sim_seen();
    LONG bits = 0;
    for (LONG i = 0; i < g_fal_n; i++) {
        struct fal *e = &g_fal[i];
        uint64_t src = fa_source(e->feat);
        if (!e->own || !src || now < e->from + FAL_REST) continue;
        if (!e->put) { e->put = 1; fa_carry(e->own, e->carrier, src); fa_load_fx(src); }
        if (!e->ready && fa_carried(e->own, e->carrier, src)) { e->ready = 1; conlog("~ feats: LAN: the move of FEAT%05d is loaded here", e->feat); }
        if (e->ready) bits |= 1L << i;
    }
    if (g_link_role == 2) {
        static ULONGLONG next;
        if (bits && GetTickCount64() >= next) { char m[40]; next = GetTickCount64() + 500; link_send_all(m, snprintf(m, sizeof(m), "FHU1|CARRYOK|%lx", (unsigned long)bits)); }
        return;
    }
    ULONGLONG t = GetTickCount64();
    for (int p = 0; p < LINK_PEERS; p++) if (g_peers[p].ip && t - g_peers[p].seen < 15000) bits &= g_fal_ok[p];
    for (LONG i = 0; i < g_fal_n; i++) if (!g_fal[i].on && (bits >> i & 1)) {
        g_fal[i].on = now + FAL_LEAD;
        conlog("~ feats: LAN: every PC has the move of FEAT%05d, used from %u", g_fal[i].feat, g_fal[i].on);
    }
}
static void fal_send(void) {                       /* link thread, host: every 150 ms while a time is ahead, else once a second */
    static int turn;
    uint32_t now = sim_seen();
    int all = ++turn % 7 == 0;
    for (LONG i = 0; i < g_fal_n; i++) {
        const struct fal *e = &g_fal[i];
        char m[120];
        if (all || now < e->from || (e->on && now < e->on))
            link_send_all(m, snprintf(m, sizeof(m), "FHU1|CARRY|%ld|%llx|%d|%d|%u|%u", (long)i, (unsigned long long)e->rootset, e->carrier, e->feat, e->from, e->on));
    }
}
static void fal_recv(const char *t) {              /* link thread, a PC that joined */
    long i; unsigned long long rs; int c, n; unsigned from, on;
    if (sscanf(t, "%ld|%llx|%d|%d|%u|%u", &i, &rs, &c, &n, &from, &on) != 6 || i < 0 || i > g_fal_n || i >= FAL_MAX || c < 1 || c > 255 || n < 1 || n > 255) return;
    struct fal *e = &g_fal[i];
    if (i == g_fal_n) {                            /* they come in order; a lost one comes again */
        if (from > sim_seen() + 60000) return;     /* from the match before */
        memset(e, 0, sizeof(*e));
        e->rootset = rs; e->own = fa_own_of(rs); e->carrier = c; e->feat = n; e->from = from;
        if (sim_seen() >= from) conlog("! feats: LAN: the host's message came late (%u, now %u)", from, sim_seen());
        MemoryBarrier();
        InterlockedIncrement(&g_fal_n);
    } else if (e->rootset != rs || e->carrier != c || e->feat != n) return;
    if (on && !e->on) {
        if (sim_seen() >= on) conlog("! feats: LAN: the host's message came late (%u, now %u)", on, sim_seen());
        e->on = on;
    }
}
static void fal_recv_ok(const char *t, uint32_t ip) {        /* link thread, host */
    for (int p = 0; p < LINK_PEERS; p++) if ((uint32_t)g_peers[p].ip == ip) g_fal_ok[p] = (LONG)strtoul(t, NULL, 16);
}
static void fal_reset(void) {                      /* a new match, main thread: the moves themselves go with the list (mvr_feat_clear) */
    g_fal_n = 0;
    memset((void *)g_fal, 0, sizeof(g_fal)); memset((void *)g_fal_ok, 0, sizeof(g_fal_ok));
}
