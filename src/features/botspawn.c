/* botspawn.c (included by version_proxy.c, 2026-12-22): bots that come and go during a match, for mods (API version 9
 * bot_add / bot_remove) and fh_bots (developer).
 *
 * How the game fills a team (GameplaySessionAgentHandler h = session +0x7F0): every team has reserved slots (h +0x58 teams, count +0x60;
 * team +0 id, +8 slots of 0x30 bytes, count +0x10 low 14 bits): +0 requested bot id, +8 player id (-1), +0x10 player agent, +0x18 bot agent,
 * +0x20 type (0 a player's place, 1 a bot's), +0x24 team, +0x28 index, +0x2C removed. InitializeReservedSlots FUN_140b75244 makes them from
 * the mode's team table: the extra slots of a team are type 1 with index 100+. UpdateReservedSlots FUN_140b75480(h, 0), which the session's
 * in-game update FUN_140bb9e80 calls by itself while a match runs, asks for a bot (GenerateAgentUniqueID FUN_140b75dcc, then
 * FUN_140ba9c44(session, id, team, index, type)) for every type 1 slot without one. When a bot agent comes or goes, the slot of its team
 * (agent +0xA0) and index (agent +0xA4) gets the agent or is cleared (FUN_140b758c4 / FUN_140b75940): a cleared type 1 slot is filled again.
 *
 * So a bot is added by one more type 1 slot (index 200+, the game's own end at 100+), put in with the game's array add FUN_140b76414 from
 * inside FUN_140bb9e80, before the game's own work there. The request of a type 1 slot goes to FUN_14171a0f0(manager, id, team, index):
 * index - 100 below the team's lobby size (FUN_1416fb3a0) takes FUN_141a6e5e4(DAT_14436a440, team, number, id), which makes a bot from the
 * match's own settings (the mode's own extra bots come this way); anything else takes FUN_141a6e714, which needs prepared requests of that
 * team (none in Hero Tactics: the 2026-12-22 test got the request and no bot). Our slots always take FUN_141a6e5e4, with the number = the slot
 * modulo the mode's team size, so in rounds modes the bot starts at a start place that exists (like hook_BotForSlot). A bot goes the way the game removes one (FUN_140b95254(session, agent id, 2), as
 * when a player takes a bot's place): its slot first becomes type 2, which UpdateReservedSlots never fills, and is taken out of the array once
 * the bot has left. Only bots added here can be removed. Host only; the session sends the new agents to the other PCs itself. */

/* A certain character (bot_add_as; 2026-12-22): a bot is made from a BotSpawnRequest (0x128 bytes: +0x78 the handle of his BotSpawnDescriptor = hero,
 * looks, level, tactics; +0x80 / +0x84 which of its customizations, +0xA0 a config that wins over the descriptor's own). FUN_141a71bc0 fills a list of
 * them, FUN_141a6fb4c checks it, FUN_141a729d4 makes the agents. While one of our slots with a character is worked on, the check's hook puts his
 * descriptor in. bot_table.h has those a match can load (the arcade's bosses and guests; the story's are only
 * in its maps). They are loaded first, with everything they link to (dl_load_all). */
#include "bot_table.h"
#define BK_N ((int)(sizeof(g_bot_kinds) / sizeof(g_bot_kinds[0])))
static struct { int team; uint64_t id; ULONGLONG at; } g_bk_wait[64];   /* asked for, maybe still loading (main thread) */
static int g_bk_nwait;
static int g_sim_n;
struct sold {                                      /* soldiers in a LAN match, see hook_AgentStart */
    uint32_t seq, t; int team, kind, cm[3]; };
static struct sold g_sold[64], g_sold_rx[64];     /* by number: host's own, received */
static volatile LONG g_sold_n, g_sold_done;       /* host: given out; joined PC: made */
static volatile LONG g_bk_tell[8], g_bk_telln, g_bk_rx[8];    /* LAN: see bk_link_send */
static uint64_t g_bk_queue[16][64], g_bk_slot[16][256], g_bk_now;   /* per team: the characters of the slots to add, of the slots (index - 200) */
static int g_bk_nqueue[16];
static volatile LONG g_bk_slow;                   /* fh_lan slow <s> (developer): this PC needs that much longer to load a character */
static uint8_t g_bk_have[LINK_PEERS][BK_N];                   /* host: what each PC has */
#define BS_FIRST 200                  /* slot indices of the bots added here */
static volatile LONG g_bs_add[16], g_bs_rem[16];  /* asked for, not done yet */
static uint8_t *g_bs_session;         /* the session the slots below belong to */
static int g_bs_live[16];             /* bots added here and not removed, per team (slots of type 1) */
static volatile LONG64 g_bs_change[32];    /* bot_change: agent ids whose place gets another bot, 0 = free */
static volatile LONG g_bs_nchange;
/* in a running fight they come one after the other: making a fighter stops the picture for a moment, and five at once stopped a PC for three seconds: too long for a
 * LAN match, it ended there (survival with eight players, 2027-01-01) */
#define BS_APART 700                  /* ms */
static int g_bs_late[16];             /* still to come */
static ULONGLONG g_bs_last;
static int g_bs_retiring;             /* retired slots still in the arrays (their bot is leaving) */

static int lan_others(void) {                     /* PCs that joined */
    for (int i = 0; g_link_role == 1 && i < LINK_PEERS; i++) if (g_peers[i].ip && GetTickCount64() - g_peers[i].seen < 60000) return 1;
    return 0;
}
static const char *api_local_name(void);
static uint8_t *api_fighter(const char *name);
static int api_player_info(const char *name, fhu_player_info *out);

static int bs_slots(uint8_t *team, uint8_t **ent) {
    if (!rd_ok(team, 0x18)) return 0;
    uint32_t n = *(uint32_t *)(team + 0x10) & 0x3fff;
    *ent = n ? *(uint8_t **)(team + 8) : NULL;
    return n && rd_ok(*ent, 0x30 * n) ? (int)n : 0;
}

