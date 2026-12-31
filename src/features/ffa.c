/* ffa.c (included by fhu_core.inc.c, 2026-12-22): everyone against everyone, whatever the teams, for mods (API version 9 free_for_all) and
 * fh_ffa (developer); start_places for spreading the fighters over the map.
 *
 * How two fighters see each other (FightAttitude: 0 neutral, 1 hostile, 2 friendly) is decided in one place: FUN_14171c104(session, team a,
 * team b, flag) = the same team friendly, two teams hostile, 0 and 10 (none, spectators) neutral. Locking on, hits, feats, the bots and the
 * HUD ask it, mostly through FUN_1414d3d90(fighter a, fighter b). With free_for_all on, the same team is hostile too, only a fighter
 * himself stays friendly. Nobody can be revived then (rules.c). The teams stay what they are for the game's rules, so a mode of this kind also needs keep_round(-1) until one is left
 * (examples/lastman). All PCs run the same simulation: the host's setting goes to the others with the rules (rules.c), off at every new match. */
static volatile LONG g_ffa;
typedef char (*pfn_TeamAttitude)(void *session, int a, int b, char flag);
typedef uint64_t (*pfn_Attitude)(void *a, void *b);
static pfn_TeamAttitude orig_TeamAttitude;
static pfn_Attitude orig_Attitude;
static char hook_TeamAttitude(void *session, int a, int b, char flag) {
    char r = orig_TeamAttitude(session, a, b, flag);
    return r == 2 && g_rset_any && a >= 1 && a <= 8 && rule_extra_now(RX_FFA) ? 1 : r;        /* the player teams; soldiers (9) stay as they are */
}
static uint64_t hook_Attitude(void *a, void *b) { return a && a == b && g_rset_any && rule_extra_now(RX_FFA) ? 2 : orig_Attitude(a, b); }
static void ffa_count(int all);
static void ffa_set(int on, const char *who) {
    if (InterlockedExchange(&g_ffa, on ? 1 : 0) == (on ? 1 : 0)) return;
    ffa_count(on);
    conlog(on ? "~ ffa: everyone against everyone (%s)" : "~ ffa: the teams are teams again (%s)", who);
}
static int api_free_for_all(int on) {            /* host */
    if (!orig_TeamAttitude || g_link_role == 2) return 0;
    ffa_set(on, "a mod or fh_ffa");
    rule_extra_set(RX_FFA, on ? 1 : 0);
    hud_ready();
    api_rule("AllowRevive", on ? 0 : -1);         /* no teammates, nobody to bring one back */
    api_rule("AllowCanRevive", on ? 0 : -1);
    return 1;
}
/* What the player sees (12-25): blue and orange don't come from the attitude but from the team itself, in two places:
 * - the HUD's record of a fighter, UIActorData (+0x28 team, +0x90 id ..; all of them at *(DAT_14436a488) +0x350): FUN_141510ea4(handler, all) fills it; handler +8 the actor (the component, +0x20 its
 *   entity, +0x1cc its team), +0xb0 the record. Health bars, marks, the map in the corner and the bar at the top go by it.
 * - FUN_14049d110(actor): the team for his colours (1 = your own, 2 = the enemy's), of his armour and of the outline (FX_TEAMID_POST_PlayerOutline); FUN_14049cd40(actor, 1) makes them anew.
 * With free_for_all the others of your team get the enemy's in both. Every PC does it for its own player. */
