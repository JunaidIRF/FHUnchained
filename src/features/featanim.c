/* featanim.c (included by featgive.c, 2026-12-23): the animation for a feat that is not one of the hero's own.
 *
 * A hero's moveset has a graph for each feat he can have (FEAT00028_FireFlask ...): it starts by an ActorFeatDecisionCondition ("feat <id> is pressed and possible",
 * FUN_1414893b0) and an ActorFeatClipEvent on the frame of the throw uses "feat <id>" (vf20 = FUN_1414d8798). Another feat never starts one, so it had no animation
 * (a fire flask left a Conqueror's hand without a throw). Here such a feat borrows the animation of the hero's own feat that comes closest (a throw for a
 * throw, a shout for a buff ...): when the game asks for that own feat and the answer is no, it is asked again about the borrowed one, with a copy of the
 * condition; the event gets the borrower's slot. So the animation, the moment, aiming and being hit out of it all work as with his own feats.
 * A throw, shot or aimed feat that another hero has (Kunai, Fire Bow, Javelin ...) gets that hero's own move (fa_main): one of the fighter's feat moves he doesn't need (a
 * shout, the "carrier") is replaced by it for this match (movereplace.c), and the feat is done with that. It has to be loaded, a few seconds; until then, and for bots, it
 * is his closest own one. In a LAN match all PCs change to it at the same moment: featlan.c.
 * Not every one of his animations is possible at every moment. So 0.2 s after the button any of his feats' will do, and after 0.5 s the feat is used without one
 * (ft_use_tick): a feat never does nothing. For one that is aimed that counts from when its target or place is confirmed.
 * Only while lock_feats is on, in the simulation step of every PC. Bots do it for place_feat. feat_anims.h: what every hero has. */
#include "feat_anims.h"
/* closest first (FEAT numbers) */
static const uint8_t FA_THROW[] = { 28, 6, 80, 61, 50, 33, 40, 43, 64, 18, 8, 116, 113, 112, 140, 75, 24, 171, 30, 83, 5, 29, 67, 13, 14, 12, 110, 79, 58, 98, 99, 1, 7, 0 };
static const uint8_t FA_BOW[] = { 83, 30, 24, 171, 122, 112, 28, 8, 50, 40, 43, 1, 2, 7, 0 };
static const uint8_t FA_PLACE[] = { 7, 1, 2, 60, 79, 115, 35, 11, 8, 28, 61, 0 };
static const uint8_t FA_BUFF[] = { 41, 66, 47, 56, 10, 32, 15, 9, 38, 81, 4, 22, 70, 42, 117, 121, 155, 153, 101, 100, 103, 126, 163, 134, 120, 68, 57, 21, 26, 20, 77, 82, 94, 89, 149, 96, 0 };
static const struct { const char *part; int feat; } FA_STORY[] = {        /* the story's feats that are one of the heroes' */
    { "Crossbow", 24 }, { "Longbow", 83 }, { "ArrowStorm", 1 }, { "Catapult", 7 }, { "FireStorm", 28 }, { "Firebow", 30 }, { "Javelin", 40 }, { "Kunai", 43 }, { "Kiai", 42 }, { "Rage", 32 }, { "Champions", 21 },
    { "PoisonTrap", 5 }, { "HuntersMark", 82 }, { "Fuse", 8 }, { "Shield", 41 }, { "Unblockable", 9 }, { "Bleed", 10 }, { "Motivate", 38 }, { "Second", 66 }, { "Focus", 66 },
    { "Curse", 82 }, { "Stampede", 38 },          /* Chilling Stare, Harsh Judgment: they mark somebody; Battlecry */
};
#define FA_MAX 64
struct fa_who { uint8_t *f; const uint8_t *own; uint32_t sec;
    uint32_t want[4], did[4], press[4]; uint8_t asked[4]; int by[4]; void *had[4]; int bot; uint32_t ev[4]; volatile int carrier[4]; volatile uint32_t from[4]; };      /* carrier: the feat move that stands for another hero's now, 0 = none */         /* for each slot, simulation times: since when it is asked for (0 = not), when an animation took it, and which one */
static struct fa_who g_fa[FA_MAX];                    /* fighters that were given feats this match */
static volatile LONG g_fa_n, g_fa_logs;
static int g_fa_on = 1;

