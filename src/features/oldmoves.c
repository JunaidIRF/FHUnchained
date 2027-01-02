/* oldmoves.c (included from fhu_core.inc.c): fh_oldmoves 1 | 0 (2026-12-16, research/findings/old_movesets.md): the launch-era
 * moveset of the 12 launch heroes for the local player, with the old minion kill animations (they are part of it). One
 * command instead of fh_loadset + fh_rootset with ids: while it is on, in every match the hero's old root set and its
 * animation contents are loaded, and the fighter's decisions are made from it. Writing the set to the decision handler
 * (+0x58, what fh_rootset does) has no effect (live test 12-16: 0 of 6 attacks): every simulation step takes the root set
 * from the fighter's state (+0x558) and gives it to FUN_14142ccec(root set, parsing info = fighter +0x2C10, state, flag).
 * So that call gets the old set instead, for the local fighter only. The hook is put in when the command is first used.
 * This session only.
 * LAN (2027-01-01): every PC calculates the whole fight, so all have to load the old set of whoever wants one and use it from the same step on:
 *   1. a PC that joined says what its player wants ("FHU1|OLDW|<0 no, 1 fh_oldmoves, 100 + n fh_npcmoves>|<name>")
 *   2. when a match begins to load the host makes the list for it, it doesn't change until the next one: "FHU1|OLDL|<match>|<what>:<name>|.."
 *   3. every PC: as soon as the player's fighter is there, his old set and its animations are loaded; then the pair (player, set) is ready, and movegate.c gives it a time a
 *      little ahead, the same everywhere. The fighter is known by his number (+0x10) and the set he has, both are the same on every PC (the place in memory isn't).
 *   4. the host says all the time what there is by now ("FHU1|OLDX|<match>|<number>,<set>,<which>,<pair>|.."): a PC that comes in the middle loads it behind its loading screen */
