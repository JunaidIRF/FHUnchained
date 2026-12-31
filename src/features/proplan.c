/* proplan.c (included by props.c, 2026-12-24): objects in a LAN match. A fighter who stands on a crate on one PC and not on the other would end the match ("desync"), so the solid
 * part of an object has to change in the same step of the fight on every PC, and only when all of them have the object loaded:
 *   1. every change of an object (added, moved, taken away) gets a number: "FHU1|PROP|<place in the list>|<number>|<when>|<what it is>", sent by the host until it is done
 *   2. a PC that joined does the same to its own copy (seen at once) and, when that is loaded, says "FHU1|PROPOK|<place>:<number>,..."
 *   3. when all have said so the host sets <when>, 1.5 s ahead, and in that step of the fight the solid part changes everywhere (pl_due)
 * A PC that can't load it never says so: then the object is only seen, everywhere.
 * Once <when> is set the change is made, whatever comes next: another PC may not hear in time that it isn't wanted any more (pl_set; found by tests/unit/test_proplan.c). */
#define PL_LEAD 1500
static struct pl { volatile uint32_t ver, when; volatile uint32_t ok[LINK_PEERS]; } g_pl[PROPS_MAX];
static struct { volatile LONG full; uint32_t ver, when; char what[160]; } g_pl_rx[PROPS_MAX];      /* a joined PC: received, not done yet */
static uint32_t g_pl_ver;
static int g_pl_alone;                             /* developer (fh_prop lan 1): the same way without another PC */
static int pl_active(void) { return g_pl_alone || mv_lan_active(); }
static void pl_changed(int i) {                    /* host, main thread: what the solid part has to do is set after this */
    g_pl[i].when = 0;
    for (int k = 0; k < LINK_PEERS; k++) g_pl[i].ok[k] = 0;
    MemoryBarrier();
    g_pl[i].ver = ++g_pl_ver;
}
static int pl_due(int i, uint32_t now) { return g_pl[i].when && now >= g_pl[i].when; }          /* simulation */
static int pl_set(int i) { return g_pl[i].when != 0; }        /* host: its step is set; with the solid part still to do, no other change yet */
static void pl_tick(void) {                        /* main thread, every frame */
    ULONGLONG t = GetTickCount64();
    if (g_link_role == 2) {
        for (int i = 0; i < PROPS_MAX; i++) if (g_pl_rx[i].full) {
            if (g_pl_rx[i].ver > g_pl[i].ver && g_pl[i].when && (prop_pending(i) || back_near(i))) continue;      /* this PC is a little behind the host: the one before has its step still to come, or it may have to be undone (propback.c) */
            if (g_pl_rx[i].ver > g_pl[i].ver) { g_pl[i].when = 0; prop_apply(i, g_pl_rx[i].what); g_pl[i].ver = g_pl_rx[i].ver; }
            if (g_pl_rx[i].ver == g_pl[i].ver && g_pl_rx[i].when) g_pl[i].when = g_pl_rx[i].when;
            InterlockedExchange(&g_pl_rx[i].full, 0);
        }
        static ULONGLONG next;
        if (t < next) return;
        next = t + 200;
        char m[1200];
        int k = 0;
        for (int i = 0; i < PROPS_MAX; i++) if (g_pl[i].ver && !g_pl[i].when && prop_prepared(i)) {
            k += snprintf(m + k, sizeof(m) - k, k ? ",%d:%u" : "FHU1|PROPOK|%d:%u", i, g_pl[i].ver);
            if (k > (int)sizeof(m) - 30) { link_send_all(m, k); k = 0; }
        }
        if (k) link_send_all(m, k);
        return;
    }
    for (int i = 0; i < PROPS_MAX; i++) if (g_pl[i].ver && !g_pl[i].when && prop_prepared(i)) {
        int all = 1;
        for (int p = 0; p < LINK_PEERS; p++) if (g_peers[p].ip && t - g_peers[p].seen < 15000 && g_pl[i].ok[p] != g_pl[i].ver) all = 0;
        if (all) g_pl[i].when = sim_seen() + PL_LEAD;
    }
}
static void pl_send(void) {                        /* link thread, host, every 150 ms: up to 24 of those that aren't done */
    static int at;
    uint32_t now = sim_seen();
    for (int k = 0, sent = 0; k < PROPS_MAX && sent < 24; k++) {
        int i = at;
        at = (at + 1) % PROPS_MAX;
        uint32_t ver = g_pl[i].ver, when = g_pl[i].when;
        if (!ver || (when && now >= when)) continue;
        char m[240], what[160];
        prop_text(i, what, sizeof(what));
        if (ver != g_pl[i].ver) continue;          /* it changed meanwhile */
        link_send_all(m, snprintf(m, sizeof(m), "FHU1|PROP|%d|%u|%u|%s", i, ver, when, what));
        sent++;
    }
}
static void pl_recv(const char *t) {               /* link thread, a PC that joined */
    int i, used = 0; unsigned ver, when;
    if (sscanf(t, "%d|%u|%u|%n", &i, &ver, &when, &used) != 3 || !used || i < 0 || i >= PROPS_MAX || !ver || g_pl_rx[i].full || ver < g_pl[i].ver) return;
    if (when && sim_seen() >= when && !g_pl[i].when) conlog("! props: LAN: the host's message came late (%u, now %u)", when, sim_seen());
    g_pl_rx[i].ver = ver; g_pl_rx[i].when = when;
    snprintf(g_pl_rx[i].what, sizeof(g_pl_rx[i].what), "%s", t + used);
    InterlockedExchange(&g_pl_rx[i].full, 1);
}
static void pl_recv_ok(const char *t, uint32_t ip) {         /* link thread, host */
    int p = 0, i, used; unsigned ver;
    while (p < LINK_PEERS && (uint32_t)g_peers[p].ip != ip) p++;
    for (; p < LINK_PEERS && sscanf(t, "%d:%u%n", &i, &ver, &used) == 2; t += used + 1) {
        if (i >= 0 && i < PROPS_MAX && g_pl[i].ver == ver) g_pl[i].ok[p] = ver;
        if (t[used] != ',') break;
    }
}
static void pl_flush(void) { for (int i = 0; i < PROPS_MAX; i++) InterlockedExchange(&g_pl_rx[i].full, 0); }      /* what came and wasn't looked at yet */
static void pl_reset(void) {
    memset((void *)g_pl, 0, sizeof(g_pl));
    for (int i = 0; i < PROPS_MAX; i++) g_pl_rx[i].full = 0;
    g_pl_ver = 0;
}
