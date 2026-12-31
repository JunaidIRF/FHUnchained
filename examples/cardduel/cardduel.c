/* cardduel.c: "Card duel" game mode for For Honor: Unchained, built only on the modding API
 * (sdk/fhu_api.h). Also the example mod: events, a game mode, a screen, LAN messages, commands.
 *
 * Rules (host: fh_gamemode cardduel, then a Duel with ROUNDS TO WIN = Best of 9):
 *   - The loser of a round picks 1 of 5 random modifier cards while the winner stays standing;
 *     the next round waits for the pick.
 *   - Drawback cards go to the picker's opponent, the others (Offensive, Defensive, Buff,
 *     Special) to the picker.
 *   - Picking a modifier that player already has raises it a level (I, II, III); cards that would
 *     go past III aren't dealt.
 *   - A draw: nobody picks. The round that ends the match: nobody picks.
 *   - Bots pick at random (on the host). If a player doesn't pick in 60 s, the host picks at random.
 *
 * Who does what: the host decides (hold, apply, release); the picker's PC shows the cards and sends
 * its pick to the host ("pick <team> <id>"); the host tells every PC the new levels
 * ("lvl <team> <id> <level>"), so every PC deals cards the same way. */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "fhu_api.h"

static const fhu_api *A;
#define CHAN "cardduel"
#define MAXMOD 128

static int g_lvl[5][MAXMOD];                /* [team][modifier index] = level given so far (0-3) */

/* the round's pick */
static int g_pick_team;                     /* team that picks now, 0 = nobody */
static int g_win_team;
static ULONGLONG g_pick_since;
static int g_pick_local;                    /* this PC shows the cards */

/* the cards (made on the main thread before the screen opens; read by the draw function) */
struct card { int mod; uint64_t id; char title[64], sub[64], desc[400]; int drawback; };
static struct card g_cards[5];
static int g_ncards;
static volatile LONG g_chosen = -1;         /* set by the screen (render thread) */
static volatile LONG g_screen_wanted;

static int active(void) { return !strcmp(A->gamemode(), "cardduel"); }

static int mod_index(uint64_t id) {
    fhu_modifier m;
    int n = A->modifier_count();
    for (int i = 0; i < n && i < MAXMOD; i++) if (A->modifier_get(i, &m) && m.id == id) return i;
    return -1;
}
static int is_drawback(const fhu_modifier *m) { return m->category && !_stricmp(m->category, "Drawback"); }
/* the team a card goes to when `picker` picks it */
static int target_team(const fhu_modifier *m, int picker) { return is_drawback(m) ? (picker == 1 ? 2 : 1) : picker; }

static unsigned g_seed;
static unsigned rnd(void) { g_seed = g_seed * 1103515245u + 12345u; return g_seed >> 8; }

static void deal(int picker) {
    fhu_modifier m;
    int n = A->modifier_count(), idx[MAXMOD], k = 0;
    for (int i = 0; i < n && i < MAXMOD; i++)
        if (A->modifier_get(i, &m) && g_lvl[target_team(&m, picker)][i] < 3) idx[k++] = i;
    g_seed ^= (unsigned)GetTickCount64();
    g_ncards = 0;
    for (int i = 0; i < k && g_ncards < 5; i++) {
        int j = i + (int)(rnd() % (unsigned)(k - i));
        int t = idx[i]; idx[i] = idx[j]; idx[j] = t;
        A->modifier_get(idx[i], &m);
        struct card *c = &g_cards[g_ncards++];
        int next = g_lvl[target_team(&m, picker)][idx[i]] + 1;
        static const char *roman[] = { "", "I", "II", "III" };
        c->mod = idx[i];
        c->id = m.id;
        c->drawback = is_drawback(&m);
        snprintf(c->title, sizeof(c->title), "%s", m.title);
        snprintf(c->sub, sizeof(c->sub), "%s %s", m.category, roman[next]);
        snprintf(c->desc, sizeof(c->desc), "%s", m.desc ? m.desc : "");
    }
}

/* host: give the picked card, tell everyone, let the round go on */
static void host_apply(int picker, uint64_t id) {
    int mi = mod_index(id);
    fhu_modifier m;
    if (mi < 0 || !A->modifier_get(mi, &m)) { A->log("cardduel: unknown pick %llu", (unsigned long long)id); A->hold_round(0); g_pick_team = 0; return; }
    int tt = target_team(&m, picker), lv = g_lvl[tt][mi] + 1;
    if (lv > 3) lv = 3;
    char who[8], msg[200];
    snprintf(who, sizeof(who), "team%d", tt);
    A->give_modifier(who, id, lv, msg, sizeof(msg));
    g_lvl[tt][mi] = lv;
    char out[80];
    int k = snprintf(out, sizeof(out), "lvl %d %llu %d", tt, (unsigned long long)id, lv);
    A->lan_send(CHAN, out, k);
    A->log("cardduel: team %d picked %s -> team %d level %d (%s)", picker, m.title, tt, lv, msg);
    A->hold_round(0);
    g_pick_team = 0;
}

