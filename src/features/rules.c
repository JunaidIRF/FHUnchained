/* rules.c (included by fhu_core.inc.c, 2026-12-22): what the fighters may do in this match (feats, reviving, feints, parries, dodges ...), for mods
 * (API version 9 rule) and fh_rule (developer).
 *
 * Every fighter has an ActorCapabilitySet, 50 switches ("AllowFeats", "AllowRevive" ...) that the mode, his state and modifiers set. The game asks
 * FUN_1414a9b84(set, crc32 of the name) for one of them, everywhere. A rule here answers instead, for every fighter: 1 allowed, 0 forbidden. All PCs run
 * the same simulation: the host's rules go to the others ("FHU1|RULES|<hash>:<0/1>,..."), and every new match starts without any. */
static const char *const g_rule_names[] = { "AllowAimedAt", "AllowAttackChains", "AllowBalance", "AllowBoostCP", "AllowBounty", "AllowBrace", "AllowCanRevive",
    "AllowCaptureCP", "AllowCheat", "AllowChipDamageReceived", "AllowCommunication", "AllowConsumeFeatCharges", "AllowDeflect", "AllowDodge", "AllowDuelMode",
    "AllowEmote", "AllowFeats", "AllowFeint", "AllowFinishKillDowned", "AllowFinishKillRespawnPenalty", "AllowGuardBreak", "AllowHealth", "AllowHold", "AllowInspire",
    "AllowInteraction", "AllowLadder", "AllowLightAttack", "AllowLock", "AllowLockTarget", "AllowLockedOn", "AllowLockedOnOnlyFrom", "AllowMelee", "AllowMovement",
    "AllowParry", "AllowRespawn", "AllowRevenge", "AllowRevengeGiven", "AllowRevive", "AllowRoll", "AllowRope", "AllowRun", "AllowSnappedOn", "AllowSpecials",
    "AllowSprint", "AllowStackCaptureRateCP", "AllowStanceChange", "AllowStrongAttack", "AllowThrow", "AllowUpgradeCP", "AllowWallHit", "AllowZoneAttack" };
#define RULE_N ((int)(sizeof(g_rule_names) / sizeof(g_rule_names[0])))
typedef uint64_t (*pfn_Capability)(void *set, uint32_t what);
static pfn_Capability orig_Capability;
/* The rules, all of them, from one step of the simulation on until the next ones (the last eight changes, by number): every PC has to change in the same step. At first a change counted when its message came, up to a second
 * later on the other PC: opening the map editor (Movement and the attacks off) ended a LAN match after a while, "Recovering game state" (12-26). As the rules of one fighter (fighters.c) */
