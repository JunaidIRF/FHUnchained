/* test_survival_lan.c: examples/survival on two PCs. The mod is linked in twice (host and joined PC, see run_tests.bat) with a small made-up game around it;
 * every third LAN message gets lost. Checks what the joined PC shows, that its shop buys for the right player exactly once, and that the run ends for both. */
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "../../sdk/fhu_api.h"
int init_host(const fhu_api *a); int init_join(const fhu_api *a);

static ULONGLONG now = 100000;
ULONGLONG WINAPI fake_ticks(void) { return now; }
void *__imp_fake_ticks = (void *)fake_ticks;
static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAILED: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int cur;                                    /* the PC whose code runs: 0 host, 1 joined */
struct man { char name[48]; int team, bot, alive; uint64_t feat[4]; };
static struct man men[64] = { { "Host", 1, 0, 1, { 0 } }, { "Friend", 1, 0, 1, { 0 } }, { "[BOT]Enemy 1", 2, 1, 1, { 0 } } };
static int nmen = 3, gives[2], mods_given[2];
static struct man *man(const char *n) { for (int i = 0; i < nmen; i++) if (!strcmp(men[i].name, n)) return &men[i]; return NULL; }
static struct { int type; fhu_event_fn fn; void *u; } on[2][40]; static int non[2];
static fhu_screen_fn hud[2], shop[2]; static fhu_command_fn cmd[2]; static char scr[2][32], printed[2][400];
static struct { char ch[48]; uint8_t d[600]; int len, to; } q[256]; static int nq, sent, biggest;

static void m_log(const char *f, ...) { (void)f; }
static void m_print(const char *t) { snprintf(printed[cur], sizeof(printed[cur]), "%s", t); }
static int m_cmd(const char *n, const char *h, const char *a, fhu_command_fn f, void *u) { (void)n; (void)h; (void)a; (void)u; cmd[cur] = f; return 1; }
static int m_on(int t, fhu_event_fn f, void *u) { on[cur][non[cur]].type = t; on[cur][non[cur]].fn = f; on[cur][non[cur]++].u = u; return 1; }
static int m_host(void) { return cur == 0; }
static int m_one(void) { return 1; }
static const char *m_name(void) { return cur ? "Friend" : "Host"; }
static int m_players(fhu_player *o, int max) {
    for (int i = 0; i < nmen && i < max; i++) { memset(&o[i], 0, sizeof(o[i])); strcpy(o[i].name, men[i].name); o[i].team = men[i].team; o[i].is_bot = men[i].bot; o[i].is_local = !strcmp(men[i].name, m_name()); }
    return nmen;
}
static int m_info(const char *n, fhu_player_info *o) { struct man *m = man(n); if (!m) return 0; o->alive = m->alive; o->health = o->max_health = 100; o->x = m->team * 20.0f; o->y = o->z = 0; return 1; }
static int m_feat(const char *n, int s, fhu_feat *o) { struct man *m = man(n); if (!m || !m->feat[s - 1]) return 0; memset(o, 0, sizeof(*o)); o->id = m->feat[s - 1]; return 1; }
static int m_give(const char *n, uint64_t id, int s) { struct man *m = man(n); if (cur || !m) return 0; m->feat[s - 1] = id; gives[!strcmp(n, "Friend")]++; return 1; }
static int m_mod(const char *t, uint64_t id, int l, char *m, int n) { (void)id; (void)m; (void)n; if (cur) return 0; if (l) mods_given[0] += !strcmp(t, "Host"), mods_given[1] += !strcmp(t, "Friend"); return 1; }
static int m_getfeat(int i, fhu_feat *o) { if (i >= 60) return 0; memset(o, 0, sizeof(*o)); o->id = 500 + i; o->slot = 1; snprintf(o->name, 64, "Feat %d", i); return 1; }
static int m_find(const char *n, fhu_feat *o) { unsigned h = 0; while (*n) h = h * 31 + (unsigned char)*n++; return m_getfeat((int)(h % 60), o); }
static int m_text(uint64_t id, char *o, int n) { snprintf(o, n, "text %d", (int)id); return 1; }
static int m_mods(void) { return 10; }
static int m_modget(int i, fhu_modifier *o) { if (i < 0 || i >= 10) return 0; o->id = 900 + i; o->title = "Mod"; o->category = "Buff"; o->desc = "d"; return 1; }
static int m_modfind(uint64_t id, fhu_modifier *o) { return m_modget((int)id - 900, o); }
static int m_lan(const char *c, const void *d, int len) {
    if (len > 600) { biggest = len; return 0; }
    if (len > biggest) biggest = len;
    if (++sent % 3 == 0 || nq >= 256) return 1;       /* lost */
    strcpy(q[nq].ch, c); memcpy(q[nq].d, d, len); q[nq].len = len; q[nq++].to = !cur; return 1;
}
static int m_screen(const char *n, fhu_screen_fn f, void *u) { (void)n; (void)u; shop[cur] = f; return 1; }
static int m_hud(const char *n, fhu_screen_fn f, void *u) { (void)n; (void)u; hud[cur] = f; return 1; }
static int m_open(const char *n) { strcpy(scr[cur], n); return 1; }
static void m_close(void) { scr[cur][0] = 0; }
static const char *m_scr(void) { return scr[cur]; }
static int m_mode(const char *n, const char *d) { (void)n; (void)d; return 1; }
static const char *m_gm(void) { return "survival"; }
static int m_int(int i) { (void)i; return 1; }
static int m_bot(int t) { if (cur || nmen >= 60) return 0; struct man *m = &men[nmen]; memset(m, 0, sizeof(*m)); snprintf(m->name, 48, "[BOT]Enemy %d", ++nmen); m->team = t; m->bot = m->alive = 1; return 1; }
static int m_botas(int t, const char *c) { (void)c; return m_bot(t); }
/* one of them doesn't get up when asked the first time (as in the game when he fell a moment ago): he has to be asked again */
static int deaf; static char deaf_one[48];
static int m_respawn(const char *n) {
    struct man *m = man(n); if (cur || !m || m->alive) return 0;
    if (!deaf_one[0] || !strcmp(deaf_one, n)) { strcpy(deaf_one, n); if (deaf++ % 2 == 0) return 1; }
    m->alive = 1; return 1; }