#include "fhswitch.h"
static struct { const char *name; uint64_t live, old, anim[10]; } g_om[] = {
    { "Warden",      0x430E193F, 0xB5F4500C, { 0x28645C0B1, 0x26657530E, 0x266574714 } },
    { "Peacekeeper", 0x4AE37D0B, 0xB5F1B34A, { 0x2B499E2F4, 0x266573B23 } },
    { "Lawbringer",  0x4AE87282, 0xB5F503E9, { 0x26657592F } },
    { "Conqueror",   0x459B27D8, 0xB5F8815A, { 0x266576CDF, 0x266573870 } },
    { "Orochi",      0x44AF4475, 0xB5F369CB, { 0x266574A8C, 0x266575FD5 } },
    { "Kensei",      0x49B680E6, 0xB5F54428, { 0x266575A8A, 0x2665730B0 } },
    { "Nobushi",     0x4A5EBC59, 0xB5F7A1EA, { 0x2665766E6 } },
    { "Shugoki",     0x4B65B32F, 0xB5F7CD79, { 0x26657683E } },
    { "Berserker",   0x49A5C1EB, 0xB5F59431, { 0x266575E1A, 0x266575680 } },
    { "Raider",      0x4AE313B3, 0xB5F66BA4, { 0x266576206, 0x2665739CA } },
    { "Valkyrie",    0x4B61802C, 0xB5F26C21, { 0x266574456 } },
    { "Warlord",     0x459B5168, 0xB5F2DB36, { 0x2665745A9 } },
    /* fh_npcmoves (2026-12-18): the moves of Breach and story characters on any hero. live = 0: never a hero's own set.
     * Their animations: the generic content and the four factions' (which one the moves use is not known, all are loaded) */
    { "Guardian",    0, 0x16B4384B1, { 0x2665B1697, 0x2665B1539, 0x2665B15E3, 0x2665B163E, 0x26658C862 } },
    { "Captain",     0, 0x786A0974,  { 0x26658D0ED, 0x26658D0EE, 0x26658A8EC, 0x26658A8ED, 0x26658C2B3, 0x26658C2B4, 0x26658C345, 0x26658C346 } },
    { "King",        0, 0x149E6876E, { 0x26658AA5F, 0x26658B2B7, 0x26658D453, 0x26658BC24 } },
    { "test",        0, 0, { 0 } },                /* developer: fh_npcmoves test <root set id> */
};
#define OM_HEROES 12                               /* the first 12: launch heroes' old sets; then the fh_npcmoves ones */
#define OM_N (int)(sizeof(g_om) / sizeof(g_om[0]))
static volatile int g_om_on, g_om_npc = -1;       /* fh_oldmoves on; fh_npcmoves: index into g_om, -1 = off */
static int g_om_told;         /* told: the hero the "no old moveset" line was for (index + 1, -1 = other hero) */
static int g_om_state[OM_N];                       /* 0 nothing yet, 1 loading, 2 looking for it in memory, 3 ready, 4 failed */
static uint8_t *volatile g_om_set[OM_N];
static ULONGLONG g_om_at[OM_N];
static uint8_t *volatile g_om_f, *volatile g_om_from, *volatile g_om_to;   /* the local fighter, today's set, the old set */
static volatile LONG g_om_used;                    /* decisions made from the old set */
/* LAN: the players of this match's list, and their fighters with the set (only added during a match: the fight also goes back a few steps) */
#define OM_PL 32
static struct { int what; char name[48]; } g_oml[OM_PL]; static volatile LONG g_oml_n, g_oml_no;      /* no: for which match (matchno.c) */
static struct { volatile LONG what; volatile ULONGLONG at; uint32_t ip; char name[48]; } g_omw[LINK_PEERS];
static struct { uint32_t num; int k, g; uint64_t live, key; uint8_t *to; } g_omx[64]; static volatile LONG g_omx_n;
static struct { uint32_t num; int k; uint64_t live, key; } g_omr[64]; static volatile LONG g_omr_n, g_omr_no;      /* joined: what the host has (4.) */
static int apo_named(const char *n);                /* apollyon.c */
static int om_lan(void) { return g_link_role == 2 || mv_lan_active(); }
static int om_lan_at(const uint8_t *f, uint64_t live) {      /* its place in g_omx, -1 = none */
    uint32_t num = *(const uint32_t *)(f + 0x10);
    for (LONG i = g_omx_n - 1; i >= 0; i--) if (g_omx[i].num == num && (!live || g_omx[i].live == live)) return (int)i;
    return -1;
}
typedef uint8_t (*pfn_DecisionParse)(uint8_t *rs, uint8_t *info, uint8_t *state, uint8_t flag);
static pfn_DecisionParse orig_DecisionParse;
static uint8_t hook_DecisionParse(uint8_t *rs, uint8_t *info, uint8_t *state, uint8_t flag) {
    if (g_omx_n) {
        int i = rs ? om_lan_at(info - 0x2C10, *(uint64_t *)(rs + 0x18)) : -1;
        if (i >= 0 && mvg_open(g_omx[i].g)) { rs = g_omx[i].to; InterlockedIncrement(&g_om_used); }
    } else if (info - 0x2C10 == g_om_f) {
        if (g_om_on || g_om_npc >= 0) { if (rs == g_om_from) { rs = g_om_to; InterlockedIncrement(&g_om_used); } }
        else if (rs == g_om_to) rs = g_om_from;
    }
    if (g_mvc_swap_n) rs = mvc_set_for(rs);        /* moves/movecopy.c: a whole moveset of another hero, for everybody with this one */
    return orig_DecisionParse(rs, info, state, flag);
}
static int om_install(void) {                      /* sub rsp,0x38 / mov [rsp+0x20],r9b */
    static const uint8_t x[] = { 0x48, 0x83, 0xEC, 0x38, 0x44, 0x88, 0x4C, 0x24, 0x20 };
    if (!orig_DecisionParse) orig_DecisionParse = (pfn_DecisionParse)install_detour_to((void **)&orig_DecisionParse, g_game_base + 0x0142CCEC, x, sizeof(x), (void *)hook_DecisionParse, "DecisionParse");
    return orig_DecisionParse != NULL;
}

