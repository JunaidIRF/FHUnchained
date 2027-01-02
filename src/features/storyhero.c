/* storyhero.c (included by version_proxy.c, 2027-01-01): fh_storyhero <hero> | 0: the story's missions are played with another hero.
 * A mission brings its own fighter for the player, a loadout in its data (mission +0xE8). Everybody who needs it asks FUN_14172cd5c(.., agent, mission, ..): what is loaded for the
 * mission, the page before it and the maker of the fighter (FUN_141720f38). Here it answers with the player's own loadout of the chosen hero, with his gear, looks and feats, as in a
 * normal match. Nothing is saved. With others (fh_storycoop) every player can have a hero of his own: a player's fighter is made on his own PC only, the others get the
 * finished one, as in a normal match. But every PC also asks which hero the mission has for him: his moves of the story are loaded by the answer, and some parts of a mission are
 * there for a man and for a woman (FUN_14172cc90). So all tell each other who has whom ("FHU1|SHERO|<player>|<hero, -1 = the mission's>|<1 man, 2 woman>", every second).
 * The fighter's maker looks at other places first, so there the loadout and the hero it ends with are changed: FUN_14171b830(.., loadout, hero, ..), called once in it. */
static volatile int g_sh_hero = -1;                /* index in g_ml_heroes */
static int g_sh_told;
static struct { uint64_t id; volatile int k, body; volatile ULONGLONG at; } g_sh_peer[32];      /* the others */
static volatile LONG g_sh_install;                 /* somebody else has a hero of his own: the hooks are needed here too */
typedef uint8_t *(*pfn_MissionHero)(void *mgr, void *agent, uint8_t *mission, char flag);
static pfn_MissionHero orig_MissionHero;
static uint8_t *sh_loadout(int k) {                /* the player's loadout of hero k: the one he uses, as the game itself looks for it (FUN_14171d868) */
    uint8_t *mgr = *(uint8_t **)(g_game_base + 0x046BC8B8), *var = k < 0 ? NULL : apo_obj(g_ml_heroes[k].id);
    if (!rd_ok(mgr, 0x60) || !var || g_ml_player == (uint64_t)-1) return NULL;
    uint8_t *lo = ((uint8_t *(*)(void *, uint64_t, void *))(g_game_base + 0x01110418))(mgr, g_ml_player, var);
    if (!lo) lo = ((uint8_t *(*)(void *, uint64_t, void *, int))(g_game_base + 0x0110FD24))(mgr, g_ml_player, var, 0);
    return rd_ok(lo, 0x128) && ml_hero_of_loadout(lo) == k ? lo : NULL;
}
static int sh_story(void) { return match_mode() == 4; }      /* (an arcade quest has the mode of its fight) */
static int sh_body_of(uint8_t *lo) { uint8_t *h = lo ? ml_obj(*(uint8_t **)(lo + 0x48)) : NULL; return rd_ok(h, 0x200) ? *(int *)(h + 0x1F8) : 0; }
static int sh_for(uint64_t player, int *body) {    /* the hero this player has in the story, -1 = the mission's */
    *body = 0;
    if (player == g_ml_player || !mv_lan_active()) return g_sh_hero;
    for (int i = 0; i < 32; i++) if (g_sh_peer[i].id == player && g_sh_peer[i].at) { *body = g_sh_peer[i].body; return g_sh_peer[i].k; }
    return -1;
}
static uint8_t *hook_MissionHero(void *mgr, void *agent, uint8_t *mission, char flag) {
    uint8_t *lo = orig_MissionHero(mgr, agent, mission, flag), *own;
    int body, k = lo && sh_story() ? sh_for((uint64_t)(uintptr_t)agent, &body) : -1;
    if (k < 0 || !(own = sh_loadout(k))) return lo;      /* (somebody else's hero: with this PC's gear for him, only the hero counts here) */
    if (g_sh_told++ < 20) conlog("~ storyhero: the mission's hero %d is asked for, for %llx: %s", ml_hero_of_loadout(lo), (unsigned long long)(uintptr_t)agent, g_ml_heroes[k].name);
    return own;
}
typedef uint32_t (*pfn_MissionBody)(void *mgr, void *agent, uint8_t *mission);
static pfn_MissionBody orig_MissionBody;
static uint32_t hook_MissionBody(void *mgr, void *agent, uint8_t *mission) {
    int body, k = sh_story() ? sh_for((uint64_t)(uintptr_t)agent, &body) : -1;
    uint32_t r = orig_MissionBody(mgr, agent, mission);
    return k >= 0 && body > 0 ? (uint32_t)body : r;
}
static volatile int g_sh_body;                     /* of the chosen one */
static void sthero_send(void) {                    /* link thread, every second */
    char m[96];
    if (g_ml_player == (uint64_t)-1 || (!g_link_role && g_sh_hero < 0)) return;
    link_send_all(m, snprintf(m, sizeof(m), "FHU1|SHERO|%llx|%d|%d", (unsigned long long)g_ml_player, g_sh_hero, g_sh_body));
}
static void sthero_recv(const char *t) {               /* link thread: after "FHU1|SHERO|" */
    unsigned long long id; int k, body, at = 0;
    if (sscanf(t, "%llx|%d|%d", &id, &k, &body) != 3 || !id || k < -1 || k >= ML_HEROES) return;
    for (int i = 0; i < 32; i++) { if (g_sh_peer[i].id == id) { at = i; break; } if (g_sh_peer[i].at < g_sh_peer[at].at) at = i; }
    if (g_sh_peer[at].id != id) { g_sh_peer[at].at = 0; g_sh_peer[at].id = id; }
    g_sh_peer[at].k = k; g_sh_peer[at].body = body; MemoryBarrier(); g_sh_peer[at].at = GetTickCount64();
    if (k >= 0) g_sh_install = 1;
}
static int storyhero_install(void);
static void sthero_tick(void) {                    /* main thread, every frame */
    static int of = -1; static ULONGLONG next;
    if (g_sh_install && InterlockedExchange(&g_sh_install, 0) && !orig_MissionHero) storyhero_install();
    if (of != g_sh_hero) { of = g_sh_hero; g_sh_body = 0; next = 0; }
    if (of >= 0 && !g_sh_body && GetTickCount64() > next) { next = GetTickCount64() + 500; g_sh_body = sh_body_of(sh_loadout(of)); }
}
static uint8_t *volatile g_sh_own; static volatile DWORD g_sh_thread;      /* while the player's fighter is made */
static void sh_making(int on, uint64_t player) {   /* apollyon.c, hook_PlayerMade: before and after; player: whose fighter (the key of his loadouts) */
    g_sh_thread = GetCurrentThreadId();
    g_sh_own = on && g_sh_hero >= 0 && sh_story() && (!mv_lan_active() || player == g_ml_player) ? sh_loadout(g_sh_hero) : NULL;
    if (on && g_sh_hero >= 0) conlog("~ storyhero: the fighter of %llx (here: %llx) is made (mode %d, LAN %d): %s", (unsigned long long)player, (unsigned long long)g_ml_player, match_mode(), mv_lan_active(), g_sh_own ? g_ml_heroes[g_sh_hero].name : "as he is");
}
/* His feats: a mission gives two, FUN_14172d130 makes the list of them (the campaign's), and the fight takes the first two (FUN_141620c6c). The data of the new fighter has the feats
 * twice, as a list (+0x40, this goes to the other PCs) and as the player's own things (+0x58 and +0x78, four each, looked at first and only on his PC). The game changes the list
 * alone, and then the PCs have different feats (2027-01-02). So here the list counts on every PC, and it gets his own first two. */