/* bot agents in the session, and slots added here that have no agent yet */
static int bs_bots_used(uint8_t *h) {
    int total = 0;
    botwait_count(h, &total, NULL, 0);
    uint32_t nt = rd_ok(h + 0x58, 0x10) ? (*(uint32_t *)(h + 0x60) & 0x3fff) : 0;
    uint8_t **teams = nt ? *(uint8_t ***)(h + 0x58) : NULL;
    if (nt && !rd_ok(teams, 8 * nt)) return total;
    for (uint32_t t = 0; t < nt; t++) {
        uint8_t *e;
        int n = bs_slots(teams[t], &e);
        for (int i = 0; i < n; i++, e += 0x30)
            if (*(int *)(e + 0x28) >= BS_FIRST && *(int *)(e + 0x20) == 1 && !*(uint64_t *)(e + 0x18)) total++;
    }
    return total;
}

static void bs_work(uint8_t *s) {
    uint8_t *h = s + 0x7F0;
    if (s != g_bs_session) {                  /* another match: nothing of ours in it */
        g_bs_session = s;
        g_sold_n = g_sold_done = 0;
        memset(g_sold, 0, sizeof(g_sold)); memset(g_sold_rx, 0, sizeof(g_sold_rx));
        for (int i = 0; i < 8; i++) g_bk_tell[i] = 0;
        memset(g_bs_live, 0, sizeof(g_bs_live)); memset(g_bs_late, 0, sizeof(g_bs_late));
        memset(g_bk_slot, 0, sizeof(g_bk_slot));
        memset(g_bk_nqueue, 0, sizeof(g_bk_nqueue));
        memset(g_bk_have, 0, sizeof(g_bk_have));
        g_bk_nwait = g_sim_n = 0;
        g_bs_retiring = 0;
        for (int i = 0; i < 32; i++) g_bs_change[i] = 0;
    }
    if (g_link_role == 2) {                   /* only the host's session makes bots */
        for (int t = 0; t < 16; t++) g_bs_add[t] = g_bs_rem[t] = g_bs_late[t] = 0;
        return;
    }
    /* another bot in his place: a slot whose bot leaves is empty (FUN_140b75940), and the game's next look at the slots asks for a new one. The mode's own bots too */
    InterlockedExchange(&g_bs_nchange, 0);
    for (int i = 0; i < 32; i++) {
        uint64_t id = (uint64_t)InterlockedExchange64(&g_bs_change[i], 0);
        int done = 0;
        for (int t = 1; id && t < 16 && !done; t++) {
            uint8_t *team = ((uint8_t *(*)(uint8_t *, int))(g_game_base + 0x00B76524))(h, t), *e;
            int n = team ? bs_slots(team, &e) : 0;
            for (int k = 0; k < n && !done; k++, e += 0x30) {
                uint8_t *bot = *(uint8_t **)(e + 0x18);
                if (!bot || !rd_ok(bot, 0x60) || *(uint64_t *)bot != id || *(int *)(e + 0x20) > 1) continue;       /* (a bot in a player's place, type 0, too: the game fills that again as well) */
                int at = *(int *)(e + 0x28);
                if (at >= BS_FIRST && at - BS_FIRST < 256) g_bk_slot[t][at - BS_FIRST] = 0;      /* (not the same character again) */
                ((void (*)(uint8_t *, uint64_t, int))(g_game_base + 0x00B95254))(s, id, 2);
                conlog("~ bots: team %d: another bot for slot %d", t, at);
                done = 1;
            }
        }
        if (id && !done) conlog("! bots: %llx has no bot's place, he stays", (unsigned long long)id);
    }
    for (int t = 1; t < 16; t++) {
        uint8_t *team = ((uint8_t *(*)(uint8_t *, int))(g_game_base + 0x00B76524))(h, t);
        LONG want = InterlockedExchange(&g_bs_add[t], 0), drop = InterlockedExchange(&g_bs_rem[t], 0);
        if (!team) {
            if (want || drop) conlog("! bots: team %d is not in this match", t);
            g_bs_late[t] = 0;
            continue;
        }
        for (; drop > 0 && g_bs_late[t] > 0; drop--) { g_bs_late[t]--; if (g_bk_nqueue[t] > 0) g_bk_nqueue[t]--; }      /* the newest first: not here yet */
        want += g_bs_late[t]; g_bs_late[t] = 0;
        uint8_t *e;
        int n = bs_slots(team, &e), top = BS_FIRST - 1;
        /* take out the retired slots whose bot has left; ask the game to remove the bots of the others */
        for (int i = 0; i < n; i++) {
            uint8_t *x = e + 0x30 * i;
            if (*(int *)(x + 0x28) < BS_FIRST) continue;
            if (*(int *)(x + 0x28) > top) top = *(int *)(x + 0x28);
            if (*(int *)(x + 0x20) != 2) continue;
            uint8_t *bot = *(uint8_t **)(x + 0x18);
            if (bot && rd_ok(bot, 8)) {
                if (!*(uint8_t *)(x + 0x2c)) {
                    *(uint8_t *)(x + 0x2c) = 1;
                    ((void (*)(uint8_t *, uint64_t, int))(g_game_base + 0x00B95254))(s, *(uint64_t *)bot, 2);
                    conlog("~ bots: team %d: removing bot %llx (slot %d)", t, (unsigned long long)*(uint64_t *)bot, *(int *)(x + 0x28));
                }
            } else if (!*(uint64_t *)x || *(uint8_t *)(x + 0x2c)) {    /* gone, or never asked for */
                memmove(x, x + 0x30, 0x30 * (size_t)(n - i - 1));
                *(uint32_t *)(team + 0x10) = (*(uint32_t *)(team + 0x10) & ~0x3fffu) | (uint32_t)(n - 1);
                n--, i--;
                if (g_bs_retiring > 0) g_bs_retiring--;
            }
        }
        for (; drop > 0; drop--) {               /* the newest added bot first */
            uint8_t *best = NULL;
            for (int i = 0; i < n; i++) {
                uint8_t *x = e + 0x30 * i;
                if (*(int *)(x + 0x28) >= BS_FIRST && *(int *)(x + 0x20) == 1 && (!best || *(int *)(x + 0x28) > *(int *)(best + 0x28))) best = x;
            }
            if (!best) { conlog("! bots: team %d has no added bot to remove", t); break; }
            *(int *)(best + 0x20) = 2;            /* retired: never filled again; the bot goes once it is in (above) */
            g_bs_retiring++;
            if (g_bs_live[t] > 0) g_bs_live[t]--;
        }
        if (want > 0) {
            int room = 64 - humans_slots() - bs_bots_used(h);
            if (want > room) {
                conlog("! bots: team %d: %ld asked, room for %d (%d bot places in all)", t, (long)want, room > 0 ? room : 0, 64 - humans_slots());
                want = room > 0 ? room : 0;
            }
            if (mods_in_match() && want > 0) {
                ULONGLONG now = GetTickCount64();
                int one = now - g_bs_last >= BS_APART;
                if (one) g_bs_last = now;
                g_bs_late[t] = (int)want - one; want = one;
            }
            for (LONG k = 0; k < want; k++) {
                uint8_t slot[0x30];
                memset(slot, 0, sizeof(slot));
                *(int64_t *)(slot + 8) = -1;
                *(int *)(slot + 0x20) = 1;
                *(int *)(slot + 0x24) = t;
                *(int *)(slot + 0x28) = ++top;
                ((void (*)(uint8_t *, uint8_t *, void *))(g_game_base + 0x00B76414))(team + 8, slot, NULL);
                g_bs_live[t]++;
                uint64_t who = 0;
                if (g_bk_nqueue[t] > 0) { who = g_bk_queue[t][0]; memmove(g_bk_queue[t], g_bk_queue[t] + 1, sizeof(uint64_t) * (size_t)--g_bk_nqueue[t]); }
                if (top - BS_FIRST < 256) g_bk_slot[t][top - BS_FIRST] = who;
            }
            if (want) conlog("~ bots: team %d: %ld added (slots %d-%d), %d added in all", t, (long)want, top - (int)want + 1, top, g_bs_live[t]);
        }
    }
}

