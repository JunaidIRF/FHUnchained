/* fxpool.c (included by fhu_core.inc.c, 2026-12-26): effects that are missing after some matches, until the game is started again (the white sparks of a parry first).
 *
 * An effect that puts an object into the world (sparks, a skeleton, a trail: FXSpawnedEntity, FXSpawnSkeleton, FXSpawnTrail) doesn't delete it afterwards: it keeps it in a pool of the effect, +0 the free ones, +0x18 the
 * ones in use, +0x30 how many it may have in all. FUN_140cc16a8(pool, world, original) gives a free one of this world, or makes one if there are fewer than that, or none: then there is nothing to see. When a match
 * is left its world goes and the objects stay in the pool with no world (entity +0xd0 = 0): never taken again, but counted. The parry's sparks (FX 623fc82f) may be 4, and each match with a parry leaves one behind (two
 * at the same moment: two), so after about four matches there are none any more. Checked live: tests/live/live_fxpool.py.
 * Here: when there would be none, one without a world is taken; what uses it puts it into the world of now, as it does with a new one. */
typedef uint8_t *(*pfn_FxPool)(uint8_t *pool, uint8_t *world, uint8_t *source);
static pfn_FxPool orig_FxPool;
static uint8_t *hook_FxPool(uint8_t *pool, uint8_t *world, uint8_t *source) {
    uint8_t *e = orig_FxPool(pool, world, source);
    if (e || !world) return e;
    e = orig_FxPool(pool, NULL, source);
    static volatile LONG told;
    if (e && InterlockedIncrement(&told) <= 20) conlog("~ fx: a pool was full of the last matches' objects, one is used again (%u may be)", *(uint32_t *)(pool + 0x30));
    return e;
}
static void fxpool_install(uint8_t *base) {
    static const uint8_t c[] = { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x55, 0x57, 0x41, 0x54, 0x41, 0x56 };
    orig_FxPool = (pfn_FxPool)install_detour_to((void **)&orig_FxPool, base + 0x00CC16A8, c, sizeof(c), (void *)hook_FxPool, "FxPool");
}
/* developer: fh_fxlog pool <effect id, hex>: the effect's free objects leave the world, as they do when a match is left, and its pools may have no more than they have now. For tests/live/live_fxpool.py; what it says goes to
 * the log and the console */
static void fxpool_test(void *console, const char *a) {
    unsigned long long id = 0;
    char m[200];
    uint8_t *h = a && sscanf(a, "%llx", &id) == 1 ? ((uint8_t *(*)(void *, uint64_t, uint64_t))(g_game_base + 0x0076C654))(g_game_base + 0x03E85C60, id, 0) : NULL, *fx = h ? handle_obj(h) : NULL;
    int n = rd_ok(fx, 0x38) ? *(int *)(fx + 0x30) & 0x3FFF : 0, k = snprintf(m, sizeof(m), "fh_fxlog pool:");
    uint8_t **el = n ? *(uint8_t ***)(fx + 0x28) : NULL;
    for (int i = 0; rd_ok(el, 8 * (size_t)n) && i < n && k < 150; i++) {
        uint8_t *p = el[i];
        if (!rd_ok(p, 0xD0) || *(uint8_t **)p != g_game_base + 0x03345C68 || !(p[0x8C] & 0x10)) continue;
        uint32_t nf = *(uint32_t *)(p + 0x98) & 0x3FFF, nu = *(uint32_t *)(p + 0xB0) & 0x3FFF, out = 0;
        for (uint32_t j = 0; j < nf && nf < 64; j++) {
            uint8_t *e = handle_obj((*(uint8_t ***)(p + 0x90))[j]);
            if (rd_ok(e, 0x100) && *(void **)(e + 0xD0)) { ((void (*)(void *))(g_game_base + 0x0062867C))(e); out++; }
        }
        if (nf + nu) *(uint32_t *)(p + 0xC0) = nf + nu;
        k += snprintf(m + k, sizeof(m) - k, " %u free, %u in use, %u out of the world now;", nf, nu, out);
    }
    conlog("~ %s", m);
    console_print(console, m);
}
