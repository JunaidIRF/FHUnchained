/* survival.c: "Survival" game mode for For Honor: Unchained, built only on the modding API (sdk/fhu_api.h, version 9).
 *
 * Waves of enemies inside one round (DEV CHEATS > CUSTOM MATCH > CREATE MATCH, e.g. Elimination, round timer infinite, bots on or off).
 * keep_round: your team can't win the round, so it goes on when every enemy is down; when you fall, it ends as always.
 *   - two enemies, then one more each wave, from wave 4 on one more every second wave. Everybody who fell comes back for the next wave (respawn). A new bot is a
 *     whole hero to load, a quarter of a second in which the game stands still, so what the next wave needs is asked for when the shop opens (bot_add); who
 *     is in before the wave starts falls at once and comes back with the others.
 *   - every wave has two challenges (no damage, executions, a time limit, kills without being hit, parries) worth points; every enemy, every execution and
 *     clearing the wave are worth points too.
 *   - the heroes' own feats are locked (lock_feats). The shop sells the story mode's: two that have levels (the next one after yours) and one
 *     pickup. The first goes into its own slot, the next ones into slots without a bought feat; a used-up pickup makes room first; with all four full, over the oldest one.
 *   - after a wave the shop opens: feats and modifiers for points (give_feat, give_modifier). Esc closes it, H (or Back + Y on a
 *     controller) opens it again; its Next wave starts the next wave, so you decide when.
 *   - the map's boosts (attack, shield, health) come near you for each wave (boosts, boost_move).
 *   - a wave is over when none of them is alive, not after a number of kills: they revive each other. 6 seconds later it counts as cleared, so there is time for
 *     the execution.
 *   - every third wave the enemies get a buff, one level more each time; every fifth wave one of them is a boss (bot_add_as).
 *   - every fourth wave has a guardian.
 *   - if you die, the run is over.
 *   - how far the nearest of the last three enemies is, when none is close; with fh_survival marker 1 they are marked too: marker. The best wave is kept (save_set).
 * With friends (LAN, all in the host's team): the points are the team's, whatever one buys with them is his alone. Everyone has his own challenges, shop and feats. There are more enemies from
 * the first wave on (2 for one player, 3 for two, 4 for three, 5 for four, half a one more for each after that) and more points, but a little less for each. Up to 16 players:
 * fh_survival players <n> makes the room for them in team 1. Who falls is out until the wave is
 * cleared (or a friend revives him), the run is over when all are down. The next wave comes when everyone has pressed Next wave, or 30 s after the first one did; it is counted down from 3.
 * The host's game runs all of it and sends every PC what it has to show ("survival" messages, struct view); a joined PC sends back what its player chose ("survival_ask").
 * The host runs it (fh_gamemode survival, then a match). fh_survival start | stop | next | status: start it in a running match, the next wave from the console. */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "fhu_api.h"

static const fhu_api *A;

enum { ST_OFF, ST_PREP, ST_WAVE, ST_SHOP, ST_OVER };
enum { CH_NO_DAMAGE, CH_EXECUTIONS, CH_TIME, CH_STREAK, CH_PARRIES, CH_COUNT };
struct challenge { int kind, goal, value, state, points; };   /* state 0 open, 1 done, 2 failed; CH_TIME: value = seconds left */
struct card { int feat, base, level; uint64_t id; int cost, bought; char title[64]; };       /* feat = the feat's own slot 1-4, 0 = a modifier */
#define CARDS 6
#define SEATS 16
/* a player of the team (host). The first one is the host himself */
struct seat {
    char name[48];
    int execs, streak, ready, gone;
    ULONGLONG down;                           /* since when he lies there, 0 = he is up */
    ULONGLONG fall_at;                        /* for tests */
    float last_hp;
    struct challenge ch[2];
    struct card cards[CARDS];                 /* feats first, then modifiers */
    int ncards;
    struct { int base, level, order, empty; uint64_t id; ULONGLONG at; } slot[4];    /* the bought feats; level 0 = still the hero's own, locked; empty = a pickup that is used up */
    int orders;
    uint64_t own[4], mine[64];                /* the feats he came with; modifiers he bought: each one once, as many as he likes */
    int nmine;
    ULONGLONG own_at, fix_at;                 /* when he gets the own ones back (a new run), the bought ones again (he was brought back) */
    uint32_t asked;                           /* the last request of his PC that was done */
    char note[96];                            /* one line under the points: what just happened */
    ULONGLONG note_until;
};
static struct seat g_seat[SEATS];
static int g_nseat;
static int g_pool, g_paid, g_paid_execs;      /* the team's points; how many enemies and executions of this wave were paid (they revive each other) */

/* what a PC shows: the host fills it in for each player, for the others it goes over the LAN (up to 600 bytes) */
struct view {
    int32_t state, wave, spawned, dead, boss, points, best, ready, wait;    /* points: the team's; wait = seconds until the wave comes, 0 = not known yet */
    uint32_t asked;
    char name[48], note[96];
    struct challenge ch[2];
    int32_t ncards;
    struct { uint64_t id, replaces; int32_t cost; int8_t feat, bought, pad[2]; } card[CARDS];
};
static struct view V;
static struct { uint64_t id; char title[64], desc[200], replaces[64]; } g_show[CARDS];         /* the cards' texts, in this PC's language */
static ULONGLONG g_view_at;                   /* a joined PC: when the last one came */

static volatile LONG g_state;                 /* host; the drawing uses V.state */
static int g_wave, g_enemy_team = 2, g_spawned, g_revived, g_dead, g_best_wave;
static int g_prepared, g_base = -1, g_normal, g_special;       /* the enemies there are: the match's own, bots added for good, bosses and guardians of one wave (always the newest) */
static ULONGLONG g_wave_t0, g_prep_until, g_clear_at, g_fill_at, g_count_at, g_go_at;
static volatile LONG g_shop_open;
static int g_buff_level[128];                 /* modifier index -> level the enemies have */
static int g_helped;                          /* healed or waves skipped by a test command: no record */
static int g_marker;                                     /* fh_survival marker 1, kept: a mark on the last ones */
static int g_safe, g_mates, g_markall;                   /* for unattended tests: everyone is healed all the time; the team's bots count as players; every enemy is marked */
static volatile LONG g_bought = -1, g_next_wave;      /* the shop's buttons (render thread) */

static unsigned g_seed;
static unsigned rnd(void) { g_seed = g_seed * 1103515245u + 12345u; return g_seed >> 8; }
static int active(void) { return !strcmp(A->gamemode(), "survival"); }
static void seat_note(struct seat *p, const char *t, int ms) { snprintf(p->note, sizeof(p->note), "%s", t); p->note_until = GetTickCount64() + (ULONGLONG)ms; }
static void note(const char *t) { for (int i = 0; i < g_nseat; i++) seat_note(&g_seat[i], t, 4000); }
static struct seat *seat_of(const char *name) { for (int i = 0; i < g_nseat; i++) if (!strcmp(g_seat[i].name, name)) return &g_seat[i]; return NULL; }
static int seats_in(void) { int n = 0; for (int i = 0; i < g_nseat; i++) n += !g_seat[i].gone; return n > 0 ? n : 1; }
/* what one player's work is worth, by the size of the team: more points in all, a little less for each */
static int worth(int points) { static const int percent[4] = { 100, 92, 86, 80 }; int n = seats_in(); return points * (n <= 4 ? percent[n - 1] : 80 - 2 * (n - 4)) / 100; }
#define PAY_ENEMY 5                           /* for each enemy, and as much again for an execution */
/* a player who is up: the enemies and boosts come near him */
static int somebody(fhu_player_info *o) {
    for (int i = 0; i < g_nseat; i++) { o->size = sizeof(*o); if (!g_seat[i].gone && !g_seat[i].down && A->player_info(g_seat[i].name, o)) return 1; }
    return 0;
}