typedef void (*pfn_BotExtra)(uint8_t *manager, uint64_t id, int team, uint32_t index);
static pfn_BotExtra orig_BotExtra;
static void hook_BotExtra(uint8_t *manager, uint64_t id, int team, uint32_t index) {
    if (index < BS_FIRST) { orig_BotExtra(manager, id, team, index); return; }
    int cap = team >= 0 && team < 16 ? (int)g_team_orig_cap[team] : 0;
    uint32_t k = cap > 0 ? (index - BS_FIRST) % (uint32_t)cap : 0;
    conlog("~ bots: team %d slot %u: bot %llx comes as the team's number %u", team, index, (unsigned long long)id, k);
    /* FUN_141a6e5e4 only makes a bot when the match settings (session +0xF0, FUN_140bd74b4) have PlayerReplacement (+0x174) on. The game
     * sets it only with "Enable Bots" (+0x176) on (FUN_1416f44a0), and FUN_141a71bc0 behind it also wants the director's own bots switch
     * (DAT_14436a5a0 +0x3566). In a match without bots ours would never come, so both are on for this one call, then as before: the
     * mode's own empty places stay empty (tested 2026-12-22, Elimination with bots off). */
    uint8_t *dir = *(uint8_t **)(g_game_base + 0x0436A5A0);
    uint8_t *cfg = ((uint8_t *(*)(void *))(g_game_base + 0x00BD74B4))(dir);
    uint8_t was = 1, dwas = 1;
    if (rd_ok(cfg, 0x178)) { was = cfg[0x174]; cfg[0x174] = 1; }
    if (rd_ok(dir + 0x3566, 1)) { dwas = dir[0x3566]; dir[0x3566] = 1; }
    g_bk_now = team >= 0 && team < 16 && index - BS_FIRST < 256 ? g_bk_slot[team][index - BS_FIRST] : 0;
    ((void (*)(void *, int, uint32_t, uint64_t))(g_game_base + 0x01A6E5E4))(*(void **)(g_game_base + 0x0436A440), team, k, id);
    g_bk_now = 0;
    if (rd_ok(cfg, 0x178)) cfg[0x174] = was;
    if (rd_ok(dir + 0x3566, 1)) dir[0x3566] = dwas;
    if (!was || !dwas) conlog("~ bots: the match has bots off; made this one anyway");
}

/* Where a bot stands when he comes back, or when a round starts: FUN_141905714(fighter, team, index) finds the start row and
 * FUN_14170d95c(row, team, fighter, own row, index, index) the place in it, 1.5 m apart (FUN_14170d010). Their callers take 100 off the
 * game's own extra bots, so our slot 200 became place 100: 75 m to the side, off the map, and the bot fell to his death again and again
 * (2026-12-22, Hero Tactics). Ours get the number they came with. An index of 100 or more never gets here in the normal game. The same on all PCs of a LAN: the size of the mode's teams comes with "FHU1|HUMANS" (the
 * one who joined never sets the teams up himself; until 12-27 all of ours stood in the first place there, and in others on the host: "Recovering game state", then the end) */
static uint32_t bs_place(int team, uint32_t i) {
    if (i < BS_FIRST - 100 || i > BS_FIRST + 1000) return i;      /* 0xffffffff = none */
    uint32_t cap = team >= 0 && team < 16 ? g_team_orig_cap[team] : 0;
    i -= i >= BS_FIRST ? BS_FIRST : BS_FIRST - 100;
    return cap ? i % cap : 0;
}
typedef void *(*pfn_StartRow)(void *fighter, int team, uint32_t index);
typedef uint32_t (*pfn_StartPlace)(void *row, int team, void *fighter, void *own, uint32_t a, uint32_t b);
static pfn_StartRow orig_StartRow;
static pfn_StartPlace orig_StartPlace;
static void *hook_StartRow(void *fighter, int team, uint32_t index) { return orig_StartRow(fighter, team, bs_place(team, index)); }
static uint32_t hook_StartPlace(void *row, int team, void *fighter, void *own, uint32_t a, uint32_t b) {
    return orig_StartPlace(row, team, fighter, own, bs_place(team, a), bs_place(team, b));
}

