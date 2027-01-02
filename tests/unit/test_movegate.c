/* test_movegate.c: src/moves/movegate.c on three PCs, with every third message lost and very different loading times: another hero's moves begin in the same step
 * of the simulation everywhere, never before the slowest PC has them, at once when everybody had them before the match, and not at all when one PC can't load them.
 * This file is compiled once for each PC (-DPC=pc0 ...) and once for the test itself (run_tests.bat). */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>
struct pc { void (*reset)(int nr, LONG no); void (*pass)(int have, int have2, uint32_t sig); void (*tick)(LONG no); void (*got)(const char *, int from); int (*open)(int which, uint32_t now); };
extern ULONGLONG g_now; extern uint32_t g_sim[3]; void net(int from, const char *m);

#ifdef PC
#define LINK_PEERS 32
static struct { volatile LONG ip; volatile ULONGLONG seen; } g_peers[LINK_PEERS];
static volatile LONG g_link_role;
static int nr, g_mv_dirty, g[2]; static uint32_t stepping; static LONG no_;
static void conlog(const char *f, ...) { (void)f; }
static uint32_t sim_seen(void) { return g_sim[nr]; }
static uint32_t sim_time(void) { return stepping; }
static ULONGLONG ticks(void) { return g_now; }
#define GetTickCount64 ticks
static int mv_lan_active(void) { return 1; }
static int mods_in_match(void) { return g_sim[nr] > 0; }
static void link_send_all(const char *m, int len) { (void)len; net(nr, m); }
#define GetCurrentProcessId() (1000 + nr)            /* each PC its own number */
#include "../../src/moves/movegate.c"
static LONG mvg_match(void) { return no_; }
static void p_reset(int n, LONG no) {
    nr = n; g_link_role = n ? 2 : 1;
    for (int i = 0; i < 3; i++) if (i != n) { g_peers[i].ip = 100 + i; g_peers[i].seen = g_now; }
    if (!n) no_ = no;
    mvg_reset();
}
static void p_pass(int have, int have2, uint32_t sig) { mvg_begin(); g[0] = mvg_want(0x1111, 0x2222, have, sig); mvg_want(0x1111, 0x2222, 1, 7); g[1] = mvg_want(0x1111, 0x3333, have2, 0); mvg_want(5, 5, 0, 0); mvg_end(); }
static void p_tick(LONG no) { if (nr) no_ = no; for (int i = 0; i < 3; i++) g_peers[i].seen = g_now; mvg_tick(); }
static void p_got(const char *m, int from) {
    (void)from;
    if (!strncmp(m, "FHU1|MOVEON|", 12) && nr) mvg_recv(m + 12);
    if (!strncmp(m, "FHU1|MOVEOK|", 12) && !nr) mvg_recv(m + 12);
}
static int p_open(int w, uint32_t now) { stepping = now; int r = mvg_open(g[w]); stepping = 0; return r; }
const struct pc PC = { p_reset, p_pass, p_tick, p_got, p_open };
#else
extern const struct pc pc0, pc1, pc2;
static const struct pc *P[3] = { &pc0, &pc1, &pc2 };
ULONGLONG g_now = 5000000; uint32_t g_sim[3];
static struct { int to, from; char m[200]; ULONGLONG at; } q[4096]; static int nq, sent, fails;
void net(int from, const char *m) {
    for (int to = 0; to < 3; to++) if (to != from && (to == 0 || from == 0) && (sent = sent * 1103515245 + 12345, (unsigned)sent / 65536 % 3) && nq < 4096) { q[nq].to = to; q[nq].from = from; q[nq].at = g_now + 30; snprintf(q[nq].m, 200, "%s", m); nq++; }
}
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAILED: "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static uint32_t first[2][3]; static int back, odd = -1;
/* the match's first step comes 10 s after it began to load (each PC a little later); had[p]: ms after the load when PC p has the moves, -1 never. The second pair is there from the beginning */
static void run(LONG no, const int *had, const int *late, int secs) {
    memset(first, 0, sizeof(first)); back = 0;
    ULONGLONG t0 = g_now; int reset[3] = { 0 };
    for (int p = 0; p < 3; p++) g_sim[p] = g_sim[p] ? 300000 : 0;      /* what is left of the match before */
    for (int ms = 0; ms < secs * 1000; ms += 10) {
        g_now = t0 + ms;
        for (int p = 0; p < 3; p++) {
            if (ms >= late[p] && !reset[p]) { reset[p] = 1; P[p]->reset(p, no); g_sim[p] = 0; }
            if (reset[p] && ms > 10000 + p * 60) g_sim[p] = ms - 10000 - p * 60;
            if (ms % 250 == p * 10) P[p]->pass(had[p] >= 0 && ms >= had[p], 1, 40 + (p == odd));
            P[p]->tick(reset[0] ? no : no - 1);
            for (int w = 0; w < 2 && g_sim[p] && reset[p]; w++) {
                int o = P[p]->open(w, g_sim[p]);
                if (o && !first[w][p]) first[w][p] = g_sim[p];
                if (!o && first[w][p]) back++;
            }
        }
        int k = nq; nq = 0;
        for (int i = 0; i < k; i++) if (q[i].at <= g_now) P[q[i].to]->got(q[i].m, q[i].from); else q[nq++] = q[i];
    }
}
static int same(const uint32_t *f) { return f[0] && f[0] / 10 == f[1] / 10 && f[1] / 10 == f[2] / 10; }
int main(void) {
    static const int none[3] = { 0, 0, 0 };
    run(77, (int[]){ 1000, 3000, 9000 }, none, 30);
    CHECK(first[0][0] <= 10 && first[0][1] <= 10 && first[0][2] <= 10, "all had them before the first step: %u %u %u", first[0][0], first[0][1], first[0][2]);
    run(78, (int[]){ 12000, 15000, 24000 }, (int[]){ 0, 700, 1500 }, 50);
    uint32_t was = first[0][0];
    CHECK(same(first[0]) && first[0][0] >= 24000 - 10000, "in the match: from %u %u %u", first[0][0], first[0][1], first[0][2]);
    CHECK(first[1][0] <= 10 && first[1][1] <= 10 && first[1][2] <= 10 && !back, "the other pair is there from the beginning: %u %u %u, %d", first[1][0], first[1][1], first[1][2], back);
    run(79, (int[]){ 2000, 100, 11000 }, (int[]){ 2500, 0, 3000 }, 40);      /* the host's match begins to load last */
    CHECK(same(first[0]) && !back, "host last: from %u %u %u", first[0][0], first[0][1], first[0][2]);
    run(80, (int[]){ 0, 100, -1 }, none, 60);
    CHECK(!first[0][0] && !first[0][1] && !first[0][2] && first[1][0], "one PC can't load them, but they were used: %u %u %u", first[0][0], first[0][1], first[0][2]);
    odd = 2; run(81, (int[]){ 0, 100, 200 }, none, 30);
    CHECK(!first[0][0] && !first[0][1] && !first[0][2] && first[1][0] && first[1][2], "one PC made something else, but it was used: %u %u %u", first[0][0], first[0][1], first[0][2]);
    odd = -1; run(82, (int[]){ 0, 100, 200 }, none, 20); CHECK(first[0][0] && first[0][2], "the match after");
    if (!fails) printf("OK: moves of other heroes on three PCs (loaded in the match after 14000 ms on the slowest PC, used from %u on all)\n", was);
    return fails != 0;
}
#endif
