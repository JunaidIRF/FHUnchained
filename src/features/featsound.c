/* featsound.c (included by version_proxy.c after featgive.c, 2026-12-25): sounds of feats that nobody loads. A feat's sounds are in a sound bank of its own; the game loads it when the feat is put
 * into a slot, from the bank its sound set names. Of all feats a mod can hand out that is missing for two: the story's Kunai names none (thrown and hit without a sound; the bank is the one of
 * the multiplayer's Kunai) and the story's Fire Arrows fly and hit with sounds of another feat. Every PC looks in the fighters' slots itself, so it is right on a LAN too.
 * FUN_1420a1160(bank id, callback(bank id, memory, result, pool, cookie), cookie, pool -1) = Wwise's LoadBank, in the background. */
static const struct { uint64_t feat; uint32_t bank; } FS_BANKS[] = {
    { 0x53E3AD07, 3013125044u },                   /* Campaign_FeatPickup_Kunai: MP_Feats_UnSaAs201_Kunai */
    { 0x5410C17E, 1015892978u },                   /* Campaign_FeatPickup_Exotic_Firebow: the arrow in the air and where it hits */
};
#define FS_N ((int)(sizeof(FS_BANKS) / sizeof(FS_BANKS[0])))
static void fs_loaded(uint32_t bank, const void *mem, int result, int pool, void *cookie) {      /* the sound engine's thread; 1 = loaded, 69 = was there */
    (void)mem; (void)pool; (void)cookie;
    conlog(result == 1 || result == 69 ? "~ feats: sound bank %u is loaded" : "! feats: sound bank %u could not be loaded (%d)", bank, result);
}
static void featsound_tick(void) {                 /* main thread */
    static ULONGLONG next;
    static int done;                               /* bit = index: once until the game closes */
    ULONGLONG t = GetTickCount64();
    if (t < next || done == (1 << FS_N) - 1 || !mods_in_match()) return;
    next = t + 300;
    static fhu_player p[FHU_PL_MAX];
    int n = api_players(p, FHU_PL_MAX);
    for (int i = 0; i < n && i < FHU_PL_MAX; i++)
        for (int s = 1; s <= 4; s++) {
            fhu_feat o;
            uint64_t id = api_player_feat(p[i].name, s, &o) ? o.id : 0;
            for (int k = 0; id && k < FS_N; k++) if (FS_BANKS[k].feat == id && !(done >> k & 1)) {
                done |= 1 << k;
                ((int (*)(uint32_t, void *, void *, int))(g_game_base + 0x020A1160))(FS_BANKS[k].bank, (void *)fs_loaded, NULL, -1);
            }
        }
}
