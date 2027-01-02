/* ---- added links (2026-12-10; research/findings/adding_links.md) --------------------
 * Included from moves.c after moveapi.c. A line `link <dst move> <template move> <k> [force|keep] [start end]` (movesets
 * files, fh_move link) gives every loaded copy of dst one more link: a clone of the template move's k-th link
 * (DecisionClipBranching, 0x98) with its own timing (DecisionBranchingTiming, 0x30) owned by dst (+0x18), window
 * start/end in frames (default: the template's, cut at dst's end; with force and no window: the whole move). force =
 * bypass the link's condition (+0x78 = 1), so it is taken as soon as the window is open (a test: the fighter does the
 * target move by itself). A line is identified by dst + template + k: one move can get several added links (up to
 * MV_XPER), e.g. a feint and a chain.
 * All the added links of one node are installed together: the node's array (+0x60, count in the low 14 bits of +0x68,
 * flags above kept) is replaced by ours = the old entries + the clones: pointer first, then the count (readers on other
 * threads never see a count bigger than the array). Restore: count first, then the old pointer; our blocks are freed
 * 10 s later (a reader may still be in them). Any change of a node's lines = restore + install anew (same pass).
 * Restored before the game destroys the dst or a template node (hook_MvDtor), so it only ever frees its own objects.
 * Shared, read only: the template's BranchingEvents (+0x20) and EarlyOutBits (+0x60). The condition (+0x38) is copied
 * and bound to dst (see mvl_clone_cond). The target handle (+0x48) gets one more reference (+0x8) while the clone
 * lives. LAN: the host's lines go to the clients (FHU1|MOVELINK, in parts; the clients sort them).
 *
 * `add <move> <target move> <button> [start end]` (2027-01-01): a follow-up of our own instead of a copied one. In <move> (a
 * dodge, an attack's recovery, standing ...) the button starts <target>, any move of any hero or a private copy (movecopy.c).
 * The link is made from nothing but a button (an ActorInputStateDecisionCondition with one field set, mvl_button) and comes
 * before the move's own links: on a button the move already uses, the added one wins. Kept as a line with k = -1 - button and
 * the target as its template. The target's hero is loaded when he isn't in the match. */
#include "fhswitch.h"

#define MV_XLINKS 256         /* lines; LAN: parts of 24 (FHU1|MOVELINK|hash|part|parts|...) */
#define MV_XINST  512         /* nodes with added links */
#define MV_XPER   12          /* added links on one node */
#define MV_XCOND  96          /* condition copies on one node (each clone at most 12) */
struct mv_xlink { uint64_t dst, tmpl; int k, force, start, end; };     /* k < 0: an added button, tmpl = the target */
struct mv_xinst {
    uint8_t *node; uint64_t dst; int seen;
    uint8_t **oldarr, **newarr; uint32_t oldraw;             /* newarr NULL = nothing could be cloned (array untouched) */
    int nw; struct mv_xlink w[MV_XPER]; uint8_t *tn[MV_XPER];  /* the lines it was installed from (a change = reinstall) */
    float pct;                                               /* the move's speed then (a change = reinstall) */
    int first;                                               /* how many of the clones are added buttons: they come first */
    int nc; uint8_t *clone[MV_XPER], *timing[MV_XPER], *th[MV_XPER];
    uint8_t *ctn[MV_XPER]; int ck[MV_XPER];                  /* each clone's template node and link number */
    uint8_t *old78, *new78; uint32_t oldraw80;               /* the per-link early-out masks (see mvl_install) */
    int ncond; void *cond[MV_XCOND];                         /* the clones' own condition copies (bound to dst) */
};
static struct mv_xlink g_mvl_want[MV_XLINKS];      /* this PC: movesets files ("link ..." lines) + fh_move link */
static int g_mvl_want_n;
static struct mv_xlink g_mvl_load[MV_XLINKS], g_mvl_host[MV_XLINKS], g_mvl_cur[MV_XLINKS];
static int g_mvl_load_n, g_mvl_host_n, g_mvl_cur_n;
static volatile ULONGLONG g_mvl_host_at;
static int mvl_same(const struct mv_xlink *a, const struct mv_xlink *b) { return a->dst == b->dst && a->tmpl == b->tmpl && a->k == b->k; }
/* add or replace (same dst + template + k); 0 = the list is full */
static int mvl_put(struct mv_xlink *L, int *n, const struct mv_xlink *x) {
    for (int i = 0; i < *n; i++) if (mvl_same(&L[i], x)) { L[i] = *x; return 1; }
    if (*n >= MV_XLINKS) return 0;
    L[(*n)++] = *x;
    return 1;
}
/* remove dst's lines (tmpl 0 = all of them, else only that template + k); returns how many */
static int mvl_del(struct mv_xlink *L, int *n, uint64_t dst, uint64_t tmpl, int k) {
    int r = 0;
    for (int i = 0; i < *n; i++)
        if (L[i].dst == dst && (!tmpl || (L[i].tmpl == tmpl && L[i].k == k))) { memmove(&L[i], &L[i + 1], sizeof(L[0]) * (*n - i - 1)); (*n)--; i--; r++; }
    return r;
}
/* the mods' lines (API version 4), on top of the files' (same dst + template + k: the mod's) */
static struct mv_xlink g_mvl_mod[MV_XLINKS];
static int g_mvl_mod_n;
static void mvl_mod_clear_locked(void) { g_mvl_mod_n = 0; }   /* g_mv_lock held (mv_mod_clear) */
/* files + session lines with the mods' on top; g_mv_lock held */
static int mvl_own_list(struct mv_xlink *out) {
    int n = g_mvl_want_n;
    memcpy(out, g_mvl_want, sizeof(out[0]) * n);
    for (int i = 0; i < g_mvl_mod_n; i++) mvl_put(out, &n, &g_mvl_mod[i]);
    return n;
}
/* the buttons of an "add" line: fields of ActorInputStateDecisionCondition (FUN_1414190f4 reads them), as the game's own chains have
 * them (a heavy on the left: HeavyAttackStance = 2 and nothing else; the press is kept a moment for it). not = the other way
 * round (any light = not "no light"). Never change the order: the number is in the lines sent over the LAN */
static const struct { const char *name; uint8_t off, val, not_; } g_mvl_buttons[] = {
    { "light",   0x18, 1, 1 }, { "heavy",   0x28, 1, 1 }, { "guardbreak", 0x40, 1, 0 }, { "zone",    0x3C, 1, 0 }, { "dodge",   0x50, 1, 0 }, { "feint", 0x94, 2, 0 },
    { "light_l", 0x18, 2, 0 }, { "light_r", 0x18, 3, 0 }, { "light_t",    0x18, 4, 0 }, { "heavy_l", 0x28, 2, 0 }, { "heavy_r", 0x28, 3, 0 }, { "heavy_t", 0x28, 4, 0 },
    { "block",   0x60, 1, 0 }, { "emote",   0x7C, 5, 0 }, { "sprint",     0x58, 1, 0 }, { "none",    0,    0, 0 } };
