/* ---- private copies of moves (2027-01-01; research/findings/move_copies.md) ------------------------------------------
 * Included from moves.c after movereplace.c. "copy <new id> <src move id> [chain <move id>] [react]" (movesets files, fh_move
 * copy) makes a move object of its own from a loaded one: same movement, hit, windows, links. "replace <dst> <new id>" plays
 * it in the place of dst, "move <new id> speed 120" changes only the copy. Its attack ability is the src's until something
 * asks for values of its own: "ability <new id with a in front> damage 40". Without a copy ("replace <dst> <src>") the src
 * move itself runs, so a changed value is changed for both heroes.
 *
 * Ids: c, 7 digits, 34 bits. The last 34 bits are the move it stands for (the tools use dst's id; custom moves a number from
 * 3f0000000 on), the 26 bits before are 0 for the copy itself and the src's recovery's last 26 bits for its recoveries.
 * Recoveries (after a hit, a block, a miss; the feint) belong to the move: each copy brings its own copies of them, and they are
 * taken instead of the src's while the fighter is in one of the copies (mvc_route). "chain <dst>": they go on with
 * the links of dst's recovery with the same outcome, windows scaled to their length; else with the src's (his chains).
 *
 * Made the way the game copies objects: DuplicationBegin, the object's vtable slot 4 (clone), DuplicationEnd (it turns
 * pointers inside the copy to the copy's own parts), then the node's setup (slot 13) with the src's graph as its parent.
 * The setup also puts the node into the graph's list of nodes (+0x80) and takes its place there as its number (+0x24):
 * taken out again, the copy has the src's number. The early-out masks (+0x78, made by slot 14 from the graph's context)
 * are the src's. The copy is registered under its id, so that it is the same on every PC of a LAN match.
 * The src is put back to the game's own values for the moment of the copy; the same pass writes its changes again.
 * A copy lives until its line goes, its src is destroyed or changes (another match); then it is only put aside (a fighter
 * may still be in it) and deleted after the match.
 *
 * "react": while the fighter is in one of the other hero's moves, a hit may also start what only that hero has for it (Black
 * Prior's flip). The game asks the fighter's own root set for interruptions (FUN_14142d1f4); for such a copy the src
 * hero's set is asked first, and its answer is taken if the fighter's own hero has nothing of that name. Nothing is kept
 * per fighter (the move he is in says it all), so a LAN match that goes back a few steps gives the same.
 *
 * "moveset <root set> <other root set>": every fighter with the first set makes his decisions from the other one.
 * "replace <dst> <src> for <root set>": only in the hands of fighters with that set (a single changed move of a moveset taken
 * over whole, without changing it for the hero it belongs to).
 * LAN: the host's lines go to the clients (FHU1|MOVECOPY). */
#define MV_COPIES 256
#define MV_COPY_TAG 0xC000000000000000ull      /* ids of copies; their abilities: 0xA... */
#define MV_ABIL_TAG 0xA000000000000000ull
#define MVC_ABIL(id) (((id) & 0x0FFFFFFFFFFFFFFFull) | MV_ABIL_TAG)
#define MVC_RVA_DUP_BEGIN 0x007834E0
#define MVC_RVA_DUP_END   0x00783588
#define MVC_RVA_ID_SET    0x0076B5A4           /* (id manager, object, id, 0, 0) */
#define MVC_RVA_ID_CLEAR  0x0076B3F8           /* (id manager, object) */
#define MVC_RVA_IDMGR     0x042BB870           /* pointer */
#define MVC_RVA_HANDLE_OF 0x0076C6E8           /* (handle manager, object): its handle, +0x8 counted up */
#define MVC_RVA_MASKS     0x012051BC           /* (list, count): the list of early-out masks gets that size */
#define MVC_RVA_LIST_SIZE 0x003177E4           /* (list of owned objects, count) */
#define MVC_RVA_HISTORY   0x00BFD33C           /* (ring, now, slot): a state of the fighter */
#define MVC_RVA_INTERRUPT 0x0142D1F4
#define MVC_RVA_PATH_INIT 0x01422334
#define MVC_RVA_PATH_FREE 0x002F6FA4
#define MVC_RVA_PATH_LAST 0x012087A4           /* (path, kind, 0): the last node of that kind; 5 = a move */
#define MVC_VT_ROOTLINK   0x033B3290           /* DecisionRootLinkNode */
#define MVC_RVA_DELETE    0x002FB3D8           /* (object, line, file) */
#define MVC_MOVE(id) ((id) & 0x3FFFFFFFFull)      /* the move it stands for */
#define MVC_SUB(id) (((id) >> 34) & 0x3FFFFFF)     /* 0 = the copy itself, else a recovery */
#define MVC_SUB_ID(main, rec) ((main) | (((rec) & 0x3FFFFFFull) << 34))
#define MVC_REACT 1
#define MVC_KIND_COPY 0
#define MVC_KIND_SET  1                         /* moveset <id> <src>: root sets */
#define MVC_KIND_FOR  2                         /* replace <id> <src> for <own> */
#define MVC_KIND_VOICE 3                        /* voice <id> other|shout|off: src 1-3 (movevoice.c) */
struct mv_copy { uint64_t id, src, own; uint32_t flags, kind; };    /* own: the move whose chains it goes on with (0 = the src's) */
static struct mv_copy g_mvc_own[MV_COPIES], g_mvc_host[MV_COPIES], g_mvc_load[MV_COPIES], g_mvc_cur[MV_COPIES], g_mvc_mod[MV_COPIES];
static int g_mvc_own_n, g_mvc_host_n, g_mvc_load_n, g_mvc_cur_n, g_mvc_mod_n;
static volatile ULONGLONG g_mvc_host_at;
/* made copies (chain: the own of the line it was made from). state: 1 in use, 3 being put aside, 2 put aside (not tracked, not registered), 0 free */
struct mv_cinst { uint64_t id, srcid; uint8_t *node, *src, *own, *abil; volatile LONG state; ULONGLONG at; uint64_t chain; int seen; };
#define MV_CINST 2048
static struct mv_cinst g_mvc_inst[MV_CINST];
static volatile int g_mvc_top;                 /* no place from here on was ever used */
static volatile LONG g_mvc_live, g_mvc_aside;
static SRWLOCK g_mvc_lock = SRWLOCK_INIT;
static int g_mvc_ok = -1;                      /* the game's functions are where they should be */