typedef char (*pfn_BotCheck)(void *manager, uint8_t *list);
static pfn_BotCheck orig_BotCheck;
static char hook_BotCheck(void *manager, uint8_t *list) {
    uint32_t n = g_bk_now && rd_ok(list, 16) ? *(uint32_t *)(list + 8) & 0x3fff : 0;
    uint8_t *q = n ? *(uint8_t **)list : NULL;
    if (n && rd_ok(q, 0x128 * n)) {
        void *(*get)(void *, uint64_t, uint64_t) = (void *(*)(void *, uint64_t, uint64_t))(g_game_base + 0x0076C654);
        for (uint32_t i = 0; i < n; i++, q += 0x128) {          /* (the handles replaced here keep one reference too many: harmless) */
            void *h = get(g_game_base + 0x03E85C60, g_bk_now, 0);
            if (!handle_obj(h)) { conlog("! bots: the character %llx is not loaded", (unsigned long long)g_bk_now); break; }
            InterlockedIncrement((volatile LONG *)((uint8_t *)h + 0xc));      /* the request gives an object count back when it ends */
            *(void **)(q + 0x78) = h;
            *(int *)(q + 0x80) = 2; *(int *)(q + 0x84) = 0;     /* its first look (2 = this one, 1 = any) */
            *(void **)(q + 0xA0) = get(g_game_base + 0x03E85C60, 0, 0);
            q[0x114] = 0;                                     /* not from a provider */
        }
    }
    return orig_BotCheck(manager, list);
}
/* the other PCs of a LAN match need his data as well: the host names the last eight asked for every second ("FHU1|BOTKIND|<number>...", numbers of
 * bot_table.h), they load what they don't have yet and say so ("FHU1|BOTHAVE|<number>..."). The host brings him when every PC has him: one that hadn't got his behaviour
 * yet had him stand there while he ran on the others, and the match ended (12-27: 5 s were not always enough). A PC that can't load him: a plain bot comes. */
#define BK_PATIENCE 45000
static void bk_link_send(void) {                              /* link thread, host */
    char m[120];
    int k = snprintf(m, sizeof(m), "FHU1|BOTKIND"), n = 0;
    for (int i = 0; i < 8; i++) if (g_bk_tell[i]) { k += snprintf(m + k, sizeof(m) - k, "|%ld", (long)g_bk_tell[i]); n++; }
    if (n) link_send_all(m, k);
}
static void bk_link_recv(const char *t) {                     /* link thread, a PC that joined */
    for (int i = 0; i < 8 && t && *t; i++) {
        int v = atoi(t);
        if (v >= 1 && v <= BK_N) InterlockedExchange(&g_bk_rx[i], v);
        t = strchr(t, '|');
        if (t) t++;
    }
}
static void bk_link_have(const char *t, uint32_t ip) {        /* link thread, host: after "FHU1|BOTHAVE|" */
    int p = 0;
    while (p < LINK_PEERS && (uint32_t)g_peers[p].ip != ip) p++;
    for (int i = 0; p < LINK_PEERS && i < 8 && t && *t; i++) {
        int v = atoi(t);
        if (v >= 1 && v <= BK_N) g_bk_have[p][v - 1] = 1;
        t = strchr(t, '|');
        if (t) t++;
    }
}
static int bk_all_have(int i) {
    for (int p = 0; p < LINK_PEERS; p++) if (g_peers[p].ip && GetTickCount64() - g_peers[p].seen < 15000 && !g_bk_have[p][i]) return 0;
    return 1;
}
static uint8_t *sim_there(uint64_t id);          /* an object that is in memory now */
static int bk_state(uint64_t id) {               /* 1 loaded, with what he links to, 0 on its way, -1 not there (some are always in memory) */
    for (int k = 0; k < g_dl_n; k++) if (g_dl[k].id == id) return (int)g_dl[k].state;
    return sim_there(id) ? 1 : -1;
}
static void bk_join_tick(void) {                              /* main thread, a PC that joined */
    static ULONGLONG next, asked[BK_N], first[BK_N];
    ULONGLONG t = GetTickCount64();
    char m[120];
    int k = 0;
    for (int i = 0; i < 8; i++) {
        LONG v = g_bk_rx[i];
        if (!v || !mods_in_match()) continue;
        int st = bk_state(g_bot_kinds[v - 1].id);
        if (!first[v - 1]) first[v - 1] = t;
        if (t - first[v - 1] < (ULONGLONG)g_bk_slow * 1000) continue;
        if (st < 0 && t - asked[v - 1] > 5000) { asked[v - 1] = t; dl_load_all(g_bot_kinds[v - 1].id); }      /* (in the next match it is gone again) */
        if (st == 1) k += snprintf(m + k, sizeof(m) - k, k ? "|%ld" : "FHU1|BOTHAVE|%ld", (long)v);
    }
    if (k && t >= next) { next = t + 400; link_send_all(m, k); }
}
/* main thread: characters that are loaded now go to the slots */
static void bk_tick(void) {
    int others = lan_others();
    for (int i = 0; i < g_bk_nwait; i++) {
        int st = bk_state(g_bk_wait[i].id), t = g_bk_wait[i].team, kind = 0;
        ULONGLONG since = GetTickCount64() - g_bk_wait[i].at;
        if (st == 0) continue;
        while (kind < BK_N - 1 && g_bot_kinds[kind].id != g_bk_wait[i].id) kind++;
        int all = !others || bk_all_have(kind);
        if (!all && since < BK_PATIENCE) continue;     /* (the other PCs load him too) */
        if (others && all && since > 5000) conlog("~ bots: every PC has %s after %.1f s", g_bot_kinds[kind].name, since / 1000.0);
        if (st == 1 && g_bk_nqueue[t] < 64) {
            if (!all) conlog("! bots: another PC can't load %s: a plain bot comes", g_bot_kinds[kind].name);
            g_bk_queue[t][g_bk_nqueue[t]++] = all ? g_bk_wait[i].id : 0; InterlockedIncrement(&g_bs_add[t]);
        } else conlog("! bots: a character could not be loaded (%llx)", (unsigned long long)g_bk_wait[i].id);
        g_bk_wait[i--] = g_bk_wait[--g_bk_nwait];
    }
}