static int fa_number(int i) {                     /* "H021_FEAT00089_..." -> 89, 0 = not one of the heroes' */
    const char *p = i >= 0 ? strstr(g_ft_feats[i].name, "FEAT0") : NULL;
    return p && p > g_ft_feats[i].name + 2 && !strncmp(p - 2, "EV", 2) ? 0 : p ? atoi(p + 4) : 0;
}
static int fa_has(const uint8_t *own, int n) { for (; n && *own; own++) if (*own == n) return 1; return 0; }
/* attacks, teleports ...: they don't always begin (at an enemy only, not locked on ...), measured. Neither a stand-in nor a carrier. own: a list of g_ft_anims */
static int fa_unfit(const uint8_t *own, int n) { return fa_has(((const struct ft_anims *)(own - offsetof(struct ft_anims, feat)))->no, n); }
static struct { const uint8_t *own; uint8_t carrier, feat; } g_fa_car[32];     /* (append only during a match) */
static volatile LONG g_fa_cars;
static int fa_story(int n) { for (size_t k = 0; k < sizeof(FA_STORY) / sizeof(FA_STORY[0]); k++) if (FA_STORY[k].feat == n) return 1; return 0; }
static volatile LONG g_fal_n;                       /* featlan.c */
static int fal_taken(const uint8_t *own, int n, uint32_t now);
static int fa_taken(const uint8_t *own, int n) {
    for (LONG i = 0; i < g_fa_cars; i++) if (g_fa_car[i].own == own && g_fa_car[i].carrier == n) return 1;
    return g_fal_n && fal_taken(own, n, sim_time());
}
/* the number of the feat it is or stands for (the story's Kunai: 43), 0 = none */
static int fa_wanted(int i) {
    int n = fa_number(i);
    for (size_t k = 0; !n && i >= 0 && k < sizeof(FA_STORY) / sizeof(FA_STORY[0]); k++) if (ft_has(g_ft_feats[i].name, FA_STORY[k].part)) n = FA_STORY[k].feat;
    return n;
}
static const uint8_t *fa_list(uint8_t *d, int i) {    /* what kind it is */
    uint8_t *aim = ((uint8_t *(*)(void *))(g_game_base + 0x0161F724))(d);
    return aim && (aim[0x12c] || aim[0x12d]) ? FA_PLACE
        : ft_has(g_ft_feats[i].name, "bow") ? FA_BOW
        : ((void *(*)(void *))(g_game_base + 0x0161FA94))(d) || ((char (*)(void *))(g_game_base + 0x0161F74C))(d) ? FA_THROW : FA_BUFF;
}
/* which of the hero's own feat animations the feat (its descriptor) gets, 0 = none; is it one of his own: *mine */
static int fa_pick(const uint8_t *own, uint8_t *d, int *mine) {
    int i = ft_index(*(uint64_t *)(d + 0x18)), n = fa_number(i);
    *mine = n && fa_has(own, n);
    if (*mine || i < 0 || !own[0]) return 0;
    n = fa_wanted(i);
    if (fa_has(own, n) && !fa_taken(own, n)) return n;
    for (const uint8_t *list = fa_list(d, i); *list; list++) if (fa_has(own, *list) && !fa_taken(own, *list) && !fa_unfit(own, *list)) return *list;
    for (int k = 0; own[k]; k++) if (!fa_taken(own, own[k]) && !fa_unfit(own, own[k])) return own[k];
    return 0;
}
static uint8_t *fhu_handler_of(uint8_t *f);
static uint8_t *om_set_of(uint8_t *f);            /* oldmoves.c */
static const uint8_t *fa_own_of(uint64_t rootset) { for (size_t k = 0; k < sizeof(g_ft_anims) / sizeof(g_ft_anims[0]); k++) if (g_ft_anims[k].rootset == rootset) return g_ft_anims[k].feat; return NULL; }
static const uint8_t *fa_own(uint8_t *f) {        /* what his moveset has; NULL = unknown (the launch-era ones, the guardian's ...) */
    uint8_t *rs = om_set_of(f), *h = rs ? NULL : fhu_handler_of(f);
    if (!rs) rs = h && rd_ok(h, 0x60) ? *(uint8_t **)(h + 0x58) : NULL;
    if (!rs || !rd_ok(rs, 0x20)) return NULL;
    return fa_own_of(*(uint64_t *)(rs + 0x18));
}
static const struct fa_who *fa_find(uint8_t *f) { for (LONG i = 0; i < g_fa_n && i < FA_MAX; i++) if (g_fa[i].f == f) return &g_fa[i]; return NULL; }
/* simulation step of every PC (ft_use_tick), for a hero who has a given feat: which moveset he has, looked at again every second.
 * From the simulation and not from give_feat, which only runs on the host: every PC has to come to the same animation. */