#define MVL_BUTTONS (int)(sizeof(g_mvl_buttons) / sizeof(g_mvl_buttons[0]))
#define MV_VT_INPUTCOND 0x033D1F40
/* "add <move hex> <target hex> <button> [start end]": 1 ok, 0 another line, -1 bad */
static int mvl_add_parse(const char *s, struct mv_xlink *x) {
    char kw[8], a[24], b[24], c[16], e1[16] = "", e2[16] = "", *e;
    while (*s == ' ' || *s == '\t') s++;
    if (_strnicmp(s, "add", 3) || (s[3] != ' ' && s[3] != '\t')) return 0;
    int n = sscanf(s, "%7s %23s %23s %15s %15s %15s", kw, a, b, c, e1, e2), i = 0;
    if (n != 4 && n != 6) return -1;
    memset(x, 0, sizeof(*x));
    x->dst = _strtoui64(a, &e, 16); if (*e || !x->dst) return -1;
    x->tmpl = _strtoui64(b, &e, 16); if (*e || !x->tmpl) return -1;
    while (i < MVL_BUTTONS && _stricmp(c, g_mvl_buttons[i].name)) i++;
    if (i == MVL_BUTTONS) return -1;
    x->k = -1 - i; x->start = 0; x->end = 9999;
    if (n == 6) {
        x->start = (int)strtol(e1, &e, 10); if (*e) return -1;
        x->end = (int)strtol(e2, &e, 10); if (*e || x->end < x->start || x->start < 0) return -1;
    }
    return 1;
}
/* "link <dst hex> <template hex> <k> [force|keep] [start end]": 1 ok, 0 not a link line, -1 bad */
static int mv_link_parse(const char *s, struct mv_xlink *x) {
    char kw[16], a[24], b[24], c[16], f[16] = "", e1[16] = "", e2[16] = "";
    char *e;
    while (*s == ' ' || *s == '\t') s++;
    if (!_strnicmp(s, "add", 3)) return mvl_add_parse(s, x);
    if (_strnicmp(s, "link", 4) || (s[4] != ' ' && s[4] != '\t')) return 0;
    int n = sscanf(s, "%15s %23s %23s %15s %15s %15s %15s", kw, a, b, c, f, e1, e2);
    if (n < 4) return -1;
    memset(x, 0, sizeof(*x));
    x->dst = _strtoui64(a, &e, 16); if (*e || !x->dst) return -1;
    x->tmpl = _strtoui64(b, &e, 16); if (*e || !x->tmpl) return -1;
    x->k = (int)strtol(c, &e, 10); if (*e || x->k < 0 || x->k > 63) return -1;
    x->start = x->end = -1;
    int i = 4;
    if (n > i && (!_stricmp(f, "force") || !_stricmp(f, "keep"))) { x->force = !_stricmp(f, "force"); i++; }
    const char *t1 = i == 4 ? f : e1, *t2 = i == 4 ? e1 : e2;
    if (n >= i + 2) {
        x->start = (int)strtol(t1, &e, 10); if (*e) return -1;
        x->end = (int)strtol(t2, &e, 10); if (*e || x->end < x->start || x->start < 0) return -1;
    } else if (n == i + 1) return -1;
    return 1;
}
static void mv_link_load_begin(void) { g_mvl_load_n = 0; }
static void mv_link_load_commit(void) {
    AcquireSRWLockExclusive(&g_mv_lock);
    memcpy(g_mvl_want, g_mvl_load, sizeof(g_mvl_load[0]) * g_mvl_load_n);
    g_mvl_want_n = g_mvl_load_n;
    ReleaseSRWLockExclusive(&g_mv_lock);
    if (g_mvl_load_n) conlog("~ moves: %d added link(s) from the movesets files", g_mvl_load_n);
}
/* 1 if the line was a link line (ok or not) */
static int mv_link_load_line(const char *s, const char *file, int ln, int *bad) {
    struct mv_xlink x;
    int r = mv_link_parse(s, &x);
    if (!r) return 0;
    if (r < 0) { if ((*bad)++ < 10) conlog("! moves: %s line %d not understood: %.80s", file, ln, s); return 1; }
    if (!mvl_put(g_mvl_load, &g_mvl_load_n, &x)) conlog("! moves: more than %d added links, %s line %d left out", MV_XLINKS, file, ln);
    return 1;
}
static struct mv_xinst g_mvl_inst[MV_XINST];
static int g_mvl_inst_n;
#define MV_XGRAVE 4096
static struct { void *p[3]; ULONGLONG at; } g_mvl_grave[MV_XGRAVE];
static int g_mvl_grave_n;
static SRWLOCK g_mvl_lock = SRWLOCK_INIT;

static void mvl_free_later(void *a, void *b, void *c) {
    if (!a && !b && !c) return;
    if (g_mvl_grave_n >= MV_XGRAVE) return;              /* full: leak rather than risk a use after free */
    g_mvl_grave[g_mvl_grave_n].p[0] = a; g_mvl_grave[g_mvl_grave_n].p[1] = b; g_mvl_grave[g_mvl_grave_n].p[2] = c;
    g_mvl_grave[g_mvl_grave_n].at = GetTickCount64() + 10000;
    g_mvl_grave_n++;
}
static void mvl_grave_tick(void) {
    ULONGLONG now = GetTickCount64();
    for (int i = 0; i < g_mvl_grave_n; i++)
        if (now >= g_mvl_grave[i].at) {
            for (int j = 0; j < 3; j++) if (g_mvl_grave[i].p[j]) HeapFree(GetProcessHeap(), 0, g_mvl_grave[i].p[j]);
            g_mvl_grave[i] = g_mvl_grave[--g_mvl_grave_n]; i--;
        }
}
static int mvl_active(void) { return (g_link_role == 2 ? g_mvl_host_n : g_mvl_want_n + g_mvl_mod_n) + g_mvl_inst_n + g_mvl_grave_n; }

/* Conditions are bound to one node: the load fix-up (DecisionBranching FUN_141202bdc -> condition vtable +0x60 ->
 * FUN_1412013d4) sets condition +0x10 = owner node + 0x58 (an interface the evaluation calls, FUN_1412012f4). A
 * clone sharing the template's condition is evaluated against the TEMPLATE move (live test 2026-12-10: Warden's
 * left/right lights never took a cloned feint). So the clone gets its own copy of the condition tree, bound to dst:
 * each object copied by its class size (type registry record = class header + 0x40, size at +0x10), composites
 * (DecisionCompositeCondition) with their children array (+0x20, count +0x28) copied too. At most 12 objects per
 * clone (depth 4, 16 children). */
#define MV_HDR_COMPOSITE 0x03F7B8A0
static uint8_t *mvl_class_hdr(const uint8_t *obj) {
    if (!mv_ptr_ok(obj) || !rd_ok(obj, 8)) return NULL;
    uint8_t *vt = *(uint8_t **)obj;
    if (vt < g_game_base || vt >= g_game_base + 0x6000000 || !rd_ok(vt + 7 * 8, 8)) return NULL;
    uint8_t *f = *(uint8_t **)(vt + 7 * 8);
    if (f < g_game_base || f >= g_game_base + 0x6000000 || !rd_ok(f, 8)) return NULL;
    if (f[0] != 0x48 || f[1] != 0x8D || f[2] != 0x05 || f[7] != 0xC3) return NULL;
    return f + 7 + *(int32_t *)(f + 3);
}
static uint8_t *mvl_clone_cond(struct mv_xinst *a, int limit, uint8_t *c, uint8_t *bind, int depth) {
    if (!c || depth > 4 || a->ncond >= limit) return NULL;
    uint8_t *hdr = mvl_class_hdr(c);
    if (!hdr || !rd_ok(hdr + 0x50, 4)) return NULL;
    uint32_t size = *(uint32_t *)(hdr + 0x50);
    if (size < 0x18 || size > 0x2000 || !rd_ok(c, size)) return NULL;
    uint8_t *n = HeapAlloc(GetProcessHeap(), 0, size + 16);
    if (!n) return NULL;
    memcpy(n, c, size);
    a->cond[a->ncond++] = n;
    *(uint8_t **)(n + 0x10) = bind;
    if (hdr == g_game_base + MV_HDR_COMPOSITE) {
        uint32_t raw = *(uint32_t *)(n + 0x28), cnt = raw & 0x3FFF;
        uint8_t **ch = *(uint8_t ***)(n + 0x20);
        if (cnt && (!(raw & 0xFFFC000) || cnt > 16 || !mv_ptr_ok(ch) || !rd_ok(ch, cnt * 8) || a->ncond >= limit)) return NULL;
        if (cnt) {
            uint8_t **na = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, cnt * 8 + 8);
            if (!na) return NULL;
            a->cond[a->ncond++] = na;
            for (uint32_t k = 0; k < cnt; k++) if (!(na[k] = mvl_clone_cond(a, limit, ch[k], bind, depth + 1))) return NULL;
            *(uint8_t ***)(n + 0x20) = na;
        }
    }
    return n;
}

/* a node's own links (*arr) and their count, without our clones: the game's array from before the install (speed and
 * link window edits only touch the game's links, and their item lists must not change when a link is added or
 * removed). The old array stays the game's (restored on undo, never freed by us). Not with g_mvl_lock held. */
