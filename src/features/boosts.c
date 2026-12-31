/* boosts.c (included by fhu_core.inc.c, 2026-12-22): the map's boosts (attack, shield, speed, health: the glowing zones of Elimination and Skirmish)
 * for mods (API version 9 boosts, boost_move) and fh_boosts.
 *
 * A boost is a map ingredient (class Boost, vtable 0x143413ed8) in the list of the match's ingredient manager (DAT_14436a5a0 +0x20 +0xB08: +0x188
 * the simulation layout, whose +0x20 / +0x28 is the list; +0x190 this tick's storage). +0x20 its entity, +0x158 its part of the state (+0x34
 * BoostStatus: 0 not there, 1 can be taken, 2 being taken, 3 taken, 4 waits before the first time), +0x190 BoostEffectCategory, +0x1A0 the zone,
 * +0x1A8 the time to take it (ms), +0x1B0 the modifier it gives, +0x1BC the time until it is back (ms). Every tick FUN_141951a6c looks for heroes
 * in the zone at the entity's place, so a boost goes where its entity goes: FUN_141068f5c(entity, matrix, 1), the entity's own "set global
 * matrix". Done at the same time of the simulation on every PC (fightinfo.c's list, what 5). The same map played again is not loaded again, so a moved
 * boost goes back to its own place when the next match begins (g_bst_over: props.c, hook_AllOut): a PC that had left earlier would have it
 * somewhere else than the others. */