/* the move a copy was made from (its own id for any other move): names, heroes */
static uint64_t mvc_src(uint64_t id) {
    if (!MVC_IS(id)) return id;                                /* (no lock: asked from anywhere, a name that is late once does no harm) */
    if (!MVC_SUB(id)) { for (int i = 0; i < g_mvc_cur_n && i < MV_COPIES; i++) if (g_mvc_cur[i].id == id) return g_mvc_cur[i].src; }
    else for (int i = 0; i < g_mvc_top; i++) if (g_mvc_inst[i].state == 1 && g_mvc_inst[i].id == id) return g_mvc_inst[i].srcid;
    return id;
}
static int mvc_same(const struct mv_copy *a, const struct mv_copy *b) { return a->kind == b->kind && a->id == b->id && (a->kind != MVC_KIND_FOR || a->own == b->own); }
static int mvc_put(struct mv_copy *L, int *n, const struct mv_copy *x) {
    for (int i = 0; i < *n; i++) if (mvc_same(&L[i], x)) { L[i] = *x; return 1; }
    if (*n >= MV_COPIES) return 0;
    L[(*n)++] = *x;
    return 1;
}
static void mvc_del(struct mv_copy *L, int *n, const struct mv_copy *x) { for (int i = 0; i < *n; i++) if (mvc_same(&L[i], x)) { L[i] = L[--*n]; i--; } }
/* "copy <new id> <src> [chain <move>] [react]", "moveset <set> <set>", "replace <dst> <src> for <set>", "voice <move> other|shout|off": 1 ok, 0 another line, -1 bad */
static int mvc_parse(const char *s, struct mv_copy *x) {
    char w[7][24] = { "" }, *e;
    memset(x, 0, sizeof(*x));
    while (*s == ' ' || *s == '\t') s++;
    char line[200];
    snprintf(line, sizeof(line), "%.*s", (int)strcspn(s, ";#\r\n"), s);      /* without a comment */
    s = line;
    int nw = sscanf(s, "%23s %23s %23s %23s %23s %23s %23s", w[0], w[1], w[2], w[3], w[4], w[5], w[6]);
    int copy = !_stricmp(w[0], "copy"), set = !_stricmp(w[0], "moveset"), one = !_stricmp(w[0], "replace") && !_stricmp(w[3], "for");
    if (!_stricmp(w[0], "voice")) {
        x->kind = MVC_KIND_VOICE;
        x->id = _strtoui64(w[1], &e, 16);
        x->src = !_stricmp(w[2], "other") ? 1 : !_stricmp(w[2], "shout") ? 2 : !_stricmp(w[2], "off") ? 3 : 0;
        return nw == 3 && !*e && x->id && x->src ? 1 : -1;
    }
    if (!copy && !set && !one) return 0;
    if (nw < 3) return -1;
    x->kind = copy ? MVC_KIND_COPY : set ? MVC_KIND_SET : MVC_KIND_FOR;
    x->id = _strtoui64(w[1], &e, 16); if (*e || !x->id) return -1;
    x->src = _strtoui64(w[2], &e, 16); if (*e || !x->src || x->src == x->id) return -1;
    if (copy) {
        if (!MVC_IS(x->id) || MVC_SUB(x->id) || (x->src >> 34)) return -1;
        for (int i = 3; i < nw; i++) {
            if (!_stricmp(w[i], "react")) x->flags |= MVC_REACT;
            else if (!_stricmp(w[i], "chain") && i + 1 < nw) { x->own = _strtoui64(w[++i], &e, 16); if (*e || !x->own || (x->own >> 34)) return -1; }
            else return -1;
        }
    } else if (set ? nw != 3 : (nw != 5 || (x->own = _strtoui64(w[4], &e, 16), *e || !x->own))) return -1;
    return 1;
}
static void mvc_load_begin(void) { g_mvc_load_n = 0; }
static void mvc_load_commit(void) {
    AcquireSRWLockExclusive(&g_mv_lock);
    memcpy(g_mvc_own, g_mvc_load, sizeof(g_mvc_load[0]) * g_mvc_load_n);
    g_mvc_own_n = g_mvc_load_n;
    ReleaseSRWLockExclusive(&g_mv_lock);
    if (g_mvc_load_n) conlog("~ moves: %d private cop(ies) of moves from the movesets files", g_mvc_load_n);
}
static int mvc_load_line(const char *s, const char *file, int ln, int *bad) {
    struct mv_copy x;
    int r = mvc_parse(s, &x);
    if (!r) return 0;
    if (r < 0) { if ((*bad)++ < 10) conlog("! moves: %s line %d not understood: %.80s", file, ln, s); return 1; }
    if (!mvc_put(g_mvc_load, &g_mvc_load_n, &x)) conlog("! moves: more than %d copies of moves, %s line %d left out", MV_COPIES, file, ln);
    return 1;
}
static int mvc_own_list(struct mv_copy *out) {
    int n = g_mvc_own_n;
    memcpy(out, g_mvc_own, sizeof(out[0]) * n);
    for (int i = 0; i < g_mvc_mod_n; i++) mvc_put(out, &n, &g_mvc_mod[i]);
    return n;
}
static int mvc_active(void) { return (g_link_role == 2 ? g_mvc_host_n : g_mvc_own_n + g_mvc_mod_n) || g_mvc_live || g_mvc_aside; }
static void mvc_mod_clear_locked(void) { g_mvc_mod_n = 0; }

/* the first bytes of every function used: another game version = no copies (everything else goes on) */
static int mvc_available(void) {
    static const struct { uint32_t rva; uint8_t b[8]; } need[] = {
        { MVC_RVA_DUP_BEGIN, { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74 } }, { MVC_RVA_DUP_END, { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83 } }, { MVC_RVA_ID_SET, { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74 } }, { MVC_RVA_ID_CLEAR, { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74 } },
        { MVC_RVA_HANDLE_OF, { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74 } }, { MVC_RVA_MASKS, { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83 } }, { MVC_RVA_DELETE, { 0x48, 0x85, 0xC9, 0x74, 0x72, 0x48, 0x89, 0x5C } },
        { MVC_RVA_LIST_SIZE, { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C } }, { MVC_RVA_HISTORY, { 0x48, 0x83, 0xEC, 0x28, 0x4C, 0x8D, 0x4C, 0x24 } }, { MVC_RVA_PATH_INIT, { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74 } }, { MVC_RVA_PATH_LAST, { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48 } }, { MVC_RVA_PATH_FREE, { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83 } } };
    if (g_mvc_ok >= 0) return g_mvc_ok;
    int ok = orig_MvClone != NULL && g_mvr_hooks;
    for (size_t i = 0; i < sizeof(need) / sizeof(need[0]) && ok; i++) ok = rd_ok(g_game_base + need[i].rva, 8) && !memcmp(g_game_base + need[i].rva, need[i].b, 8);
    if (!ok) conlog("! moves: private copies of moves are not available with this game version");
    return g_mvc_ok = ok;
}

typedef void (*pfn_DupBegin)(uint8_t, uint8_t);
typedef void (*pfn_DupEnd)(void);
typedef uint8_t *(*pfn_ObjClone)(uint8_t *obj, uint8_t *into, uint32_t flags);
typedef void (*pfn_NodeSetup)(uint8_t *node, uint8_t *parent, void *ctx);
typedef void (*pfn_ObjCall)(uint8_t *obj);
typedef void (*pfn_IdSet)(void *mgr, uint8_t *obj, uint64_t id, uint64_t flags, uint8_t force);
typedef uint64_t (*pfn_IdClear)(void *mgr, uint8_t *obj);
typedef uint8_t *(*pfn_HandleOf)(void *mgr, uint8_t *obj);
typedef void (*pfn_Masks)(uint8_t *list, uint32_t n, uint32_t z);
typedef void (*pfn_ListSize)(uint8_t *list, uint32_t n);
typedef void (*pfn_ObjDelete)(uint8_t *obj, uint32_t line, const char *file);
#define MVC_FN(T, rva) ((T)(g_game_base + (rva)))
#define MVC_IDMGR (*(void **)(g_game_base + MVC_RVA_IDMGR))

