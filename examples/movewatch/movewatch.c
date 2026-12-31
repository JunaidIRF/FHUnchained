/* movewatch.c: example mod for API version 3 (sdk/fhu_api.h): which move each hero is doing.
 *   - FHU_EV_MOVE: every time a hero starts a move, the mod writes it to fh_console.log (and counts moves);
 *   - fh_movewatch: prints each player's current move now (api->player_move) and how many moves they did;
 *   - fh_movewatch 1 / 0: also print every move in the game console (off by default: it is a lot).
 * Shows: FHU_EV_MOVE with its 8-byte move id, move_name / move_hero, player_move, players. */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "fhu_api.h"

static const fhu_api *A;
static int g_print;
static struct { char name[48]; int count; } g_seen[24];
static int g_nseen;

static void on_move(const fhu_event *e, void *u) {
    (void)u;
    uint64_t id = 0;
    if (e->len >= 8) memcpy(&id, e->data, 8);
    int i = 0;
    while (i < g_nseen && strcmp(g_seen[i].name, e->s)) i++;
    if (i == g_nseen && g_nseen < 24) { snprintf(g_seen[g_nseen].name, sizeof(g_seen[0].name), "%s", e->s); g_seen[g_nseen++].count = 0; }
    if (i < 24) g_seen[i].count++;
    const char *hero = A->move_hero(id), *nm = A->move_name(id);
    A->log("movewatch: %s (team %d, %s) -> %s %s (%llx) at %u", e->s, e->a, e->b == 2 ? "bot" : "player", hero, nm, (unsigned long long)id, e->sim_ms);
    if (g_print) {
        char m[200];
        snprintf(m, sizeof(m), "%.47s: %.40s %.80s", e->s, hero, *nm ? nm : "?");
        A->print(m);
    }
}
static void on_match(const fhu_event *e, void *u) { (void)e; (void)u; g_nseen = 0; }

static void cmd(const char *args, void *u) {
    (void)u;
    char w[8] = "";
    sscanf(args ? args : "", "%7s", w);
    int on = !strcmp(w, "1") || !_stricmp(w, "on");
    if (on || !strcmp(w, "0") || !_stricmp(w, "off")) {
        g_print = on;
        A->print(g_print ? "movewatch: every move is printed here" : "movewatch: moves only go to fh_console.log");
        return;
    }
    fhu_player p[24];
    int n = A->players(p, 24);
    if (!n) { A->print("movewatch: no heroes seen in this match"); return; }
    for (int i = 0; i < n && i < 24; i++) {
        uint64_t id = A->player_move(p[i].name);
        int cnt = 0;
        for (int j = 0; j < g_nseen; j++) if (!strcmp(g_seen[j].name, p[i].name)) cnt = g_seen[j].count;
        char m[300];
        snprintf(m, sizeof(m), "%.47s (team %d%s): %.40s %.80s, %d move(s) so far", p[i].name, p[i].team, p[i].is_bot ? ", bot" : "",
                 id ? A->move_hero(id) : "", id ? A->move_name(id) : "(nothing yet)", cnt);
        A->print(m);
    }
}

__declspec(dllexport) int fhu_mod_init(const fhu_api *api) {
    if (!api || api->version < 3) return 1;
    A = api;
    A->on(FHU_EV_MOVE, on_move, NULL);
    A->on(FHU_EV_MATCH_START, on_match, NULL);
    A->add_command("fh_movewatch", "Which move each hero is doing (1 = print every move)", "1|0", cmd, NULL);
    return 0;
}
