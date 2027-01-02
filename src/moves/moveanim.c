/* ---- animation copies (2026-12-10) ------------------------------------------------------------------
 * Included at the end of moves.c. "anim <dst move id> <src move id>" (movesets files, fh_move anim) makes the dst
 * move play the src move's animation: a move node's +0x318 is the handle of its own animation group (WelderGroup;
 * the WelderCharacterHandler update FUN_141816D54 reads it when the move starts). Confirmed in play: Warden's top heavy
 * with Shugoki's top heavy group plays Shugoki's top heavy. The src move must be loaded with its group: if its hero
 * is not in the match, the pass asks for his root set + animation content (moveapi.c mva_load_heroes, 2026-12-11);
 * until they are loaded dst plays its own animation.
 * Handles are reference counted (+0x8; +0xC flags, bit 26 = invalid, which the game traps on). Install: add a
 * reference to src's handle, then write it (the node's own reference to its original handle is kept by us).
 * Restore: write the original back, then release our reference (the game's rule: when the count drops from 1 and
 * (flags & 0xC0FFFFFF) == 0, FUN_14076C870(&DAT_143E85C60, h) frees it). Restored before a dst node is destroyed
 * (its destructor releases +0x318) and before a src node is destroyed (its group may go with it), from the node
 * destructor hook, so the game never sees an invalid group. LAN: the host sends its pairs ("FHU1|MOVEANIM|..."). */

#define MV_ANIMS   48
#define MV_AINST   256
#define MV_RVA_HFREE 0x0076C870
#define MV_RVA_HMGR  0x03E85C60
struct mv_anim { uint64_t dst, src; };
struct mv_ainst { uint8_t *node; uint64_t dst; uint8_t *orig, *srch; int seen; };
static struct mv_anim g_mva_own[MV_ANIMS], g_mva_host[MV_ANIMS], g_mva_load[MV_ANIMS], g_mva_cur[MV_ANIMS];
static int g_mva_own_n, g_mva_host_n, g_mva_load_n, g_mva_cur_n;
static struct mv_anim g_mva_mod[MV_ANIMS];     /* set by mods (API version 2), on top of g_mva_own */
static int g_mva_mod_n;
static volatile ULONGLONG g_mva_host_at;
static struct mv_ainst g_mva_inst[MV_AINST];
static int g_mva_inst_n;
static SRWLOCK g_mva_lock = SRWLOCK_INIT;      /* g_mva_inst (pass vs node destructors) */
typedef void (*pfn_hfree)(void *mgr, void *h);

static int mva_put(struct mv_anim *L, int *n, uint64_t dst, uint64_t src) {
    for (int i = 0; i < *n; i++) if (L[i].dst == dst) { L[i].src = src; return 1; }
    if (*n >= MV_ANIMS) return 0;
    L[*n].dst = dst; L[*n].src = src; (*n)++;
    return 1;
}
static int mva_del(struct mv_anim *L, int *n, uint64_t dst) {
    for (int i = 0; i < *n; i++) if (L[i].dst == dst) { L[i] = L[--(*n)]; return 1; }
    return 0;
}
/* "anim <dst hex> <src hex>": 1 ok, 0 not an anim line, -1 bad */
static int mv_anim_parse(const char *s, uint64_t *dst, uint64_t *src) {
    char kw[16], a[24], b[24]; char *e;
    while (*s == ' ' || *s == '\t') s++;
    if (_strnicmp(s, "anim", 4) || (s[4] != ' ' && s[4] != '\t')) return 0;
    if (sscanf(s, "%15s %23s %23s", kw, a, b) != 3) return -1;
    *dst = _strtoui64(a, &e, 16); if (*e || !*dst) return -1;
    *src = _strtoui64(b, &e, 16); if (*e || !*src || *src == *dst) return -1;
    return 1;
}
static void mv_anim_load_begin(void) { g_mva_load_n = 0; }
static int mv_anim_active(void) { return (g_link_role == 2 ? g_mva_host_n : g_mva_own_n + g_mva_mod_n) + g_mva_inst_n; }
/* files + session copies with the mods' on top (same dst: the mod's); g_mv_lock held */
static int mva_own_list(struct mv_anim *out) {
    int n = g_mva_own_n;
    memcpy(out, g_mva_own, sizeof(out[0]) * n);
    for (int i = 0; i < g_mva_mod_n; i++) mva_put(out, &n, g_mva_mod[i].dst, g_mva_mod[i].src);
    return n;
}
static void mv_anim_load_commit(void) {
    AcquireSRWLockExclusive(&g_mv_lock);
    memcpy(g_mva_own, g_mva_load, sizeof(g_mva_load[0]) * g_mva_load_n);
    g_mva_own_n = g_mva_load_n;
    ReleaseSRWLockExclusive(&g_mv_lock);
    if (g_mva_load_n) conlog("~ moves: %d animation cop(ies) from the movesets files", g_mva_load_n);
}
/* returns 1 if the line was an anim line (ok or not), 0 otherwise */
static int mv_anim_load_line(const char *s, const char *file, int ln, int *bad) {
    uint64_t d, sr;
    int r = mv_anim_parse(s, &d, &sr);
    if (!r) return 0;
    if (r < 0) { if ((*bad)++ < 10) conlog("! moves: %s line %d not understood: %.80s", file, ln, s); return 1; }
    if (!mva_put(g_mva_load, &g_mva_load_n, d, sr)) conlog("! moves: more than %d animation copies, %s line %d left out", MV_ANIMS, file, ln);
    return 1;
}