static int m_kill(const char *n) { struct man *m = man(n); if (!m || !m->alive) return 0; m->alive = 0; return 1; }
static int changed; static int m_change(const char *n) { struct man *m = man(n); if (cur || !m) return 0; snprintf(m->name, 48, "[BOT]New %d", ++changed); m->alive = 1; return 1; }
static int m_pct(const char *n, float p) { (void)n; (void)p; return 1; }
static int m_boosts(fhu_boost *o, int n) { (void)o; (void)n; return 0; }
static int m_starts(float *x, int n) { (void)x; (void)n; return 0; }
static int m_sadd(int t, const char *k, const float *p) { (void)t; (void)k; (void)p; return 0; }
static int m_sold(int t) { (void)t; return 0; }
static int m_pad(fhu_pad *p) { (void)p; return 0; }
static int m_slist(int t, float *x, int n) { (void)t; (void)x; (void)n; return 0; }
static int m_sget(const char *m, const char *k, char *o, int n) { (void)m; (void)k; (void)n; o[0] = 0; return 0; }
static int m_sset(const char *m, const char *k, const char *v) { (void)m; (void)k; (void)v; return 1; }
static int marked[2];
static char bar[2][2][64]; static int score[2][2];          /* the bar at the top */
static int m_htext(int which, const char *t) { snprintf(bar[cur][which == FHU_HUD_TIMER], 64, "%s", t ? t : ""); return 1; }
static int m_hscore(int side, int v) { score[cur][side] = v; return 1; }
static int u_mark(float x, float y, float z, const char *t, uint32_t c) { (void)x; (void)y; (void)z; (void)t; (void)c; marked[cur]++; return 1; }
static int m_left(const char *n, int s) { (void)n; (void)s; return -1; }