static void fa_seen(uint8_t *f, uint32_t now) {
    static const uint8_t none[] = { 0 };
    struct fa_who *w = (struct fa_who *)fa_find(f);
    if (w && w->sec == now / 1000) return;
    const uint8_t *own = fa_own(f);
    if (!own) own = none;
    if (own == none && (!w || w->own != none)) conlog("~ feats: a fighter's moveset has no known feat animations");
    if (w) { w->own = own; w->sec = now / 1000; return; }
    w = &g_fa[g_fa_n % FA_MAX];                   /* full: over the oldest one */
    memset(w, 0, sizeof(*w));
    w->own = own; w->sec = now / 1000; w->bot = fi_kind(f) != 1;
    MemoryBarrier();
    w->f = f;
    InterlockedIncrement(&g_fa_n);
}
static uint64_t fa_rootset(const uint8_t *own) { for (size_t k = 0; k < sizeof(g_ft_anims) / sizeof(g_ft_anims[0]); k++) if (g_ft_anims[k].feat == own) return g_ft_anims[k].rootset; return 0; }
static void fa_carry(const uint8_t *own, int carrier, uint64_t move) {   /* all moves of this feat <- move, 0 = their own again */
    uint64_t rs = fa_rootset(own);
    for (size_t k = 0; k < sizeof(g_ft_moves) / sizeof(g_ft_moves[0]); k++) if (g_ft_moves[k].rootset == rs && g_ft_moves[k].feat == carrier) mvr_feat_replace(g_ft_moves[k].move, move);
}
static int fa_carried(const uint8_t *own, int carrier, uint64_t move) {       /* is it loaded and in effect? */
    uint64_t rs = fa_rootset(own);
    int yes = 0;
    AcquireSRWLockShared(&g_mvr_lock);
    const struct mvr_tab *t = g_mvr_tab;
    for (int i = 0; t && i < MV_REPL_TAB && !yes; i++)
        if (t->e[i].d && t->e[i].s) for (size_t k = 0; k < sizeof(g_ft_moves) / sizeof(g_ft_moves[0]); k++)
            if (g_ft_moves[k].rootset == rs && g_ft_moves[k].feat == carrier && *(uint64_t *)(t->e[i].d + 0x18) == g_ft_moves[k].move && *(uint64_t *)(t->e[i].s + 0x18) == move) yes = 1;
    ReleaseSRWLockShared(&g_mvr_lock);
    return yes;
}
/* is it the move of a feat in one of his slots? */
static int fa_wants(const uint8_t *st, int o) {
    for (int s = 0; s < 4; s++) { uint8_t *d = *(uint8_t **)(st + s * 0x1e0 + 0x1a0); if (d && (st[s * 0x1e0 + 0x1d5] & 8) && rd_ok(d, 0x460) && fa_wanted(ft_index(*(uint64_t *)(d + 0x18))) == o) return 1; }
    return 0;
}
static int fa_need(const uint8_t *own, const uint8_t *q);
/* does a slot still have the feat this carrier stands for (feat; 0 = only while it is done with it), or was it done a moment ago? */
static int fa_in_use(const uint8_t *own, int carrier, int feat) {
    uint32_t now = sim_seen();
    for (LONG i = 0; i < g_fa_n && i < FA_MAX; i++)
        for (int s = 0; g_fa[i].own == own && s < 4; s++) {
            if (g_fa[i].carrier[s] == carrier || (g_fa[i].by[s] == carrier && now - g_fa[i].did[s] < 5000)) return 1;
            uint8_t *st = feat && !g_fa[i].bot && fi_is_fighter(g_fa[i].f) ? fi_part(g_fa[i].f, 0x34) : NULL;
            if (st && fa_need(own, st + s * 0x1e0) == feat) return 1;          /* (it is still loading) */
        }
    return 0;
}
/* what the other hero has in his hand meanwhile (the bow, the javelin) is an effect of his own effect table (3_ACT_<hero>__FX, in the file of his body): the fighter's own table gets it too (fa_fx_tick) */
static const struct { uint64_t rootset, head, table; } FA_FX[] = {
    { 0x44AF4475, 0x41A854AA, 0x450A6866 },        /* Orochi */
    { 0xBEF748CC, 0xBCFFED3A, 0xBEBACD4D },        /* Aramusha */
    { 0x4B61802C, 0x4AA1408D, 0x4AA142C8 },        /* Valkyrie */
    { 0x4AE87282, 0x4A9EAA34, 0x450A685C },        /* Lawbringer */
};
static int fa_fx_of(uint64_t move) {               /* index into FA_FX, -1 = none */
    for (size_t k = 0; k < sizeof(g_ft_moves) / sizeof(g_ft_moves[0]); k++) if (g_ft_moves[k].move == move)
        for (int i = 0; i < (int)(sizeof(FA_FX) / sizeof(FA_FX[0])); i++) if (FA_FX[i].rootset == g_ft_moves[k].rootset) return i;
    return -1;
}
static uint64_t fa_source(int n) { for (size_t k = 0; k < sizeof(g_ft_source) / sizeof(g_ft_source[0]); k++) if (g_ft_source[k].feat == n) return g_ft_source[k].move; return 0; }
static void fa_load_fx(uint64_t src) { int e = fa_fx_of(src); if (e >= 0) dl_load_inner(FA_FX[e].head, FA_FX[e].table); }
#include "featlan.c"
#define FXT_VT 0x03380FE0                         /* FXTable: +0x20 its entries, +0x50 its type; an entry: +0x18 what it answers (a selector: +8 the definition, for kind 0xAF = a custom one), +8 the kind */
static struct fx_more { uint8_t *h, *t, **old, **arr; uint32_t raw; int mask, seen; uint8_t *src[4]; } g_fxm[16];
static int g_fxm_n;
static uint8_t **fxt_list(const uint8_t *o, uint32_t *n) {                 /* an array of the engine: pointer, count (14 bits) */
    *n = *(uint32_t *)(o + 8) & 0x3FFF;
    uint8_t **p = *(uint8_t ***)o;
    if (*n && !rd_ok(p, *n * 8)) *n = 0;
    return p;
}
static uint8_t *fxt_of(uint8_t *h) { uint8_t *t = rd_ok(h, 0x10) ? *(uint8_t **)h : NULL; return rd_ok(t, 0xA0) && *(uint8_t **)t == g_game_base + FXT_VT ? t : NULL; }
static uint8_t *fxt_custom(uint8_t *e) {                                   /* the custom definition an entry answers, NULL = one of the events every hero has (parry, block, dodge ...) */
    uint8_t *s = rd_ok(e, 0x60) && *(uint32_t *)(e + 8) == 0xAF ? *(uint8_t **)(e + 0x18) : NULL;
    return rd_ok(s, 0x10) ? *(uint8_t **)(s + 8) : NULL;
}
static void fxt_hold(uint8_t *h, int on) {                                 /* it stays loaded as long as we hold it, counted the way the game does */
    if (on) { InterlockedIncrement((volatile LONG *)(h + 0xC)); return; }
    if (!(InterlockedDecrement((volatile LONG *)(h + 0xC)) & 0xC0FFFFFF)) ((void (*)(void *, void *))(g_game_base + 0x0076C95C))(g_game_base + 0x03E85C60, h);
}
static void fxt_take_out(int i) {
    struct fx_more *m = &g_fxm[i];
    *(volatile uint32_t *)(m->t + 0x28) = m->raw;                          /* the smaller count first */
    MemoryBarrier();
    *(uint8_t **volatile *)(m->t + 0x20) = m->old;
    mvl_free_later(m->arr, NULL, NULL);
    for (int k = 0; k < 4; k++) if (m->src[k]) fxt_hold(m->src[k], 0);
    fxt_hold(m->h, 0);
    g_fxm[i] = g_fxm[--g_fxm_n];
}
/* his own table (h) gets the entries of these tables (mask: FA_FX) that answer a custom event none of his tables (all) answers */
static void fxt_put_in(uint8_t *h, int mask, uint8_t *const *src, uint8_t **all, uint32_t nall) {
    struct fx_more m = { .h = h, .t = fxt_of(h), .mask = mask, .seen = 1 };
    uint32_t n, k, more = 0;
    m.raw = *(uint32_t *)(m.t + 0x28);
    m.old = fxt_list(m.t + 0x20, &n);
    if (!n || n > 400 || !(m.arr = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (n + 200) * 8))) return;
    memcpy(m.arr, m.old, n * 8);
    for (int s = 0; s < 4; s++) {
        uint8_t *st = src[s] ? fxt_of(src[s]) : NULL, **e;
        uint32_t en;
        if (!st) continue;
        e = fxt_list(st + 0x20, &en);
        fxt_hold(m.src[s] = src[s], 1);
        for (k = 0; k < en && more < 200; k++) {
            uint8_t *def = fxt_custom(e[k]);
            int has = !def;
            for (uint32_t a = 0; a < nall && !has; a++) {
                uint8_t *at = fxt_of(all[a]), **ae;
                uint32_t an = 0;
                if (at) ae = fxt_list(at + 0x20, &an);
                for (uint32_t j = 0; j < an && !has; j++) has = fxt_custom(ae[j]) == def;
            }
            for (uint32_t j = 0; j < more && !has; j++) has = fxt_custom(m.arr[n + j]) == def;
            if (!has) m.arr[n + more++] = e[k];
        }
    }
    fxt_hold(h, 1);
    g_fxm[g_fxm_n++] = m;
    *(uint8_t **volatile *)(m.t + 0x20) = m.arr;                           /* the longer list first, then the count */
    MemoryBarrier();
    *(volatile uint32_t *)(m.t + 0x28) = (m.raw & 0xF0000000) | (n + more) << 14 | (n + more);
    conlog("~ feats: a hero's effect table %llx has %u more effect(s) of other heroes' feats", (unsigned long long)*(uint64_t *)(m.t + 0x18), more);
}
/* As long as he has the feats: the bow is asked for in the first step of the move, a table that came with the move was too late for it (12-26: no bow in his hand, except shortly after another feat of the
 * same hero). And not the whole table: the parry, block and dodge effects in it would come twice. */
