/* ---- whole-move copies (2026-12-16; research/findings/replace_move.md) ------------------------------------------------
 * Included from moves.c after movelink.c. "replace <dst move id> <src move id>" (movesets files, fh_move replace):
 * wherever the game would start the dst move, the fighter runs the src move itself: the other hero's own move object
 * with its movement, hit, hit reaction, armor, windows, recoveries and follow-ups. Nothing is copied or written into
 * the game's data (an "anim" copy keeps dst's object and only swaps the picture).
 * The game picks a fighter's next move by walking links; a chosen move is reached in three ways only:
 *   FUN_141202dc8  the node a link goes to (all link walks, graph entries and the path compare use it)
 *   FUN_14120a948  a named node of a graph is visited (the second half of a "Link To <move> (<graph>)" link)
 *   FUN_14120b43c  DecisionRootLinkNode slot 22: the node a named link stands for (read from the finished path)
 * Each answers with src for dst, exactly once (dst A -> B and B -> A is a swap, not a loop). After the move ends, its
 * links by graph type (idle, stance...) go to the fighter's own root set, as the game does for any move.
 * A pass (main thread) maps every loaded copy of dst to a loaded src whose animations are there; until then, and
 * when src goes away (node destructor hook), dst plays as usual. The src hero's moves and animations are always asked
 * for in a match (moveapi.c mva_load_heroes), so they stay loaded even if that hero leaves. Readers (any game
 * thread, every frame) take no lock: the table is never changed while public, except that an entry can be emptied;
 * old tables are freed 10 s later. LAN: the host's lines go to the clients (FHU1|MOVEREPL). */
#define MV_REPLS 128
#define MV_REPL_TAB 1024                        /* power of two; at most half used */
struct mvr_tab { struct { uint8_t *d; uint8_t *volatile s; int g; } e[MV_REPL_TAB]; int n; };      /* g: from when on in a LAN match (movegate.c) */
static struct mv_anim g_mvr_own[MV_REPLS], g_mvr_host[MV_REPLS], g_mvr_load[MV_REPLS], g_mvr_cur[MV_REPLS], g_mvr_mod[MV_REPLS];
static int g_mvr_own_n, g_mvr_host_n, g_mvr_load_n, g_mvr_cur_n, g_mvr_mod_n;
static struct mv_anim g_mvr_feat[MV_REPLS]; static int g_mvr_feat_n;    /* another hero's move for a given feat (features/featanim.c): on every PC, also during a LAN match */
static volatile ULONGLONG g_mvr_host_at;
static struct mvr_tab *volatile g_mvr_tab;      /* NULL = nothing replaced (the hooks then only test this) */
static SRWLOCK g_mvr_lock = SRWLOCK_INIT;       /* building a table vs node destructors */
static struct { struct mvr_tab *t; ULONGLONG at; } g_mvr_old[16];
static int g_mvr_hooks;                         /* 1 = all three hooks are in */

static uint8_t *mvr_tab_find(const struct mvr_tab *t, const uint8_t *d, int g) {       /* compares two tables: with the same g */
    for (unsigned h = mv_hash(d) & (MV_REPL_TAB - 1);; h = (h + 1) & (MV_REPL_TAB - 1)) {
        if (t->e[h].d == d) return t->e[h].g == g ? t->e[h].s : NULL;
        if (!t->e[h].d) return NULL;
    }
}
static inline uint8_t *mvr_lookup(uint8_t *d) {
    const struct mvr_tab *t = g_mvr_tab;
    if (!t || !d) return NULL;
    for (unsigned h = mv_hash(d) & (MV_REPL_TAB - 1);; h = (h + 1) & (MV_REPL_TAB - 1)) {
        if (t->e[h].d == d) return mvg_open(t->e[h].g) ? t->e[h].s : NULL;
        if (!t->e[h].d) return NULL;
    }
}
static void mvr_tab_put(struct mvr_tab *t, uint8_t *d, uint8_t *s, int g) {
    if (t->n >= MV_REPL_TAB / 2) return;
    unsigned h = mv_hash(d) & (MV_REPL_TAB - 1);
    while (t->e[h].d && t->e[h].d != d) h = (h + 1) & (MV_REPL_TAB - 1);
    if (!t->e[h].d) { t->e[h].d = d; t->n++; }
    t->e[h].s = s; t->e[h].g = g;
}

