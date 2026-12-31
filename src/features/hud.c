/* hud.c (included by fhu_core.inc.c, 2026-12-25): the game's own HUD for mods (API version 10 hud_show, hud_text, hud_score, hud_side) and for free_for_all.
 *
 * The HUD is made of scenes, each filled by a "marshaller" (class UI...Marshaller, all from UIHeadsUpDisplaySceneMarshaller):
 *   - slot 35 = may it be seen now, the same function for all of them (FUN_141aa8aac): 0 = it fades out as if a menu came. So a part is hidden there.
 *   - the bar at the top: UITeamVersusMarshaller (34420c0, Beta 34422b8), slot 27 (FUN_141b4a9fc) fills it in every frame: this +0x8f0 = its model: +0xb48 the middle (FUN_1422c2f24 the timer's text,
 *     FUN_141b56438 the line "ROUND 1/3", a localized text with two numbers), +0xd88 the player's side, +0xb80 the other one (FUN_1422c1ab8 the score). this +0x4ec bit 3 = make the two lists of
 *     fighters again: FUN_141b4c2c8 sorts all records UIActorData (+0x28 team, +0xa4d a player, +0xa50 a bot and +0xa4e to be shown) into the one of team 1 (+0x930) and the other (+0x948).
 * A value of a mod goes in where the game sets its own, so nothing is set twice in a frame. All of it is the PC's own and gone with the match. */
typedef void (*pfn_TopBar)(uint8_t *m);
typedef void (*pfn_HudInt)(uint8_t *model, int v);
typedef void (*pfn_HudStr)(uint8_t *model, void **text);
typedef void (*pfn_HudRound)(uint8_t *model, uint32_t *id, const char *a, void *av, const char *b, void *bv);
typedef uint8_t (*pfn_HudSeen)(uint8_t *m);
static pfn_TopBar orig_TopBar, orig_TopLists;
static pfn_HudInt orig_HudScore;
static pfn_HudStr orig_HudTimer;
static pfn_HudRound orig_HudRound;
static pfn_HudSeen orig_HudSeen;
static SRWLOCK g_hud_lock = SRWLOCK_INIT;
static struct { char text[2][64]; int score[2]; uint8_t is[2]; } g_hud;             /* text: 0 the line above, 1 the timer */
static struct { char name[48]; int side; } g_hud_who[64]; static int g_hud_whon;
static volatile LONG g_hud_hidden;                 /* a bit for each fhu_hud_part */
static uint8_t *volatile g_hud_model;
static volatile LONG g_hud_lists;                  /* so many frames more the lists are made again */
static const struct { uint32_t vt; int part; } g_hud_vt[] = {
    { 0x34420C0, FHU_HUD_TOP }, { 0x34422B8, FHU_HUD_TOP }, { 0x3441D60, FHU_HUD_TOP }, { 0x3440A60, FHU_HUD_TOP }, { 0x343FDB0, FHU_HUD_MAP }, { 0x343EB08, FHU_HUD_FEATS }, { 0x343FC30, FHU_HUD_CHAT },
    { 0x343F4D8, FHU_HUD_KILLS }, { 0x3452F90, FHU_HUD_FIGHTERS }, { 0x3453280, FHU_HUD_FIGHTERS }, { 0x3453FE0, FHU_HUD_FIGHT }, { 0x34541C0, FHU_HUD_FIGHT }, { 0x3441130, FHU_HUD_RETICLE } };