static uint64_t g_sh_feat[2]; static int g_sh_feats;
static void sh_feats(uint8_t *out) {
    uint8_t *fc = rd_ok(out, 0x80) ? *(uint8_t **)(out + 0x78) : NULL;
    g_sh_feats = 0;
    if (!rd_ok(fc, 0x98)) return;
    uint8_t **l = *(uint8_t ***)(fc + 0x40); uint32_t n = *(uint32_t *)(fc + 0x48) & 0x3fff;
    for (uint32_t i = 0; i < n && g_sh_feats < 2 && rd_ok(l, 8 * (size_t)n); i++) {
        uint8_t *f = rd_ok(l[i], 0x18) ? ml_obj(l[i]) : NULL;
        if (rd_ok(f, 0x448) && f[0x441]) g_sh_feat[g_sh_feats++] = *(uint64_t *)(l[i] + 0x10);
    }
    memset(fc + 0x58, 0, 0x40);
}
typedef void (*pfn_MissionFeats)(void *mgr, void *agent, void *list, char flag);
static pfn_MissionFeats orig_MissionFeats;
static void hook_MissionFeats(void *mgr, void *agent, void *list, char flag) {
    if (!g_sh_own || g_sh_thread != GetCurrentThreadId()) { orig_MissionFeats(mgr, agent, list, flag); return; }
    for (int i = 0; i < g_sh_feats; i++) ((void (*)(void *, uint64_t *, uint64_t))(g_game_base + 0x0030DB04))(list, &g_sh_feat[i], 0);
}
typedef void (*pfn_SpawnData)(void *d, uint8_t *loadout, uint8_t *hero, void *out, uint32_t a, uint32_t b, uint32_t agent, uint8_t c, void *e);
static pfn_SpawnData orig_SpawnData;
static void hook_SpawnData(void *d, uint8_t *loadout, uint8_t *hero, void *out, uint32_t a, uint32_t b, uint32_t agent, uint8_t c, void *e) {
    uint8_t *own = g_sh_own, *h;
    if (own && g_sh_thread == GetCurrentThreadId() && (h = ml_obj(*(uint8_t **)(own + 0x48)))) {
        conlog("~ storyhero: agent %x: hero %p -> %p, loadout %p -> %p", agent, (void *)hero, (void *)h, (void *)loadout, (void *)own);
        loadout = own; hero = h;
    }
    else own = NULL;
    orig_SpawnData(d, loadout, hero, out, a, b, agent, c, e);
    if (own) sh_feats(out);
}
static int storyhero_install(void) {               /* mov [rsp+8],rbx / mov [rsp+0x20],r9b / mov [rsp+0x10],rdx */
    static const uint8_t x[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x44, 0x88, 0x4C, 0x24, 0x20, 0x48, 0x89, 0x54, 0x24, 0x10 };
    if (!orig_MissionHero) orig_MissionHero = (pfn_MissionHero)install_detour_to((void **)&orig_MissionHero, g_game_base + 0x0172CD5C, x, sizeof(x), (void *)hook_MissionHero, "MissionHero");
    /* FUN_14171b830 begins with "no hero: return" (9 bytes); behind it everything is still as at the call */
    static const uint8_t y[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10 };
    if (!orig_SpawnData) orig_SpawnData = (pfn_SpawnData)install_detour_to((void **)&orig_SpawnData, g_game_base + 0x0171B839, y, sizeof(y), (void *)hook_SpawnData, "SpawnData");
    static const uint8_t f[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10 };
    static const uint8_t z[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10 };
    if (!orig_MissionBody) orig_MissionBody = (pfn_MissionBody)install_detour_to((void **)&orig_MissionBody, g_game_base + 0x0172CC90, z, sizeof(z), (void *)hook_MissionBody, "MissionBody");
    if (!orig_MissionFeats) orig_MissionFeats = (pfn_MissionFeats)install_detour_to((void **)&orig_MissionFeats, g_game_base + 0x0172D130, f, sizeof(f), (void *)hook_MissionFeats, "MissionFeats");
    return orig_MissionHero && orig_MissionBody && orig_MissionFeats && orig_SpawnData && apo_install();
}
static const char *sh_name(int k) {                /* as the menus call him */
    for (int i = 0; k >= 0 && i < g_gear_nheroes; i++) if (!_stricmp(g_gear_heroes[i].internal, g_ml_heroes[k].name) && g_gear_heroes[i].name[0]) return g_gear_heroes[i].name;
    return k >= 0 ? g_ml_heroes[k].name : "off";
}
static void storyhero_command(void *console, const char *a) {
    char w[48], m[160];
    while (*a == ' ') a++;
    snprintf(w, sizeof(w), "%s", a);
    for (size_t n = strlen(w); n && w[n - 1] == ' ';) w[--n] = 0;
    if (!g_gear_nheroes) gear_load_heroes();
    if (fh_is_off(w)) g_sh_hero = -1;
    else if (w[0]) {
        struct gear_hero *h = gear_hero_by_name(w);
        int k = h ? ml_hero_named(h->internal) : -1;
        if (k < 0) { console_print(console, "Usage: fh_storyhero <hero | 0>   (for example fh_storyhero Raider)"); return; }
        if (!storyhero_install()) { console_print(console, "fh_storyhero: not possible with this game version"); return; }
        g_sh_hero = k; g_sh_told = 0;
    }
    if (g_sh_hero < 0) snprintf(m, sizeof(m), "fh_storyhero 0: every mission has its own hero");
    else snprintf(m, sizeof(m), "fh_storyhero: %s in the story, from the next mission on, until you close the game", sh_name(g_sh_hero));
    console_print(console, m);
}
