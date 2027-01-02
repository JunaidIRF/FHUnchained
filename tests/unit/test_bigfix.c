/* test_bigfix.c: the revenge list guard (src/features/bigfix.c) around a copy of the game's own add (FUN_1414fe590, same logic), with
 * memory after the list checked. Random hits by up to 32 attackers. Prints ok / FAIL. */
#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
static uint8_t *g_game_base;
static void conlog(const char *f, ...) { (void)f; }
static int rd_ok(const void *p, size_t n) { (void)p; (void)n; return 1; }
static void console_print(void *c, const char *t) { (void)c; (void)t; }
#define install_detour_to(first, ...) install_detour(__VA_ARGS__)
static void *install_detour(uint8_t *t, const uint8_t *e, size_t n, void *h, const char *nm) { (void)t; (void)e; (void)n; (void)h; (void)nm; return NULL; }
#include "bigfix.c"
static int g_accept = 1; static uint64_t g_id; static const uint32_t WIN = 5000;
static uint8_t g_actor[0x200];
static uint64_t game_add(uint8_t *l, uint8_t *hit, uint8_t *t, uint64_t a, uint32_t now, uint64_t b) {   /* the game's code */
    (void)hit; (void)t; (void)a; (void)b;
    if (!g_accept) return 0;
    uint32_t lim = now < WIN ? WIN : now; int found = 0;
    for (int i = (int)l[0x60] - 1; i >= 0; i--) {
        uint8_t *e = l + 16 * i;
        if (*(uint64_t *)e == g_id) { found = 1; *(uint32_t *)(e + 8) = now; }
        else if (*(uint32_t *)(e + 8) < lim - WIN) { memcpy(e, l + 16 * (l[0x60] - 1), 16); l[0x60]--; memset(l + 16 * l[0x60], 0, 16); }
    }
    if (!found) { uint8_t *e = l + 16 * l[0x60]; *(uint64_t *)e = g_id; *(uint32_t *)(e + 8) = now; *(uint32_t *)(e + 12) = 0x7FF6; l[0x60]++; }
    return 1;
}
static int g_released, g_down;
static void fake_release(void *o) { (void)o; g_released++; }
static uint32_t fake_down(uint8_t *c) { (void)c; g_down++; return 0; }
static int test_amd(void) {                                    /* two AMD chips: the second interface was never set */
    static void *vt[2] = { NULL, (void *)fake_release }; static void **obj = vt; uint8_t c[0x80];
    uint8_t *f = g_game_base + 0xA8ACD0; memcpy(f, "\x48\xB8", 2); *(void **)(f + 2) = (void *)fake_down; memcpy(f + 10, "\xFF\xE0", 2);      /* mov rax,fake_down / jmp rax */
    for (int k = 0; k < 4; k++) {
        memset(c, 0, sizeof(c)); g_released = g_down = 0;
        if (k & 1) *(void **)(c + 0x70) = &obj;
        if (k & 2) *(void **)(c + 0x78) = &obj;
        hook_AmdDown(c);
        if (g_released != (k & 1) + (k >> 1) || g_down != 1 || *(void **)(c + 0x70) || *(void **)(c + 0x78)) { printf("FAIL  AMD case %d: released %d, down %d\n", k, g_released, g_down); return 1; }
    }
    hook_AmdDown(NULL);
    return g_down != 1;
}
int main(void) {
    /* a fake game page: the "is this a fighter" function at +0x1525CA8 = mov rax,rcx / ret */
    g_game_base = VirtualAlloc(NULL, 0x1600000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    memcpy(g_game_base + 0x1525CA8, "\x48\x89\xC8\xC3", 4);
    static uint8_t handle[0x20], hit[0x100];
    *(uint32_t *)(handle + 0x10) = 0x100000; *(void **)(handle + 8) = g_actor; *(void **)(hit + 0x98) = handle;
    orig_RevengeAdd = game_add;
    int bad = test_amd(), without = 0;
    for (int run = 0; run < 2; run++) {                         /* 0 = the game alone (must break), 1 = with the guard */
        srand(7);
        uint8_t st[0x68 + 64]; memset(st, 0, sizeof(st)); memset(st + 0x61, 0xEE, sizeof(st) - 0x61);
        uint8_t ref[sizeof(st)]; memcpy(ref, st, sizeof(st));
        uint32_t now = 1000; uint64_t uniq = 0;
        for (int k = 0; k < 200000; k++) {
            now += rand() % 200; g_id = 0x31EC98C6CE458100ull + rand() % 32; *(uint64_t *)(g_actor + 0x1C8) = g_id; g_accept = rand() % 5 != 0;
            uint8_t before[0x61]; memcpy(before, st, sizeof(before));
            uint64_t r = run ? hook_RevengeAdd(st, hit, NULL, 0, now, 0) : game_add(st, hit, NULL, 0, now, 0);
            int broke = st[0x60] > RV_MAX || memcmp(st + 0x61, ref + 0x61, sizeof(st) - 0x61);
            if (!run) { if (broke) { without = k + 1; break; } continue; }
            if (broke) { printf("FAIL  hit %d: memory after the list changed (count %d)\n", k, st[0x60]); bad = 1; break; }
            if (!r && memcmp(st, before, sizeof(before))) { printf("FAIL  hit %d: not counted, but the list changed\n", k); bad = 1; break; }
            int seen = 0; for (int i = 0; i < st[0x60]; i++) seen += *(uint64_t *)(st + 16 * i) == g_id && *(uint32_t *)(st + 16 * i + 8) == now;
            if (r && seen != 1) { printf("FAIL  hit %d: the attacker is in the list %d times\n", k, seen); bad = 1; break; }
            uniq += st[0x60] == RV_MAX;
        }
        if (run && !uniq) { printf("FAIL  the list was never full\n"); bad = 1; }
    }
    if (!without) { printf("FAIL  the game's own code should overflow in this test\n"); bad = 1; }
    printf(bad ? "FAILED\n" : "bigfix: all ok (the game alone broke at hit %d; with the guard 200000 hits fine, a 7th attacker %ld times)\n", without, (long)g_rv_full);
    return bad;
}