static int mva_handle_ok(uint8_t *h) {
    return mv_ptr_ok(h) && rd_ok(h, 0x10) && !((*(uint32_t *)(h + 0xC) >> 26) & 1) && mv_ptr_ok(*(uint8_t **)h);
}
static void mva_release(uint8_t *h) {
    LONG left = InterlockedDecrement((volatile LONG *)(h + 8));
    if (left == 0 && (*(uint32_t *)(h + 0xC) & 0xC0FFFFFF) == 0)
        ((pfn_hfree)(g_game_base + MV_RVA_HFREE))(g_game_base + MV_RVA_HMGR, h);
}
static void mva_restore_at(int i) {                /* g_mva_lock held exclusively */
    struct mv_ainst *a = &g_mva_inst[i];
    *(uint8_t *volatile *)(a->node + 0x318) = a->orig;   /* the node's own reference comes back */
    mva_release(a->srch);
    g_mva_inst[i] = g_mva_inst[--g_mva_inst_n];
}
/* node destructor hook: before a node goes away */
static void mv_anim_node_dying(uint8_t *node) {
    if (!g_mva_inst_n) return;
    AcquireSRWLockExclusive(&g_mva_lock);
    uint8_t *h = (mv_ptr_ok(node) && rd_ok(node + 0x318, 8)) ? *(uint8_t **)(node + 0x318) : NULL;
    for (int i = 0; i < g_mva_inst_n; i++)            /* a dst we changed: its own group is the one we keep */
        if (g_mva_inst[i].node == node) { h = g_mva_inst[i].orig; break; }
    for (int i = 0; i < g_mva_inst_n; i++)
        if (g_mva_inst[i].node == node || (h && g_mva_inst[i].srch == h)) { mva_restore_at(i); i--; }
    ReleaseSRWLockExclusive(&g_mva_lock);
}
/* one pass (from moves_tick): install the wanted copies on every loaded dst node, restore the rest */
static uint64_t mvc_set_of(uint64_t move);            /* movecopy.c */
static int mvc_gate_src(uint64_t src, uint64_t *set);
static int mvc_move_here(uint64_t move);
static int mv_anim_pass(void) {
    static struct mv_anim want[MV_ANIMS];
    int nw = 0, changed = 0;
    AcquireSRWLockShared(&g_mv_lock);
    if (g_mv_enabled || g_link_role == 2) {
        if (g_link_role == 2) { if (g_mva_host_at) { nw = g_mva_host_n; memcpy(want, g_mva_host, sizeof(want[0]) * nw); } }
        else nw = mva_own_list(want);
    }
    ReleaseSRWLockShared(&g_mv_lock);
    /* a LAN match keeps the copies it started with (every PC must fight with the same moves) */
    int same = nw == g_mva_cur_n && !memcmp(want, g_mva_cur, sizeof(want[0]) * nw);
    if (!same && mv_lan_active() && mods_in_match()) { nw = g_mva_cur_n; memcpy(want, g_mva_cur, sizeof(want[0]) * nw); }
    memcpy(g_mva_cur, want, sizeof(want[0]) * nw); g_mva_cur_n = nw;
    if (!nw && !g_mva_inst_n) return 0;
    uint8_t *srch[MV_ANIMS] = { 0 };
    static uint64_t gs[MV_ANIMS]; static uint8_t gk[MV_ANIMS], here[MV_ANIMS];
    memset(here, 0, sizeof(here));
    for (int j = 0; j < nw; j++) gk[j] = (uint8_t)mvc_gate_src(want[j].src, &gs[j]);      /* LAN: movegate.c */
    AcquireSRWLockShared(&g_mv_set_lock);
    for (unsigned k = 0; k < g_mvs_n; k++) {                 /* the src groups */
        uint8_t *n = g_mv_nodes[g_mvs[k]];
        if (!n || n == MV_TOMB || *(uint8_t **)n != g_game_base + MV_RVA_NODE_VT) continue;
        uint64_t id = *(uint64_t *)(n + 0x18);
        for (int j = 0; j < nw; j++)
            if (want[j].src == id && !srch[j]) { uint8_t *h = *(uint8_t **)(n + 0x318); if (mva_handle_ok(h)) srch[j] = h; }
    }
    AcquireSRWLockExclusive(&g_mva_lock);
    for (int i = 0; i < g_mva_inst_n; i++) g_mva_inst[i].seen = 0;
    for (unsigned k = 0; k < g_mvs_n; k++) {                 /* the dst nodes */
        uint8_t *n = g_mv_nodes[g_mvs[k]];
        if (!n || n == MV_TOMB || *(uint8_t **)n != g_game_base + MV_RVA_NODE_VT) continue;
        uint64_t id = *(uint64_t *)(n + 0x18);
        for (int j = 0; j < nw; j++) {
            if (want[j].dst != id) continue;
            here[j] = 1;
            int g = gk[j] ? mvg_want(mvc_set_of(id) ^ MVG_ANIMS, gs[j] ^ MVG_ANIMS, srch[j] != NULL, 0) : 0;
            if (!srch[j] || !mvg_open_now(g)) continue;
            int i = 0;
            while (i < g_mva_inst_n && g_mva_inst[i].node != n) i++;
            if (i < g_mva_inst_n) {                          /* installed already: the src handle may differ */
                g_mva_inst[i].seen = 1;
                if (g_mva_inst[i].srch != srch[j]) {
                    InterlockedIncrement((volatile LONG *)(srch[j] + 8));
                    *(uint8_t *volatile *)(n + 0x318) = srch[j];
                    mva_release(g_mva_inst[i].srch);
                    g_mva_inst[i].srch = srch[j]; changed++;
                }
            } else if (g_mva_inst_n < MV_AINST) {
                uint8_t *orig = *(uint8_t **)(n + 0x318);
                if (!mv_ptr_ok(orig) || orig == srch[j]) continue;
                InterlockedIncrement((volatile LONG *)(srch[j] + 8));
                struct mv_ainst *a = &g_mva_inst[g_mva_inst_n++];
                a->node = n; a->dst = id; a->orig = orig; a->srch = srch[j]; a->seen = 1;
                *(uint8_t *volatile *)(n + 0x318) = srch[j];
                changed++;
            }
        }
    }
    for (int i = 0; i < g_mva_inst_n; i++)                   /* no longer wanted, or the src is gone */
        if (!g_mva_inst[i].seen) { mva_restore_at(i); i--; changed++; }
    int inst = g_mva_inst_n;
    ReleaseSRWLockExclusive(&g_mva_lock);
    ReleaseSRWLockShared(&g_mv_set_lock);
    if (changed) conlog("~ moves: %d animation cop(ies) wanted, %d installed on loaded moves (%d change(s))", nw, inst, changed);
    uint64_t miss[MV_ANIMS]; int nm = 0;               /* src hero not in the match: load his moves + animations */
    for (int j = 0; j < nw; j++) if (!srch[j] && here[j] && mvc_move_here(want[j].dst)) miss[nm++] = want[j].src;
    mva_load_heroes(miss, nm);                         /* (moveapi.c; outside the locks: loading may add nodes) */
    return changed;
}

