/* test_rules_lan.c: src/features/rules.c on three PCs with every third message lost and different delays: in every step of the fight a rule has to be the same on all of them (a change that came when its message came
 * ended a LAN match: 12-26, the map editor). Compiled once for each PC (-DPC=pc0 ...) and once for the test itself (run_tests.bat). */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
struct pc { void (*start)(int nr); int (*rule)(const char *name, int on); void (*send)(void); void (*got)(const char *); int (*ask)(const char *name, uint32_t step); void (*reset)(void); void (*joined)(void); };
extern ULONGLONG g_now; extern uint32_t g_sim[3]; extern int g_late; void net(int from, const char *m);
#ifdef PC
static volatile LONG g_link_role; static int nr; static uint32_t step_now; static uint8_t *g_game_base;
static void conlog(const char *f, ...) { if (f[0] == '!') g_late++; }
static void console_print(void *c, const char *m) { (void)c; (void)m; }
static uint32_t sim_seen(void) { return g_sim[nr]; } static uint32_t sim_time(void) { return step_now; }
static ULONGLONG ticks(void) { return g_now; }
#define GetTickCount64 ticks
static int mods_in_match(void) { return 1; }
static void link_send_all(const char *m, int len) { (void)len; net(nr, m); }
static uint32_t flow_hash(const char *s) { uint32_t h = 5381; for (; *s; s++) h = h * 33 + (uint8_t)*s; return h; }
#define install_detour_to(first, ...) install_detour(__VA_ARGS__)
static void *install_detour(uint8_t *a, const uint8_t *b, size_t n, void *h, const char *w) { return NULL; }
enum { RX_FFA, RX_FEATS, RX_KEEP, RX_N };
static int shown[RX_N];                             /* what the PC shows: the last word, as the simulation gets it */
static void ffa_set(int on, const char *who) { (void)who; shown[RX_FFA] = on; } static void ft_lock_set(int on, const char *who) { (void)who; shown[RX_FEATS] = on; } static void rk_set(int t, const char *who) { (void)who; shown[RX_KEEP] = t; }
#include "../../src/features/rules.c"
static int lan_others(void) { return 2; }
static uint64_t mode(void *set, uint32_t what) { return 7; }
static void p_start(int n) { nr = n; g_link_role = n ? 2 : 1; rules_install(NULL); orig_Capability = mode; }
static void p_got(const char *m) { if (nr && !strncmp(m, "FHU1|RULES|", 11)) rules_recv(m + 11); }
static int p_ask(const char *name, uint32_t step) { step_now = step; return name[0] == '#' ? rule_extra_now(name[1] - '0') : (int)hook_Capability(NULL, flow_hash(name)); }
static int p_rule(const char *name, int v) { if (name[0] != '#') return api_rule(name, v); rule_extra_set(name[1] - '0', name[1] == '2' ? (v < 0 ? 9 : v) : v > 0); return 1; }
const struct pc PC = { p_start, p_rule, rules_send, p_got, p_ask, rules_reset, rules_joined };
void *PC_unused(void) { return (void *)rule_command; }
#else
extern const struct pc pc0, pc1, pc2;
static const struct pc *P[3] = { &pc0, &pc1, &pc2 };
ULONGLONG g_now = 5000000; uint32_t g_sim[3]; int g_late;
static struct { int to; char m[200]; ULONGLONG at; } q[4096]; static int nq, sent, fails;
void net(int from, const char *m) { for (int to = 0; to < 3; to++) if (to != from && ++sent % 3 && nq < 4096) { q[nq].to = to; q[nq].at = g_now + 20 + rand() % 60; snprintf(q[nq].m, sizeof(q[nq].m), "%s", m); nq++; } }
#define CHECK(c, ...) do { if (!(c)) { if (fails++ < 5) { printf("FAILED: "); printf(__VA_ARGS__); printf("\n"); } } } while (0)
static const char *const R[] = { "AllowMovement", "AllowSprint", "AllowLightAttack", "AllowDodge", "AllowThrow", "AllowRevive", "#0", "#1", "#2" };      /* # = free_for_all, lock_feats, keep_round */
static int hist[3][8000][9];
int main(void) {
    srand(3);
    for (int p = 0; p < 3; p++) P[p]->start(p);
    int changes = 0, seen = 0;
    for (int match = 0; match < 4; match++) {
        if (match == 2) for (int p = 1; p < 3; p++) P[p]->joined();
        P[0]->reset();
        for (int ms = 0; ms < 200000; ms += 10) {
            g_now += 10;
            if (ms % 1700 == 500 && rand() % 2) { int v = rand() % 3 - 1; for (int i = 0; i < 9; i++) if (rand() % 3) { P[0]->rule(R[i], v); changes++; } }
            for (int p = 0; p < 3; p++) {
                uint32_t s = 1000 + ms - (ms > 200 ? p * 60 : 0);        /* the others are a little behind */
                g_sim[p] = s;
                int st = (int)(s / 33);
                if (st < 8000) for (int i = 0; i < 9; i++) hist[p][st][i] = P[p]->ask(R[i], (uint32_t)st * 33);
            }
            if (ms % 150 == 0) P[0]->send();
            int k = nq; nq = 0;
            for (int i = 0; i < k; i++) if (q[i].at <= g_now) P[q[i].to]->got(q[i].m); else q[nq++] = q[i];
        }
        for (int st = 60; st < 6000; st++) for (int i = 0; i < 9; i++) { seen += hist[0][st][i] != (i < 6 ? 7 : 0); for (int p = 1; p < 3; p++) CHECK(hist[p][st][i] == hist[0][st][i], "match %d, step %d: %s is %d on PC %d, %d on the host", match, st, R[i], hist[p][st][i], p, hist[0][st][i]); }
    }
    CHECK(changes > 300 && seen > 10000, "%d changes, %d steps with a rule", changes, seen); CHECK(!g_late, "%d messages came late", g_late);
    if (!fails) printf("OK: rules on three PCs, %d changes, the same in every step\n", changes);
    return fails != 0;
}
#endif
