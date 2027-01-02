/* teamsel.c (included by version_proxy.c, 2027-01-01): the team selection of a custom match with bigger teams (fh_teamsize, fh_maxplayers). The sizes only came in when
 * the match was set up (hook_AddTeam), after the selection: until then both the page and the session went by the mode's own ("4 / 4", and a fifth was refused;
 * automatic put the others there later). Now both know them:
 *   FUN_141719acc  may this player go into that team? It asks FUN_1416fb3a0(the mode's rules, team) for the size: for this question it gets the bigger one
 *   UITeamSelectionPage  +0x5f0 = the lobby's data: +0x48 rows of its list, +0x60 and +0x64 the size shown for team 1 and 2, +0xb0 its teams (+0x28 the team,
 *                  +0x5c its size, +0x70 how many are in it); FUN_141daffb8(page, team): is it full?
 *                  The screen has room for 8 rows; the game puts your own one (with the arrows) first
 * A joined PC asks itself first, too, so the host tells his sizes: "FHU1|TEAMS|<team 1>,<2>,<3>,<4>,<fh_maxplayers>". */
static volatile LONG g_ts_host[5];                 /* the host's: teams 1 to 4, then fh_maxplayers */
static void teams_send(void) {
    char m[80];
    link_send_all(m, snprintf(m, sizeof(m), "FHU1|TEAMS|%d,%d,%d,%d,%d", g_set_teamsize[1], g_set_teamsize[2], g_set_teamsize[3], g_set_teamsize[4], g_set_maxplayers));
}
static void teams_recv(const char *t) {
    int v[5];
    if (sscanf(t, "%d,%d,%d,%d,%d", &v[0], &v[1], &v[2], &v[3], &v[4]) == 5) for (int i = 0; i < 5; i++) InterlockedExchange(&g_ts_host[i], v[i] >= 0 && v[i] <= 64 ? v[i] : 0);
}
/* the size a team will have: own = the mode's */
static uint32_t ts_size(int team, uint32_t own) {
    int joined = g_link_role == 2, one = team >= 1 && team <= 4 ? joined ? (int)g_ts_host[team - 1] : g_set_teamsize[team] : 0, all = joined ? (int)g_ts_host[4] : g_set_maxplayers;
    return !own ? 0 : one > 0 ? (uint32_t)one : all > 0 ? (uint32_t)all : own;
}
/* FUN_1416fb3a0, written anew (its first bytes have a jump, they can't be moved): the rules' size of a team, team 1 at +0x7c, the next each 8 further, all like team 1
 * when +0x69c is set; then ours for the one who asks for the team selection */
static void *g_ts_mode;
static uint32_t hook_ModeTeamSize(uint8_t *rules, int team) {
    size_t from = (size_t)((uint8_t *)__builtin_return_address(0) - g_game_base);
    if (team > 8) return 0;
    uint32_t own = *(uint32_t *)(rules + (!rules[0x69c] && team >= 2 ? 0x7c + 8 * (team - 1) : 0x7c));
    return from >= 0x01719ACC && from < 0x01719ACC + 312 ? ts_size(team, own) : own;
}
static uint8_t *ts_team(uint8_t *lobby, int team) {
    uint32_t n = *(uint32_t *)(lobby + 0xb8) & 0x3fff; uint8_t **l = *(uint8_t ***)(lobby + 0xb0);
    for (uint32_t i = 0; n <= 16 && i < n && rd_ok(l, 8 * n); i++) if (rd_ok(l[i], 0x78) && *(int *)(l[i] + 0x28) == team) return l[i];
    return NULL;
}
static uint8_t (*orig_TeamFull)(uint8_t *page, int team);
static uint8_t hook_TeamFull(uint8_t *page, int team) {
    uint8_t r = orig_TeamFull(page, team), *lobby = *(uint8_t **)(page + 0x5f0), *t = rd_ok(lobby, 0xc0) ? ts_team(lobby, team) : NULL;
    uint32_t own = t ? *(uint32_t *)(t + 0x5c) : 0, size = ts_size(team, own);
    if (!t || size == own) return r;
    return size <= (*(uint32_t *)(t + 0x70) & 0x3fff) + (uint32_t)((int (*)(uint8_t *, int))(g_game_base + 0x01DB004C))(page, team);
}
static void (*orig_TeamPageOpen)(uint8_t *page);
static void hook_TeamPageOpen(uint8_t *page) {
    uint8_t *o = ((uint8_t *(*)(void))(g_game_base + 0x00485320))(), *lobby = rd_ok(o, 0x120) ? o + 0x58 : NULL;
    if (lobby) {
        uint32_t *rows = (uint32_t *)(lobby + 0x48), *shown = (uint32_t *)(lobby + 0x60), was = *rows, all = 0;
        for (int i = 0; i < 2; i++) { uint8_t *t = ts_team(lobby, i + 1); uint32_t own = t && *(uint32_t *)(t + 0x5c) ? *(uint32_t *)(t + 0x5c) : shown[i]; all += shown[i] = ts_size(i + 1, own); }
        if (all > was) *rows = all > 32 ? 32 : all;
        if (*rows != was) conlog("~ teams: the page has %u rows (the mode's: %u), teams of %u and %u", *rows, was, shown[0], shown[1]);
    }
    orig_TeamPageOpen(page);
}
static void teamsel_install(uint8_t *base) {
    static const uint8_t x[] = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20 }, y[] = { 0x83, 0xFA, 0x09, 0x7C, 0x03, 0x33, 0xC0, 0xC3 };
    void **slot = (void **)(base + 0x0346D028) + 18; DWORD old;
    g_ts_mode = install_detour_to(NULL, base + 0x016FB3A0, y, sizeof(y), (void *)hook_ModeTeamSize, "ModeTeamSize");
    if (!g_ts_mode) return;
    orig_TeamFull = (uint8_t (*)(uint8_t *, int))install_detour_to((void **)&orig_TeamFull, base + 0x01DAFFB8, x, sizeof(x), (void *)hook_TeamFull, "TeamFull");
    if (orig_TeamFull && *slot == (void *)(base + 0x01DAF1B8) && VirtualProtect(slot, 8, PAGE_READWRITE, &old)) {
        orig_TeamPageOpen = (void (*)(uint8_t *))*slot; *slot = (void *)hook_TeamPageOpen; VirtualProtect(slot, 8, old, &old);
    }
}
