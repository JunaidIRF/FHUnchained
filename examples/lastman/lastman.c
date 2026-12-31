/* lastman.c: "Last man standing" for For Honor: Unchained, built only on the modding API (sdk/fhu_api.h, version 9).
 *
 * Everyone against everyone with as many fighters as the match has, not only the game's own 1v1v1:
 *   - free_for_all: teammates are enemies too, for players and bots.
 *   - keep_round(-1): no team wins the round while two or more are up. When one is left, the game's own rule is back and ends the round.
 *   - with more than 8 fighters everybody is sent to another place of the map at the start of a round (start_places, teleport): so many don't fit at the teams' own places.
 *   - how far the nearest of the last three is, when none is close; with fh_lastman marker 1 they are marked too (marker).
 *   - a round has a time, 8 minutes (fh_lastman time <minutes>). When it is over everybody who is still up bleeds, slowly, until he falls (the arcade's modifier "Bleeds to death"): so every round has an end.
 *   - the game's own bar at the top says how many are left (hud_text), has the wins as scores (hud_score) and shows only those who still stand (hud_side).
 *   - the wins are counted for each fighter; the game's own score still counts teams.
 *   - on LAN the host sends the others what the HUD shows (struct tell); kills and wins every PC counts itself.
 * The host runs it: fh_gamemode lastman, then a match without respawns (Elimination), e.g. fh_teamsize 1 4, fh_teamsize 2 4 for eight fighters. */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "fhu_api.h"

static const fhu_api *A;
enum { ST_OFF, ST_WAIT, ST_FIGHT, ST_WON };
static volatile LONG g_state;
static ULONGLONG g_t0, g_next;
static int g_alive, g_total, g_kills;
static char g_winner[48];
static struct { char name[48]; int wins; } g_wins[64];
static int g_nwins;
static int g_marker;                          /* fh_lastman marker 1, kept */
static ULONGLONG g_start;                     /* when the round began */
static unsigned g_seed;
static unsigned rnd(void) { g_seed = g_seed * 1103515245u + 12345u; return g_seed >> 8; }
static int active(void) { return !strcmp(A->gamemode(), "lastman"); }