typedef uint8_t *(*pfn_LinkTarget)(uint8_t *link, uint8_t *ctx);
typedef uint64_t (*pfn_GraphVisit)(uint8_t *graph, uint8_t *target, uint8_t *ctx, uint8_t *res);
typedef uint8_t *(*pfn_LinkNodeOf)(uint8_t *linknode);
typedef uint8_t (*pfn_NodeTry)(uint8_t *node, uint8_t *ctx, uint8_t *res);
static pfn_LinkTarget orig_LinkTarget;
static pfn_GraphVisit orig_GraphVisit;
static pfn_LinkNodeOf orig_LinkNodeOf;
struct mvc_rt;                                   /* movecopy.c: a copy only for this fighter, or in this move */
static struct mvc_rt *volatile g_mvc_rt;
static uint8_t *mvc_route(const struct mvc_rt *t, uint8_t *n, uint8_t *info);
static uint64_t mvc_set_of(uint64_t move);
static int mvc_gate_src(uint64_t src, uint64_t *set);
static uint32_t mvc_sig(uint64_t id);
static int mvc_move_here(uint64_t move);
static uint8_t *hook_LinkTarget(uint8_t *link, uint8_t *ctx) {
    uint8_t *t = orig_LinkTarget(link, ctx), *s = NULL;
    const struct mvc_rt *rt = g_mvc_rt;
    if (rt && t) s = mvc_route(rt, t, ctx);
    if (!s) s = mvr_lookup(t);
    return s ? s : t;
}
static uint8_t *hook_LinkNodeOf(uint8_t *linknode) {
    uint8_t *t = orig_LinkNodeOf(linknode), *s = mvr_lookup(t);
    return s ? s : t;
}
static uint64_t hook_GraphVisit(uint8_t *graph, uint8_t *target, uint8_t *ctx, uint8_t *res) {
    const struct mvc_rt *rt = g_mvc_rt;
    uint8_t *s = rt && target ? mvc_route(rt, target, ctx) : NULL;
    if (!s) s = mvr_lookup(target);
    if (!s || *(uint8_t **)(target + 0x28) != graph) return orig_GraphVisit(graph, target, ctx, res);
    /* the function's own steps, with src visited: graph slot 33 (usable now?), a root set in ctx, node slot 34 */
    if (!((pfn_NodeTry)(*(void ***)graph)[33])(graph, ctx, res) || !*(uint64_t *)(ctx + 0x20)) return 0;
    return ((pfn_NodeTry)(*(void ***)s)[34])(s, ctx, res) ? 1 : 0;
}
static void mvr_install_hooks(uint8_t *base) {
    /* mov r8d,[rcx+0x40] / test r8d,r8d */
    static const uint8_t lt_x[] = { 0x44, 0x8B, 0x41, 0x40, 0x45, 0x85, 0xC0 };
    /* mov [rsp+8],rbx / mov [rsp+0x10],rsi */
    static const uint8_t gv_x[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10 };
    /* push rbx / sub rsp,0x20 */
    static const uint8_t ln_x[] = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20 };
    orig_LinkTarget = (pfn_LinkTarget)install_detour_to((void **)&orig_LinkTarget, base + 0x01202DC8, lt_x, sizeof(lt_x), (void *)hook_LinkTarget, "MoveLinkTarget");
    orig_GraphVisit = (pfn_GraphVisit)install_detour_to((void **)&orig_GraphVisit, base + 0x0120A948, gv_x, sizeof(gv_x), (void *)hook_GraphVisit, "MoveGraphVisit");
    orig_LinkNodeOf = (pfn_LinkNodeOf)install_detour_to((void **)&orig_LinkNodeOf, base + 0x0120B43C, ln_x, sizeof(ln_x), (void *)hook_LinkNodeOf, "MoveLinkNode");
    g_mvr_hooks = orig_LinkTarget && orig_GraphVisit && orig_LinkNodeOf;   /* one missing: never a table (half a replacement is worse) */
}