static uint32_t mvl_own_links(uint8_t *node, uint8_t ***arr) {
    uint32_t cnt = *(volatile uint32_t *)(node + 0x68) & 0x3FFF;
    *arr = *(uint8_t **volatile *)(node + 0x60);
    if (!g_mvl_inst_n) return cnt;
    AcquireSRWLockShared(&g_mvl_lock);
    for (int i = 0; i < g_mvl_inst_n; i++)
        if (g_mvl_inst[i].node == node && g_mvl_inst[i].newarr) { *arr = g_mvl_inst[i].oldarr; cnt = g_mvl_inst[i].oldraw & 0x3FFF; break; }
    ReleaseSRWLockShared(&g_mvl_lock);
    return cnt;
}
/* g_mvl_lock held exclusively */
static void mvl_restore_at(int i) {
    struct mv_xinst *a = &g_mvl_inst[i];
    if (a->newarr) {
        volatile uint32_t *cnt = (volatile uint32_t *)(a->node + 0x68);
        *cnt = a->oldraw;                               /* smaller count first */
        MemoryBarrier();
        *(uint8_t **volatile *)(a->node + 0x60) = a->oldarr;
        if (a->new78) {                                 /* then the masks (more entries than links is harmless) */
            MemoryBarrier();
            *(volatile uint32_t *)(a->node + 0x80) = a->oldraw80;
            MemoryBarrier();
            *(uint8_t *volatile *)(a->node + 0x78) = a->old78;
        } else {                                        /* no masks when ours came: has the game made them since, for ours as well? The own ones come back to their places */
            uint32_t own = a->oldraw & 0x3FFF, all = own + (uint32_t)a->nc, raw80 = *(volatile uint32_t *)(a->node + 0x80);
            uint8_t *m = *(uint8_t **)(a->node + 0x78);
            if ((raw80 & 0x3FFF) == all && mv_ptr_ok(m) && rd_ok(m, (size_t)all * 0x48)) {
                memmove(m, m + (size_t)a->first * 0x48, (size_t)own * 0x48);
                MemoryBarrier();
                *(volatile uint32_t *)(a->node + 0x80) = (raw80 & ~0x3FFFu) | own;
            }
        }
    }
    mvl_free_later(a->new78, NULL, NULL);
    for (int k = 0; k < a->nc; k++) {
        if (a->th[k]) mva_release(a->th[k]);
        mvl_free_later(a->clone[k], a->timing[k], NULL);
    }
    mvl_free_later(a->newarr, NULL, NULL);
    for (int k = 0; k < a->ncond; k += 3)
        mvl_free_later(a->cond[k], k + 1 < a->ncond ? a->cond[k + 1] : NULL, k + 2 < a->ncond ? a->cond[k + 2] : NULL);
    g_mvl_inst[i] = g_mvl_inst[--g_mvl_inst_n];
}
static void mvl_node_dying(uint8_t *node) {
    if (!g_mvl_inst_n) return;
    AcquireSRWLockExclusive(&g_mvl_lock);
    for (int i = 0; i < g_mvl_inst_n; i++) {
        int hit = g_mvl_inst[i].node == node;
        for (int k = 0; k < g_mvl_inst[i].nw && !hit; k++) hit = g_mvl_inst[i].tn[k] == node;
        if (hit) { mvl_restore_at(i); i--; }
    }
    ReleaseSRWLockExclusive(&g_mvl_lock);
}

/* the speed (%) in effect for a move: its "speed" edit in g_mv_cur (written by moves_tick on this thread just
 * before the link pass), else 100 */
static float mvl_speed_of(uint64_t id) {
    static int f_speed = -2;
    if (f_speed == -2) f_speed = mv_field_index("speed");
    for (const struct mv_edit *e = f_speed >= 0 ? mv_find(g_mv_cur, g_mv_cur_n, id) : NULL; e && e < g_mv_cur + g_mv_cur_n && e->id == id; e++)
        if (e->field == f_speed && e->val >= 25.0f && e->val <= 400.0f) return e->val;
    return 100.0f;
}
/* A move without an end (standing, holding, walking) has links without a timing. The game sets a loaded move up again when more gets loaded in a match, and
 * every time it takes the timings away there, with its own allocator: for ours that crashed both PCs of a LAN match (2027-01-01). So ours get none either */
static int mvl_timed(uint8_t *n) { return ((uint8_t (*)(uint8_t *))(g_game_base + 0x012060BC))(n); }
/* one added button on node n into a (g_mvl_lock held): a link of the game (of n itself, else of the target) gives the object, the rest is ours */
static uint8_t **mvl_orig(uint8_t *n, uint32_t *cnt);
static int mvl_custom_one(struct mv_xinst *a, uint8_t *n, uint8_t *tn, const struct mv_xlink *w) {
    static uint8_t *b_vt, *t_vt;                        /* the game's classes, from the first link seen */
    int i = -1 - w->k;
    if (i >= MVL_BUTTONS || a->ncond >= MV_XCOND) return 0;
    for (int s = 0; s < 2 && !b_vt; s++) {
        uint32_t c; uint8_t **l = mvl_orig(s ? tn : n, &c);
        for (uint32_t k = 0; k < c && k < 64 && mv_ptr_ok(l) && rd_ok(l + k, 8); k++) {
            if (!mv_class_is(l[k], MV_HDR_BRANCHING) || !rd_ok(l[k], 0x98)) continue;
            uint8_t *t = *(uint8_t **)(l[k] + 0x80);
            if (!mv_class_is(t, MV_HDR_BR_TIMING)) continue;
            t_vt = *(uint8_t **)t; b_vt = *(uint8_t **)l[k]; break;
        }
    }
    if (!b_vt) return 0;
    HANDLE hp = GetProcessHeap();
    uint8_t *b = HeapAlloc(hp, HEAP_ZERO_MEMORY, 0xA0), *t = HeapAlloc(hp, HEAP_ZERO_MEMORY, 0x40), *c = HeapAlloc(hp, HEAP_ZERO_MEMORY, 0xD0);
    uint8_t *h = ((uint8_t *(*)(void *, uint8_t *))(g_game_base + 0x0076C6E8))(g_game_base + MV_RVA_HMGR, tn);     /* counted up */
    if (!b || !t || !c || !mva_handle_ok(h)) { if (b) HeapFree(hp, 0, b); if (t) HeapFree(hp, 0, t); if (c) HeapFree(hp, 0, c); return 0; }
    *(uint8_t **)t = t_vt;
    *(int32_t *)(t + 8) = 2; *(int32_t *)(t + 0xC) = w->start; *(int32_t *)(t + 0x10) = w->end;      /* +0x20 = 0: at once when it is pressed in the window */
    *(uint8_t **)(t + 0x18) = n;
    *(uint8_t **)b = b_vt;
    *(uint8_t **)(b + 0x48) = h; *(uint8_t **)(b + 0x50) = tn;
    *(uint8_t **)(b + 0x58) = n; *(uint8_t **)(b + 0x88) = n; *(uint8_t **)(b + 0x80) = mvl_timed(n) ? t : NULL;
    if (g_mvl_buttons[i].off) {
        *(uint8_t **)c = g_game_base + MV_VT_INPUTCOND;
        c[0xC] = g_mvl_buttons[i].not_;
        *(uint8_t **)(c + 0x10) = n + 0x58;
        *(uint32_t *)(c + g_mvl_buttons[i].off) = g_mvl_buttons[i].val;
        *(uint8_t **)(b + 0x38) = c;
    }
    a->cond[a->ncond++] = c;
    a->clone[a->nc] = b; a->timing[a->nc] = t; a->th[a->nc] = h; a->ctn[a->nc] = tn; a->ck[a->nc] = w->k; a->nc++;
    a->first++;
    return 1;
}
/* one clone of w on node n into a (g_mvl_lock held); 1 = done, 0 = skipped (nothing of it left behind). A copied
 * window (no own window in the line) is scaled by the move's speed like the game's own windows (speed code: frame
 * values x 100 / speed); a window given in the line stays as typed (like the Timings panel's explicit edits). */
