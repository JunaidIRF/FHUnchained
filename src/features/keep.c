/* keep.c (included by fhu_core.inc.c, 2026-12-27): what our own code remembers from one step of the fight to the next, for a fight that goes back.
 * On a LAN the game calculates a piece of time (FUN_140bee234(simulation, from, to), several a second) again whenever the other player's input comes late: its own state is then as it was before `from`. Ours has to
 * be too: a feat of another hero has "since when is it wanted, when was it done" (featanim.c, fa_who), a jump its end (fighters.c). It was not, so on the PC that joined Fury or the bomb of prop hunt's seeker
 * did something else than on the host, and the game went back ("Recovering game state", 12-27).
 * The work at a time begins with FUN_140bedc0c (hook_SimWork, props.c). If that time was done before, in another piece, all of it is done again: keep_work puts back what was remembered at its beginning. All in
 * the simulation's one thread. `fh_lan runs 1`, `0` writes down the order, `fh_lan keep 0` goes without (developer). */
#define KEEP_N 256
#define KEEP_FA offsetof(struct fa_who, want)
struct kept {
    uint32_t first, last;                          /* it was like this at the beginning of every time from first to last */
    LONG n;
    uint8_t fa[FA_MAX][sizeof(struct fa_who) - KEEP_FA];
    struct { uint32_t t, end; } jump[16];
};
static struct kept g_kept[KEEP_N], g_kept_now;     /* a ring */
static int g_kept_at, g_kept_have;                 /* the next place; how many there are */
static struct kept *kept_nr(int back) { return &g_kept[(g_kept_at + 2 * KEEP_N - 1 - back) % KEEP_N]; }      /* 0 = the last one */
static void keep_read(struct kept *k) {
    k->n = g_fa_n < FA_MAX ? g_fa_n : FA_MAX;
    for (LONG i = 0; i < k->n; i++) memcpy(k->fa[i], (uint8_t *)&g_fa[i] + KEEP_FA, sizeof(k->fa[i]));
    for (int i = 0; i < 16; i++) { k->jump[i].t = g_jump[i].t; k->jump[i].end = g_jump[i].end; }
}
static int keep_same(const struct kept *a, const struct kept *b) { return a->n == b->n && !memcmp(a->fa, b->fa, a->n * sizeof(a->fa[0])) && !memcmp(a->jump, b->jump, sizeof(a->jump)); }
static void keep_note(uint32_t t) {
    if (!mv_lan_active()) return;
    struct kept *l = g_kept_have ? kept_nr(0) : NULL;
    if (l && t <= l->last) return;
    keep_read(&g_kept_now);
    if (l && keep_same(l, &g_kept_now)) { l->last = t; return; }
    g_kept_now.first = g_kept_now.last = t;
    g_kept[g_kept_at] = g_kept_now;
    g_kept_at = (g_kept_at + 1) % KEEP_N;
    if (g_kept_have < KEEP_N) g_kept_have++;
}
static void keep_back(uint32_t from) {             /* everything from this time on is done again */
    if (!g_kept_have || g_keep_off || from > kept_nr(0)->last) return;
    while (g_kept_have > 1 && from <= kept_nr(1)->last) { g_kept_at = (g_kept_at + KEEP_N - 1) % KEEP_N; g_kept_have--; }
    struct kept *k = kept_nr(0);
    k->last = from;
    if (k->first > from) k->first = from;
    LONG n = g_fa_n < FA_MAX ? g_fa_n : FA_MAX;
    for (LONG i = 0; i < n; i++) {
        uint8_t *to = (uint8_t *)&g_fa[i] + KEEP_FA;
        if (i < k->n) memcpy(to, k->fa[i], sizeof(k->fa[i]));
        else { int bot = g_fa[i].bot; memset(to, 0, sizeof(k->fa[i])); g_fa[i].bot = bot; }        /* he came later */
    }
    for (int i = 0; i < 16; i++) if (g_jump[i].t && g_jump[i].t == k->jump[i].t) g_jump[i].end = k->jump[i].end;      /* (another jump may have come into the place) */
}
/* the work at the time t begins: the first time ever, or once more in another piece of time */
static void keep_work(uint32_t t) {
    static LONG run; static uint32_t at;
    if (run == g_sim_run && at == t) return;
    run = g_sim_run; at = t;
    keep_back(t);
    keep_note(t);
}
static void keep_reset(void) { g_kept_have = 0; }  /* the match is over, its time begins again */