/* ---- the shop: what is on offer (main thread, host) ------------------------------------------ */
static int enemies_up(int revive, int *there) {     /* enemies alive now; up to so many of the fallen ones come back; there: how many are in the match at all */
    fhu_player p[64];
    int n = A->players(p, 64), k = 0, all = 0;
    for (int pass = 0; pass < 2; pass++)      /* a boss or guardian first: they have a name, the others are "[BOT]..." */
        for (int i = 0; i < n && i < 64; i++) {
            fhu_player_info o = { sizeof(o) };
            if (p[i].team != g_enemy_team || (_strnicmp(p[i].name, "[BOT]", 5) == 0) != pass || !A->player_info(p[i].name, &o)) continue;
            all++;
            if (o.alive) k++;
            else if (g_revived < revive) g_revived += A->respawn(p[i].name);
        }
    if (there) *there = all;
    return k;
}
/* Who has been up in this wave. Somebody who fell a moment before the wave began (the guardian came in, and the next wave was asked for at once) doesn't get up when asked: the
 * game is still busy with his fall. So whoever hasn't been up yet is asked again every two seconds, and the wave isn't over without him. Returns how many are still down like that. */
static char g_up[64][48];
static int g_nup;
static int sleepers(int wake) {
    fhu_player p[64];
    int n = A->players(p, 64), down = 0;
    for (int pass = 0; pass < 3; pass++)          /* who is up; then of the others a boss or guardian first */
        for (int i = 0; i < n && i < 64; i++) {
            fhu_player_info o = { sizeof(o) };
            if (p[i].team != g_enemy_team || !A->player_info(p[i].name, &o)) continue;
            int k = 0;
            while (k < g_nup && strcmp(g_up[k], p[i].name)) k++;
            if (k < g_nup) continue;
            if (o.alive) { if (!pass && g_nup < 64) memcpy(g_up[g_nup++], p[i].name, sizeof(g_up[0])); }
            else if (pass && (_strnicmp(p[i].name, "[BOT]", 5) == 0) == pass - 1 && g_nup + down < g_spawned) { down++; if (wake && A->respawn(p[i].name)) A->log("survival: %s is woken again", p[i].name); }
        }
    return down;
}
#define COST_MOD 60

/* the story's feats by their internal names: levels > 0 = "<name>_Lvl1" ..., 0 = a pickup */
static const struct { const char *name; int levels; } FEATS[] = {
    { "Campaign_Feat_Active_Bleed", 3 }, { "Campaign_Feat_Active_BuffOnParry", 2 }, { "Campaign_Feat_Active_DamageBuff", 3 },
    { "Campaign_Feat_Active_Fast_Stamina_Regen", 2 }, { "Campaign_Feat_Active_Focus", 3 }, { "Campaign_Feat_Active_Shield", 3 },
    { "Campaign_Feat_Active_Unblockable", 2 }, { "Campaign_Feat_Passive_BuffonExecute", 3 }, { "Campaign_Feat_Passive_BuffonKill", 3 },
    { "Campaign_Feat_Passive_DamageBuff", 3 }, { "Campaign_Feat_Passive_DamageReduction", 2 }, { "Campaign_Feat_Passive_HPBoost", 2 },
    { "Campaign_Feat_Passive_Regen", 2 },
    { "Campaign_FeatPickup_ArrowStorm", 0 }, { "Campaign_FeatPickup_CurseAOE", 0 }, { "Campaign_FeatPickup_Exotic_Firebow", 0 },
    { "Campaign_FeatPickup_Exotic_FireStorm", 0 }, { "Campaign_FeatPickup_Exotic_PoisonTrap", 0 }, { "Campaign_FeatPickup_Fuse", 0 },
    { "Campaign_FeatPickup_HuntersMark", 0 }, { "Campaign_FeatPickup_JavelinThrow", 0 }, { "Campaign_FeatPickup_Kiai", 0 },
    { "Campaign_FeatPickup_Kunai", 0 }, { "Campaign_FeatPickup_Rage", 0 }, { "Campaign_Feat_Pickup_Catapult", 0 },
    { "Campaign_Feat_Pickup_Champions _Banner", 0 }, { "Campaign_Feat_Pickup_CurseStamina", 0 }, { "Campaign_Feat_Pickup_Stampede", 0 },
};
#define N_FEATS ((int)(sizeof(FEATS) / sizeof(FEATS[0])))
static int slot_with(const struct seat *p, int base) { for (int i = 0; i < 4; i++) if (p->slot[i].level && p->slot[i].base == base) return i; return -1; }
static int slot_for(const struct seat *p, int base, int own) {      /* own = the feat's own slot 0-3 */
    int s = slot_with(p, base), old = 0;
    if (s >= 0) return s;
    for (int i = 0; i < 4; i++) if (p->slot[i].level && p->slot[i].empty) return i;      /* a used-up pickup makes room first */
    if (!p->slot[own].level) return own;
    for (int i = 0; i < 4; i++) {
        if (!p->slot[i].level) return i;
        if (p->slot[i].order < p->slot[old].order) old = i;
    }
    return old;
}

static int is_cat(const fhu_modifier *m, const char *c) { return m->category && !_stricmp(m->category, c); }
static struct card *add_card(struct seat *p, int feat, uint64_t id, int cost, const char *title) {
    struct card *c = &p->cards[p->ncards++];
    memset(c, 0, sizeof(*c));
    c->feat = feat; c->id = id; c->cost = cost;
    snprintf(c->title, sizeof(c->title), "%s", title);
    return c;
}
static void deal(struct seat *p) {
    static const int cost[4] = { 50, 60, 90, 130 };      /* a pickup, level 1-3 */
    p->ncards = 0;
    for (int want = 0; want < 3; want++) {               /* two with levels, one pickup */
        int pool[N_FEATS], np = 0;
        for (int i = 0; i < N_FEATS; i++) {
            int s = slot_with(p, i), taken = 0;
            for (int c = 0; c < p->ncards; c++) taken |= p->cards[c].base == i;
            if (!taken && (FEATS[i].levels > 0) == (want < 2) && (s < 0 || !FEATS[i].levels || p->slot[s].level < FEATS[i].levels)) pool[np++] = i;
        }
        for (int tries = 0; np > 0 && tries < 4; tries++) {
            int b = pool[rnd() % (unsigned)np], s = slot_with(p, b), level = FEATS[b].levels ? (s >= 0 ? p->slot[s].level : 0) + 1 : 1;
            char name[96];
            fhu_feat f;
            if (FEATS[b].levels) snprintf(name, sizeof(name), "%s_Lvl%d", FEATS[b].name, level); else snprintf(name, sizeof(name), "%s", FEATS[b].name);
            if (A->feat_find(name, &f) != 1) continue;
            struct card *c = add_card(p, f.slot >= 1 && f.slot <= 4 ? f.slot : 1, f.id, cost[FEATS[b].levels ? level : 0], f.name);
            c->base = b; c->level = level;
            break;
        }
    }
    fhu_modifier m;
    int n = A->modifier_count(), idx[128], k = 0;
    for (int i = 0; i < n && i < 128; i++) {
        int has = 0;
        if (!A->modifier_get(i, &m) || !(is_cat(&m, "Offensive") || is_cat(&m, "Defensive") || is_cat(&m, "Buff"))) continue;
        for (int j = 0; j < p->nmine && !has; j++) has = p->mine[j] == m.id;
        if (!has) idx[k++] = i;               /* (what he has isn't offered again) */
    }
    for (int i = 0; i < k && i < 3; i++) {
        int j = i + (int)(rnd() % (unsigned)(k - i)), t = idx[i];
        idx[i] = idx[j]; idx[j] = t;
        A->modifier_get(idx[i], &m);
        add_card(p, 0, m.id, COST_MOD, m.title)->base = -1;
    }
}