static void fa_fx_tick(void) {                     /* main thread, every frame */
    static DWORD at;
    DWORD now = GetTickCount();
    int in = (g_fa_cars || g_fal_n) && mods_in_match();
    if ((!in && !g_fxm_n) || (in && now - at < 100)) return;
    at = now;
    for (int i = 0; i < g_fxm_n; i++) g_fxm[i].seen = 0;
    for (LONG i = 0; in && i < g_fa_n && i < FA_MAX; i++) {
        struct fa_who *w = &g_fa[i];
        uint8_t *src[4] = { 0 };
        int mask = 0;
        for (int s = 0; s < 4; s++) {
            int c = w->carrier[s], x = -1, k;
            if (!c) continue;
            for (LONG j = 0; j < g_fa_cars; j++) if (g_fa_car[j].own == w->own && g_fa_car[j].carrier == c) x = fa_fx_of(fa_source(g_fa_car[j].feat));
            for (LONG j = 0; j < g_fal_n; j++) if (g_fal[j].own == w->own && g_fal[j].carrier == c) x = fa_fx_of(fa_source(g_fal[j].feat));
            for (k = 0; x >= 0 && k < g_dl_n && !(g_dl[k].id == FA_FX[x].head && g_dl[k].state == 1); k++) { }
            if (x < 0 || k >= g_dl_n || !fxt_of(g_dl[k].h)) continue;
            src[x] = g_dl[k].h; mask |= 1 << x;
        }
        if (!mask || !fi_is_fighter(w->f)) continue;
        uint8_t *ent = ((uint8_t *(*)(void *))(*(void ***)w->f)[5])(w->f);          /* his Entity (FUN_141548b98) */
        uint8_t *c = rd_ok(ent, 0x100) ? ((uint8_t *(*)(void *, void *))(g_game_base + 0x01067E70))(ent, ((void *(*)(void))(g_game_base + 0x010C831C))()) : NULL;      /* his FeedbackComponent: +0x30 his tables */
        uint32_t n = 0;
        uint8_t **all = rd_ok(c, 0x60) ? fxt_list(c + 0x30, &n) : NULL, *own = NULL;
        int type = 0, k;
        for (k = 0; k < 4; k++) if (src[k]) type = *(int *)(fxt_of(src[k]) + 0x50);
        for (uint32_t a = 0; a < n && !own; a++) { uint8_t *t = fxt_of(all[a]); if (t && *(int *)(t + 0x50) == type) own = all[a]; }
        if (!own) continue;
        for (k = 0; k < 4; k++) if (src[k] == own) { mask &= ~(1 << k); src[k] = NULL; }
        for (k = 0; k < g_fxm_n && g_fxm[k].h != own; k++) { }
        if (k < g_fxm_n && (g_fxm[k].mask | mask) != g_fxm[k].mask) {               /* one more hero's feat */
            for (int s = 0; s < 4; s++) if (!src[s] && g_fxm[k].src[s]) { src[s] = g_fxm[k].src[s]; mask |= 1 << s; }
            fxt_take_out(k); k = g_fxm_n;
        }
        if (k < g_fxm_n) g_fxm[k].seen = 1;
        else if (mask && g_fxm_n < 16) fxt_put_in(own, mask, src, all, n);
    }
    for (int i = 0; i < g_fxm_n; i++) if (!g_fxm[i].seen) fxt_take_out(i--);
}
/* the feat whose move he would need from another hero for what is in this slot (st: his feat state), 0 = he has his own */
static int fa_need(const uint8_t *own, const uint8_t *q) {
    uint8_t *d = *(uint8_t **)(q + 0x1a0);
    if (!own || !own[0] || !d || !(q[0x1d5] & 8) || !rd_ok(d, 0x460) || !d[0x439]) return 0;
    int x = ft_index(*(uint64_t *)(d + 0x18)), n = fa_wanted(x), buffs = 0;
    if (fa_list(d, x) == FA_BUFF && (!n || fa_has(FA_BUFF, n) || !fa_source(n))) {      /* (a trap isn't aimed either, but is no shout.) Any shout of his will do. Some heroes have none at all (Zhanhu, Nuxia): then he gets one */
        for (int k = 0; FA_BUFF[k]; k++) buffs += fa_has(own, FA_BUFF[k]) && !fa_taken(own, FA_BUFF[k]);
        if (buffs) return 0;
        if (!n || !fa_source(n)) n = 38;
    }
    return n && fa_source(n) && !fa_has(own, n) ? n : 0;
}
/* how many slots have a feat that isn't his and is done with one of his own moves, or would be if the last one left weren't taken for it */
static int fa_stands_in(const uint8_t *own, const uint8_t *st) {
    int r = 0;
    for (int s = 0; s < 4; s++) {
        const uint8_t *q = st + s * 0x1e0;
        uint8_t *d = *(uint8_t **)(q + 0x1a0);
        if (!d || !(q[0x1d5] & 8)) r++;            /* (one can still come into it) */
        else if (rd_ok(d, 0x460) && d[0x439] && !fa_has(own, fa_number(ft_index(*(uint64_t *)(d + 0x18))))) {
            int n = fa_need(own, q), has = 0;
            for (LONG k = 0; k < g_fa_cars; k++) has |= g_fa_car[k].own == own && g_fa_car[k].feat == n && g_fa_car[k].carrier;
            for (LONG k = 0; k < g_fal_n; k++) has |= g_fal[k].own == own && g_fal[k].feat == n;
            r += !n || !has;
        }
    }
    return r;
}
/* one of his feat moves that no slot needs; the last one only if nothing else needs it (fa_stands_in): best a shout that no feat of the story is done with, worst something that one is done with. 0 = none */
static int g_fa_force;                             /* developer (fh_feat carrier <n>): this one, to try it out */
static int fa_choose(const uint8_t *own, const uint8_t *st) {
    if (g_fa_force) return fa_has(own, g_fa_force) ? g_fa_force : 0;
    int left = 0, best = 0, c = 0, buffs = 0;
    for (int k = 0; FA_BUFF[k]; k++) buffs += fa_has(own, FA_BUFF[k]) && !fa_taken(own, FA_BUFF[k]);
    for (int k = 0; own[k]; k++) {
        int o = own[k], rank = (fa_story(o) ? 0 : 2) + (fa_has(FA_BUFF, o) && buffs > 1 ? 1 : 0) + 1;
        if (fa_taken(own, o) || fa_wants(st, o) || fa_unfit(own, o)) continue;
        left++;
        if (rank > best) { best = rank; c = o; }
    }
    return left >= 2 || (left && fa_stands_in(own, st) <= 1) ? c : 0;
}
/* alone: the carrier for feat n, now */
static int fa_ask(const uint8_t *own, const uint8_t *st, int n) {
    int c, e = -1;
    for (LONG k = 0; k < g_fa_cars; k++) if (g_fa_car[k].own == own && g_fa_car[k].feat == n && g_fa_car[k].carrier) return g_fa_car[k].carrier;
    for (LONG k = 0; k < g_fa_cars && e < 0; k++) if (!g_fa_car[k].carrier) e = (int)k;
    if ((c = fa_choose(own, st)) && (e >= 0 || g_fa_cars < 32)) {
        int add = e < 0;
        if (add) e = (int)g_fa_cars;
        g_fa_car[e].own = own; g_fa_car[e].carrier = (uint8_t)c; g_fa_car[e].feat = (uint8_t)n;
        if (add) InterlockedIncrement(&g_fa_cars);
    } else {                                       /* one whose feat is gone */
        e = -1;
        for (LONG k = 0; k < g_fa_cars && e < 0; k++)
            if (g_fa_car[k].carrier && g_fa_car[k].own == own && !fa_in_use(own, g_fa_car[k].carrier, g_fa_car[k].feat)) { e = (int)k; c = g_fa_car[k].carrier; g_fa_car[k].feat = (uint8_t)n; }
        if (e < 0) return 0;
    }
    fa_carry(own, c, fa_source(n));
    fa_load_fx(fa_source(n));
    conlog("~ feats: FEAT%05d from another hero, in place of FEAT%05d", n, c);
    return c;
}
/* main thread: another hero's move for the feats that need one */
static void fa_main(void) {
    fa_fx_tick();
    static ULONGLONG next;
    ULONGLONG t = GetTickCount64();
    if (!g_ft_lock || !g_fa_n || !g_fa_on || t < next || !mods_in_match()) return;
    next = t + 250;
    int lan = fal_active();
    if (lan) { prop_hook(); fal_tick(); }          /* (keep.c: the memory of a fight that goes back) */
    if (g_link_role == 2) return;                  /* the host chooses */
    for (LONG i = 0; i < g_fa_n && i < FA_MAX; i++) {
        struct fa_who *w = &g_fa[i];
        uint8_t *st = w->f && !w->bot && w->own && w->own[0] && fi_is_fighter(w->f) ? fi_part(w->f, 0x34) : NULL;
        for (int s = 0; st && s < 4; s++) {
            const uint8_t *q = st + s * 0x1e0;
            if (w->carrier[s]) continue;
            uint8_t *d = *(uint8_t **)(q + 0x1a0);
            int own = d && (q[0x1d5] & 8) && rd_ok(d, 0x460) ? fa_wanted(ft_index(*(uint64_t *)(d + 0x18))) : 0;
            if (!lan && own && fa_has(w->own, own) && fa_taken(w->own, own) && !fa_in_use(w->own, own, 0)) {      /* he has it himself, but it stands for something else: given back */
                for (LONG k = 0; k < g_fa_cars; k++) if (g_fa_car[k].own == w->own && g_fa_car[k].carrier == own) { g_fa_car[k].carrier = 0; g_fa_car[k].feat = 0; }
                fa_carry(w->own, own, 0);
                conlog("~ feats: FEAT%05d is his own again", own);
            }
            int n = fa_need(w->own, q), c;
            if (!n) continue;
            if (lan) { fal_ask(w->own, fa_choose(w->own, st), n); continue; }          /* in use from the time all PCs agree on: fa_changed */
            if ((c = fa_ask(w->own, st, n)) && fa_carried(w->own, c, fa_source(n))) w->carrier[s] = c;
        }
    }
}
static void fa_reset(void) {                       /* a new match (main thread) */
    mvr_feat_clear();
    fal_reset();
    g_fa_cars = 0;
    g_fa_n = 0; memset(g_fa, 0, sizeof(g_fa));
}
/* fi_part(f, 0x34) without its checks (they cost too much for the many conditions of a step): f is a fighter of this match */
static uint8_t *fa_state(uint8_t *f) {
    if (*(uint8_t **)f != g_game_base + FI_FIGHTER_VT) return NULL;
    uint8_t *lay = *(uint8_t **)(f + 0x998), *st = *(uint8_t **)(f + 0xa28);
    return lay && st ? st + *(uint32_t *)(*(uint8_t **)(lay + 8) + (uint64_t)*(uint32_t *)(lay + 0x34) * 0xc0 + 0x84) : NULL;
}
/* a feat state (4 slots): whose is it? The simulation has more than one copy of a fighter's state, so by what is in the slots */
static const struct fa_who *fa_of_state(uint8_t *st) {
    for (LONG i = 0; i < g_fa_n && i < FA_MAX; i++) {
        uint8_t *own = fa_state(g_fa[i].f);
        int same = own != NULL;
        for (int s = 0; s < 4 && same; s++) same = *(void **)(own + s * 0x1e0 + 0x1a0) == *(void **)(st + s * 0x1e0 + 0x1a0);
        if (same) return &g_fa[i];
    }
    return NULL;
}
/* simulation: the carrier for slot s, once its time has come */
static int fa_carrier(const struct fa_who *w, int s) { return w->carrier[s] && sim_time() >= w->from[s] ? w->carrier[s] : 0; }
static int fa_pick_for(const struct fa_who *w, int s, uint8_t *d, int *mine) { int n = fa_pick(w->own, d, mine), c = fa_carrier(w, s); return c && !*mine ? c : n; }
/* the slot whose feat borrows the animation of feat number n, -1 = none; the pressed one first */
static int fa_slot(const struct fa_who *w, uint8_t *st, int n, int pressed) {
    int r = -1, mine;
    uint32_t now = sim_time();
    for (int s = 0; s < 4; s++) {
        uint8_t *q = st + s * 0x1e0, *d = *(uint8_t **)(q + 0x1a0);
        if (!d || !(q[0x1d5] & 8) || !d[0x439]) continue;
        if (fa_pick_for(w, s, d, &mine) != n && !(w->by[s] == n && now - w->did[s] < 4000) && (mine || !w->want[s] || now - w->want[s] < 200 || !fa_has(w->own, n) || fa_taken(w->own, n) || fa_unfit(w->own, n))) continue;
        if (s == pressed || (q[0x1d6] & 0xe)) return s;
        if (r < 0) r = s;
    }
    return r;
}