/* the top of a node's graph: the object whose own parent it is */
static uint8_t *mvc_top(uint8_t *g) {
    for (int i = 0; i < 16 && mv_ptr_ok(g) && rd_ok(g, 0x90); i++) { uint8_t *p = *(uint8_t **)(g + 0x28); if (p == g) return g; g = p; }
    return NULL;
}
/* a copy of the loaded move src with the links of another one (own; NULL = the src's) (g_mv_set_lock held: both stay). NULL = not possible */
static uint8_t *mvc_make(uint8_t *src, uint64_t id, uint8_t *own) {
    uint8_t *graph = *(uint8_t **)(src + 0x28), *top = mvc_top(graph);
    uint8_t *ln = own ? own : src, **la = *(uint8_t ***)(ln + 0x60);
    uint32_t links = *(uint32_t *)(ln + 0x68) & 0x3FFF, masks = *(uint32_t *)(ln + 0x80) & 0x3FFF;
    uint8_t *m = *(uint8_t **)(ln + 0x78);
    if (links > 200 || (links && (!mv_ptr_ok(la) || !rd_ok(la, links * 8)))) return NULL;
    if (!top || (masks && (!mv_ptr_ok(m) || !rd_ok(m, (size_t)masks * 0x48)))) return NULL;
    /* While the game duplicates it writes down every pointer to something that is duplicated too, and DUP_END puts the new address into each of them (FUN_1407953f8, FUN_14079547c).
     * So nothing of a copy may be deleted before DUP_END: it wrote into memory that the loader had taken meanwhile, and the game crashed somewhere else, once in a hundred matches (2027-01-02) */
    uint8_t *his[201]; uint32_t nhis = 0;
    MVC_FN(pfn_DupBegin, MVC_RVA_DUP_BEGIN)(0, 0);
    uint8_t *n = orig_MvClone(src, NULL, 0);
    if (n && own && (*(uint32_t *)(n + 0x68) & 0x3FFF) <= 200) {      /* his links out (deleted below), the other move's in */
        int32_t len = *(int32_t *)(src + 0x2F0), olen = *(int32_t *)(own + 0x2F0);
        nhis = *(uint32_t *)(n + 0x68) & 0x3FFF;
        if (nhis) memcpy(his, *(uint8_t ***)(n + 0x60), nhis * sizeof(his[0]));
        *(uint32_t *)(n + 0x68) &= ~0x3FFFu;
        MVC_FN(pfn_ListSize, MVC_RVA_LIST_SIZE)(n + 0x60, links);
        uint8_t **na = *(uint8_t ***)(n + 0x60);
        for (uint32_t k = 0; k < links; k++) {
            uint8_t *b = la[k] ? ((pfn_ObjClone)(*(void ***)la[k])[4])(la[k], NULL, 0) : NULL;
            uint8_t *t = b && mv_class_is(b, MV_HDR_BRANCHING) ? *(uint8_t **)(b + 0x80) : NULL;
            if (mv_class_is(t, MV_HDR_BR_TIMING) && *(int32_t *)(t + 8) == 2 && len > 0 && olen > 0 && len != olen)
                for (int o = 0xC; o <= 0x10; o += 4) { int32_t v = *(int32_t *)(t + o); if (v > 0 && v < 9999) *(int32_t *)(t + o) = (int32_t)lroundf((float)v * len / olen); }
            na[k] = b;
        }
    }
    MVC_FN(pfn_DupEnd, MVC_RVA_DUP_END)();
    for (uint32_t k = 0; k < nhis; k++) if (his[k]) MVC_FN(pfn_ObjDelete, MVC_RVA_DELETE)(his[k], 0, "");
    if (!n) return NULL;
    *(uint64_t *)(n + 0x18) = id;
    MVC_FN(pfn_IdSet, MVC_RVA_ID_SET)(MVC_IDMGR, n, id, 0, 0);
    /* the setup's context: only its list of the objects it is in is used (+0x20, count and size in +0x28) */
    uint8_t *stack[256], ctx[0x200];
    memset(ctx, 0, sizeof(ctx)); memset(stack, 0, sizeof(stack));
    *(uint8_t ***)(ctx + 0x20) = stack; *(uint32_t *)(ctx + 0x28) = 256u << 14;
    ((pfn_NodeSetup)(*(void ***)n)[13])(n, graph, ctx);
    uint32_t *cnt = (uint32_t *)(top + 0x88), c = *cnt & 0x3FFF;
    uint8_t **list = *(uint8_t ***)(top + 0x80);
    if (c && mv_ptr_ok(list) && rd_ok(list + c - 1, 8) && list[c - 1] == n) *cnt = (*cnt & ~0x3FFFu) | (c - 1);
    else conlog("! moves: copy of %llx: the graph's list is not as expected", (unsigned long long)*(uint64_t *)(src + 0x18));
    *(uint32_t *)(n + 0x24) = *(uint32_t *)(src + 0x24);
    uint32_t have = *(uint32_t *)(n + 0x68) & 0x3FFF;
    if (masks && have == links) {
        MVC_FN(pfn_Masks, MVC_RVA_MASKS)(n + 0x78, masks, 0);
        uint8_t *nm = *(uint8_t **)(n + 0x78);
        if ((*(uint32_t *)(n + 0x80) & 0x3FFF) == masks && mv_ptr_ok(nm) && rd_ok(nm, (size_t)masks * 0x48)) memcpy(nm, m, (size_t)masks * 0x48);
    }
    return n;
}
/* its own attack ability, when a value of it is changed: until then the src's (the game compares abilities in a few places) */
static uint8_t *mvc_make_ability(uint8_t *n, uint64_t aid) {
    uint8_t *ab = mv_ability(n);
    if (!ab || *(uint64_t *)(ab + 0x18) == aid) return ab;
    MVC_FN(pfn_DupBegin, MVC_RVA_DUP_BEGIN)(0, 0);
    uint8_t *na = ((pfn_ObjClone)(*(void ***)ab)[4])(ab, NULL, 0);
    MVC_FN(pfn_DupEnd, MVC_RVA_DUP_END)();
    if (!na) return NULL;
    *(uint64_t *)(na + 0x18) = aid;
    MVC_FN(pfn_IdSet, MVC_RVA_ID_SET)(MVC_IDMGR, na, aid, 0, 0);
    uint8_t *h = MVC_FN(pfn_HandleOf, MVC_RVA_HANDLE_OF)(g_game_base + MV_RVA_HMGR, na), *old = *(uint8_t **)(n + 0x410);
    if (!mva_handle_ok(h)) return NULL;
    InterlockedIncrement((volatile LONG *)(h + 0xC));           /* the move's reference (an ability's are counted in +0xC) */
    *(uint8_t *volatile *)(n + 0x410) = h;
    InterlockedDecrement((volatile LONG *)(old + 0xC));         /* (the src still has one: never the last) */
    mva_release(h);                                             /* the one from HandleOf */
    return na;
}
/* the loaded move as the game has it: without our links, animation and values (the pass writes them again) */
static void mvc_clean(uint8_t *n, uint64_t id) {
    AcquireSRWLockExclusive(&g_mvl_lock);
    for (int i = 0; i < g_mvl_inst_n; i++) if (g_mvl_inst[i].node == n) { mvl_restore_at(i); i--; }
    ReleaseSRWLockExclusive(&g_mvl_lock);
    AcquireSRWLockExclusive(&g_mva_lock);
    for (int i = 0; i < g_mva_inst_n; i++) if (g_mva_inst[i].node == n) { mva_restore_at(i); i--; }
    ReleaseSRWLockExclusive(&g_mva_lock);
    md_node_dying(n);                                            /* (only takes the blue glow away) */
    uint8_t *ab = mv_ability(n);
    uint64_t aid = ab ? *(uint64_t *)(ab + 0x18) : 0;
    for (int i = g_mv_cur_n - 1; i >= 0; i--)
        if (g_mv_cur[i].id == (mv_field_is_move(g_mv_cur[i].field) ? id : aid)) mv_apply_node(n, ab, g_mv_cur[i].id, g_mv_cur[i].field, 0, 1);
}
/* no longer used: out of every table at once, deleted after the match. The caller has set the state to 3 (its own now) under
 * g_mvc_lock and holds no lock: a pass takes g_mv_set_lock first, then g_mvc_lock */
static void mvc_aside(struct mv_cinst *c) {
    uint8_t *n = c->node;
    mv_untrack(n); mvr_node_dying(n); mv_anim_node_dying(n); mvl_node_dying(n); md_node_dying(n);
    MVC_FN(pfn_IdClear, MVC_RVA_ID_CLEAR)(MVC_IDMGR, n);
    c->at = GetTickCount64();
    c->state = 2;
    InterlockedDecrement(&g_mvc_live); InterlockedIncrement(&g_mvc_aside);
}
/* ---- which copy for which fighter: (move the game wants to start, scope) -> the move he does. Scope: the copy he is in now
 * (recoveries: the copy's main id) or his own root set's id ("for"). Readers (any game thread) take no lock: a table is never
 * changed while public, except that an entry can be emptied; old ones are freed 10 s later */
#define MVC_RT 8192                            /* power of two; at most half used */
struct mvc_rt { int n; struct { uint8_t *src; uint8_t *volatile to; uint64_t scope; int g; } e[MVC_RT]; };      /* g: movegate.c */
static struct { struct mvc_rt *t; ULONGLONG at; } g_mvc_oldrt[32];
static unsigned mvc_rth(const uint8_t *p) { return mv_hash(p) & (MVC_RT - 1); }
static void mvc_rt_put(struct mvc_rt *t, uint8_t *src, uint64_t scope, uint8_t *to, int g) {
    if (t->n >= MVC_RT / 2 || !src || !to) return;
    unsigned h = mvc_rth(src);
    while (t->e[h].src && !(t->e[h].src == src && t->e[h].scope == scope)) h = (h + 1) & (MVC_RT - 1);
    if (!t->e[h].src) { t->e[h].src = src; t->e[h].scope = scope; t->n++; }
    t->e[h].to = to; t->e[h].g = g;
}
typedef uint8_t *(*pfn_History)(uint8_t *ring, uint8_t *now, uint32_t slot);
/* the fighter's state the game decides from now (info = the parsing info every decision gets); NULL = not a fighter's */
static uint8_t *mvc_state(uint8_t *info) {
    uint8_t *p = *(uint8_t **)(info + 0x50);
    if (!mv_ptr_ok(p)) return NULL;
    uint8_t *ring = *(uint8_t **)(p + 8);
    return mv_ptr_ok(ring) ? MVC_FN(pfn_History, MVC_RVA_HISTORY)(ring, *(uint8_t **)(p + 0x90), *(uint32_t *)(ring + 0x24)) : NULL;
}
static uint8_t *mvc_route(const struct mvc_rt *t, uint8_t *n, uint8_t *info) {
    uint64_t set = 0, fam = 0; int asked = 0;
    for (unsigned h = mvc_rth(n); t->e[h].src; h = (h + 1) & (MVC_RT - 1)) {
        if (t->e[h].src != n) continue;
        if (!asked) {
            uint8_t *s = mvc_state(info), *o;
            if (!s) return NULL;
            asked = 1;
            if (mv_ptr_ok(o = *(uint8_t **)(s + 0x558))) set = *(uint64_t *)(o + 0x18);
            if (mv_ptr_ok(o = *(uint8_t **)(s + 0x568)) && MVC_IS(*(uint64_t *)(o + 0x18))) fam = MV_COPY_TAG | MVC_MOVE(*(uint64_t *)(o + 0x18));
        }
        if (t->e[h].scope == (MVC_IS(t->e[h].scope) ? fam : set)) return mvg_open(t->e[h].g) ? t->e[h].to : NULL;
    }
    return NULL;
}
static void mvc_rt_publish(struct mvc_rt *t) {                 /* t is ours or NULL; freed if it says the same as the one in use */
    ULONGLONG now = GetTickCount64();
    AcquireSRWLockExclusive(&g_mvc_lock);
    struct mvc_rt *cur = g_mvc_rt;
    for (int i = 0; i < 32; i++) if (g_mvc_oldrt[i].t && now >= g_mvc_oldrt[i].at) { HeapFree(GetProcessHeap(), 0, g_mvc_oldrt[i].t); g_mvc_oldrt[i].t = NULL; }
    if (t && !t->n) { HeapFree(GetProcessHeap(), 0, t); t = NULL; }
    if (t && cur && !memcmp(t, cur, sizeof(*t))) HeapFree(GetProcessHeap(), 0, t);
    else if (t != cur) {
        InterlockedExchangePointer((void *volatile *)&g_mvc_rt, t);
        for (int i = 0; cur && i < 32; i++) if (!g_mvc_oldrt[i].t) { g_mvc_oldrt[i].t = cur; g_mvc_oldrt[i].at = now + 10000; break; }
    }                                                            /* (no slot: leaked rather than freed under a reader) */
    ReleaseSRWLockExclusive(&g_mvc_lock);
}

