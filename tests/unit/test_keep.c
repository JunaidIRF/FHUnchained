/* test_keep.c: src/features/keep.c: a fight that goes back and does its last steps again must remember the same about its fighters' feats and jumps in every step as one that never does.
 * A small machine like fa_direct's (wanted since, done at) reads and writes that memory at random moments; the input of some steps is wrong the first time and right when the step is done again. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#define FA_MAX 64
struct fa_who { uint8_t *f; const uint8_t *own; uint32_t sec;
    uint32_t want[4], did[4], press[4]; uint8_t asked[4]; int by[4]; void *had[4]; int bot; uint32_t ev[4]; volatile int carrier[4]; volatile uint32_t from[4]; };
static struct fa_who g_fa[FA_MAX]; static volatile LONG g_fa_n;
static struct jump { volatile uint32_t t, end; } g_jump[16];
static int mv_lan_active(void) { return 1; }
static LONG g_keep_off, g_sim_run;
#include "../../src/features/keep.c"
#define STEPS 20000
#define WHO 4
static uint8_t input[STEPS][WHO];
static uint32_t ref[STEPS][WHO + 1];
static uint32_t step(int s, int wrong) {           /* returns what the fighters do in this step */
    uint32_t t = 1000 + s * 33, r = 2166136261u;
    for (int i = 0; i < WHO; i++) {
        struct fa_who *w = &g_fa[i];
        if (s < i * 50) continue;                       /* he is not there yet */
        if (g_fa_n <= i) { g_fa_n = i + 1; w->bot = i & 1; }
        int in = wrong ? (input[s][i] ^ 5) & 7 : input[s][i], k = in & 3, act = 0;
        if ((in & 4) && !w->want[k] && t - w->did[k] > 300) w->want[k] = t;
        for (int j = 0; j < 4; j++) if (w->want[j] && t - w->want[j] >= 100) { act = j + 1; w->did[j] = t; w->want[j] = 0; w->by[j] = in; w->ev[j]++; }
        struct jump *g = &g_jump[i];
        if (in == 7 && t < g->end && t >= g->t) { g->end = t; act += 8; }              /* he lands */
        r = (r ^ (act | (t < g->end) << 8 | w->by[k] << 9)) * 16777619u;
        r = (r ^ w->did[k]) * 16777619u; r = (r ^ w->ev[k]) * 16777619u;
    }
    return r;
}
static void begin(void) { memset(g_fa, 0, sizeof(g_fa)); g_fa_n = 0; for (int i = 0; i < 16; i++) { g_jump[i].t = i < WHO ? 1000 + i * 3000 : 0; g_jump[i].end = g_jump[i].t ? g_jump[i].t + 100000 : 0; } keep_reset(); }
static int run(int back) {
    int bad = 0, redone = 0;
    for (int at = 0; at < STEPS;) {
        int n = 1 + rand() % 3, from = at;
        if (back && at > 8) { int b = rand() % 6; if (rand() % 400 == 0) b = 60; if (b > at) b = 0; from = at - b; redone += b > 0; }
        g_sim_run++;
        for (int s = from; s < at + n && s < STEPS; s++) {
            keep_work(1000 + s * 33); keep_work(1000 + s * 33);       /* (more than one piece of work at a time) */
            uint32_t r = step(s, back && s >= at && rand() % 2);      /* new steps: perhaps without the other's input yet */
            if (!back) ref[s][0] = r;
            else if (s < at - 5 && r != ref[s][0] && bad++ < 3) printf("FAILED: step %d\n", s);
        }
        if (back) {                                /* all input is there now: from the first wrong step on again */
            int f = at > 5 ? at - 5 : 0; if (f > from) f = from;
            g_sim_run++;
            for (int s = f; s < at + n && s < STEPS; s++) { keep_work(1000 + s * 33); uint32_t r = step(s, 0); if (r != ref[s][0] && bad++ < 3) printf("FAILED: step %d is another one\n", s); }
        }
        at += n;
    }
    if (back && redone < STEPS / 8) { printf("FAILED: went back only %d times\n", redone); bad++; }
    return bad;
}
int main(void) {
    int bad = 0;
    for (int r = 0; r < 12 && !bad; r++) {
        srand(r + 1);
        for (int s = 0; s < STEPS; s++) for (int i = 0; i < WHO; i++) input[s][i] = rand() % 5 ? 0 : rand() % 8;
        begin(); run(0); begin(); bad += run(1);
    }
    if (!bad) printf("OK: keep, 12 fights of %d steps\n", STEPS);
    return bad != 0;
}