static void apo_portrait(uint8_t *actor, uint8_t *ui);              /* apollyon.c */
typedef uint64_t (*pfn_ActorColour)(uint8_t *actor);
typedef void *(*pfn_ActorUI)(uint8_t *handler, char all);
static pfn_ActorColour orig_ActorColour;
static pfn_ActorUI orig_ActorUI;
static int ffa_foe(const uint8_t *actor) {         /* one of the player's own team, not himself, while it is everyone against everyone */
    static uint8_t *me;                            /* the player's entity */
    static ULONGLONG at;
    if (!g_ffa) return 0;
    ULONGLONG now = GetTickCount64();
    if (now - at > 200) {
        uint8_t *f = api_fighter(api_local_name());
        at = now;
        me = f ? ((uint8_t *(*)(void *))(*(void ***)f)[5])(f) : NULL;
    }
    int team = *(const int *)(actor + 0x1cc);
    return me && team >= 1 && team <= 8 && *(uint8_t *const *)(actor + 0x20) != me && team == api_local_team();
}
static uint64_t hook_ActorColour(uint8_t *actor) { return ffa_foe(actor) ? 2 : orig_ActorColour(actor); }
static void *hook_ActorUI(uint8_t *handler, char all) {
    void *r = orig_ActorUI(handler, all);
    uint8_t *actor = *(uint8_t **)(handler + 8), *ui = *(uint8_t **)(handler + 0xb0);
    if (!actor || !ui) return r;
    apo_portrait(actor, ui);
    int team = *(int *)(actor + 0x1cc), want = ffa_foe(actor) ? (team == 1 ? 2 : 1) : team;
    if (*(int *)(ui + 0x28) != want) {
        *(int *)(ui + 0x28) = want;
        hud_again();
        ((void (*)(void *, char))(g_game_base + 0x0049CD40))(actor, 1);
    }
    return r;
}
/* - which effects a fighter has for whom looks at him (FeedbackReplication of the FX tables: +5 himself, +7 friends, +8 enemies; FUN_1410cdc34(it, viewer's entity, whose effect, his team, team)): the
 *   outline of teammates is one for friends. */
typedef uint8_t (*pfn_FxFor)(void *rep, uint8_t *viewer, uint8_t *whose, int team, int team2);
static pfn_FxFor orig_FxFor;
static uint8_t hook_FxFor(void *rep, uint8_t *viewer, uint8_t *whose, int team, int team2) {
    if (g_ffa && viewer && whose && viewer != whose && team >= 1 && team <= 8 && team == ((int (*)(void *))(g_game_base + 0x01066880))(viewer)) {
        if (team2 == team) team2 = team == 1 ? 2 : 1;
        team = team == 1 ? 2 : 1;
    }
    return orig_FxFor(rep, viewer, whose, team, team2);
}
/* - names in the messages ("You killed ..", ".. has been killed"): FUN_14174fe68(player, viewer, flag) = the name in the colour of his team (player +0x50) for the viewer (FUN_1417e6134), put
 *   into the markup (FUN_1408d5810). Here the same with the other team's colour. */
typedef const char *(*pfn_NameColour)(uint8_t *player, uint32_t viewer, char flag);
static pfn_NameColour orig_NameColour;
static const char *hook_NameColour(uint8_t *player, uint32_t viewer, char flag) {
    int team = g_ffa && player && *(void **)(player + 0x58) ? *(int *)(player + 0x50) : 0;
    if (team < 1 || team > 8 || team != api_local_team()) return orig_NameColour(player, viewer, flag);
    const char *name = ((const char *(*)(void *, char))(g_game_base + 0x0174FDDC))(player, flag);
    if (!name || !strcmp(name, api_local_name())) return orig_NameColour(player, viewer, flag);
    char *s = NULL;                                /* a string of the game: its text at +0xC */
    void *colour = ((void *(*)(uint32_t, int))(g_game_base + 0x017E6134))(viewer, team == 1 ? 2 : 1);
    ((void (*)(void *, const char *, char **))(g_game_base + 0x008D5810))(colour, name, &s);
    const char *r = ((const char *(*)(const char *, ...))(g_game_base + 0x00769274))("%s", s ? s + 0xC : name);
    if (s) ((void (*)(void *, void *, void *, void *))(g_game_base + 0x002FF2CC))(&s, &s, g_game_base + 0x042BBC76, g_game_base + 0x042BBC77);
    return r;
}
/* - takedowns: FUN_14131a62c (the statistics of a kill, the scoreboard shows them) only counts one of another team: `cmp eax, ebx; je` at 131a843. With free_for_all every one counts: the je (0F 84)
 *   becomes a jo (0F 80), which never jumps after comparing two teams. */