/* ---- root sets: whole movesets, and the sets asked for reactions */
static struct { uint64_t id; uint8_t *h; } g_mvc_sets[64];
static int g_mvc_sets_n;
/* the loaded root set with this id, or NULL (main thread; the handle is kept for good) */
static uint8_t *mvc_set_ptr(uint64_t id) {
    int i = 0;
    while (i < g_mvc_sets_n && g_mvc_sets[i].id != id) i++;
    if (i == g_mvc_sets_n) {
        if (i >= 64) return NULL;
        g_mvc_sets[i].id = id;
        g_mvc_sets[i].h = ((uint8_t *(*)(void *, uint64_t, uint64_t))(g_game_base + 0x0076C654))(g_game_base + MV_RVA_HMGR, id, 0);
        g_mvc_sets_n++;
    }
    uint8_t *h = g_mvc_sets[i].h;
    if (!mva_handle_ok(h)) return NULL;
    uint8_t *s = *(uint8_t **)h;
    return rd_ok(s, 0xE8) && *(uint64_t *)(s + 0x18) == id ? s : NULL;
}
static uint64_t mvc_set_of(uint64_t move) {                    /* the root set of the hero a move belongs to (main thread) */
    static uint64_t set[256]; static int made;
    struct mvdb_move *m = mvdb_ready() ? mvdb_find(move) : NULL;
    if (!m || m->hero < 0 || m->hero >= 256) return 0;
    if (!made) {
        made = 1;
        for (int h = 0; h < g_mvdb.nhero && h < 256; h++) for (size_t i = 0; i < sizeof(g_mva_heroanim) / sizeof(g_mva_heroanim[0]); i++) if (!strcmp(g_mva_heroanim[i].key, g_mvdb.pool + g_mvdb.hero[h].key)) { set[h] = g_mva_heroanim[i].rootset; break; }
    }
    return set[m->hero];
}
/* LAN (movegate.c): the hero a wanted move comes from (a copy: its src's). 0 = not known (the line has no say in when the others begin), 1 ok, 2 = a copy that
 * asks for his reactions, and his root set isn't here yet. Main thread, without locks */
/* what was made for this copy, as a number: the PCs of a LAN match compare it */
static uint32_t mvc_sig(uint64_t id) {
    uint32_t s = 0; uint8_t **l;
    if (MVC_IS(id)) for (int i = 0; i < g_mvc_top; i++) if (g_mvc_inst[i].state == 1 && MVC_MOVE(g_mvc_inst[i].id) == MVC_MOVE(id)) s += (MVC_SUB(g_mvc_inst[i].id) + 1) * 2654435761u + mvl_own_links(g_mvc_inst[i].node, &l) * 31;
    return s;
}
static int mvc_gate_src(uint64_t src, uint64_t *set) {
    int react = 0;
    *set = 0;
    if (!mvg_lan()) return 0;
    for (int i = 0; MVC_IS(src) && i < g_mvc_cur_n; i++) if (g_mvc_cur[i].kind == MVC_KIND_COPY && g_mvc_cur[i].id == src) { react = g_mvc_cur[i].flags & MVC_REACT; src = g_mvc_cur[i].src; break; }
    if (MVC_IS(src) || !mvdb_ready() || !mvdb_find(src)) return 0;
    *set = mvc_set_of(src);
    return react && *set && !mvc_set_ptr(*set) ? 2 : 1;
}
static uint64_t g_mvc_asked[24]; static int g_mvc_asked_n;
static void mvc_load_set(uint64_t id) {                        /* a whole moveset: the hero's moves and animations, once */
    for (int i = 0; i < g_mvc_asked_n; i++) if (g_mvc_asked[i] == id) return;
    for (size_t i = 0; i < sizeof(g_mva_heroanim) / sizeof(g_mva_heroanim[0]) && g_mvc_asked_n < 24; i++) {
        if (g_mva_heroanim[i].rootset != id) continue;
        g_mvc_asked[g_mvc_asked_n++] = id;
        mva_load_entry(i);
        conlog("~ moves: loading the moveset of %s", g_mva_heroanim[i].key);
    }
}
static int mvc_fighters(uint64_t *out, int max);     /* movevoice.c: the root sets of everybody in the match (their own, and as a whole moveset) */
static uint64_t g_mvc_fset[256]; static int g_mvc_fset_n;       /* read at the start of a pass */
static int mvc_fighter_has(uint64_t set) { for (int i = 0; i < g_mvc_fset_n; i++) if (g_mvc_fset[i] == set) return 1; return 0; }
/* false: a hero nobody plays, only somebody fights with his moveset */
static int mvc_plays(uint64_t set) { int as = 0; for (int i = 0; i + 1 < g_mvc_fset_n; i += 2) { if (g_mvc_fset[i] == set) return 1; as |= g_mvc_fset[i + 1] == set; } return !as; }
/* Is that hero here to fight, and not only loaded because somebody has a move of his? Else one loaded hero brought the next one (his moves
 * are replaced too ...). His moves are there before the first fighter is: for a hero the game loaded itself that is enough */