/* ---- waves (main thread) ------------------------------------------------------------------- */
static void make_challenges(void) {           /* the same two for everyone, each does them for himself */
    int a = (int)(rnd() % CH_COUNT), b = (a + 1 + (int)(rnd() % (CH_COUNT - 1))) % CH_COUNT, kinds[2] = { a, b }, share = g_spawned / seats_in();
    if (share < 1) share = 1;
    for (int k = 0; k < g_nseat; k++)
        for (int i = 0; i < 2; i++) {
            struct challenge *c = &g_seat[k].ch[i];
            memset(c, 0, sizeof(*c));
            c->kind = kinds[i];
            switch (c->kind) {
            case CH_NO_DAMAGE: c->points = 40 + 5 * g_wave; break;
            case CH_EXECUTIONS: c->goal = 1 + share / 3; c->points = 25 * c->goal; break;
            case CH_TIME: c->goal = 30 + 15 * share; c->points = 35 + 5 * g_wave; break;
            case CH_STREAK: c->goal = share < 3 ? share : 3; c->points = 30 + 10 * c->goal; break;
            case CH_PARRIES: c->goal = 1 + (share + 1) / 2; c->points = 15 * c->goal; break;
            }
            c->points = worth(c->points);
        }
}
static struct challenge *open_challenge(struct seat *p, int kind) {
    for (int i = 0; i < 2; i++) if (p->ch[i].kind == kind && p->ch[i].state == 0) return &p->ch[i];
    return NULL;
}
static void challenge_text(const struct challenge *c, char *t, size_t n) {
    switch (c->kind) {
    case CH_NO_DAMAGE: snprintf(t, n, "Take no damage"); break;
    case CH_EXECUTIONS: snprintf(t, n, "Executions %d/%d", c->value, c->goal); break;
    case CH_TIME: snprintf(t, n, c->state ? "Beat the clock" : "Beat the clock %d:%02d", c->value / 60, c->value % 60); break;
    case CH_PARRIES: snprintf(t, n, "Parries %d/%d", c->value, c->goal); break;
    default: snprintf(t, n, "Kills without being hit %d/%d", c->value, c->goal); break;
    }
}
/* the map's boosts (Elimination: attack, shield, health) come to the start places nearest to the players, 5 m away or more */
static void boosts_near(void) {
    static float at[128][3];
    fhu_boost b[8];
    fhu_player_info me = { sizeof(me) };
    int n = A->boosts(b, 8), k = A->start_places(at[0], 128);
    if (n < 1 || k < 1 || !somebody(&me)) return;
    if (n > 8) n = 8;
    if (k > 128) k = 128;
    char used[128] = { 0 };
    for (int i = 0; i < n; i++) {
        int best = -1;
        float bd = 45.0f * 45.0f;
        for (int j = 0; j < k; j++) {
            float dx = at[j][0] - me.x, dy = at[j][1] - me.y, dz = at[j][2] - me.z, d = dx * dx + dy * dy + 4 * dz * dz;
            if (!used[j] && d > 25.0f && d < bd) { bd = d; best = j; }
        }
        if (best < 0) return;                 /* the others stay where the map has them */
        used[best] = 1;
        A->boost_move(i, at[best][0], at[best][1], at[best][2]);
    }
}
static int wave_size(int w) {
    int n = w < 4 ? w + 1 : 4 + (w - 3) / 2;
    n += ((seats_in() - 1) * n + 1) / 2;      /* half as many again for each friend */
    int most = 24 + (seats_in() > 4 ? seats_in() - 4 : 0);        /* at most 24, a few more for a big team; the game has room for 48 fighters with the players */
    if (most > 32) most = 32;
    return n > most ? most : n;
}
static int wave_specials(int w) { return w % 15 == 0 ? 2 : w % 5 == 0 || w % 4 == 0; }      /* bosses, a guardian */
static void wave_start(void) {
    g_wave++;
    g_spawned = wave_size(g_wave);
    g_dead = 0;
    g_go_at = 0;
    g_paid = g_paid_execs = 0;
    for (int i = 0; i < g_nseat; i++) { g_seat[i].execs = g_seat[i].streak = g_seat[i].ready = 0; g_seat[i].last_hp = -1; }
    g_clear_at = 0;
    g_revived = 0;
    g_nup = 0;
    int up = enemies_up(0, NULL);
    enemies_up(g_spawned - up, NULL);         /* the ones still loading are missing here, wave_fill looks again */
    g_fill_at = GetTickCount64() + 3000;
    boosts_near();
    make_challenges();
    g_wave_t0 = GetTickCount64();
    InterlockedExchange(&g_state, ST_WAVE);
    if (g_wave % 3 == 0) {                    /* the enemies get stronger */
        fhu_modifier m;
        int n = A->modifier_count(), pick = -1;
        for (int tries = 0; tries < 40 && pick < 0 && n > 0; tries++) {
            int i = (int)(rnd() % (unsigned)(n < 128 ? n : 128));
            if (A->modifier_get(i, &m) && (is_cat(&m, "Offensive") || is_cat(&m, "Buff") || is_cat(&m, "Defensive")) && g_buff_level[i] < 3) pick = i;
        }
        if (pick >= 0 && A->modifier_get(pick, &m)) {
            char who[8], msg[160], t[96];
            snprintf(who, sizeof(who), "team%d", g_enemy_team);
            A->give_modifier(who, m.id, ++g_buff_level[pick], msg, sizeof(msg));
            snprintf(t, sizeof(t), "Enemies: %s", m.title);
            note(t);
        }
    }
}
/* every fifth wave one of them is a boss of the arcade (stronger each time), every fifteenth two of them; every fourth has a guardian */
static const char *const BOSSES[] = { "HoldenCross_Knight_Hybrid", "Mercy_Knight_Assassin", "Ragnar_Viking_Champion", "Ranja_Samurai_Champion",
    "Runa_Viking_Hybrid", "Seijuro_Samurai_Assassin", "Siv_Viking_Assassin", "Stone_Knight_Tank", "Gudmundr_Viking_Tank", "Kizan_Samurai_Tank" };
static int add_boss(int wave) {
    char n[96];
    int rank = wave / 5;
    snprintf(n, sizeof(n), "Arcade_Boss_%s_Rank%d", BOSSES[rnd() % (unsigned)(sizeof(BOSSES) / sizeof(BOSSES[0]))], rank > 3 ? 3 : rank);
    A->log("survival: boss %s", n);
    return A->bot_add_as(g_enemy_team, n);
}
static int add_guardian(void) {
    static const char *const G[] = { "Arcade_Guardian_Knight", "Arcade_Guardian_Viking", "Arcade_Guardian_Samurai" };
    return A->bot_add_as(g_enemy_team, G[rnd() % 3]);
}
/* what this wave needs beyond who is there (the shop just opened, or the run starts) */
static void wave_prepare(int wave) {
    if (g_base < 0) enemies_up(0, &g_base);    /* the match's own (none with bots off), counted once: later some may just be leaving */
    for (; g_special > 0; g_special--) A->bot_remove(g_enemy_team);
    int want = wave_specials(wave), normal = wave_size(wave) - want, new_ones = 0;
    while (g_base + g_normal < normal && A->bot_add(g_enemy_team)) { g_normal++; new_ones++; }
    while (g_special < want && (wave % 5 == 0 ? add_boss(wave) : add_guardian())) g_special++;
    A->log("survival: wave %d will have %d: %d there, %d new, %d special", wave, wave_size(wave), g_base + g_normal - new_ones, new_ones, g_special);
}
/* the shop is open: the enemies of the last wave go one after the other, the longest there first, and new heroes come in their places. One at a time: making a hero
 * stops the picture for a moment, and nobody should still be loading when the fight begins. Who isn't changed by then comes back up */