typedef uint64_t (*pfn_FeatCond)(uint8_t *cond, uint8_t *in, uint8_t *st, void *ctx);
static pfn_FeatCond orig_FeatCond;
static uint64_t hook_FeatCond(uint8_t *cond, uint8_t *in, uint8_t *st, void *ctx) {
    uint64_t r = orig_FeatCond(cond, in, st, ctx);
    if (g_fa_on == 2 && g_fa_n && fa_of_state(st)) {      /* developer (fh_feat anim 2): every condition once */
        static uint8_t *volatile seen[512]; static volatile LONG k;
        LONG i = 0;
        while (i < k && seen[i & 511] != cond) i++;
        if (i == k && k < 512) { seen[k] = cond; InterlockedIncrement(&k); conlog("~ feats: condition %p: who %d how %d feat %d (%llx) +8 %08x %08x +10 %08x %08x +1c %08x +24 %08x +30 %d want %d active %d possible %d target %d +44 %d state %d -> %d", (void *)cond, *(int *)(cond + 0x18), *(int *)(cond + 0x20),
            fa_number(ft_index(*(uint64_t *)(cond + 0x28))), (unsigned long long)*(uint64_t *)(cond + 0x28), *(uint32_t *)(cond + 8), *(uint32_t *)(cond + 12), *(uint32_t *)(cond + 16), *(uint32_t *)(cond + 20), *(uint32_t *)(cond + 0x1c), *(uint32_t *)(cond + 0x24),
            *(int *)(cond + 0x30), *(int *)(cond + 0x34), *(int *)(cond + 0x38), *(int *)(cond + 0x3c), *(int *)(cond + 0x40), *(int *)(cond + 0x44), *(int *)(cond + 0x48), (int)(r & 0xff)); }
    }
    if ((r & 0xff) || !g_fa_n || !g_fa_on || !in || !st || *(int *)(cond + 0x18) != 0 || *(int *)(cond + 0x20) != 0 || !rule_extra_now(RX_FEATS)) return r;     /* about himself, a feat by its id */
    uint64_t id = *(uint64_t *)(cond + 0x28);
    int n = fa_number(ft_index(id));
    if (!n) return r;
    for (int s = 0; s < 4; s++) { uint8_t *q = st + s * 0x1e0, *d = *(uint8_t **)(q + 0x1a0); if (d && *(uint64_t *)(d + 0x18) == id && (q[0x1d5] & 8)) return r; }   /* he has that one himself */
    const struct fa_who *w = fa_of_state(st);
    int s = w ? fa_slot(w, st, n, in[0x1c] & 7) : -1;
    if (s < 0) return r;
    uint8_t c[0xa8] __attribute__((aligned(16)));
    memcpy(c, cond, sizeof(c));
    *(uint64_t *)(c + 0x28) = *(uint64_t *)(*(uint8_t **)(st + s * 0x1e0 + 0x1a0) + 0x18);
    *(int *)(c + 0x48) = 0;                        /* StateMachineStatus: a trap's asks for a state only its own feat has */
    *(int *)(c + 0x40) = 1;                        /* TargetingState: the target or place is confirmed, if the feat needs one (a shout's condition doesn't ask) */
    if (w->bot) st[s * 0x1e0 + 0x1d5] |= 4;        /* "its own condition is met": the game works that out for players only */
    r = orig_FeatCond(c, in, st, ctx);
    if (r & 0xff) { struct fa_who *v = (struct fa_who *)w; v->did[s] = sim_time(); v->by[s] = n; }
    if ((r & 0xff) && InterlockedIncrement(&g_fa_logs) <= 200) conlog("~ feats: slot %d is done with the animation of FEAT%05d", s + 1, n);
    return r;
}
typedef uint32_t (*pfn_FeatEvent)(uint8_t *ev, uint8_t *f);
static pfn_FeatEvent orig_FeatEvent;
static uint32_t hook_FeatEvent(uint8_t *ev, uint8_t *f) {
    uint8_t *d = *(uint8_t **)(ev + 0x38);
    const struct fa_who *w = g_fa_n && g_fa_on && d && *(int *)(ev + 0x20) == 0 && rule_extra_now(RX_FEATS) ? fa_find(f) : NULL;
    uint8_t *st = w ? fa_state(f) : NULL;
    if (!st) return orig_FeatEvent(ev, f);
    for (int s = 0; s < 4; s++) if (*(uint8_t **)(st + s * 0x1e0 + 0x1a0) == d && (st[s * 0x1e0 + 0x1d5] & 8)) return orig_FeatEvent(ev, f);
    int n = fa_number(ft_index(*(uint64_t *)(d + 0x18))), s = -1;
    uint32_t t = sim_time();
    for (int k = 0; k < 4; k++) if (n && w->by[k] == n && w->did[k] && t - w->did[k] < 4000 && (s < 0 || w->did[k] > w->did[s])) s = k;      /* the one it began for: its second event is not another slot's */
    if (s < 0) s = fa_slot(w, st, n, f[0xAE0 + 0x1c] & 7);
    for (int k = 0; s < 0 && k < 4; k++) if (w->did[k] && sim_time() - w->did[k] < 4000 && fa_carrier(w, k) && w->by[k] == w->carrier[k]) s = k;      /* another hero's move: its event asks for his feat */
    if (s < 0) return orig_FeatEvent(ev, f);
    if (*(int *)(ev + 0x34) == 1) {                /* some have two events that use it (Kensei's FEAT00038): only the first, or a flask costs two */
        struct fa_who *v = (struct fa_who *)w;
        uint32_t now = sim_time();
        if (now > v->ev[s] && now - v->ev[s] < 1500) return 1;
        v->ev[s] = now;
    }
    uint8_t c[0x40] __attribute__((aligned(16)));
    memcpy(c, ev, sizeof(c));
    *(int *)(c + 0x20) = 1; *(int *)(c + 0x30) = s;          /* the feat in slot s instead of a certain one */
    if (InterlockedIncrement(&g_fa_logs) <= 200) conlog("~ feats: at %u the throw: slot %d (action %d)", sim_time(), s + 1, *(int *)(ev + 0x34));
    return orig_FeatEvent(c, f);
}
/* slot s is asked for (pressed, or its place is confirmed) or was a moment ago: 0 = an animation of his does it or still may, 1 = use it without one now */
static int fa_direct(uint8_t *f, uint8_t *d, uint32_t s, int bot, int asked, uint32_t now) {
    struct fa_who *w = g_fa_on ? (struct fa_who *)fa_find(f) : NULL;
    int mine;
    if (!w || (!fa_pick_for(w, (int)s, d, &mine) && !mine)) return asked;
    if (mine && !bot) {                            /* the game does it when he pressed for it. Placed by a mod (place_feat) nobody pressed: then from here */
        int fresh = asked && !w->asked[s];         /* confirmed in this step ("confirmed" stays set for a while after the use) */
        w->asked[s] = (uint8_t)(asked != 0);
        if (!asked) w->want[s] = 0;
        else if (fresh && !(w->press[s] && now - w->press[s] < 20000)) w->want[s] = now;
        else if (w->want[s] && now - w->want[s] > 2000) w->want[s] = 0;                    /* it can't be used now (cooldown ...) */
        return w->want[s] && now - w->want[s] >= 300;
    }
    if (w->want[s] && (now < w->want[s] || now - w->want[s] > 2000)) w->want[s] = 0;
    if (asked && !w->want[s] && now - w->did[s] > 1500) w->want[s] = now;
    if (!w->want[s]) return 0;
    if (w->did[s] && w->did[s] + 200 >= w->want[s]) { w->want[s] = 0; return 0; }
    return now - w->want[s] >= (mine ? 1500u : 500u);          /* (a bot's own feat: the game starts it by itself, if it can) */
}
static void fa_pressed(uint8_t *f, uint32_t s, uint32_t now) { struct fa_who *w = (struct fa_who *)fa_find(f); if (w) w->press[s] = now; }
static void fa_used(uint8_t *f, uint32_t s, uint32_t now) {      /* not again for 1.5 s (the slot still says "asked for" for a while) */
    struct fa_who *w = (struct fa_who *)fa_find(f); if (w) { w->want[s] = 0; w->did[s] = now; } }