static int mvc_here(uint64_t set) {
    int ours = !set;
    if (!set) return 1;                        /* a move of several heroes */
    for (int i = 0; i < g_mvc_asked_n; i++) ours |= g_mvc_asked[i] == set;
    for (int i = 0; i < g_mva_heroload_n && !ours; i++) {
        const char *key = g_mvdb.pool + g_mvdb.hero[g_mva_heroload[i]].key;
        for (size_t k = 0; k < sizeof(g_mva_heroanim) / sizeof(g_mva_heroanim[0]); k++) if (g_mva_heroanim[k].rootset == set && !strcmp(g_mva_heroanim[k].key, key)) ours = 1;
    }
    return !ours || mvc_fighter_has(set);
}
static int mvc_move_here(uint64_t move) { if (!mvdb_ready()) return 1; struct mvdb_move *m = mvdb_find(move); return !m || m->hero < 0 || mvc_here(mvc_set_of(move)); }
#define MVC_SETS 32
static struct { uint8_t *volatile from, *volatile to; int g; } g_mvc_swap[MVC_SETS];     /* NULL from = free; g: movegate.c */
static volatile LONG g_mvc_swap_n;
static uint8_t *volatile g_mvc_react[MVC_SETS];
static volatile LONG g_mvc_react_n;
/* oldmoves.c, the game's "decide from this root set": the set that is used instead */
static uint8_t *mvc_set_for(uint8_t *rs) {
    for (int i = 0; i < g_mvc_swap_n; i++) if (g_mvc_swap[i].from == rs && g_mvc_swap[i].to) return mvg_open(g_mvc_swap[i].g) ? g_mvc_swap[i].to : rs;
    return rs;
}
typedef uint64_t (*pfn_Interrupt)(uint8_t *set, uint8_t *info, uint8_t *path, uint32_t layer, uint8_t *state);
typedef uint8_t *(*pfn_SetRoot)(uint8_t *set, uint32_t layer);
static pfn_Interrupt orig_Interrupt;
static volatile LONG g_mvc_reacted, g_mvc_rlog;              /* rlog (developer, fh_move reactlog <n>): the next n answers of the other set go to the log */
/* is the graph one of this root set's? (+0x20: every graph it can reach, also the ones inside others; all moves of a hero are in them) */
static int mvc_in_set(uint8_t *set, uint8_t *graph) {
    uint8_t **l = *(uint8_t ***)(set + 0x20); uint32_t n = *(uint32_t *)(set + 0x28) & 0x3FFF;
    for (uint32_t i = 0; mv_ptr_ok(l) && i < n; i++) if (l[i] == graph) return 1;
    return 0;
}
/* the names of each hero's graphs (movedb.json), as sorted hashes: made once, before the first set is asked for reactions */
static struct { uint64_t set; uint32_t *h; int n; } g_mvc_groups[64];
static int g_mvc_groups_n;
static uint32_t mvc_hash(const char *s) { uint32_t h = 2166136261u; while (*s) h = (h ^ (uint8_t)*s++) * 16777619u; return h; }
static int mvc_hcmp(const void *a, const void *b) { uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b; return x < y ? -1 : x > y; }
static void mvc_groups_make(void) {
    if (g_mvc_groups_n || !mvdb_ready()) return;
    int n = 0;
    for (int h = 0; h < g_mvdb.nhero && n < 64; h++) {
        const struct mvdb_hero *H = &g_mvdb.hero[h]; uint64_t set = 0; int c = 0;
        for (size_t i = 0; i < sizeof(g_mva_heroanim) / sizeof(g_mva_heroanim[0]); i++) if (!strcmp(g_mva_heroanim[i].key, g_mvdb.pool + H->key)) set = g_mva_heroanim[i].rootset;
        uint32_t *v = set ? malloc(sizeof(*v) * (H->own_n + H->shared_n + 1)) : NULL;
        if (!v) continue;
        for (int p = 0; p < 2; p++) for (uint32_t i = 0; i < (p ? H->shared_n : H->own_n); i++) { struct mvdb_move *m = mvdb_find(g_mvdb.ids[(p ? H->shared : H->own) + i]); if (m) v[c++] = mvc_hash(g_mvdb.pool + m->group); }
        qsort(v, c, sizeof(v[0]), mvc_hcmp);
        g_mvc_groups[n].set = set; g_mvc_groups[n].h = v; g_mvc_groups[n].n = c; n++;
    }
    MemoryBarrier(); g_mvc_groups_n = n;
}
/* has the hero of this set a graph with the name of this move's? (he staggers in his own way then, and not in the other hero's) */
static int mvc_knows(uint64_t set, uint64_t move) {
    struct mvdb_move *m = g_mvdb.state > 0 ? mvdb_find(move) : NULL;
    if (!m) return 1;
    uint32_t k = mvc_hash(g_mvdb.pool + m->group);
    for (int i = 0; i < g_mvc_groups_n; i++) if (g_mvc_groups[i].set == set) return bsearch(&k, g_mvc_groups[i].h, g_mvc_groups[i].n, sizeof(k), mvc_hcmp) != NULL;
    return 1;
}
/* may something interrupt the move he is in? See "react" above */
static uint64_t hook_Interrupt(uint8_t *set, uint8_t *info, uint8_t *path, uint32_t layer, uint8_t *state) {
    uint8_t *s = g_mvc_react_n ? mvc_state(info) : NULL, *clip = s ? *(uint8_t **)(s + 0x568) : NULL, *graph = clip ? *(uint8_t **)(clip + 0x28) : NULL;
    if (!graph || mvc_in_set(set, graph)) return orig_Interrupt(set, info, path, layer, state);
    for (int i = 0; i < g_mvc_react_n; i++) {
        uint8_t *rs = g_mvc_react[i];
        if (!rs || rs == set || !mvc_in_set(rs, graph)) continue;
        uint8_t *root = ((pfn_SetRoot)(*(void ***)rs)[16])(rs, layer);
        if (!root) break;
        uint8_t buf[0x900] __attribute__((aligned(16))), *was_root = *(uint8_t **)(info + 0x20), *was_set = *(uint8_t **)(info + 0x30);
        uint32_t was_mode = *(uint32_t *)(info + 0x1F4);
        *(uint8_t **)(info + 0x20) = root; *(uint8_t **)(info + 0x30) = rs;
        /* what would he do? The first thing the game's function does, into a path of our own (nothing is changed by it) */
        ((void (*)(uint8_t *, uint32_t, uint8_t))(g_game_base + MVC_RVA_PATH_INIT))(buf, *(uint32_t *)(info + 8), (*(uint8_t *)(info + 0x48) >> 3) & 1);
        *(uint32_t *)(info + 0x1F4) = 0;
        ((pfn_NodeTry)(*(void ***)root)[34])(root, info, buf);
        uint8_t *to = ((uint8_t *(*)(uint8_t *, uint32_t, uint32_t))(g_game_base + MVC_RVA_PATH_LAST))(buf, 5, 0);      /* the move at its end */
        *(uint32_t *)(info + 0x1F4) = was_mode;
        int take = to && *(uint8_t **)to == g_game_base + MV_RVA_NODE_VT && !mvc_in_set(set, *(uint8_t **)(to + 0x28)) && !mvc_knows(*(uint64_t *)(set + 0x18), *(uint64_t *)(to + 0x18));
        if (g_mvc_rlog > 0 && to) {
            static uint64_t was; uint64_t id = *(uint64_t *)(to + 0x18);
            if (id != was) { was = id; InterlockedDecrement(&g_mvc_rlog); conlog("~ react: in %llx (%s) the other hero would do %llx (%s): %s", (unsigned long long)*(uint64_t *)(clip + 0x18), mvdb_name(*(uint64_t *)(clip + 0x18)), (unsigned long long)id, mvdb_name(id), take ? "taken" : "left"); }
        }
        ((void (*)(uint8_t *))(g_game_base + MVC_RVA_PATH_FREE))(buf);
        uint64_t r = take ? orig_Interrupt(rs, info, path, layer, state) : 0;
        *(uint8_t **)(info + 0x20) = was_root; *(uint8_t **)(info + 0x30) = was_set;
        if (r & 0xFF) { InterlockedIncrement(&g_mvc_reacted); return r; }
        break;
    }
    return orig_Interrupt(set, info, path, layer, state);
}
static void mvc_interrupt_install(void) {                      /* put in when a line asks for it (main thread) */
    static const uint8_t x[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x55, 0x56, 0x57 };
    static int tried;
    if (!tried++) orig_Interrupt = (pfn_Interrupt)install_detour_to((void **)&orig_Interrupt, g_game_base + MVC_RVA_INTERRUPT, x, sizeof(x), (void *)hook_Interrupt, "MoveInterrupt");
}
static int om_install(void);                   /* oldmoves.c: the hook that calls mvc_set_for */
/* the sets of this pass: from -> to, and the ones asked for reactions. Entries are written before they count */
static void mvc_sets_pass(const struct mv_copy *want, int nw) {
    uint8_t *from[MVC_SETS], *to[MVC_SETS], *re[MVC_SETS]; int gt[MVC_SETS], n = 0, nr = 0;
    for (int j = 0; j < nw; j++) {
        if (want[j].kind == MVC_KIND_SET) {
            uint8_t *a = mvc_set_ptr(want[j].id);
            if (!a || n >= MVC_SETS || !mvc_here(want[j].id) || !mvc_plays(want[j].id)) continue;      /* nobody here has it */
            uint8_t *b = mvc_set_ptr(want[j].src);
            if (!b) { mvg_want(want[j].id, want[j].src, 0, 0); if (mvg_match_on()) mvc_load_set(want[j].src); continue; }
            gt[n] = mvg_want(want[j].id, want[j].src, 1, 1); from[n] = a; to[n] = b; n++;
        } else if (want[j].kind == MVC_KIND_COPY && (want[j].flags & MVC_REACT) && nr < MVC_SETS) {
            uint64_t id = mvc_set_of(want[j].src);
            uint8_t *s = id ? mvc_set_ptr(id) : NULL;
            int k = 0;
            while (k < nr && re[k] != s) k++;
            if (s && k == nr) re[nr++] = s;
        }
    }
    if (n && !om_install()) n = 0;
    int same = n == g_mvc_swap_n;
    for (int i = 0; i < n && same; i++) same = g_mvc_swap[i].from == from[i] && g_mvc_swap[i].to == to[i] && g_mvc_swap[i].g == gt[i];
    if (!same) {
        g_mvc_swap_n = 0; MemoryBarrier();
        for (int i = 0; i < n; i++) { g_mvc_swap[i].g = gt[i]; g_mvc_swap[i].to = to[i]; g_mvc_swap[i].from = from[i]; }
        MemoryBarrier(); g_mvc_swap_n = n;
        conlog("~ moves: %d whole moveset(s) taken from another hero", n);
    }
    if (nr) { mvc_groups_make(); mvc_interrupt_install(); }
    same = nr == g_mvc_react_n;
    for (int i = 0; i < nr && same; i++) same = g_mvc_react[i] == re[i];
    if (!same) { g_mvc_react_n = 0; MemoryBarrier(); for (int i = 0; i < nr; i++) g_mvc_react[i] = re[i]; MemoryBarrier(); g_mvc_react_n = orig_Interrupt ? nr : 0; }
}