static char g_old[64][48];
static int g_nold;
static ULONGLONG g_change_at;
static void enemies_old(void) {
    fhu_player p[64];
    int n = A->players(p, 64);
    fhu_player_info o = { sizeof(o) };
    g_nold = 0;
    for (int i = 0; i < n && i < 64; i++) if (p[i].team == g_enemy_team && !_strnicmp(p[i].name, "[BOT]", 5) && A->player_info(p[i].name, &o)) memcpy(g_old[g_nold++], p[i].name, sizeof(g_old[0]));
    g_change_at = GetTickCount64() + 500;
}
static void enemies_change(void) {
    int there;
    if (!g_nold || GetTickCount64() < g_change_at) return;
    enemies_up(0, &there);
    if (g_base + g_normal + g_special - there > 0) return;        /* somebody is on his way */
    A->bot_change(g_old[0]);
    memmove(g_old[0], g_old[1], sizeof(g_old[0]) * (size_t)--g_nold);
    g_change_at = GetTickCount64() + 1200;        /* (it takes a moment until he is gone) */
}
static void wave_fill(void) {                 /* the ones brought back are up by now; somebody who left the match is replaced */
    int there, n, coming;
    enemies_up(0, &there);
    coming = g_base + g_normal + g_special - there;
    g_fill_at = g_count_at = 0;
    n = there + (coming > 0 ? coming : 0);    /* (not who is alive: one may have fallen already) */
    for (; n < g_spawned && A->bot_add(g_enemy_team); n++) g_normal++;
    if (n < g_spawned) g_spawned = n;
    A->log("survival: wave %d, %d enemies (%d came back, %d still loading)", g_wave, g_spawned, g_revived, coming > 0 ? coming : 0);
}
static void wave_cleared(void) {
    char t[96];
    if (g_wave > g_best_wave && !g_helped) {
        g_best_wave = g_wave;
        snprintf(t, sizeof(t), "%d", g_best_wave);
        A->save_set("survival", "best_wave", t);
    }
    int got = worth((20 + 5 * g_wave) * seats_in());
    for (int k = 0; k < g_nseat; k++)
        for (int i = 0; i < 2; i++) {
            struct challenge *c = &g_seat[k].ch[i];
            if (c->state == 0) c->state = (c->kind == CH_NO_DAMAGE || c->kind == CH_TIME) && !g_seat[k].down ? 1 : 2;        /* the others: not reached */
            if (c->state == 1) got += c->points;
        }
    g_pool += got;
    snprintf(t, sizeof(t), "Wave %d cleared  +%d", g_wave, got);
    note(t);
    A->log("survival: %s (%d in all, %d enemies and %d executions paid)", t, g_pool, g_paid, g_paid_execs);
    for (int k = 0; k < g_nseat; k++) {
        struct seat *p = &g_seat[k];
        p->ready = 0;
        if (p->gone) continue;
        if (p->down) { if (A->respawn(p->name)) p->fix_at = GetTickCount64() + 3000; } else A->add_health(p->name, 1000);       /* (the dead stay dead with it) */
        deal(p);
    }
    g_go_at = 0;
    InterlockedExchange(&g_state, ST_SHOP);
    enemies_old();                            /* (before the new ones are asked for) */
    wave_prepare(g_wave + 1);
}
/* the players of the host's team; somebody who comes later gets a seat then. His own feats are noted before he is given any */
static void find_seats(void) {
    fhu_player pl[64];
    fhu_feat f;
    int n = A->players(pl, 64);
    for (int me = 1; me >= 0; me--)                             /* the host first */
        for (int i = 0; i < n && i < 64; i++) {
            fhu_player_info o = { sizeof(o) };
            if (pl[i].is_local != me || (pl[i].is_bot && !g_mates) || pl[i].team == g_enemy_team || g_nseat >= SEATS || seat_of(pl[i].name) || !A->player_info(pl[i].name, &o)) continue;
            struct seat *p = &g_seat[g_nseat];
            memset(p, 0, sizeof(*p));
            snprintf(p->name, sizeof(p->name), "%.47s", pl[i].name);
            p->last_hp = -1;
            for (int s = 0; s < 4; s++) p->own[s] = A->player_feat(p->name, s + 1, &f) ? f.id : 0;
            for (int c = 0; c < 2; c++) p->ch[c].state = 2;     /* until the next wave */
            if (g_state == ST_SHOP) deal(p);
            g_nseat++;
            A->log("survival: player %d is %s", g_nseat, p->name);
        }
}
static void run_start(void) {
    int me = A->local_team();
    g_enemy_team = me == 2 ? 1 : 2;
    g_wave = 0;
    g_helped = g_safe;
    g_pool = 0;
    memset(g_buff_level, 0, sizeof(g_buff_level));
    for (int i = 0; i < g_nseat; i++) {
        struct seat *p = &g_seat[i];
        p->nmine = p->ready = p->ncards = p->orders = 0;
        p->down = p->own_at = p->fix_at = p->note_until = 0;
        p->last_hp = -1;
        memset(p->slot, 0, sizeof(p->slot));
    }
    find_seats();
    g_seed ^= (unsigned)GetTickCount64();
    g_prep_until = GetTickCount64() + 6000;
    InterlockedExchange(&g_state, ST_PREP);
    A->keep_round(me);
    A->lock_feats(1);
    g_normal = g_special = 0;
    g_prepared = 0;
    A->log("survival: run started (you are team %d)", me);
}
static void run_over(void) {
    if (g_state == ST_OFF || g_state == ST_OVER) return;
    InterlockedExchange(&g_state, ST_OVER);
    A->log("survival: fell in wave %d with %d points", g_wave, g_pool);
    A->keep_round(0);
}
static void own_feats_back(struct seat *p) {                   /* locked, like at the start */
    p->own_at = 0;
    A->lock_feats(0);
    for (int s = 0; s < 4; s++) if (p->own[s]) A->give_feat(p->name, p->own[s], s + 1);
    A->lock_feats(1);
}
static void bought_feats_back(struct seat *p) {                /* the ones he hasn't kept */
    fhu_feat f;
    p->fix_at = 0;
    for (int s = 0; s < 4; s++) if (p->slot[s].level && !p->slot[s].empty && (!A->player_feat(p->name, s + 1, &f) || f.id != p->slot[s].id)) { A->give_feat(p->name, p->slot[s].id, s + 1); p->slot[s].at = GetTickCount64(); }
}

/* what a player chose in the shop: 'b' = buy offer arg, 'n' = the next wave */
static void ask(struct seat *p, int what, int arg) {
    char msg[160];
    if (g_state != ST_SHOP) return;
    if (what == 'n') { p->ready = 1; if (!g_go_at) g_go_at = GetTickCount64() + 30000; return; }
    if (what != 'b' || arg < 0 || arg >= p->ncards || p->cards[arg].bought) return;
    struct card *c = &p->cards[arg];
    int s = c->feat ? slot_for(p, c->base, c->feat - 1) : 0;
    if (g_pool < c->cost) { seat_note(p, "Not enough points", 4000); return; }
    if (!(c->feat ? A->give_feat(p->name, c->id, s + 1) : A->give_modifier(p->name, c->id, 1, msg, sizeof(msg)))) { seat_note(p, "Not possible now", 4000); return; }
    g_pool -= c->cost;
    A->log("survival: %s buys %s for %d, %d left", p->name, c->title, c->cost, g_pool);
    c->bought = 1;
    if (!c->feat && p->nmine < 64) p->mine[p->nmine++] = c->id;
    if (c->feat) {
        p->slot[s].base = c->base; p->slot[s].level = c->level; p->slot[s].order = ++p->orders; p->slot[s].id = c->id;
        p->slot[s].empty = 0; p->slot[s].at = GetTickCount64();
    }
}

