/* movetweak.c: example mod for the moves functions of the For Honor: Unchained API (version 2, sdk/fhu_api.h).
 *
 *   fh_movetweak <hero> <move> <field> <value>       change a move by name, e.g. Warden Attack_TH_Strike damage 40
 *   fh_movetweak <hero> <move> get <field>           the value in the game now and the game's own
 *   fh_movetweak <hero> <move> anim <hero2> <move2>  the move plays hero2's move's animation (hero2 in the match)
 *   fh_movetweak <hero> <move> reset                 this move back (what this mod changed)
 *   fh_movetweak <hero> <move> feint                 the attack can be feinted (API version 4)
 *   fh_movetweak <hero> <move> links                 where the move's links go (its hero in the game)
 *   fh_movetweak list <hero> [text]                  the hero's attacks (names containing text)
 *   fh_movetweak reset                               every change made by mods back
 *
 * And a game mode "heavyhitters" (fh_gamemode heavyhitters, host): every attack of the heroes in the match deals
 * 1.5x damage. Applied at round 1 and at each hero's first spawn (PLAYER_JOIN) to the moves loaded then, scaled from move_default (the game's own
 * value), so applying it again never stacks. Changes stop when the mode changes (off or another mode).
 *
 * And a game mode "feints" (version 4): every attack of the heroes in the match can be feinted (move_add_feints for
 * each hero at round 1 and at each hero's first spawn; heroes not in the match are skipped by the game).
 *
 * Shows: move_find / move_set / move_get / move_default / move_anim / move_unset / move_list / hero_at /
 * move_clear, move_add_feint(s) / move_links, a command with sub-commands, game modes driven by events. */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "fhu_api.h"

static const fhu_api *A;

static void say(const char *fmt, ...) {
    char b[400];
    va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof(b), fmt, ap); va_end(ap);
    A->print(b);
    A->log("movetweak: %s", b);
}

static int find(const char *hero, const char *move, uint64_t *id) {
    if (A->move_find(hero, move, id)) return 1;
    say("No move \"%s\" for hero \"%s\" (fh_movetweak list %s shows the attacks).", move, hero, hero);
    return 0;
}

static void cmd(const char *args, void *u) {
    (void)u;
    char a[5][64] = { { 0 } };
    int n = sscanf(args ? args : "", "%63s %63s %63s %63s %63s", a[0], a[1], a[2], a[3], a[4]);
    uint64_t id, src;
    float v, d;
    if (n <= 0) {
        say("fh_movetweak <hero> <move> <field> <value> | <hero> <move> get <field> | <hero> <move> anim <hero2> <move2> | <hero> <move> reset | <hero> <move> feint | <hero> <move> links | list <hero> [text] | reset");
    } else if (!_stricmp(a[0], "reset") && n == 1) {
        A->move_clear();
        say("Every change made by mods is back to normal.");
    } else if (!_stricmp(a[0], "list") && n >= 2) {
        static uint64_t ids[1024];
        int c = A->move_list(a[1], 1, ids, 1024), shown = 0;
        if (!c) { say("No hero \"%s\". Heroes:", a[1]); for (int i = 0; A->hero_at(i); i++) say("  %s", A->hero_at(i)); return; }
        for (int i = 0; i < c && i < 1024; i++) {
            const char *nm = A->move_name(ids[i]);
            if (n >= 3 && !strstr(nm, a[2])) continue;
            if (++shown > 60) { say("  ... (add a text to narrow it down)"); break; }
            say("  %s  (%llx)", nm, (unsigned long long)ids[i]);
        }
        say("%s: %d attack(s)%s.", a[1], c, n >= 3 ? " in total" : "");
    } else if (n >= 3 && !_stricmp(a[2], "feint")) {
        if (A->version < 4) { say("Needs a newer Unchained (mod API version 4)."); return; }
        if (!find(a[0], a[1], &id)) return;
        if (A->move_add_feint(id)) say("%s %s can be feinted now (the feint of the hero's heavy on the same side).", a[0], a[1]);
        else say("Not done: %s %s is not in the game now, is not an attack, has a feint already, or this PC joined a LAN session.", a[0], a[1]);
    } else if (n >= 3 && !_stricmp(a[2], "links")) {
        if (A->version < 4) { say("Needs a newer Unchained (mod API version 4)."); return; }
        if (!find(a[0], a[1], &id)) return;
        uint64_t t[32];
        int c = A->move_links(id, t, 32);
        if (c < 0) { say("%s %s is not in the game now (its hero must be in the match).", a[0], a[1]); return; }
        say("%s %s: %d link(s):", a[0], a[1], c);
        for (int i = 0; i < c && i < 32; i++) say("  %d -> %s", i, t[i] ? A->move_name(t[i]) : "(not a move: a recovery group or similar)");
    } else if (n >= 3 && !_stricmp(a[2], "reset")) {
        if (find(a[0], a[1], &id)) { A->move_unset(id, NULL); say("%s %s: back to normal.", a[0], a[1]); }
    } else if (n >= 4 && !_stricmp(a[2], "get")) {
        if (!find(a[0], a[1], &id)) return;
        int now = A->move_get(id, a[3], &v), def = A->move_default(id, a[3], &d);
        if (!now && !def) { say("%s: unknown field, or the move is not loaded (its hero is not in the game now).", a[3]); return; }
        say("%s %s %s: now %s, the game's own %s.", a[0], a[1], a[3], now ? (snprintf(a[4], 64, "%g", v), a[4]) : "(not loaded)",
            def ? (snprintf(a[2], 64, "%g", d), a[2]) : "(not known)");
    } else if (n >= 5 && !_stricmp(a[2], "anim")) {
        if (!find(a[0], a[1], &id) || !find(a[3], a[4], &src)) return;
        if (A->move_anim(id, src)) say("%s %s plays %s %s's animation when %s is in the match.", a[0], a[1], a[3], a[4], a[3]);
        else say("Not possible here (a PC that joined a LAN session uses the host's moves).");
    } else if (n >= 4) {
        if (!find(a[0], a[1], &id)) return;
        v = (float)atof(a[3]);
        if (A->move_set(id, a[2], v)) say("%s %s %s = %g.", a[0], a[1], a[2], v);
        else say("Not done: unknown field \"%s\" (see fh_move fields), or this PC joined a LAN session.", a[2]);
    } else {
        say("Not understood. Type fh_movetweak for the usage.");
    }
}