/* drawing: what the screen says, one string */
static char seen[3000]; static int press = -1, tiles;
static void put(const char *t) { strncat(seen, t, sizeof(seen) - strlen(seen) - 2); strcat(seen, "|"); }
static void u_begin(float d, int h) { (void)d; (void)h; } static void u_void(void) {}
static void u_text(float x, float y, int f, const char *t, float a, float w) { (void)x; (void)y; (void)f; (void)a; (void)w; put(t); }
static float u_width(int f, const char *t) { (void)f; (void)t; return 10; }
static float u_obj(float x, float y, float w, const char *t, int s) { (void)x; (void)y; (void)w; (void)s; put(t); return 40; }
static void u_title(float x, float y, const char *t) { (void)x; (void)y; put(t); }
static void u_rect(float x, float y, float w, float h, uint32_t c) { (void)x; (void)y; (void)w; (void)h; (void)c; }
static int u_tile(float x, float y, float w, float h) { (void)x; (void)y; (void)w; (void)h; return tiles++ == press; }
static int u_button(float x, float y, float w, float h, const char *t) { (void)x; (void)y; (void)w; (void)h; put(t); return press == 99; }
static int u_foot(const char *t, const fhu_legend *l, int n) { (void)t; (void)l; (void)n; return -1; }
static int u_focus(void) { return -1; }
static int u_key(int k) { (void)k; return 0; }
static fhu_ui ui; static fhu_api api;
static const char *draw(int pc, fhu_screen_fn *f, int p) { cur = pc; seen[0] = 0; tiles = 0; press = p; if (f[pc]) f[pc](&ui, NULL); press = -1; return seen; }

static void event(int pc, int type, const char *s, int a, int b, int c, const void *d, int len) {
    fhu_event e = { type, a, b, c, s, d, len, 0 };
    cur = pc;
    for (int i = 0; i < non[pc]; i++) if (on[pc][i].type == type) on[pc][i].fn(&e, on[pc][i].u);
}
static void run(int ms) {                           /* both PCs, 50 ms a step */
    for (int t = 0; t < ms; t += 50) {
        now += 50;
        event(0, FHU_EV_FRAME, "", 0, 0, 0, NULL, 0); event(1, FHU_EV_FRAME, "", 0, 0, 0, NULL, 0);
        int n = nq; nq = 0;
        for (int i = 0; i < n; i++) event(q[i].to, FHU_EV_LAN, q[i].ch, q[i].to == 1, 0, 0, q[i].d, q[i].len);
    }
}
static void enemies_fall(const char *by) {
    for (int i = 0; i < nmen; i++) if (men[i].team == 2 && men[i].alive) {
        fhu_pair p; memset(&p, 0, sizeof(p)); strcpy(p.who, by); p.who_team = 1; p.who_kind = 1; strcpy(p.other, men[i].name); p.other_team = 2; p.other_kind = 2;
        men[i].alive = 0; event(0, FHU_EV_KILL, by, 1, 1, 2, &p, sizeof(p));
    }
}
static void fall(const char *n) { man(n)->alive = 0; event(0, FHU_EV_DEATH, n, 1, 1, 0, NULL, 0); event(1, FHU_EV_DEATH, n, 1, 1, 0, NULL, 0); }
static int points(int pc) { const char *t = strstr(draw(pc, hud, -1), " points"); int v = -1; if (!t) return -1; while (t > seen && t[-1] != '|') t--; sscanf(t, "%d", &v); return v; }