/* ---- what each PC shows ---------------------------------------------------------------------- */
static void view_make(const struct seat *p, struct view *v) {  /* host */
    ULONGLONG now = GetTickCount64();
    memset(v, 0, sizeof(*v));
    v->state = g_state; v->wave = g_wave; v->spawned = g_spawned; v->dead = g_dead < g_spawned ? g_dead : g_spawned; v->boss = g_wave > 0 && g_wave % 5 == 0;
    v->points = g_pool; v->best = g_best_wave; v->ready = p->ready; v->asked = p->asked;
    ULONGLONG at = g_state == ST_SHOP ? g_go_at : g_state == ST_PREP ? g_prep_until : 0;
    v->wait = at > now ? (int)((at - now + 999) / 1000) : 0;
    snprintf(v->name, sizeof(v->name), "%s", p->name);
    if (now < p->note_until) snprintf(v->note, sizeof(v->note), "%s", p->note);
    for (int i = 0; i < 2; i++) {
        v->ch[i] = p->ch[i];
        if (v->ch[i].kind == CH_TIME) { int left = p->ch[i].goal - (int)((now - g_wave_t0) / 1000); v->ch[i].value = left > 0 ? left : 0; }
    }
    if (g_state != ST_SHOP) return;
    v->ncards = p->ncards;
    for (int i = 0; i < p->ncards; i++) {
        const struct card *c = &p->cards[i];
        v->card[i].id = c->id; v->card[i].cost = c->cost; v->card[i].feat = (int8_t)c->feat; v->card[i].bought = (int8_t)c->bought;
        int s = c->feat && !c->bought ? slot_for(p, c->base, c->feat - 1) : -1;
        if (s >= 0 && p->slot[s].level && !p->slot[s].empty && p->slot[s].base != c->base) v->card[i].replaces = p->slot[s].id;       /* all four slots full: what goes */
    }
}
static int feat_by_id(uint64_t id, fhu_feat *f) { for (int i = 0; id && A->feat_get(i, f); i++) if (f->id == id) return 1; return 0; }
static void view_show(const struct view *v) {                  /* main thread, every PC: from now on the screen shows this */
    for (int i = 0; i < v->ncards && i < CARDS; i++) {
        fhu_feat f;
        fhu_modifier m;
        if (g_show[i].id != v->card[i].id) {
            g_show[i].id = v->card[i].id;
            g_show[i].title[0] = g_show[i].desc[0] = 0;
            if (v->card[i].feat) {
                if (feat_by_id(v->card[i].id, &f)) snprintf(g_show[i].title, sizeof(g_show[i].title), "%s", f.name);
                A->feat_text(v->card[i].id, g_show[i].desc, sizeof(g_show[i].desc));
            } else if (A->modifier_find(v->card[i].id, &m)) {
                snprintf(g_show[i].title, sizeof(g_show[i].title), "%s", m.title);
                snprintf(g_show[i].desc, sizeof(g_show[i].desc), "%s", m.desc);
            }
        }
        if (V.card[i].replaces != v->card[i].replaces || !g_show[i].replaces[0]) snprintf(g_show[i].replaces, sizeof(g_show[i].replaces), "%s", feat_by_id(v->card[i].replaces, &f) ? f.name : "");
    }
    V = *v;
}
/* main thread, every PC: the shop opens and closes with the run; its buttons go to the host */
static struct { uint32_t seq; int32_t what, arg; char name[48]; } g_req;       /* a joined PC: sent until the host's view has its number */
static void ui_follow(void) {
    static int last = ST_OFF, was;
    if (V.state != last) {
        if (V.state == ST_SHOP) { InterlockedExchange(&g_bought, -1); InterlockedExchange(&g_next_wave, 0); InterlockedExchange(&g_shop_open, 1); A->open_screen("survival"); }
        else if (last == ST_SHOP || V.state == ST_OVER) { InterlockedExchange(&g_shop_open, 0); if (!strcmp(A->screen(), "survival")) A->close_screen(); }
        last = V.state;
    }
    if (V.state != ST_SHOP) return;
    fhu_pad pd;                                                /* H or Back + Y: the shop again */
    int down = (GetAsyncKeyState('H') & 0x8000) || (A->pad(&pd) && (pd.buttons & (FHU_PAD_BACK | FHU_PAD_Y)) == (FHU_PAD_BACK | FHU_PAD_Y));
    if (down && !was && A->fighting() && !g_shop_open) { InterlockedExchange(&g_shop_open, 1); A->open_screen("survival"); }
    was = down;
    if (g_shop_open && strcmp(A->screen(), "survival")) InterlockedExchange(&g_shop_open, 0);   /* closed (Esc) */
    int what = 0, arg = InterlockedExchange(&g_bought, -1);
    if (arg >= 0) what = 'b';
    if (InterlockedExchange(&g_next_wave, 0)) { what = 'n'; A->close_screen(); InterlockedExchange(&g_shop_open, 0); }
    if (!what) return;
    if (A->is_host()) { struct seat *p = seat_of(V.name); if (p) ask(p, what, arg); return; }
    g_req.seq = (V.asked > g_req.seq ? V.asked : g_req.seq) + 1; g_req.what = what; g_req.arg = arg;
    snprintf(g_req.name, sizeof(g_req.name), "%s", A->local_name());
}
static void view_off(void) { struct view v; memset(&v, 0, sizeof(v)); V = v; ui_follow(); }
static void on_lan(const fhu_event *e, void *u) {
    (void)u;
    if (!A->is_host() && e->a == 1 && !strcmp(e->s, "survival") && e->len == (int)sizeof(struct view)) {       /* from the host */
        static struct view v;
        memcpy(&v, e->data, sizeof(v));
        v.name[sizeof(v.name) - 1] = v.note[sizeof(v.note) - 1] = 0;
        if (strcmp(v.name, A->local_name()) || v.ncards < 0 || v.ncards > CARDS) return;
        g_view_at = GetTickCount64();
        view_show(&v);
    }
    if (A->is_host() && !strcmp(e->s, "survival_ask") && e->len == (int)sizeof(g_req)) {
        memcpy(&g_req, e->data, sizeof(g_req));                /* (the host has none of its own) */
        g_req.name[sizeof(g_req.name) - 1] = 0;
        struct seat *p = seat_of(g_req.name);
        if (p && g_req.seq > p->asked) { p->asked = g_req.seq; ask(p, g_req.what, g_req.arg); }
    }
}
static void on_frame_joined(ULONGLONG now) {
    static ULONGLONG sent;
    if (V.state != ST_OFF && now - g_view_at > 6000) { view_off(); return; }       /* the host's match is over */
    if (!A->in_match()) return;
    ui_follow();
    if (g_req.seq > V.asked && V.state == ST_SHOP && now - sent > 200) { sent = now; A->lan_send("survival_ask", &g_req, sizeof(g_req)); }
}
static void top_bar(LONG st);
static void on_frame(const fhu_event *e, void *u) {
    (void)e; (void)u;
    ULONGLONG now = GetTickCount64();
    top_bar(V.state);                                         /* (not in hud(): that one is not drawn while the shop is open) */
    if (!A->is_host()) { on_frame_joined(now); return; }
    LONG st = g_state;
    if (st == ST_OFF) { if (V.state != ST_OFF) view_off(); return; }
    if (!A->in_match()) return;                               /* a pause menu, a loading screen: the run waits */
    static ULONGLONG safe_t, seat_t, view_t, clear_t;
    if (now > seat_t) { seat_t = now + 1000; find_seats(); }
    int up = 0, ready = 1;
    for (int k = 0; k < g_nseat; k++) {
        struct seat *p = &g_seat[k];
        fhu_player_info o = { sizeof(o) };
        p->gone = !A->player_info(p->name, &o);               /* he left the match */
        if (p->gone) continue;
        if (g_safe && now > safe_t && st != ST_OVER && !p->down) A->set_health(p->name, 100);
        if (p->fall_at && now >= p->fall_at) { p->fall_at = 0; A->kill(p->name); }
        if (p->down && now - p->down > 1500 && o.alive) { p->down = 0; p->last_hp = -1; }          /* revived, or brought back */
        if (!p->down) up++;
        if (!p->ready) ready = 0;
        if (p->own_at && now >= p->own_at) own_feats_back(p);
        if (p->fix_at && now >= p->fix_at) bought_feats_back(p);
        for (int i = 0; i < 4; i++) if (p->slot[i].level && now - p->slot[i].at > 3000) p->slot[i].empty = A->feat_left(p->name, i + 1) == 0;
        if (st != ST_WAVE) continue;
        struct challenge *c;
        if (p->last_hp >= 0 && o.health < p->last_hp - 0.5f) {                                      /* hit */
            p->streak = 0;
            if ((c = open_challenge(p, CH_NO_DAMAGE))) c->state = 2;
            if ((c = open_challenge(p, CH_STREAK))) c->value = 0;
        }
        p->last_hp = o.health;
        if ((c = open_challenge(p, CH_TIME)) && now - g_wave_t0 > (ULONGLONG)c->goal * 1000) c->state = 2;
    }
    if (now > safe_t) safe_t = now + 100;
    if (st == ST_SHOP && now > clear_t) {                      /* who comes in before the wave starts waits for it like the others: fallen */
        clear_t = now + 1000;
        fhu_player pl[64];
        fhu_player_info o = { sizeof(o) };
        int n = A->players(pl, 64);
        for (int i = 0; i < n && i < 64; i++) if (pl[i].team == g_enemy_team && A->player_info(pl[i].name, &o) && o.alive) A->kill(pl[i].name);
    }
    if (st == ST_SHOP) enemies_change();
    if (st == ST_PREP && !g_prepared && now + 4000 >= g_prep_until) { g_prepared = 1; wave_prepare(1); }      /* (the match's own bots are in by now) */
    if (st == ST_PREP && now >= g_prep_until) wave_start();
    if (st == ST_WAVE) {
        static ULONGLONG wake_t, look_t;
        static int down;
        if (now > look_t || !g_nup) {
            int wake = now - g_wave_t0 > 1500 && now > wake_t;
            look_t = now + 100;
            if (wake) wake_t = now + 2000;
            down = now - g_wave_t0 < 30000 ? sleepers(wake) : 0;
        }
        if (g_fill_at && now >= g_fill_at) wave_fill();
        if (!g_fill_at && now > g_count_at) {                  /* who is alive, and who is still loading (30 s are enough for that) */
            g_count_at = now + 100;
            int there, up = enemies_up(0, &there), coming = g_base + g_normal + g_special - there, left = up + down + (coming > 0 && now - g_wave_t0 < 30000 ? coming : 0);
            g_dead = left < g_spawned ? g_spawned - left : 0;
            if (left) g_clear_at = 0;                          /* (one was revived meanwhile) */
            else if (!g_clear_at) g_clear_at = now + 6000;     /* time for the execution */
        }
        if (g_clear_at && now >= g_clear_at) wave_cleared();
    }
    if ((st == ST_WAVE || st == ST_SHOP) && g_nseat && !up && g_state == st) run_over();
    if (st == ST_SHOP && g_state == ST_SHOP) {
        if (g_nseat && ready && (!g_go_at || g_go_at > now + 3000)) g_go_at = now + 3000;      /* everybody is ready: 3, 2, 1 */
        if (g_go_at && now >= g_go_at) wave_start();
    }
    static struct view v, sent[SEATS];                         /* to the others when something is new for them (three times, one can get lost), else once a second (every PC gets all of them: with 16 players that adds up) */
    static ULONGLONG sent_at[SEATS]; static uint8_t again[SEATS];
    int send = now > view_t;
    if (send) view_t = now + 200;
    for (int k = 0; k < g_nseat; k++) {
        if (k && !send) break;
        view_make(&g_seat[k], &v);
        if (!strcmp(v.name, A->local_name())) { view_show(&v); continue; }
        if (memcmp(&v, &sent[k], sizeof(v))) again[k] = 3;
        if (g_seat[k].gone || (!again[k] && now - sent_at[k] < 1000)) continue;
        if (again[k]) again[k]--;
        sent[k] = v; sent_at[k] = now;
        A->lan_send("survival", &v, sizeof(v));
    }
    ui_follow();
}