/* another feat came into slot s: "target confirmed" of the one before is still set there, and the new one would go off at once */
static void fa_changed(uint8_t *f, uint8_t *q, uint32_t s) {
    struct fa_who *w = (struct fa_who *)fa_find(f);
    void *d = *(void **)(q + 0x1a0);
    if (!w) return;
    if (w->had[s] != d) {
        w->had[s] = d; w->want[s] = w->did[s] = w->ev[s] = w->press[s] = 0; w->asked[s] = 0; w->by[s] = 0; w->carrier[s] = 0; w->from[s] = 0;
        q[0x1d6] &= (uint8_t)~0xe;
    }
    if (g_fal_n && !w->bot && !w->carrier[s]) {    /* a LAN match: from the step on that every PC was told */
        uint32_t now = sim_time();
        int c = fal_step(w->own, fa_need(w->own, q), now);
        if (c) { w->from[s] = now; w->carrier[s] = c; }
    }
}
static void fa_cancel(uint8_t *f) { struct fa_who *w = (struct fa_who *)fa_find(f); if (w) memset(w->want, 0, sizeof(w->want)); }
static void fa_install(uint8_t *base) {
    static const uint8_t e[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10 };
    orig_FeatCond = (pfn_FeatCond)install_detour_to((void **)&orig_FeatCond, base + 0x014893B0, e, sizeof(e), (void *)hook_FeatCond, "FeatCondition");
    orig_FeatEvent = (pfn_FeatEvent)install_detour_to((void **)&orig_FeatEvent, base + 0x014D8798, e, sizeof(e), (void *)hook_FeatEvent, "FeatClipEvent");
    if (!orig_FeatCond || !orig_FeatEvent) g_fa_on = 0;
}
