/* ---- what an attack leaves on who it hits: bleed or fire (2027-01-01) ----------------------------------------------
 * Included from moves.c after moveanim.c. "ability <id> effect <n>" (movesets files, fh_move set): 0 nothing, else one of the table. The ability's own BleedDamage is 0
 * everywhere, the game doesn't use it; its bleeds and its burning are modifiers, in the ability's list ModifiersToApply (+0x60: handles, counted in their +0xC;
 * FUN_140312624(list, count) makes it longer or shorter with the game's memory). So another modifier of the game goes in there, in the place of the one that was there.
 * The bleeds are in the files of their heroes' moves, the burning in one of the story's maps (features/props.c uses it, too).
 * LAN: as a value of the move editor it comes from the host; it is written when every PC has the modifier (movegate.c). */
#define FX_N 6
static const struct { const char *name; uint64_t id, file; int inner; } FX[FX_N] = {
    { "bleed, Nobushi's", 0x1ef05bc95ULL, 0x4a5ebc59ULL, 0 }, { "bleed, Peacekeeper's", 0x14a61f6e5ULL, 0x4ae37d0bULL, 0 }, { "bleed, Shaman's", 0xcca32592ULL, 0xc13529b0ULL, 0 },
    { "bleed, Valkyrie's", 0x8147f4bbULL, 0x4b61802cULL, 0 }, { "fire", 0x4d33ce40ULL, 0x14f561651ULL, 1 }, { "bleed, Peacekeeper's stab", 0x14bfece6cULL, 0x4ae37d0bULL, 0 } };
#define FX_FIRE 5                                  /* its number */
#define MVG_FX 0x2000000000000000ull
static uint8_t *g_fx_h[FX_N];                      /* their handles, one reference kept for good */
static uint8_t *g_fx_obj[FX_N];                    /* asked for its own parts already */
static struct { uint64_t ability; uint8_t k, bleeds, used; } g_fx_orig[256];      /* what the game has: the effect, CanBleed */
static int g_fx_orig_n;
static int dl_load(uint64_t id);                          /* features/dataload.c */
static int dl_load_inner(uint64_t head, uint64_t id);
static uint8_t *fx_handle(int i) {
    if (!g_fx_h[i]) g_fx_h[i] = ((uint8_t *(*)(void *, uint64_t, uint64_t))(g_game_base + 0x0076C654))(g_game_base + MV_RVA_HMGR, FX[i].id, 0);
    return g_fx_h[i];
}
static int g_fx_need, g_fx_ready;                  /* bits: asked for by a pass; here, with all it needs */
static int fx_have(int i) { g_fx_need |= 1 << i; return g_fx_ready >> i & 1; }
/* after a pass, without locks (loading a file can bring moves): what is asked for and isn't here is loaded, in a match */
static void fx_tick(void) {
    int was = g_fx_ready;
    for (int i = 0; i < FX_N; i++) {
        if (!(g_fx_need >> i & 1)) continue;
        uint8_t *h = fx_handle(i), *o = mva_handle_ok(h) ? *(uint8_t **)h : NULL;
        g_fx_ready &= ~(1 << i);
        if (!rd_ok(o, 0x118)) {
            g_fx_obj[i] = NULL;
            if (mvg_match_on()) { if (FX[i].inner) dl_load_inner(FX[i].file, FX[i].id); else dl_load(FX[i].file); }
            continue;
        }
        if (g_fx_obj[i] != o) { g_fx_obj[i] = o; ((void (*)(uint8_t *))(g_game_base + 0x014D30A8))(o); }
        if (((char (*)(uint8_t *))(g_game_base + 0x014D2FF0))(o)) g_fx_ready |= 1 << i;
    }
    if (g_fx_ready & ~was) { g_mv_dirty = 1; conlog("~ moves: effects of attacks loaded (%x of %x)", g_fx_ready, g_fx_need); }
}
/* the effect an ability has now (0 none of ours), *at its place in the list */
static int fx_now(uint8_t *ab, int *at) {
    uint32_t n = *(uint32_t *)(ab + 0x68) & 0x3FFF; uint8_t **l = *(uint8_t ***)(ab + 0x60);
    *at = -1;
    for (uint32_t j = 0; n <= 64 && j < n && mv_ptr_ok(l); j++) for (int i = 0; i < FX_N; i++) if (l[j] == fx_handle(i)) { *at = (int)j; return i + 1; }
    return 0;
}
static void fx_set(uint8_t *ab, int at, int k) {
    void (*resize)(uint8_t *, uint32_t, uint32_t) = (void (*)(uint8_t *, uint32_t, uint32_t))(g_game_base + 0x00312624);
    uint32_t n = *(uint32_t *)(ab + 0x68) & 0x3FFF;
    if (!k) {
        uint8_t **l = *(uint8_t ***)(ab + 0x60), *x = l[at];
        l[at] = l[n - 1]; l[n - 1] = x;
        resize(ab + 0x60, n - 1, 0);                 /* lets the last one go */
        return;
    }
    if (at < 0) { resize(ab + 0x60, n + 1, 0); at = (int)n; }
    uint8_t *volatile *l = *(uint8_t *volatile **)(ab + 0x60), *h = fx_handle(k - 1), *old = l[at];
    InterlockedIncrement((volatile LONG *)(h + 0xC));
    l[at] = h;
    InterlockedDecrement((volatile LONG *)(old + 0xC));      /* (never the last: ours have our reference, the empty one is the game's) */
}
/* one loaded ability; 1 = changed */
static int fx_apply(uint8_t *ab, uint64_t id, float val, int restore) {
    int at, k = fx_now(ab, &at), want = (int)val, o = 0;
    while (o < g_fx_orig_n && g_fx_orig[o].ability != id) o++;
    if (o == g_fx_orig_n) {
        if (restore || o >= (int)(sizeof(g_fx_orig) / sizeof(g_fx_orig[0]))) return 0;
        g_fx_orig[o].ability = id; g_fx_orig[o].k = (uint8_t)k; g_fx_orig[o].bleeds = ab[0xB7]; g_fx_orig_n++;
    }
    if (restore) want = g_fx_orig[o].k;
    if (want < 0 || want > FX_N || want == k) return 0;
    int have = !want || fx_have(want - 1), g = restore ? 0 : mvg_want(id ^ MVG_FX, want ? FX[want - 1].id : 1, have, 0);
    if (!have || !mvg_open_now(g)) return 0;         /* (the next pass: when it is loaded, on a LAN when everybody has it) */
    fx_set(ab, at, want);
    *(volatile uint8_t *)(ab + 0xB7) = restore ? g_fx_orig[o].bleeds : want && want != FX_FIRE ? 1 : g_fx_orig[o].bleeds;
    return 1;
}
/* for the tools: the effect now, or the game's own */
static int fx_value(uint8_t *node, int own) {
    uint8_t *ab = node ? mv_ability(node) : NULL; int at;
    if (!ab) return 0;
    for (int o = 0; own && o < g_fx_orig_n; o++) if (g_fx_orig[o].ability == *(uint64_t *)(ab + 0x18)) return g_fx_orig[o].k;
    return fx_now(ab, &at);
}