/* Soldiers and officers (captain, sergeant, footman ...): not bots but "sims", without a place in the session. Their request is the one bots get in the
 * end (0xF0 bytes, FUN_1417494ec makes it, FUN_141747508 sends it, FUN_141749954 ends it): +8 team, +0x20 the start row, +0x30 the SimSpawnDescriptor,
 * +0x38 the place in the row, +0x3C the type of its archetype (2 officer, 3 soldier). The look comes from the team's faction. Like FUN_141a70c28 (the
 * battlefield manager) does it, only with a start row instead of the map's own soldier post. Session thread, host. */
static struct { int team; uint64_t id, head; int placed; float at[3]; uint32_t seq; ULONGLONG since; } g_sim_wait[64];   /* seq: LAN, below */
/* the kinds: the SimSpawnDescriptor and the head of the file that has it (dl_load_inner), 0 = always in memory */
static const struct { const char *name; uint64_t id, head; } g_sim_kinds[] = {
    { "sergeant", 0x5076cec2ull, 0 }, { "captain", 0x1837524aaull, 0x14f5d7f59ull }, { "captain_guard", 0xc1014c2bull, 0x4b048bfdull },
    { "archer", 0x5076ceb8ull, 0 }, { "pikeman", 0x151141bcfull, 0 },
};
#define SIM_KINDS ((int)(sizeof(g_sim_kinds) / sizeof(g_sim_kinds[0])))
static const float *g_sim_at;                     /* where the one made right now stands */
/* LAN: soldiers are the session's "local agents", every PC makes its own, like in Breach. They have to be the same ones: the host gives each a number and
 * the time he starts ("FHU1|SOLD|<number>|<time>|<team>|<kind>|<x y z in cm>", sent again until then), every PC makes them in that order under the same id,
 * and the start (the game takes the next full second after a PC is ready, FUN_140ba9550) is set to that time in FUN_140b85bd4. */
