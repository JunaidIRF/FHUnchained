/* propsum.c (included by props.c, 2026-12-26): the game compares its fight with that of the other PCs of a LAN once a second: every part of the fight writes its state into a stream (a snapshot), and its sum has to
 * be the same everywhere. Where a state points to an object (what a fighter stands on: FUN_140bff59c, physics state +0x65; the lines he goes along: FUN_140be7c84, +0x1c; ladders, things he can use) the object's
 * number goes into the stream, FUN_14076b168(registry, object). The objects of the map have the numbers of the game's files; a copy made during the match gets the next free one, another one on every PC. So two
 * heroes on a placed object when the snapshot was made ended the match, with every place and speed the same to the last bit (research/findings/props.md: 2 bytes of 74992). The 48 functions that write such states,
 * and the 47 that make the sums of the game's report about a difference, get the same number everywhere for our objects: from the place in the list, which is the same on all PCs. Everybody else gets the real one.
 * Reading a snapshot (after going back to the last good one) turns the number into the object again with FUN_14076b1bc: it knows ours too. */
#define OWN_N 8192
static struct { void *volatile obj; uint64_t id; } g_own[OWN_N];
static volatile LONG g_own_n, g_own_asked, g_own_off;      /* off: fh_prop numbers 0 (developer), to see what happens without it */
static const struct { uint32_t at, size; } SUMS[] = {
    { 0x4890a8, 3122 }, { 0x48a144, 4642 }, { 0x4a88f4, 247 }, { 0x4a8a00, 892 }, { 0x560810, 606 }, { 0x560af0, 900 }, { 0x5662d8, 210 }, { 0x5663fc, 335 }, { 0xbc722c, 5083 },
    { 0xbe79a0, 737 }, { 0xbe7c84, 766 }, { 0xbff59c, 956 }, { 0xbff95c, 449 }, { 0x12cad64, 407 }, { 0x12caf88, 935 }, { 0x141e900, 402 }, { 0x141eb34, 506 }, { 0x1433420, 94 },
    { 0x143348c, 280 }, { 0x1448fe0, 253 }, { 0x14490fc, 403 }, { 0x1487308, 55 }, { 0x1487340, 269 }, { 0x148c5f0, 819 }, { 0x148c9fc, 2927 }, { 0x149b224, 135 }, { 0x149b2bc, 496 },
    { 0x14a1474, 360 }, { 0x14a1618, 811 }, { 0x14ccf58, 156 }, { 0x14ccff4, 304 }, { 0x14ce7e8, 341 }, { 0x14ce9d8, 596 }, { 0x14eeaf8, 4211 }, { 0x14f00c4, 6974 }, { 0x14fc0f0, 334 },
    { 0x14fc26c, 744 }, { 0x14fdd74, 176 }, { 0x14fde4c, 515 }, { 0x1520fec, 374 }, { 0x15211a4, 505 }, { 0x15228f8, 1135 }, { 0x1522e7c, 3007 }, { 0x158fb20, 269 }, { 0x158fca8, 707 },
    { 0x15b6b0c, 97 }, { 0x15b6b7c, 331 }, { 0x1617d34, 160 }, { 0x1617e00, 311 }, { 0x1618260, 460 }, { 0x16184d8, 954 }, { 0x161ada4, 920 }, { 0x161b28c, 1876 }, { 0x162000c, 192 },
    { 0x1620128, 347 }, { 0x162ac14, 519 }, { 0x162aecc, 1527 }, { 0x162b93c, 564 }, { 0x162bc08, 1093 }, { 0x16ec798, 115 }, { 0x16ec8b4, 366 }, { 0x171195c, 575 }, { 0x1711c20, 1570 },
    { 0x17b2d64, 103 }, { 0x17b2dec, 338 }, { 0x17b2f60, 197 }, { 0x17b3038, 461 }, { 0x17e8f74, 253 }, { 0x17e90b0, 752 }, { 0x17e9b0c, 1346 }, { 0x17ea158, 2253 }, { 0x192b794, 832 },
    { 0x192bb8c, 1522 }, { 0x192f8f4, 353 }, { 0x192fa88, 1229 }, { 0x194f084, 255 }, { 0x194f1e0, 371 }, { 0x1957a30, 73 }, { 0x1957a7c, 276 }, { 0x195b310, 165 }, { 0x195b40c, 527 },
    { 0x1971fc4, 123 }, { 0x1972040, 292 }, { 0x197dcf4, 245 }, { 0x197de04, 592 }, { 0x19b24cc, 225 }, { 0x19b25e8, 539 }, { 0x19e8048, 204 }, { 0x19e8178, 520 }, { 0x19ebb24, 385 },
    { 0x19ebd9c, 674 }, { 0x19f0108, 370 }, { 0x19f02c8, 552 }, { 0x1a0c0b8, 100 }, { 0x1a0c11c, 287 },
};
typedef uint64_t (*pfn_NumberOf)(void *registry, void *obj);
static pfn_NumberOf orig_NumberOf;
static unsigned own_slot(const void *o) { return (unsigned)(((uintptr_t)o >> 4) * 2654435761u >> 7) % OWN_N; }
static uint64_t own_number(void *registry, void *obj, uint32_t from) {      /* 0 = not ours, or not for a sum */
    (void)registry;
    if (g_own_n && obj && !g_own_off) for (unsigned k = own_slot(obj), n = 0; n < OWN_N; k = (k + 1) % OWN_N, n++) {
        void *o = g_own[k].obj;
        if (!o) break;
        if (o != obj) continue;
        int lo = 0, hi = (int)(sizeof(SUMS) / sizeof(SUMS[0])) - 1;
        while (lo < hi) { int m = (lo + hi + 1) / 2; if (SUMS[m].at <= from) lo = m; else hi = m - 1; }
        if (from < SUMS[lo].at || from >= SUMS[lo].at + SUMS[lo].size) break;
        if (InterlockedIncrement(&g_own_asked) <= 3) conlog("~ props: a sum of the fight has object %d in it (%x)", (int)(g_own[k].id >> 8 & 0xffff) - 1, SUMS[lo].at);
        return g_own[k].id;
    }
    return 0;
}
/* fh_prop sums: how often it is asked, and what ours and the game's part cost, for 5 seconds */
static volatile LONG g_own_timed, g_own_calls; static volatile LONG64 g_own_ours, g_own_theirs; static DWORD g_own_at;
static uint64_t hook_NumberOf(void *registry, void *obj) {
    uint32_t from = (uint32_t)((uint8_t *)__builtin_return_address(0) - g_game_base);
    if (!g_own_timed) { uint64_t id = own_number(registry, obj, from); return id ? id : orig_NumberOf(registry, obj); }
    uint64_t a = __builtin_ia32_rdtsc(), id = own_number(registry, obj, from), b = __builtin_ia32_rdtsc();
    if (!id) id = orig_NumberOf(registry, obj);
    InterlockedIncrement(&g_own_calls); InterlockedExchangeAdd64(&g_own_ours, (LONG64)(b - a)); InterlockedExchangeAdd64(&g_own_theirs, (LONG64)(__builtin_ia32_rdtsc() - b));
    return id;
}
static uint64_t g_own_tsc0; static LARGE_INTEGER g_own_q0;
static void own_time(void) { g_own_calls = 0; g_own_ours = g_own_theirs = 0; g_own_at = GetTickCount(); QueryPerformanceCounter(&g_own_q0); g_own_tsc0 = __builtin_ia32_rdtsc(); InterlockedExchange(&g_own_timed, 1); }
static void own_time_tick(void) {
    if (!g_own_timed || GetTickCount() - g_own_at < 5000) return;
    InterlockedExchange(&g_own_timed, 0);
    LARGE_INTEGER q, f; QueryPerformanceCounter(&q); QueryPerformanceFrequency(&f);
    double s = (double)(q.QuadPart - g_own_q0.QuadPart) / f.QuadPart, hz = (__builtin_ia32_rdtsc() - g_own_tsc0) / s, n = g_own_calls ? g_own_calls : 1;
    conlog("~ props: numbers asked %.0f times a second, ours %.0f ns each, the game's %.0f ns; ours is %.4f ms of every second; %ld parts of placed objects", g_own_calls / s, g_own_ours / n / hz * 1e9, g_own_theirs / n / hz * 1e9, g_own_ours / hz / s * 1000, (long)g_own_n);
}
typedef void *(*pfn_ObjectOf)(void *registry, uint64_t id);
static pfn_ObjectOf orig_ObjectOf;
static void *hook_ObjectOf(void *registry, uint64_t id) {
    if (id >> 40 == 0x464855 && g_own_n) for (int k = 0; k < OWN_N; k++) if (g_own[k].obj && g_own[k].id == id) return g_own[k].obj;
    return orig_ObjectOf(registry, id);
}
/* the same for those who ask the handle manager (FUN_14076c654: a handle, counted once for the one who asks), like the session's list of the objects one can use (FUN_14192fa88). Hooked with the first of them (proplive.c) */
typedef uint8_t *(*pfn_HandleById)(void *mgr, uint64_t id, void *obj);
static pfn_HandleById orig_HandleById;
static uint8_t *hook_HandleById(void *mgr, uint64_t id, void *obj) {
    if (id >> 40 == 0x464855 && g_own_n) for (int k = 0; k < OWN_N; k++) if (g_own[k].obj && g_own[k].id == id) return ((uint8_t *(*)(void *, void *))(g_game_base + 0x0076C6E8))(mgr, g_own[k].obj);
    return orig_HandleById(mgr, id, obj);
}
static void own_put(void *obj, uint64_t id) {      /* main thread; an entry never goes before the match is over */
    if (!obj || g_own_n > OWN_N / 2) return;
    unsigned k = own_slot(obj);
    while (g_own[k].obj && g_own[k].obj != obj) k = (k + 1) % OWN_N;
    g_own[k].id = id;
    MemoryBarrier();
    if (!g_own[k].obj) { g_own[k].obj = obj; InterlockedIncrement(&g_own_n); }
}
static void own_entity(uint8_t *ent, int place) {  /* it and its components */
    static const uint8_t c10[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20 };
    if (!orig_NumberOf) orig_NumberOf = (pfn_NumberOf)install_detour_to((void **)&orig_NumberOf, g_game_base + 0x0076B168, c10, sizeof(c10), (void *)hook_NumberOf, "NumberOf");
    static const uint8_t c15[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20 };
    if (!orig_ObjectOf) orig_ObjectOf = (pfn_ObjectOf)install_detour_to((void **)&orig_ObjectOf, g_game_base + 0x0076B1BC, c15, sizeof(c15), (void *)hook_ObjectOf, "ObjectOf");
    uint64_t id = 0x4648550000000000ull | (uint64_t)(place + 1) << 8;
    uint8_t **c = *(uint8_t ***)(ent + 0xF0);
    int n = *(int *)(ent + 0xF8) & 0x3fff;
    own_put(ent, id);
    for (int i = 0; i < n && i < 255 && rd_ok(c, 8 * (size_t)n); i++) own_put(c[i], id | (uint64_t)(i + 1));
}
static void own_reset(void) { InterlockedExchange(&g_own_n, 0); InterlockedExchange(&g_own_asked, 0); for (int i = 0; i < OWN_N; i++) g_own[i].obj = NULL; }
