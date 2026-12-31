/* test_prophunt_lan.c: examples/prophunt on two PCs. The mod is linked in twice (host and joined PC, see run_tests.bat) with a small made-up game around it; every third LAN message gets lost.
 * Everybody is the seeker in turn, a joined player rolls three times and not more, shouts and jumps by key, freezes only himself, the seeker has the feats, and each round has one winner. */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "../../sdk/fhu_api.h"
int init_host(const fhu_api *a); int init_join(const fhu_api *a);
static ULONGLONG now = 100000; static int key_down[2][256], cur;      /* cur: the PC whose code runs, 0 host, 1 joined */
ULONGLONG WINAPI fake_ticks(void) { return now; }
SHORT WINAPI fake_keys(int k) { return key_down[cur][k & 255] ? (SHORT)0x8000 : 0; }
void *__imp_fake_ticks = (void *)fake_ticks, *__imp_fake_keys = (void *)fake_keys;
static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAILED: "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static struct man { char name[48]; int team, bot, alive; char look[64]; int looks, still; float at[3]; } men[6] = { { "Host", 1, 0, 1 }, { "Friend", 2, 0, 1 }, { "[BOT]A", 2, 1, 1 }, { "[BOT]B", 1, 1, 1 }, { "[BOT]C", 2, 1, 1 }, { "[BOT]D", 1, 1, 1 } };
static struct man *man(const char *n) { for (int i = 0; i < 6; i++) if (!strcmp(men[i].name, n)) return &men[i]; return NULL; }
static struct { int type; fhu_event_fn fn; } on[2][40]; static int non[2], block[2], ended, end_team, voices, outl[2]; static fhu_command_fn cmd[2]; static char printed[2][400];
static void *mine[2]; static int mine_n; static uint8_t last[600]; static struct { uint8_t d[600]; int len; char ch[48]; } q[64]; static int nq, sent;
static void m_log(const char *f, ...) { (void)f; } static void m_print(const char *t) { snprintf(printed[cur], 400, "%s", t); }
static int m_cmd(const char *n, const char *h, const char *a, fhu_command_fn f, void *u) { cmd[cur] = f; return 1; }
static int m_on(int t, fhu_event_fn f, void *u) { on[cur][non[cur]].type = t; on[cur][non[cur]++].fn = f; return 1; }
static int m_host(void) { return !cur; } static int m_one(void) { return 1; } static const char *m_name(void) { return cur ? "Friend" : "Host"; } static const char *m_gm(void) { return "prophunt"; }
static int m_players(fhu_player *o, int max) { for (int i = 0; i < 6; i++) { memset(&o[i], 0, sizeof(o[i])); strcpy(o[i].name, men[i].name); o[i].team = men[i].team; o[i].is_bot = men[i].bot; o[i].is_local = i == cur; } return 6; }
static int m_info(const char *n, fhu_player_info *o) { struct man *m = man(n); if (!m) return 0; o->alive = m->alive; o->health = o->max_health = 120; o->x = m->at[0]; o->y = m->at[1]; o->z = m->at[2]; return 1; }
static int m_lan(const char *c, const void *d, int len) { if (++sent % 3 == 0 || nq >= 64) return 1; strcpy(q[nq].ch, c); memcpy(q[nq].d, d, len); q[nq++].len = len; return 1; }
static int m_share(const char *n, void *d, int len) { mine[cur] = d; mine_n = len; return len <= 600; }
static int m_look(const char *n, const char *o, float s) { struct man *m = man(n); CHECK(!cur, "disguise on the joined PC"); if (!m) return 0; if (o && strcmp(m->look, o)) m->looks++; snprintf(m->look, 64, "%s", o ? o : ""); return 1; }
static int m_rule1(const char *n, const char *r, int v) { struct man *m = man(n); if (cur || !m) return 0; if (!strcmp(r, "Movement")) m->still = !v; return 1; }
static int m_outline(const char *n, int p, uint32_t c, int ms) { outl[cur]++; return 1; }
static int m_cries(fhu_voice *o, int max) { memset(o, 0, 3 * sizeof(*o)); for (int i = 0; i < 3; i++) { o[i].id = 11 + i; o[i].kind = FHU_VOICE_CRY; o[i].words = 1; } return 3; }
static int m_say(const char *n, uint32_t id) { CHECK(id > 10, "a line without words"); CHECK(man(n) && man(n)->alive, "a fallen one shouts"); voices++; return 1; }
static int m_block(int b) { block[cur] = b; return 1; } static int m_end(int t) { ended++; end_team = t; return 1; }
static int m_nobj(void) { return 40; }
static int m_obj(int i, fhu_map_object *o) { memset(o, 0, sizeof(*o)); snprintf(o->name, 64, "GEN_PRO_F_Thing%c_01A_001", 'A' + i % 8); snprintf(o->object, 64, "GEN_PRO_F_Thing%c_01A", 'A' + i % 8); o->x = 20.0f + i; o->max[0] = o->max[1] = o->max[2] = 1; return 1; }
static int m_trace(const float *a, const float *b, int i, fhu_trace *o) { memset(o, 0, sizeof(*o)); if (b[2] < a[2] - 1) { o->hit = 1; o->nz = 1; o->z = 0; } return 1; }
static int m_tele(const char *n, float x, float y, float z) { struct man *m = man(n); if (m) { m->at[0] = x; m->at[1] = y; m->at[2] = z; } return 1; }
static int back; static int m_respawn(const char *n) { struct man *m = man(n); if (cur || !m || m->alive) return 0; m->alive = 1; back++; return 1; }
static int feats, set, jumps, muted[6]; static float full[6]; static int m_set(uint64_t id, int what, float v) { CHECK(!cur && id && v > 0, "feat_set"); set++; return 1; }
static int m_jump(const char *n, const float *s) { CHECK(!cur && man(n) && man(n)->alive && s, "jump"); jumps++; return 1; }
static int m_mute(const char *n, int on) { struct man *m = man(n); if (m) muted[m - men] = on; return 1; } static int m_full(const char *n, float v) { struct man *m = man(n); CHECK(v > 20 && v <= 150, "health %.0f", v); if (m) full[m - men] = v; return 1; }
static int m_find(const char *n, fhu_feat *f) { memset(f, 0, sizeof(*f)); f->id = 5; return 1; } static int m_give(const char *n, uint64_t id, int s) { feats++; return 1; }
static struct { fhu_after_fn fn; ULONGLONG at; int pc; } aft[8]; static int m_after(int ms, fhu_after_fn f, void *u) { for (int i = 0; i < 8; i++) if (!aft[i].fn) { aft[i].fn = f; aft[i].at = now + ms; aft[i].pc = cur; return 1; } return 0; }
static int m_cam(fhu_camera *c) { memset(c, 0, sizeof(*c)); return 1; } static int m_pad(fhu_pad *p) { return 0; } static int m_get(const char *a, const char *b, char *c, int n) { return 0; } static int m_places(float *f, int n) { return 0; }
static void post(int pc, int type, int c, const char *s, const void *d, int len) { fhu_event e = { type, 0, 0, c, s, d, len, 0 }; cur = pc; for (int i = 0; i < non[pc]; i++) if (on[pc][i].type == type) on[pc][i].fn(&e, NULL); }
static void run(int ms) {
    for (; ms > 0; ms -= 16) {
        now += 16;
        for (int pc = 0; pc < 2; pc++) post(pc, FHU_EV_FRAME, 0, "", NULL, 0);
        for (int i = 0; i < 8; i++) if (aft[i].fn && now >= aft[i].at) { fhu_after_fn f = aft[i].fn; aft[i].fn = NULL; cur = aft[i].pc; f(NULL); }
        if (now % 80 < 16) memcpy(last, mine[0], mine_n);
        else memcpy(mine[1], last, mine_n);        /* a moment later */
        for (int i = 0; i < nq; i++) post(0, FHU_EV_LAN, 0, q[i].ch, q[i].d, q[i].len);
        nq = 0;
    }
}
static const char *state(int pc) { cur = pc; cmd[pc]("", NULL); return printed[pc]; }
static void press(int pc, int k) { key_down[pc][k] = 1; run(64); key_down[pc][k] = 0; run(600); }
static void order(const char *s) { cur = 0; cmd[0](s, NULL); }
int main(void) {
    static fhu_api a; void **t = (void **)&a.log; for (size_t i = 0; i < (sizeof(a) - offsetof(fhu_api, log)) / 8; i++) t[i] = (void *)m_one;
    a.version = FHU_API_VERSION; a.size = sizeof(a); a.log = m_log; a.print = m_print; a.add_command = m_cmd; a.on = m_on; a.is_host = m_host; a.local_name = m_name; a.gamemode = m_gm; a.players = m_players; a.player_info = m_info; a.lan_send = m_lan;
    a.share = m_share; a.disguise = m_look; a.fighter_rule = m_rule1; a.outline = m_outline; a.voice_cries = m_cries; a.voice_play = m_say; a.input_block = m_block; a.end_round = m_end; a.map_objects = m_nobj; a.map_object = m_obj; a.trace = m_trace;
    a.teleport = m_tele; a.feat_set = m_set; a.jump = m_jump; a.mute_fighter = m_mute; a.max_health = m_full; a.feat_find = m_find; a.give_feat = m_give; a.after = m_after; a.camera_get = m_cam; a.pad = m_pad; a.save_get = m_get; a.respawn = m_respawn; a.start_places = m_places;
    cur = 0; CHECK(!init_host(&a), "init"); cur = 1; CHECK(!init_join(&a), "init"); order("hide 14"); order("hunt 60"); order("shout 12");
    int was[2] = { 0, 0 };
    for (int pc = 0; pc < 2; pc++) post(pc, FHU_EV_MATCH_START, 0, "", NULL, 0);
    for (int r = 0; r < 4; r++) {
        for (int i = 0; i < 6; i++) { men[i].alive = 1; men[i].looks = 0; }
        for (int pc = 0; pc < 2; pc++) post(pc, FHU_EV_ROUND_START, 0, "", NULL, 0);
        run(5500); ended = voices = outl[0] = outl[1] = 0;
        state(0); state(1);
        CHECK(strstr(printed[0], "hide") && !strcmp(printed[0], printed[1]), "round %d: both show the same: %s | %s", r, printed[0], printed[1]);
        int s = strstr(printed[0], "seeker Friend") != NULL, p = !s;      /* the seeker's PC, the prop's PC */
        CHECK(s || strstr(printed[0], "seeker Host"), "a player is the seeker: %s", printed[0]); was[s]++;
        CHECK(strstr(printed[0], "5 of 5"), "five props"); CHECK(block[s] == FHU_INPUT_ALL && men[s].still, "the seeker waits"); CHECK(!(block[p] & FHU_INPUT_MOVE) && (block[p] & FHU_INPUT_FIGHT), "the prop walks and can't fight");
        for (int i = 0; i < 6; i++) CHECK(i == s ? !men[i].look[0] : men[i].look[0] != 0, "%s looks like %s", men[i].name, men[i].look);
        for (int i = 0; i < 6; i++) CHECK(muted[i] == (i != s), "%s is heard: %d", men[i].name, !muted[i]); CHECK(feats == 4 && set == 3, "four feats, set for him (%d, %d)", feats, set); feats = set = 0;
        for (int i = 2; i < 6; i++) CHECK(men[i].still && men[i].at[0] > 15, "%s has a hiding place", men[i].name);
        men[3].alive = 0; back = 0; run(3500); CHECK(back == 1 && men[3].alive && strstr(state(0), "5 of 5"), "a bot that fell while hiding is back (%d): %s", back, printed[0]);
        for (int i = 0; i < 5; i++) press(p, 'R');
        CHECK(men[p].looks == 4, "round %d: the first object and three rolls, not %d", r, men[p].looks);
        jumps = voices = 0; press(p, ' '); CHECK(jumps == 1, "jumps %d times", jumps); press(p, 'Q'); CHECK(voices == 1, "shouts %d times", voices); run(200); press(p, 'Q'); run(400); CHECK(voices == 2, "the next press shouts again (%d)", voices);
        press(p, 'H'); CHECK(block[p] == FHU_INPUT_ALL, "frozen"); press(p, ' '); CHECK(jumps == 1, "frozen: no jump"); press(p, 'H'); CHECK(!(block[p] & FHU_INPUT_MOVE), "not frozen");
        run(9000); CHECK(strstr(state(1), "hunt"), "the hunt: %s", printed[1]); CHECK(!men[s].still && !(block[s] & FHU_INPUT_MOVE), "the seeker goes");
        press(s, ' '); press(s, 'Q'); press(s, 'R'); CHECK(jumps == 1 && men[s].looks == 0, "these keys do nothing for the seeker"); voices = 0;
        fhu_area ar = { "" }; strcpy(ar.who, men[s].name); ar.id = 0x4CA007E2ULL; ar.x = men[2].at[0]; ar.y = men[2].at[1]; for (int pc = 0; pc < 2; pc++) post(pc, FHU_EV_AREA, 0, men[s].name, &ar, sizeof(ar)); run(100); CHECK(outl[s] > 0 && !outl[p], "only the seeker sees the outlines");
        run(14000); CHECK(voices >= 5, "they shout (%d)", voices);
        if (r & 1) { run(60000); CHECK(ended == 1 && end_team != men[s].team, "the time is over: the props win (%d, %d)", ended, end_team); }
        else { for (int i = 0; i < 6; i++) if (i != s) { men[i].alive = 0; run(300); } run(5000); CHECK(ended == 1 && end_team == men[s].team, "all found: the seeker wins (%d, %d)", ended, end_team); }
        for (int i = 0; i < 6; i++) CHECK(!men[i].look[0], "%s is himself again", men[i].name);
        CHECK(!block[0] && !block[1], "all keys again");
    }
    CHECK(was[0] == 2 && was[1] == 2, "in turn: %d and %d", was[0], was[1]);
    if (!fails) printf("OK: prop hunt on two PCs, 4 rounds\n");
    return fails != 0;
}