static void on_kill(const fhu_event *e, void *u) {
    (void)u;
    const fhu_pair *p = (const fhu_pair *)e->data;
    if (g_state != ST_WAVE || !p || p->other_team != g_enemy_team) return;
    struct seat *s = seat_of(p->who);
    struct challenge *c = s ? open_challenge(s, CH_STREAK) : NULL;
    if (s) s->streak++;
    if (s && g_paid < g_spawned) { g_paid++; g_pool += PAY_ENEMY; }
    if (c && (c->value = s->streak) >= c->goal) c->state = 1;
}
static void on_score(const fhu_event *e, void *u) {
    (void)u;
    struct seat *s = g_state == ST_WAVE && e->c == FHU_SCORE_EXECUTION ? seat_of(e->s) : NULL;
    struct challenge *c = s ? open_challenge(s, CH_EXECUTIONS) : NULL;
    if (s) s->execs++;
    if (s && g_paid_execs < g_spawned) { g_paid_execs++; g_pool += PAY_ENEMY; }
    if (c && (c->value = s->execs) >= c->goal) c->state = 1;
}
static void on_hit(const fhu_event *e, void *u) {              /* a parry: "other" is the one who parried */
    (void)u;
    struct seat *s = g_state == ST_WAVE && e->c == FHU_HIT_PARRY ? seat_of(((const fhu_hit *)e->data)->other) : NULL;
    struct challenge *c = s ? open_challenge(s, CH_PARRIES) : NULL;
    if (c && ++c->value >= c->goal) c->state = 1;
}
static void on_death(const fhu_event *e, void *u) {
    (void)u;
    struct seat *s = g_state != ST_OFF ? seat_of(e->s) : NULL;
    if (s && !s->down) { s->down = GetTickCount64(); if (g_nseat > 1) A->log("survival: %s fell", s->name); }
}
static void on_join(const fhu_event *e, void *u) {             /* the run starts when you spawn in a survival match */
    (void)u;
    if (active() && A->is_host() && e->b == 1 && !strcmp(e->s, A->local_name()) && g_state == ST_OFF) run_start();
}
static void on_round_end(const fhu_event *e, void *u) { (void)e; (void)u; run_over(); }        /* (the enemies won it) */
static void on_round(const fhu_event *e, void *u) {            /* the match has another round after your fall: a new run, without what the last one brought */
    (void)e; (void)u;
    if (g_state != ST_OVER || !active() || !A->is_host()) return;
    char msg[160], who[8];
    fhu_modifier m;
    for (int i = 0; i < g_normal + g_special; i++) A->bot_remove(g_enemy_team);
    g_normal = g_special = 0;
    snprintf(who, sizeof(who), "team%d", g_enemy_team);
    for (int i = 0; i < 128; i++) if (g_buff_level[i] && A->modifier_get(i, &m)) A->give_modifier(who, m.id, 0, msg, sizeof(msg));
    for (int k = 0; k < g_nseat; k++) for (int i = 0; i < g_seat[k].nmine; i++) A->give_modifier(g_seat[k].name, g_seat[k].mine[i], 0, msg, sizeof(msg));
    run_start();
    for (int k = 0; k < g_nseat; k++) g_seat[k].own_at = GetTickCount64() + 2500;                /* the heroes are in by then */
}
static void on_mode(const fhu_event *e, void *u) { (void)e; (void)u; if (!active() && InterlockedExchange(&g_state, ST_OFF) != ST_OFF) { A->keep_round(0); A->lock_feats(0); } }
static void on_mode_new(const fhu_event *e, void *u) {         /* a new match: a new run; the feats locked before the heroes are in */
    (void)e; (void)u;
    InterlockedExchange(&g_state, ST_OFF);
    g_nseat = 0;
    g_base = -1;
    g_req.seq = 0;
    if (active() && A->is_host()) A->lock_feats(1);
}
static void on_flow(const fhu_event *e, void *u) {             /* you left the match, or it is over: so is the run */
    (void)u;
    if (strcmp(e->s, "ExitSession") && strcmp(e->s, "QuitToMainMenu")) return;
    if (g_state != ST_OFF) A->log("survival: match left, the run is over");
    InterlockedExchange(&g_state, ST_OFF);
    if (V.state != ST_OFF) view_off();
}