static void *gs_new(const char *t) { void *s = NULL; ((void (*)(void **, const char *))(g_game_base + 0x0030033C))(&s, t); return s; }     /* the game's own strings */
static void gs_free(void **s) { if (*s) ((void (*)(void **, void **, void *, void *))(g_game_base + 0x002FF2CC))(s, s, g_game_base + 0x042BBC76, g_game_base + 0x042BBC77); }
static int hud_str(int which, char *out) {
    AcquireSRWLockShared(&g_hud_lock); memcpy(out, g_hud.text[which], 64); ReleaseSRWLockShared(&g_hud_lock);
    return out[0] != 0;
}
static int g_hud_timed;                            /* the game has set its timer in this frame */
static void hud_timer(uint8_t *model, const char *t) {
    void *s = gs_new(t), *w = NULL;
    uint8_t tmp[8];
    ((void (*)(void **, void **, void *))(g_game_base + 0x00FDAD8C))(&w, &s, tmp);
    orig_HudTimer(model, &w);
    if (w) ((void (*)(void **, void **, void *, void *))(g_game_base + 0x006508A8))(&w, &w, g_game_base + 0x0462C9FC, g_game_base + 0x042BACF0);
    gs_free(&s);
}
static void hook_HudTimer(uint8_t *model, void **text) {
    char t[64];
    uint8_t *m = g_hud_model;
    if (!m || model != m + 0xb48 || !hud_str(1, t)) { orig_HudTimer(model, text); return; }
    g_hud_timed = 1;
    hud_timer(model, t);
}
static void hook_HudRound(uint8_t *model, uint32_t *id, const char *a, void *av, const char *b, void *bv) {
    char t[64];
    uint8_t *m = g_hud_model;
    if (!m || model != m + 0xb48 || !hud_str(0, t)) { orig_HudRound(model, id, a, av, b, bv); return; }
    struct { void *p[2]; void *text; uint32_t id, pad; void *more; } loc = { { 0 } };      /* a localized text without an id: the text itself */
    loc.text = gs_new(t);
    ((void (*)(uint8_t *, void *))(g_game_base + 0x01B5A890))(model, &loc);
    ((void (*)(void *))(g_game_base + 0x00FA5824))(&loc);
}
static void hook_HudScore(uint8_t *model, int v) {
    uint8_t *m = g_hud_model;
    int side = !m ? -1 : model == m + 0xd88 ? 0 : model == m + 0xb80 ? 1 : -1;
    orig_HudScore(model, side >= 0 && g_hud.is[side] ? g_hud.score[side] : v);
}
static void hook_TopBar(uint8_t *m) {
    uint8_t *model = *(uint8_t **)(m + 0x8f0);
    char t[64];
    g_hud_model = model;
    if (g_hud_lists > 0) { InterlockedDecrement(&g_hud_lists); m[0x4ec] |= 8; }
    g_hud_timed = 0;
    orig_TopBar(m);
    if (!g_hud_timed && model && orig_HudTimer && hud_str(1, t)) hud_timer(model + 0xb48, t);
}
/* the lists: a fighter for whom a mod wants another side (or none) gets that team for the moment they are made */
static void hook_TopLists(uint8_t *m) {
    uint8_t *mgr = *(uint8_t **)(g_game_base + 0x0436A488), **l = NULL, *ch[64];
    int32_t team[64]; uint8_t flag[64][2];
    int k = 0, mine = api_local_team();
    uint32_t n = 0;
    if (g_hud_whon && rd_ok(mgr, 0x360) && (*(uint32_t *)(mgr + 0x358) & 0xfffc000)) { l = *(uint8_t ***)(mgr + 0x350); n = *(uint32_t *)(mgr + 0x358) & 0x3fff; }
    AcquireSRWLockShared(&g_hud_lock);
    for (uint32_t i = 0; i < n && k < 64 && rd_ok(l, 8 * (size_t)n); i++) {
        uint8_t *r = l[i], *s = rd_ok(r, 0xA60) ? *(uint8_t **)(r + 0x20) : NULL;
        if (!rd_ok(s, 16)) continue;
        for (int w = 0; w < g_hud_whon; w++) {
            size_t len = strlen(g_hud_who[w].name);
            if (!rd_ok(s, 12 + len + 1) || *(uint32_t *)s != len || _strnicmp((char *)s + 12, g_hud_who[w].name, len)) continue;
            ch[k] = r; team[k] = *(int32_t *)(r + 0x28); flag[k][0] = r[0xA4D]; flag[k][1] = r[0xA4E]; k++;
            if (g_hud_who[w].side < 0) r[0xA4D] = r[0xA4E] = 0;
            else *(int32_t *)(r + 0x28) = g_hud_who[w].side == 0 ? mine : mine == 1 ? 2 : 1;
            break;
        }
    }
    ReleaseSRWLockShared(&g_hud_lock);
    orig_TopLists(m);
    while (k-- > 0) { *(int32_t *)(ch[k] + 0x28) = team[k]; ch[k][0xA4D] = flag[k][0]; ch[k][0xA4E] = flag[k][1]; }
}
static uint8_t hook_HudSeen(uint8_t *m) {
    if (g_hud_hidden) {
        uint32_t vt = (uint32_t)(*(uint8_t **)m - g_game_base);
        for (size_t i = 0; i < sizeof(g_hud_vt) / sizeof(g_hud_vt[0]); i++) if (g_hud_vt[i].vt == vt && (g_hud_hidden >> g_hud_vt[i].part & 1)) return 0;
    }
    return orig_HudSeen(m);
}
static void hud_again(void) { InterlockedExchange(&g_hud_lists, 20); }              /* a team was changed */
static void hud_reset(void) {
    AcquireSRWLockExclusive(&g_hud_lock);
    memset(&g_hud, 0, sizeof(g_hud)); g_hud_whon = 0;
    ReleaseSRWLockExclusive(&g_hud_lock);
    InterlockedExchange(&g_hud_hidden, 0);
    g_hud_model = NULL;
}
static int hud_ready(void) {
    static int ok;
    if (ok) return ok > 0;
    static const uint8_t bar[] = { 0x48, 0x8B, 0xC4, 0x55, 0x53, 0x56 }, two[] = { 0x48, 0x89, 0x5C, 0x24, 0x08 }, rnd[] = { 0x4C, 0x8B, 0xDC, 0x49, 0x89, 0x5B, 0x08 }, li[] = { 0x48, 0x89, 0x4C, 0x24, 0x08 };
    ok = -1;
    orig_HudTimer = (pfn_HudStr)install_detour_to((void **)&orig_HudTimer, g_game_base + 0x022C2F24, two, sizeof(two), (void *)hook_HudTimer, "HudTimer");
    orig_HudRound = (pfn_HudRound)install_detour_to((void **)&orig_HudRound, g_game_base + 0x01B56438, rnd, sizeof(rnd), (void *)hook_HudRound, "HudRound");
    orig_HudScore = (pfn_HudInt)install_detour_to((void **)&orig_HudScore, g_game_base + 0x022C1AB8, two, sizeof(two), (void *)hook_HudScore, "HudScore");
    orig_HudSeen = (pfn_HudSeen)install_detour_to((void **)&orig_HudSeen, g_game_base + 0x01AA8AAC, two, sizeof(two), (void *)hook_HudSeen, "HudSeen");
    orig_TopLists = (pfn_TopBar)install_detour_to((void **)&orig_TopLists, g_game_base + 0x01B4C2C8, li, sizeof(li), (void *)hook_TopLists, "HudLists");
    if (orig_HudTimer && orig_HudRound && orig_HudScore && orig_HudSeen && orig_TopLists) orig_TopBar = (pfn_TopBar)install_detour_to((void **)&orig_TopBar, g_game_base + 0x01B4A9FC, bar, sizeof(bar), (void *)hook_TopBar, "HudTopBar");
    if (orig_TopBar) ok = 1; else conlog("! hud: the game's HUD can't be changed (unexpected game code)");
    return ok > 0;
}
static int api_hud_show(int part, int on) {
    if (part < FHU_HUD_TOP || part > FHU_HUD_RETICLE || !hud_ready()) return 0;
    if (on) InterlockedAnd(&g_hud_hidden, ~(1 << part)); else InterlockedOr(&g_hud_hidden, 1 << part);
    return 1;
}
static int api_hud_text(int which, const char *t) {
    if ((which != FHU_HUD_ROUND && which != FHU_HUD_TIMER) || !hud_ready()) return 0;
    AcquireSRWLockExclusive(&g_hud_lock);
    snprintf(g_hud.text[which == FHU_HUD_TIMER], 64, "%s", t ? t : "");
    ReleaseSRWLockExclusive(&g_hud_lock);
    return 1;
}
static int api_hud_score(int side, int v) {
    if (side < 0 || side > 1 || !hud_ready()) return 0;
    g_hud.score[side] = v; g_hud.is[side] = v >= 0;
    return 1;
}
static int api_hud_side(const char *name, int side) {
    if (!name || !name[0] || side < -1 || side > 2 || !hud_ready()) return 0;
    AcquireSRWLockExclusive(&g_hud_lock);
    int i = 0, change = 0;
    while (i < g_hud_whon && _stricmp(g_hud_who[i].name, name)) i++;
    if (side == 2) { if (i < g_hud_whon) { g_hud_who[i] = g_hud_who[--g_hud_whon]; change = 1; } }
    else if (i < 64) {
        change = i == g_hud_whon || g_hud_who[i].side != side;
        if (i == g_hud_whon) g_hud_whon++;
        snprintf(g_hud_who[i].name, sizeof(g_hud_who[i].name), "%s", name); g_hud_who[i].side = side;
    }
    ReleaseSRWLockExclusive(&g_hud_lock);
    if (change) hud_again();
    return i < 64;
}
static void hud_command(void *console, const char *a) {        /* developer: fh_hud round <text> | timer <text> | score <0|1> <n> | side <0|1|-1|2> <name> | hide <part> | show <part> | reset */
    char w[16] = "";
    int n = 0, x = 0, at = 0, r = 0;
    sscanf(a ? a : "", "%15s %n", w, &at);
    const char *rest = (a ? a : "") + at;
    if (!_stricmp(w, "round")) r = api_hud_text(FHU_HUD_ROUND, rest);
    else if (!_stricmp(w, "timer")) r = api_hud_text(FHU_HUD_TIMER, rest);
    else if (!_stricmp(w, "score") && sscanf(rest, "%d %d", &n, &x) == 2) r = api_hud_score(n, x);
    else if (!_stricmp(w, "side") && sscanf(rest, "%d %n", &n, &at) == 1) r = api_hud_side(rest + at, n);
    else if (!_stricmp(w, "hide") || !_stricmp(w, "show")) r = api_hud_show(atoi(rest), w[0] == 's');
    else if (!_stricmp(w, "reset")) { hud_reset(); hud_again(); r = 1; }
    console_print(console, r ? "fh_hud: done" : "fh_hud round <text> | timer <text> | score <0|1> <n> | side <0|1|-1|2> <name> | hide|show <1-8> | reset");
}
