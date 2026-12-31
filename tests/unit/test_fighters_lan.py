"""test_fighters_lan.py: what the host decides about single fighters on its way to another PC (src/features/fighters.c itself, compiled twice: the host and a PC that joined): rules, disguises, voices, the end of a
round, shared structs, with every fourth message lost and a PC that joins late. A rule has to answer the same in the same step of the fight on both."""
import os, re, subprocess, sys
here = os.path.dirname(os.path.abspath(__file__)); root = os.path.join(here, '..', '..')
def src(f): return open(os.path.join(root, 'src', f), encoding='utf-8').read().replace('\r\n', '\n')
names = re.search(r'static const char \*const g_rule_names\[\] = \{.*?\};', src('features/rules.c'), re.S)[0]
c = r'''
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <ctype.h>
#include "fhu_api.h"
#define CAT(a, b) a##b
#define X(a, b) CAT(a, b)
#define F(n) X(PC, n)
''' + names + r'''
#define RULE_N ((int)(sizeof(g_rule_names) / sizeof(g_rule_names[0])))
#define FHU_LAN_MAX 600
#define FHU_PL_MAX 64
#define DL_NONE 0
extern uint32_t t_sim; extern ULONGLONG t_now; void wire(int from, const char *m, int n); void heard(int pc, const char *who, uint32_t id); void shared(int pc, const char *n);
#define GetTickCount64() t_now
static int g_link_role = ROLE; static uint8_t mem[0x100]; static uint8_t *g_game_base = mem;
static uint32_t sim_time(void) { return t_sim; }
static uint32_t sim_seen(void) { return t_sim; }
static int mods_in_match(void) { return 1; }
static int lan_others(void) { return ROLE == 1; }
static void conlog(const char *f, ...) { (void)f; }
static void console_print(void *c, const char *m) { (void)c; (void)m; }
static uint32_t flow_hash(const char *s) { uint32_t h = 5381; while (*s) h = h * 33 + (uint8_t)*s++; return h; }
static int flow_has(const char *a, const char *b) { return strstr(a, b) != NULL; }
static int rd_ok(const void *p, size_t n) { (void)p; (void)n; return 0; }              /* nothing of the game is there */
static uint8_t *handle_obj(void *h) { (void)h; return NULL; }
static void link_send_all(const char *m, int n) { wire(ROLE, m, n); }
static uint64_t dummy_sound(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f, uint64_t g, uint64_t h) { return 1; }
static uint64_t (*orig_SoundPost)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t) = dummy_sound;
static uint32_t (*orig_AkPostEvent)(uint32_t, uint64_t, uint32_t, void *, void *, void *, uint32_t);
struct dl_req { int state; uint8_t *obj; };
struct prop { int num, state; uint64_t id; const char *name; float x, y, z, heading, scale, model[6]; uint8_t *ent; };
static struct { const char *name; uint64_t id, head; } g_prop_table[] = { { "Barrel", 0x111, 0 }, { "Crate", 0x222, 0 }, { "Stool", 0x333, 0 } };
#define PROP_N 3
static void copy_out(uint8_t *e) { (void)e; }
static int prop_find(const char *n) { for (int i = 0; i < PROP_N; i++) if (!strcmp(n, g_prop_table[i].name)) return i; return -1; }
static int prop_load(uint64_t a, uint64_t b) { return 0; }
static const struct dl_req *prop_loaded(uint64_t id) { return NULL; }
static uint8_t *prop_world(void) { return NULL; }
static void prop_model(struct prop *p) { } static void prop_place(struct prop *p) { } static void prop_hook(void) { } static void parts_step(void) { }
static struct prop *prop_num(int n) { return NULL; }
struct map_part { char name[64]; float m[12], box[6]; int in_list; }; static struct map_part *g_part; static int g_part_n, g_part_at;
static uint8_t body[3][0x6000]; static const char *const who[3] = { "Host|Man", "Joined", "[BOT]Three" }; static int t_there = 3;
static uint8_t *api_fighter(const char *n) { for (int i = 0; i < t_there; i++) if (!strcmp(who[i], n)) return body[i]; return NULL; }
static int api_players(fhu_player *p, int max) { for (int i = 0; i < t_there; i++) { memset(&p[i], 0, sizeof(p[i])); strcpy(p[i].name, who[i]); } return t_there; }
static const char *fi_name_like(const char *a, fhu_player *p, int n) { return a; }
static const char *fi_names_whole(const char *a, char *o, size_t l, const fhu_player *p, int n) { snprintf(o, l, "%s", a ? a : ""); return o; }
static void fi_pair_put(char *n, int32_t *t, int32_t *k, uint8_t *f) { }
static uint8_t *fi_from_handle(const uint8_t *p) { return NULL; }
static int fi_seen(int a, const void *b, const void *c, uint32_t t) { return 0; }
static int api_kill(const char *n) { return 0; }
static volatile LONG g_fhu_want[FHU_EV_COUNT];
static void fhu_post(int type, int a, int b, int c, const char *s, const void *d, int n) { if (type == FHU_EV_SHARE) shared(ROLE, s); }
static int fhx_guard_call(const void *f, const char *w, void (*r)(void *), void *p) { r(p); return 1; }
#define install_detour_to(first, ...) install_detour(__VA_ARGS__)
static void *install_detour(uint8_t *a, const uint8_t *b, size_t n, void *h, const char *w) { return NULL; }
static volatile LONG g_rk_win; static volatile uint32_t g_rk_win_at; static void *orig_RoundDecide = mem;
static volatile LONG g_in_block, g_jumps, g_mute_n, g_mute_hits[2]; static const char *api_local_name(void) { return "Host|Man"; } static void ftune_back(void) { } static void ftune_tick(void) { } static int ftune_send(char *m) { return 0; }
static int api_player_info(const char *n, fhu_player_info *o) { o->alive = 1; return 1; } struct fhmod { int who; char target[64]; }; enum { FHM_NAMED = 5 }; static int fi_hp_schedule(void *m, int what, float v, void *w) { return 1; }
#include "features/fighters.c"
static uint64_t always(uint8_t *ctx, uint32_t what) { return 2; }
static int g_emo; static int emote_hook(void) { return 1; }
#undef GetTickCount64
/* ---- for the test */
static void *none_(void *f) { return NULL; } static void *vt[6] = { 0, 0, 0, 0, 0, none_ };
void F(_init)(void *s, int n) { for (int i = 0; i < 3; i++) *(void **)body[i] = vt; for (int i = 0; i < RULE_N; i++) g_rule_hash[i] = flow_hash(g_rule_names[i]); orig_Can = always; api_share("s", s, n); }
void F(_tick)(void) { static int n; fl_tick(); if (ROLE == 1 && n++ % 5 == 0) fl_send(); }      /* the link thread: every 150 ms */
void F(_there)(int n) { t_there = n; }
void F(_get)(const char *t) {                   /* as fhu_link_handle does it */
    if (!strncmp(t, "FHU1|JUMP|", 10)) jump_recv(t + 10); else if (!strncmp(t, "FHU1|FT", 7)) fl_recv(t + 5); else if (!strncmp(t, "FHU1|SAY|", 9)) { if (g_said_n < 0) return; say_recv(t + 9); } else if (!strncmp(t, "FHU1|WIN|", 9)) win_recv(t + 9); else if (!strncmp(t, "FHU1|SH|", 8)) sh_recv(t + 8);
}
int F(_can)(int f, const char *r) { char n[64]; snprintf(n, 64, "Allow%s", r); return (int)hook_Can(body[f] + 0x8e8, flow_hash(n)); }
int F(_rule)(int f, const char *r, int on) { return api_fighter_rule(who[f], r, on); }
int F(_look)(int f, const char *o, float s) { return api_disguise(who[f], o, s); }
int F(_hide)(int f, int on) { return api_hide_fighter(who[f], on); }
void F(_state)(int f, int *hid, int *obj, float *size) { struct fl *l = fl_get(who[f], 0); *hid = l ? l->hidden : 0; *obj = l ? l->obj : 0; *size = l ? l->size : 1; }
int F(_win)(int team) { return api_end_round(team); }
void F(_won)(int *t, uint32_t *at) { *t = g_rk_win; *at = g_rk_win_at; }
void F(_say)(int f, uint32_t id) { LONG n = g_say_n; g_say[n % 16].id = id; g_say[n % 16].seq = (uint32_t)n + 1; snprintf(g_say[n % 16].name, 48, "%s", who[f]); g_say[n % 16].sent = 0; InterlockedIncrement(&g_say_n); }
int F(_said)(void) { return g_said_n; }
int F(_mute)(int f, int on) { return api_mute_fighter(who[f], on); }
int F(_muted)(int f) { struct fl *l = fl_get(who[f], 0); return l ? l->mute : 0; }
int F(_jump)(int f, float x, float y) { float d[2] = { x, y }; return api_jump(who[f], d); }
void F(_jumps)(int *n, uint32_t *t, float *x) { *n = 0; *t = 0; *x = 0; for (int i = 0; i < 16; i++) if (g_jump[i].t) { ++*n; if (g_jump[i].t > *t) { *t = g_jump[i].t; *x = g_jump[i].dir[0]; } } }
'''
main = r'''
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
uint32_t t_sim = 1000; ULONGLONG t_now = 100000;
#define D(p) void p##_init(void *, int); void p##_tick(void); void p##_there(int); void p##_get(const char *); int p##_can(int, const char *); int p##_rule(int, const char *, int); int p##_look(int, const char *, float); int p##_hide(int, int); \
    void p##_state(int, int *, int *, float *); int p##_win(int); void p##_won(int *, uint32_t *); void p##_say(int, uint32_t); int p##_said(void); int p##_mute(int, int); int p##_muted(int); int p##_jump(int, float, float); void p##_jumps(int *, uint32_t *, float *);
D(host) D(join)
static unsigned seed = 7; static int lose, big, news, bad, link = 1;
void wire(int from, const char *m, int n) { static char b[2000]; if (n > big) big = n; if (from != 1 || !link || (lose && (seed = seed * 1103515245u + 12345u) >> 8 & 3) == 0 && lose) return; memcpy(b, m, n); b[n] = 0; join_get(b); }
void heard(int pc, const char *w, uint32_t id) { }
void shared(int pc, const char *n) { news += pc == 2; }
static void want(int ok, const char *w) { if (!ok) { printf("FAIL %s\n", w); bad++; } }
static int differ;                             /* steps in which a rule answered otherwise on the other PC */
static void run(int ms) {
    static const char *const r[] = { "Movement", "LockedOn", "Emote", "Dodge" };
    for (; ms > 0; ms -= 33) { t_sim += 33; t_now += 33; host_tick(); join_tick(); for (int f = 0; f < 3; f++) for (int k = 0; k < 4; k++) differ += host_can(f, r[k]) != join_can(f, r[k]); }
}
static int same(void) { for (int f = 0; f < 3; f++) { int a[2], b[2]; float s[2]; host_state(f, &a[0], &b[0], &s[0]); join_state(f, &a[1], &b[1], &s[1]); if (a[0] != a[1] || b[0] != b[1] || s[0] != s[1]) return 0; } return 1; }
int main(void) {
    static struct { int a; char t[590]; } A, B;
    host_init(&A, sizeof(A)); join_init(&B, sizeof(B)); lose = 1; join_there(2);
    want(!join_rule(0, "Movement", 0) && !join_look(0, "Barrel", 1) && !join_win(1), "only the host");
    host_rule(0, "Movement", 0); host_rule(0, "LockedOn", 0); want(host_can(0, "Movement") == 2, "not before its step"); run(3000);
    want(join_can(0, "Movement") == 0 && join_can(0, "LockedOn") == 0 && join_can(0, "Emote") == 2 && join_can(1, "Movement") == 2, "rules of one fighter"); want(!differ, "in the same step");
    host_look(0, "Crate", 1.5f); host_look(2, "Barrel", 1); host_hide(1, 1); run(2500); want(!same(), "(one isn't in yet)"); join_there(3); run(3500); want(same(), "disguises, also his"); differ = 0;
    host_rule(0, "Movement", -1); host_look(0, NULL, 1); host_hide(1, 0); host_rule(2, "Dodge", 1); run(2500); want(same() && join_can(0, "Movement") == 2 && join_can(0, "LockedOn") == 0 && join_can(2, "Dodge") == 1, "and taken off again"); want(!differ, "in the same step too");
    for (int i = 0; i < 40; i++) { host_rule(i % 3, i & 1 ? "Emote" : "Movement", i % 5 > 2 ? -1 : i % 2); run(100 + i * 7); } run(2500); want(!differ && same(), "many changes in a row");
    host_say(0, 77); host_say(2, 78); run(1500); want(join_said() == 2, "each line once"); for (int i = 0; i < 20; i++) { host_say(1, 100 + i); run(200); } run(1500); want(join_said() == 22, "none lost");
    host_mute(1, 1); host_mute(2, 1); run(2500); want(join_muted(1) && join_muted(2) && !join_muted(0), "nobody hears them"); host_mute(1, 0); run(2500); want(!join_muted(1) && join_muted(2), "one is heard again");
    { int n1, n2; uint32_t t1, t2; float x1, x2; want(!join_jump(0, 1, 0), "jump: only the host"); want(host_jump(0, 2.5f, 0) && !host_jump(0, 1, 0), "not while he is up"); host_jumps(&n1, &t1, &x1); want(t1 > t_sim, "later, so that all can do it"); run(250); join_jumps(&n2, &t2, &x2);
      want(n1 == n2 && t1 == t2 && x1 == x2 && t_sim < t1, "a jump at the same step, there in time"); run(1500); for (int i = 0; i < 30; i++) { host_jump(i % 3, (float)i, 0); run(500); } run(500); host_jumps(&n1, &t1, &x1); join_jumps(&n2, &t2, &x2); want(t1 == t2 && x1 == x2, "many jumps"); }
    int a, b; uint32_t x, y; host_win(2); run(500); host_won(&a, &x); join_won(&b, &y); want(a == 2 && b == 2 && x == y, "the round ends in the same step");
    A.a = 5; strcpy(A.t, "hello"); run(3500); want(!memcmp(&A, &B, sizeof(A)) && news > 0, "share"); int n = news; run(5000); want(news == n, "no news without a change");
    for (int i = 0; i < 30; i++) { A.a = i; A.t[580] = (char)i; run(150); } run(2500); want(!memcmp(&A, &B, sizeof(A)), "share, often changed");
    link = 0; host_look(1, "Stool", 2); host_rule(1, "Movement", 0); A.a = 99; run(3000); want(!same() && B.a != 99, "(away)"); link = 1; run(3500); want(same() && B.a == 99 && join_can(1, "Movement") == 0, "back again: everything is there");
    want(big <= 1400, "size of a message");
    if (!bad) printf("OK: single fighters on a LAN (messages of up to %d bytes)\n", big);
    return bad;
}
'''
b = os.path.join(root, 'build', 'tests'); os.makedirs(b, exist_ok=True)
def w(n, t):
    f = os.path.join(b, n); open(f, 'w', encoding='utf-8').write(t); return f
one, m = w('fighters_lan_pc.c', c), w('fighters_lan.c', main); inc = ['-I' + os.path.join(root, 'src'), '-I' + os.path.join(root, 'sdk')]; exe = os.path.join(b, 'test_fighters_lan.exe'); o = []
for pc, role in (('host', 1), ('join', 2)):
    o.append(os.path.join(b, 'fighters_%s.o' % pc))
    r = subprocess.run(['gcc', '-O1', '-w', '-DPC=' + pc, '-DROLE=%d' % role, *inc, '-c', '-o', o[-1], one], capture_output=True, text=True)
    if r.returncode: print(r.stderr[:3000]); sys.exit(1)
r = subprocess.run(['gcc', '-O1', '-w', '-o', exe, m, *o], capture_output=True, text=True)
if r.returncode: print(r.stderr[:3000]); sys.exit(1)
sys.exit(subprocess.run([exe]).returncode)