static uint8_t **mvl_orig(uint8_t *n, uint32_t *cnt);
static int mvl_clone_one(struct mv_xinst *a, uint8_t *n, uint8_t *tn, const struct mv_xlink *w) {
    if (w->k < 0) return mvl_custom_one(a, n, tn, w);
    uint32_t tcnt;
    uint8_t **tarr = mvl_orig(tn, &tcnt);               /* k = the template's own link k */
    if ((uint32_t)w->k >= tcnt || !mv_ptr_ok(tarr) || !rd_ok(tarr, tcnt * 8)) return 0;
    uint8_t *tb = tarr[w->k];
    if (!mv_class_is(tb, MV_HDR_BRANCHING) || !rd_ok(tb, 0x98)) return 0;
    uint8_t *tt = *(uint8_t **)(tb + 0x80);
    if (!mv_class_is(tt, MV_HDR_BR_TIMING) || !rd_ok(tt, 0x30)) return 0;
    HANDLE hp = GetProcessHeap();
    uint8_t *clone = HeapAlloc(hp, HEAP_ZERO_MEMORY, 0xA0), *timing = HeapAlloc(hp, HEAP_ZERO_MEMORY, 0x40);
    if (!clone || !timing) { if (clone) HeapFree(hp, 0, clone); if (timing) HeapFree(hp, 0, timing); return 0; }
    memcpy(clone, tb, 0x98);
    memcpy(timing, tt, 0x30);
    *(uint8_t **)(timing + 0x18) = n;                   /* the window is checked on dst's clip */
    int32_t len = *(int32_t *)(n + 0x2F0);
    if (w->start >= 0 && w->end >= w->start) { *(int32_t *)(timing + 8) = 2; *(int32_t *)(timing + 0xC) = w->start; *(int32_t *)(timing + 0x10) = w->end; }
    else if (w->force) { *(int32_t *)(timing + 8) = 2; *(int32_t *)(timing + 0xC) = 0; *(int32_t *)(timing + 0x10) = len > 0 ? len : 1; }
    else if (a->pct != 100.0f && *(int32_t *)(timing + 8) == 2) {                /* the copied window, at this move's speed */
        float f = 100.0f / a->pct;
        for (int o = 0xC; o <= 0x10; o += 4) { int32_t v = *(int32_t *)(timing + o); if (v >= 0 && v < 9999) *(int32_t *)(timing + o) = (int32_t)lroundf(v * f); }
    }
    if (*(int32_t *)(timing + 8) == 2 && len > 0 && *(int32_t *)(timing + 0x10) > len && *(int32_t *)(timing + 0xC) < 9999)
        *(int32_t *)(timing + 0x10) = len;              /* like the game's load fix-up: not past the move's end */
    if (w->start < 0 && !w->force && *(int32_t *)(timing + 8) == 2) {
        /* A copied window ends where dst's own unconditioned timed link opens (its hit / recovery window): the link
         * is taken at its window's END, so a longer copy resolves after the move connects (test in play 2026-12-11:
         * the top light got the top heavy's feint 1-15 while its own hit link opens at 12, the feint came ~0.1 s
         * late; the lights' left/right feints 1-12 end exactly there). Conditioned links (counter success) don't
         * count. A window typed in the line stays as typed. */
        uint32_t oc; uint8_t **oa = mvl_orig(n, &oc);
        int32_t s0 = *(int32_t *)(timing + 0xC), cut = *(int32_t *)(timing + 0x10);
        for (uint32_t k = 0; k < oc && k < 64 && mv_ptr_ok(oa) && rd_ok(oa + k, 8); k++) {
            uint8_t *ob = oa[k];
            if (!mv_class_is(ob, MV_HDR_BRANCHING) || !rd_ok(ob, 0x98) || *(uint8_t **)(ob + 0x38)) continue;
            uint8_t *ot = *(uint8_t **)(ob + 0x80);
            if (!mv_class_is(ot, MV_HDR_BR_TIMING) || !rd_ok(ot, 0x14) || *(int32_t *)(ot + 8) != 2) continue;
            int32_t os = *(int32_t *)(ot + 0xC);
            if (os > s0 && os < cut) cut = os;
        }
        *(int32_t *)(timing + 0x10) = cut;
    }
    *(uint8_t **)(clone + 0x80) = mvl_timed(n) ? timing : NULL;
    *(uint8_t **)(clone + 0x58) = n;
    *(uint8_t **)(clone + 0x88) = n;
    if (w->force) clone[0x78] = 1;
    uint8_t *tc = *(uint8_t **)(tb + 0x38);
    if (tc && !w->force) {                              /* the condition, bound to dst (see mvl_clone_cond) */
        int mark = a->ncond;
        uint8_t *nc = mvl_clone_cond(a, mark + 12 < MV_XCOND ? mark + 12 : MV_XCOND, tc, n + 0x58, 0);
        if (!nc) {
            for (int k = mark; k < a->ncond; k++) HeapFree(hp, 0, a->cond[k]);
            a->ncond = mark;
            HeapFree(hp, 0, clone); HeapFree(hp, 0, timing);
            conlog("! moves: link %llx <- %llx [%d]: its condition could not be copied", (unsigned long long)w->dst, (unsigned long long)w->tmpl, w->k);
            return 0;
        }
        *(uint8_t **)(clone + 0x38) = nc;
    }
    uint8_t *th = *(uint8_t **)(clone + 0x48);
    if (mva_handle_ok(th)) InterlockedIncrement((volatile LONG *)(th + 8)); else th = NULL;
    a->clone[a->nc] = clone; a->timing[a->nc] = timing; a->th[a->nc] = th; a->ctn[a->nc] = tn; a->ck[a->nc] = w->k; a->nc++;
    return 1;
}
/* install the lines W[0..nw) (templates T) on node n as a new entry (g_mvl_lock held); returns the clones made */
static int mvl_install(uint8_t *n, uint64_t id, int nw, const struct mv_xlink *W, uint8_t *const *T, float pct) {
    uint32_t raw = *(volatile uint32_t *)(n + 0x68), cnt = raw & 0x3FFF;
    uint8_t **arr = *(uint8_t ***)(n + 0x60);
    if (!(raw & 0xFFFC000) || (cnt && !mv_ptr_ok(arr)) || cnt >= 0x3FFE - MV_XPER || g_mvl_inst_n >= MV_XINST || nw > MV_XPER) return 0;
    if (cnt && !rd_ok(arr, cnt * 8)) return 0;
    struct mv_xinst *a = &g_mvl_inst[g_mvl_inst_n];
    memset(a, 0, sizeof(*a));
    a->node = n; a->dst = id; a->seen = 1; a->oldarr = arr; a->oldraw = raw; a->pct = pct;
    a->nw = nw; memcpy(a->w, W, sizeof(W[0]) * nw); memcpy(a->tn, T, sizeof(T[0]) * nw);
    g_mvl_inst_n++;                                     /* recorded even if nothing can be cloned: no retry every pass */
    for (int q = 0; q < 2; q++) for (int j = 0; j < nw; j++) if ((W[j].k < 0) == !q) mvl_clone_one(a, n, T[j], &W[j]);      /* buttons, then copied links */
    if (!a->nc) return 0;
    uint8_t **na = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (cnt + a->nc) * 8 + 8);
    if (!na) { a->newarr = NULL; for (int k = 0; k < a->nc; k++) if (a->th[k]) mva_release(a->th[k]); a->nc = 0; return 0; }   /* (blocks leak: never seen by the game) */
    /* our clones AFTER the game's links. Tried first (2026-12-11 11:05): then no added feint worked at all, not even
     * on a block, so the game keeps something per link index; the own links must keep their places. */
    /* (Added buttons, 2027-01-01: before the game's links, with the masks below moved along; the first link that passes is taken.) */
    uint32_t fst = (uint32_t)a->first;
    memcpy(na, a->clone, fst * 8);
    if (cnt) memcpy(na + fst, arr, cnt * 8);
    memcpy(na + fst + cnt, a->clone + fst, (a->nc - fst) * 8);
    /* Per-link early-out masks: node +0x78 = array of 0x48-byte entries (4 pairs of u64 masks + 1 u64), one per
     * link, count in the low 14 bits of +0x80, built at load. The game's per-frame link walk (FUN_1412063d4) reads
     * entry k for link k and skips the link unless the agent's state bits meet each mask pair (a fast path takes
     * every link when the count is 0). Found 2026-12-11 with fh_move linkwatch: without an entry of its own, an
     * added link read past the end of this array (garbage) and was never tried in about 1 of 4 matches. So the
     * clones get entries too: the template link's own entry (same early-out conditions as the copied link), else
     * all masks set (always passes). Written before the link array, so the walk never sees more links than masks. */
    uint32_t raw80 = *(volatile uint32_t *)(n + 0x80), c80 = raw80 & 0x3FFF;
    uint8_t *a78 = *(uint8_t **)(n + 0x78);
    if (c80 && c80 == cnt && (raw80 & 0xFFFC000) && mv_ptr_ok(a78) && rd_ok(a78, (size_t)c80 * 0x48)) {
        uint8_t *n78 = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (size_t)(cnt + a->nc) * 0x48 + 8);
        if (n78) {
            memcpy(n78 + (size_t)fst * 0x48, a78, (size_t)cnt * 0x48);
            for (int j = 0; j < a->nc; j++) {
                uint8_t *e = n78 + (size_t)((uint32_t)j < fst ? j : cnt + j) * 0x48, *tn = a->ctn[j];
                if (a->ck[j] < 0) { memset(e, 0xFF, 0x40); continue; }
                uint32_t town; uint8_t **tarr = mvl_orig(tn, &town);
                uint32_t tc80 = *(uint32_t *)(tn + 0x80) & 0x3FFF;
                uint8_t *t78 = *(uint8_t **)(tn + 0x78);
                (void)tarr;
                if ((uint32_t)a->ck[j] < town && tc80 >= town && mv_ptr_ok(t78) && rd_ok(t78 + (size_t)a->ck[j] * 0x48, 0x48))
                    memcpy(e, t78 + (size_t)a->ck[j] * 0x48, 0x48);
                else memset(e, 0xFF, 0x40);
            }
            a->old78 = a78; a->oldraw80 = raw80; a->new78 = n78;
            *(uint8_t *volatile *)(n + 0x78) = n78;
            MemoryBarrier();
            *(volatile uint32_t *)(n + 0x80) = (raw80 & ~0x3FFFu) | (cnt + a->nc);
            MemoryBarrier();
        }
    } else if (c80 && c80 != cnt) conlog("! moves: link %llx: early-out masks %u for %u links, left as they are", (unsigned long long)id, c80, cnt);
    a->newarr = na;
    *(uint8_t **volatile *)(n + 0x60) = na;               /* pointer first */
    MemoryBarrier();
    *(volatile uint32_t *)(n + 0x68) = (raw & ~0x3FFFu) | (cnt + a->nc);
    return a->nc;
}

