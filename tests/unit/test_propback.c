/* test_propback.c: src/features/propback.c: a PC whose fight goes back a few steps again and again must have the same solid parts, places and wall lines in every step as one whose fight never does.
 * Random changes of 6 objects (in, moved, out), each in its own step; the game's two functions for bodies are replaced by a list. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#define PROPS_MAX 6
#define PROP_BODIES 3
#define WALL_MAX 2
#define SCANS_MAX 4
#define FHU_PROP_WALL 9
#define FHU_PROP_SPIKES 8
static uint8_t *g_game_base;
static void conlog(const char *f, ...) { (void)f; }
struct prop_body { uint8_t *like; void *none; uint32_t id, pad; void *shape; };
struct prop_put { float x, y, z, heading, scale, box[6], lo[2], hi[2], zz[2]; int nbody; };
struct walls { int rect; };
static struct prop { int num, want, ladder, nbody; float scale, lo[2], hi[2], model[6], box[6]; volatile LONG solid; struct prop_body body[PROP_BODIES]; _Alignas(16) uint8_t like[PROP_BODIES][0xD0]; volatile uint32_t scan, scan_from; volatile LONG grounded;
    struct prop_put made, put; } g_props[PROPS_MAX];
static int g_props_n = PROPS_MAX;
static volatile uint32_t g_prop_changed; static volatile LONG g_scan_n, g_scan_due, g_line_ver;
static void *volatile g_prop_fight = (void *)1;
static float g_line_at[PROPS_MAX][WALL_MAX * 2][3];
static struct line_set { volatile LONG on; int n; float x, y, r, low, top; _Alignas(8) uint8_t line[WALL_MAX][0x58]; } g_line[PROPS_MAX];
static struct { uint32_t ver, when; } g_pl[PROPS_MAX];
static uint32_t g_top; static uint32_t sim_seen(void) { return g_top; }
static int pl_active(void) { return 1; }
static int pl_due(int i, uint32_t now) { return g_pl[i].when && now >= g_pl[i].when; }
static const struct walls *walls_of(const struct prop *p) { static struct walls w; (void)p; return &w; }
static void prop_walls(int i, const struct walls *w) { (void)w; g_line[i].on = 3; g_line_at[i][0][0] = g_props[i].put.x; }
static void prop_ladder_lines(int i) { g_line[i].on = 2; }
static uint32_t bits_sum(uint32_t h, const void *p, size_t n) { (void)p; (void)n; return h; }
static void prop_lines(int i, int on, uint32_t now) { g_line[i].on = 0; g_props[i].scan = on ? now + 200 : 0; g_props[i].grounded = 1; }
#include "../../src/features/propback.c"
static uint8_t g_comp[0x400];
static struct { uint32_t id; float at; } world[256]; static int nworld; static uint32_t next_id = 1;
static void game_in(struct prop_body *b, void *w) { (void)w; world[nworld].id = b->id = next_id++; memcpy(&world[nworld++].at, b->like + 0x40, 4); }
static void game_out(struct prop_body *b, void *w) { (void)w; for (int i = 0; i < nworld; i++) if (world[i].id == b->id) { world[i] = world[--nworld]; b->id = 0xffffff; return; } printf("FAILED: a body that isn't there\n"); exit(1); }
static void jump(uint32_t rva, void *to) { uint8_t *c = g_game_base + rva; c[0] = 0x48; c[1] = 0xB8; memcpy(c + 2, &to, 8); c[10] = 0xFF; c[11] = 0xE0; }
#define STEPS 6000
static struct ch { uint32_t t; int i, what, n; float x; } plan[1000]; static int nplan;
static int cmpf(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return (x > y) - (x < y); }
struct seen { int n; float at[64]; float put[PROPS_MAX]; int line[PROPS_MAX]; float lx[PROPS_MAX]; };
static void look(struct seen *s) {
    memset(s, 0, sizeof(*s)); s->n = nworld;
    for (int i = 0; i < nworld; i++) s->at[i] = world[i].at;
    qsort(s->at, nworld, 4, cmpf);
    for (int i = 0; i < PROPS_MAX; i++) { s->put[i] = g_props[i].put.nbody ? g_props[i].put.x : -1; s->line[i] = g_line[i].on; s->lx[i] = g_line[i].on ? g_line_at[i][0][0] : 0; }
}
static void prepare(const struct ch *c) {          /* the main thread, some time before the step */
    struct prop *p = &g_props[c->i];
    if (c->what & 1) {
        p->nbody = c->n;
        for (int k = 0; k < c->n; k++) {
            struct prop_body *b = &p->body[k]; uint8_t *comp = g_comp; float at = c->x + k * 0.25f;
            if (!b->like) b->id = 0xffffff;
            b->like = p->like[k]; memcpy(b->like + 0x40, &at, 4); memcpy(b->like + 0xC0, &comp, 8);
        }
        p->made.x = c->x; p->made.nbody = c->n;
    }
    g_pl[c->i].when = c->t; p->solid = c->what;
}
static struct seen ref[STEPS], got;
static int run(int back) {                         /* 0: the fight never goes back, and what each step had is kept */
    int bad = 0, at = 0, undone = 0;
    memset(g_props, 0, sizeof(g_props)); memset(g_line, 0, sizeof(g_line)); memset(g_pl, 0, sizeof(g_pl)); nworld = 0; g_top = 0; back_reset();
    for (int i = 0; i < PROPS_MAX; i++) { g_props[i].num = i + 1; g_props[i].want = 1; g_props[i].scale = 1; g_props[i].made.hi[0] = 1; }
    for (int s = 1; s < STEPS; s++) {
        uint32_t now = s * 33;
        if (now > g_top) g_top = now;
        while (at < nplan && plan[at].t < g_top + 600 && !back_near(plan[at].i) && !g_props[plan[at].i].solid) prepare(&plan[at++]);
        for (int k = 0; k < 3; k++) props_step(now);       /* every fighter asks */
        look(back ? &got : &ref[s]);
        if (back && memcmp(&got, &ref[s], sizeof(got)) && bad++ < 3) printf("FAILED: step %d is another one (%d and %d bodies)\n", s, got.n, ref[s].n);
        if (back && now == g_top && rand() % 3 == 0) { int n = 1 + rand() % 5; if (s > n) { s -= n; undone++; } }
    }
    if (back && undone < 1000) { printf("FAILED: went back only %d times\n", undone); bad++; }
    if (at < nplan - 3) { printf("FAILED: only %d of %d changes\n", at, nplan); bad++; }
    return bad;
}
int main(void) {
    g_game_base = VirtualAlloc(NULL, 0xC00000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    jump(0x00BE2404, (void *)game_in); jump(0x00BE2508, (void *)game_out);
    int bad = 0;
    for (int r = 0; r < 20 && !bad; r++) {
        srand(r + 1); nplan = 0;
        int in[PROPS_MAX] = { 0 }; uint32_t last[PROPS_MAX] = { 0 };
        for (uint32_t t = 40; t < STEPS - 60 && nplan < 1000; t += rand() % 12) {
            int i = rand() % PROPS_MAX;
            if (last[i] && t < last[i] + 40) continue;     /* 1.3 s between two changes of the same one */
            int what = !in[i] ? 3 : rand() % 3 ? 3 : 2;
            in[i] = what != 2; last[i] = t;
            plan[nplan++] = (struct ch){ t * 33, i, what, 1 + rand() % PROP_BODIES, 1.0f + rand() % 1000 };
        }
        run(0); bad += run(1);
    }
    if (!bad) printf("OK: propback, 20 fights of %d steps\n", STEPS);
    return bad != 0;
}