static int ffa_kills_all;                          /* the code is as expected */
static void ffa_count(int all) {
    static int is;
    uint8_t *c = g_game_base + 0x0131A846;
    DWORD old;
    if (!ffa_kills_all || is == all || !VirtualProtect(c, 1, PAGE_EXECUTE_READWRITE, &old)) return;
    *(volatile uint8_t *)c = all ? 0x80 : 0x84; is = all;
    VirtualProtect(c, 1, old, &old);
    FlushInstructionCache(GetCurrentProcess(), c, 1);
}
/* Watching others after your own fall (Q / E, previous and next player): ActorDeathCamHandler makes the list of whom one can watch (+0x80) with FUN_14155e11c. Whom it takes is a setting of the match,
 * LimboSettings +0x4C (FUN_14155c4c0): 0 nobody, 1 the own team, 2 all, 3 its players, 4 players and who stands in for them. With free_for_all, or fh_spectate 1, it reads 2 while the list is made.
 * Only this PC's camera: nothing for the others to know. */
static volatile LONG g_watch_all;                  /* fh_spectate 1 */
typedef void (*pfn_WatchList)(uint8_t *handler);
static pfn_WatchList orig_WatchList;
static uint8_t *volatile g_watch_h;                /* the handler that made the last list */
static void hook_WatchList(uint8_t *h) {
    g_watch_h = h;
    uint8_t *set = g_ffa || g_watch_all ? ((uint8_t *(*)(uint8_t *))(g_game_base + 0x0155C4C0))(h) : NULL;
    if (!rd_ok(set, 0x50) || *(int *)(set + 0x4C) == 2) { orig_WatchList(h); return; }
    int was = *(int *)(set + 0x4C);
    *(int *)(set + 0x4C) = 2;
    orig_WatchList(h);
    *(int *)(set + 0x4C) = was;
    static LONG told;
    if (InterlockedIncrement(&told) <= 10) conlog("~ ffa: %u fighters can be watched (the match's own setting: %d)", *(uint32_t *)(h + 0x88) & 0x3FFF, was);
}
static const char *watch_step(int back) {          /* main thread: what Q and E do while watching (FUN_14155d7b4 -> FUN_14155d998(handler, 0, back)); the name of who is watched now, or NULL */
    uint8_t *h = g_watch_h;
    if (!mods_in_match() || !rd_ok(h, 0x90) || *(uint8_t **)h != g_game_base + 0x033E2548 || !h[0x78]) return NULL;
    ((uint8_t (*)(uint8_t *, int, int))(g_game_base + 0x0155D998))(h, 0, back);
    uint8_t **hd = *(uint8_t ***)(h + 0x30), *actor = rd_ok(hd, 8) ? *hd : NULL;
    static fhu_player p[FHU_PL_MAX];
    int n = api_players(p, FHU_PL_MAX);
    for (int i = 0; rd_ok(actor, 0x28) && i < n && i < FHU_PL_MAX; i++) {
        uint8_t *f = api_fighter(p[i].name);
        if (f && fi_is_fighter(f) && *(uint8_t **)(actor + 0x20) == ((uint8_t *(*)(void *))(*(void ***)f)[5])(f)) return p[i].name;
    }
    return "?";
}
static void spectate_command(void *console, const char *a) {
    if (a && (!_stricmp(a, "next") || !_stricmp(a, "prev"))) {      /* developer */
        const char *n = watch_step(!_stricmp(a, "prev"));
        char m[100];
        snprintf(m, sizeof(m), n ? "fh_spectate: now %s" : "fh_spectate: only while you are fallen and watch", n);
        console_print(console, m);
        return;
    }
    if (a && a[0]) InterlockedExchange(&g_watch_all, a[0] == '1' || !_stricmp(a, "on"));
    console_print(console, !orig_WatchList ? "fh_spectate: not possible (unexpected game code)" : g_watch_all ? "fh_spectate 1: after your fall you can watch everybody, also enemies (until you close the game)"
                                         : "fh_spectate 0: you watch your team, as in the game (in a free for all everybody)");
}
static void ffa_command(void *console, const char *a) {
    if (a && a[0]) api_free_for_all(a[0] == '1');
    console_print(console, !orig_TeamAttitude ? "fh_ffa: not possible (unexpected game code)" : g_ffa ? "fh_ffa 1: everyone against everyone (this match)" : "fh_ffa 0: teams");
}
static void ffa_install(uint8_t *base) {
    static const uint8_t t[] = { 0x33, 0xC0, 0x83, 0xFA, 0x09 }, a[] = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20 };
    orig_TeamAttitude = (pfn_TeamAttitude)install_detour_to((void **)&orig_TeamAttitude, base + 0x0171C104, t, sizeof(t), (void *)hook_TeamAttitude, "TeamAttitude");
    static const uint8_t c[] = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20 }, u[] = { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10, 0x48, 0x89, 0x48, 0x08 };
    static const uint8_t x[] = { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x68, 0x10 };
    orig_FxFor = (pfn_FxFor)install_detour_to((void **)&orig_FxFor, base + 0x010CDC34, x, sizeof(x), (void *)hook_FxFor, "FxFor");
    orig_ActorColour = (pfn_ActorColour)install_detour_to((void **)&orig_ActorColour, base + 0x0049D110, c, sizeof(c), (void *)hook_ActorColour, "ActorColour");
    if (orig_ActorColour) orig_ActorUI = (pfn_ActorUI)install_detour_to((void **)&orig_ActorUI, base + 0x01510EA4, u, sizeof(u), (void *)hook_ActorUI, "ActorUI");
    static const uint8_t nc[] = { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x20 }, je[] = { 0x3B, 0xC3, 0x0F, 0x84 };
    orig_NameColour = (pfn_NameColour)install_detour_to((void **)&orig_NameColour, base + 0x0174FE68, nc, sizeof(nc), (void *)hook_NameColour, "NameColour");
    ffa_kills_all = !memcmp(base + 0x0131A843, je, sizeof(je));
    static const uint8_t wl[] = { 0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8B, 0xEC };
    orig_WatchList = (pfn_WatchList)install_detour_to((void **)&orig_WatchList, base + 0x0155E11C, wl, sizeof(wl), (void *)hook_WatchList, "WatchList");
    orig_Attitude = (pfn_Attitude)install_detour_to((void **)&orig_Attitude, base + 0x014D3D90, a, sizeof(a), (void *)hook_Attitude, "Attitude");
}