static uint64_t mvc_set_of(uint64_t move);
static int mvc_gate_src(uint64_t src, uint64_t *set);
static int mvc_move_here(uint64_t move);           /* movecopy.c: its hero is in the match, not only loaded for a move of his */
static uint64_t g_mvl_uses[MV_XLINKS]; static int g_mvl_uses_n;     /* copies that added buttons of this match go to */
static int mvk_uses(uint64_t id) { for (int i = 0; i < g_mvl_uses_n; i++) if (g_mvl_uses[i] == id) return 1; return 0; }
struct mvl_ix { uint64_t id; int j; };
static int mvl_ix_cmp(const void *a, const void *b) {
    const struct mvl_ix *x = a, *y = b;
    return x->id < y->id ? -1 : x->id > y->id ? 1 : x->j - y->j;
}
static int mvl_ix_find(const struct mvl_ix *ix, int n, uint64_t id) {    /* the first entry with id, or -1 */
    int lo = 0, hi = n;
    while (lo < hi) { int mid = (lo + hi) / 2; if (ix[mid].id < id) lo = mid + 1; else hi = mid; }
    return lo < n && ix[lo].id == id ? lo : -1;
}
static void mv_link_pass(void) {
    mvl_grave_tick();
    static struct mv_xlink want[MV_XLINKS];
    int nw;
    nw = 0;
    AcquireSRWLockShared(&g_mv_lock);
    if (g_mv_enabled || g_link_role == 2) {
        if (g_link_role == 2) { if (g_mvl_host_at) { nw = g_mvl_host_n; memcpy(want, g_mvl_host, sizeof(want[0]) * nw); } }
        else nw = mvl_own_list(want);
    }
    ReleaseSRWLockShared(&g_mv_lock);
    /* a LAN match keeps the links it started with (every PC must fight with the same moves) */
    int same = nw == g_mvl_cur_n && !memcmp(want, g_mvl_cur, sizeof(want[0]) * nw);
    if (!same && mv_lan_active() && mods_in_match()) { nw = g_mvl_cur_n; memcpy(want, g_mvl_cur, sizeof(want[0]) * nw); }
    memcpy(g_mvl_cur, want, sizeof(want[0]) * nw); g_mvl_cur_n = nw;
    if (!nw) g_mvl_uses_n = 0;
    if (!nw && !g_mvl_inst_n) return;
    int changed = 0;
    static uint64_t gs[MV_XLINKS]; static uint8_t gk[MV_XLINKS];
    for (int j = 0; j < nw; j++) gk[j] = (uint8_t)mvc_gate_src(want[j].tmpl, &gs[j]);
    AcquireSRWLockShared(&g_mv_set_lock);
    AcquireSRWLockExclusive(&g_mvl_lock);
    /* the lines by dst and by template (id, then line order), so each loaded node needs one binary search */
    static struct mvl_ix bydst[MV_XLINKS], bytm[MV_XLINKS];
    uint8_t *tnode[MV_XLINKS]; uint8_t here[MV_XLINKS] = { 0 };
    for (int j = 0; j < nw; j++) { bydst[j].id = want[j].dst; bydst[j].j = j; bytm[j].id = want[j].tmpl; bytm[j].j = j; tnode[j] = NULL; }
    qsort(bydst, nw, sizeof(bydst[0]), mvl_ix_cmp);
    qsort(bytm, nw, sizeof(bytm[0]), mvl_ix_cmp);
    if (nw)
        for (unsigned h = 0; h < g_mvs_n; h++) {         /* templates: the first loaded copy (NULL: not loaded, the line waits) */
            uint8_t *n = g_mv_nodes[g_mvs[h]];
            if (!n || n == MV_TOMB || *(uint8_t **)n != g_game_base + MV_RVA_NODE_VT) continue;
            uint64_t id = *(uint64_t *)(n + 0x18);
            if ((mvl_ix_find(bytm, nw, id) >= 0 || mvl_ix_find(bydst, nw, id) >= 0) && !mv_ready(n)) { g_mv_dirty = 1; continue; }      /* still being set up: next pass */
            for (int f = mvl_ix_find(bytm, nw, id); f >= 0 && f < nw && bytm[f].id == id; f++)
                if (!tnode[bytm[f].j] && (want[bytm[f].j].k >= 0 || mva_handle_ok(*(uint8_t **)(n + 0x318)))) tnode[bytm[f].j] = n;
            for (int f = mvl_ix_find(bydst, nw, id); f >= 0 && f < nw && bydst[f].id == id; f++) here[bydst[f].j] = 1;
        }
    int gt[MV_XLINKS] = { 0 };                     /* LAN: from when on (movegate.c) */
    for (int j = 0; j < nw; j++) if (here[j] && gk[j]) gt[j] = mvg_want(mvc_set_of(want[j].dst) ^ (want[j].k < 0 ? 0 : MVG_LINKS), gs[j] ^ (want[j].k < 0 ? 0 : MVG_LINKS), tnode[j] && gk[j] == 1, 0);
    for (int i = 0; i < g_mvl_inst_n; i++) g_mvl_inst[i].seen = 0;
    if (nw)
        for (unsigned h = 0; h < g_mvs_n; h++) {
            uint8_t *n = g_mv_nodes[g_mvs[h]];
            if (!n || n == MV_TOMB || *(uint8_t **)n != g_game_base + MV_RVA_NODE_VT) continue;
            uint64_t id = *(uint64_t *)(n + 0x18);
            int f = mvl_ix_find(bydst, nw, id);
            if (f < 0 || !mv_ready(n)) continue;
            struct mv_xlink W[MV_XPER]; uint8_t *T[MV_XPER]; int c = 0;
            for (; f < nw && bydst[f].id == id && c < MV_XPER; f++) {
                int j = bydst[f].j;
                if (tnode[j] && mvg_open_now(gt[j])) { W[c] = want[j]; T[c] = want[j].tmpl == id ? n : tnode[j]; c++; }
            }
            if (!c) continue;                           /* nothing for this node: its entry (if any) is restored below */
            float pct = mvl_speed_of(id);
            int i = 0;
            while (i < g_mvl_inst_n && g_mvl_inst[i].node != n) i++;
            if (i < g_mvl_inst_n) {
                struct mv_xinst *a = &g_mvl_inst[i];
                if (a->nw == c && a->pct == pct && !memcmp(a->w, W, sizeof(W[0]) * c) && !memcmp(a->tn, T, sizeof(T[0]) * c)) { a->seen = 1; continue; }
                mvl_restore_at(i); changed++;            /* its lines or its speed changed: anew */
            }
            if (mvl_install(n, id, c, W, T, pct)) changed++;
        }
    for (int i = 0; i < g_mvl_inst_n; i++) if (!g_mvl_inst[i].seen) { mvl_restore_at(i); i--; changed++; }
    int inst = 0;
    for (int i = 0; i < g_mvl_inst_n; i++) inst += g_mvl_inst[i].nc;
    ReleaseSRWLockExclusive(&g_mvl_lock);
    ReleaseSRWLockShared(&g_mv_set_lock);
    uint64_t miss[MV_XLINKS]; int nm = 0, uses = 0;            /* an added button's move from a hero who isn't here: loaded; a private copy: made (movecopy.c) */
    for (int j = 0; j < nw; j++) {
        if (want[j].k >= 0 || !here[j] || !mvc_move_here(want[j].dst)) continue;
        if (MVC_IS(want[j].tmpl)) g_mvl_uses[uses++] = want[j].tmpl; else if (!tnode[j]) miss[nm++] = want[j].tmpl;
    }
    if (uses != g_mvl_uses_n) { g_mvl_uses_n = uses; g_mv_dirty = 1; }
    if (nm) mva_load_heroes(miss, nm);
    if (changed) conlog("~ moves: %d added link(s) wanted, %d installed (%d change(s))", nw, inst, changed);
}

/* fh_move links <move>: a loaded move's links (k, target, window, condition) */
static void mv_link_list(void *console, uint64_t id) {
    char msg[260];
    AcquireSRWLockShared(&g_mv_set_lock);
    uint8_t *n = mv_loaded_node(id);
    if (!n) { ReleaseSRWLockShared(&g_mv_set_lock); console_print(console, "fh_move links: that move is not loaded"); return; }
    uint8_t **live = *(uint8_t ***)(n + 0x60), **arr;
    uint32_t all = *(uint32_t *)(n + 0x68) & 0x3FFF, cnt = mvl_own_links(n, &arr);
    uint32_t added = all > cnt ? all - cnt : 0, fst = 0;
    AcquireSRWLockShared(&g_mvl_lock);
    for (int i = 0; i < g_mvl_inst_n; i++) if (g_mvl_inst[i].node == n && g_mvl_inst[i].newarr) fst = (uint32_t)g_mvl_inst[i].first;
    ReleaseSRWLockShared(&g_mvl_lock);
    snprintf(msg, sizeof(msg), "fh_move links %llx (%s): %u link(s) + %u added, length %d", (unsigned long long)id, mvdb_name(id), cnt, added, *(int32_t *)(n + 0x2F0));
    console_print(console, msg);
    for (uint32_t j = 0; j < cnt + added && j < 64; j++) {
        uint32_t k = j < cnt ? j : j - cnt;
        uint8_t **src = j < cnt ? arr : live + (k < fst ? 0 : cnt);      /* (added buttons come before the game's links, copied ones after) */
        if (!mv_ptr_ok(src) || !rd_ok(src + k, 8)) break;
        uint8_t *b = src[k];
        if (!mv_class_is(b, MV_HDR_BRANCHING)) continue;
        uint8_t *t = *(uint8_t **)(b + 0x80), *tgt = *(uint8_t **)(b + 0x50);
        uint64_t tid = mv_ptr_ok(tgt) && rd_ok(tgt + 0x18, 8) ? *(uint64_t *)(tgt + 0x18) : 0;
        const char *tn = tid ? mvdb_name(tid) : "";
        snprintf(msg, sizeof(msg), "  [%s%u] -> %llx %s  window %s %d-%d  condition %s", j < cnt ? "" : "added ", k, (unsigned long long)tid, tn,
                 mv_class_is(t, MV_HDR_BR_TIMING) ? (*(int32_t *)(t + 8) == 1 ? "end" : "frames") : "none",
                 mv_class_is(t, MV_HDR_BR_TIMING) ? *(int32_t *)(t + 0xC) : 0, mv_class_is(t, MV_HDR_BR_TIMING) ? *(int32_t *)(t + 0x10) : 0,
                 *(void **)(b + 0x38) ? "yes" : "none");
        console_print(console, msg);
    }
    ReleaseSRWLockShared(&g_mv_set_lock);
}

