/* ---- undodgeable attacks (2026-12-19; research/findings/undodgeable.md) -------------------------------------------------
 * Included from moves.c. An attack can be dodged only while its move carries the clip tag 9 (ActorDecisionClipTag_Fight_Dodge, a window
 * in frames): a hero who dodges tells the attacker, whose attack then stops following him (FUN_141549b34 / FUN_141531734 look for tag
 * 9). The game's own undodgeable attacks have no such tag (Warlord zone attack) or an empty window (Warlord counter slash); the bots
 * ask the same question (FUN_141490cb0). So "undodgeable 1" gives the tag a number nothing uses (MD_TAG_OFF) and back.
 * The blue glow is one more entry in the move's cosmetic timings (node +0x2F8): a FeedbackSelector of the custom feedback MD_FX_ID, which
 * every hero's effect table answers with FX_ACT_UndodgableAttack_shadow; of 1907 loaded attacks only those two Warlord ones have it. It is
 * added like the links of movelink.c: a new array (the game's entries + ours), the game's array is put back when the edit goes and
 * before the node is destroyed; our memory is freed 10 s later. */
#define MD_TAG      9
#define MD_TAG_OFF  63                            /* tags go up to 0x32; they are also bits of a 64-bit mask */
#define MD_FX_ID    0xEDD5F7E3ULL                 /* CustomActorFeedbackDefinition */
#define MD_VT_TIMING 0x033E4418                   /* ActorCosmeticClipTiming (every move uses it; DecisionCosmeticClipTiming is only its parent) */
#define MD_VT_SELECT 0x033807E8                   /* FeedbackSelector */
#define MD_VT_DESCR  0x033EB9C8                   /* CustomActorFeedbackDescriptor */
#define MD_VT_DEF    0x033EC4E8                   /* CustomActorFeedbackDefinition */
#define MD_SEL_CUSTOM 0xAF                        /* selector id "the custom feedback in the descriptor" */
#define MD_INST 1024
struct md_block { uint8_t timing[0x30], sel[0x30], descr[0x10]; uint8_t *arr[1]; };
static struct { uint8_t *node; uint8_t **oldarr; uint32_t oldraw; struct md_block *b; uint8_t seen; } g_md[MD_INST];
static volatile LONG g_md_n;
static SRWLOCK g_md_lock = SRWLOCK_INIT;

/* the node's tag containers; NULL = none */
static uint8_t **md_tags(uint8_t *node, uint32_t *cnt) {
    uint8_t **arr = *(uint8_t ***)(node + 0x418);
    *cnt = *(uint32_t *)(node + 0x420) & 0x3FFF;
    return *cnt && *cnt <= 128 && mv_ptr_ok(arr) && rd_ok(arr, *cnt * 8) ? arr : NULL;
}
static int md_is_dodge_tag(const uint8_t *tg) {
    return mv_ptr_ok(tg) && rd_ok(tg, 0x30) && (*(int32_t *)(tg + 0x20) == MD_TAG || *(int32_t *)(tg + 0x20) == MD_TAG_OFF);
}
static int md_apply(uint8_t *node, uint64_t id, int field, float val, int restore) {
    uint32_t cnt; int c = 0;
    uint8_t **arr = md_tags(node, &cnt);
    for (uint32_t k = 0; arr && k < cnt; k++) {
        if (!md_is_dodge_tag(arr[k])) continue;
        struct mv_orig *o = mv_orig_get(id, field, (int)k, !restore);
        if (!o) continue;
        if (!o->used) { o->bits = *(uint32_t *)(arr[k] + 0x20); o->used = 1; }
        uint32_t want = !restore && val != 0.0f ? MD_TAG_OFF : o->bits;       /* 0 = as the game has it */
        if (*(uint32_t *)(arr[k] + 0x20) != want) { *(volatile uint32_t *)(arr[k] + 0x20) = want; c++; }
    }
    return c;
}
/* can it not be dodged? own = as the game has it, else now */
static int md_value(uint8_t *node, int own) {
    uint32_t cnt;
    uint8_t **arr = md_tags(node, &cnt);
    for (uint32_t k = 0; arr && k < cnt; k++) {
        if (!md_is_dodge_tag(arr[k]) || (!own && *(int32_t *)(arr[k] + 0x20) != MD_TAG)) continue;
        uint8_t *t = *(uint8_t **)(arr[k] + 0x28);
        if (!mv_ptr_ok(t) || !rd_ok(t, 0x18) || *(int32_t *)(t + 0x10) > *(int32_t *)(t + 0xC)) return 0;
    }
    return 1;
}