#define RS_N 8
#define RS_LEAD 700                                /* ms: that far ahead a change is set when others are in the match; it is sent four times in 600 ms, then every second */
#define RULE_ALL (RULE_N + RX_N)                   /* and free_for_all, lock_feats, keep_round (12-26: they had messages of their own, without a step) */
static struct ruleset { volatile uint32_t num, from; volatile int8_t on[RULE_ALL]; } g_rset[RS_N];
static uint32_t g_rset_hash[RULE_N], g_rset_num;   /* the number of the last one */
static volatile LONG g_rset_any, g_rset_say;
static int lan_others(void);                       /* botspawn.c */
static int rule_at(uint32_t now, int k) {
    uint32_t num = 0;
    int r = -1;
    for (int s = 0; s < RS_N; s++) { const struct ruleset *q = &g_rset[s]; if (q->num > num && now >= q->from) { num = q->num; r = q->on[k]; } }
    return r;
}
static int rule_place(uint32_t hash) { int k = 0; while (k < RULE_N && g_rset_hash[k] != hash) k++; return k; }
static int rule_get(uint32_t hash) {             /* the last word: 1 allowed, 0 forbidden, -1 as the mode has it */
    int k = rule_place(hash);
    const struct ruleset *q = &g_rset[g_rset_num % RS_N];
    return k < RULE_N && g_rset_num && q->num == g_rset_num ? q->on[k] : -1;
}
static uint64_t hook_Capability(void *set, uint32_t what) {
    if (g_rset_any) { int k = rule_place(what), r = k < RULE_N ? rule_at(sim_time(), k) : -1; if (r >= 0) return (uint64_t)r; }
    return orig_Capability(set, what);
}
static void rules_put(uint32_t num, uint32_t from, const int8_t *on, const char *who) {
    struct ruleset *q = &g_rset[num % RS_N];
    const struct ruleset *was = &g_rset[g_rset_num % RS_N];
    int any = 0;
    static const char *const extra[RX_N] = { "everyone against everyone", "only given feats", "a round nobody or one team can't win:" };
    for (int k = 0; k < RULE_ALL; k++) {
        int old = g_rset_num && was->num == g_rset_num ? was->on[k] : -1;
        if (k >= RULE_N && old <= 0 && on[k] <= 0) continue;
        if (old != on[k]) conlog("~ rules: %s %s from %u on (%s)", k < RULE_N ? g_rule_names[k] : extra[k - RULE_N], on[k] < 0 ? "as the mode has it" : on[k] ? "on" : "off", from, who);
        any |= on[k] >= 0;
    }
    q->num = 0;
    MemoryBarrier();
    for (int k = 0; k < RULE_ALL; k++) q->on[k] = on[k];
    q->from = from;
    MemoryBarrier();
    q->num = num;
    if (num > g_rset_num) g_rset_num = num;
    if (any) InterlockedExchange(&g_rset_any, 1);
}
static void rules_reset(void) {                  /* host, a new match: none. As a change of its own, so that a PC that joined doesn't keep one of the match before */
    int8_t none[RULE_ALL];
    memset(none, -1, sizeof(none));
    InterlockedExchange(&g_rset_any, 0);
    if (!g_rset_num) return;
    for (int i = 0; i < RS_N; i++) g_rset[i].num = 0;
    rules_put(g_rset_num + 1, 0, none, "a new match");
}
static void rules_joined(void) { InterlockedExchange(&g_rset_any, 0); for (int i = 0; i < RS_N; i++) g_rset[i].num = 0; g_rset_num = 0; }      /* another host counts from 1 */
static void rule_change(int k, int v);
static int api_rule(const char *name, int on) {  /* host */
    if (!orig_Capability || g_link_role == 2 || !name) return 0;
    char full[64];
    snprintf(full, sizeof(full), "%s%s", _strnicmp(name, "Allow", 5) ? "Allow" : "", name);
    int k = 0, v = on < 0 ? -1 : on ? 1 : 0;
    while (k < RULE_N && _stricmp(g_rule_names[k], full)) k++;
    if (k == RULE_N) return 0;
    rule_change(k, v);
    return 1;
}
static void rule_change(int k, int v) {            /* host */
    int8_t all[RULE_ALL];
    uint32_t from = sim_seen() + (lan_others() ? RS_LEAD : 0);
    const struct ruleset *top = &g_rset[g_rset_num % RS_N];
    int there = g_rset_num && top->num == g_rset_num;
    for (int i = 0; i < RULE_ALL; i++) all[i] = there ? top->on[i] : -1;
    if (all[k] == v || (k >= RULE_N && v == 0 && all[k] < 0)) return;
    all[k] = (int8_t)v;
    rules_put(g_rset_num && g_rset[g_rset_num % RS_N].from == from ? g_rset_num : g_rset_num + 1, from, all, "a mod or fh_rule");      /* (many at once are one change) */
    InterlockedExchange(&g_rset_say, 1);
}
static void rule_extra_set(int x, int v) { if (g_link_role != 2) rule_change(RULE_N + x, v); }
static int rule_extra_now(int x) { int r = g_rset_any ? rule_at(sim_time(), RULE_N + x) : 0; return r > 0 ? r : 0; }
static void rules_send(void) {                   /* link thread, host, every 150 ms: a new change four times, all that still counts every second */
    static int again; static ULONGLONG last;
    ULONGLONG now = GetTickCount64();
    if (InterlockedExchange(&g_rset_say, 0)) again = 4;
    if (again <= 0 && now - last < 1000) return;
    last = now; again -= again > 0;
    uint32_t sim = sim_seen(), top = g_rset_num;
    for (int i = 0; i < RS_N; i++) {
        const struct ruleset *q = &g_rset[i];
        uint32_t num = q->num, from = q->from;
        char m[120], r[RULE_ALL + 1];
        if (!num || (num != top && from + 300 < sim)) continue;
        for (int k = 0; k < RULE_ALL; k++) r[k] = q->on[k] < 0 ? '-' : (char)('0' + q->on[k]);
        r[RULE_ALL] = 0;
        if (q->num == num) link_send_all(m, snprintf(m, sizeof(m), "FHU1|RULES|%u|%u|%s", num, from, r));
    }
}
static void rules_recv(const char *t) {          /* link thread, a PC that joined */
    unsigned num, from; char r[64] = ""; int8_t on[RULE_ALL];
    if (sscanf(t, "%u|%u|%60[-0-9]", &num, &from, r) != 3 || strlen(r) != RULE_ALL || !num) return;
    const struct ruleset *q = &g_rset[num % RS_N];
    int other = q->num != num;
    if (q->num > num) return;
    for (int k = 0; k < RULE_ALL; k++) { on[k] = r[k] == '-' ? -1 : (int8_t)(r[k] - '0'); other |= q->on[k] != on[k]; }
    if (!other && q->from == from) return;
    if (from && sim_seen() >= from && mods_in_match()) conlog("! rules: LAN: the host's change came late (%u, now %u)", from, sim_seen());
    rules_put(num, from, on, "the host");
    if (num != g_rset_num) return;
    ffa_set(on[RULE_N + RX_FFA] > 0, "the host");       /* what is only shown */
    ft_lock_set(on[RULE_N + RX_FEATS] > 0, "the host");
    rk_set(on[RULE_N + RX_KEEP] == 9 ? -1 : on[RULE_N + RX_KEEP] > 0 ? on[RULE_N + RX_KEEP] : 0, "the host");
}
static void rule_command(void *console, const char *a) {           /* fh_rule | fh_rule <name> 1 | 0 | -1 */
    char w[48] = "", m[160];
    int on = 2;
    if (sscanf(a ? a : "", "%47s %d", w, &on) == 2 && on >= -1 && on <= 1) {
        snprintf(m, sizeof(m), api_rule(w, on) ? "fh_rule: %s %s" : "fh_rule: no rule %s (fh_rule lists them)", w, on < 0 ? "as the mode has it" : on ? "on" : "off");
        console_print(console, m);
        return;
    }
    int k = 0;
    for (int i = 0; i < RULE_N; i++) {
        int r = rule_get(flow_hash(g_rule_names[i]));
        if (k + (int)strlen(g_rule_names[i]) > 98) { console_print(console, m); k = 0; }
        k += snprintf(m + k, sizeof(m) - k, "%s%s%s", k ? ", " : "  ", g_rule_names[i] + 5, r < 0 ? "" : r ? " = on" : " = off");
    }
    console_print(console, m);
    console_print(console, "fh_rule <name> 1 | 0 | -1 (-1 = as the mode has it), for this match");
}
static void rules_install(uint8_t *base) {
    for (int k = 0; k < RULE_N; k++) g_rset_hash[k] = flow_hash(g_rule_names[k]);
    static const uint8_t e[] = { 0xB8, 0xF7, 0x5B, 0x48, 0x8C, 0x3B, 0xD0 };
    orig_Capability = (pfn_Capability)install_detour_to((void **)&orig_Capability, base + 0x014A9B84, e, sizeof(e), (void *)hook_Capability, "Capability");
}
