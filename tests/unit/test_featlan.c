/* test_featlan.c: src/features/featlan.c on three PCs, with every third message lost and very different loading times. This file is compiled once for each PC
 * (-DPC=pc0 ...) and once for the test itself (run_tests.bat). Checks that no PC uses another hero's move before all have it, that all begin in the same step of the
 * simulation, and that nobody ever does when one PC can't load it. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>
struct pc { void (*reset)(int nr, int load_ms); int (*ask)(int carrier, int feat); void (*tick)(void); void (*send)(void); void (*got)(const char *, int from);
            int (*step)(int feat, uint32_t now); int (*taken)(int carrier, uint32_t now); };
extern ULONGLONG g_now; extern uint32_t g_sim[3]; void net(int from, const char *m);

#ifdef PC
#define LINK_PEERS 32
static struct { volatile LONG ip; volatile ULONGLONG seen; } g_peers[LINK_PEERS];
static volatile LONG g_link_role;
static int nr, load_ms; static ULONGLONG put_at;
static const uint8_t OWN[] = { 28, 38, 41, 0 };
static void conlog(const char *f, ...) { (void)f; }
static uint32_t sim_seen(void) { return g_sim[nr]; }
static ULONGLONG ticks(void) { return g_now; }
#define GetTickCount64 ticks
static int mv_lan_active(void) { return 1; }
static uint64_t fa_rootset(const uint8_t *own) { return own == OWN ? 0x1234 : 0; }
static const uint8_t *fa_own_of(uint64_t rs) { return rs == 0x1234 ? OWN : NULL; }
static uint64_t fa_source(int n) { return n == 43 || n == 40 ? 1000 + n : 0; }
static void fa_carry(const uint8_t *own, int c, uint64_t m) { (void)own; (void)c; (void)m; put_at = g_now; }
static int fa_carried(const uint8_t *own, int c, uint64_t m) { (void)own; (void)c; (void)m; return load_ms >= 0 && g_now >= put_at + load_ms; }
static void fa_load_fx(uint64_t m) { (void)m; }
static void link_send_all(const char *m, int len) { (void)len; net(nr, m); }
#include "../../src/features/featlan.c"
static void p_reset(int n, int ms) {
    nr = n; load_ms = ms; g_link_role = n ? 2 : 1; fal_reset(); memset((void *)g_peers, 0, sizeof(g_peers));
    for (int i = 0; i < 3; i++) if (i != n) { g_peers[i].ip = 100 + i; g_peers[i].seen = g_now; }
}
static int p_ask(int c, int n) { return fal_ask(OWN, c, n); }
static void p_got(const char *m, int from) {
    if (!strncmp(m, "FHU1|CARRY|", 11) && nr) fal_recv(m + 11);
    if (!strncmp(m, "FHU1|CARRYOK|", 13) && !nr) fal_recv_ok(m + 13, 100 + from);
}
static void p_tick(void) { for (int i = 0; i < 3; i++) g_peers[i].seen = g_now; fal_tick(); }
static int p_step(int n, uint32_t now) { return fal_step(OWN, n, now); }
static int p_taken(int c, uint32_t now) { return fal_taken(OWN, c, now); }
const struct pc PC = { p_reset, p_ask, p_tick, fal_send, p_got, p_step, p_taken };
#else
extern const struct pc pc0, pc1, pc2;
static const struct pc *P[3] = { &pc0, &pc1, &pc2 };
ULONGLONG g_now = 5000000; uint32_t g_sim[3];
static struct { int to, from; char m[160]; ULONGLONG at; } q[4096]; static int nq, sent, fails;
void net(int from, const char *m) {
    for (int to = 0; to < 3; to++) if (to != from && ++sent % 3 && nq < 4096) { q[nq].to = to; q[nq].from = from; q[nq].at = g_now + 20; snprintf(q[nq].m, 160, "%s", m); nq++; }
}
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAILED: "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static uint32_t first[3], took[3];
static void run(int l0, int l1, int l2, int secs) {
    nq = 0; memset(first, 0, sizeof(first)); memset(took, 0, sizeof(took));
    P[0]->reset(0, l0); P[1]->reset(1, l1); P[2]->reset(2, l2);
    uint32_t sim = 40000;
    CHECK((g_sim[0] = sim, P[0]->ask(41, 43)), "asking for a move");
    CHECK(!P[0]->ask(41, 40) && !P[0]->ask(38, 43), "the same carrier or feat twice");
    for (int ms = 0; ms < secs * 1000; ms += 10) {
        g_now += 10; sim += 10;
        for (int p = 0; p < 3; p++) {
            g_sim[p] = sim - p * 60;               /* the others are a little behind */
            uint32_t s = g_sim[p];
            if (!took[p] && P[p]->taken(41, s)) took[p] = s;
            if (!first[p] && P[p]->step(43, s)) first[p] = s;
            if (ms % 250 == p * 10) P[p]->tick();
        }
        if (ms % 150 == 0) P[0]->send();
        int k = nq; nq = 0;
        for (int i = 0; i < k; i++) if (q[i].at <= g_now) P[q[i].to]->got(q[i].m, q[i].from); else q[nq++] = q[i];
    }
}
int main(void) {
    run(0, 3000, 9000, 40);
    CHECK(took[0] && took[0] / 10 == took[1] / 10 && took[1] / 10 == took[2] / 10, "the carrier is kept free from different times on: %u %u %u", took[0], took[1], took[2]);
    CHECK(first[0] && first[0] / 10 == first[1] / 10 && first[1] / 10 == first[2] / 10, "used from different times on: %u %u %u", first[0], first[1], first[2]);
    CHECK(first[0] >= took[0] + 5000 + 9000, "used before the slowest PC had it: %u, asked %u", first[0], took[0]);
    uint32_t was = first[0];
    run(0, 0, 0, 20);
    CHECK(first[0] && first[2] == first[0] && first[1] == first[0], "second match: %u %u %u", first[0], first[1], first[2]);
    run(0, 100, -1, 60);
    CHECK(!first[0] && !first[1] && !first[2], "one PC can't load it, but it was used: %u %u %u", first[0], first[1], first[2]);
    if (!fails) printf("OK: feats of other heroes on three PCs (used %u ms after asking, slowest PC 9000 ms)\n", was - 40000);
    return fails != 0;
}
#endif
