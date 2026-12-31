/* clothfix.c (included by version_proxy.c): faster cloth grouping with many fighters in view (2026-12-16,
 * research/findings/big_match_fps.md). The game's cloth step (capes, skirts, hair; Havok) first puts the simulated pieces into
 * groups that hang together (FUN_142bf0990): for every group it asks FUN_142bf0e60 "is one of your pieces tied to a piece of
 * another group?", merges the two and starts again from the first group. The question is answered by walking the whole table
 * of pieces for every piece: with 64 fighters that one function took 13.4 ms of a 41.8 ms frame (2.6 ms of 21 ms in a calmer
 * moment), on one thread the others wait for.
 * Here the table is indexed once per FUN_142bf0990 by what the walk compares (the owner of a piece's ties), in the walk's own
 * order, so the first hit is the same one. During FUN_142bf0990 the game only changes the group numbers in the table (read
 * live here), never its entries. The merging itself stays the game's code.
 *   piece list entry: +0 the piece, +8 its parts (0xB0 each: +0x10 type, +0xA0 other piece for type 5), +0x10 part count
 *   piece: +0x50 what it is tied to, +0x1E8 its ties (pointers; +8 = owner), +0x1F0 their count
 *   group (0x40): +0 entry pointers, +8 count, +0x38 the table; table: +8 pieces, +0x10 { u16 group, u16 place },
 *   +0x18 buckets, +0x20 buckets of 16 bytes (3 slots at +4: low 24 bits = piece index, 0xFFFFFF = empty)
 * fh_clothfix 1 | 0 | check (both ways, compared; the game's answer is used). */
#include "fhswitch.h"
struct cf_ent { uint64_t owner; uint32_t idx; int32_t next, tail; };   /* tail: on a list's first entry */
struct cf_index { uint8_t *map; struct cf_ent *e; int32_t *head; uint32_t n, cap, hcap, mask; };
static DWORD g_cf_tls = TLS_OUT_OF_INDEXES;
static volatile int g_cf_mode = 1;                              /* 0 off, 1 on, 2 check */
static volatile LONG g_cf_calls, g_cf_bad, g_cf_runs;
typedef void (*pfn_ClothMerge)(uint8_t *self);
typedef uint64_t (*pfn_ClothTied)(uint8_t *group, uint32_t self, uint32_t *other);
static pfn_ClothMerge orig_ClothMerge;
static pfn_ClothTied orig_ClothTied;

static unsigned cf_hash(uint64_t v) { return (unsigned)((v >> 4) * 0x9E3779B97F4A7C15ull >> 40); }