/* ---- LAN: FHU1|MOVELINK|<hash>|<part>|<parts>|<dst>,<template>,<k>,<force>,<start>,<end>|... (24 lines a part: under
 * 1000 bytes). The client collects all parts of one hash, then sorts the lines (dst, template, k) so the order never
 * depends on the arrival order (the pass compares a node's lines in order: a new order would reinstall them). */
static int mvl_line_cmp(const void *a, const void *b) {
    const struct mv_xlink *x = a, *y = b;
    if (x->dst != y->dst) return x->dst < y->dst ? -1 : 1;
    if (x->tmpl != y->tmpl) return x->tmpl < y->tmpl ? -1 : 1;
    return x->k - y->k;
}
static void link_send_movelinks(void) {
    static struct mv_xlink L[MV_XLINKS]; int n = 0;
    if (g_mv_enabled) {
        AcquireSRWLockShared(&g_mv_lock);
        n = mvl_own_list(L);
        ReleaseSRWLockShared(&g_mv_lock);
    }
    qsort(L, n, sizeof(L[0]), mvl_line_cmp);
    uint32_t hsh = 2166136261u;
    for (int i = 0; i < n; i++) { const uint8_t *p = (const uint8_t *)&L[i]; for (size_t b = 0; b < sizeof(L[i]); b++) hsh = (hsh ^ p[b]) * 16777619u; }
    hsh ^= (uint32_t)n;
    int per = 24, parts = n ? (n + per - 1) / per : 1;
    for (int p = 0; p < parts; p++) {
        char m[1400];
        int k = snprintf(m, sizeof(m), "FHU1|MOVELINK|%08x|%d|%d", hsh, p, parts);
        for (int i = p * per; i < n && i < (p + 1) * per && k < (int)sizeof(m) - 64; i++)
            k += snprintf(m + k, sizeof(m) - k, "|%llx,%llx,%d,%d,%d,%d", (unsigned long long)L[i].dst, (unsigned long long)L[i].tmpl,
                          L[i].k, L[i].force, L[i].start, L[i].end);
        if (k > (int)sizeof(m) - 1) k = (int)sizeof(m) - 1;
        link_send_all(m, k);
    }
}
static void moves_movelink_link_recv(const char *t, uint32_t ip) {
    if (g_link_role != 2) return;
    static uint32_t cur_hash;
    static int parts_n, got_n;
    static uint64_t have;
    static struct mv_xlink got[MV_XLINKS];
    unsigned hsh; int part, parts, used = 0;
    if (sscanf(t, "%8x|%d|%d%n", &hsh, &part, &parts, &used) < 3 || parts < 1 || parts > 60 || part < 0 || part >= parts) return;
    if (hsh != cur_hash || parts != parts_n) { cur_hash = hsh; parts_n = parts; have = 0; got_n = 0; }
    if (have & (1ull << part)) return;
    const char *p = t + used;
    while (*p == '|') {
        p++;
        unsigned long long d, tm; int k, f, a, b, u = 0;
        if (sscanf(p, "%llx,%llx,%d,%d,%d,%d%n", &d, &tm, &k, &f, &a, &b, &u) < 6) break;
        if (d && tm && k >= -MVL_BUTTONS && k < 64) { struct mv_xlink x = { d, tm, k, f ? 1 : 0, a, b }; mvl_put(got, &got_n, &x); }
        p += u;
        while (*p && *p != '|') p++;
    }
    have |= 1ull << part;
    if (have != (1ull << parts) - 1) return;
    qsort(got, got_n, sizeof(got[0]), mvl_line_cmp);
    static uint32_t applied = 1;
    AcquireSRWLockExclusive(&g_mv_lock);
    memcpy(g_mvl_host, got, sizeof(got[0]) * got_n); g_mvl_host_n = got_n; g_mvl_host_at = GetTickCount64();
    ReleaseSRWLockExclusive(&g_mv_lock);
    if (applied != hsh) {
        applied = hsh; g_mv_dirty = 1;
        conlog("~ link: added links from the host %u.%u.%u.%u: %d", ip >> 24, (ip >> 16) & 0xFF, (ip >> 8) & 0xFF, ip & 0xFF, got_n);
    }
    have = 0;                                 /* collect the next copy fresh */
}

/* ---- mods (API version 4): move_link / move_unlink / move_links / move_add_feint(s) ------------------------------
 * The feint rule is OfflineTool's Feint box (tools/offlinetool/MovesPage.cs FeintTemplate): an attack of a hero (attack ability,
 * a length, no feint of its own; not a guardbreak or throw) gets a copy of the feint link of the hero's move on the
 * same side: Attack_<side>H_Strike, else the hero's move on that side with a feint (openers and base moves before
 * chains, finishers, dodge and zone attacks, then the shortest name), then the same for the top, then any. Side =
 * "_<L|R|T><L|H>_" in the name, else top. Only loaded moves (their hero in the game now) are looked at. */