#define SOLD_ID   0x4655480000000000ull          /* + the number = the agent's id (request +0) */
#define SOLD_LEAD 12000                           /* ms for loading and making him on the slowest PC */
static int g_sold_test;                           /* developer: the LAN way also alone */
static __thread uint32_t t_sold_t; static __thread int t_sold_i;
typedef void (*pfn_AgentStart)(void *handler, uint8_t *agent, uint32_t t);
typedef void (*pfn_AgentStartNote)(void *a, int index, uint32_t t);
static pfn_AgentStart orig_AgentStart;
static pfn_AgentStartNote orig_AgentStartNote;
static void hook_AgentStart(void *handler, uint8_t *agent, uint32_t t) {
    uint64_t id = *(uint64_t *)agent;
    t_sold_t = 0;
    if ((id & 0xffffffffffff0000ull) == SOLD_ID) {
        struct sold *s = g_link_role == 2 ? &g_sold_rx[id & 63] : &g_sold[id & 63];
        if (s->seq == (uint32_t)(id & 0xffff)) {
            conlog(t > s->t ? "! soldiers: number %u was ready too late for %u ms (%u): he may stand elsewhere on the other PCs" : "~ soldiers: number %u starts at %u ms (ready for %u)", s->seq, s->t, t);
            if (t <= s->t) t = t_sold_t = s->t;
            t_sold_i = *(int *)(agent + 8);
        }
    }
    orig_AgentStart(handler, agent, t);
}
static void hook_AgentStartNote(void *a, int index, uint32_t t) { orig_AgentStartNote(a, index, t_sold_t && index == t_sold_i ? t_sold_t : t); t_sold_t = 0; }
static void sold_send(void) {                     /* link thread, host */
    char m[120];
    LONG n = g_sold_n;
    for (LONG i = n > 64 ? n - 64 : 0; i < n; i++) {
        struct sold s = g_sold[(i + 1) & 63];
        if (s.seq == (uint32_t)(i + 1) && s.t > sim_seen()) link_send_all(m, snprintf(m, sizeof(m), "FHU1|SOLD|%u|%u|%d|%d|%d|%d|%d", s.seq, s.t, s.team, s.kind, s.cm[0], s.cm[1], s.cm[2]));
    }
}
static void sold_recv(const char *t) {            /* link thread, a PC that joined */
    struct sold s;
    uint32_t now = sim_seen();
    if (sscanf(t, "%u|%u|%d|%d|%d|%d|%d", &s.seq, &s.t, &s.team, &s.kind, &s.cm[0], &s.cm[1], &s.cm[2]) != 7) return;
    if (!s.seq || s.seq > 0xffff || s.team < 1 || s.team > 9 || s.kind < 0 || s.kind >= SIM_KINDS || s.t <= now || s.t > now + 60000 || g_sold_rx[s.seq & 63].seq == s.seq) return;
    uint32_t seq = s.seq;
    s.seq = 0; g_sold_rx[seq & 63] = s; MemoryBarrier(); g_sold_rx[seq & 63].seq = seq;
}
static void sold_flush(void) { if (g_link_role == 2) memset(g_sold_rx, 0, sizeof(g_sold_rx)); }
typedef uint8_t (*pfn_SimPlace)(void *mgr, void *cfg, float *matrix);
static pfn_SimPlace orig_SimPlace;
static uint8_t hook_SimPlace(void *mgr, void *cfg, float *matrix) {
    uint8_t r = orig_SimPlace(mgr, cfg, matrix);
    if (g_sim_at) memcpy(matrix + 12, g_sim_at, 12);
    return r;
}
static void *sim_row(int team, uint32_t place) {
    uint8_t *m = *(uint8_t **)(g_game_base + 0x0436A4A0);
    uint32_t n = rd_ok(m, 0x58) ? *(uint32_t *)(m + 0x50) & 0x3fff : 0;
    uint8_t **list = n ? *(uint8_t ***)(m + 0x48) : NULL;
    if (!n || !rd_ok(list, 8 * n)) return NULL;
    for (uint32_t k = 0; k < n; k++)
        if (list[k] && *(int *)(list[k] + 0x190) != 1 && ((char (*)(void *, int, int))(g_game_base + 0x0170CC58))(list[k], team, 0)
            && ((char (*)(void *, uint32_t))(g_game_base + 0x0170DB68))(list[k], place)) return list[k];
    return NULL;
}
static int sim_make(uint8_t *session, int team, uint8_t *desc, const float *at, uint32_t seq) {
    static uint32_t turn;
    uint8_t *arch = handle_obj(*(void **)(desc + 0x88));             /* its NPCArchetype */
    uint32_t place = (seq ? seq : turn++) % 4;
    void *row = sim_row(team, place);
    if (!row) row = sim_row(team, place = 0);
    if (!rd_ok(arch, 0x28) || !row) { conlog("! soldiers: no %s for team %d", row ? "archetype" : "start row", team); return 0; }
    uint8_t q[0x100];
    memset(q, 0, sizeof(q));
    ((void *(*)(void *))(g_game_base + 0x017494EC))(q);
    if (seq) *(uint64_t *)q = SOLD_ID + seq;
    *(int *)(q + 8) = team;
    *(void **)(q + 0x20) = row;
    *(void **)(q + 0x30) = desc;
    *(uint32_t *)(q + 0x38) = place;
    *(int *)(q + 0x3c) = *(int *)(arch + 0x20);
    q[0xdd] = 0;
    /* the session only takes local agents during its own callback for them, at the start of a match (FUN_140b943b4 looks at +0x154F) */
    uint8_t was = session[0x154f];
    session[0x154f] = 1;
    g_sim_at = at;
    ((char (*)(void *, void *))(g_game_base + 0x01747508))(*(void **)(g_game_base + 0x0436A5A0), q);
    g_sim_at = NULL;
    session[0x154f] = was;
    ((void (*)(void *))(g_game_base + 0x01749954))(q);
    conlog("~ soldiers: one of type %d comes to team %d%s", *(int *)(arch + 0x20), team, at ? " at a place" : "");
    return 1;
}
static uint8_t *sim_there(uint64_t id) { return handle_obj(((void *(*)(void *, uint64_t, uint64_t))(g_game_base + 0x0076C654))(g_game_base + 0x03E85C60, id, 0)); }
static int sim_ask(int team, uint64_t id, uint64_t head, const float *at, uint32_t seq) {    /* main thread: head = the file it is in (0 = it is always in memory) */
    if (g_sim_n >= 64 || !mods_in_match() || (head && !dl_load_inner(head, id))) return 0;
    g_sol_want = 1;
    g_sim_wait[g_sim_n].placed = at != NULL;
    g_sim_wait[g_sim_n].seq = seq; g_sim_wait[g_sim_n].since = GetTickCount64();
    if (at) memcpy(g_sim_wait[g_sim_n].at, at, 12);
    g_sim_wait[g_sim_n].team = team; g_sim_wait[g_sim_n].head = head; g_sim_wait[g_sim_n++].id = id;
    return 1;
}
static void sim_tick(uint8_t *session) {
    while (g_sim_n) {                             /* in the order they were asked for: their agent numbers have to be the same on every PC */
        const int i = 0;
        if (!g_sim_wait[i].head) {
            uint8_t *o = sim_there(g_sim_wait[i].id);      /* not for a moment while something else is loading (the archer, right after a captain) */
            if (!o && GetTickCount64() - g_sim_wait[i].since < 10000) return;
            if (!o) conlog("! soldiers: %llx isn't there", (unsigned long long)g_sim_wait[i].id);
            if (o) sim_make(session, g_sim_wait[i].team, o, g_sim_wait[i].placed ? g_sim_wait[i].at : NULL, g_sim_wait[i].seq);
            memmove(g_sim_wait, g_sim_wait + 1, sizeof(g_sim_wait[0]) * (size_t)--g_sim_n);
            continue;
        }
        struct dl_req *d = NULL;
        for (int k = 0; k < g_dl_n; k++) if (g_dl[k].id == g_sim_wait[i].head) d = &g_dl[k];
        if (d && d->state == 0) return;
        if (d && d->state == 1) sim_make(session, g_sim_wait[i].team, d->obj, g_sim_wait[i].placed ? g_sim_wait[i].at : NULL, g_sim_wait[i].seq); else conlog("! soldiers: %llx could not be loaded", (unsigned long long)g_sim_wait[i].id);
        memmove(g_sim_wait, g_sim_wait + 1, sizeof(g_sim_wait[0]) * (size_t)--g_sim_n);
    }
}
/* joined PC, main thread: the host's soldiers, one after the other */
static void sold_tick(void) {
    if (!mods_in_match()) return;
    for (;;) {
        uint32_t seq = (uint32_t)g_sold_done + 1;
        struct sold s = g_sold_rx[seq & 63];
        if (s.seq != seq) return;
        float at[3] = { s.cm[0] / 100.0f, s.cm[1] / 100.0f, s.cm[2] / 100.0f };
        if (!sim_ask(s.team, g_sim_kinds[s.kind].id, g_sim_kinds[s.kind].head, at, seq)) conlog("! soldiers: number %u can't be made here", seq);
        g_sold_done = (LONG)seq;
    }
}

/* The fallen ones stay in the match as bodies, like the game's own soldiers. Taking them out like a bot (FUN_140b95254) worked, but the game crashed 25 s
 * later (12c915c, a list of a fighter that was gone). A new round brings them back to life: a mod that doesn't want that uses soldiers_kill then. */
typedef void (*pfn_SessionInGame)(uint8_t *session);
static pfn_SessionInGame orig_SessionInGame;
static void hook_SessionInGame(uint8_t *session) {
    if (g_bk_nwait) bk_tick();
    if (g_sim_n) sim_tick(session);
    int work = session != g_bs_session || g_bs_retiring > 0 || g_bs_nchange;   /* a new match, or a bot still to take out */
    for (int t = 0; t < 16 && !work; t++) work = g_bs_add[t] || g_bs_rem[t] || g_bs_late[t];
    if (work) bs_work(session);
    orig_SessionInGame(session);
}