static DWORD WINAPI om_find_thread(void *p) {      /* the scan takes a second or more: not on the game's thread */
    int k = (int)(intptr_t)p;
    uint8_t *rs = NULL;
    for (int i = 0; i < 5 && !rs; i++) { if (i) Sleep(1000); rs = fhu_find_rootset(g_om[k].old); }
    g_om_set[k] = rs;
    MemoryBarrier();
    g_om_state[k] = rs ? 3 : 4;
    return 0;
}
static int om_loaded(uint64_t id) {                /* 1 loaded, 0 waiting, -1 failed */
    for (int i = 0; i < g_dl_n; i++) if (g_dl[i].id == id) { if (g_dl[i].state == 1) return 1; if (!g_dl[i].state) return 0; }
    return -1;
}
static void om_message(const char *t) {            /* the console and the log only (no pop-up to wait for) */
    char c[220];
    snprintf(c, sizeof(c), "%s: %s", g_om_npc >= 0 ? "fh_npcmoves" : "fh_oldmoves", t);
    console_print(NULL, c);
    conlog("~ %s", c);
}
static uint8_t *om_my_handler(uint8_t **fighter) {
    uint8_t *h = NULL;
    const char *me = api_local_name();
    AcquireSRWLockShared(&g_fhu_pl_lock);
    for (int i = 0; i < g_fhu_pln && !h; i++)
        if (!g_fhu_pl[i].bot && g_fhu_pl[i].fighter && me && !strcmp(g_fhu_pl[i].name, me)) { *fighter = g_fhu_pl[i].fighter; h = fhu_handler_of(*fighter); }
    ReleaseSRWLockShared(&g_fhu_pl_lock);
    return h;
}
/* the set his decisions are made from now, if it isn't his own; NULL = his own (featanim.c) */
static uint8_t *apo_set_of(uint8_t *f);            /* apollyon.c: the story's set, if he is Apollyon and has her moves */
static uint8_t *om_set_of(uint8_t *f) { uint8_t *apo = f ? apo_set_of(f) : NULL; if (!apo && f && g_omx_n) { int i = om_lan_at(f, 0); return i >= 0 && mvg_open(g_omx[i].g) ? g_omx[i].to : NULL; }
    return apo ? apo : f && f == g_om_f && (g_om_on || g_om_npc >= 0) ? g_om_to : NULL; }