/* the game's own cosmetic timings, without ours (speed edits count them). Not with g_md_lock held. */
static uint32_t md_own_cosmetics(uint8_t *node, uint8_t ***arr) {
    uint32_t cnt = *(volatile uint32_t *)(node + 0x300) & 0x3FFF;
    *arr = *(uint8_t **volatile *)(node + 0x2F8);
    if (!g_md_n) return cnt;
    AcquireSRWLockShared(&g_md_lock);
    for (LONG i = 0; i < g_md_n; i++) if (g_md[i].node == node) { *arr = g_md[i].oldarr; cnt = g_md[i].oldraw & 0x3FFF; break; }
    ReleaseSRWLockShared(&g_md_lock);
    return cnt;
}
/* g_md_lock held exclusively */
static void md_restore_at(LONG i) {
    *(volatile uint32_t *)(g_md[i].node + 0x300) = g_md[i].oldraw;            /* smaller count first */
    MemoryBarrier();
    *(uint8_t **volatile *)(g_md[i].node + 0x2F8) = g_md[i].oldarr;
    mvl_free_later(g_md[i].b, NULL, NULL);
    g_md[i] = g_md[g_md_n - 1];
    g_md_n--;
}
static void md_node_dying(uint8_t *node) {
    if (!g_md_n) return;
    AcquireSRWLockExclusive(&g_md_lock);
    for (LONG i = 0; i < g_md_n; i++) if (g_md[i].node == node) { md_restore_at(i); break; }
    ReleaseSRWLockExclusive(&g_md_lock);
}
static uint8_t *md_fx_handle(void) {                  /* loaded with the game's common effects; our reference is kept for good */
    static uint8_t *h;
    if (!h) h = ((uint8_t *(*)(void *, uint64_t, uint64_t))(g_game_base + 0x0076C654))(g_game_base + 0x03E85C60, MD_FX_ID, 0);
    uint8_t *o = rd_ok(h, 0x10) ? *(uint8_t **)h : NULL;
    return rd_ok(o, 0x20) && *(uint8_t **)o == g_game_base + MD_VT_DEF ? h : NULL;
}
/* g_md_lock held exclusively; 1 = installed, 0 = not (no effect list to copy from, or it glows already) */
static int md_install(uint8_t *n, uint8_t *fx) {
    uint32_t raw = *(uint32_t *)(n + 0x300), cnt = raw & 0x3FFF;
    uint8_t **arr = *(uint8_t ***)(n + 0x2F8), *donor = NULL;
    if (g_md_n >= MD_INST || !cnt || cnt > 120 || !mv_ptr_ok(arr) || !rd_ok(arr, cnt * 8)) return 0;
    for (uint32_t k = 0; k < cnt; k++) {
        uint8_t *t = arr[k];
        if (!mv_ptr_ok(t) || !rd_ok(t, 0x30) || *(uint8_t **)t != g_game_base + MD_VT_TIMING || *(uint8_t **)(t + 0x18) != n) continue;
        uint8_t *s = *(uint8_t **)(t + 0x20);
        if (!mv_ptr_ok(s) || !rd_ok(s, 0x30) || *(uint8_t **)s != g_game_base + MD_VT_SELECT || *(uint32_t *)(s + 8) != MD_SEL_CUSTOM) continue;
        uint8_t *d = *(uint8_t **)(s + 0x18);
        if (!mv_ptr_ok(d) || !rd_ok(d, 0x10) || *(uint8_t **)d != g_game_base + MD_VT_DESCR) continue;
        if (*(uint8_t **)(d + 8) == fx) return 0;
        if (!donor) donor = t;
    }
    if (!donor) return 0;
    struct md_block *b = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*b) + cnt * 8 + 8);
    if (!b) return 0;
    memcpy(b->timing, donor, 0x30);
    memcpy(b->sel, *(uint8_t **)(donor + 0x20), 0x30);
    memcpy(b->descr, *(uint8_t **)(b->sel + 0x18), 0x10);
    *(uint32_t *)(b->timing + 8) = 2;                  /* a window: the whole move */
    *(uint32_t *)(b->timing + 0xC) = 0;
    *(uint32_t *)(b->timing + 0x10) = *(uint32_t *)(n + 0x2F0);
    *(uint8_t **)(b->timing + 0x20) = b->sel;
    *(uint32_t *)(b->sel + 0x10) = 1;                  /* filter: an effect, as Warlord's zone attack has it */
    *(uint8_t **)(b->sel + 0x18) = b->descr;
    *(uint8_t **)(b->descr + 8) = fx;
    memcpy(b->arr, arr, cnt * 8);
    b->arr[cnt] = b->timing;
    g_md[g_md_n].node = n; g_md[g_md_n].oldarr = arr; g_md[g_md_n].oldraw = raw; g_md[g_md_n].b = b; g_md[g_md_n].seen = 1;
    g_md_n++;
    *(uint8_t **volatile *)(n + 0x2F8) = b->arr;       /* longer array first, then the count */
    MemoryBarrier();
    *(volatile uint32_t *)(n + 0x300) = (raw & ~0xFFFFFFFu) | ((cnt + 1) << 14) | (cnt + 1);
    return 1;
}
static int md_wanted(uint64_t id, int f) {             /* g_mv_cur: sorted, written by moves_tick just before */
    const struct mv_edit *e = mv_find(g_mv_cur, g_mv_cur_n, id);
    for (; e && e < g_mv_cur + g_mv_cur_n && e->id == id; e++) if (e->field == f) return e->val != 0.0f;
    return 0;
}
static void md_pass(void) {
    static int f = -2;
    if (f == -2) f = mv_field_index("undodgeable");
    int any = 0, changed = 0;
    for (int i = 0; i < g_mv_cur_n; i++) if (g_mv_cur[i].field == f && g_mv_cur[i].val != 0.0f) any = 1;
    if (!any && !g_md_n) return;
    uint8_t *fx = any ? md_fx_handle() : NULL;
    int wanted = 0;
    AcquireSRWLockShared(&g_mv_set_lock);
    AcquireSRWLockExclusive(&g_md_lock);
    for (LONG i = 0; i < g_md_n; i++) {
        g_md[i].seen = fx && md_wanted(*(uint64_t *)(g_md[i].node + 0x18), f);
        if (g_md[i].seen) *(volatile uint32_t *)(g_md[i].b->timing + 0x10) = *(uint32_t *)(g_md[i].node + 0x2F0);   /* speed / length edits */
    }
    for (unsigned h = 0; fx && h < g_mvs_n; h++) {
        uint8_t *n = g_mv_nodes[g_mvs[h]];
        if (!n || n == MV_TOMB || *(uint8_t **)n != g_game_base + MV_RVA_NODE_VT || !md_wanted(*(uint64_t *)(n + 0x18), f)) continue;
        LONG i = 0;
        while (i < g_md_n && g_md[i].node != n) i++;
        wanted++;
        if (i == g_md_n && md_install(n, fx)) changed++;
    }
    for (LONG i = 0; i < g_md_n; i++) if (!g_md[i].seen) { md_restore_at(i); i--; changed++; }
    LONG now = g_md_n;
    ReleaseSRWLockExclusive(&g_md_lock);
    ReleaseSRWLockShared(&g_mv_set_lock);
    static int told;
    if (any && !now && (!fx || wanted) && told++ < 3) conlog("! moves: no blue glow for the undodgeable attack(s): %s", fx ? "nothing to add it to" : "the effect is not loaded");
    if (changed) conlog("~ moves: the blue glow of undodgeable attacks is on %ld loaded move(s) (%d change(s))", (long)now, changed);
}