static void botspawn_install(uint8_t *base) {
    static const uint8_t e[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10 };
    static const uint8_t add_e[] = { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08 }, rem_e[] = { 0x48, 0x89, 0x5C, 0x24, 0x18, 0x48, 0x89, 0x54, 0x24, 0x10 };
    if (memcmp(base + 0x00B76414, add_e, sizeof(add_e)) || memcmp(base + 0x00B95254, rem_e, sizeof(rem_e))) {
        conlog("! bots: unexpected game code, adding bots in a match is off");
        return;
    }
    static const uint8_t bx_e[] = { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x68, 0x10 };
    static const uint8_t mk_e[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10 };
    if (memcmp(base + 0x01A6E5E4, mk_e, sizeof(mk_e))) { conlog("! bots: unexpected game code, adding bots in a match is off"); return; }
    orig_BotExtra = (pfn_BotExtra)install_detour_to((void **)&orig_BotExtra, base + 0x0171A0F0, bx_e, sizeof(bx_e), (void *)hook_BotExtra, "BotExtraSlot");
    if (!orig_BotExtra) return;
    orig_StartRow = (pfn_StartRow)install_detour_to((void **)&orig_StartRow, base + 0x01905714, mk_e, sizeof(mk_e), (void *)hook_StartRow, "StartRow");
    orig_StartPlace = (pfn_StartPlace)install_detour_to((void **)&orig_StartPlace, base + 0x0170D95C, mk_e, sizeof(mk_e), (void *)hook_StartPlace, "StartPlace");
    static const uint8_t ck_e[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x55, 0x56, 0x57 };
    orig_BotCheck = (pfn_BotCheck)install_detour_to((void **)&orig_BotCheck, base + 0x01A6FB4C, ck_e, sizeof(ck_e), (void *)hook_BotCheck, "BotRequestCheck");
    static const uint8_t sk_e[] = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x60, 0x48, 0x8B, 0xCA };
    orig_SimPlace = (pfn_SimPlace)install_detour_to((void **)&orig_SimPlace, base + 0x01721FF8, sk_e, sizeof(sk_e), (void *)hook_SimPlace, "SoldierPlace");
    static const uint8_t as_e[] = { 0x48, 0x89, 0x74, 0x24, 0x08, 0x55, 0x57, 0x41, 0x56 }, an_e[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10 };
    orig_AgentStart = (pfn_AgentStart)install_detour_to((void **)&orig_AgentStart, base + 0x00B85BD4, as_e, sizeof(as_e), (void *)hook_AgentStart, "AgentStart");
    orig_AgentStartNote = (pfn_AgentStartNote)install_detour_to((void **)&orig_AgentStartNote, base + 0x00C18958, an_e, sizeof(an_e), (void *)hook_AgentStartNote, "AgentStartNote");
    orig_SessionInGame = (pfn_SessionInGame)install_detour_to((void **)&orig_SessionInGame, base + 0x00BB9E80, e, sizeof(e), (void *)hook_SessionInGame, "SessionInGame");
}

/* 1 = asked (the bot comes a few seconds later; FHU_EV_PLAYER_JOIN when he spawns), 0 = not now: not the host, no match, or not installed */
static int bots_ask(int team, int n, int add) {
    if (!orig_SessionInGame || g_link_role == 2 || !mods_in_match() || team < 1 || team > 15 || n < 1 || n > 64) return 0;
    InterlockedExchangeAdd(add ? &g_bs_add[team] : &g_bs_rem[team], n);
    return 1;
}
static int api_bot_add(int team) {
    if (g_bk_nqueue[team & 15] < 64 && team > 0 && team < 16 && g_bk_nqueue[team]) g_bk_queue[team][g_bk_nqueue[team]++] = 0;   /* keeps the order */
    return bots_ask(team, 1, 1);
}
/* version 9: a certain character: his name in the game's data (exact, or a part of it: the first one that has it). 1 = asked for */
static int bk_find(const char *name) {
    if (!name || !name[0]) return -1;
    if (!_strnicmp(name, "BSD_", 4)) name += 4;
    for (int i = 0; i < BK_N; i++) if (!_stricmp(g_bot_kinds[i].name, name)) return i;
    for (int i = 0; i < BK_N; i++) if (flow_has(g_bot_kinds[i].name, name)) return i;
    return -1;
}
static int api_bot_add_as(int team, const char *name) {
    int i = bk_find(name);
    if (i < 0 || !orig_BotCheck || !orig_SessionInGame || g_link_role == 2 || !mods_in_match() || team < 1 || team > 15 || g_bk_nwait >= 64) return 0;
    if (!sim_there(g_bot_kinds[i].id) && !dl_load_all(g_bot_kinds[i].id)) return 0;
    g_bk_wait[g_bk_nwait].team = team;
    g_bk_wait[g_bk_nwait].at = GetTickCount64();
    g_bk_tell[g_bk_telln++ & 7] = i + 1;
    g_bk_wait[g_bk_nwait++].id = g_bot_kinds[i].id;
    conlog("~ bots: team %d: %s asked for", team, g_bot_kinds[i].name);
    return 1;
}
static int api_bot_kind(int i, char *name, int len) {       /* i = 0, 1 ...: the characters; 0 = past the last */
    if (i < 0 || i >= BK_N || !name || len <= 0) return 0;
    snprintf(name, (size_t)len, "%s", g_bot_kinds[i].name);
    return 1;
}
/* version 9: a soldier or officer: kind = a name of g_sim_kinds, xyz = where (NULL = at a start place of his team) */
static int api_soldier_add(int team, const char *kind, const float *xyz) {
    for (int i = 0; kind && i < SIM_KINDS; i++) if (!_stricmp(kind, g_sim_kinds[i].name)) {
        if (team < 1 || team > 9 || g_link_role == 2 || g_sim_n >= 64) return 0;
        if (!lan_others() && !g_sold_test) return sim_ask(team, g_sim_kinds[i].id, g_sim_kinds[i].head, xyz, 0);
        struct sold s = { (uint32_t)g_sold_n + 1, (sim_seen() + SOLD_LEAD + 999) / 1000 * 1000, team, i, { 0, 0, 0 } };
        uint8_t *row = xyz ? NULL : sim_row(team, s.seq % 4);
        if (!xyz && !row) return 0;
        float m[16];
        if (row) { ((void (*)(void *, uint32_t, float *))(g_game_base + 0x0170D010))(row, s.seq % 4, m); xyz = m + 12; }
        for (int k = 0; k < 3; k++) s.cm[k] = (int)(xyz[k] * 100.0f);
        float at[3] = { s.cm[0] / 100.0f, s.cm[1] / 100.0f, s.cm[2] / 100.0f };      /* the same rounding as on the others */
        if (s.seq > 0xffff || !sim_ask(team, g_sim_kinds[i].id, g_sim_kinds[i].head, at, s.seq)) return 0;
        g_sold[s.seq & 63] = s;
        MemoryBarrier();
        InterlockedIncrement(&g_sold_n);
        return 1;
    }
    return 0;
}
static int api_soldiers(int team) { uint8_t *f[1]; return sol_list(team, f, 0); }
static int api_soldier_list(int team, float *xyz, int max) {      /* where they stand */
    uint8_t *f[SOL_MAX];
    int n = sol_list(team, f, SOL_MAX);
    for (int i = 0; xyz && i < n && i < max; i++) memcpy(xyz + i * 3, f[i] + 0x40, 12);
    return n;
}
static int api_soldiers_kill(int team) {
    uint8_t *f[SOL_MAX];
    int n = sol_list(team, f, SOL_MAX), k = 0;
    for (int i = 0; i < n && i < SOL_MAX && g_link_role != 2; i++) k += fi_match_event(f[i], FI_EV_KILL, 0, NULL);
    return k;
}
static int api_bot_remove(int team) { return bots_ask(team, 1, 0); }
/* version 9: this bot leaves and a new one comes into his place. The bot's agent = *(player info (fighter +0x660) + 0x18): +0 its id, +0x5C 1 = a bot */
static int api_bot_change(const char *name) {
    uint8_t *f = api_fighter(name), *pl = f ? *(uint8_t **)(f + 0x660) : NULL, *a = rd_ok(pl, 0x20) ? *(uint8_t **)(pl + 0x18) : NULL;
    if (!orig_SessionInGame || g_link_role == 2 || !rd_ok(a, 0x60) || *(int *)(a + 0x5C) != 1) return 0;
    LONG64 id = *(LONG64 *)a;
    for (int i = 0; i < 32; i++) if (g_bs_change[i] == id) return 1;
    for (int i = 0; i < 32; i++) if (!InterlockedCompareExchange64(&g_bs_change[i], id, 0)) { InterlockedIncrement(&g_bs_nchange); return 1; }
    return 0;
}

