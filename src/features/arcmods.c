/* arcmods.c (included by version_proxy.c, 2026-12-25): more than 4 modifiers for you or an enemy in a custom arcade quest. The game's record of a chapter's fighter (0x55 bytes, FUN_141a608cc) has room
 * for exactly 4. The quest's file has the others in "custom": "more": "<chapter>:<who>:<level>:<id> .." (who 0-3 = the enemies as they come, 4 = the players; level 0-3 = I, I, II, III). They are put on where the
 * game puts on its own (FUN_14151c23c, at every spawn), for the same fighters: the adventure manager DAT_1446d7ad8 has the chapters at +8 (0xd0 each) and the current one at +0x10, a bot's number is
 * his agent's (+0xD8) +0xa4 (100 and up: minus 100); bots of the players' team get what the players get (FUN_141a5b328).
 * All arcade modifiers are loaded with every match (hook_ModMatchData). LAN: the host sends the list every second, FHU1|ARC|<how many>:<number of the first>|<chapter>:<who>:<level>:<id>|.. */
#define ARCM_MAX 640
struct arcm { uint8_t ch, who, level; struct fhmod m; };
struct arcm_list { volatile LONG n; struct arcm e[ARCM_MAX]; };
static struct arcm_list g_arcm_file, g_arcm_host;             /* of the quest on the Weekly card; the host's */
static volatile LONG g_arcm_on;                               /* the quest being played is that one (hook_ArcStart) */
static const char *arcm_entry(const char *p, struct arcm_list *l, LONG i) {      /* the text after the entry, or NULL */
    unsigned c, w, v; unsigned long long id; int k = 0;
    if (i >= ARCM_MAX || sscanf(p, "%u:%u:%u:%llu%n", &c, &w, &v, &id, &k) < 4 || !k || !id || c > 63 || w > 4) return NULL;
    struct arcm *a = &l->e[i];
    memset(a, 0, sizeof(*a));
    a->ch = (uint8_t)c; a->who = (uint8_t)w; a->level = (uint8_t)(v > 3 ? 2 : v ? v - 1 : 0); a->m.id = id;
    return p + k;
}
static void arcm_file(const char *t) {                        /* main thread: "more" of the quest, NULL = none */
    LONG n = 0;
    InterlockedExchange(&g_arcm_file.n, 0);
    while (t && *t) { while (*t == ' ') t++; if (!*t || !(t = arcm_entry(t, &g_arcm_file, n))) break; n++; }
    InterlockedExchange(&g_arcm_file.n, n);
    if (n) conlog("~ arcade: %ld modifiers of the quest are more than the game's 4 for one fighter", (long)n);
}
static void arcm_send(void) {                                 /* link thread, host */
    LONG n = g_arcm_on ? g_arcm_file.n : 0, i = 0;
    do {
        char m[1400];
        int k = snprintf(m, sizeof(m), "FHU1|ARC|%ld:%ld", (long)n, (long)i);
        for (; i < n && k < (int)sizeof(m) - 60; i++) { const struct arcm *a = &g_arcm_file.e[i]; k += snprintf(m + k, sizeof(m) - k, "|%u:%u:%u:%llu", a->ch, a->who, a->level + 1u, (unsigned long long)a->m.id); }
        link_send_all(m, k);
    } while (i < n);
}
static void arcm_recv(const char *t) {                        /* link thread, a PC that joined: after "FHU1|ARC|". The parts come in order; one that got lost: the next second brings all again */
    static struct arcm_list tmp;
    static LONG n;
    int total = 0, first = 0;
    if (sscanf(t, "%d:%d", &total, &first) < 2 || total < 0 || total > ARCM_MAX) return;
    if (!first) n = 0;
    if (first != n) return;
    for (const char *p = strchr(t, '|'); p && *p == '|' && n < total; n++) if (!(p = arcm_entry(p + 1, &tmp, n))) return;
    if (n < total) return;
    int same = g_arcm_host.n == n;
    for (LONG i = 0; i < n && same; i++) same = tmp.e[i].m.id == g_arcm_host.e[i].m.id && tmp.e[i].ch == g_arcm_host.e[i].ch && tmp.e[i].who == g_arcm_host.e[i].who && tmp.e[i].level == g_arcm_host.e[i].level;
    if (same) return;
    InterlockedExchange(&g_arcm_host.n, 0);
    memcpy(g_arcm_host.e, tmp.e, sizeof(tmp.e[0]) * (size_t)n);
    InterlockedExchange(&g_arcm_host.n, n);
    conlog("~ arcade: %ld more modifiers of the host's quest", (long)n);
}
static void arcm_spawn(void *ctrl, uint8_t *f, int kind, int team, uint32_t t) {      /* simulation, every PC: kind 1 player, 2 bot */
    struct arcm_list *l = g_link_role == 2 ? &g_arcm_host : &g_arcm_file;
    uint8_t *mgr = *(uint8_t **)(g_game_base + 0x046D7AD8);
    if (!l->n || (g_link_role != 2 && !g_arcm_on) || !rd_ok(mgr, 0x18) || !((void *(*)(void *))(g_game_base + 0x01A5FD90))(mgr)) return;
    uint32_t ch = *(uint32_t *)(mgr + 0x10), who = 4;
    if (kind == 2 && team != 1) { uint8_t *ag = *(uint8_t **)(f + 0xD8); if (!rd_ok(ag, 0xa8)) return; who = *(uint32_t *)(ag + 0xa4); if (who > 99) who -= 100; if (who > 3) return; }
    int n = 0, ok = 0;
    for (LONG i = 0; i < l->n; i++) {
        struct arcm *a = &l->e[i];
        uint8_t *d = a->ch == ch && a->who == who ? mod_desc(&a->m) : NULL;
        if (a->ch == ch && a->who == who) n++;
        if (d) ok += mod_add(ctrl, f, d, a->level, t) != 0;
    }
    if (n) conlog("~ arcade: chapter %u, %s %u: %d of %d more modifiers are on", ch + 1, who == 4 ? "player" : "enemy", who == 4 ? 1 : who + 1, ok, n);
}
