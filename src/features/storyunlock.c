/* storyunlock.c (included by version_proxy.c, 2027-01-02): every mission of the story open.
 * A mission is open when the ones before it are finished (OrderUnlockCondition), and the finished ones are in an item of the account, "Estate_Campaign". campaign_replay() puts the missions of
 * save\campaign.txt into it at each start, through the game's own end of a mission. fh_storyunlock 1 does the same with all of them; campaign.txt is not touched, so 0 is the own story again
 * (from the next start). Kept in offline.ini [story] unlock.
 * DEV CHEATS has a page for it too ("Unlock Mission"), but its boxes set a mark nobody asks for (FUN_1412264c0): a mission ticked there counts as finished now, and is kept like a real one. */
static const uint32_t g_su_missions[] = {          /* OrderDescriptor ids: knights, vikings, samurai, in the story's order */
    0x4C5143A0, 0x4C5143B5, 0x4C5143C3, 0x4C5143D1, 0x4C5143E6, 0x4C5143FB,
    0x5358C200, 0x4C514425, 0x5358E8C8, 0x4BFFA29D, 0x4BFFA2A4, 0x4BFFA457, 0x4BFFB825,
    0x4C514480, 0x4C51448E, 0x4C514495, 0x4C5144AA, 0x4C5144BF, 0x4C5144B8, 0x4C5144D4 };
#define SU_HERO 0x477A6FE6u                        /* (whose mission it was: the Warden, as in a real save) */
#define SU_DIFF 20                                 /* BazaarCampaignMissionDifficulty: 10 easy, 20 medium */
static int su_on(void) { char p[MAX_PATH]; offline_ini_path(p); return GetPrivateProfileIntA("story", "unlock", 0, p) != 0; }
static void su_done(uint8_t *svc, uint64_t mission) { InterlockedExchange(&g_bz_replaying, 1); campaign_done(svc, mission, SU_HERO, SU_DIFF); InterlockedExchange(&g_bz_replaying, 0); }
static void su_all(uint8_t *svc) {
    for (size_t i = 0; i < sizeof(g_su_missions) / sizeof(g_su_missions[0]); i++) su_done(svc, g_su_missions[i]);
    conlog("~ campaign: every mission is open (fh_storyunlock 1)");
}
static void storyunlock_command(void *console, const char *a) {
    char p[MAX_PATH], w[16] = "";
    sscanf(a, "%15s", w);
    if (w[0] && !fh_is_on(w) && !fh_is_off(w)) { console_print(console, "Usage: fh_storyunlock <1 | 0>"); return; }
    if (w[0]) {
        offline_ini_path(p);
        WritePrivateProfileStringA("story", "unlock", fh_is_on(w) ? "1" : "0", p);
        if (fh_is_on(w) && g_inv_svc) su_all(g_inv_svc);
    }
    console_print(console, su_on() ? "fh_storyunlock 1: every mission is open (leave the story's map and open it again)" :
                           w[0] ? "fh_storyunlock 0: your own progress again, from the next start" : "fh_storyunlock 0: missions open as you finish them");
}
typedef void (*pfn_SuTick)(uint8_t *page, uint8_t *row);
static pfn_SuTick orig_SuTick;
static void hook_SuTick(uint8_t *page, uint8_t *row) {       /* a box of the dev page was clicked */
    uint8_t *order = rd_ok(row, 0x10F8) ? *(uint8_t **)(row + 0x10F0) : NULL;
    uint64_t id = order ? ((uint64_t (*)(void *))(g_game_base + 0x00769948))(order) : 0;
    int was = id ? ((uint8_t (*)(void *))(g_game_base + 0x00F985D0))(row + 0xA80) : 1;
    orig_SuTick(page, row);
    if (was || !id || !g_inv_svc) return;
    su_done(g_inv_svc, id);
    campaign_save_record(id, SU_HERO, SU_DIFF);
}
static void storyunlock_install(uint8_t *base) {   /* behind "no row: return" (5 bytes): mov [rsp+8],rbx / push rdi / sub rsp,0x20 */
    static const uint8_t x[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20 };
    orig_SuTick = (pfn_SuTick)install_detour_to((void **)&orig_SuTick, base + 0x01C2413D, x, sizeof(x), (void *)hook_SuTick, "DevUnlockMission");
}