static void bots_command(void *console, const char *a) {       /* fh_bots add|remove <team> [n] | add <team> <character> | change <name> | kinds [text] */
    char w[16] = "", m[200];
    int team = 0, n = 1;
    char who[96] = "";
    if (sscanf(a ? a : "", "%15s %d %95s", w, &team, who) == 3 && !_stricmp(w, "add") && !(who[0] >= '0' && who[0] <= '9' && !who[2])) {
        snprintf(m, sizeof(m), api_bot_add_as(team, who) ? "fh_bots: %s comes to team %d" : "fh_bots: not possible (no such character, not the host, or no match): %s, team %d", who, team);
        console_print(console, m);
        return;
    }
    if (sscanf(a ? a : "", "%15s %d", w, &team) == 2 && !_stricmp(w, "soldierlan")) { g_sold_test = team; console_print(console, team ? "fh_bots soldierlan: soldiers come the LAN way, also alone" : "fh_bots soldierlan: off"); return; }   /* for tests */
    if (sscanf(a ? a : "", "%15s %d %95s", w, &team, who) == 3 && !_stricmp(w, "soldier")) {
        fhu_player_info o = { sizeof(o) };
        if (!_stricmp(who, "count")) { snprintf(m, sizeof(m), "fh_bots soldier: alive in team %d: %d", team, api_soldiers(team)); console_print(console, m); return; }
        int ok = !_stricmp(who, "kill") ? api_soldiers_kill(team) : api_player_info(api_local_name(), &o) && api_soldier_add(team, who, (float[3]){ o.x + 4 * sinf(o.heading * 0.0174533f), o.y + 4 * cosf(o.heading * 0.0174533f), o.z + 0.2f });
        snprintf(m, sizeof(m), ok ? "fh_bots soldier: team %d, %s (%d there now)" : "fh_bots soldier: not possible (%d %s; host, in a match)", team, who, api_soldiers(team));
        if (!ok) snprintf(m, sizeof(m), "fh_bots soldier <team> sergeant | captain | captain_guard | archer | pikeman | kill (host)");
        console_print(console, m);
        return;
    }
    who[0] = 0;
    if (sscanf(a ? a : "", "%15s %95s", w, who) >= 1 && !_stricmp(w, "kinds")) {
        int c = 0, shown = 0;
        m[0] = 0;
        for (int i = 0; i < BK_N; i++) {
            if (who[0] && !flow_has(g_bot_kinds[i].name, who)) continue;
            if (c + (int)strlen(g_bot_kinds[i].name) > 100) { console_print(console, m); c = 0; if (++shown >= 20) break; }
            c += snprintf(m + c, sizeof(m) - c, "%s%s", c ? ", " : "  ", g_bot_kinds[i].name);
        }
        if (c) console_print(console, m);
        console_print(console, "fh_bots add <team> <character>, fh_bots kinds <text>");
        return;
    }
    if (!_stricmp(w, "change")) {
        const char *nm = strstr(a, "change") + 6;
        while (*nm == ' ') nm++;                   /* (names can have spaces) */
        snprintf(m, sizeof(m), api_bot_change(nm) ? "fh_bots change: %s leaves, another one comes" : "fh_bots change <name>: no such bot here (host)", nm);
        console_print(console, m);
        return;
    }
    int k = sscanf(a ? a : "", "%15s %d %d", w, &team, &n);
    if (k >= 2 && (!_stricmp(w, "add") || !_stricmp(w, "remove"))) {
        int ok = bots_ask(team, n, !_stricmp(w, "add"));
        snprintf(m, sizeof(m), ok ? "fh_bots: %s %d bot(s), team %d" : "fh_bots: not now (host, in a match, team 1-15)", w, n, team);
    } else {
        int j = snprintf(m, sizeof(m), "fh_bots add|remove <team> [n] | add <team> <character> | change <name> | kinds [text]. Added now:");
        for (int t = 1; t < 16 && j < (int)sizeof(m) - 16; t++) if (g_bs_live[t]) j += snprintf(m + j, sizeof(m) - j, " team %d: %d", t, g_bs_live[t]);
    }
    console_print(console, m);
}