/* ---- game mode: heavy hitters */
static int g_applied;                       /* edits made for the current match */
static void heavy_apply(void) {
    static uint64_t ids[1024];
    int changed = 0;
    for (int h = 0; A->hero_at(h); h++) {
        int c = A->move_list(A->hero_at(h), 1, ids, 1024);
        for (int i = 0; i < c && i < 1024; i++) {
            float d, now;
            if (!A->move_get(ids[i], "damage", &now)) continue;            /* not loaded: hero not in this match */
            if (!A->move_default(ids[i], "damage", &d) || d <= 0) continue;
            if (A->move_set(ids[i], "damage", d * 1.5f)) changed++;
        }
    }
    g_applied += changed;
    A->log("movetweak: heavy hitters: %d attack(s) at 1.5x damage", changed);
}
/* ---- game mode: feints (API version 4) */
static void feints_apply(void) {
    int changed = 0;
    for (int h = 0; A->hero_at(h); h++) changed += A->move_add_feints(A->hero_at(h));   /* 0 for heroes not loaded */
    g_applied += changed;
    A->log("movetweak: feints: %d attack(s) can be feinted", changed);
}
static void on_event(const fhu_event *e, void *u) {
    (void)u;
    int heavy = !_stricmp(A->gamemode(), "heavyhitters"), feints = !_stricmp(A->gamemode(), "feints");
    /* round 1, and each hero's first spawn in a match: some modes (Hero Tactics) have no warmup, so no round
       start; a hero who joins later brings moves that were not loaded at round 1. Applying again is harmless. */
    if (((e->type == FHU_EV_ROUND_START && e->a == 1) || e->type == FHU_EV_PLAYER_JOIN) && A->is_host()) {
        if (heavy) heavy_apply();
        if (feints && A->version >= 4) feints_apply();
    }
    if (e->type == FHU_EV_GAMEMODE && g_applied) { A->move_clear(); g_applied = 0; }   /* a mode change: the old mode's changes go */
}

__declspec(dllexport) int fhu_mod_init(const fhu_api *api) {
    if (!api || api->version < 2) return 1;     /* needs the moves functions */
    A = api;
    A->add_command("fh_movetweak", "Change a hero's move by name (damage, speed, animation, ...)", "hero move field value", cmd, NULL);
    A->add_gamemode("heavyhitters", "Every attack deals 1.5x damage");
    if (api->version >= 4) A->add_gamemode("feints", "Every attack can be feinted");
    A->on(FHU_EV_ROUND_START, on_event, NULL);
    A->on(FHU_EV_PLAYER_JOIN, on_event, NULL);
    A->on(FHU_EV_GAMEMODE, on_event, NULL);
    return 0;
}