static int bst_all(uint8_t **out, int max) {     /* the map's boosts, always in the same order */
    uint8_t *m = *(uint8_t **)(g_game_base + 0x0436A5A0);
    uint8_t *g = rd_ok(m, 0xB40) ? *(uint8_t **)(m + 0x20 + 0xB08) : NULL;
    uint8_t *lay = rd_ok(g, 0x198) ? *(uint8_t **)(g + 0x188) : NULL;
    uint32_t n = rd_ok(lay, 0x40) ? *(uint32_t *)(lay + 0x28) & 0x3fff : 0;
    uint8_t **l = n ? *(uint8_t ***)(lay + 0x20) : NULL;
    int k = 0;
    if (!n || !rd_ok(l, 8 * n)) return 0;
    for (uint32_t i = 0; i < n && k < max; i++)
        if (l[i] && rd_ok(l[i], 0x208) && *(uint8_t **)l[i] == g_game_base + 0x03413ED8) out[k++] = l[i];
    return k;
}
static int bst_status(uint8_t *b) {
    uint8_t *g = *(uint8_t **)(*(uint8_t **)(g_game_base + 0x0436A5A0) + 0x20 + 0xB08);
    int part = *(int *)(b + 0x158);
    uint8_t *p = part != -1 ? ((uint8_t *(*)(void *, void *, uint32_t))(g_game_base + 0x00BFD33C))(*(void **)(g + 0x188), *(void **)(g + 0x190), (uint32_t)part) : NULL;
    return p ? *(int *)(p + 0x34) : 0;
}
static float *bst_matrix(uint8_t *b) {           /* 4 rows of 4; the last one the place */
    uint8_t *e = *(uint8_t **)(b + 0x20);
    if (!rd_ok(e, 0xb0)) return NULL;
    uint8_t *h = *(uint8_t **)(e + 0xa0);         /* its place in a hierarchy, if it hangs on something */
    if (h && !rd_ok(h, 0x70)) return NULL;
    return h ? ((float *(*)(void *))(g_game_base + 0x010630A4))(h) : (float *)(e + 0x20);
}
static int api_boosts(fhu_boost *out, int max) {
    uint8_t *b[64];
    int n = mods_in_match() ? bst_all(b, 64) : 0;
    for (int i = 0; i < n && i < max && out; i++) {
        float *m = bst_matrix(b[i]);
        memset(&out[i], 0, sizeof(out[i]));
        out[i].kind = *(int *)(b[i] + 0x190);
        out[i].status = bst_status(b[i]);
        out[i].take_ms = *(int *)(b[i] + 0x1a8);
        out[i].back_ms = *(int *)(b[i] + 0x1bc);
        if (m) { out[i].x = m[12]; out[i].y = m[13]; out[i].z = m[14]; }
    }
    return n;
}
static struct { uint8_t *e; float m[16], to[3], from[3]; uint32_t t, before; } g_bst_own[64];      /* the moved ones: the entity, its own place, where it is now and since when, where it was before */
static int g_bst_own_n;
static void bst_set(uint8_t *e, const float *m) {
    _Alignas(16) float to[16];
    memcpy(to, m, sizeof(to));
    ((void (*)(void *, float *, char))(*(void ***)e)[14])(e, to, 1);
}
static int bst_back(void) {                      /* the beginning of the next match; 0 = its boosts are not there yet */
    uint8_t *b[64];
    int n = bst_all(b, 64), k = 0;
    if (!n) return 0;
    for (int o = 0; o < g_bst_own_n; o++)
        for (int i = 0; i < n; i++) {
            const float *m = *(uint8_t **)(b[i] + 0x20) == g_bst_own[o].e ? bst_matrix(b[i]) : NULL, *to = g_bst_own[o].to;
            if (!m || fabsf(m[12] - to[0]) > 0.01f || fabsf(m[13] - to[1]) > 0.01f || fabsf(m[14] - to[2]) > 0.01f) continue;      /* (another map: another boost) */
            bst_set(g_bst_own[o].e, g_bst_own[o].m); k++;
            break;
        }
    conlog("~ boosts: %d of the %d moved in the match before back at their own place", k, g_bst_own_n);
    g_bst_own_n = 0;
    return 1;
}
static void bst_move_now(int i, float x, float y, float z, uint32_t now) {      /* simulation step */
    uint8_t *b[64];
    int n = bst_all(b, 64);
    float *m = i >= 0 && i < n ? bst_matrix(b[i]) : NULL;
    if (!m) return;
    float to[16];
    memcpy(to, m, sizeof(to));
    uint8_t *e = *(uint8_t **)(b[i] + 0x20);
    int o = 0;
    while (o < g_bst_own_n && g_bst_own[o].e != e) o++;
    if (o >= 64 || (o < g_bst_own_n && g_bst_own[o].t >= now)) return;      /* done */
    if (o == g_bst_own_n) { g_bst_own[o].e = e; g_bst_own[o].t = 0; memcpy(g_bst_own[o].m, to, sizeof(to)); g_bst_own_n++; }
    to[12] = x; to[13] = y; to[14] = z;
    memcpy(g_bst_own[o].from, m + 12, 12); memcpy(g_bst_own[o].to, to + 12, 12); g_bst_own[o].before = g_bst_own[o].t; g_bst_own[o].t = now;
    bst_set(e, to);
    conlog("~ boosts: at %u boost %d goes to %.1f %.1f %.1f", now, i, x, y, z);
}
static void bst_tick(uint32_t now) {             /* simulation, whenever its time is set (hook_SimTime): each boost where it is at that time, also when the fight goes back a few steps (propback.c) */
    if (g_bst_over) { if (g_bst_own_n && !bst_back()) return; InterlockedExchange(&g_bst_over, 0); }
    for (int o = 0; o < g_bst_own_n; o++) {
        if (g_bst_own[o].t <= now) continue;
        _Alignas(16) float to[16];
        memcpy(to, g_bst_own[o].m, sizeof(to)); memcpy(to + 12, g_bst_own[o].from, 12); memcpy(g_bst_own[o].to, g_bst_own[o].from, 12);
        g_bst_own[o].t = g_bst_own[o].before;
        bst_set(g_bst_own[o].e, to);
    }
    LONG n = g_fih_n;
    for (LONG k = n > FIH_MAX ? n - FIH_MAX : 0; k < n; k++) {
        struct fi_hp *h = &g_fih[k % FIH_MAX];
        if (h->what != 5 || h->t > now || now - h->t > 3000) continue;
        bst_move_now(atoi(h->m.target + 6), h->cm[0] / 100.0f, h->cm[1] / 100.0f, h->cm[2] / 100.0f, h->t);
    }
}
static int api_boost_move(int i, float x, float y, float z) {      /* host */
    uint8_t *b[64];
    if (g_link_role == 2 || !mods_in_match() || i < 0 || i >= bst_all(b, 64) || !(fabsf(x) < 10000 && fabsf(y) < 10000 && fabsf(z) < 10000)) return 0;
    struct fhmod m;
    memset(&m, 0, sizeof(m));
    m.who = FHM_NAMED;
    snprintf(m.target, sizeof(m.target), "boost %d", i);
    float p[3] = { x, y, z };
    return fi_hp_schedule(&m, 5, 0, p);
}
static void boosts_command(void *console, const char *a) {         /* fh_boosts | fh_boosts <number> me | <number> <x> <y> <z> */
    static const char *const kind[] = { "none", "health", "attack", "bounty", "shield", "speed" }, *const st[] = { "off", "ready", "being taken", "taken", "soon" };
    fhu_boost b[64];
    char m[160], w[8] = "";
    int n = api_boosts(b, 64), i = -1;
    float x, y, z;
    if (sscanf(a ? a : "", "%d %f %f %f", &i, &x, &y, &z) == 4) snprintf(m, sizeof(m), api_boost_move(i, x, y, z) ? "fh_boosts: %d goes there" : "fh_boosts: not possible (%d)", i);
    else if (sscanf(a ? a : "", "%d %7s", &i, w) == 2 && !_stricmp(w, "me")) {
        fhu_player_info o = { sizeof(o) };
        int ok = api_player_info(api_local_name(), &o) && api_boost_move(i, o.x, o.y, o.z);
        snprintf(m, sizeof(m), ok ? "fh_boosts: %d comes to you" : "fh_boosts: not possible (%d)", i);
    } else {
        for (int k = 0; k < n && k < 64; k++) {
            snprintf(m, sizeof(m), "  %d %s, %s, at %.1f %.1f %.1f (%.1f s to take, back after %.0f s)", k, b[k].kind >= 0 && b[k].kind < 6 ? kind[b[k].kind] : "?",
                     b[k].status >= 0 && b[k].status < 5 ? st[b[k].status] : "?", b[k].x, b[k].y, b[k].z, b[k].take_ms / 1000.0f, b[k].back_ms / 1000.0f);
            console_print(console, m);
        }
        snprintf(m, sizeof(m), n ? "fh_boosts <number> me | <number> <x> <y> <z>" : "fh_boosts: no boosts on this map");
    }
    console_print(console, m);
}