struct mvl_nix { uint64_t id; uint8_t *n; };
#define MV_NIX 32768
static struct mvl_nix g_mvl_nix[MV_NIX];
static int g_mvl_nix_n;
static int mvl_nix_cmp(const void *a, const void *b) {
    const struct mvl_nix *x = a, *y = b;
    if (x->id != y->id) return x->id < y->id ? -1 : 1;
    return x->n < y->n ? -1 : x->n > y->n;
}
/* every loaded node, sorted by id (g_mv_set_lock held) */
static void mvl_index_loaded(void) {
    g_mvl_nix_n = 0;
    for (unsigned h = 0; h < MV_SET && g_mvl_nix_n < MV_NIX; h++) {
        uint8_t *n = g_mv_nodes[h];
        if (!n || n == MV_TOMB || *(uint8_t **)n != g_game_base + MV_RVA_NODE_VT) continue;
        g_mvl_nix[g_mvl_nix_n].id = *(uint64_t *)(n + 0x18); g_mvl_nix[g_mvl_nix_n].n = n; g_mvl_nix_n++;
    }
    qsort(g_mvl_nix, g_mvl_nix_n, sizeof(g_mvl_nix[0]), mvl_nix_cmp);
}
static uint8_t *mvl_nix_find(uint64_t id) {
    int lo = 0, hi = g_mvl_nix_n;
    while (lo < hi) { int mid = (lo + hi) / 2; if (g_mvl_nix[mid].id < id) lo = mid + 1; else hi = mid; }
    return lo < g_mvl_nix_n && g_mvl_nix[lo].id == id ? g_mvl_nix[lo].n : NULL;
}
/* a node's own links (not the added ones; g_mvl_lock held) */
static uint8_t **mvl_orig(uint8_t *n, uint32_t *cnt) {
    for (int i = 0; i < g_mvl_inst_n; i++)
        if (g_mvl_inst[i].node == n && g_mvl_inst[i].newarr) { *cnt = g_mvl_inst[i].oldraw & 0x3FFF; return g_mvl_inst[i].oldarr; }
    *cnt = *(uint32_t *)(n + 0x68) & 0x3FFF;
    return *(uint8_t ***)(n + 0x60);
}
/* the move id a link goes to (0 = none or not a move); *timed = it has a window (timing type != 0) */
static uint64_t mvl_link_target(uint8_t *b, int *timed) {
    *timed = 0;
    if (!mv_class_is(b, MV_HDR_BRANCHING) || !rd_ok(b, 0x98)) return 0;
    uint8_t *t = *(uint8_t **)(b + 0x80), *tg = *(uint8_t **)(b + 0x50);
    *timed = mv_class_is(t, MV_HDR_BR_TIMING) && *(int32_t *)(t + 8) != 0;
    return mv_ptr_ok(tg) && rd_ok(tg + 0x18, 8) && *(uint8_t **)tg == g_game_base + MV_RVA_NODE_VT ? *(uint64_t *)(tg + 0x18) : 0;
}
static int mvl_ends(const char *s, const char *t) { size_t a = strlen(s), b = strlen(t); return a >= b && !_stricmp(s + a - b, t); }
static int mvl_has(const char *s, const char *t) { size_t n = strlen(t); for (; *s; s++) if (!_strnicmp(s, t, n)) return 1; return 0; }
/* the index of a node's own feint link (a timed link to a *_Feint move), -1 = none */
static int mvl_feint_k(uint8_t *n) {
    uint32_t cnt; uint8_t **arr = mvl_orig(n, &cnt);
    if (!cnt || cnt > 64 || !mv_ptr_ok(arr) || !rd_ok(arr, cnt * 8)) return -1;
    for (uint32_t k = 0; k < cnt; k++) {
        int timed; uint64_t tid = mvl_link_target(arr[k], &timed);
        if (tid && timed && mvl_ends(mvdb_name(tid), "_Feint")) return (int)k;
    }
    return -1;
}
static char mvl_side(const char *s) {
    for (const char *p = strchr(s, '_'); p; p = strchr(p + 1, '_'))
        if ((p[1] == 'L' || p[1] == 'R' || p[1] == 'T') && (p[2] == 'L' || p[2] == 'H') && p[3] == '_') return p[1];
    return 'T';
}
static int mvl_rank(const char *s) {
    return (mvl_has(s, "chain") || mvl_has(s, "finisher") || mvl_has(s, "dodge") || mvl_has(s, "zone") ? 1000 : 0) + (int)strlen(s);
}
/* the feint line for dst (index built, both locks held); 1 = *out set */
static int mvl_feint_for(uint64_t dst, struct mv_xlink *out) {
    struct mvdb_move *dm = mvdb_find(dst);
    const char *name = mvdb_name(dst), *hero = mvdb_hero_of(dst);
    if (!dm || !dm->ab || !*name || !*hero || mvl_ends(name, "_Feint") || mvl_has(name, "guardbreak") || mvl_has(name, "throw") || mvl_has(name, "grab")) return 0;
    uint8_t *dn = mvl_nix_find(dst);
    if (!dn || *(int32_t *)(dn + 0x2F0) <= 0 || mvl_feint_k(dn) >= 0) return 0;
    static uint64_t ids[4096];
    int c = mvdb_moves_of(hero, 0, ids, 4096);
    if (c > 4096) c = 4096;
    char want[2] = { mvl_side(name), 'T' };
    for (int pass = 0; pass < 3; pass++) {
        char pat[8] = "_xH_", exact[24];
        if (pass < 2) { pat[1] = want[pass]; snprintf(exact, sizeof(exact), "Attack_%cH_Strike", want[pass]); }
        uint64_t best = 0; int bk = -1, br = 0; const char *bn = NULL;
        for (int i = 0; i < c; i++) {
            if (ids[i] == dst) continue;
            const char *tn = mvdb_name(ids[i]);
            if (pass < 2 && !strstr(tn, pat)) continue;
            uint8_t *t = mvl_nix_find(ids[i]);
            int k = t ? mvl_feint_k(t) : -1;
            if (k < 0) continue;
            int r = pass < 2 && !strcmp(tn, exact) ? -1 : mvl_rank(tn);
            if (!best || r < br || (r == br && strcmp(tn, bn) < 0)) { best = ids[i]; bk = k; br = r; bn = tn; }
        }
        if (best) { struct mv_xlink x = { dst, best, bk, 0, -1, -1 }; *out = x; return 1; }
    }
    return 0;
}
/* adds lines to the mods' list if the merged list stays within MV_XLINKS; returns how many were added or kept */
static int mvl_mod_add(const struct mv_xlink *L, int n) {
    static struct mv_xlink all[MV_XLINKS];
    int done = 0;
    AcquireSRWLockExclusive(&g_mv_lock);
    for (int i = 0; i < n; i++) {
        int m = mvl_own_list(all);
        if (!mvl_put(all, &m, &L[i])) break;                 /* the merged list would be too long */
        if (!mvl_put(g_mvl_mod, &g_mvl_mod_n, &L[i])) break;
        done++;
    }
    ReleaseSRWLockExclusive(&g_mv_lock);
    if (done) g_mv_dirty = 1;
    return done;
}
static int mv_mod_link(uint64_t dst, uint64_t tmpl, int k, int start, int end) {
    if (!dst || !tmpl || k < 0 || k > 63 || g_link_role == 2) return 0;
    if (start < 0 && end < 0) start = end = -1;
    else if (start < 0 || end < start) return 0;
    struct mv_xlink x = { dst, tmpl, k, 0, start, end };
    return mvl_mod_add(&x, 1);
}
static int mv_mod_unlink(uint64_t dst, uint64_t tmpl, int k) {
    if (!dst || g_link_role == 2) return 0;
    AcquireSRWLockExclusive(&g_mv_lock);
    int r = mvl_del(g_mvl_mod, &g_mvl_mod_n, dst, tmpl, k);
    ReleaseSRWLockExclusive(&g_mv_lock);
    if (r) g_mv_dirty = 1;
    return 1;
}
/* a loaded move's own links: the move ids they go to (0 = not a move), in the game's order; -1 = not loaded */
static int mv_mod_links(uint64_t id, uint64_t *targets, int max) {
    int r = -1;
    AcquireSRWLockShared(&g_mv_set_lock);
    AcquireSRWLockShared(&g_mvl_lock);
    uint8_t *n = mv_loaded_node(id);
    if (n) {
        uint32_t cnt; uint8_t **arr = mvl_orig(n, &cnt);
        r = 0;
        if (cnt && cnt <= 64 && mv_ptr_ok(arr) && rd_ok(arr, cnt * 8))
            for (uint32_t k = 0; k < cnt; k++) { int timed; uint64_t t = mvl_link_target(arr[k], &timed); if (targets && r < max) targets[r] = t; r++; }
    }
    ReleaseSRWLockShared(&g_mvl_lock);
    ReleaseSRWLockShared(&g_mv_set_lock);
    return r;
}
/* dst != 0: that move; else every attack of hero. Returns how many got a feint (or had one added by a mod already) */
static int mvl_mod_feints(uint64_t dst, const char *hero) {
    if (g_link_role == 2 || !mvdb_ready()) return 0;
    static struct mv_xlink L[MV_XLINKS];
    int n = 0;
    AcquireSRWLockShared(&g_mv_set_lock);
    AcquireSRWLockShared(&g_mvl_lock);
    mvl_index_loaded();
    if (dst) n = mvl_feint_for(dst, &L[0]);
    else {
        static uint64_t ids[4096];
        int c = mvdb_moves_of(hero, 1, ids, 4096);
        for (int i = 0; i < c && i < 4096 && n < MV_XLINKS; i++) n += mvl_feint_for(ids[i], &L[n]);
    }
    ReleaseSRWLockShared(&g_mvl_lock);
    ReleaseSRWLockShared(&g_mv_set_lock);
    return n ? mvl_mod_add(L, n) : 0;
}
static int mv_mod_add_feint(uint64_t id) { return id ? mvl_mod_feints(id, NULL) : 0; }
static int mv_mod_add_feints(const char *hero) { return hero && *hero ? mvl_mod_feints(0, hero) : 0; }

/* The game's node copy (MoveNodeClone FUN_14144EDA8, hooked in moves.c) copies +0x318 with a reference
 * (FUN_14078386c) and the links deeply (each branch's vtable +0x20): a move copied while it has an animation copy or
 * added links keeps them as its own (game-owned, nothing dangles) until the copy is unloaded, and undoing them does
 * not reach it. Seen so far: one shared copy per move, no copies made in a match; this warns if it ever happens. */
static void mv_clone_check(uint8_t *src) {
    if (!src || (!g_mva_inst_n && !g_mvl_inst_n)) return;
    int anim = 0, link = 0;
    AcquireSRWLockShared(&g_mva_lock);
    for (int i = 0; i < g_mva_inst_n; i++) if (g_mva_inst[i].node == src) anim = 1;
    ReleaseSRWLockShared(&g_mva_lock);
    AcquireSRWLockShared(&g_mvl_lock);
    for (int i = 0; i < g_mvl_inst_n; i++) if (g_mvl_inst[i].node == src && g_mvl_inst[i].newarr) link = 1;
    ReleaseSRWLockShared(&g_mvl_lock);
    static volatile LONG warned;
    if ((anim || link) && InterlockedIncrement(&warned) <= 5) {
        uint64_t id = rd_ok(src + 0x18, 8) ? *(uint64_t *)(src + 0x18) : 0;
        conlog("! moves: the game copied move %llx (%s) while it had %s%s%s: the copy keeps it until it is unloaded",
               (unsigned long long)id, mvdb_name(id), anim ? "an animation copy" : "", anim && link ? " and " : "", link ? "added links" : "");
    }
}