static int mvr_put(struct mv_anim *L, int *n, uint64_t dst, uint64_t src) {
    for (int i = 0; i < *n; i++) if (L[i].dst == dst) { L[i].src = src; return 1; }
    if (*n >= MV_REPLS) return 0;
    L[*n].dst = dst; L[*n].src = src; (*n)++;
    return 1;
}
/* "replace <dst hex> <src hex>": 1 ok, 0 not a replace line, -1 bad */
static int mvr_parse(const char *s, uint64_t *dst, uint64_t *src) {
    char kw[16], a[24], b[24]; char *e;
    while (*s == ' ' || *s == '\t') s++;
    if (_strnicmp(s, "replace", 7) || (s[7] != ' ' && s[7] != '\t')) return 0;
    if (sscanf(s, "%15s %23s %23s", kw, a, b) != 3) return -1;
    *dst = _strtoui64(a, &e, 16); if (*e || !*dst) return -1;
    *src = _strtoui64(b, &e, 16); if (*e || !*src || *src == *dst) return -1;
    return 1;
}
static void mvr_load_begin(void) { g_mvr_load_n = 0; }
static void mvr_load_commit(void) {
    AcquireSRWLockExclusive(&g_mv_lock);
    memcpy(g_mvr_own, g_mvr_load, sizeof(g_mvr_load[0]) * g_mvr_load_n);
    g_mvr_own_n = g_mvr_load_n;
    ReleaseSRWLockExclusive(&g_mv_lock);
    if (g_mvr_load_n) conlog("~ moves: %d replaced move(s) from the movesets files", g_mvr_load_n);
}
static int mvr_load_line(const char *s, const char *file, int ln, int *bad) {   /* 1 if it was a replace line (ok or not) */
    uint64_t d, sr;
    int r = mvr_parse(s, &d, &sr);
    if (!r) return 0;
    if (r < 0) { if ((*bad)++ < 10) conlog("! moves: %s line %d not understood: %.80s", file, ln, s); return 1; }
    if (!mvr_put(g_mvr_load, &g_mvr_load_n, d, sr)) conlog("! moves: more than %d replaced moves, %s line %d left out", MV_REPLS, file, ln);
    return 1;
}
/* files + session lines with the mods' on top (same dst: the mod's); g_mv_lock held */
static int mvr_own_list(struct mv_anim *out) {
    int n = g_mvr_own_n;
    memcpy(out, g_mvr_own, sizeof(out[0]) * n);
    for (int i = 0; i < g_mvr_mod_n; i++) mvr_put(out, &n, g_mvr_mod[i].dst, g_mvr_mod[i].src);
    return n;
}
static int mvr_active(void) { return (g_link_role == 2 ? g_mvr_host_n : g_mvr_own_n + g_mvr_mod_n) || g_mvr_feat_n || g_mvr_tab; }
static void mvr_mod_clear_locked(void) { g_mvr_mod_n = 0; }    /* g_mv_lock held (mv_mod_clear) */