static void host_random_pick(int picker) {
    deal(picker);
    if (g_ncards <= 0) { A->hold_round(0); g_pick_team = 0; return; }
    host_apply(picker, g_cards[rnd() % (unsigned)g_ncards].id);
}

/* ---- the screen (render thread) ------------------------------------------------------------- */
static void draw(const fhu_ui *ui, void *user) {
    (void)user;
    ui->begin(0.55f, 1);
    ui->title("Choose a card", 1);
    const float cw = 300, ch = 470, gap = 24;
    int n = g_ncards;
    float total = n * cw + (n > 0 ? n - 1 : 0) * gap, x0 = (1920 - total) * 0.5f;
    int picked = -1;
    for (int i = 0; i < n; i++)
        if (ui->card(x0 + i * (cw + gap), 300, cw, ch, g_cards[i].id, g_cards[i].title, g_cards[i].sub, g_cards[i].desc,
                     g_cards[i].drawback, i + 1)) picked = i;
    for (int i = 0; i < n && i < 5; i++) if (ui->key(FHU_KEY_1 + i)) { picked = i; A->ui_sound(1); }   /* a click plays itself */
    static const fhu_legend keys[] = { { FHU_KEY_ENTER, "Choose" } };
    if (ui->footer("Buffs go to you, drawbacks go to your opponent.", keys, 1) == 0 && n > 0)
        picked = ui->focused();
    ui->end();
    if (picked >= 0 && picked < n) {
        InterlockedExchange(&g_chosen, picked);
        ui->close();
    }
}

/* ---- events (main thread) ------------------------------------------------------------------- */
static void show_cards(int picker) {
    deal(picker);
    InterlockedExchange(&g_chosen, -1);
    g_pick_local = 1;
    InterlockedExchange(&g_screen_wanted, 1);
    A->open_screen("cardduel");
}

static void on_round_end(const fhu_event *e, void *u) {
    (void)u;
    if (!active()) return;
    int w = e->a;
    g_pick_team = 0; g_pick_local = 0;
    InterlockedExchange(&g_screen_wanted, 0);
    if (w != 1 && w != 2) { A->log("cardduel: round %d: draw or not a duel, no pick", e->b); return; }
    if (e->c) { A->log("cardduel: round %d ended the match, no pick", e->b); return; }
    int loser = w == 1 ? 2 : 1;
    g_win_team = w;
    g_pick_team = loser;
    g_pick_since = GetTickCount64();
    fhu_player p[24];
    int n = A->players(p, 24), human = 0, local = 0;
    for (int i = 0; i < n && i < 24; i++)
        if (p[i].team == loser && !p[i].is_bot) { human = 1; if (p[i].is_local) local = 1; }
    if (A->is_host()) {
        A->hold_round(1);
        if (!human) { host_random_pick(loser); return; }     /* a bot lost */
    }
    if (local) show_cards(loser);
    A->log("cardduel: round %d won by team %d, team %d picks (%s)", e->b, w, loser, local ? "here" : human ? "another PC" : "bot");
}

static void on_frame(const fhu_event *e, void *u) {
    (void)e; (void)u;
    if (!g_pick_team) return;
    LONG c = InterlockedExchange(&g_chosen, -1);
    if (c >= 0 && c < g_ncards && g_pick_local) {
        InterlockedExchange(&g_screen_wanted, 0);
        g_pick_local = 0;
        if (A->is_host()) host_apply(g_pick_team, g_cards[c].id);
        else {
            char out[80];
            int k = snprintf(out, sizeof(out), "pick %d %llu", g_pick_team, (unsigned long long)g_cards[c].id);
            A->lan_send(CHAN, out, k);
        }
        return;
    }
    if (g_screen_wanted && !A->screen()[0]) A->open_screen("cardduel");    /* closed some other way: the pick is due */
    if (A->is_host() && GetTickCount64() - g_pick_since > 60000) {
        A->log("cardduel: no pick in 60 s, picking at random");
        InterlockedExchange(&g_screen_wanted, 0);
        if (g_pick_local) A->close_screen();
        g_pick_local = 0;
        host_random_pick(g_pick_team);
    }
}