int main(void) {
    ui.begin = u_begin; ui.end = u_void; ui.close = u_void; ui.text = u_text; ui.text_width = u_width; ui.objective = u_obj; ui.objective_title = u_title; ui.rect = u_rect;
    ui.tile = u_tile; ui.text_button = u_button; ui.footer = u_foot; ui.focused = u_focus; ui.key = u_key;
    ui.icon = NULL;
    api.version = FHU_API_VERSION; api.size = sizeof(api);
    api.log = m_log; api.print = m_print; api.add_command = m_cmd; api.on = m_on; api.is_host = m_host; api.in_match = m_one; api.fighting = m_one; api.local_name = m_name; api.local_team = m_one;
    api.players = m_players; api.player_info = m_info; api.player_feat = m_feat; api.give_feat = m_give; api.give_modifier = m_mod; api.feat_get = m_getfeat; api.feat_find = m_find; api.feat_text = m_text;
    api.modifier_count = m_mods; api.modifier_get = m_modget; api.modifier_find = m_modfind; api.lan_send = m_lan; api.add_screen = m_screen; api.add_hud = m_hud; api.open_screen = m_open; api.close_screen = m_close;
    api.screen = m_scr; api.add_gamemode = m_mode; api.gamemode = m_gm; api.keep_round = m_int; api.lock_feats = m_int; api.bot_add = m_bot; api.bot_remove = m_int; api.bot_add_as = m_botas; api.bot_change = m_change; api.respawn = m_respawn;
    api.kill = m_kill; api.set_health = m_pct; api.add_health = m_pct; api.boosts = m_boosts; api.start_places = m_starts; api.soldier_add = m_sadd; api.soldiers = m_sold; api.soldiers_kill = m_sold; api.pad = m_pad; api.feat_left = m_left; api.soldier_list = m_slist; api.save_get = m_sget; api.save_set = m_sset; ui.marker = u_mark;
    api.hud_text = m_htext; api.hud_score = m_hscore;
    cur = 0; CHECK(init_host(&api) == 0, "the host's mod starts");
    cur = 1; CHECK(init_join(&api) == 0, "the joined PC's mod starts");
    ui.icon = (void *)u_rect;                        /* (does nothing) */

    for (int pc = 0; pc < 2; pc++) event(pc, FHU_EV_MATCH_START, "", 0, 0, 0, NULL, 0);
    for (int pc = 0; pc < 2; pc++) { event(pc, FHU_EV_PLAYER_JOIN, "Host", 1, 1, 0, NULL, 0); event(pc, FHU_EV_PLAYER_JOIN, "Friend", 1, 1, 0, NULL, 0); }
    run(12000);
    CHECK(strstr(draw(0, hud, -1), "Wave 1|Enemies 0/3"), "the host shows wave 1 with 3 enemies: %s", seen);
    char h[300]; snprintf(h, sizeof(h), "%.299s", seen);
    CHECK(!strcmp(draw(1, hud, -1), h) || strstr(seen, "Wave 1|Enemies 0/3"), "the joined PC shows the same: %s / %s", seen, h);
    CHECK(!scr[1][0], "no shop during the wave");
    int last = -1;                                   /* they revive each other: a wave is over when nobody is alive, not after so many kills */
    for (int i = 0; i < nmen; i++) if (men[i].team == 2 && men[i].alive) last = i;
    for (int k = 0; k < 3; k++) { enemies_fall("Friend"); men[last].alive = 1; run(1500); for (int i = 0; i < nmen; i++) if (men[i].team == 2) men[i].alive = 1; run(500); }
    CHECK(strstr(draw(0, hud, -1), "Wave 1|Enemies 0/3"), "9 kills, but all are up again: %s", seen);
    enemies_fall("Friend"); men[last].alive = 1; run(9000);
    CHECK(strstr(draw(1, hud, -1), "Wave 1|Enemies 2/3"), "one is left, the wave goes on: %s", seen);
    CHECK(strstr(seen, "Nearest enemy ") && !marked[0] && !marked[1], "how far it is stands there, no mark: %s", seen);
    CHECK(!strcmp(bar[1][0], "WAVE 1") && !strcmp(bar[1][1], "1 LEFT") && score[1][0] == 2 && score[1][1] == 1, "the bar at the top on the joined PC: %s, %s, %d of us, %d", bar[1][0], bar[1][1], score[1][0], score[1][1]);
    for (cur = 0; cur < 2; cur++) cmd[cur]("marker 1", NULL);
    draw(0, hud, -1); draw(1, hud, -1);
    CHECK(marked[0] && marked[1], "marked on both after fh_survival marker 1: %d %d", marked[0], marked[1]);
    enemies_fall("Friend"); run(1000);
    CHECK(strstr(draw(1, hud, -1), "Enemies 3/3"), "and counts: %s", seen);
    run(7000);
    CHECK(!strcmp(scr[0], "survival") && !strcmp(scr[1], "survival"), "the shop opens on both");
    CHECK(strstr(draw(1, shop, -1), "FEATS|Feat") && strstr(seen, "MODIFIERS|Mod") && strstr(seen, "|Next wave|"), "with names from its own game: %s", seen);
    cur = 0; cmd[0]("points 400", NULL); run(1000);
    scr[0][0] = scr[1][0] = 0; run(500); int p0 = points(0), p1 = points(1); strcpy(scr[0], "survival"); strcpy(scr[1], "survival");      /* (the list at the left is only there without the shop) */
    draw(1, shop, 0); run(3000);                     /* the joined player buys the first one; the messages get lost now and then */
    CHECK(gives[1] == 1 && gives[0] == 0, "one feat for Friend: %d, Host %d", gives[1], gives[0]);
    draw(1, shop, 3); run(3000);
    CHECK(mods_given[1] == 1, "one modifier for him: %d", mods_given[1]);
    CHECK(strstr(draw(1, shop, -1), "Owned"), "he sees it: %s", seen);
    scr[0][0] = scr[1][0] = 0; run(500); int q0 = points(0), q1 = points(1); strcpy(scr[0], "survival"); strcpy(scr[1], "survival");
    CHECK(p0 == p1 && q0 == q1 && q0 < p0, "one pool for the team: both had %d %d, both have %d %d after the friend bought", p0, p1, q0, q1);
    CHECK(gives[0] == 0 && mods_given[0] == 0, "what he bought is his alone: %d %d", gives[0], mods_given[0]);
    draw(0, hud, -1); CHECK(!strcmp(bar[0][1], "CLEAR"), "the bar says so in a short word: %s", bar[0][1]);
    draw(1, shop, 99); run(2000);
    draw(1, hud, -1); CHECK(!strncmp(bar[1][1], "0:2", 3), "then how long the others have: %s", bar[1][1]);
    CHECK(!scr[1][0] && strstr(draw(1, hud, -1), "Wave 1 cleared") && strstr(seen, "Waiting for the others"), "ready: he waits: %s", seen);
    CHECK(strstr(draw(0, shop, -1), "Next wave ("), "the host sees the time: %s", seen);
    draw(0, shop, 99); run(700);
    draw(0, hud, -1); draw(1, hud, -1); CHECK(!strcmp(bar[0][1], "3") && !strcmp(bar[1][1], "3"), "all are ready: counted down on both: %s %s", bar[0][1], bar[1][1]);
    run(1200); draw(0, hud, -1); draw(1, hud, -1); CHECK(!strcmp(bar[0][1], "2") && !strcmp(bar[1][1], "2") && strstr(draw(0, hud, -1), "Wave 1 cleared"), "2: %s %s", bar[0][1], bar[1][1]);
    run(900); draw(0, hud, -1); draw(1, hud, -1); CHECK(!strcmp(bar[0][1], "1") && !strcmp(bar[1][1], "1"), "1: %s %s", bar[0][1], bar[1][1]);
    run(4600);
    CHECK(strstr(draw(0, hud, -1), "Wave 2|") && strstr(draw(1, hud, -1), "Wave 2|") && !scr[0][0], "wave 2 on both: %s", seen);
    fall("Host"); run(5000);
    CHECK(strstr(draw(1, hud, -1), "Wave 2|"), "the host fell, the run goes on: %s", seen);
    draw(0, hud, -1); CHECK(score[0][0] == 1 && score[1][0] == 1, "one of us stands, on both: %d, %d", score[0][0], score[1][0]);
    enemies_fall("Friend"); run(9000);
    CHECK(man("Host")->alive && !strcmp(scr[0], "survival"), "he is back after the wave");
    draw(1, shop, 99); run(33000);
    CHECK(strstr(draw(1, hud, -1), "Wave 3|"), "the host didn't press it: wave 3 after 30 s: %s", seen);
    fall("Friend"); run(1000); fall("Host"); run(2000);
    CHECK(strstr(draw(0, hud, -1), "Wave 3 reached") && strstr(draw(1, hud, -1), "Wave 3 reached"), "both fell: over on both: %s", seen);
    men[0].alive = men[1].alive = 1;
    for (int pc = 0; pc < 2; pc++) { event(pc, FHU_EV_ROUND_END, "", 2, 1, 0, NULL, 0); event(pc, FHU_EV_ROUND_START, "", 2, 0, 0, NULL, 0); }
    run(12000);
    CHECK(strstr(draw(1, hud, -1), "Wave 1|") && points(1) == 0, "the next round: a new run: %s", seen);
    event(0, FHU_EV_FLOW, "ExitSession", 0, 0, 0, NULL, 0); nq = 0;
    run(8000);
    CHECK(!draw(1, hud, -1)[0], "the host left: nothing on the joined PC any more: %s", seen);
    CHECK(biggest <= 600, "messages fit: %d", biggest);
    CHECK(changed >= 3, "new enemies come while the shop is open: %d", changed);
    CHECK(deaf >= 2, "who does not get up the first time is woken again: %d", deaf);
    if (!fails) printf("OK: survival on two PCs (largest message %d bytes)\n", biggest);
    return fails != 0;
}