/* ---- LAN: FHU1|MOVEANIM|<hash>|<dst>,<src>|... (one message, at most MV_ANIMS pairs: under 1300 bytes) */
static void link_send_moveanims(void) {
    struct mv_anim L[MV_ANIMS]; int n = 0;
    if (g_mv_enabled) {
        AcquireSRWLockShared(&g_mv_lock);
        n = mva_own_list(L);
        ReleaseSRWLockShared(&g_mv_lock);
    }
    uint32_t hsh = 2166136261u;
    for (int i = 0; i < n; i++) { const uint8_t *p = (const uint8_t *)&L[i]; for (size_t b = 0; b < sizeof(L[i]); b++) hsh = (hsh ^ p[b]) * 16777619u; }
    char m[1400];
    int k = snprintf(m, sizeof(m), "FHU1|MOVEANIM|%08x", hsh ^ (uint32_t)n);
    for (int i = 0; i < n && k < (int)sizeof(m) - 48; i++)
        k += snprintf(m + k, sizeof(m) - k, "|%llx,%llx", (unsigned long long)L[i].dst, (unsigned long long)L[i].src);
    if (k > (int)sizeof(m) - 1) k = (int)sizeof(m) - 1;
    link_send_all(m, k);
}
static void moves_anim_link_recv(const char *t, uint32_t ip) {
    if (g_link_role != 2) return;
    unsigned hsh; int used = 0;
    if (sscanf(t, "%8x%n", &hsh, &used) < 1) return;
    struct mv_anim got[MV_ANIMS]; int n = 0;
    const char *p = t + used;
    while (*p == '|' && n < MV_ANIMS) {
        p++;
        unsigned long long d, s; int u = 0;
        if (sscanf(p, "%llx,%llx%n", &d, &s, &u) < 2) break;
        if (d && s && d != s) mva_put(got, &n, d, s);
        p += u;
        while (*p && *p != '|') p++;
    }
    static uint32_t applied = 1;
    AcquireSRWLockExclusive(&g_mv_lock);
    memcpy(g_mva_host, got, sizeof(got[0]) * n); g_mva_host_n = n; g_mva_host_at = GetTickCount64();
    ReleaseSRWLockExclusive(&g_mv_lock);
    if (applied != hsh) {
        applied = hsh; g_mv_dirty = 1;
        conlog("~ link: animation copies from the host %u.%u.%u.%u: %d", ip >> 24, (ip >> 16) & 0xFF, (ip >> 8) & 0xFF, ip & 0xFF, n);
    }
}