static int om_step(int k) {                        /* main thread, again and again: loads set k and its animations. 3 = ready (g_om_set), 4 = failed */
    if (g_om_state[k] == 0) {
        int ok = dl_load(g_om[k].old) != 0;
        for (int i = 0; i < 10; i++) if (g_om[k].anim[i]) ok &= dl_load(g_om[k].anim[i]) != 0;
        g_om_at[k] = GetTickCount64();
        g_om_state[k] = ok ? 1 : 4;
    } else if (g_om_state[k] == 1) {
        int s = om_loaded(g_om[k].old);
        for (int i = 0; i < 10 && s == 1; i++) if (g_om[k].anim[i]) s = om_loaded(g_om[k].anim[i]);
        if (s < 0 || GetTickCount64() - g_om_at[k] > 240000) g_om_state[k] = 4;      /* (more than a minute on a slow disk: two games on one PC, 12-27) */
        else if (s == 1 && GetTickCount64() - g_om_at[k] > 3000) {      /* its moves and animations link up in the frames after */
            g_om_state[k] = 2;
            HANDLE th = CreateThread(NULL, 0, om_find_thread, (void *)(intptr_t)k, 0, NULL);
            if (th) CloseHandle(th); else g_om_state[k] = 4;
        }
    } else if (g_om_state[k] == 3 && (!fhu_is_rootset(g_om_set[k]) || *(uint64_t *)(g_om_set[k] + 0x18) != g_om[k].old)) g_om_state[k] = 0;      /* gone: load again */
    return g_om_state[k];
}
static int om_what(void) { return g_om_npc >= OM_HEROES ? 100 + g_om_npc : g_om_on ? 1 : 0; }
static void om_lan_reset(void) {                   /* main thread, a match begins to load (fhu_match_start, after its number) */
    InterlockedExchange(&g_omx_n, 0);
    if (g_link_role == 2) { InterlockedExchange(&g_omr_n, 0); if (g_oml_no != g_match_no) InterlockedExchange(&g_oml_n, 0); return; }
    LONG n = 0;
    ULONGLONG now = GetTickCount64();
    if (om_what() && api_local_name()[0]) { g_oml[n].what = om_what(); snprintf(g_oml[n++].name, 48, "%s", api_local_name()); }
    for (int p = 0; g_link_role == 1 && p < LINK_PEERS && n < OM_PL; p++)
        if (g_omw[p].at && now - g_omw[p].at < 60000 && g_omw[p].what && g_omw[p].name[0]) { g_oml[n].what = (int)g_omw[p].what; snprintf(g_oml[n++].name, 48, "%s", g_omw[p].name); }
    InterlockedExchange(&g_oml_no, g_match_no); InterlockedExchange(&g_oml_n, n);
    for (LONG i = 0; i < n && g_link_role == 1; i++) conlog("~ oldmoves: this match: %s has the moves of %s", g_oml[i].name, g_oml[i].what >= 100 ? g_om[g_oml[i].what - 100].name : "the launch");
}
static void om_link_has(const char *t);
static void om_link(const char *t, uint32_t ip) {  /* link thread: after "FHU1|OLD" */
    if (*t == 'X') { om_link_has(t + 2); return; }
    if (*t == 'W' && g_link_role == 1) {
        int what = 0, used = 0, p = -1, old = 0;
        if (sscanf(t, "W|%d|%n", &what, &used) < 1 || !used || what < 0 || (what > 1 && (what < 100 + OM_HEROES || what >= 100 + OM_N))) return;
        for (int i = 0; i < LINK_PEERS; i++) { if (g_omw[i].at && !strcmp(g_omw[i].name, t + used)) p = i; if (g_omw[i].at < g_omw[old].at) old = i; }      /* by his name: a PC can have two addresses */
        if (p < 0) { p = old; g_omw[p].at = 0; snprintf(g_omw[p].name, 48, "%s", t + used); }
        g_omw[p].ip = ip; InterlockedExchange(&g_omw[p].what, what); g_omw[p].at = GetTickCount64();
    } else if (*t == 'L' && g_link_role == 2) {
        long no = 0; LONG n = 0;
        if (sscanf(t, "L|%ld", &no) != 1 || !no || no == g_oml_no) return;
        for (const char *p = strchr(t + 2, '|'); p && n < OM_PL; p = strchr(p + 1, '|')) {
            int what = 0, used = 0, k;
            if (sscanf(p + 1, "%d:%n", &what, &used) < 1 || !used || (what != 1 && (what < 100 + OM_HEROES || what >= 100 + OM_N))) continue;
            k = (int)strcspn(p + 1 + used, "|");
            if (k > 0 && k < 48) { g_oml[n].what = what; snprintf(g_oml[n++].name, 48, "%.*s", k, p + 1 + used); }
        }
        InterlockedExchange(&g_oml_n, 0); MemoryBarrier(); InterlockedExchange(&g_oml_no, (LONG)no); InterlockedExchange(&g_oml_n, n);
    }
}
static void om_link_has(const char *t) {           /* link thread: the rest of "FHU1|OLDX|" */
    long no = 0; LONG n = 0;
    if (g_link_role != 2 || sscanf(t, "%ld", &no) != 1 || !no) return;
    InterlockedExchange(&g_omr_n, 0);
    for (const char *p = strchr(t, '|'); p && n < 64; p = strchr(p + 1, '|')) {
        unsigned num; int k; unsigned long long live, key;
        if (sscanf(p + 1, "%x,%llx,%d,%llx", &num, &live, &k, &key) < 4 || k < 0 || k >= OM_N) continue;
        g_omr[n].num = num; g_omr[n].k = k; g_omr[n].live = live; g_omr[n++].key = key;
    }
    InterlockedExchange(&g_omr_no, (LONG)no); MemoryBarrier(); InterlockedExchange(&g_omr_n, n);
}
static int om_lan_add(uint32_t num, int k, uint64_t live, uint64_t key) {      /* main thread; the set is loaded. Its place, -1 = no room */
    int g = g_omx_n < 64 ? mvg_get(key, g_om[k].old ^ live << 40) : -1, at = (int)g_omx_n;
    if (g < 0) return -1;
    g_mvg[g].own = 1; g_mvg[g].sig = (uint32_t)(live ^ g_om[k].old);
    g_omx[at].num = num; g_omx[at].k = k; g_omx[at].g = g + 1; g_omx[at].live = live; g_omx[at].key = key; g_omx[at].to = g_om_set[k];
    MemoryBarrier(); InterlockedIncrement(&g_omx_n);
    return at;
}
static void om_lan_late(void) {                    /* main thread, joined, also behind the loading screen */
    if (!g_omr_n || g_omr_no != g_match_no || match_old() || !mvg_match_on()) return;      /* (match_old: this PC was faster, the host still talks of the match before, 2027-01-02) */
    for (LONG i = 0; i < g_omr_n; i++) {
        int there = 0;
        for (LONG j = 0; j < g_omx_n; j++) there |= g_omx[j].num == g_omr[i].num && g_omx[j].live == g_omr[i].live;
        if (there || om_step(g_omr[i].k) != 3) continue;
        int at = om_lan_add(g_omr[i].num, g_omr[i].k, g_omr[i].live, g_omr[i].key);
        if (at >= 0) { InterlockedExchange(&g_mvg[g_omx[at].g - 1].ready, 1); conlog("~ oldmoves: LAN: number %x has the moves of %s (the host says it)", g_omr[i].num, g_om[g_omr[i].k].name); }
    }
}
static void om_lan_send(void) {                    /* main thread, every frame: once a second */
    static ULONGLONG next;
    ULONGLONG now = GetTickCount64();
    if (now < next) return;
    next = now + 1000;
    char m[1400]; int k;
    if (g_link_role == 2) { if (api_local_name()[0]) link_send_all(m, snprintf(m, sizeof(m), "FHU1|OLDW|%d|%s", om_what(), api_local_name())); return; }
    if (!g_oml_no) return;
    k = snprintf(m, sizeof(m), "FHU1|OLDL|%ld", (long)g_oml_no);
    for (LONG i = 0; i < g_oml_n; i++) k += snprintf(m + k, sizeof(m) - k, "|%d:%s", g_oml[i].what, g_oml[i].name);
    link_send_all(m, k);
    if (!g_omx_n) return;
    k = snprintf(m, sizeof(m), "FHU1|OLDX|%ld", (long)g_oml_no);
    for (LONG i = 0; i < g_omx_n && k < (int)sizeof(m) - 64; i++) k += snprintf(m + k, sizeof(m) - k, "|%x,%llx,%d,%llx", g_omx[i].num, (unsigned long long)g_omx[i].live, g_omx[i].k, (unsigned long long)g_omx[i].key);
    link_send_all(m, k);
}
static uint64_t om_key(const char *name, uint32_t num) { uint64_t h = 0xcbf29ce484222325ull; for (; *name; name++) h = (h ^ (uint8_t)*name) * 0x100000001b3ull; h = (h ^ num) * 0x100000001b3ull; return MVG_OLD | (h >> 4 & 0x0FFFFFFFFFFFFFFFull); }
static int om_hero_of(uint64_t id) { for (int i = 0; i < OM_HEROES; i++) if (g_om[i].live == id) return i; return -1; }
static void om_lan_tick(void) {                    /* main thread, a LAN match runs */
    if (g_oml_no != g_match_no || match_old()) return;
    for (LONG i = 0; i < g_oml_n; i++) {
        uint8_t *f = api_fighter(g_oml[i].name), *h = f ? fhu_handler_of(f) : NULL, *now = h ? *(uint8_t **)(h + 0x58) : NULL;
        if (!fhu_is_rootset(now) || apo_named(g_oml[i].name)) continue;
        uint64_t live = *(uint64_t *)(now + 0x18);
        int k = g_oml[i].what >= 100 ? g_oml[i].what - 100 : om_hero_of(live), me = !strcmp(g_oml[i].name, api_local_name());
        if (k < 0) { if (me && g_om_told != -1) { g_om_told = -1; om_message("This hero has no old moveset (only the 12 launch heroes do)"); } continue; }
        int at = om_lan_at(f, live);
        if (at < 0) {
            if (om_step(k) != 3) { if (g_om_state[k] == 4 && me && g_om_told != -3) { g_om_told = -3; om_message("The moves could not be loaded: today's for everybody in this match"); } continue; }
            if (!sim_seen() || (at = om_lan_add(*(uint32_t *)(f + 0x10), k, live, om_key(g_oml[i].name, *(uint32_t *)(f + 0x10)))) < 0) continue;
            conlog("~ oldmoves: LAN: %s (number %x): the %s moves of %s are here", g_oml[i].name, g_omx[at].num, k >= OM_HEROES ? "" : "old", g_om[k].name);
        }
        struct mvg *e = &g_mvg[g_omx[at].g - 1];
        if (!e->ready) InterlockedExchange(&e->ready, 1);
        if (me && e->on && mvg_open_now(g_omx[at].g) && g_om_told != 100 + k) {
            char t[120]; g_om_told = 100 + k;
            snprintf(t, sizeof(t), k >= OM_HEROES ? "%s moves: ON (fh_npcmoves 0 = back, from the next match on)" : "Old %s moveset: ON (fh_oldmoves 0 = back, from the next match on)", g_om[k].name); om_message(t);
        }
    }
}
static void oldmoves_tick(void) {                  /* main thread, every frame */
    uint8_t *f = NULL, *h = NULL;
    if (om_lan()) {
        om_lan_send();
        g_om_f = NULL;
        if ((!g_oml_n && !g_omr_n) || (!orig_DecisionParse && !om_install())) return;
        if (g_link_role == 2) om_lan_late();
        if (!mods_in_match()) { g_om_told = 0; return; }
        om_lan_tick();
        return;
    }
    if (!orig_DecisionParse) return;
    if (!mods_in_match() || !(h = om_my_handler(&f))) { g_om_f = NULL; return; }
    if (f != g_om_f) {                             /* a new match or a respawn: the sets are checked again */
        g_om_f = NULL;
        if (fhu_is_rootset(g_om_from) && fhu_is_rootset(g_om_to) && *(uint8_t **)(h + 0x58) == g_om_from) g_om_f = f;
    }
    if (!g_om_on && g_om_npc < 0) return;
    uint8_t *now = *(uint8_t **)(h + 0x58);
    if (!fhu_is_rootset(now)) return;
    uint64_t id = *(uint64_t *)(now + 0x18);
    int k = 0, npc = g_om_npc;
    if (npc >= OM_HEROES && npc < OM_N) k = npc;   /* any hero: its own set (handler +0x58 keeps it) is swapped for this one */
    else while (k < OM_HEROES && g_om[k].live != id) k++;
    if (npc < OM_HEROES && k == OM_HEROES) {   /* the old one already, or a hero without one */
        for (int i = 0; i < OM_HEROES; i++) if (g_om[i].old == id) return;
        if (g_om_told != -1) { g_om_told = -1; om_message("This hero has no old moveset (only the 12 launch heroes do)"); }
        return;
    }
    char t[160];
    int was = g_om_state[k], st = om_step(k);
    if (was != st && (st == 1 || (st == 4 && was != 2))) {
        snprintf(t, sizeof(t), st == 1 ? (k >= OM_HEROES ? "Loading the %s's moves..." : "Loading the old %s moveset...") : k >= OM_HEROES ? "The %s's moves could not be loaded" : "The old %s moveset could not be loaded", g_om[k].name);
        om_message(t);
    }
    if (st == 3) {
        uint8_t *rs = g_om_set[k];
        if (g_om_f != f || g_om_from != now || g_om_to != rs) { g_om_f = NULL; g_om_from = now; g_om_to = rs; MemoryBarrier(); g_om_f = f; }
        if (g_om_told != k + 1) { g_om_told = k + 1; snprintf(t, sizeof(t), k >= OM_HEROES ? "%s moves: ON (fh_npcmoves 0 = back)" : "Old %s moveset: ON (fh_oldmoves 0 = back)", g_om[k].name); om_message(t); }
    }
}
static void oldmoves_command(void *console, const char *a) {
    char w[16] = "", m[260];
    sscanf(a ? a : "", "%15s", w);
    int was = g_om_on;
    if (fh_is_on(w)) g_om_on = 1;
    else if (fh_is_off(w)) g_om_on = 0;
    else if (w[0]) { console_print(console, "Usage: fh_oldmoves 1 | 0   (the 12 launch heroes)"); return; }
    if (g_om_on && !om_install()) { g_om_on = 0; console_print(console, "fh_oldmoves: not possible with this game version"); return; }
    if (g_om_on && !was) { g_om_told = 0; for (int i = 0; i < OM_N; i++) if (g_om_state[i] == 4) g_om_state[i] = 0; }
    snprintf(m, sizeof(m), g_om_on ? om_lan() ? "fh_oldmoves 1: on from the next match on, until you close the game (the 12 launch heroes)" : "fh_oldmoves 1: on until you close the game (the 12 launch heroes)"
                                   : "fh_oldmoves 0: off, today's movesets");
    console_print(console, m);
    conlog("~ %s (%ld decisions made from old sets so far)", m, (long)g_om_used);
}
static void npcmoves_command(void *console, const char *a) {
    char w[16] = "", m[300];
    unsigned long long id = 0;
    sscanf(a ? a : "", "%15s %llx", w, &id);
    int k = -1;
    if (!_stricmp(w, "test") && id) {             /* developer: any hero's moves */
        g_om[OM_N - 1].old = id; g_om[OM_N - 1].anim[0] = 0;
        for (size_t i = 0; i < sizeof(g_mva_heroanim) / sizeof(g_mva_heroanim[0]); i++) if (g_mva_heroanim[i].rootset == id) g_om[OM_N - 1].anim[0] = g_mva_heroanim[i].anim;
        g_om_state[OM_N - 1] = 0;
    } else if (!g_om[OM_N - 1].old && !_stricmp(w, "test")) w[0] = '?';
    for (int i = OM_HEROES; i < OM_N; i++) if (!_stricmp(w, g_om[i].name)) k = i;
    if (k < 0 && !fh_is_off(w)) {
        console_print(console, "Usage: fh_npcmoves guardian | captain | king | 0");
        return;
    }
    if (k >= 0 && !om_install()) { console_print(console, "fh_npcmoves: not possible with this game version"); return; }
    if (k >= 0) { g_om_told = 0; if (g_om_state[k] == 4) g_om_state[k] = 0; }
    g_om_npc = k;
    if (k < 0) g_om_told = 0;
    snprintf(m, sizeof(m), k >= 0 ? "fh_npcmoves %s, until you close the game"
                                  : "fh_npcmoves 0: off%s", k >= 0 ? g_om[k].name : g_om_on ? " (fh_oldmoves is still on)" : ", your hero's own moves");
    console_print(console, m);
    conlog("~ %s (%ld decisions made from other sets so far)", m, (long)g_om_used);
}