/* node destructor hook: the src of a copy goes away */
static void mvc_node_dying(uint8_t *node) {
    struct mvc_rt *t = g_mvc_rt;
    if (t) {
        AcquireSRWLockExclusive(&g_mvc_lock);
        t = g_mvc_rt;
        if (t) for (int i = 0; i < MVC_RT; i++) if (t->e[i].src && (t->e[i].src == node || t->e[i].to == node)) { t->e[i].to = NULL; g_mv_dirty = 1; }
        ReleaseSRWLockExclusive(&g_mvc_lock);
    }
    if (!g_mvc_live) return;
    for (int i = 0; i < g_mvc_top; i++) {
        if (g_mvc_inst[i].state != 1 || (g_mvc_inst[i].src != node && g_mvc_inst[i].own != node)) continue;
        AcquireSRWLockExclusive(&g_mvc_lock);
        int hit = g_mvc_inst[i].state == 1 && (g_mvc_inst[i].src == node || g_mvc_inst[i].own == node);
        if (hit) g_mvc_inst[i].state = 3;
        ReleaseSRWLockExclusive(&g_mvc_lock);
        if (hit) { mvc_aside(&g_mvc_inst[i]); g_mv_dirty = 1; }
    }
}
static void mvc_delete_old(void) {
    if (!g_mvc_aside || mods_in_match()) return;
    ULONGLONG now = GetTickCount64();
    int gone = 0, odd = 0;
    for (int i = 0; i < g_mvc_top; i++) {
        struct mv_cinst *c = &g_mvc_inst[i];
        if (c->state != 2 || now - c->at < 20000) continue;
        uint8_t *n = c->node;
        /* (Not slot 15, which takes the setup back: it reaches into things of the match that are gone by now. One count less somewhere in freed memory, and the
         * next copy, which had got that memory, crashed the game when it was deleted: 2027-01-01) */
        if (rd_ok(n, 0x4C8) && *(uint8_t **)n == g_game_base + MV_RVA_NODE_VT && *(uint64_t *)(n + 0x18) == c->id && !*(uint64_t *)(n + 8)) {
            ((pfn_ObjCall)(*(void ***)n)[11])(n);
            MVC_FN(pfn_ObjDelete, MVC_RVA_DELETE)(n, 0, "");
        } else odd++;                                            /* something wrote into it: left alone */
        memset(c, 0, sizeof(*c));
        InterlockedDecrement(&g_mvc_aside);
        gone++;
    }
    if (gone) conlog("~ moves: %d private cop(ies) of an earlier match deleted", gone - odd);
    if (odd) conlog("! moves: %d private cop(ies) of an earlier match are not as they were: not deleted", odd);
}

/* ---- recoveries: what a move goes to when it hits, is blocked, misses or is feinted */
#define MVC_RECS 24
static int mvc_is_node(const uint8_t *n) { return mv_ptr_ok(n) && rd_ok(n, 0x4C8) && *(uint8_t *const *)n == g_game_base + MV_RVA_NODE_VT; }
static int g_mvc_wait;                         /* something a move goes to isn't there or set up yet (mvc_recoveries) */
static int mvc_rec_add(uint8_t *n, uint8_t **out, int c) {
    if (!mvc_is_node(n)) return c;
    if (!mv_ready(n)) { g_mvc_wait = 1; return c; }
    if (mv_ability(n) || strstr(mvdb_name(*(uint64_t *)(n + 0x18)), "Slave")) return c;
    for (int i = 0; i < c; i++) if (out[i] == n) return c;
    if (c < MVC_RECS) out[c++] = n;
    return c;
}
/* a handle that stands for an object which isn't loaded yet (not the empty one) */
static int mvc_asks(uint8_t *h) { return mv_ptr_ok(h) && rd_ok(h, 0x18) && h != g_game_base + 0x03E85DF8 && !*(uint8_t **)h; }
static int mvc_recoveries(uint8_t *n, uint8_t **out) {
    uint32_t cnt = *(uint32_t *)(n + 0x68) & 0x3FFF; uint8_t **la = *(uint8_t ***)(n + 0x60); int c = 0;
    if (cnt > 200 || !mv_ptr_ok(la) || !rd_ok(la, cnt * 8)) return 0;
    for (uint32_t k = 0; k < cnt; k++) {
        uint8_t *t = mv_ptr_ok(la[k]) ? *(uint8_t **)(la[k] + 0x50) : NULL;
        if (!mv_ptr_ok(t) || !rd_ok(t, 0x68)) continue;
        if (mvc_is_node(t)) { if (*(uint8_t **)(t + 0x28) == *(uint8_t **)(n + 0x28)) c = mvc_rec_add(t, out, c); continue; }
        if (*(uint8_t **)t != g_game_base + MVC_VT_ROOTLINK) continue;
        uint8_t *h = *(uint8_t **)(t + 0x60), *g = mva_handle_ok(h) ? *(uint8_t **)h : NULL;
        if (!g && mvc_asks(h)) { g_mvc_wait = 1; continue; }
        if (g) { if (mvc_is_node(g) && *(uint64_t *)(g + 0x18) != *(uint64_t *)(n + 0x18)) c = mvc_rec_add(g, out, c); continue; }      /* one named move */
        h = *(uint8_t **)(t + 0x58); g = mva_handle_ok(h) ? *(uint8_t **)h : NULL;
        if (!g && mvc_asks(h)) g_mvc_wait = 1;
        uint8_t *top = g ? mvc_top(g) : NULL, **l = top ? *(uint8_t ***)(top + 0x80) : NULL;
        uint32_t ln = top ? *(uint32_t *)(top + 0x88) & 0x3FFF : 0;
        if (!ln || !mv_ptr_ok(l) || !rd_ok(l, ln * 8)) continue;
        for (uint32_t i = 0; i < ln; i++) {
            if (!mvc_is_node(l[i]) || *(uint8_t **)(l[i] + 0x28) != g) continue;
            struct mvdb_move *m = mvdb_find(*(uint64_t *)(l[i] + 0x18));
            if (m && strstr(g_mvdb.pool + m->group, "ecover")) c = mvc_rec_add(l[i], out, c);
        }
    }
    return c;
}
/* what a recovery is for, from its name: 1 feint, 2 miss, 3 good block, 4 bad block, 5 parried, 6 hit; *rest = the name after that word */
static int mvc_role(const char *n, const char **rest) {
    static const struct { const char *w; int r; } W[] = { { "Feint", 1 }, { "Miss", 2 }, { "GoodBlock", 3 }, { "BadBlock", 4 }, { "Parried", 5 }, { "Hit", 6 } };
    for (size_t i = 0; i < sizeof(W) / sizeof(W[0]); i++) { const char *p = strstr(n, W[i].w); if (p) { *rest = p + strlen(W[i].w); return W[i].r; } }
    *rest = "";
    return 0;
}
static uint8_t *mvc_match(uint8_t *rec, uint8_t **own, int no) {  /* dst's recovery with the same outcome, best the same kind of it */
    const char *a, *b; uint8_t *best = NULL;
    int r = mvc_role(mvdb_name(*(uint64_t *)(rec + 0x18)), &a);
    for (int i = 0; r && i < no; i++) {
        if (mvc_role(mvdb_name(*(uint64_t *)(own[i] + 0x18)), &b) != r) continue;
        if (!strcmp(a, b)) return own[i];
        if (!best || !*b) best = own[i];
    }
    return best;
}
static struct mv_cinst *mvc_slot(uint64_t id, int *fresh) {       /* g_mvc_lock held: the copy with this id, else a free place */
    int fr = -1;
    *fresh = 0;
    for (int i = 0; i < g_mvc_top; i++) {
        if (g_mvc_inst[i].state == 1 && g_mvc_inst[i].id == id) return &g_mvc_inst[i];
        if (!g_mvc_inst[i].state && fr < 0) fr = i;
    }
    if (fr < 0 && g_mvc_top < MV_CINST) fr = g_mvc_top++;
    if (fr < 0) return NULL;
    *fresh = 1;
    return &g_mvc_inst[fr];
}
static struct mv_cinst *mvc_new(struct mv_cinst *c, uint8_t *src, uint64_t id, uint8_t *own) {
    mvc_clean(src, *(uint64_t *)(src + 0x18));
    if (own) mvc_clean(own, *(uint64_t *)(own + 0x18));
    uint8_t *n = mvc_make(src, id, own);
    if (!n) return NULL;
    memset(c, 0, sizeof(*c));
    c->id = id; c->srcid = *(uint64_t *)(src + 0x18); c->node = n; c->src = src; c->own = own; c->seen = 1;
    MemoryBarrier(); c->state = 1;
    InterlockedIncrement(&g_mvc_live);
    return c;
}
/* the copy's links to one named recovery go to the recovery's copy at once (such a link is read without the fighter: no route) */
static void mvc_relink(uint8_t *n, uint64_t fam) {
    uint32_t cnt = *(uint32_t *)(n + 0x68) & 0x3FFF; uint8_t **la = *(uint8_t ***)(n + 0x60);
    for (uint32_t k = 0; k < cnt; k++) {
        uint8_t *t = mv_ptr_ok(la[k]) ? *(uint8_t **)(la[k] + 0x50) : NULL;
        if (!mv_ptr_ok(t) || !rd_ok(t, 0x68) || *(uint8_t **)t != g_game_base + MVC_VT_ROOTLINK) continue;
        uint8_t *h = *(uint8_t **)(t + 0x60), *o = mva_handle_ok(h) ? *(uint8_t **)h : NULL;
        for (int i = 0; o && i < g_mvc_top; i++)
            if (g_mvc_inst[i].state == 1 && g_mvc_inst[i].src == o && (MV_COPY_TAG | MVC_MOVE(g_mvc_inst[i].id)) == fam) { *(uint8_t **)(la[k] + 0x50) = g_mvc_inst[i].node; break; }
    }
}