static void on_lan(const fhu_event *e, void *u) {
    (void)u;
    if (strcmp(e->s, CHAN) || e->len <= 0 || e->len >= 120) return;
    char t[128];
    memcpy(t, e->data, e->len);
    t[e->len] = 0;
    int team, lv;
    unsigned long long id;
    if (sscanf(t, "pick %d %llu", &team, &id) == 2) {               /* to the host */
        if (A->is_host() && team == g_pick_team) host_apply(team, (uint64_t)id);
    } else if (sscanf(t, "lvl %d %llu %d", &team, &id, &lv) == 3) {  /* from the host */
        int mi = mod_index((uint64_t)id);
        if (e->a && mi >= 0 && team >= 1 && team <= 4 && lv >= 0 && lv <= 3) g_lvl[team][mi] = lv;
        if (e->a && g_pick_local) { InterlockedExchange(&g_screen_wanted, 0); g_pick_local = 0; A->close_screen(); }
        if (e->a) g_pick_team = 0;
    }
}

static void on_match_start(const fhu_event *e, void *u) {
    (void)e; (void)u;
    memset(g_lvl, 0, sizeof(g_lvl));
    g_pick_team = 0; g_pick_local = 0;
    InterlockedExchange(&g_screen_wanted, 0);
}

static void on_round_start(const fhu_event *e, void *u) {
    (void)u;
    if (!active() || e->a != 1 || !A->is_host()) return;
    int rtw = A->rounds_to_win();
    if (rtw && rtw != 5) {
        char m[200];
        snprintf(m, sizeof(m), "Card duel: ROUNDS TO WIN is first to %d. For best of 9 set it to \"Best of 9 rounds\" in the match options.", rtw);
        A->print(m);
        A->log("cardduel: %s", m);
    }
}

static void on_gamemode(const fhu_event *e, void *u) {
    (void)u;
    A->log("cardduel: game mode is now %s", e->s[0] ? e->s : "normal");
}

/* fh_cardduel: state; fh_cardduel preview: show the cards screen (nothing is applied) */
static int g_preview;
static void cmd(const char *args, void *u) {
    (void)u;
    if (!_strnicmp(args, "preview", 7)) {
        deal(1);
        g_preview = 1;
        A->open_screen("cardduel");
        A->print("Card duel: preview of the cards screen (the pick does nothing).");
        return;
    }
    char m[700];
    int k = snprintf(m, sizeof(m), "Card duel is %s. Picks this match:", active() ? "on" : "off (fh_gamemode cardduel)");
    fhu_modifier mm;
    int any = 0, n = A->modifier_count();
    for (int t = 1; t <= 2; t++)
        for (int i = 0; i < n && i < MAXMOD && k < (int)sizeof(m) - 80; i++)
            if (g_lvl[t][i] && A->modifier_get(i, &mm)) { k += snprintf(m + k, sizeof(m) - k, "\n  team %d: %s level %d", t, mm.title, g_lvl[t][i]); any = 1; }
    if (!any) snprintf(m + k, sizeof(m) - k, " none.");
    A->print(m);
}

static void on_frame_preview(const fhu_event *e, void *u) {
    (void)e; (void)u;
    if (!g_preview) return;
    if (InterlockedExchange(&g_chosen, -1) >= 0 || !A->screen()[0]) g_preview = 0;
}

__declspec(dllexport) int fhu_mod_init(const fhu_api *api) {
    if (!api || api->version < 1) return 1;
    A = api;
    g_seed = (unsigned)GetTickCount64();
    A->add_gamemode("cardduel", "Duel where the round's loser picks a modifier card (use ROUNDS TO WIN: Best of 9)");
    A->add_screen("cardduel", draw, NULL);
    A->add_command("fh_cardduel", "Card duel: picks so far; fh_cardduel preview shows the cards screen", "preview", cmd, NULL);
    A->on(FHU_EV_MATCH_START, on_match_start, NULL);
    A->on(FHU_EV_ROUND_START, on_round_start, NULL);
    A->on(FHU_EV_ROUND_END, on_round_end, NULL);
    A->on(FHU_EV_FRAME, on_frame, NULL);
    A->on(FHU_EV_FRAME, on_frame_preview, NULL);
    A->on(FHU_EV_LAN, on_lan, NULL);
    A->on(FHU_EV_GAMEMODE, on_gamemode, NULL);
    A->log("cardduel: loaded (API %u)", api->version);
    return 0;
}
