/* test_clothfix.c: src/features/clothfix.c against the GAME'S OWN MACHINE CODE (the exe loaded as data-only image):
 * the same random sets of cloth pieces are grouped by the game's FUN_142bf0990 alone and with our index; the groups must be
 * byte for byte the same, and in check mode every single answer too. Then the time for a big set. */
#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
static uint8_t *g_game_base;
static void console_print(void *c, const char *t) { (void)c; printf("%s\n", t); }
#define install_detour_to(first, ...) install_detour(__VA_ARGS__)
static void *install_detour(uint8_t *t, const uint8_t *e, size_t n, void *h, const char *nm) {   /* like version_proxy.c's */
    if (memcmp(t, e, n)) { printf("FAIL  %s: unexpected bytes\n", nm); return NULL; }
    static uint8_t *near_; static size_t used;
    for (uintptr_t a = (uintptr_t)t & ~0xFFFFull; !near_ && a > (uintptr_t)t - 0x70000000; a -= 0x10000) near_ = VirtualAlloc((void *)a, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    uint8_t *s = near_ + used; used += 64;
    s[0] = 0xFF; s[1] = 0x25; memset(s + 2, 0, 4); memcpy(s + 6, &h, 8);
    uint8_t *tr = s + 32; memcpy(tr, t, n); tr[n] = 0xFF; tr[n + 1] = 0x25; memset(tr + n + 2, 0, 4); void *bk = t + n; memcpy(tr + n + 6, &bk, 8);
    DWORD o; VirtualProtect(t, 16, PAGE_EXECUTE_READWRITE, &o);
    int32_t r = (int32_t)(s - (t + 5)); t[0] = 0xE9; memcpy(t + 1, &r, 4);
    return tr;
}
#include "gameexe.h"
#include "clothfix.c"
/* the allocator the game's code calls: object -> vtable { ?, alloc, realloc, free } */
static void *al_a(void *t, uint64_t n, uint64_t al) { (void)t; (void)al; return _aligned_malloc(n, 16); }
static void *al_r(void *t, void *p, uint64_t n, uint64_t al) { (void)t; (void)al; return _aligned_realloc(p, n, 16); }
static void al_f(void *t, void *p) { (void)t; _aligned_free(p); }
static void *g_vt[8] = { 0, al_a, al_r, al_f }; static void **g_al = g_vt;
static uint32_t rs = 1; static uint32_t rnd(uint32_t n) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs % n; }
#define MAXP 4096
static uint8_t g_piece[MAXP][0x200], g_item[MAXP][0xC0], g_part[MAXP][3 * 0xB0], g_tie[MAXP][6][0x10]; static void *g_ties[MAXP][6];
static void make(int n, int link) {                             /* n pieces; owners = other pieces' "to" marks */
    memset(g_piece, 0, sizeof(g_piece)); memset(g_item, 0, sizeof(g_item)); memset(g_part, 0, sizeof(g_part));
    for (int i = 0; i < n; i++) {
        *(void **)g_item[i] = g_piece[i]; *(void **)(g_item[i] + 8) = g_part[i];
        uint32_t np = rnd(4); *(uint32_t *)(g_item[i] + 0x10) = np;
        for (uint32_t k = 0; k < np; k++) { *(int *)(g_part[i] + k * 0xB0 + 0x10) = rnd(100) < 5 ? 5 : (int)rnd(5); *(void **)(g_part[i] + k * 0xB0 + 0xA0) = g_piece[rnd(n + 3) % MAXP]; }
        if ((int)rnd(100) < link) *(uint64_t *)(g_piece[i] + 0x50) = 0x10000 + 16 * rnd(n);
        uint32_t nt = rnd(6); *(uint32_t *)(g_piece[i] + 0x1F0) = nt; *(void **)(g_piece[i] + 0x1E8) = g_ties[i];
        for (uint32_t t = 0; t < nt; t++) { g_ties[i][t] = g_tie[i][t]; *(uint64_t *)(g_tie[i][t] + 8) = 0x10000 + 16 * rnd((int)rnd(4) ? n * 4 : n); }
    }
}
struct grp { void **it; uint32_t n, cap; void *in[4]; uint8_t pad[8]; void *map; };
struct sys { uint8_t b[0x80]; };
#define MAPINIT ((void (*)(uint8_t *, int))(g_game_base + 0x02762200))
#define MAPADD ((void (*)(uint8_t *, uint8_t *, uint16_t *))(g_game_base + 0x027620F0))
static void build(struct sys *s, int n) {                       /* as FUN_142bf0470 does: one group and one table entry each */
    memset(s, 0, sizeof(*s));
    struct grp *g = _aligned_malloc(0x40 * (n + 1), 16); memset(g, 0, 0x40 * (n + 1));
    uint8_t *map = s->b + 0x38;
    MAPINIT(map, 0x100);
    for (int i = 0; i < n; i++) {
        g[i].it = g[i].in; g[i].cap = 4; g[i].n = 1; g[i].in[0] = g_item[i]; g[i].map = map;
        uint16_t v[2] = { (uint16_t)i, 0 }; MAPADD(map, g_item[i], v);
    }
    *(void **)(s->b + 0x20) = g; *(uint32_t *)(s->b + 0x28) = n; *(uint32_t *)(s->b + 0x2C) = n + 1;
}
static int same(struct sys *a, struct sys *b, int n) {
    if (*(uint32_t *)(a->b + 0x28) != *(uint32_t *)(b->b + 0x28)) return 0;
    struct grp *x = *(void **)(a->b + 0x20), *y = *(void **)(b->b + 0x20);
    for (uint32_t i = 0; i < *(uint32_t *)(a->b + 0x28); i++) if (x[i].n != y[i].n || memcmp(x[i].it, y[i].it, 8 * x[i].n)) return 0;
    return !memcmp(*(void **)(a->b + 0x48), *(void **)(b->b + 0x48), 4 * n);      /* the group numbers in the table */
}
static double ms(void) { LARGE_INTEGER f, t; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t); return 1000.0 * t.QuadPart / f.QuadPart; }
int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    if (!(g_game_base = load_game_exe())) return 1;
    DWORD o; VirtualProtect(g_game_base + 0x0474C630, 8, PAGE_READWRITE, &o); *(void **)(g_game_base + 0x0474C630) = &g_al;
    clothfix_install(g_game_base);
    if (!orig_ClothMerge) { printf("FAIL  not installed\n"); return 1; }
    int bad = 0; long merged = 0;
    for (int t = 0; t < 3000 && !bad; t++) {
        int n = 8 + rnd(t % 10 ? 60 : 300); make(n, rnd(101));
        struct sys a, b, c; build(&a, n); build(&b, n); build(&c, n);
        g_cf_mode = 0; hook_ClothMerge(a.b);
        g_cf_mode = 1; hook_ClothMerge(b.b);
        g_cf_mode = 2; hook_ClothMerge(c.b);
        merged += n - *(uint32_t *)(a.b + 0x28);
        if (!same(&a, &b, n) || !same(&a, &c, n)) { printf("FAIL  set %d (%d pieces): other groups\n", t, n); bad = 1; }
        if (g_cf_bad) { printf("FAIL  set %d: %ld answers differ\n", t, (long)g_cf_bad); bad = 1; }
    }
    if (!g_cf_runs || merged < 1000) { printf("FAIL  nothing was merged (%ld)\n", merged); bad = 1; }
    double tm[2];
    make(500, 60);
    for (int m = 0; m < 2; m++) { struct sys a; build(&a, 500); g_cf_mode = m; double t0 = ms(); hook_ClothMerge(a.b); tm[m] = ms() - t0; }
    printf(bad ? "FAILED\n" : "clothfix: all ok (3000 sets, %ld merges, %ld single answers the same as the game's code; 500 pieces: game %.2f ms, with the index %.2f ms)\n", merged, (long)g_cf_calls, tm[0], tm[1]);
    return bad;
}