/* one pass (moves_tick, main thread, before the values are written): ew = the values this pass writes (sorted) */
static void mvc_pass(const struct mv_edit *ew, int en) {
    mvc_delete_old();
    static struct mv_copy want[MV_COPIES];
    int nw = 0;
    AcquireSRWLockShared(&g_mv_lock);
    if (g_link_role == 2) { if (g_mvc_host_at) { nw = g_mvc_host_n; memcpy(want, g_mvc_host, sizeof(want[0]) * nw); } }
    else if (g_mv_enabled) nw = mvc_own_list(want);
    ReleaseSRWLockShared(&g_mv_lock);
    int same = nw == g_mvc_cur_n && !memcmp(want, g_mvc_cur, sizeof(want[0]) * nw);
    if (!same && mv_lan_active() && mods_in_match()) { nw = g_mvc_cur_n; memcpy(want, g_mvc_cur, sizeof(want[0]) * nw); same = 1; }
    if (!same) {
        AcquireSRWLockExclusive(&g_mv_lock);
        memcpy(g_mvc_cur, want, sizeof(want[0]) * nw); g_mvc_cur_n = nw;
        ReleaseSRWLockExclusive(&g_mv_lock);
    }
    g_mvc_fset_n = mvc_fighters(g_mvc_fset, 256);              /* (added buttons ask too, without a line of ours) */
    if ((!nw && !g_mvc_live && !g_mvc_rt && !g_mvc_swap_n && !g_mvc_react_n) || !mvc_available()) return;
    mvdb_ready();                                               /* (names and groups: read now, not with the locks) */
    mvc_sets_pass(want, nw);
    for (int i = 0; i < g_mvc_top; i++) g_mvc_inst[i].seen = 0;
    static uint8_t *srcn[MV_COPIES], *ownn[MV_COPIES], *dstn[MV_COPIES]; static uint8_t need[MV_COPIES];
    memset(srcn, 0, sizeof(srcn)); memset(ownn, 0, sizeof(ownn)); memset(dstn, 0, sizeof(dstn)); memset(need, 0, sizeof(need));
    static uint8_t *fresh[MV_CINST]; int nf = 0, abil = 0, full = 0, fail = 0, mains = 0;
    for (int j = 0; j < nw; j++) if (want[j].kind == MVC_KIND_COPY) need[j] = (uint8_t)mvk_uses(want[j].id);
    static uint64_t gs[MV_COPIES]; static uint8_t gk[MV_COPIES];
    for (int j = 0; j < nw; j++) gk[j] = want[j].kind == MVC_KIND_FOR ? (uint8_t)mvc_gate_src(want[j].src, &gs[j]) : 0;
    AcquireSRWLockShared(&g_mv_set_lock);                      /* no tracked move is destroyed while this is held */
    for (unsigned k = 0; k < g_mvs_n && nw; k++) {
        uint8_t *n = g_mv_nodes[g_mvs[k]];
        if (!n || n == MV_TOMB || *(uint8_t **)n != g_game_base + MV_RVA_NODE_VT) continue;
        uint64_t id = *(uint64_t *)(n + 0x18);
        for (int j = 0; j < nw; j++) {
            if (want[j].kind == MVC_KIND_SET || want[j].kind == MVC_KIND_VOICE) continue;
            if (want[j].src == id && !srcn[j] && mva_handle_ok(*(uint8_t **)(n + 0x318)) && (mv_ready(n) || (g_mv_dirty = 1, 0))) srcn[j] = n;      /* (still being set up: next pass) */
            if (want[j].kind == MVC_KIND_COPY && want[j].own == id && (mv_ready(n) || (g_mv_dirty = 1, 0))) ownn[j] = n;
            if (want[j].kind == MVC_KIND_FOR && want[j].id == id) { dstn[j] = n; if (mvc_here(want[j].own)) for (int i = 0; i < nw; i++) if (want[i].kind == MVC_KIND_COPY && want[i].id == want[j].src) need[i] = 1; }
        }
        for (int i = 0; i < g_mvr_cur_n; i++)                  /* only made when a move it stands for is here: nobody can do it otherwise */
            if (g_mvr_cur[i].dst == id && MVC_IS(g_mvr_cur[i].src) && mvc_move_here(id)) for (int j = 0; j < nw; j++) if (want[j].kind == MVC_KIND_COPY && want[j].id == g_mvr_cur[i].src) need[j] = 1;
    }
    AcquireSRWLockExclusive(&g_mvc_lock);
    for (int j = 0; j < nw; j++) {
        if (want[j].kind != MVC_KIND_COPY || !srcn[j] || (want[j].own && !ownn[j])) continue;
        int fr; struct mv_cinst *c = mvc_slot(want[j].id, &fr);
        if (!c) { full = 1; continue; }
        if (!fr) {
            if (c->srcid != want[j].src) { g_mv_dirty = 1; continue; }        /* made from another move: that one goes first (below), this one next pass */
            if (c->chain != want[j].own) { g_mv_dirty = 1; continue; }        /* other chains now: made anew */
            for (int i = 0; i < g_mvc_top; i++) if (g_mvc_inst[i].state == 1 && MVC_MOVE(g_mvc_inst[i].id) == MVC_MOVE(want[j].id)) g_mvc_inst[i].seen = 1;
            continue;
        }
        if (!need[j]) continue;
        uint8_t *rec[MVC_RECS], *orec[MVC_RECS];
        g_mvc_wait = 0;
        int nr = mvc_recoveries(srcn[j], rec), no = ownn[j] ? mvc_recoveries(ownn[j], orec) : 0;
        /* all it goes to has to be there first: on a LAN a PC that was faster had a copy without them, and the two fights were not the same (2027-01-01) */
        static struct { uint64_t id; ULONGLONG at; } since[MV_COPIES];
        if (g_mvc_wait) {
            if (since[j].id != want[j].id || GetTickCount64() - since[j].at > 30000) { since[j].id = want[j].id; since[j].at = GetTickCount64(); }
            if (GetTickCount64() - since[j].at < 8000) { g_mv_dirty = 1; continue; }      /* (then without: it never comes) */
        }
        since[j].id = 0;                           /* (made again a little later, with other chains: it waits anew) */
        if (!mvc_new(c, srcn[j], want[j].id, NULL)) { fail++; continue; }
        c->chain = want[j].own;
        fresh[nf++] = c->node; mains++;
        int with = 0;
        for (int i = 0; i < nr; i++) {
            uint64_t id = MVC_SUB_ID(want[j].id, *(uint64_t *)(rec[i] + 0x18));
            struct mv_cinst *s = MVC_SUB(id) ? mvc_slot(id, &fr) : NULL;
            if (!s || !fr) { if (!s) full = 1; continue; }
            uint8_t *o = no ? mvc_match(rec[i], orec, no) : NULL; with += o != NULL;
            if (mvc_new(s, rec[i], id, o)) { fresh[nf++] = s->node; } else fail++;
        }
        if (want[j].own) conlog("~ moves: copy %llx: %d of %d recoveries go on as %s (it has %d)", (unsigned long long)want[j].id, with, nr, mvdb_name(want[j].own), no);
        for (int i = 0; i < g_mvc_top; i++) if (g_mvc_inst[i].state == 1 && MVC_MOVE(g_mvc_inst[i].id) == MVC_MOVE(want[j].id)) mvc_relink(g_mvc_inst[i].node, want[j].id);
    }
    /* values of their own: the ability too */
    for (int i = 0; i < g_mvc_top && g_mvc_live; i++) {
        struct mv_cinst *c = &g_mvc_inst[i];
        if (c->state != 1 || !c->seen || c->abil || MVC_SUB(c->id) || !mv_find(ew, en, MVC_ABIL(c->id))) continue;
        uint8_t *sab = mv_ability(c->src);                       /* with the game's values, not the src's changes */
        uint64_t sid = sab ? *(uint64_t *)(sab + 0x18) : 0;
        for (int k = 0; sid && k < g_mv_cur_n; k++) if (g_mv_cur[k].id == sid && !mv_field_is_move(g_mv_cur[k].field)) mv_apply_node(c->src, sab, sid, g_mv_cur[k].field, 0, 1);
        if ((c->abil = mvc_make_ability(c->node, MVC_ABIL(c->id))) != NULL) abil++;
    }
    /* who does which copy */
    struct mvc_rt *t = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*t));
    if (t) {
        for (int i = 0; i < g_mvc_top && g_mvc_live; i++)
            if (g_mvc_inst[i].state == 1 && g_mvc_inst[i].seen && MVC_SUB(g_mvc_inst[i].id)) mvc_rt_put(t, g_mvc_inst[i].src, MV_COPY_TAG | MVC_MOVE(g_mvc_inst[i].id), g_mvc_inst[i].node, 0);
        for (int j = 0; j < nw; j++) {
            if (want[j].kind != MVC_KIND_FOR || !dstn[j]) continue;
            uint8_t *to = srcn[j]; int fr;
            if (MVC_IS(want[j].src)) { struct mv_cinst *c = mvc_slot(want[j].src, &fr); to = c && !fr && c->seen ? c->node : NULL; }
            int g = gk[j] && mvc_here(want[j].own) ? mvg_want(want[j].own, gs[j], to && gk[j] == 1, mvc_sig(want[j].src)) : 0;
            mvc_rt_put(t, dstn[j], want[j].own, to, g);
        }
    }
    ReleaseSRWLockExclusive(&g_mvc_lock);
    ReleaseSRWLockShared(&g_mv_set_lock);
    for (int i = 0; i < nf; i++) { mv_track(fresh[i]); mvs_put(fresh[i]); }
    mvc_rt_publish(t);
    int gone = 0;
    for (int i = 0; i < g_mvc_top && g_mvc_live; i++) {
        int drop = 0;
        if (g_mvc_inst[i].state != 1 || g_mvc_inst[i].seen) continue;
        AcquireSRWLockExclusive(&g_mvc_lock);
        if (g_mvc_inst[i].state == 1 && !g_mvc_inst[i].seen) { g_mvc_inst[i].state = 3; drop = 1; }
        ReleaseSRWLockExclusive(&g_mvc_lock);
        if (drop) { mvc_aside(&g_mvc_inst[i]); gone++; }
    }
    if (full) { static int told; if (!told++) conlog("! moves: no room for more copies of moves"); }
    if (fail) conlog("! moves: %d cop(ies) of moves could not be made", fail);
    if (nf || gone || abil) conlog("~ moves: %d private cop(ies) made now (%d with their recoveries), %d with values of their own, %d put aside, %ld in use", mains, nf, abil, gone, (long)g_mvc_live);
    uint64_t ids[MV_COPIES]; int nm = 0;
    for (int j = 0; j < nw; j++) if (want[j].kind == MVC_KIND_COPY ? need[j] && !srcn[j] : want[j].kind == MVC_KIND_FOR && dstn[j] && !srcn[j] && !MVC_IS(want[j].src)) ids[nm++] = want[j].src;
    mva_load_heroes(ids, nm);                                    /* outside the locks: loading may add moves */
}