/* node destructor hook: no entry may lead to (or from) a node that goes away */
static void mvr_node_dying(uint8_t *node) {
    if (!g_mvr_tab) return;
    AcquireSRWLockExclusive(&g_mvr_lock);
    struct mvr_tab *t = g_mvr_tab;
    if (t) for (int i = 0; i < MV_REPL_TAB; i++) if (t->e[i].d == node || t->e[i].s == node) { t->e[i].s = NULL; g_mv_dirty = 1; }
    ReleaseSRWLockExclusive(&g_mvr_lock);
}
static void mvr_retire(struct mvr_tab *t) {                   /* g_mvr_lock held */
    for (int i = 0; t && i < 16; i++) if (!g_mvr_old[i].t) { g_mvr_old[i].t = t; g_mvr_old[i].at = GetTickCount64() + 10000; return; }
}                                                              /* (no slot: leaked rather than freed under a reader) */

/* one pass (from moves_tick, main thread); returns the number of loaded dst moves replaced */
static int mvr_pass(void) {
    ULONGLONG now = GetTickCount64();
    AcquireSRWLockExclusive(&g_mvr_lock);
    for (int i = 0; i < 16; i++) if (g_mvr_old[i].t && now >= g_mvr_old[i].at) { HeapFree(GetProcessHeap(), 0, g_mvr_old[i].t); g_mvr_old[i].t = NULL; }
    ReleaseSRWLockExclusive(&g_mvr_lock);
    static struct mv_anim want[MV_REPLS];
    int nw = 0;
    AcquireSRWLockShared(&g_mv_lock);
    if (g_mv_enabled || g_link_role == 2) {
        if (g_link_role == 2) { if (g_mvr_host_at) { nw = g_mvr_host_n; memcpy(want, g_mvr_host, sizeof(want[0]) * nw); } }
        else nw = mvr_own_list(want);
    }
    ReleaseSRWLockShared(&g_mv_lock);
    /* a LAN match keeps what it started with (every PC must fight with the same moves) */
    int same = nw == g_mvr_cur_n && !memcmp(want, g_mvr_cur, sizeof(want[0]) * nw);
    if (!same && mv_lan_active() && mods_in_match()) { nw = g_mvr_cur_n; memcpy(want, g_mvr_cur, sizeof(want[0]) * nw); }
    if (nw != g_mvr_cur_n || memcmp(want, g_mvr_cur, sizeof(want[0]) * nw)) g_mv_dirty = 1;      /* (movecopy.c makes the copies that stand for a move that is here: next pass) */
    memcpy(g_mvr_cur, want, sizeof(want[0]) * nw); g_mvr_cur_n = nw;
    AcquireSRWLockShared(&g_mv_lock);
    for (int i = 0; i < g_mvr_feat_n; i++) mvr_put(want, &nw, g_mvr_feat[i].dst, g_mvr_feat[i].src);
    ReleaseSRWLockShared(&g_mv_lock);
    if (!nw && !g_mvr_tab) return 0;
    if (!g_mvr_hooks) {
        static int told;
        if (nw && !told++) conlog("! moves: replaced moves are not available (a hook could not be installed, see version_proxy.log)");
        return 0;
    }
    struct mvr_tab *t = nw ? HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*t)) : NULL;
    if (nw && !t) return 0;
    uint8_t *srcn[MV_REPLS] = { 0 };
    uint64_t gs[MV_REPLS]; uint8_t gk[MV_REPLS], told[MV_REPLS] = { 0 }, here[MV_REPLS] = { 0 };               /* LAN: the hero each line takes from; 1 = known, 2 = and his reactions aren't here yet */
    for (int j = 0; j < nw; j++) gk[j] = (uint8_t)mvc_gate_src(want[j].src, &gs[j]);
    AcquireSRWLockShared(&g_mv_lock);                          /* (a given feat has its own way to begin everywhere at once: featlan.c) */
    for (int i = 0; i < g_mvr_feat_n; i++) for (int j = 0; j < nw; j++) if (want[j].dst == g_mvr_feat[i].dst) gk[j] = 0;
    ReleaseSRWLockShared(&g_mv_lock);
    AcquireSRWLockShared(&g_mv_set_lock);                      /* no tracked node is destroyed while this is held */
    for (int pass = 0; pass < 2 && nw; pass++)                 /* 0 = the src moves, 1 = the dst moves */
        for (unsigned k = 0; k < g_mvs_n; k++) {
            uint8_t *n = g_mv_nodes[g_mvs[k]];
            if (!n || n == MV_TOMB || *(uint8_t **)n != g_game_base + MV_RVA_NODE_VT) continue;
            uint64_t id = *(uint64_t *)(n + 0x18);
            for (int j = 0; j < nw; j++) {
                if (!pass) { if (want[j].src == id && !srcn[j] && mva_handle_ok(*(uint8_t **)(n + 0x318))) srcn[j] = n; }
                else if (want[j].dst == id) {
                    if (!here[j]) here[j] = mvc_move_here(id) ? 1 : 2;
                    int g = gk[j] ? mvg_want(mvc_set_of(id), gs[j], srcn[j] && gk[j] == 1, srcn[j] && !told[j] ? mvc_sig(want[j].src) + 1 : 0) : 0;
                    told[j] = 1;
                    if (srcn[j]) mvr_tab_put(t, n, srcn[j], g);
                }
            }
        }
    AcquireSRWLockExclusive(&g_mvr_lock);
    struct mvr_tab *cur = g_mvr_tab;
    int count = t ? t->n : 0, changed = 0;
    if (t && !count) { HeapFree(GetProcessHeap(), 0, t); t = NULL; }
    if (!t != !cur) changed = 1;
    else if (t) {                                              /* same entries? (an emptied one counts as missing) */
        int live = 0;
        for (int i = 0; i < MV_REPL_TAB; i++) if (cur->e[i].d && cur->e[i].s) { live++; if (mvr_tab_find(t, cur->e[i].d, cur->e[i].g) != cur->e[i].s) changed = 1; }
        if (live != count) changed = 1;
    }
    if (changed) { InterlockedExchangePointer((void *volatile *)&g_mvr_tab, t); mvr_retire(cur); }
    else if (t) HeapFree(GetProcessHeap(), 0, t);
    ReleaseSRWLockExclusive(&g_mvr_lock);
    ReleaseSRWLockShared(&g_mv_set_lock);
    if (changed) {
        int ready = 0;
        for (int j = 0; j < nw; j++) ready += srcn[j] != NULL;
        conlog("~ moves: %d replaced move(s) wanted, %d with the other move loaded, %d in effect on loaded moves", nw, ready, count);
    }
    uint64_t ids[MV_REPLS]; int ni = 0;                        /* only for a move that somebody here can do: lines for all heroes loaded twelve of them, and the needed one came last */
    for (int j = 0; j < nw; j++) if (here[j] == 1) ids[ni++] = want[j].src;
    mva_load_heroes(ids, ni);                                  /* outside the locks: loading may add nodes */
    return count;
}