static int cf_build(struct cf_index *x, uint8_t *map) {         /* 1 = ready */
    uint8_t **pieces = *(uint8_t ***)(map + 8);
    uint32_t nb = *(uint32_t *)(map + 0x18), total = 0;
    const uint32_t *b = *(const uint32_t **)(map + 0x20);
    for (uint32_t i = 0; i < nb; i++)
        for (int s = 1; s <= 3; s++) { uint32_t k = b[4 * i + s] & 0xFFFFFF; if (k != 0xFFFFFF) total += *(uint32_t *)(pieces[k] + 0x1F0); }
    if (total > 0x100000) return 0;
    if (total > x->cap) {
        uint32_t c = total * 2 + 256;
        struct cf_ent *e = HeapAlloc(GetProcessHeap(), 0, sizeof(*e) * c);
        if (!e) return 0;
        if (x->e) HeapFree(GetProcessHeap(), 0, x->e);
        x->e = e; x->cap = c;
    }
    uint32_t want = 256;
    while (want < total * 2) want *= 2;
    if (want > x->hcap) {
        int32_t *h = HeapAlloc(GetProcessHeap(), 0, sizeof(*h) * want);
        if (!h) return 0;
        if (x->head) HeapFree(GetProcessHeap(), 0, x->head);
        x->head = h; x->hcap = want;
    }
    x->mask = want - 1;
    memset(x->head, 0xFF, sizeof(int32_t) * want);
    x->n = 0;
    for (uint32_t i = 0; i < nb; i++)                           /* the walk's order: buckets, slots, ties */
        for (int s = 1; s <= 3; s++) {
            uint32_t k = b[4 * i + s] & 0xFFFFFF;
            if (k == 0xFFFFFF) continue;
            uint8_t *p = pieces[k], **tie = *(uint8_t ***)(p + 0x1E8);
            uint32_t nt = *(uint32_t *)(p + 0x1F0);
            for (uint32_t t = 0; t < nt; t++) {
                uint64_t o = *(uint64_t *)(tie[t] + 8);
                int32_t *h = &x->head[cf_hash(o) & x->mask], me = (int32_t)x->n++;
                x->e[me].owner = o; x->e[me].idx = k; x->e[me].next = -1; x->e[me].tail = me;
                if (*h < 0) *h = me;                            /* (one list per hash; other owners in it are skipped) */
                else { x->e[x->e[*h].tail].next = me; x->e[*h].tail = me; }
            }
        }
    return 1;
}
static int cf_tied(const struct cf_index *x, uint8_t *group, uint32_t self, uint32_t *other) {
    uint8_t **it = *(uint8_t ***)group, *map = *(uint8_t **)(group + 0x38);
    uint32_t n = *(uint32_t *)(group + 8);
    const uint16_t *val = *(const uint16_t **)(map + 0x10);     /* [2 * index] = its group now */
    for (uint32_t i = 0; i < n; i++) {
        uint8_t *part = *(uint8_t **)(it[i] + 8);
        uint32_t np = *(uint32_t *)(it[i] + 0x10);
        for (uint32_t k = 0; k < np; k++) {
            if (*(int *)(part + (size_t)k * 0xB0 + 0x10) != 5) continue;
            uint64_t key = *(uint64_t *)(part + (size_t)k * 0xB0 + 0xA0);
            int at = ((int (*)(uint8_t *, uint64_t *))(g_game_base + 0x02BF1520))(map, &key);   /* the game's table lookup */
            if (at == -1) continue;
            uint32_t ix = (*(const uint32_t **)(map + 0x20))[4 * (uint32_t)(at >> 8) + (at & 0xFF) + 1] & 0xFFFFFF;
            if (val[2 * ix] != self) { *other = val[2 * ix]; return 1; }
        }
        uint64_t to = *(uint64_t *)(*(uint8_t **)it[i] + 0x50);
        if (!to) continue;
        for (int32_t e = x->head[cf_hash(to) & x->mask]; e >= 0; e = x->e[e].next)
            if (x->e[e].owner == to && val[2 * x->e[e].idx] != self) { *other = val[2 * x->e[e].idx]; return 1; }
    }
    return 0;
}
static uint64_t hook_ClothTied(uint8_t *group, uint32_t self, uint32_t *other) {
    struct cf_index *x = TlsGetValue(g_cf_tls);
    if (!x || !x->map || x->map != *(uint8_t **)(group + 0x38)) return orig_ClothTied(group, self, other);
    if (g_cf_mode != 2) return (uint64_t)cf_tied(x, group, self, other);
    uint32_t mine = 0xFFFFFFFF, game = 0xFFFFFFFF;
    int a = cf_tied(x, group, self, &mine);
    uint64_t b = orig_ClothTied(group, self, &game);
    InterlockedIncrement(&g_cf_calls);
    if (a != (int)(b & 0xFF) || mine != game) InterlockedIncrement(&g_cf_bad);
    if (b & 0xFF) *other = game;
    return b;
}
static void hook_ClothMerge(uint8_t *self) {
    struct cf_index *x = g_cf_mode ? TlsGetValue(g_cf_tls) : NULL;
    if (g_cf_mode && !x && (x = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*x)))) TlsSetValue(g_cf_tls, x);   /* one per thread, kept */
    /* few pieces: the game's own walk is as fast */
    if (!x || *(uint32_t *)(self + 0x28) < 8 || !cf_build(x, self + 0x38)) { orig_ClothMerge(self); return; }
    x->map = self + 0x38;
    InterlockedIncrement(&g_cf_runs);
    orig_ClothMerge(self);
    x->map = NULL;
}
static void clothfix_command(void *console, const char *a) {
    char w[16] = "", m[200];
    sscanf(a, "%15s", w);
    if (fh_is_off(w)) g_cf_mode = 0;
    else if (fh_is_on(w)) g_cf_mode = 1;
    else if (!_stricmp(w, "check")) { g_cf_calls = g_cf_bad = 0; g_cf_mode = 2; }
    snprintf(m, sizeof(m), "fh_clothfix: %s, used %ld times (checked %ld, %ld different)",
             !orig_ClothMerge ? "NOT available" : g_cf_mode == 2 ? "check (both ways)" : g_cf_mode ? "on" : "off (the game's own search)", (long)g_cf_runs, (long)g_cf_calls, (long)g_cf_bad);
    console_print(console, m);
}
static void clothfix_install(uint8_t *base) {
    /* mov [rsp+0x10],rbx / mov [rsp+0x18],r8 */
    static const uint8_t tied_x[] = { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x4C, 0x89, 0x44, 0x24, 0x18 };
    /* push rbx / push rsi / push rdi / sub rsp,0x30 */
    static const uint8_t merge_x[] = { 0x40, 0x53, 0x56, 0x57, 0x48, 0x83, 0xEC, 0x30 };
    if ((g_cf_tls = TlsAlloc()) == TLS_OUT_OF_INDEXES) return;
    orig_ClothTied = (pfn_ClothTied)install_detour_to((void **)&orig_ClothTied, base + 0x02BF0E60, tied_x, sizeof(tied_x), (void *)hook_ClothTied, "ClothTied");
    if (orig_ClothTied) orig_ClothMerge = (pfn_ClothMerge)install_detour_to((void **)&orig_ClothMerge, base + 0x02BF0990, merge_x, sizeof(merge_x), (void *)hook_ClothMerge, "ClothMerge");
}