/* developer: fh_move copydiff <copy id>: the 8-byte fields that differ from the src's (pointers and the id always do) */
static void mvc_diff(void *console, uint64_t id) {
    char m[220]; int shown = 0;
    AcquireSRWLockShared(&g_mvc_lock);
    for (int i = 0; i < g_mvc_top; i++) {
        struct mv_cinst *c = &g_mvc_inst[i];
        if (c->state != 1 || c->id != id) continue;
        for (int o = 0; o < 0x4C8; o += 8) {
            uint64_t a = *(uint64_t *)(c->src + o), b = *(uint64_t *)(c->node + o);
            int pa = mv_ptr_ok((void *)(uintptr_t)a), pb = mv_ptr_ok((void *)(uintptr_t)b);
            if (a == b && !(pa && a)) continue;
            if (a != b && pa && pb) continue;                    /* an object of its own: as it should be */
            if (a == b && o != 0) snprintf(m, sizeof(m), "  +%03x same pointer %llx", o, (unsigned long long)a);
            else if (a != b) snprintf(m, sizeof(m), "  +%03x %llx -> %llx", o, (unsigned long long)a, (unsigned long long)b);
            else continue;
            console_print(console, m); shown++;
        }
        break;
    }
    ReleaseSRWLockShared(&g_mvc_lock);
    snprintf(m, sizeof(m), "fh_move copydiff: %d line(s)", shown);
    console_print(console, m);
}

/* ---- LAN: FHU1|MOVECOPY|<hash>|<part>|<parts>|<kind>,<id>,<src>,<own>,<flags>|... (18 a part: under 1300 bytes; sorted, so
 * that every PC makes the copies in the same order) */
static int mvc_cmp(const void *a, const void *b) {
    const struct mv_copy *x = a, *y = b;
    if (x->kind != y->kind) return x->kind < y->kind ? -1 : 1;
    if (x->id != y->id) return x->id < y->id ? -1 : 1;
    return x->own < y->own ? -1 : x->own > y->own;
}
static void link_send_movecopies(void) {
    static struct mv_copy L[MV_COPIES]; int n = 0;
    if (g_mv_enabled) {
        AcquireSRWLockShared(&g_mv_lock);
        n = mvc_own_list(L);
        ReleaseSRWLockShared(&g_mv_lock);
    }
    qsort(L, n, sizeof(L[0]), mvc_cmp);
    uint32_t h = 2166136261u;
    for (int i = 0; i < n; i++) { const uint8_t *p = (const uint8_t *)&L[i]; for (size_t b = 0; b < sizeof(L[i]); b++) h = (h ^ p[b]) * 16777619u; }
    int per = 18, parts = n ? (n + per - 1) / per : 1;
    for (int p = 0; p < parts; p++) {
        char m[1400];
        int k = snprintf(m, sizeof(m), "FHU1|MOVECOPY|%08x|%d|%d", h ^ (uint32_t)n, p, parts);
        for (int i = p * per; i < n && i < (p + 1) * per; i++)
            k += snprintf(m + k, sizeof(m) - k, "|%x,%llx,%llx,%llx,%x", L[i].kind, (unsigned long long)L[i].id, (unsigned long long)L[i].src, (unsigned long long)L[i].own, L[i].flags);
        link_send_all(m, k);
    }
}
static void moves_copy_link_recv(const char *t, uint32_t ip) {
    if (g_link_role != 2) return;
    static uint32_t cur_hash, applied = 1, have;
    static int parts_n, got_n;
    static struct mv_copy got[MV_COPIES];
    unsigned hash; int part, parts, used = 0;
    if (sscanf(t, "%8x|%d|%d%n", &hash, &part, &parts, &used) < 3 || parts < 1 || parts > 30 || part < 0 || part >= parts) return;
    if (hash != cur_hash || parts != parts_n) { cur_hash = hash; parts_n = parts; have = 0; got_n = 0; }
    if (have & (1u << part)) return;
    const char *p = t + used;
    while (*p == '|') {
        p++;
        unsigned long long d, s, o; unsigned kind, fl; int u = 0;
        if (sscanf(p, "%x,%llx,%llx,%llx,%x%n", &kind, &d, &s, &o, &fl, &u) < 5) break;
        struct mv_copy x; memset(&x, 0, sizeof(x));
        x.kind = kind; x.id = d; x.src = s; x.own = o; x.flags = fl;
        if (kind <= MVC_KIND_VOICE && d && s && (kind != MVC_KIND_COPY || (MVC_IS(d) && !MVC_SUB(d) && !(s >> 34) && !(o >> 34)))) mvc_put(got, &got_n, &x);
        p += u;
        while (*p && *p != '|') p++;
    }
    have |= 1u << part;
    if (have != (1u << parts) - 1) return;
    qsort(got, got_n, sizeof(got[0]), mvc_cmp);
    AcquireSRWLockExclusive(&g_mv_lock);
    memcpy(g_mvc_host, got, sizeof(got[0]) * got_n); g_mvc_host_n = got_n; g_mvc_host_at = GetTickCount64();
    ReleaseSRWLockExclusive(&g_mv_lock);
    if (applied != hash) { applied = hash; g_mv_dirty = 1; conlog("~ link: private copies of moves from the host %u.%u.%u.%u: %d", ip >> 24, (ip >> 16) & 0xFF, (ip >> 8) & 0xFF, ip & 0xFF, got_n); }
}