/* ---- LAN: FHU1|MOVEREPL|<hash>|<part>|<parts>|<dst>,<src>|... (30 a part: under 1100 bytes; the lines sorted by dst) */
static int mvr_cmp(const void *a, const void *b) { const struct mv_anim *x = a, *y = b; return x->dst < y->dst ? -1 : x->dst > y->dst; }
static void link_send_moverepls(void) {
    struct mv_anim L[MV_REPLS]; int n = 0;
    if (g_mv_enabled) {
        AcquireSRWLockShared(&g_mv_lock);
        n = mvr_own_list(L);
        ReleaseSRWLockShared(&g_mv_lock);
    }
    qsort(L, n, sizeof(L[0]), mvr_cmp);
    uint32_t hsh = 2166136261u;
    for (int i = 0; i < n; i++) { const uint8_t *p = (const uint8_t *)&L[i]; for (size_t b = 0; b < sizeof(L[i]); b++) hsh = (hsh ^ p[b]) * 16777619u; }
    int per = 30, parts = n ? (n + per - 1) / per : 1;
    for (int p = 0; p < parts; p++) {
        char m[1400];
        int k = snprintf(m, sizeof(m), "FHU1|MOVEREPL|%08x|%d|%d", hsh ^ (uint32_t)n, p, parts);
        for (int i = p * per; i < n && i < (p + 1) * per; i++)
            k += snprintf(m + k, sizeof(m) - k, "|%llx,%llx", (unsigned long long)L[i].dst, (unsigned long long)L[i].src);
        link_send_all(m, k);
    }
}
static void moves_repl_link_recv(const char *t, uint32_t ip) {
    if (g_link_role != 2) return;
    static uint32_t cur_hash, have, applied = 1;
    static int parts_n, got_n;
    static struct mv_anim got[MV_REPLS];
    unsigned hsh; int part, parts, used = 0;
    if (sscanf(t, "%8x|%d|%d%n", &hsh, &part, &parts, &used) < 3 || parts < 1 || parts > 16 || part < 0 || part >= parts) return;
    if (hsh != cur_hash || parts != parts_n) { cur_hash = hsh; parts_n = parts; have = 0; got_n = 0; }
    if (have & (1u << part)) return;
    const char *p = t + used;
    while (*p == '|') {
        p++;
        unsigned long long d, s; int u = 0;
        if (sscanf(p, "%llx,%llx%n", &d, &s, &u) < 2) break;
        if (d && s && d != s) mvr_put(got, &got_n, d, s);
        p += u;
        while (*p && *p != '|') p++;
    }
    have |= 1u << part;
    if (have != (1u << parts) - 1) return;
    qsort(got, got_n, sizeof(got[0]), mvr_cmp);
    AcquireSRWLockExclusive(&g_mv_lock);
    memcpy(g_mvr_host, got, sizeof(got[0]) * got_n); g_mvr_host_n = got_n; g_mvr_host_at = GetTickCount64();
    ReleaseSRWLockExclusive(&g_mv_lock);
    if (applied != hsh) {
        applied = hsh; g_mv_dirty = 1;
        conlog("~ link: replaced moves from the host %u.%u.%u.%u: %d", ip >> 24, (ip >> 16) & 0xFF, (ip >> 8) & 0xFF, ip & 0xFF, got_n);
    }
}