static int wins_of(const char *n, int add) {
    for (int i = 0; i < g_nwins; i++) if (!strcmp(g_wins[i].name, n)) return g_wins[i].wins += add;
    if (!add || g_nwins >= 64) return 0;
    snprintf(g_wins[g_nwins].name, 48, "%s", n);
    return g_wins[g_nwins++].wins = add;
}
/* everybody somewhere else: one start place each while there are enough, then 3 m beside one that is taken. Who comes later (bots load one after the other) gets the next one */
static char g_sent[64][48];
static int g_nsent, g_spread;                 /* spread: this round they are sent */
#define ROOM 8
static int sent(const char *n) { for (int i = 0; i < g_nsent; i++) if (!strcmp(g_sent[i], n)) return 1; return 0; }
static void spread(const fhu_player *p, int n) {
    static float at[128][3];
    static int k, order[128];
    if (!g_nsent) k = A->start_places(at[0], 128);
    if (k > 128) k = 128;
    if (k < 1) return;
    for (int i = 0; i < k && !g_nsent; i++) order[i] = i;
    for (int i = 0; i < k && !g_nsent; i++) { int j = i + (int)(rnd() % (unsigned)(k - i)), t = order[i]; order[i] = order[j]; order[j] = t; }
    int was = g_nsent;
    for (int i = 0; i < n && g_nsent < 64; i++) {
        fhu_player_info o = { sizeof(o) };
        if (sent(p[i].name) || !A->player_info(p[i].name, &o) || !o.alive) continue;
        const float *a = at[order[g_nsent % k]];
        A->teleport(p[i].name, a[0] + 3.0f * (g_nsent / k), a[1], a[2] + 0.2f);
        snprintf(g_sent[g_nsent++], sizeof(g_sent[0]), "%s", p[i].name);
        A->log("lastman: %s to %.0f %.0f %.0f", p[i].name, a[0], a[1], a[2]);
    }
    if (g_nsent > was) A->log("lastman: %d fighters on %d places", g_nsent, k);
}
#define BLEED 5441386672ULL                    /* the arcade's "Bleeds to death" */
static int g_minutes = 8, g_seconds, g_bleeding;       /* the time of a round; what is left of it */
static ULONGLONG g_end;
static void bleed(int on) {
    char m[160] = "";
    if (on == g_bleeding) return;
    g_bleeding = on;
    A->give_modifier("all", BLEED, on ? 2 : 0, m, sizeof(m));      /* the middle strength: about a minute and a half (1: four, 3: one) */
    A->log("lastman: %s %s", on ? "the time is over, everybody bleeds:" : "nobody bleeds:", m);
}
static void begin(void) {                      /* a round is about to begin */
    if (!active() || !A->is_host()) return;
    A->free_for_all(1);
    A->keep_round(-1);
    bleed(0);
    g_seconds = g_minutes * 60;
    g_t0 = GetTickCount64();
    g_total = g_alive = g_kills = g_nsent = 0;
    g_winner[0] = 0;
    InterlockedExchange(&g_state, ST_WAIT);
}
struct tell { int32_t state, alive, total, seconds; char winner[48]; };
static ULONGLONG g_told;                       /* a joined PC: when the host's last one came */
static void tell(ULONGLONG now) {              /* five times a second: a lost one doesn't matter */
    static ULONGLONG next;
    struct tell t = { g_state, g_alive, g_total, g_seconds, "" };
    if (now < next) return;
    next = now + 200;
    memcpy(t.winner, g_winner, sizeof(t.winner));
    A->lan_send("lastman", &t, sizeof(t));
}
static void on_lan(const fhu_event *e, void *u) {
    (void)u;
    struct tell t;
    if (A->is_host() || e->a != 1 || strcmp(e->s, "lastman") || e->len != (int)sizeof(t)) return;     /* only from the host */
    memcpy(&t, e->data, sizeof(t));
    t.winner[sizeof(t.winner) - 1] = 0;
    if (t.state < ST_OFF || t.state > ST_WON) return;
    if (t.state == ST_WAIT && g_state != ST_WAIT) g_kills = 0;                                        /* a new round */
    if (t.state == ST_WON && g_state != ST_WON && t.winner[0]) wins_of(t.winner, 1);
    g_alive = t.alive; g_total = t.total; g_seconds = t.seconds; g_told = GetTickCount64();
    memcpy(g_winner, t.winner, sizeof(g_winner));
    InterlockedExchange(&g_state, t.state);
}
static void on_frame(const fhu_event *e, void *u) {
    (void)e; (void)u;
    ULONGLONG now = GetTickCount64();
    if (!A->is_host()) { if (g_state != ST_OFF && now - g_told > 6000) InterlockedExchange(&g_state, ST_OFF); return; }
    static ULONGLONG before;
    if (!A->in_match()) g_end += now - before;       /* paused by the menu (a match without other PCs): the time stands still too */
    before = now;
    if (g_state != ST_OFF) tell(now);
    if ((g_state != ST_WAIT && g_state != ST_FIGHT) || !A->in_match() || now < g_next) return;
    g_next = now + 200;
    fhu_player p[64];
    int n = A->players(p, 64), up = 0, last = -1;
    if (n > 64) n = 64;
    for (int i = 0; i < n; i++) {
        fhu_player_info o = { sizeof(o) };
        if (A->player_info(p[i].name, &o) && o.alive) { up++; last = i; }
    }
    if (g_state == ST_WAIT) {                  /* until all are in: nobody new for 2 seconds */
        if (up != g_total) { g_total = up; g_t0 = now; return; }
        if (up < 2 || now - g_t0 < 2000 || !A->fighting()) return;
        g_start = now;
        g_spread = n > ROOM;
        if (g_spread) spread(p, n);
        g_alive = up;
        g_end = now + (ULONGLONG)g_minutes * 60000;
        g_next = now + 3000;
        InterlockedExchange(&g_state, ST_FIGHT);
        A->log("lastman: round starts, %d fighters", up);
        return;
    }
    if (g_spread && now - g_start < 30000) spread(p, n);   /* late ones */
    if (up > g_total) g_total = up;
    g_alive = up;
    g_seconds = g_end > now ? (int)((g_end - now + 999) / 1000) : 0;
    if (up > 1 && !g_seconds) bleed(1);
    if (up > 1) return;
    if (up == 1) {
        snprintf(g_winner, sizeof(g_winner), "%s", p[last].name);
        wins_of(g_winner, 1);
    }
    A->log("lastman: %s is the last one", up ? g_winner : "nobody");
    A->keep_round(0);                          /* the game's own rule ends the round now */
    InterlockedExchange(&g_state, ST_WON);
}
static void on_kill(const fhu_event *e, void *u) {
    (void)u;
    const fhu_pair *p = (const fhu_pair *)e->data;
    if (g_state == ST_FIGHT && p && !strcmp(p->who, A->local_name())) g_kills++;
}
static void on_match(const fhu_event *e, void *u) { (void)e; (void)u; g_nwins = 0; g_bleeding = 0; InterlockedExchange(&g_state, ST_OFF); begin(); }
static void on_round(const fhu_event *e, void *u) { (void)e; (void)u; begin(); }
static void on_flow(const fhu_event *e, void *u) { (void)u; if (!strcmp(e->s, "ExitSession") || !strcmp(e->s, "QuitToMainMenu")) InterlockedExchange(&g_state, ST_OFF); }
static void on_mode(const fhu_event *e, void *u) {
    (void)e; (void)u;
    if (!active() && InterlockedExchange(&g_state, ST_OFF) != ST_OFF) { bleed(0); A->keep_round(0); A->free_for_all(0); }
}
/* the bar at the top (the game's own HUD): how many are left instead of the timer, your wins and the best of the others' as the scores */
static void top_bar(LONG st) {
    static char was[64];
    char t[64] = "";
    if (st != ST_OFF && A->in_match()) {
        int best = 0;
        for (int i = 0; i < g_nwins; i++) if (strcmp(g_wins[i].name, A->local_name()) && g_wins[i].wins > best) best = g_wins[i].wins;
        if (st == ST_FIGHT) snprintf(t, sizeof(t), "%d LEFT", g_alive);
        A->hud_score(0, wins_of(A->local_name(), 0)); A->hud_score(1, best);
        static ULONGLONG next;                 /* there is room for four portraits: only those who still stand */
        ULONGLONG now = GetTickCount64();
        if (now >= next) {
            static fhu_player p[64];
            int n = A->players(p, 64);
            next = now + 500;
            for (int i = 0; i < n && i < 64; i++) {
                fhu_player_info o = { sizeof(o) };
                if (!p[i].is_local && A->player_info(p[i].name, &o)) A->hud_side(p[i].name, o.alive || st != ST_FIGHT ? 2 : -1);
            }
        }
    }
    if (strcmp(was, t)) { A->hud_text(FHU_HUD_TIMER, t); strcpy(was, t); }
}
static void hud(const fhu_ui *ui, void *u) {
    (void)u;
    LONG st = g_state;
    top_bar(st);
    if (st == ST_OFF || !A->in_match()) return;
    char t[96];
    float y = FHU_OBJ_Y;
    if (st == ST_WON && g_winner[0]) snprintf(t, sizeof(t), "%s wins", g_winner);
    else snprintf(t, sizeof(t), "Last man standing");
    ui->objective_title(FHU_OBJ_X, y, t);
    y += 62;
    int nearest = 0;
    fhu_player_info me = { sizeof(me) };
    if (st == ST_FIGHT && g_alive <= 3 && A->player_info(A->local_name(), &me)) {      /* where the last ones are */
        static fhu_player pl[64];
        static ULONGLONG at;
        static int n;
        ULONGLONG now = GetTickCount64();
        if (now - at > 500) { at = now; n = A->players(pl, 64); if (n > 64) n = 64; }
        for (int i = 0; i < n; i++) {
            fhu_player_info o = { sizeof(o) };
            if (pl[i].is_local || !A->player_info(pl[i].name, &o) || !o.alive) continue;
            float dx = o.x - me.x, dy = o.y - me.y, dz = o.z - me.z, d2 = dx * dx + dy * dy + dz * dz;
            int d = 1;
            while ((float)(d + 1) * (float)(d + 1) <= d2) d++;
            if (!nearest || d < nearest) nearest = d;
            if (g_marker && d >= 12) ui->marker(o.x, o.y, o.z + 2.6f, NULL, 0xFFFFE9D0);
        }
    }
    if (st == ST_FIGHT) {
        if (g_seconds) snprintf(t, sizeof(t), "Time %d:%02d", g_seconds / 60, g_seconds % 60); else snprintf(t, sizeof(t), "Everybody bleeds");
        y += ui->objective(FHU_OBJ_X, y, 460, t, g_seconds ? 0 : 2) + 4;
    }
    snprintf(t, sizeof(t), "Kills %d   Wins %d", g_kills, wins_of(A->local_name(), 0));
    ui->text(FHU_OBJ_X + 8, y + 6, FHU_FONT_DESC, t, 1.0f, 0);
    if (nearest >= 12) { snprintf(t, sizeof(t), "Nearest fighter %d m", nearest); ui->text(FHU_OBJ_X + 8, y + 42, FHU_FONT_SMALL, t, 0.7f, 0); }
}
static void cmd(const char *a, void *u) {
    (void)u;
    if (a && !_strnicmp(a, "marker ", 7)) {
        g_marker = atoi(a + 7) != 0; A->save_set("lastman", "marker", g_marker ? "1" : "0");
        A->print(g_marker ? "Last man standing: the last ones are marked when they are far away (saved)" : "Last man standing: no marks (saved)");
        return;
    }
    static const char *names[] = { "off", "waiting", "fight", "won" };
    char m[160];
    int v = 0;
    if (a && sscanf(a, "time %d", &v) == 1 && v >= 1 && v <= 120) {        /* this session only; the running round too */
        if (g_state == ST_FIGHT && !g_bleeding) g_end += (ULONGLONG)((v - g_minutes) * 60000LL);
        g_minutes = v;
        snprintf(m, sizeof(m), "Last man standing: a round has %d minutes, then everybody bleeds", v); A->print(m);
        return;
    }
    snprintf(m, sizeof(m), "Last man standing: %s, %d of %d left, %d:%02d%s%s", names[g_state], g_alive, g_total, g_seconds / 60, g_seconds % 60, g_winner[0] ? ", winner " : "", g_winner);
    A->print(m);
}
__declspec(dllexport) int fhu_mod_init(const fhu_api *api) {
    A = api;
    if (api->version < 10 || api->size < sizeof(fhu_api)) return 1;
    g_seed = (unsigned)GetTickCount64();
    api->add_gamemode("lastman", "Everyone against everyone, the last one standing wins the round");
    api->add_command("fh_lastman", "Last man standing: status; time <minutes> of a round; marker 1 = mark the last ones", "time 10|marker 1", cmd, NULL);
    char v[8];
    if (api->save_get("lastman", "marker", v, sizeof(v))) g_marker = atoi(v);
    api->add_hud("lastman", hud, NULL);
    api->on(FHU_EV_FRAME, on_frame, NULL);
    api->on(FHU_EV_KILL, on_kill, NULL);
    api->on(FHU_EV_MATCH_START, on_match, NULL);
    api->on(FHU_EV_ROUND_START, on_round, NULL);
    api->on(FHU_EV_GAMEMODE, on_mode, NULL);
    api->on(FHU_EV_FLOW, on_flow, NULL);
    api->on(FHU_EV_LAN, on_lan, NULL);
    return 0;
}