/* ---- drawing (render thread) ---------------------------------------------------------------- */
static void points_at(const fhu_ui *ui, float right, float y, int font, int n, float alpha) {      /* right-aligned */
    char t[24];
    snprintf(t, sizeof(t), "%d", n);
    ui->text(right - ui->text_width(font, t), y, font, t, alpha, 0);
}
/* the last ones, when they are far away: every PC finds them itself. Returns how far the nearest is in metres, 0 = one is close, or there are more than three */
static int marks(const fhu_ui *ui) {
    static fhu_player pl[64];
    static ULONGLONG at;
    static int n;
    ULONGLONG now = GetTickCount64();
    fhu_player_info me = { sizeof(me) }, o = { sizeof(o) };
    if (V.dead >= V.spawned || (V.spawned - V.dead > 3 && !g_markall) || !A->player_info(A->local_name(), &me)) return 0;
    int nearest = 0;
    if (now - at > 500) { at = now; n = A->players(pl, 64); if (n > 64) n = 64; }
    int mine = A->local_team();
    float xyz[8][3];
    int k = 0;
    for (int i = 0; i < n && k < 8; i++)
        if (pl[i].team != mine && A->player_info(pl[i].name, &o) && o.alive) { xyz[k][0] = o.x; xyz[k][1] = o.y; xyz[k++][2] = o.z; }
    for (int i = 0; i < k; i++) {
        float dx = xyz[i][0] - me.x, dy = xyz[i][1] - me.y, dz = xyz[i][2] - me.z, d2 = dx * dx + dy * dy + dz * dz;
        int m = 12;
        char t[16];
        if (d2 < 144.0f) m = 0;
        while ((float)(m + 1) * (float)(m + 1) <= d2) m++;
        if (!i || m < nearest) nearest = m;
        if ((m < 12 || !g_marker) && !g_markall) continue;
        snprintf(t, sizeof(t), "%d m", m);
        ui->marker(xyz[i][0], xyz[i][1], xyz[i][2] + 2.3f, t, 0xFFFFE9D0);
    }
    return nearest < 12 ? 0 : nearest;
}
/* how many of the own team stand (every PC counts for itself) */
static int mates_up(void) {
    static fhu_player pl[64]; static ULONGLONG at; static int up;
    fhu_player_info o = { sizeof(o) };
    ULONGLONG now = GetTickCount64();
    if (now - at < 200) return up;
    at = now; up = 0;
    int n = A->players(pl, 64), mine = A->local_team();
    for (int i = 0; i < n && i < 64; i++) if (pl[i].team == mine && A->player_info(pl[i].name, &o) && o.alive) up++;
    return up;
}
/* the bar at the top (the game's own HUD): the wave instead of the round, how many are left instead of the endless timer, and as the scores who still stands: your team, the enemies */
static void top_bar(LONG st) {
    static char was[2][64];
    char t[2][64] = { "", "" };
    int left = -1, right = -1;
    if (st != ST_OFF && A->in_match()) {
        if (st == ST_PREP) snprintf(t[0], 64, "SURVIVAL"); else snprintf(t[0], 64, "WAVE %d", V.wave);
        if (st == ST_WAVE) snprintf(t[1], 64, "%d LEFT", V.spawned > V.dead ? V.spawned - V.dead : 0);
        else if ((st == ST_SHOP || st == ST_PREP) && V.wait > 0 && V.wait <= 3) snprintf(t[1], 64, "%d", V.wait);      /* 3, 2, 1 */
        else if (st == ST_SHOP) { if (V.wait) snprintf(t[1], 64, "0:%02d", V.wait); else snprintf(t[1], 64, "CLEAR"); }        /* (short words: longer ones are cut off) */
        else if (st == ST_OVER) snprintf(t[1], 64, "BEST %d", V.best);
        left = mates_up(); right = st == ST_WAVE && V.spawned > V.dead ? V.spawned - V.dead : 0;
    }
    if (strcmp(was[0], t[0])) { A->hud_text(FHU_HUD_ROUND, t[0]); strcpy(was[0], t[0]); }
    if (strcmp(was[1], t[1])) { A->hud_text(FHU_HUD_TIMER, t[1]); strcpy(was[1], t[1]); }
    if (st != ST_OFF) { A->hud_score(0, left); A->hud_score(1, right); }
}
static void hud(const fhu_ui *ui, void *user) {
    (void)user;
    const int st = V.state;
    if (st == ST_OFF || !A->in_match() || (st == ST_SHOP && g_shop_open)) return;      /* never over the menus */
    const float x = FHU_OBJ_X, w = 460;
    float y = FHU_OBJ_Y;
    int nearest = 0;
    char t[128];
    if (st == ST_PREP) snprintf(t, sizeof(t), "Survival");
    else if (st == ST_OVER) snprintf(t, sizeof(t), "Wave %d reached", V.wave);
    else snprintf(t, sizeof(t), st == ST_SHOP ? "Wave %d cleared" : V.boss ? "Boss wave %d" : "Wave %d", V.wave);
    ui->objective_title(x, y, t);
    y += 62;
    if (st == ST_WAVE) {
        nearest = marks(ui);
        snprintf(t, sizeof(t), "Enemies %d/%d", V.dead, V.spawned);
        y += ui->objective(x, y, w, t, V.dead >= V.spawned) + 4;
        for (int i = 0; i < 2; i++) {
            if (!V.ch[i].points) continue;                     /* he came during the wave */
            challenge_text(&V.ch[i], t, sizeof(t));
            float h = ui->objective(x, y, w, t, V.ch[i].state);
            if (V.ch[i].state != 2) points_at(ui, x + w - 20, y + 7, FHU_FONT_DESC, V.ch[i].points, 0.8f);
            y += h + 4;
        }
    }
    if (st == ST_OVER && V.best > 0) { snprintf(t, sizeof(t), "Best: %d", V.best); ui->text(x + 8, y + 6, FHU_FONT_DESC, t, 0.8f, 0); y += 36; }
    if (st == ST_SHOP) {
        fhu_pad pd;
        ui->text(x + 8, y + 4, FHU_FONT_DESC, A->pad(&pd) ? "Back + Y   Shop" : "H   Shop", 1.0f, 0);
        y += 36;
        if (V.wait) { snprintf(t, sizeof(t), V.ready ? "Waiting for the others  %d" : "Next wave in %d", V.wait); ui->text(x + 8, y + 4, FHU_FONT_DESC, t, 1.0f, 0); y += 36; }
    }
    if (st != ST_PREP) { snprintf(t, sizeof(t), "%d points", V.points); ui->text(x + 8, y + 6, FHU_FONT_DESC, t, 1.0f, 0); y += 36; }
    if (nearest) { snprintf(t, sizeof(t), "Nearest enemy %d m", nearest); ui->text(x + 8, y + 4, FHU_FONT_SMALL, t, 0.7f, 0); y += 28; }
    if (V.note[0]) ui->text(x + 8, y + 6, FHU_FONT_DESC, V.note, 0.8f, w);
}
/* the shop: a panel at the left with a row for each offer, the game stays visible beside it */
static void shop(const fhu_ui *ui, void *user) {
    (void)user;
    const float x = 86, w = 620, rh = 72, right = x + w - 24;
    char t[96];
    ui->begin(0.25f, 0);
    ui->rect(0, 0, x + w + 40, 1080, 0x000000A8);
    snprintf(t, sizeof(t), "Wave %d cleared", V.wave);
    ui->objective_title(x, 110, t);
    points_at(ui, right, 116, FHU_FONT_LABEL, V.points, 1.0f);
    float y = 190;
    const int n = V.ncards;
    for (int i = 0; i < n; i++) {
        if (i == 0 || !V.card[i].feat != !V.card[i - 1].feat) { ui->text(x, y, FHU_FONT_DESC, V.card[i].feat ? "FEATS" : "MODIFIERS", 0.6f, 0); y += 38; }
        if (ui->tile(x, y, w, rh - 6)) InterlockedExchange(&g_bought, i);
        float a = V.card[i].bought ? 0.45f : V.points >= V.card[i].cost ? 1.0f : 0.5f;
        ui->icon(V.card[i].id, x + 10, y + 5, 56, a);
        ui->text(x + 84, y + 17, FHU_FONT_VALUE, g_show[i].title, a, 0);
        if (V.card[i].bought) ui->text(right - ui->text_width(FHU_FONT_DESC, "Owned"), y + 19, FHU_FONT_DESC, "Owned", 0.6f, 0);
        else points_at(ui, right, y + 17, FHU_FONT_VALUE, V.card[i].cost, a);
        y += rh;
        if (i + 1 < n && !V.card[i + 1].feat != !V.card[i].feat) y += 14;
    }
    int f = ui->focused();
    const char *line = V.note[0] && strncmp(V.note, "Wave", 4) ? V.note : f >= 0 && f < n ? g_show[f].desc : "";
    ui->text(x, y + 10, FHU_FONT_DESC, line, 0.85f, w);
    if (f >= 0 && f < n && V.card[f].replaces && !V.card[f].bought) { snprintf(t, sizeof(t), "Replaces %s", g_show[f].replaces); ui->text(x, 806, FHU_FONT_DESC, t, 0.6f, w); }
    snprintf(t, sizeof(t), V.wait ? "Next wave (%d)" : "Next wave", V.wait);
    if (ui->text_button(x, 850, w, 56, t)) InterlockedExchange(&g_next_wave, 1);
    static const fhu_legend keys[] = { { FHU_KEY_ENTER, "Select" }, { FHU_KEY_ESC, "Close" } };
    int k = ui->footer("", keys, 2);
    if (k == 0 && f >= 0 && f <= n) { if (f < n) InterlockedExchange(&g_bought, f); else InterlockedExchange(&g_next_wave, 1); }
    ui->end();
    if (k == 1 || ui->key(FHU_KEY_ESC)) { InterlockedExchange(&g_shop_open, 0); ui->close(); }
}