/* the first place of every start row on the map (SpawnPoint list DAT_14436a4a0 +0x48; +0x190 1 = not for heroes): x y z each, returns how many
 * there are. Rows closer than 3 m to another one are left out. */
static int api_start_places(float *xyz, int max) {
    uint8_t *m = *(uint8_t **)(g_game_base + 0x0436A4A0);
    uint32_t n = mods_in_match() && rd_ok(m, 0x58) ? *(uint32_t *)(m + 0x50) & 0x3fff : 0;
    uint8_t **l = n ? *(uint8_t ***)(m + 0x48) : NULL;
    static float at[256][3];
    int k = 0;
    if (!n || !rd_ok(l, 8 * n)) return 0;
    for (uint32_t i = 0; i < n && k < 256; i++) {
        if (!l[i] || !rd_ok(l[i], 0x2c0) || *(int *)(l[i] + 0x190) == 1) continue;
        _Alignas(16) float t[16];
        ((void (*)(void *, uint32_t, float *))(g_game_base + 0x0170D010))(l[i], 0, t);
        int dup = 0;
        for (int j = 0; j < k && !dup; j++) dup = fabsf(at[j][0] - t[12]) + fabsf(at[j][1] - t[13]) + fabsf(at[j][2] - t[14]) < 3.0f;
        if (dup || !(fabsf(t[12]) < 10000 && fabsf(t[13]) < 10000 && fabsf(t[14]) < 10000)) continue;
        memcpy(at[k++], t + 12, 12);
    }
    for (int i = 0; i < k && i < max && xyz; i++) memcpy(xyz + 3 * i, at[i], 12);
    return k;
}
