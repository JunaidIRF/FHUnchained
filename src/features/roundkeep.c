/* roundkeep.c (included by version_proxy.c, 2026-12-22): a round that one team can't win, for mods (API version 9 keep_round) and
 * fh_keepround (developer): e.g. Elimination goes on when every enemy is down, so that more can come (examples/survival).
 *
 * The match manager (DAT_14436a5a0 +0x20 +0xB90) keeps in its simulation state +0x1C MatchPhase, +0x20 MatchResolutionReason
 * (EndOfMatchReason), +0x24 MatchResolutionTimeMS, +0x28 MatchResolutionWinnerTeamID. Every tick FUN_1412ed680 works out whether the
 * mode's rule is met (FUN_1412eda80 the reason, FUN_1412edee8 the winner) and hands it to FUN_1412eea48(manager, time, reason, winner),
 * the one place that writes a decision; from then on FUN_1412ed058 sets the phase to Resolution (3), then EndOfMatch (4), by the time
 * that has passed. A decision that is not written there leaves the round running, and the rule is asked again on the next tick: once
 * it is no longer met, or the other team wins, everything is as in the normal game.
 * All PCs run the same simulation, so the host's setting goes to the others with the rules (rules.c). */
static volatile LONG g_rk_win;                   /* a mod ends the round for this team (fighters.c api_end_round), 0 = no */
static volatile uint32_t g_rk_win_at;            /* in this step; for 5 seconds, then the decision is made and the next round is another one */
static volatile LONG g_rk_team;                 /* the team that can't win the round now, -1 = none can, 0 = the game's own rule */
typedef void (*pfn_RoundDecide)(uint8_t *mgr, uint32_t t, int reason, int winner);
static pfn_RoundDecide orig_RoundDecide;
static void hook_RoundDecide(uint8_t *mgr, uint32_t t, int reason, int winner) {
    static volatile LONG kept;
    int team = rule_extra_now(RX_KEEP), win = (int)g_rk_win;
    if (win && t >= g_rk_win_at && t - g_rk_win_at < 5000) { orig_RoundDecide(mgr, t, reason >= 3 && winner == win ? reason : 5, win); return; }      /* 5 = the other team is down */
    /* 1, 2 = ended by a cheat, 11-14 = forfeit, abandoned, return match ...: always as the game wants */
    if (team && (team == 9 || winner == team) && reason >= 3 && reason <= 8) {
        if (InterlockedIncrement(&kept) == 1) conlog("~ round: at %u team %d would win (reason %d): the round goes on", t, winner, reason);
        return;
    }
    if (reason == 0) InterlockedExchange(&kept, 0);
    orig_RoundDecide(mgr, t, reason, winner);
}
static void rk_set(int team, const char *who) {
    if (team < -1 || team > 8) team = 0;
    if (InterlockedExchange(&g_rk_team, team) == team) return;
    if (team == -1) conlog("~ round: nobody can win the round now (%s)", who);
    else if (team) conlog("~ round: team %d can't win the round (%s)", team, who);
    else conlog("~ round: the game's own rule again (%s)", who);
}
static int api_keep_round(int team) {           /* host */
    if (!orig_RoundDecide || g_link_role == 2 || team < -1 || team > 8) return 0;
    rk_set(team, "a mod or fh_keepround");
    rule_extra_set(RX_KEEP, team == -1 ? 9 : team);
    return 1;
}
static void keepround_command(void *console, const char *a) {
    char m[120];
    if (a && a[0]) api_keep_round(atoi(a));
    snprintf(m, sizeof(m), !orig_RoundDecide ? "fh_keepround: not possible (unexpected game code)" : g_rk_team == -1 ? "fh_keepround -1: nobody can win the round (0 = normal)" : g_rk_team ? "fh_keepround: team %ld can't win the round (0 = normal)"
             : "fh_keepround 0: normal rounds. fh_keepround <team>: that team can't win the round", (long)g_rk_team);
    console_print(console, m);
}
static void roundkeep_install(uint8_t *base) {
    static const uint8_t e[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10 };
    orig_RoundDecide = (pfn_RoundDecide)install_detour_to((void **)&orig_RoundDecide, base + 0x012EEA48, e, sizeof(e), (void *)hook_RoundDecide, "RoundDecide");
}