static void cmd(const char *a, void *u) {
    (void)u;
    char m[160];
    if (a && !_stricmp(a, "start")) { if (A->in_match() && A->is_host()) { run_start(); A->print("Survival: started"); } else A->print("Survival: start it in a match you host"); return; }
    if (a && !_strnicmp(a, "demo", 4)) {                    /* a made-up wave (demo shop: the shop), for the offline preview (src/preview) */
        struct seat *p = &g_seat[0];
        g_nseat = 1; memset(p, 0, sizeof(*p)); snprintf(p->name, sizeof(p->name), "%s", A->local_name());
        g_wave = 3; g_spawned = 4; g_dead = 2; g_pool = 140;
        p->ch[0].kind = CH_NO_DAMAGE; p->ch[0].points = 55; p->ch[0].state = 2;
        p->ch[1].kind = CH_EXECUTIONS; p->ch[1].goal = 2; p->ch[1].value = 1; p->ch[1].points = 50;
        g_wave_t0 = GetTickCount64(); note("Enemies: Damage++"); g_shop_open = strstr(a, "shop") != NULL;
        deal(p); InterlockedExchange(&g_state, strstr(a, "shop") ? ST_SHOP : ST_WAVE);
        static struct view v;
        view_make(p, &v); view_show(&v); return;
    }
    if (a && !_stricmp(a, "killall")) { g_helped = 1;                     /* for tests: every enemy of the wave falls (nobody gets the kill) */
        fhu_player p[64];
        int n = A->players(p, 64), k = 0;
        for (int i = 0; i < n && i < 64; i++) if (p[i].team == g_enemy_team) k += A->kill(p[i].name);
        snprintf(m, sizeof(m), "Survival: %d enemies fall", k);
        A->print(m);
        return;
    }
    if (a && !_stricmp(a, "next")) { if (g_state == ST_SHOP) for (int i = 0; i < g_nseat; i++) ask(&g_seat[i], 'n', 0); A->print(g_state == ST_SHOP ? "Survival: next wave" : "Survival: only between waves"); return; }
    if (a && !_strnicmp(a, "safe ", 5)) { g_safe = atoi(a + 5); if (g_safe) g_helped = 1; A->print(g_safe ? "Survival: you are healed all the time" : "Survival: safe off"); return; }   /* for tests */
    if (a && !_strnicmp(a, "wave ", 5)) {
        if (g_state != ST_SHOP || atoi(a + 5) < 1) { A->print("Survival: only while the shop is open (fh_survival wave 4)"); return; }
        g_helped = 1; g_wave = atoi(a + 5) - 1; wave_prepare(g_wave + 1); A->print("Survival: the next wave has that number"); return;
    }   /* for tests */
    /* for tests: offers [player number], buy <offer> [player number], points <n>, ready <player number>, fall <player number>, marks 1 (every enemy), mates 1 (the team's bots are players), players */
    int n1 = 0, n2 = 1;
    char w[16] = "";
    if (a) sscanf(a, "%15s %d %d", w, &n1, &n2);
    if (!_stricmp(w, "mates")) { g_mates = n1; A->print("Survival: the team's bots count as players"); return; }
    if (!_stricmp(w, "marker")) {
        g_marker = n1 != 0; A->save_set("survival", "marker", g_marker ? "1" : "0");
        A->print(g_marker ? "Survival: the last enemies are marked when they are far away (saved)" : "Survival: no marks on far enemies (saved)");
        return;
    }
    if (!_stricmp(w, "marks")) { g_markall = n1; A->print("Survival: every enemy is marked"); return; }
    if (!_stricmp(w, "offers")) {
        struct seat *p = n1 > 1 && n1 <= g_nseat ? &g_seat[n1 - 1] : &g_seat[0];
        for (int i = 0; i < p->ncards; i++) { snprintf(m, sizeof(m), "%d %s %d%s", i + 1, p->cards[i].title, p->cards[i].cost, p->cards[i].bought ? " owned" : ""); A->print(m); }
        return;
    }
    if (!_stricmp(w, "buy") && n2 >= 1 && n2 <= g_nseat) { ask(&g_seat[n2 - 1], 'b', n1 - 1); A->print("Survival: buy"); return; }
    if (!_stricmp(w, "ready") && n1 >= 1 && n1 <= g_nseat) { ask(&g_seat[n1 - 1], 'n', 0); A->print("Survival: ready"); return; }
    if (!_stricmp(w, "fall") && n1 >= 1 && n1 <= g_nseat) { g_seat[n1 - 1].down = GetTickCount64(); g_seat[n1 - 1].fall_at = GetTickCount64() + 700; A->print("Survival: falls"); return; }      /* after the last heal of "safe" */
    if (!_stricmp(w, "points")) { g_pool += n1; A->print("Survival: points added"); return; }
    if (!_stricmp(w, "players") && n1 > 0) {                /* before the match: room for so many in team 1 */
        int most = n1 > SEATS ? SEATS : n1;
        snprintf(m, sizeof(m), "fh_teamsize 1 %d", most < 4 ? 4 : most);
        A->command(m);
        snprintf(m, sizeof(m), "Survival: room for %d players in team 1 from the next match on. Everybody chooses team 1.", most < 4 ? 4 : most);
        A->print(m);
        return;
    }
    if (!_stricmp(w, "players")) {
        for (int i = 0; i < g_nseat; i++) { struct seat *p = &g_seat[i]; snprintf(m, sizeof(m), "%d %.47s: %d points%s%s%s", i + 1, p->name, g_pool, p->down ? ", down" : "", p->gone ? ", left" : "", p->ready ? ", ready" : ""); A->print(m); }
        return;
    }
    if (a && !_stricmp(a, "stop")) { InterlockedExchange(&g_state, ST_OFF); A->keep_round(0); A->lock_feats(0); A->print("Survival: stopped"); return; }
    static const char *names[] = { "off", "starting", "wave", "shop", "over" };
    snprintf(m, sizeof(m), "Survival: %s, wave %d, %d points, enemies %d/%d (best wave %d)",
             names[g_state ? g_state : V.state], g_state ? g_wave : V.wave, g_state ? g_pool : V.points, g_state ? g_dead : V.dead, g_state ? g_spawned : V.spawned, g_best_wave);
    A->print(m);
}

__declspec(dllexport) int fhu_mod_init(const fhu_api *api) {
    A = api;
    if (api->version < 10 || api->size < sizeof(fhu_api)) return 1;                            /* hud_text */
    g_seed = (unsigned)GetTickCount64();
    char best[16];
    if (api->save_get("survival", "best_wave", best, sizeof(best))) g_best_wave = atoi(best);
    if (api->save_get("survival", "marker", best, sizeof(best))) g_marker = atoi(best);
    api->add_gamemode("survival", "Waves of enemies, challenges for points, a shop between waves");
    api->add_command("fh_survival", "Survival game mode: players 8 (room for 8 in team 1) | start | stop | next (wave) | marker 1 (mark far enemies) | status", "players 8|start|stop|next|marker 1", cmd, NULL);
    api->add_hud("survival", hud, NULL);
    api->add_screen("survival", shop, NULL);
    api->on(FHU_EV_FRAME, on_frame, NULL);
    api->on(FHU_EV_KILL, on_kill, NULL);
    api->on(FHU_EV_HIT, on_hit, NULL);
    api->on(FHU_EV_SCORE, on_score, NULL);
    api->on(FHU_EV_DEATH, on_death, NULL);
    api->on(FHU_EV_PLAYER_JOIN, on_join, NULL);
    api->on(FHU_EV_GAMEMODE, on_mode, NULL);
    api->on(FHU_EV_MATCH_START, on_mode_new, NULL);
    api->on(FHU_EV_FLOW, on_flow, NULL);
    api->on(FHU_EV_ROUND_START, on_round, NULL);
    api->on(FHU_EV_ROUND_END, on_round_end, NULL);
    api->on(FHU_EV_LAN, on_lan, NULL);
    return 0;
}
