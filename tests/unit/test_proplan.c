/* test_proplan.c: src/features/proplan.c on three PCs with every third message lost and different loading times. This file is compiled once for each PC (-DPC=pc0 ...) and once for
 * the test itself (run_tests.bat). A random list of changes (objects added, moved, taken away); in every step of the fight the solid parts have to be the same on all PCs. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>
#define PROPS_MAX 16
struct pc { void (*reset)(int nr, int load_ms); void (*change)(int i, int value); int (*busy)(int i); void (*tick)(void); void (*send)(void); void (*got)(const char *, int from); void (*step)(uint32_t now); const int *solid; };
extern ULONGLONG g_now; extern uint32_t g_sim[3]; void net(int from, const char *m);

#ifdef PC
#define LINK_PEERS 32
static struct { volatile LONG ip; volatile ULONGLONG seen; } g_peers[LINK_PEERS];
static volatile LONG g_link_role;
static int nr, load_ms, value[PROPS_MAX], what_to_do[PROPS_MAX], solid[PROPS_MAX]; static ULONGLONG ready_at[PROPS_MAX];
static void conlog(const char *f, ...) { (void)f; }
static uint32_t sim_seen(void) { return g_sim[nr]; }
static ULONGLONG ticks(void) { return g_now; }
#define GetTickCount64 ticks
static int mv_lan_active(void) { return 1; }
static void link_send_all(const char *m, int len) { (void)len; net(nr, m); }
static int prop_prepared(int i) { return what_to_do[i] && load_ms >= 0 && g_now >= ready_at[i]; }
static int prop_pending(int i) { return what_to_do[i]; }
static int back_near(int i) { (void)i; return 0; }      /* propback.c */
static void prop_text(int i, char *out, size_t n) { snprintf(out, n, "%d", value[i]); }
static void set(int i, int v) { value[i] = v; ready_at[i] = g_now + (load_ms > 0 ? rand() % load_ms : 0); what_to_do[i] = 1; }
static void prop_apply(int i, const char *what) { set(i, atoi(what)); }
#include "../../src/features/proplan.c"
static void p_reset(int n, int ms) {
    nr = n; load_ms = ms; g_link_role = n ? 2 : 1; pl_reset(); memset((void *)g_peers, 0, sizeof(g_peers)); memset(value, 0, sizeof(value)); memset(solid, 0, sizeof(solid)); memset(what_to_do, 0, sizeof(what_to_do));
    for (int i = 0; i < 3; i++) if (i != n) g_peers[i].ip = 100 + i;
}
static void p_change(int i, int v) { pl_changed(i); set(i, v); }
static int p_busy(int i) { return what_to_do[i] && pl_set(i); }
static void p_tick(void) { for (int i = 0; i < 3; i++) g_peers[i].seen = g_now; pl_tick(); }
static void p_got(const char *m, int from) {
    if (!strncmp(m, "FHU1|PROP|", 10) && nr) pl_recv(m + 10);
    if (!strncmp(m, "FHU1|PROPOK|", 12) && !nr) pl_recv_ok(m + 12, 100 + from);
}
static void p_step(uint32_t now) { for (int i = 0; i < PROPS_MAX; i++) if (what_to_do[i] && pl_due(i, now)) { solid[i] = value[i]; what_to_do[i] = 0; } }
const struct pc PC = { p_reset, p_change, p_busy, p_tick, pl_send, p_got, p_step, solid };
#else
extern const struct pc pc0, pc1, pc2;
static const struct pc *P[3] = { &pc0, &pc1, &pc2 };
ULONGLONG g_now = 5000000; uint32_t g_sim[3];
static struct { int to, from; char m[1300]; ULONGLONG at; } q[8192]; static int nq, sent, fails;
void net(int from, const char *m) {
    for (int to = 0; to < 3; to++) if (to != from && ++sent % 3 && nq < 8192) { q[nq].to = to; q[nq].from = from; q[nq].at = g_now + 20; snprintf(q[nq].m, sizeof(q[nq].m), "%s", m); nq++; }
}
#define CHECK(c, ...) do { if (!(c)) { if (fails++ < 5) { printf("FAILED: "); printf(__VA_ARGS__); printf("\n"); } } } while (0)
static int now_in[3][PROPS_MAX], changes, done;
static void run(int l0, int l1, int l2, int secs, int gap) {
    static int hist[3][20000][PROPS_MAX];
    nq = 0; changes = done = 0;
    P[0]->reset(0, l0); P[1]->reset(1, l1); P[2]->reset(2, l2);
    memset(now_in, 0, sizeof(now_in)); memset(hist, 0, sizeof(hist));
    int steps = secs * 30, v = 0;
    for (int ms = 0; ms < secs * 1000; ms += 10) {
        g_now += 10;
        if (ms % gap == 0 && ms < secs * 1000 - 30000) { int i = rand() % PROPS_MAX; if (!P[0]->busy(i)) { P[0]->change(i, rand() % 5 ? ++v : 0); changes++; } }
        for (int p = 0; p < 3; p++) {
            uint32_t s = 40000 + ms - p * 60, st = (s - 40000 + 60000) / 33;          /* the others are a little behind; a step has 33 ms */
            if (s != g_sim[p]) { g_sim[p] = s; P[p]->step(s / 33 * 33); }
            st -= 60000 / 33;
            if ((int)st >= 0 && st < 20000 && (int)st < steps) memcpy(hist[p][st], P[p]->solid, sizeof(hist[0][0]));
            if (ms % 30 == p * 10) P[p]->tick();
        }
        if (ms % 150 == 0) P[0]->send();
        int k = nq; nq = 0;
        for (int i = 0; i < k; i++) if (q[i].at <= g_now) P[q[i].to]->got(q[i].m, q[i].from); else q[nq++] = q[i];
    }
    for (int st = 1; st < steps - 60; st++) for (int p = 1; p < 3; p++) CHECK(!memcmp(hist[0][st], hist[p][st], sizeof(hist[0][0])), "step %d: PC %d has other solid objects than the host", st, p);
    for (int i = 0; i < PROPS_MAX; i++) done += P[0]->solid[i] != 0;
    for (int st = 1; st < steps; st++) if (memcmp(hist[0][st], hist[0][st - 1], sizeof(hist[0][0]))) now_in[0][0]++;
}
int main(void) {
    srand(7);
    run(0, 1500, 4000, 180, 400);
    int c = changes, seen = now_in[0][0];
    CHECK(seen > 40, "only %d changes came through of %d", seen, c);
    run(300, 300, 300, 120, 150);
    CHECK(now_in[0][0] > 100, "second match: %d of %d", now_in[0][0], changes);
    run(0, 100, -1, 60, 500);
    CHECK(now_in[0][0] == 0, "one PC can't load anything, but %d changes were made", now_in[0][0]);
    if (!fails) printf("OK: objects on three PCs (%d changes, the same in every step of the fight)\n", seen);
    return fails != 0;
}
#endif