/* features/featanim.c: src instead of a feat move that nobody needs in this match, 0 = its own again. The caller sees to it that in a LAN match no fight uses the move
 * before every PC has it (featlan.c) */
static void mvr_feat_replace(uint64_t move, uint64_t src) {
    if (!move || move == src || !g_mvr_hooks) return;
    AcquireSRWLockExclusive(&g_mv_lock);
    if (src) mvr_put(g_mvr_feat, &g_mvr_feat_n, move, src);
    else mva_del(g_mvr_feat, &g_mvr_feat_n, move);
    ReleaseSRWLockExclusive(&g_mv_lock);
    g_mv_dirty = 1;
}
static void mvr_feat_clear(void) {
    AcquireSRWLockExclusive(&g_mv_lock);
    if (g_mvr_feat_n) g_mv_dirty = 1;
    g_mvr_feat_n = 0;
    ReleaseSRWLockExclusive(&g_mv_lock);
}

/* ---- mods (API version 6): move_replace(id, src) / move_replace(id, 0) = its own move again */
static int mv_mod_replace(uint64_t move, uint64_t src) {
    if (!move || move == src || g_link_role == 2 || !g_mvr_hooks) return 0;
    int ok = 1;
    AcquireSRWLockExclusive(&g_mv_lock);
    if (src) ok = mvr_put(g_mvr_mod, &g_mvr_mod_n, move, src);
    else mva_del(g_mvr_mod, &g_mvr_mod_n, move);
    ReleaseSRWLockExclusive(&g_mv_lock);
    g_mv_dirty = 1;
    return ok;
}