/* ---- fh_move linkwatch <move> | off (developer, 2026-12-11): which links of one move the game checks while it plays.
 * Hook on DecisionClipBranching_vf22 (FUN_14121615c, "can this link be taken now": window, then condition), the
 * check every link loop calls. Counts per link object of that move (owner +0x88 = the node) how often it was
 * checked and how often it passed, and the first callers (return addresses). For the open problem: in some
 * matches a link added during the match is never taken (research/findings/adding_links.md). */
typedef uint8_t (*pfn_brcheck)(uint8_t *br, void *ctx);
static pfn_brcheck orig_BrCheck;
static volatile LONG g_lw_hooked;
static uint8_t *volatile g_lw_node;
static struct { uint8_t *br; volatile LONG n, yes, n21, n13; } g_lw[16];
static void *volatile g_lw_ret[8], *volatile g_lw_ret21[8], *volatile g_lw_ret13[8];
/* vf21 (FUN_141215fe8, "next time this link can be taken", calls vf22): who asks for which links */
typedef uint32_t (*pfn_brnext)(uint8_t *br, void *p2, void *p3);
static pfn_brnext orig_BrNext;
static void lw_slot_ret(void *volatile *tab, void *ra) {
    for (int i = 0; i < 8; i++) {
        if (tab[i] == ra) break;
        if (!tab[i] && InterlockedCompareExchangePointer(&tab[i], ra, NULL) == NULL) break;
    }
}
static int lw_slot(uint8_t *br) {
    for (int i = 0; i < 16; i++) {
        if (g_lw[i].br == br) return i;
        if (!g_lw[i].br) {
            InterlockedCompareExchangePointer((void *volatile *)&g_lw[i].br, br, NULL);
            if (g_lw[i].br == br) return i;
        }
    }
    return -1;
}
/* vf13 of every branch class (FUN_141202ab0, "try to take this link": vf21, then the move change): its caller walks
 * the links of the playing move */
typedef uint8_t (*pfn_brtake)(uint8_t *br, void *p2, void *p3);
static pfn_brtake orig_BrTake;
static uint8_t hook_BrTake(uint8_t *br, void *p2, void *p3) {
    uint8_t *nd = g_lw_node;
    if (nd && *(uint8_t **)(br + 0x88) == nd) {
        int i = lw_slot(br);
        if (i >= 0) InterlockedIncrement(&g_lw[i].n13);
        lw_slot_ret(g_lw_ret13, __builtin_return_address(0));
    }
    return orig_BrTake(br, p2, p3);
}
static uint32_t hook_BrNext(uint8_t *br, void *p2, void *p3) {
    uint8_t *nd = g_lw_node;
    if (nd && *(uint8_t **)(br + 0x88) == nd) {
        int i = lw_slot(br);
        if (i >= 0) InterlockedIncrement(&g_lw[i].n21);
        lw_slot_ret(g_lw_ret21, __builtin_return_address(0));
    }
    return orig_BrNext(br, p2, p3);
}
static uint8_t hook_BrCheck(uint8_t *br, void *ctx) {
    uint8_t r = orig_BrCheck(br, ctx);
    uint8_t *nd = g_lw_node;
    if (nd && *(uint8_t **)(br + 0x88) == nd) {
        int i = lw_slot(br);
        if (i >= 0) { InterlockedIncrement(&g_lw[i].n); if (r) InterlockedIncrement(&g_lw[i].yes); }
        lw_slot_ret(g_lw_ret, __builtin_return_address(0));
    }
    return r;
}
static void mv_linkwatch(void *console, const char *arg) {
    char m[240];
    if (!g_lw_hooked) {
        static const uint8_t e[10] = { 0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10 };
        g_lw_hooked = 1;
        orig_BrCheck = (pfn_brcheck)install_detour_to((void **)&orig_BrCheck, g_game_base + 0x0121615C, e, sizeof(e), (void *)hook_BrCheck, "LinkCheck");
        static const uint8_t e21[15] = { 0x48, 0x8b, 0xc4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x70, 0x10, 0x48, 0x89, 0x78, 0x18 };
        orig_BrNext = (pfn_brnext)install_detour_to((void **)&orig_BrNext, g_game_base + 0x01215FE8, e21, sizeof(e21), (void *)hook_BrNext, "LinkNextTime");
        static const uint8_t e13[15] = { 0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x6c, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18 };
        orig_BrTake = (pfn_brtake)install_detour_to((void **)&orig_BrTake, g_game_base + 0x01202AB0, e13, sizeof(e13), (void *)hook_BrTake, "LinkTry");
    }
    if (!orig_BrCheck) { console_print(console, "fh_move linkwatch: hook not installed (unexpected game code)"); return; }
    while (arg && *arg == ' ') arg++;
    if (!arg || !*arg || !_stricmp(arg, "show")) {
        uint8_t *nd = g_lw_node;
        if (!nd) { console_print(console, "fh_move linkwatch <move id> | show | 0"); return; }
        uint32_t cnt = *(uint32_t *)(nd + 0x68) & 0x3FFF;
        uint8_t **arr = *(uint8_t ***)(nd + 0x60), **own;
        uint32_t oc = mvl_own_links(nd, &own);
        snprintf(m, sizeof(m), "linkwatch %llx: array %p count %u (own array %p, %u)", (unsigned long long)*(uint64_t *)(nd + 0x18), (void *)arr, cnt, (void *)own, oc);
        console_print(console, m); conlog("~ %s", m);
        for (uint32_t k = 0; k < cnt && k < 16 && mv_ptr_ok(arr); k++) {
            long n = 0, y = 0, n21 = 0, n13 = 0;
            for (int i = 0; i < 16; i++) if (g_lw[i].br == arr[k]) { n = g_lw[i].n; y = g_lw[i].yes; n21 = g_lw[i].n21; n13 = g_lw[i].n13; }
            snprintf(m, sizeof(m), "  [%u]%s %p -> %llx: tried %ld, next-time %ld, checked %ld, passed %ld", k, k >= oc ? " added" : "", (void *)arr[k],
                     (unsigned long long)mvl_link_target(arr[k], &(int){0}), n13, n21, n, y);
            console_print(console, m); conlog("~ %s", m);
        }
        for (int i = 0; i < 16 && g_lw[i].br; i++) {
            int inarr = 0;
            for (uint32_t k = 0; k < cnt && mv_ptr_ok(arr); k++) if (arr[k] == g_lw[i].br) inarr = 1;
            if (inarr) continue;
            snprintf(m, sizeof(m), "  NOT IN THE ARRAY: %p checked %ld, passed %ld", (void *)g_lw[i].br, (long)g_lw[i].n, (long)g_lw[i].yes);
            console_print(console, m); conlog("~ %s", m);
        }
        for (int i = 0; i < 8 && g_lw_ret[i]; i++) {
            snprintf(m, sizeof(m), "  check called from rva %llx", (unsigned long long)((uint8_t *)g_lw_ret[i] - g_game_base));
            console_print(console, m); conlog("~ %s", m);
        }
        for (int i = 0; i < 8 && g_lw_ret13[i]; i++) {
            snprintf(m, sizeof(m), "  try called from rva %llx", (unsigned long long)((uint8_t *)g_lw_ret13[i] - g_game_base));
            console_print(console, m); conlog("~ %s", m);
        }
        for (int i = 0; i < 8 && g_lw_ret21[i]; i++) {
            snprintf(m, sizeof(m), "  next-time called from rva %llx", (unsigned long long)((uint8_t *)g_lw_ret21[i] - g_game_base));
            console_print(console, m); conlog("~ %s", m);
        }
        return;
    }
    if (fh_is_off(arg)) { g_lw_node = NULL; console_print(console, "fh_move linkwatch: off"); return; }
    uint64_t id = _strtoui64(arg, NULL, 16);
    AcquireSRWLockShared(&g_mv_set_lock);
    uint8_t *nd = id ? mv_loaded_node(id) : NULL;
    ReleaseSRWLockShared(&g_mv_set_lock);
    if (!nd) { console_print(console, "fh_move linkwatch: that move is not loaded"); return; }
    g_lw_node = NULL;
    MemoryBarrier();
    memset((void *)g_lw, 0, sizeof(g_lw));
    memset((void *)g_lw_ret, 0, sizeof(g_lw_ret));
    memset((void *)g_lw_ret21, 0, sizeof(g_lw_ret21));
    memset((void *)g_lw_ret13, 0, sizeof(g_lw_ret13));
    MemoryBarrier();
    g_lw_node = nd;
    snprintf(m, sizeof(m), "fh_move linkwatch: %llx (%s) node %p", (unsigned long long)id, mvdb_name(id), (void *)nd);
    console_print(console, m); conlog("~ %s", m);
}
