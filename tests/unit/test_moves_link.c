/* Offline test of the move editor's LAN list encode/decode (moves.c), with stub helpers.
 * build: gcc -O1 -Wall -o test_moves_link.exe test_moves_link.c   (from this folder) */
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
static uint8_t *g_game_base = (uint8_t *)0x140000000ULL;
static volatile LONG g_link_role;
#define LINK_PEERS 32
static struct { volatile LONG ip; volatile ULONGLONG seen; } g_peers[LINK_PEERS];
static volatile ULONGLONG g_mv_host_at;
static volatile LONG g_mv_dirty = 1;
static void conlog(const char *fmt, ...) { va_list ap; va_start(ap, fmt); vprintf(fmt, ap); va_end(ap); printf("\n"); }
static int rd_ok(const void *p, size_t n) { (void)p; (void)n; return 1; }
static int g_test_in_match;                   /* test switch: "a match is running" */
static int mods_in_match(void) { return g_test_in_match; }
static uint32_t g_test_sim;
static uint32_t sim_time(void) { return g_test_sim; }
static uint32_t sim_seen(void) { return g_test_sim; }
static uint8_t *handle_obj(void *h) { (void)h; return NULL; }
#define install_detour_to(first, ...) install_detour(__VA_ARGS__)
static void *install_detour(uint8_t *t, const uint8_t *e, size_t n, void *h, const char *nm) { (void)t; (void)e; (void)n; (void)h; (void)nm; return NULL; }
static void mod_file(char *path, const char *name) { sprintf(path, "tmp_%s", name); }   /* tests/tmp_movesets */
static void offline_ini_path(char *path) { strcpy(path, "tmp_none.ini"); }      /* no such file: the changes are on */
static void console_print(void *c, const char *t) { (void)c; printf("console: %s\n", t); }
static char g_sent[64][1500]; static int g_sent_len[64], g_nsent;
static void link_send_all(const char *msg, int len) { memcpy(g_sent[g_nsent], msg, len); g_sent[g_nsent][len] = 0; g_sent_len[g_nsent++] = len; }
static uint64_t g_test_loads[32]; static int g_test_loads_n;    /* dl_load stub (dataload.c is not in the test) */
static int dl_load_inner(uint64_t h, uint64_t id) { (void)h; (void)id; return 1; }
static int dl_load(uint64_t id) { if (g_test_loads_n < 32) g_test_loads[g_test_loads_n++] = id; return 1; }
static int dl_waiting(void) { return 0; }
static void cache_check(const char *where) { (void)where; }
#include "moves.c"
static int mvc_fighters(uint64_t *out, int max) { (void)out; (void)max; return 0; }
static LONG mvg_match(void) { return 1; }
/* every part of a pass works on the places mvs_scan found: here each is called on its own */
static void t_scan(void) { mvs_scan(g_mv_cur, g_mv_cur_n, NULL, 0); }
#define mv_link_pass() (t_scan(), mv_link_pass())
#define mvr_pass() (t_scan(), mvr_pass())
#define mv_anim_pass() (t_scan(), mv_anim_pass())
#define md_pass() (t_scan(), md_pass())
static int om_install(void) { return 1; }                       /* oldmoves.c is not in the test */
static uint8_t *g_fk_endless;                                    /* a move without an end */
static uint8_t fk_timed(uint8_t *n) { return n != g_fk_endless; }
/* a function of the game at this rva in the fake image: goes to fn */
static void fk_fn(uint32_t rva, void *fn) {
    DWORD o; uint8_t *p = g_game_base + rva;
    VirtualProtect(p, 16, PAGE_EXECUTE_READWRITE, &o);
    p[0] = 0x48; p[1] = 0xB8; memcpy(p + 2, &fn, 8); p[10] = 0xFF; p[11] = 0xE0;      /* mov rax, fn / jmp rax */
}
static uint8_t *fk_handle(LONG refs);
static uint8_t *g_fk_h;                                          /* the handle the game gives for an object */
static uint8_t *fk_handle_of(void *mgr, uint8_t *obj) { (void)mgr; *(uint8_t **)g_fk_h = obj; InterlockedIncrement((volatile LONG *)(g_fk_h + 8)); return g_fk_h; }
static void fk_hfree(void *mgr, uint8_t *h) { (void)mgr; (void)h; }
static uint8_t *g_fk_state;
static uint8_t *fk_history(uint8_t *ring, uint8_t *now, uint32_t slot) { (void)ring; (void)now; return slot == 3 ? g_fk_state : NULL; }

/* Added links (movelink.c) on fake game objects: a fake image (vtables, "lea rax,[header]; ret" stubs, class
 * headers with sizes) and fake move nodes, links, timings, a composite condition with 2 children and a target
 * handle. Checks install, the condition copies bound to dst, window/clamp/force, reinstall when the line changes,
 * restore on node death and exact restore when the line goes away. */
static uint8_t g_fk_graph[0x100];                                /* the graph the fake moves are in */
static uint8_t *fk_obj(uint32_t vt_rva, size_t size) {
    uint8_t *o = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, size);
    *(uint8_t **)o = g_game_base + vt_rva;
    if (vt_rva == MV_RVA_NODE_VT) { *(uint8_t **)(o + 0x28) = g_fk_graph; *(uint32_t *)(o + 0x20) = 5; g_mv_rdy_ms = 0; }
    return o;
}
static void fk_class(uint32_t vt_rva, uint32_t stub_rva, uint32_t hdr_rva, uint32_t size) {
    uint8_t *b = g_game_base, *s = b + stub_rva;
    *(uint8_t **)(b + vt_rva + 7 * 8) = s;
    s[0] = 0x48; s[1] = 0x8D; s[2] = 0x05; s[7] = 0xC3;
    int32_t d = (int32_t)(hdr_rva - (stub_rva + 7)); memcpy(s + 3, &d, 4);
    *(uint32_t *)(b + hdr_rva + 0x50) = size;
}
static int test_link_install(void) {
    int bad = 0;
    uint8_t *img = VirtualAlloc(NULL, 0x6000000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!img) { printf("link install: no fake image\n"); return 1; }
    g_game_base = img; fk_fn(0x012060BC, fk_timed);
    enum { VT_BR = 0x1000, VT_TM = 0x1100, VT_COMP = 0x1200, VT_LEAF = 0x1300, HDR_LEAF = 0x400E000 };
    fk_class(VT_BR, 0x2000, MV_HDR_BRANCHING, 0x98);
    fk_class(VT_TM, 0x2010, MV_HDR_BR_TIMING, 0x30);
    fk_class(VT_COMP, 0x2020, MV_HDR_COMPOSITE, 0x30);
    fk_class(VT_LEAF, 0x2030, HDR_LEAF, 0x28);
    const uint64_t A = 0x45627382ULL, B = 0xd3748d2bULL;
    uint8_t *na = fk_obj(MV_RVA_NODE_VT, 0x500), *nb = fk_obj(MV_RVA_NODE_VT, 0x500), *tgt = fk_obj(MV_RVA_NODE_VT, 0x500);
    *(uint64_t *)(na + 0x18) = A; *(uint64_t *)(nb + 0x18) = B; *(uint64_t *)(tgt + 0x18) = 0xd3748e00ULL;
    *(int32_t *)(na + 0x2F0) = 20; *(int32_t *)(nb + 0x2F0) = 30;
    uint8_t *h = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, 0x10);     /* target handle: object, refcount 1 */
    *(uint8_t **)h = tgt; *(LONG *)(h + 8) = 1;
    uint8_t *l1 = fk_obj(VT_LEAF, 0x28), *l2 = fk_obj(VT_LEAF, 0x28), *c = fk_obj(VT_COMP, 0x30);
    *(uint64_t *)(l1 + 0x18) = 111; *(uint64_t *)(l2 + 0x18) = 222;
    uint8_t **ch = HeapAlloc(GetProcessHeap(), 0, 16); ch[0] = l1; ch[1] = l2;
    *(uint8_t ***)(c + 0x20) = ch; *(uint32_t *)(c + 0x28) = (2u << 14) | 2;
    *(uint8_t **)(c + 0x10) = *(uint8_t **)(l1 + 0x10) = *(uint8_t **)(l2 + 0x10) = nb + 0x58;
    uint8_t *tm = fk_obj(VT_TM, 0x30), *br = fk_obj(VT_BR, 0x98);
    *(int32_t *)(tm + 8) = 2; *(int32_t *)(tm + 0xC) = 1; *(int32_t *)(tm + 0x10) = 40; *(uint8_t **)(tm + 0x18) = nb;
    *(uint8_t **)(br + 0x38) = c; *(uint8_t **)(br + 0x48) = h; *(uint8_t **)(br + 0x50) = tgt;
    *(uint8_t **)(br + 0x58) = *(uint8_t **)(br + 0x88) = nb; *(uint8_t **)(br + 0x80) = tm;
    uint8_t **arr_b = HeapAlloc(GetProcessHeap(), 0, 16); arr_b[0] = br; arr_b[1] = br;
    *(uint8_t ***)(nb + 0x60) = arr_b; *(uint32_t *)(nb + 0x68) = (4u << 14) | 2;
    uint8_t **arr_a = HeapAlloc(GetProcessHeap(), 0, 16); arr_a[0] = (uint8_t *)0x1000; arr_a[1] = (uint8_t *)0x2000;
    uint32_t raw_a = (2u << 14) | 2 | (1u << 28);                     /* capacity 2 + a flag bit above */
    *(uint8_t ***)(na + 0x60) = arr_a; *(uint32_t *)(na + 0x68) = raw_a;
    /* per-link early-out masks (node +0x78, 0x48 a link, count +0x80): A's 0x11/0x22, B's 0xA0/0xB0 */
    uint8_t *m78a = HeapAlloc(GetProcessHeap(), 0, 2 * 0x48), *m78b = HeapAlloc(GetProcessHeap(), 0, 2 * 0x48);
    memset(m78a, 0x11, 0x48); memset(m78a + 0x48, 0x22, 0x48); memset(m78b, 0xA0, 0x48); memset(m78b + 0x48, 0xB0, 0x48);
    uint32_t raw80a = (2u << 14) | 2;
    *(uint8_t **)(na + 0x78) = m78a; *(uint32_t *)(na + 0x80) = raw80a;
    *(uint8_t **)(nb + 0x78) = m78b; *(uint32_t *)(nb + 0x80) = (2u << 14) | 2;
    uint8_t tmpl_copy[0x98], comp_copy[0x30]; memcpy(tmpl_copy, br, 0x98); memcpy(comp_copy, c, 0x30);
    mv_track(na); mv_track(nb); mv_track(tgt);
    g_mv_enabled = 1; g_link_role = 0;
    struct mv_xlink w = { A, B, 0, 0, 1, 9 };
    g_mvl_want_n = 0; mvl_put(g_mvl_want, &g_mvl_want_n, &w);
#define CHK(cond, what) do { if (!(cond)) { printf("link install: %s\n", what); bad = 1; } } while (0)
    mv_link_pass();
    uint8_t **arr = *(uint8_t ***)(na + 0x60); uint32_t raw = *(uint32_t *)(na + 0x68);
    CHK(arr != arr_a && (raw & 0x3FFF) == 3 && (raw & ~0x3FFFu) == (raw_a & ~0x3FFFu), "installed: new array, count 3, flags kept");
    CHK(arr[0] == arr_a[0] && arr[1] == arr_a[1], "old links kept in order");
    {
        uint8_t *m = *(uint8_t **)(na + 0x78), want[0x48];
        memset(want, 0xA0, 0x48);
        CHK(m != m78a && (*(uint32_t *)(na + 0x80) & 0x3FFF) == 3 && (*(uint32_t *)(na + 0x80) & ~0x3FFFu) == (raw80a & ~0x3FFFu) &&
            !memcmp(m, m78a, 2 * 0x48) && !memcmp(m + 2 * 0x48, want, 0x48), "early-out masks: one more entry, the template link's (k 0)");
    }
    uint8_t *cl = arr[2], *ct = *(uint8_t **)(cl + 0x80), *cc = *(uint8_t **)(cl + 0x38);
    CHK(cl != br && *(uint8_t **)(cl + 0x58) == na && *(uint8_t **)(cl + 0x88) == na && *(uint8_t **)(cl + 0x50) == tgt, "clone owner/target");
    CHK(ct != tm && *(uint8_t **)(ct + 0x18) == na && *(int32_t *)(ct + 0xC) == 1 && *(int32_t *)(ct + 0x10) == 9, "clone timing (dst, 1-9)");
    CHK(cc && cc != c && *(uint8_t **)(cc + 0x10) == na + 0x58, "condition copy bound to dst");
    uint8_t **cch = *(uint8_t ***)(cc + 0x20);
    CHK(cch && cch != ch && cch[0] != l1 && cch[1] != l2 && *(uint8_t **)(cch[0] + 0x10) == na + 0x58 &&
        *(uint8_t **)(cch[1] + 0x10) == na + 0x58 && *(uint64_t *)(cch[0] + 0x18) == 111 && *(uint64_t *)(cch[1] + 0x18) == 222,
        "children copied and bound to dst");
    CHK(!memcmp(tmpl_copy, br, 0x98) && !memcmp(comp_copy, c, 0x30) && *(uint8_t **)(l1 + 0x10) == nb + 0x58, "template untouched");
    CHK(*(LONG *)(h + 8) == 2, "target handle +1 reference");
    mv_link_pass();
    CHK(*(uint8_t ***)(na + 0x60) == arr && *(uint8_t **)(arr + 2) == cl, "unchanged line: kept as is");
    w.start = 2; w.end = 12; g_mvl_want_n = 0; mvl_put(g_mvl_want, &g_mvl_want_n, &w);
    mv_link_pass();
    arr = *(uint8_t ***)(na + 0x60); ct = *(uint8_t **)(arr[2] + 0x80);
    CHK(arr != arr_a && (*(uint32_t *)(na + 0x68) & 0x3FFF) == 3 && *(int32_t *)(ct + 0xC) == 2 && *(int32_t *)(ct + 0x10) == 12 &&
        *(LONG *)(h + 8) == 2 && g_mvl_inst_n == 1, "changed line: replaced in the same pass (2-12, still one reference)");
    w.start = w.end = -1; g_mvl_want_n = 0; mvl_put(g_mvl_want, &g_mvl_want_n, &w);
    mv_link_pass(); mv_link_pass();
    ct = *(uint8_t **)((*(uint8_t ***)(na + 0x60))[2] + 0x80);
    CHK(*(int32_t *)(ct + 0xC) == 1 && *(int32_t *)(ct + 0x10) == 20, "template window, end clamped to dst length");
    w.force = 1; g_mvl_want_n = 0; mvl_put(g_mvl_want, &g_mvl_want_n, &w);
    mv_link_pass(); mv_link_pass();
    cl = (*(uint8_t ***)(na + 0x60))[2]; ct = *(uint8_t **)(cl + 0x80);
    CHK(cl[0x78] == 1 && *(uint8_t **)(cl + 0x38) == c && *(int32_t *)(ct + 0xC) == 0 && *(int32_t *)(ct + 0x10) == 20, "force: whole move, condition bypassed");
    mvl_node_dying(na);
    CHK(*(uint8_t ***)(na + 0x60) == arr_a && *(uint32_t *)(na + 0x68) == raw_a && g_mvl_inst_n == 0 && *(LONG *)(h + 8) == 1, "node dying: restored");
    mv_link_pass();
    CHK(g_mvl_inst_n == 1, "still wanted: installed again");
    g_mvl_want_n = 0;
    mv_link_pass();
    CHK(*(uint8_t ***)(na + 0x60) == arr_a && *(uint32_t *)(na + 0x68) == raw_a && g_mvl_inst_n == 0 && *(LONG *)(h + 8) == 1,
        "line removed: exact restore");
    CHK(*(uint8_t **)(na + 0x78) == m78a && *(uint32_t *)(na + 0x80) == raw80a, "early-out masks restored");
    CHK(g_mvl_grave_n > 0, "freed blocks wait in the graveyard");
    /* several added links on one move: B's links 0 and 1, and a line with no such link (5: skipped) */
    struct mv_xlink w0 = { A, B, 0, 0, -1, -1 }, w1 = { A, B, 1, 0, 3, 7 }, w5 = { A, B, 5, 0, -1, -1 };
    g_mvl_want_n = 0; mvl_put(g_mvl_want, &g_mvl_want_n, &w0); mvl_put(g_mvl_want, &g_mvl_want_n, &w1); mvl_put(g_mvl_want, &g_mvl_want_n, &w5);
    mv_link_pass();
    arr = *(uint8_t ***)(na + 0x60);
    CHK(g_mvl_want_n == 3 && (*(uint32_t *)(na + 0x68) & 0x3FFF) == 4 && arr[0] == arr_a[0] && arr[1] == arr_a[1] && arr[2] != arr[3] &&
        *(int32_t *)(*(uint8_t **)(arr[3] + 0x80) + 0xC) == 3 && *(LONG *)(h + 8) == 3 && g_mvl_inst_n == 1 && g_mvl_inst[0].nc == 2,
        "two links on one move (count 4), the missing one skipped");
    uint8_t **arr2 = arr;
    mv_link_pass();
    CHK(*(uint8_t ***)(na + 0x60) == arr2, "unchanged lines (one of them not possible): no reinstall every pass");
    mvl_del(g_mvl_want, &g_mvl_want_n, A, B, 0);
    mv_link_pass();
    CHK(g_mvl_want_n == 2 && (*(uint32_t *)(na + 0x68) & 0x3FFF) == 3 && g_mvl_inst[0].nc == 1 && g_mvl_inst[0].w[0].k == 1 && *(LONG *)(h + 8) == 2,
        "one line removed: the other stays");
    mvl_node_dying(nb);
    CHK(*(uint8_t ***)(na + 0x60) == arr_a && *(uint32_t *)(na + 0x68) == raw_a && g_mvl_inst_n == 0 && *(LONG *)(h + 8) == 1, "template node dying: restored");
    mv_link_pass();
    CHK(g_mvl_inst_n == 1 && (*(uint32_t *)(na + 0x68) & 0x3FFF) == 3, "template still loaded: back");
    CHK(mvl_del(g_mvl_want, &g_mvl_want_n, A, 0, 0) == 2 && g_mvl_want_n == 0, "unlink a move: all its lines");
    mv_link_pass();
    CHK(*(uint8_t ***)(na + 0x60) == arr_a && *(uint32_t *)(na + 0x68) == raw_a && g_mvl_inst_n == 0 && *(LONG *)(h + 8) == 1, "all removed: exact restore");
    /* speed on a move with an added link, the link removed, then the speed undone: the speed only sees the game's
     * links, so its list of values is the same with or without the link and the undo is exact */
    g_mvl_want_n = 0; mvl_put(g_mvl_want, &g_mvl_want_n, &w0);
    mv_link_pass();
    uint8_t **oarr = NULL;
    CHK((*(uint32_t *)(na + 0x68) & 0x3FFF) == 3 && mvl_own_links(na, &oarr) == 2 && oarr == arr_a && mv_link_timing(na, 2) == NULL,
        "own links: the game's array, the added one not counted");
    int sp1 = mv_apply_speed(na, A, 50.0f, 0);
    CHK(sp1 > 0 && *(int32_t *)(na + 0x2F0) == 40, "speed 50 on the move: length 20 -> 40");
    g_mvl_want_n = 0;
    mv_link_pass();
    int sp2 = mv_apply_speed(na, A, 100.0f, 1);
    CHK(sp2 > 0 && *(int32_t *)(na + 0x2F0) == 20 && *(uint32_t *)(na + 0x68) == raw_a, "link removed, speed undone: length back to 20");
    /* the move's speed (an edit in effect) scales a copied window; a window typed in the line stays; a speed change reinstalls */
    g_mv_cur[0].id = A; g_mv_cur[0].field = (uint8_t)mv_field_index("speed"); g_mv_cur[0].val = 50.0f; g_mv_cur_n = 1;
    g_mvl_want_n = 0; mvl_put(g_mvl_want, &g_mvl_want_n, &w0);
    mv_link_pass();
    ct = *(uint8_t **)((*(uint8_t ***)(na + 0x60))[2] + 0x80);
    CHK(*(int32_t *)(ct + 0xC) == 2 && *(int32_t *)(ct + 0x10) == 20, "speed 50: the copied window 1-40 -> 2-80, cut at the length (20)");
    struct mv_xlink wt = { A, B, 0, 0, 3, 7 };
    g_mvl_want_n = 0; mvl_put(g_mvl_want, &g_mvl_want_n, &wt);
    mv_link_pass();
    ct = *(uint8_t **)((*(uint8_t ***)(na + 0x60))[2] + 0x80);
    CHK(*(int32_t *)(ct + 0xC) == 3 && *(int32_t *)(ct + 0x10) == 7, "speed 50: a typed window stays 3-7");
    g_mvl_want_n = 0; mvl_put(g_mvl_want, &g_mvl_want_n, &w0);
    mv_link_pass();
    g_mv_cur_n = 0;
    mv_link_pass();
    ct = *(uint8_t **)((*(uint8_t ***)(na + 0x60))[2] + 0x80);
    CHK(*(int32_t *)(ct + 0xC) == 1 && *(int32_t *)(ct + 0x10) == 20 && g_mvl_inst[0].pct == 100.0f, "speed gone: reinstalled at 100 (1-20)");
    g_mvl_want_n = 0; mv_link_pass();
    /* a move the game is still setting up is left alone: a link that isn't bound to it yet, no graph yet, or bound only just now */
    mvl_put(g_mvl_want, &g_mvl_want_n, &w0);
    arr_a[1] = fk_obj(VT_BR, 0x98); g_mv_dirty = 0; mv_link_pass(); CHK(*(uint32_t *)(na + 0x68) == raw_a && !g_mvl_inst_n && g_mv_dirty, "a link not bound yet: waits, and asks again");
    arr_a[1] = (uint8_t *)0x2000; *(uint8_t **)(na + 0x28) = NULL; mv_link_pass(); CHK(*(uint32_t *)(na + 0x68) == raw_a && !g_mvl_inst_n, "not in a graph yet: waits");
    *(uint8_t **)(na + 0x28) = g_fk_graph; mv_not_ready(na); g_mv_rdy_ms = 60; mv_link_pass(); CHK(*(uint32_t *)(na + 0x68) == raw_a && !g_mvl_inst_n, "bound only just now: waits");
    Sleep(90); mv_link_pass(); g_mv_rdy_ms = 0; CHK((*(uint32_t *)(na + 0x68) & 0x3FFF) == 3, "ready: installed");
    g_mvl_want_n = 0; mv_link_pass();
    /* a button of our own: before the move's links, the copied one after them, the masks along; no condition but the button */
    fk_fn(0x0076C6E8, fk_handle_of); fk_fn(MV_RVA_HFREE, fk_hfree); g_fk_h = fk_handle(0);
    *(uint8_t **)(nb + 0x318) = fk_handle(2); *(uint8_t **)(na + 0x318) = fk_handle(2);
    struct mv_xlink wb;
    CHK(mvl_add_parse("add 45627382 d3748d2b guardbreak 6 15 ; x", &wb) == 1 && wb.dst == A && wb.tmpl == B && wb.k == -3 && wb.start == 6 && wb.end == 15, "add line");
    CHK(mvl_add_parse("add 1 2 heavy_l", &wb) == 1 && wb.start == 0 && wb.end == 9999 && mvl_add_parse("add 1 2 jump", &wb) == -1 && mvl_add_parse("add 1 2 light 5", &wb) == -1 && mvl_add_parse("added 1", &wb) == 0, "other add lines");
    mvl_add_parse("add 45627382 d3748d2b guardbreak 6 15", &wb);
    mvl_put(g_mvl_want, &g_mvl_want_n, &w0); mvl_put(g_mvl_want, &g_mvl_want_n, &wb);
    mv_link_pass();
    arr = *(uint8_t ***)(na + 0x60); cl = arr[0]; cc = *(uint8_t **)(cl + 0x38); ct = *(uint8_t **)(cl + 0x80);
    uint8_t *mk = *(uint8_t **)(na + 0x78);
    CHK((*(uint32_t *)(na + 0x68) & 0x3FFF) == 4 && arr[1] == arr_a[0] && arr[2] == arr_a[1] && *(uint8_t **)(arr[3] + 0x50) == tgt, "button, the move's two, the copied one");
    CHK(mk[0] == 0xFF && !memcmp(mk + 0x48, m78a, 2 * 0x48) && mk[3 * 0x48] == 0xA0 && (*(uint32_t *)(na + 0x80) & 0x3FFF) == 4, "the masks in the same order, the button's always open");
    CHK(*(uint8_t **)(cl + 0x50) == nb && *(uint8_t **)(cl + 0x58) == na && *(uint8_t **)(cl + 0x88) == na && *(uint32_t *)(cl + 0x40) == 0 && *(LONG *)(g_fk_h + 8) == 1, "goes to the other move, one reference");
    CHK(*(int32_t *)(ct + 8) == 2 && *(int32_t *)(ct + 0xC) == 6 && *(int32_t *)(ct + 0x10) == 15 && *(int32_t *)(ct + 0x20) == 0 && *(uint8_t **)(ct + 0x18) == na, "its window, taken at once");
    CHK(cc && *(uint8_t **)cc == g_game_base + MV_VT_INPUTCOND && *(uint32_t *)(cc + 0x40) == 1 && *(uint8_t **)(cc + 0x10) == na + 0x58 && !cc[0xC], "asks for the guardbreak");
    { int other = 0; for (int o = 0x18; o < 0xC8; o += 4) other += o != 0x40 && *(uint32_t *)(cc + o); CHK(!other, "and for nothing else"); }
    uint8_t **keep = arr; mv_link_pass(); CHK(*(uint8_t ***)(na + 0x60) == keep, "unchanged: no reinstall");
    mvl_node_dying(nb); CHK(*(uint8_t ***)(na + 0x60) == arr_a && *(LONG *)(g_fk_h + 8) == 0 && *(uint8_t **)(na + 0x78) == m78a, "its move goes away: as it was");
    g_fk_endless = na; mv_link_pass(); arr = *(uint8_t ***)(na + 0x60);
    CHK((*(uint32_t *)(na + 0x68) & 0x3FFF) == 4 && !*(uint8_t **)(arr[0] + 0x80) && !*(uint8_t **)(arr[3] + 0x80), "a move without an end: links without a timing");
    g_fk_endless = NULL;
    /* the game makes the masks when our button and link are in already: its own two are back at their places after */
    g_mvl_want_n = 0; mv_link_pass(); *(uint32_t *)(na + 0x80) = 2u << 14; mvl_put(g_mvl_want, &g_mvl_want_n, &w0); mvl_put(g_mvl_want, &g_mvl_want_n, &wb); mv_link_pass();
    { uint8_t *m4 = HeapAlloc(GetProcessHeap(), 0, 4 * 0x48); for (int k = 0; k < 4; k++) memset(m4 + k * 0x48, k + 1, 0x48);
      *(uint8_t **)(na + 0x78) = m4; *(uint32_t *)(na + 0x80) = (4u << 14) | 4; g_mvl_want_n = 0; mv_link_pass();
      CHK((*(uint32_t *)(na + 0x80) & 0x3FFF) == 2 && m4[0] == 2 && m4[0x48] == 3, "masks made by the game with ours in: the own ones again"); }
    *(uint8_t **)(na + 0x78) = m78a; *(uint32_t *)(na + 0x80) = raw80a; mvl_put(g_mvl_want, &g_mvl_want_n, &w0); mvl_put(g_mvl_want, &g_mvl_want_n, &wb);
    g_mvl_want_n = 0; mv_link_pass(); CHK(*(uint32_t *)(na + 0x68) == raw_a && !g_mvl_inst_n, "button taken away: exact restore");
#undef CHK
    mv_untrack(na); mv_untrack(nb); mv_untrack(tgt);
    g_game_base = (uint8_t *)0x140000000ULL;
    if (!bad) printf("added links install/restore ok\n");
    return bad;
}

/* Animation copies (moveanim.c) on fake nodes and handles: install (dst +0x318 = src handle, +1 reference),
 * nothing on an unchanged pass, the src handle changing, the src node dying, a chain A <- B <- C, exact undo.
 * Handle counts stay above 0, so the game's free function is never called. */
static uint8_t *fk_handle(LONG refs) {
    uint8_t *h = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, 0x10);
    *(uint8_t **)h = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, 16); *(LONG *)(h + 8) = refs;
    return h;
}
static uint8_t *fk_node(uint64_t id, uint8_t *group) {
    uint8_t *n = fk_obj(MV_RVA_NODE_VT, 0x500);
    *(uint64_t *)(n + 0x18) = id; *(uint8_t **)(n + 0x318) = group;
    mv_track(n);
    return n;
}
static int test_anim_install(void) {
    int bad = 0;
    uint8_t *img = VirtualAlloc(NULL, 0x6000000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!img) { printf("anim install: no fake image\n"); return 1; }
    g_game_base = img; fk_fn(0x012060BC, fk_timed);
    uint8_t *ha = fk_handle(5), *hb = fk_handle(3), *hc = fk_handle(4), *hb2 = fk_handle(2);
    uint8_t *na = fk_node(0xA1, ha), *nb = fk_node(0xB1, hb), *nc = fk_node(0xC1, hc);
    g_mv_enabled = 1; g_link_role = 0; g_mva_own_n = g_mva_mod_n = 0;
#define R(h) (*(LONG *)((h) + 8))
#define G(n) (*(uint8_t **)((n) + 0x318))
#define CHK(cond, what) do { if (!(cond)) { printf("anim install: %s\n", what); bad = 1; } } while (0)
    mva_put(g_mva_own, &g_mva_own_n, 0xA1, 0xB1);
    mv_anim_pass();
    CHK(G(na) == hb && R(hb) == 4 && R(ha) == 5 && g_mva_inst_n == 1, "A <- B installed, B's handle +1, A's own kept");
    CHK(mv_anim_pass() == 0 && G(na) == hb && R(hb) == 4, "unchanged pass: nothing");
    G(nb) = hb2;                                     /* B's group handle changes (reloaded) */
    mv_anim_pass();
    CHK(G(na) == hb2 && R(hb2) == 3 && R(hb) == 3, "src handle changed: follows it, old one released");
    mv_anim_node_dying(nb);                          /* B's node goes away: A must not keep B's group */
    CHK(G(na) == ha && R(hb2) == 2 && g_mva_inst_n == 0, "src node dying: A restored");
    mv_untrack(nb);
    mv_anim_pass();
    CHK(G(na) == ha && g_mva_inst_n == 0, "src not loaded: A plays its own");
    mv_track(nb);
    mva_put(g_mva_own, &g_mva_own_n, 0xB1, 0xC1);    /* chain: A <- B <- C */
    mv_anim_pass(); mv_anim_pass();
    CHK(G(nb) == hc && G(na) == hc && R(hc) == 6 && R(hb) == 3 && g_mva_inst_n == 2, "chain settles: A and B play C");
    mv_anim_node_dying(na);                          /* dst A dies: its own handle back, C's reference released */
    CHK(G(na) == ha && R(hc) == 5 && g_mva_inst_n == 1 && G(nb) == hc, "dst dying: restored, the other copy stays");
    mv_untrack(na);
    g_mva_own_n = 0;
    mv_anim_pass();
    CHK(G(nb) == hb2 && R(hb) == 3 && R(hc) == 4 && R(ha) == 5 && R(hb2) == 2 && g_mva_inst_n == 0, "all removed: exact restore");
#undef R
#undef G
#undef CHK
    mv_untrack(nb); mv_untrack(nc);
    g_game_base = (uint8_t *)0x140000000ULL;
    if (!bad) printf("animation copies install/restore ok\n");
    return bad;
}

/* API version 4 (movelink.c mods part) on fake nodes + the real movedb.json (loaded by the names test): move_links,
 * move_add_feint (same-side heavy; the top heavy when that side's heavy is not loaded), move_add_feints, the mods'
 * lines on top of the files' lines, unlink, clear, the 256 limit, a PC that joined. */
static uint8_t *fk_branch(uint8_t *target, int type, int start, int end) {
    uint8_t *tm = fk_obj(0x1100, 0x30), *br = fk_obj(0x1000, 0x98);
    *(int32_t *)(tm + 8) = type; *(int32_t *)(tm + 0xC) = start; *(int32_t *)(tm + 0x10) = end;
    *(uint8_t **)(br + 0x80) = tm; *(uint8_t **)(br + 0x50) = target;
    return br;
}
static void fk_links(uint8_t *n, int len, uint8_t *b0, uint8_t *b1) {
    uint8_t **arr = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, 16); int c = 0;
    if (b0) { arr[c++] = b0; *(uint8_t **)(b0 + 0x58) = n; }
    if (b1) { arr[c++] = b1; *(uint8_t **)(b1 + 0x58) = n; }
    *(uint8_t ***)(n + 0x60) = arr; *(uint32_t *)(n + 0x68) = (2u << 14) | c; *(int32_t *)(n + 0x2F0) = len;
}
static int test_link_api(void) {
    int bad = 0;
    if (!mvdb_ready()) { printf("link api: no movedb\n"); return 1; }
    uint8_t *img = VirtualAlloc(NULL, 0x6000000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!img) { printf("link api: no fake image\n"); return 1; }
    g_game_base = img; fk_fn(0x012060BC, fk_timed);
    fk_class(0x1000, 0x2000, MV_HDR_BRANCHING, 0x98);
    fk_class(0x1100, 0x2010, MV_HDR_BR_TIMING, 0x30);
    const uint64_t LL = 0x45627382ULL, RL = 0x45627228ULL, LH = 0xd3748d2bULL, TH = 0xd3748d91ULL;
    uint64_t LHF = mvdb_lookup("Warden", "Attack_LH_Feint"), THF = mvdb_lookup("Warden", "Attack_TH_Feint"), GB = mvdb_lookup("Warden", "Guardbreak_Attempt");
    uint8_t *other = fk_node(0x45627384ULL, NULL), *flh = fk_node(LHF, NULL), *fth = fk_node(THF, NULL);
    uint8_t *ll = fk_node(LL, NULL), *rl = fk_node(RL, NULL), *lh = fk_node(LH, NULL), *th = fk_node(TH, NULL), *gb = GB ? fk_node(GB, NULL) : NULL;
    fk_links(ll, 18, fk_branch(other, 2, 12, 18), NULL);
    uint8_t *rl_cond = fk_branch(other, 2, 3, 12);            /* a conditioned own link (counter success): ignored by the cut */
    *(uint8_t **)(rl_cond + 0x38) = fk_obj(0x1000, 0x20);
    fk_links(rl, 18, fk_branch(other, 2, 12, 18), rl_cond);   /* the hit link opens at 12 */
    fk_links(lh, 27, fk_branch(flh, 2, 1, 12), fk_branch(other, 2, 21, 27));
    fk_links(th, 30, fk_branch(fth, 2, 1, 15), NULL);
    if (gb) fk_links(gb, 20, NULL, NULL);
    fk_links(flh, 10, NULL, NULL); fk_links(fth, 10, NULL, NULL); fk_links(other, 10, NULL, NULL);
    g_mv_enabled = 1; g_link_role = 0; g_mvl_want_n = 0; g_mvl_mod_n = 0;
#define CHK(cond, what) do { if (!(cond)) { printf("link api: %s\n", what); bad = 1; } } while (0)
    uint64_t tg[8] = { 0 };
    CHK(LHF && THF && mv_mod_links(LH, tg, 8) == 2 && tg[0] == LHF && tg[1] == 0x45627384ULL && mv_mod_links(0x999, tg, 8) == -1, "move_links");
    CHK(mv_mod_add_feint(LL) == 1 && g_mvl_mod_n == 1 && g_mvl_mod[0].dst == LL && g_mvl_mod[0].tmpl == LH && g_mvl_mod[0].k == 0 && g_mvl_mod[0].start == -1,
        "add_feint: left light -> the left heavy's feint");
    CHK(mv_mod_add_feint(LH) == 0 && mv_mod_add_feint(0x999) == 0 && (!gb || mv_mod_add_feint(GB) == 0), "add_feint: a heavy with a feint / not loaded / a guardbreak: no");
    CHK(mv_mod_add_feint(RL) == 1 && g_mvl_mod_n == 2 && g_mvl_mod[1].tmpl == TH, "add_feint: right light, right heavy not loaded -> the top heavy");
    CHK(mv_mod_add_feints("Warden") == 2 && g_mvl_mod_n == 2, "add_feints: Warden's 2 loaded attacks without a feint (lines kept, not doubled)");
    mv_link_pass();
    CHK((*(uint32_t *)(ll + 0x68) & 0x3FFF) == 2 && (*(uint32_t *)(rl + 0x68) & 0x3FFF) == 3, "mods' lines installed");
    {
        uint8_t *rt = *(uint8_t **)((*(uint8_t ***)(rl + 0x60))[2] + 0x80);
        CHK(*(int32_t *)(rt + 0xC) == 1 && *(int32_t *)(rt + 0x10) == 12, "copied feint window 1-15 cut where the move's own hit link opens (1-12)");
    }
    uint8_t *ct = *(uint8_t **)((*(uint8_t ***)(ll + 0x60))[1] + 0x80);
    CHK(*(int32_t *)(ct + 0xC) == 1 && *(int32_t *)(ct + 0x10) == 12, "the feint's window (1-12)");
    CHK(mv_mod_links(LL, tg, 8) == 1, "move_links: own links only (not the added ones)");
    struct mv_xlink fl = { LL, LH, 0, 0, 2, 5 };
    mvl_put(g_mvl_want, &g_mvl_want_n, &fl);                  /* the same line in a movesets file, other window */
    mv_link_pass();
    ct = *(uint8_t **)((*(uint8_t ***)(ll + 0x60))[1] + 0x80);
    CHK(*(int32_t *)(ct + 0xC) == 1 && *(int32_t *)(ct + 0x10) == 12, "same line in the files and a mod: the mod's");
    mv_mod_unlink(LL, 0, 0);
    mv_link_pass();
    ct = *(uint8_t **)((*(uint8_t ***)(ll + 0x60))[1] + 0x80);
    CHK(g_mvl_mod_n == 1 && *(int32_t *)(ct + 0xC) == 2 && *(int32_t *)(ct + 0x10) == 5, "unlink (mod): the files' line again");
    mv_mod_clear();
    mv_link_pass();
    CHK(g_mvl_mod_n == 0 && (*(uint32_t *)(rl + 0x68) & 0x3FFF) == 2 && (*(uint32_t *)(ll + 0x68) & 0x3FFF) == 2, "move_clear: the mods' lines go, the files' stay");
    g_mvl_want_n = 0;
    for (int i = 0; i < MV_XLINKS - 1; i++) { struct mv_xlink y = { 0x5000000ULL + i, LH, 0, 0, -1, -1 }; mvl_put(g_mvl_want, &g_mvl_want_n, &y); }
    CHK(mv_mod_link(0x7000001ULL, LH, 0, -1, -1) == 1 && mv_mod_link(0x7000002ULL, LH, 0, -1, -1) == 0 && mv_mod_link(0x7000001ULL, LH, 0, 3, 9) == 1,
        "256 in all: one more fits, then full (a changed line still fits)");
    CHK(mv_mod_link(LL, LH, 0, 5, 2) == 0 && mv_mod_link(LL, LH, 64, -1, -1) == 0, "bad window / k");
    g_link_role = 2;
    CHK(mv_mod_link(LL, LH, 1, -1, -1) == 0 && mv_mod_add_feint(LL) == 0, "a PC that joined: no");
    g_link_role = 0;
    mv_mod_clear(); g_mvl_want_n = 0;
    mv_link_pass();
    CHK(g_mvl_inst_n == 0 && (*(uint32_t *)(ll + 0x68) & 0x3FFF) == 1, "all gone: restored");
#undef CHK
    mv_untrack(other); mv_untrack(flh); mv_untrack(fth); mv_untrack(ll); mv_untrack(rl); mv_untrack(lh); mv_untrack(th); if (gb) mv_untrack(gb);
    g_game_base = (uint8_t *)0x140000000ULL;
    if (!bad) printf("API version 4 (added links, feints) ok\n");
    return bad;
}

/* Whole-move copies (movereplace.c): the three answers give src for dst exactly once (also for a swap), nothing for
 * other nodes, nothing until src's animations are loaded, and nothing after src or dst dies or the line goes. */
static uint8_t *t_lt(uint8_t *link, uint8_t *ctx) { (void)ctx; return *(uint8_t **)(link + 0x50); }
static uint8_t *t_ln(uint8_t *ln) { return *(uint8_t **)(ln + 0x50); }
static uint8_t *g_t_visited; static int g_t_ok = 1, g_t_orig;
static uint8_t t_usable(uint8_t *n, uint8_t *c, uint8_t *r) { (void)n; (void)c; (void)r; return (uint8_t)g_t_ok; }
static uint8_t t_visit(uint8_t *n, uint8_t *c, uint8_t *r) { (void)c; (void)r; g_t_visited = n; return 1; }
static uint64_t t_gv(uint8_t *g, uint8_t *t, uint8_t *c, uint8_t *r) { (void)g; (void)c; (void)r; g_t_orig++; g_t_visited = t; return 1; }
static int test_replace(void) {
    int bad = 0;
    uint8_t *img = VirtualAlloc(NULL, 0x6000000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!img) { printf("replace: no fake image\n"); return 1; }
    g_game_base = img; fk_fn(0x012060BC, fk_timed);
#define CHK(cond, what) do { if (!(cond)) { printf("replace: %s\n", what); bad = 1; } } while (0)
    uint64_t d = 0, s = 0;
    CHK(mvr_parse("replace 2b6df5fdf 6098f64f ; x", &d, &s) == 1 && d == 0x2b6df5fdfULL && s == 0x6098f64fULL, "parse");
    CHK(mvr_parse("replace 12 12", &d, &s) == -1 && mvr_parse("replace zz 12", &d, &s) == -1 && mvr_parse("replace 12", &d, &s) == -1 && mvr_parse("replaced 1 2", &d, &s) == 0, "parse bad lines");
    *(void **)(img + MV_RVA_NODE_VT + 33 * 8) = t_usable; *(void **)(img + MV_RVA_NODE_VT + 34 * 8) = t_visit;
    uint8_t *none = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, 0x10);          /* a group handle without its object */
    uint8_t *a = fk_node(0xA1, fk_handle(2)), *a2 = fk_node(0xA1, fk_handle(2)), *b = fk_node(0xB1, none), *c = fk_node(0xC1, fk_handle(2));
    void *gvt[40] = { 0 }; gvt[33] = t_usable; gvt[34] = t_visit;
    uint8_t graph[0x40] = { 0 }, graph2[0x40] = { 0 }, ctx[0x40] = { 0 }, res[8], la[0x60] = { 0 }, lb[0x60] = { 0 }, lc[0x60] = { 0 };
    *(void **)graph = gvt; *(void **)graph2 = gvt; *(uint64_t *)(ctx + 0x20) = 1;
    *(uint8_t **)(a + 0x28) = graph; *(uint8_t **)(b + 0x28) = graph; *(uint8_t **)(la + 0x50) = a; *(uint8_t **)(lb + 0x50) = b; *(uint8_t **)(lc + 0x50) = c;
    orig_LinkTarget = t_lt; orig_LinkNodeOf = t_ln; orig_GraphVisit = t_gv; g_mvr_hooks = 1;
    g_mv_enabled = 1; g_link_role = 0; g_mvr_own_n = g_mvr_mod_n = 0;
    CHK(mvr_pass() == 0 && !g_mvr_tab && hook_LinkTarget(la, ctx) == a, "no lines: nothing");
    mvr_put(g_mvr_own, &g_mvr_own_n, 0xA1, 0xB1);
    CHK(mvr_pass() == 0 && !g_mvr_tab && hook_LinkTarget(la, ctx) == a, "src's animations not loaded: its own move");
    *(uint8_t **)(b + 0x318) = fk_handle(2);
    CHK(mvr_pass() == 2 && hook_LinkTarget(la, ctx) == b && hook_LinkNodeOf(la) == b && mvr_lookup(a2) == b, "both loaded copies of dst -> src");
    struct mvr_tab *t0 = g_mvr_tab;
    CHK(mvr_pass() == 2 && g_mvr_tab == t0, "unchanged pass: the same table");
    CHK(hook_LinkTarget(lb, ctx) == b && hook_LinkTarget(lc, ctx) == c, "other moves untouched");
    g_t_orig = 0; g_t_visited = NULL;
    CHK(hook_GraphVisit(graph, a, ctx, res) == 1 && g_t_visited == b && !g_t_orig, "named node: src is visited");
    CHK(hook_GraphVisit(graph2, a, ctx, res) == 1 && g_t_orig == 1, "a node of another graph: the game's own way");
    CHK(hook_GraphVisit(graph, NULL, ctx, res) == 1 && g_t_orig == 2, "no target: the game's own way");
    g_t_ok = 0; g_t_visited = NULL; CHK(hook_GraphVisit(graph, a, ctx, res) == 0 && !g_t_visited, "graph not usable now: no move"); g_t_ok = 1;
    *(uint64_t *)(ctx + 0x20) = 0; CHK(hook_GraphVisit(graph, a, ctx, res) == 0 && !g_t_visited, "no root set: no move"); *(uint64_t *)(ctx + 0x20) = 1;
    mvr_put(g_mvr_own, &g_mvr_own_n, 0xB1, 0xA1);                                 /* a swap */
    CHK(mvr_pass() == 3 && hook_LinkTarget(la, ctx) == b && hook_LinkNodeOf(lb) != b && hook_LinkTarget(lb, ctx) != b, "swap: each plays the other");
    hook_GraphVisit(graph, a, ctx, res); CHK(g_t_visited == b, "swap: mapped once, not back");
    g_mv_dirty = 0; mv_untrack(b); mvr_node_dying(b);
    CHK(hook_LinkTarget(la, ctx) == a && hook_LinkTarget(lb, ctx) == b && g_mv_dirty, "src dying: its own move at once");
    CHK(mvr_pass() == 0 && !g_mvr_tab && hook_LinkTarget(la, ctx) == a, "src gone: nothing left");
    mv_track(b); g_mvr_own_n = 0; mvr_put(g_mvr_own, &g_mvr_own_n, 0xA1, 0xB1);
    CHK(mvr_pass() == 2 && hook_LinkTarget(la, ctx) == b, "src back");
    /* a LAN match: only from the time on when every PC has it (real moves: the pass has to know whose they are) */
    { const uint64_t WA = 0x45627382ULL, OTHER = 0xd374a39cULL; *(uint64_t *)(a + 0x18) = WA; *(uint64_t *)(b + 0x18) = OTHER; g_mvr_own_n = 0; mvr_put(g_mvr_own, &g_mvr_own_n, WA, OTHER);
      g_link_role = 1; g_peers[0].ip = 0x0A000002; g_peers[0].seen = GetTickCount64(); g_test_sim = 5000;
      mvg_reset(); mvg_begin(); mvr_pass(); mvg_end(); CHK(hook_LinkTarget(la, ctx) == b, "only a stranger looking for a session: at once");
      mvg_recv("1,a2"); mvg_begin(); mvr_pass(); mvg_end(); mvg_tick();
      CHK(mvr_lookup(a) == NULL && hook_LinkTarget(la, ctx) == a && g_mvg_n == 1 && g_mvg[0].ready && !g_mvg[0].on, "LAN: loaded here, but not there yet: its own move");
      char m[80]; snprintf(m, sizeof(m), "1,a2|%llx,%llx,%u", (unsigned long long)g_mvg[0].dst, (unsigned long long)g_mvg[0].src, g_mvg[0].sig); mvg_recv(m); Sleep(120); mvg_tick();
      CHK(g_mvg[0].on == 5000 + MVG_LEAD && hook_LinkTarget(la, ctx) == a, "LAN: everybody has it, the time is set");
      g_test_sim = 5000 + MVG_LEAD; CHK(hook_LinkTarget(la, ctx) == b, "LAN: from then on"); g_test_sim -= 33; CHK(hook_LinkTarget(la, ctx) == a, "LAN: a step back: not yet");
      g_link_role = 0; g_peers[0].ip = 0; g_test_sim = 0; mvg_begin(); mvr_pass(); mvg_end(); CHK(hook_LinkTarget(la, ctx) == b, "alone: at once");
      *(uint64_t *)(a + 0x18) = 0xA1; *(uint64_t *)(b + 0x18) = 0xB1; g_mvr_own_n = 0; mvr_put(g_mvr_own, &g_mvr_own_n, 0xA1, 0xB1); mvr_pass(); }
    mvr_put(g_mvr_mod, &g_mvr_mod_n, 0xA1, 0xC1); mvr_pass();
    CHK(hook_LinkTarget(la, ctx) == c, "a mod's line wins"); mv_mod_clear(); mvr_pass();
    CHK(hook_LinkTarget(la, ctx) == b, "mods cleared: the file's line");
    g_mv_enabled = 0; mvr_pass(); CHK(!g_mvr_tab && hook_LinkTarget(la, ctx) == a, "fh_move off"); g_mv_enabled = 1;
    g_mvr_own_n = 0;
    for (int i = 0; i < MV_REPLS; i++) mvr_put(g_mvr_own, &g_mvr_own_n, 0xFFFFFFFF0ULL + i, 0xEFFFFFFF0ULL + i);
    CHK(!mvr_put(g_mvr_own, &g_mvr_own_n, 1, 2), "full list refused");
    g_nsent = 0; g_link_role = 1; link_send_moverepls(); g_link_role = 2; for (int i = g_nsent - 1; i >= 0; i--) { CHK(g_sent_len[i] < 1300, "a LAN part is too long"); moves_repl_link_recv(g_sent[i] + 14, 0x0A000001); }
    CHK(g_nsent == 5 && g_mvr_host_n == MV_REPLS && !memcmp(g_mvr_host, g_mvr_own, sizeof(g_mvr_own)), "LAN round trip");
    CHK(!mv_mod_replace(0xA1, 0xB1), "a client's mods must refuse");
    g_mvr_host_n = 0; g_mvr_host_at = 0; g_link_role = 0; g_mvr_own_n = 0; mvr_pass();
    CHK(!g_mvr_tab, "all removed");
#undef CHK
    mv_untrack(a); mv_untrack(a2); mv_untrack(b); mv_untrack(c);
    g_mvr_hooks = 0; orig_LinkTarget = NULL; orig_LinkNodeOf = NULL; orig_GraphVisit = NULL;
    g_game_base = (uint8_t *)0x140000000ULL;
    if (!bad) printf("whole-move copies ok\n");
    return bad;
}

/* private copies (movecopy.c): the lines, the LAN, which copy for which fighter */
static int test_copies(void) {
    int bad = 0;
    uint8_t *img = VirtualAlloc(NULL, 0x6000000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!img) { printf("copies: no fake image\n"); return 1; }
    g_game_base = img; fk_fn(0x012060BC, fk_timed);
#define CHK(cond, what) do { if (!(cond)) { printf("copies: %s\n", what); bad = 1; } } while (0)
    struct mv_copy x;
    CHK(mvc_parse("copy c0000000d3748d14 49b6ba72 chain d3748d14 react ; c", &x) == 1 && x.kind == MVC_KIND_COPY && x.id == 0xc0000000d3748d14ULL && x.src == 0x49b6ba72 && x.own == 0xd3748d14 && x.flags == MVC_REACT, "copy line");
    CHK(mvc_parse("moveset 430e193f 49b680e6", &x) == 1 && x.kind == MVC_KIND_SET, "moveset line");
    CHK(mvc_parse("replace 12 c000000000000012 for 430e193f", &x) == 1 && x.kind == MVC_KIND_FOR && x.own == 0x430e193f, "replace for");
    CHK(mvc_parse("voice 12 off", &x) == 1 && x.kind == MVC_KIND_VOICE && x.src == 3, "voice line");
    CHK(mvc_parse("replace 12 13", &x) == 0 && mvc_parse("move 12 speed 50", &x) == 0 && mvc_parse("", &x) == 0, "other lines are not taken");
    static const char *const no[] = { "copy 12 13", "copy c000000000000012", "copy c000000000000012 c000000000000013", "copy c000000000000012 13 chain", "copy c000000000000012 13 fast", "moveset 12 12", "moveset 12", "voice 12 loud", "replace 12 13 for" };
    for (size_t i = 0; i < sizeof(no) / sizeof(no[0]); i++) CHK(mvc_parse(no[i], &x) == -1, no[i]);
    CHK(MVC_SUB_ID(0xc0000000d3748d14ULL, 0xd3748dbcULL) == 0xcd2376f0d3748d14ULL || MVC_MOVE(MVC_SUB_ID(0xc0000000d3748d14ULL, 0xd3748dbcULL)) == 0xd3748d14, "a recovery's id keeps the move it stands for");
    /* as many lines as there can be, in parts, out of order, twice */
    g_mvc_own_n = 0;
    for (int i = 0; i < MV_COPIES; i++) { char l[120]; snprintf(l, sizeof(l), i % 3 ? "copy c00000033ffff%03x 3ffff%04x chain 33ffff%03x react" : "replace 33ffff%03x 3ffff%04x for 3ffffffff", i, i + 1, i); CHK(mvc_parse(l, &x) == 1 && mvc_put(g_mvc_own, &g_mvc_own_n, &x), l); }
    CHK(!mvc_put(g_mvc_own, &g_mvc_own_n, &(struct mv_copy){ 0xc000000000000001ULL, 2, 0, 0, 0 }), "a full list takes no more");
    g_mv_enabled = 1; g_nsent = 0; g_link_role = 1; link_send_movecopies(); g_link_role = 2;
    for (int k = 0; k < 2; k++) for (int i = g_nsent - 1; i >= 0; i--) { CHK(g_sent_len[i] < 1300, "a LAN part is too long"); moves_copy_link_recv(g_sent[i] + 14, 0x0A000001); }
    struct mv_copy s[MV_COPIES]; memcpy(s, g_mvc_own, sizeof(s)); qsort(s, MV_COPIES, sizeof(s[0]), mvc_cmp);
    CHK(g_mvc_host_n == MV_COPIES && !memcmp(s, g_mvc_host, sizeof(s)), "LAN round trip");
    g_mvc_own_n = 0; g_nsent = 0; g_link_role = 1; link_send_movecopies(); g_link_role = 2; moves_copy_link_recv(g_sent[0] + 14, 0x0A000001); CHK(!g_mvc_host_n, "an empty list");
    g_link_role = 0;
    /* routes: in the copy its recovery; for one hero only; anybody else the move itself */
    fk_fn(MVC_RVA_HISTORY, fk_history);
    static uint8_t a[0x500], b[0x500], copy[0x500], other[0x500], set[0x40], state[0x600], ring[0x40], par[0xA0], info[0x80], link[0x60];
    *(uint64_t *)(copy + 0x18) = 0xc0000000d3748d14ULL; *(uint64_t *)(other + 0x18) = 0xd3748d14; *(uint64_t *)(set + 0x18) = 0x430e193f;
    *(uint8_t **)(par + 8) = ring; *(uint32_t *)(ring + 0x24) = 3; *(uint8_t **)(info + 0x50) = par; g_fk_state = state; *(uint8_t **)(state + 0x558) = set; *(uint8_t **)(link + 0x50) = a;
    struct mvc_rt *t = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*t));
    mvc_rt_put(t, a, 0xc0000000d3748d14ULL, b, 0);
    mvc_rt_publish(t); orig_LinkTarget = t_lt;
    *(uint8_t **)(state + 0x568) = copy; CHK(hook_LinkTarget(link, info) == b, "in the copy: its own recovery");
    *(uint64_t *)(copy + 0x18) = 0xc1111110d3748d14ULL; CHK(hook_LinkTarget(link, info) == b, "in a recovery of it too");
    *(uint8_t **)(state + 0x568) = other; CHK(hook_LinkTarget(link, info) == a, "in any other move: the game's");
    *(uint8_t **)(state + 0x568) = NULL; CHK(hook_LinkTarget(link, info) == a, "in none: the game's");
    *(uint8_t **)(info + 0x50) = NULL; CHK(hook_LinkTarget(link, info) == a, "nobody's: the game's"); *(uint8_t **)(info + 0x50) = par;
    t = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*t)); mvc_rt_put(t, a, 0x430e193f, b, 0); mvc_rt_publish(t);
    CHK(hook_LinkTarget(link, info) == b, "only for one root set: he has it"); *(uint64_t *)(set + 0x18) = 0x49b680e6; CHK(hook_LinkTarget(link, info) == a, "another hero: the move itself");
    mvc_node_dying(b); *(uint64_t *)(set + 0x18) = 0x430e193f; CHK(hook_LinkTarget(link, info) == a, "the copy is gone: the move itself");
    mvc_rt_publish(NULL); CHK(!g_mvc_rt, "no table");
    /* whole movesets: the set that is used instead */
    g_mvc_swap[0].from = a; g_mvc_swap[0].to = b; g_mvc_swap_n = 1; CHK(mvc_set_for(a) == b && mvc_set_for(other) == other, "moveset"); g_mvc_swap_n = 0; CHK(mvc_set_for(a) == a, "moveset off");
#undef CHK
    orig_LinkTarget = NULL; g_game_base = (uint8_t *)0x140000000ULL;
    if (!bad) printf("private copies ok\n");
    return bad;
}

/* LAN on fake nodes: a PC that joined uses the host's added links and animation copies (not its own); a match keeps
 * the ones it started with when the host changes them, and takes the new ones when it ends; the host (with a peer
 * seen) keeps its own during a match too. */
static int test_lan_freeze(void) {
    int bad = 0;
    uint8_t *img = VirtualAlloc(NULL, 0x6000000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!img) { printf("lan: no fake image\n"); return 1; }
    g_game_base = img; fk_fn(0x012060BC, fk_timed);
    fk_class(0x1000, 0x2000, MV_HDR_BRANCHING, 0x98);
    fk_class(0x1100, 0x2010, MV_HDR_BR_TIMING, 0x30);
    uint8_t *ht = fk_handle(3), *hs = fk_handle(3), *hd = fk_handle(5);
    uint8_t *tgt = fk_node(0xE1, ht), *src = fk_node(0xE2, hs), *dst = fk_node(0xE3, hd);
    fk_links(src, 30, fk_branch(tgt, 2, 1, 10), fk_branch(tgt, 2, 5, 20));
    fk_links(dst, 30, NULL, NULL); fk_links(tgt, 30, NULL, NULL);
    g_mv_enabled = 1; g_mvl_want_n = g_mvl_mod_n = 0; g_mva_own_n = g_mva_mod_n = 0; g_mv_cur_n = 0;
#define CHK(cond, what) do { if (!(cond)) { printf("lan: %s\n", what); bad = 1; } } while (0)
#define LINKS(n) (*(uint32_t *)((n) + 0x68) & 0x3FFF)
    /* joined: own lines are ignored, the host's are used */
    struct mv_xlink mine = { 0xE3, 0xE2, 1, 0, -1, -1 }, host0 = { 0xE3, 0xE2, 0, 0, -1, -1 };
    mvl_put(g_mvl_want, &g_mvl_want_n, &mine);
    mva_put(g_mva_own, &g_mva_own_n, 0xE3, 0xE1);
    g_link_role = 2; g_mvl_host_n = 0; g_mva_host_n = 0; g_mvl_host_at = g_mva_host_at = 0;
    mv_link_pass(); mv_anim_pass();
    CHK(LINKS(dst) == 0 && *(uint8_t **)(dst + 0x318) == hd, "joined, nothing from the host yet: nothing (not its own lines)");
    mvl_put(g_mvl_host, &g_mvl_host_n, &host0); g_mvl_host_at = GetTickCount64();
    mva_put(g_mva_host, &g_mva_host_n, 0xE3, 0xE2); g_mva_host_at = GetTickCount64();
    mv_link_pass(); mv_anim_pass();
    CHK(LINKS(dst) == 1 && g_mvl_inst_n == 1 && g_mvl_inst[0].w[0].k == 0 && *(uint8_t **)(dst + 0x318) == hs, "joined: the host's link and animation copy");
    /* a match starts, then the host changes its lists: kept as they were */
    g_test_in_match = 1;
    g_mvl_host_n = 0; struct mv_xlink host1 = { 0xE3, 0xE2, 1, 0, -1, -1 }; mvl_put(g_mvl_host, &g_mvl_host_n, &host1);
    g_mva_host_n = 0;
    mv_link_pass(); mv_anim_pass();
    CHK(LINKS(dst) == 1 && g_mvl_inst[0].w[0].k == 0 && *(uint8_t **)(dst + 0x318) == hs, "in a match: the host's change waits");
    g_test_in_match = 0;
    mv_link_pass(); mv_anim_pass();
    CHK(LINKS(dst) == 1 && g_mvl_inst[0].w[0].k == 1 && *(uint8_t **)(dst + 0x318) == hd && *(LONG *)(hs + 8) == 3, "match over: the host's new lists");
    /* host with a peer: its own lists, frozen during a match */
    g_link_role = 1; g_peers[0].ip = 0x0A000002; g_peers[0].seen = GetTickCount64();
    mv_link_pass(); mv_anim_pass();
    CHK(LINKS(dst) == 1 && g_mvl_inst[0].w[0].k == 1 && *(uint8_t **)(dst + 0x318) == ht, "host: its own lines and copies");
    g_test_in_match = 1;
    g_mvl_want_n = 0; g_mva_own_n = 0;
    mv_link_pass(); mv_anim_pass();
    CHK(LINKS(dst) == 1 && *(uint8_t **)(dst + 0x318) == ht, "host in a LAN match: its own changes wait too");
    g_test_in_match = 0;
    mv_link_pass(); mv_anim_pass();
    CHK(LINKS(dst) == 0 && *(uint8_t **)(dst + 0x318) == hd && g_mvl_inst_n == 0 && g_mva_inst_n == 0 && *(LONG *)(ht + 8) == 3, "after the match: all back");
    g_peers[0].ip = 0; g_link_role = 0;
#undef LINKS
#undef CHK
    mv_untrack(tgt); mv_untrack(src); mv_untrack(dst);
    g_game_base = (uint8_t *)0x140000000ULL;
    if (!bad) printf("LAN: joined PC uses the host's, a match keeps its lists ok\n");
    return bad;
}

/* an animation copy from a hero who is not loaded: in a match, the pass asks the loader for that hero's root set and
 * animation content once (heroanim_table.h); not outside a match; not again on later passes */
static int test_heroload(void) {
    int bad = 0;
    g_link_role = 0; g_mv_enabled = 1; g_mva_own_n = g_mva_mod_n = 0; g_mva_inst_n = 0; g_mva_cur_n = 0;
    g_test_loads_n = 0; g_mva_heroload_n = 0; g_mva_queued = 0;
    mva_put(g_mva_own, &g_mva_own_n, 0xd3748d91ULL, 0xd374942fULL);      /* Warden TH <- Shugoki TH (not loaded) */
    g_test_in_match = 0;
    mv_anim_pass();
    for (int i = 0; i < 100; i++) mva_queue_tick();      /* (one after the other) */
    if (g_test_loads_n) { printf("heroload: loaded outside a match\n"); bad = 1; }
    g_test_in_match = 1;
    mv_anim_pass();
    for (int i = 0; i < 100; i++) mva_queue_tick();      /* (one after the other) */
    if (g_test_loads_n) { printf("heroload: loaded for a move nobody here has\n"); bad = 1; }
    uint8_t *wth = fk_node(0xd3748d91ULL, fk_handle(2)); mv_track(wth);
    mv_anim_pass(); mv_anim_pass(); mv_untrack(wth);
    for (int i = 0; i < 100; i++) mva_queue_tick();      /* (one after the other) */
    if (g_test_loads_n != 2 || g_test_loads[0] != 0x4b65b32fULL || g_test_loads[1] != 0x26658d8e6ULL)
        { printf("heroload: want Shugoki's root set + animation content once, got %d request(s)\n", g_test_loads_n); bad = 1; }
    g_test_in_match = 0; g_mva_own_n = 0; mv_anim_pass();
    if (!bad) printf("animation copy from an absent hero: loads his set + animations once ok\n");
    return bad;
}

/* Undodgeable attacks (movedodge.c): the dodge tag goes and comes back, the glow is one more cosmetic timing, the game's own list is back
 * after the edit and before the node dies, an attack that glows already gets no second one, speed edits don't see ours. */
static uint8_t *g_fk_fx;
static uint8_t *fk_getbyid(void *mgr, uint64_t id, uint64_t x) { (void)mgr; (void)x; return id == MD_FX_ID ? g_fk_fx : NULL; }
static int test_undodgeable(void) {
    int bad = 0;
    uint8_t *img = VirtualAlloc(NULL, 0x6000000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    if (!img) { printf("undodgeable: no fake image\n"); return 1; }
    uint8_t *old = g_game_base;
    g_game_base = img; fk_fn(0x012060BC, fk_timed);
#define CHK(c, what) do { if (!(c)) { bad++; printf("FAIL undodgeable: %s\n", what); } } while (0)
    uint8_t *j = img + 0x0076C654; j[0] = 0x48; j[1] = 0xB8; { void *q = (void *)fk_getbyid; memcpy(j + 2, &q, 8); } j[10] = 0xFF; j[11] = 0xE0;
    static uint8_t def[0x20], hnd[0x20], hnd2[0x20];
    *(uint8_t **)def = img + MD_VT_DEF; *(uint8_t **)hnd = def; g_fk_fx = hnd;
    const uint64_t ID = 0xd3748d91ULL;
    static uint8_t tagt[0x20];
    *(int32_t *)(tagt + 8) = 2; *(int32_t *)(tagt + 0xC) = 15; *(int32_t *)(tagt + 0x10) = 27;
    uint8_t *node[2], **tags[2], **cos[2];
    for (int i = 0; i < 2; i++) {
        uint8_t *n = node[i] = fk_obj(MV_RVA_NODE_VT, 0x500);
        *(uint64_t *)(n + 0x18) = ID; *(int32_t *)(n + 0x2F0) = 30;
        tags[i] = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, 0x20);
        for (int k = 0; k < 3; k++) { tags[i][k] = fk_obj(0x1000, 0x40); *(int32_t *)(tags[i][k] + 0x20) = k == 0 ? 8 : k == 1 ? 9 : 15; }
        *(uint8_t **)(tags[i][1] + 0x28) = tagt;
        *(uint8_t ***)(n + 0x418) = tags[i]; *(uint32_t *)(n + 0x420) = 0x6000C003;
        uint8_t *d = fk_obj(MD_VT_DESCR, 0x10), *s = fk_obj(MD_VT_SELECT, 0x30), *c = fk_obj(MD_VT_TIMING, 0x30);
        *(uint8_t **)(d + 8) = hnd2; *(uint32_t *)(s + 8) = MD_SEL_CUSTOM; *(uint32_t *)(s + 0x10) = 2; *(uint8_t **)(s + 0x18) = d; s[0x28] = 1;
        *(uint32_t *)(c + 8) = 2; *(uint8_t **)(c + 0x18) = n; *(uint8_t **)(c + 0x20) = s;
        cos[i] = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, 0x10); cos[i][0] = c;
        *(uint8_t ***)(n + 0x2F8) = cos[i]; *(uint32_t *)(n + 0x300) = 0x60004001;
        mv_track(n);
    }
    int f = mv_field_find("undodgeable");
    CHK(f >= 0 && mv_field_is_move(f), "a move field");
    CHK(md_value(node[0], 1) == 0 && md_value(node[0], 0) == 0, "can be dodged");
    for (int round = 0; round < 2; round++) {
        mv_put(g_mv_cur, &g_mv_cur_n, ID, f, 1);
        for (int i = 0; i < 2; i++) md_apply(node[i], ID, f, 1, 0);
        md_pass();
        for (int i = 0; i < 2; i++) {
            uint8_t **a = *(uint8_t ***)(node[i] + 0x2F8), **own; uint32_t r = *(uint32_t *)(node[i] + 0x300);
            CHK(*(int32_t *)(tags[i][0] + 0x20) == 8 && *(int32_t *)(tags[i][1] + 0x20) == MD_TAG_OFF && *(int32_t *)(tags[i][2] + 0x20) == 15, "only the dodge tag is gone");
            CHK(a != cos[i] && r == 0x60008002 && a[0] == cos[i][0], "one entry more, the game's first");
            uint8_t *s = *(uint8_t **)(a[1] + 0x20);
            CHK(*(uint8_t **)a[1] == img + MD_VT_TIMING && *(uint8_t **)(a[1] + 0x18) == node[i] && *(int32_t *)(a[1] + 0x10) == 30, "timing");
            CHK(*(uint32_t *)(s + 0x10) == 1 && *(uint8_t **)(*(uint8_t **)(s + 0x18) + 8) == hnd && s[0x28] == 1, "selector with the glow");
            CHK(md_own_cosmetics(node[i], &own) == 1 && own == cos[i], "the game's own list for speed edits");
        }
        CHK(md_value(node[0], 1) == 0 && md_value(node[0], 0) == 1, "now it can't be dodged, in the game it can");
        LONG n0 = g_md_n; md_pass(); CHK(g_md_n == n0 && n0 == 2, "a second pass changes nothing");
        mv_del(g_mv_cur, &g_mv_cur_n, ID, f);
        for (int i = 0; i < 2; i++) md_apply(node[i], ID, f, 0, 1);
        md_pass();
        for (int i = 0; i < 2; i++)
            CHK(*(int32_t *)(tags[i][1] + 0x20) == 9 && *(uint8_t ***)(node[i] + 0x2F8) == cos[i] && *(uint32_t *)(node[i] + 0x300) == 0x60004001, "all back");
        CHK(g_md_n == 0, "nothing left");
    }
    mv_put(g_mv_cur, &g_mv_cur_n, ID, f, 1);
    md_pass(); md_node_dying(node[0]);
    CHK(*(uint8_t ***)(node[0] + 0x2F8) == cos[0] && g_md_n == 1, "a dying node gets its list back first");
    mv_untrack(node[0]); md_node_dying(node[1]);
    *(uint8_t **)(*(uint8_t **)(*(uint8_t **)(cos[1][0] + 0x20) + 0x18) + 8) = hnd;
    md_pass(); CHK(g_md_n == 0 && *(uint8_t ***)(node[1] + 0x2F8) == cos[1], "glows already: no second one");
    mv_del(g_mv_cur, &g_mv_cur_n, ID, f); mv_untrack(node[1]);
#undef CHK
    g_game_base = old;
    if (!bad) printf("undodgeable ok\n");
    return bad;
}

static LONG CALLBACK fk_crash(EXCEPTION_POINTERS *e) { printf("crash %lx at %p (main %p)\n", (long)e->ExceptionRecord->ExceptionCode, e->ExceptionRecord->ExceptionAddress, (void *)test_copies); return EXCEPTION_CONTINUE_SEARCH; }
int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0); AddVectoredExceptionHandler(1, fk_crash);
    srand(7);
    for (int i = 0; i < 60; i++) {           /* mixed ids, all fields, odd values */
        int f = i % MV_NFIELDS;
        float v = g_mv_fields[f].type == MVT_F32 ? (float)(rand() % 10000) / 7.0f : g_mv_fields[f].type == MVT_I32 ? (float)(rand() % 200) : (float)(i & 1);
        mv_put(g_mv_own, &g_mv_own_n, 0x100000000ULL * (i % 3) + 0xd38dc000ULL + i, f, v);
    }
    for (int i = 0; i < 12; i++)               /* link windows (fields 64+) */
        mv_put(g_mv_own, &g_mv_own_n, 0xd3748d91ULL + i, MV_LINK_BASE + (i * 5) % (2 * MV_LINKS), (float)(i * 7 % 40));
    g_link_role = 1;
    link_send_moves();
    int maxlen = 0; for (int i = 0; i < g_nsent; i++) if (g_sent_len[i] > maxlen) maxlen = g_sent_len[i];
    printf("host sent %d part(s), longest %d bytes\n", g_nsent, maxlen);
    g_link_role = 2;
    for (int i = g_nsent - 1; i >= 0; i--) moves_link_recv(g_sent[i] + 11, 0x0A000001);   /* parts out of order */
    struct mv_edit a[MV_MAX], b[MV_MAX];
    int na = g_mv_own_n, nb = g_mv_host_n;
    memcpy(a, g_mv_own, sizeof(a[0]) * na); memcpy(b, g_mv_host, sizeof(b[0]) * nb);
    qsort(a, na, sizeof(a[0]), mv_cmp); qsort(b, nb, sizeof(b[0]), mv_cmp);
    int bad = na != nb || !g_mv_host_at;
    for (int i = 0; i < na && !bad; i++) {
        uint32_t ba, bb; memcpy(&ba, &a[i].val, 4); memcpy(&bb, &b[i].val, 4);
        if (a[i].id != b[i].id || a[i].field != b[i].field || ba != bb) {
            printf("MISMATCH %d: %llx %d %g vs %llx %d %g\n", i, (unsigned long long)a[i].id, a[i].field, a[i].val, (unsigned long long)b[i].id, b[i].field, b[i].val); bad = 1; }
    }
    /* empty host list must also arrive (joiner then uses no edits) */
    g_nsent = 0; g_mv_own_n = 0; g_link_role = 1; link_send_moves(); g_link_role = 2;
    moves_link_recv(g_sent[0] + 11, 0x0A000001);
    if (g_mv_host_n != 0) { printf("empty list not applied (%d)\n", g_mv_host_n); bad = 1; }
    /* parser */
    uint64_t id; int fld; float v;
    struct { const char *s; int want; } P[] = { {"ability 216c1d6fb damage 7", 1}, {"move d38dc14f stamina_cost 55", 1}, {"ability 216c1d6fb stamina_cost 3", -1},
        {"move d38dc14f damage 3", -1}, {"# comment", 0}, {"", 0}, {"ability zz damage 1", -1}, {"move 12 hyper_armor 1", 1}, {"ability 12 nosuch 1", -1},
        {"move d3748d91 length 12", 1}, {"move d3748d91 link0_start 99", 1}, {"move d3748d91 link31_end 5", 1},
        {"move d3748d91 link32_end 5", -1}, {"ability d3748d91 link0_start 1", -1}, {"move d3748d91 link0_middle 1", -1},
        {"move d3748d91 link0_start_x 1", -1} };
    for (size_t i = 0; i < sizeof(P) / sizeof(P[0]); i++) { int r = mv_parse(P[i].s, &id, &fld, &v); if (r != P[i].want) { printf("parse '%s' -> %d (want %d)\n", P[i].s, r, P[i].want); bad = 1; } }
    /* files: UTF-8 BOM, OfflineTool's format (header, names after ;), a later file wins */
    CreateDirectoryA("tmp_movesets", NULL);
    FILE *f = fopen("tmp_movesets\\Warden.txt", "wb");
    fputs("\xEF\xBB\xBF" "ability 62520c9d damage 30 ; first line after a BOM\r\n"
          "# Warden moves, saved by OfflineTool. One change per line: ability|move <id> <field> <value>  (names after ;)\r\n"
          "move d3748d2b stamina_cost 5 ; Warden: Attack_LH_Strike (Attack_LH_Strike)\r\n"
          "move d3748d91 hyper_armor 1 ; Warden: Attack_TH_Strike\r\n"
          "anim d3748d91 d374942f ; Warden top heavy with Shugoki's animation\r\n"
          "replace 2b6df5fdf 6098f64f ; Highlander: Attack_RH_Strike is Lawbringer Attack_Sprint_Strike_Close\r\n"
          "link 45627382 d3748d2b 0 ; Warden: Attack_LL_Strike can be feinted (the feint of Attack_LH_Strike)\r\n", f);
    fclose(f);
    f = fopen("tmp_movesets\\zz_user.txt", "wb");
    fputs("ability 62520c9d damage 31.5\n  # indented comment\nability d00d ; incomplete\n", f);
    fclose(f);
    g_mv_own_n = 0;
    mv_load_files();
    const struct mv_edit *e;
    qsort(g_mv_own, g_mv_own_n, sizeof(g_mv_own[0]), mv_cmp);
    if (g_mva_own_n != 1 || g_mva_own[0].dst != 0xd3748d91ULL || g_mva_own[0].src != 0xd374942fULL) { printf("files: anim line\n"); bad = 1; }
    if (g_mvr_own_n != 1 || g_mvr_own[0].dst != 0x2b6df5fdfULL || g_mvr_own[0].src != 0x6098f64fULL) { printf("files: replace line\n"); bad = 1; }
    if (g_mvl_want_n != 1 || g_mvl_want[0].dst != 0x45627382ULL || g_mvl_want[0].tmpl != 0xd3748d2bULL || g_mvl_want[0].k || g_mvl_want[0].start != -1)
        { printf("files: OfflineTool's feint line\n"); bad = 1; }
    if (g_mv_own_n != 3 || g_mv_bad_lines != 1) { printf("files: %d edits, %d bad lines (want 3, 1)\n", g_mv_own_n, g_mv_bad_lines); bad = 1; }
    if (!(e = mv_find(g_mv_own, g_mv_own_n, 0x62520c9d)) || e->val != 31.5f) { printf("files: the later file should win (31.5)\n"); bad = 1; }
    if (!(e = mv_find(g_mv_own, g_mv_own_n, 0xd3748d2b)) || e->val != 5.0f || strcmp(g_mv_fields[e->field].name, "stamina_cost")) { printf("files: stamina_cost line\n"); bad = 1; }
    DeleteFileA("tmp_movesets\\Warden.txt"); DeleteFileA("tmp_movesets\\zz_user.txt"); RemoveDirectoryA("tmp_movesets");
    { char nb[24]; int f = mv_field_find("link7_end");
      if (f != MV_LINK_BASE + 15 || strcmp(mv_field_name(f, nb, sizeof(nb)), "link7_end")) { printf("link field name\n"); bad = 1; } }
    {   /* animation copies: parser + LAN */
        uint64_t d, sr;
        if (mv_anim_parse("anim d3748d91 d374942f", &d, &sr) != 1 || d != 0xd3748d91ULL || sr != 0xd374942fULL) { printf("anim parse\n"); bad = 1; }
        if (mv_anim_parse("anim d3748d91 d3748d91", &d, &sr) != -1 || mv_anim_parse("anim zz 12", &d, &sr) != -1 || mv_anim_parse("animal 1 2", &d, &sr) != 0) { printf("anim parse bad lines\n"); bad = 1; }
        g_mva_own_n = 0;
        for (int i = 0; i < MV_ANIMS; i++) mva_put(g_mva_own, &g_mva_own_n, 0x2b6df5e7eULL + i, 0x1d374942fULL + i);
        g_nsent = 0; g_link_role = 1; link_send_moveanims(); g_link_role = 2;
        moves_anim_link_recv(g_sent[0] + 14, 0x0A000001);
        int okp = g_mva_host_n == MV_ANIMS && g_sent_len[0] < 1300;
        for (int i = 0; i < MV_ANIMS && okp; i++) okp = g_mva_host[i].dst == g_mva_own[i].dst && g_mva_host[i].src == g_mva_own[i].src;
        if (!okp) { printf("anim LAN round trip (%d pairs, %d bytes)\n", g_mva_host_n, g_sent_len[0]); bad = 1; }
    }
    {   /* move names (movedb.json) and the mods' layer (API version 2) */
        CreateDirectoryA("tmp_movesets", NULL);
        if (!CopyFileA("..\\..\\data\\movedb.json", "tmp_movesets\\movedb.json", FALSE)) { printf("movedb.json not found\n"); bad = 1; }
        else {
            uint64_t th = mvdb_lookup("Warden", "Attack_TH_Strike"), sh = mvdb_lookup("shugoki", "attack_th_strike");
            if (th != 0xd3748d91ULL || sh != 0xd374942fULL) { printf("names: lookup %llx %llx\n", (unsigned long long)th, (unsigned long long)sh); bad = 1; }
            if (strcmp(mvdb_name(0xd374942fULL), "Attack_TH_Strike") || strcmp(mvdb_hero_of(0xd374942fULL), "Shugoki") || strcmp(mvdb_hero_of(0xd3748d91ULL), "Warden")) { printf("names: name/hero\n"); bad = 1; }
            if (mvdb_lookup("Warden", "NoSuchMove") || mvdb_lookup("NoSuchHero", "Attack_TH_Strike") || *mvdb_name(1) || mvdb_lookup(NULL, "x")) { printf("names: unknown ones\n"); bad = 1; }
            struct mvdb_move *mm = mvdb_find(0xd3748d91ULL);
            if (!mm || mm->ab != 0x62520c9fULL) { printf("names: ability id\n"); bad = 1; }
            printf("names: %d moves, %d heroes\n", g_mvdb.nmv, g_mvdb.nhero);
            /* mods' layer: on top of the files' list (same field: the mod's), ability fields keyed by the ability */
            g_link_role = 0; g_mv_own_n = 0; g_mv_mod_n = 0; g_mva_own_n = 0; g_mva_mod_n = 0;
            mv_put(g_mv_own, &g_mv_own_n, 0xd3748d91ULL, mv_field_find("range"), 3.f);
            mv_put(g_mv_own, &g_mv_own_n, 0xd3748d91ULL, mv_field_find("length"), 40.f);
            if (!mv_mod_set(0xd3748d91ULL, "range", 5.f) || !mv_mod_set(0xd3748d91ULL, "damage", 50.f) || mv_mod_set(0xd3748d91ULL, "nosuch", 1.f)
                || mv_mod_set(0, "range", 1.f) || mv_mod_set(0xd3748d91ULL, "range", 0.f / 0.f)) { printf("mods: set results\n"); bad = 1; }
            static struct mv_edit w[MV_MAX];
            int nw = mv_wanted(w), okw = nw == 3;
            for (int i = 0; i < nw; i++) {
                const char *fn = g_mv_fields[w[i].field].name;
                if (w[i].id == 0xd3748d91ULL && !strcmp(fn, "range")) okw &= w[i].val == 5.f;
                else if (w[i].id == 0xd3748d91ULL && !strcmp(fn, "length")) okw &= w[i].val == 40.f;
                else if (w[i].id == 0x62520c9fULL && !strcmp(fn, "damage")) okw &= w[i].val == 50.f;
                else okw = 0;
            }
            if (!okw) { printf("mods: merged list (%d)\n", nw); bad = 1; }
            g_nsent = 0; g_link_role = 1; link_send_moves();                     /* the host sends the merged list */
            g_link_role = 2; g_mv_host_n = 0;
            for (int i = 0; i < g_nsent; i++) moves_link_recv(g_sent[i] + 11, 0x0A000001);
            if (g_mv_host_n != 3) { printf("mods: LAN carries %d of 3\n", g_mv_host_n); bad = 1; }
            if (mv_mod_set(0xd3748d91ULL, "range", 9.f) || mv_mod_anim(0xd3748d91ULL, 0xd374942fULL)) { printf("mods: a client must refuse\n"); bad = 1; }
            g_link_role = 0;
            if (!mv_mod_unset(0xd3748d91ULL, NULL) || g_mv_mod_n != 0) { printf("mods: unset all (%d left)\n", g_mv_mod_n); bad = 1; }
            if (!mv_mod_anim(0xd3748d91ULL, 0xd374942fULL) || !mv_mod_anim(0xd3748d91ULL, 0xd3748d91ULL) == 0 || g_mva_mod_n != 1) { printf("mods: anim\n"); bad = 1; }
            struct mv_anim al[MV_ANIMS]; mva_put(g_mva_own, &g_mva_own_n, 0xd3748d91ULL, 0x1234ULL);
            if (mva_own_list(al) != 1 || al[0].src != 0xd374942fULL) { printf("mods: anim on top\n"); bad = 1; }
            mv_mod_clear();
            if (g_mv_mod_n || g_mva_mod_n) { printf("mods: clear\n"); bad = 1; }
            /* enumeration + the game's own value (an edit's remembered original) */
            uint64_t ids[512];
            int all = mvdb_moves_of("Warden", 0, ids, 512), att = mvdb_moves_of("warden", 1, ids, 512), hit = 0;
            for (int i = 0; i < att && i < 512; i++) hit |= ids[i] == 0xd3748d91ULL;
            if (all <= att || att < 20 || !hit || mvdb_moves_of("Nobody", 0, ids, 512)) { printf("list: %d / %d\n", all, att); bad = 1; }
            int nh = 0; while (mvdb_hero_at(nh)) nh++;
            if (nh != g_mvdb.nhero || strcmp(mvdb_hero_at(0), g_mvdb.pool + g_mvdb.hero[0].name)) { printf("hero_at\n"); bad = 1; }
            float dv = 0;
            struct mv_orig *o = mv_orig_get(0x62520c9fULL, mv_field_find("damage"), 0, 1);
            float d27 = 27.f; memcpy(&o->bits, &d27, 4); o->used = 1;
            if (!mv_value_default(0xd3748d91ULL, mv_field_find("damage"), &dv) || dv != 27.f) { printf("default damage %g\n", dv); bad = 1; }
            if (!mv_value_default(0xd3748d91ULL, mv_field_find("speed"), &dv) || dv != 100.f) { printf("default speed\n"); bad = 1; }
            printf("list: Warden %d moves, %d attacks; %d heroes\n", all, att, nh);
        }
    }
    {   /* added links: parser + LAN */
        struct mv_xlink x;
        int r1 = mv_link_parse("link 45627382 d3748d2b 0", &x);
        int okp = r1 == 1 && x.dst == 0x45627382ULL && x.tmpl == 0xd3748d2bULL && x.k == 0 && !x.force && x.start == -1;
        okp &= mv_link_parse("link 45627382 d3748d2b 2 force 1 9 ; feint", &x) == 1 && x.k == 2 && x.force && x.start == 1 && x.end == 9;
        okp &= mv_link_parse("link 45627382 d3748d2b 1 3 12", &x) == 1 && !x.force && x.start == 3 && x.end == 12;
        okp &= mv_link_parse("link 45627382 d3748d2b", &x) == -1 && mv_link_parse("link zz d3748d2b 0", &x) == -1
            && mv_link_parse("link 45627382 d3748d2b 0 9 3", &x) == -1 && mv_link_parse("link 45627382 d3748d2b 0 5", &x) == -1
            && mv_link_parse("linked 1 2 3", &x) == 0 && mv_link_parse("link 45627382 d3748d2b 99", &x) == -1;
        if (!okp) { printf("link parse\n"); bad = 1; }
        g_mvl_want_n = 0;
        for (int i = 0; i < MV_XLINKS; i++) {
            struct mv_xlink y = { 0x2b6df5e7eULL + i, 0x1d374942fULL + i, i % 7, i & 1, (i & 2) ? i : -1, (i & 2) ? i + 5 : -1 };
            mvl_put(g_mvl_want, &g_mvl_want_n, &y);
        }
        {   /* several lines on one move too (same dst, other template / k) */
            struct mv_xlink y1 = { 0x2b6df5e7eULL, 0x1d3749999ULL, 3, 0, -1, -1 };
            g_mvl_want_n--; mvl_put(g_mvl_want, &g_mvl_want_n, &y1);
        }
        g_nsent = 0; g_link_role = 1; link_send_movelinks(); g_link_role = 2;
        int maxlen = 0;
        for (int i = 0; i < g_nsent; i++) if (g_sent_len[i] > maxlen) maxlen = g_sent_len[i];
        for (int i = g_nsent - 1; i >= 0; i--) moves_movelink_link_recv(g_sent[i] + 14, 0x0A000001);   /* parts out of order */
        struct mv_xlink sorted[MV_XLINKS]; memcpy(sorted, g_mvl_want, sizeof(sorted[0]) * g_mvl_want_n);
        qsort(sorted, g_mvl_want_n, sizeof(sorted[0]), mvl_line_cmp);
        int okl = g_nsent == (MV_XLINKS + 23) / 24 && maxlen < 1300 && g_mvl_host_n == MV_XLINKS;
        for (int i = 0; i < MV_XLINKS && okl; i++) okl = !memcmp(&g_mvl_host[i], &sorted[i], sizeof(sorted[i]));
        if (!okl) { printf("link LAN round trip (%d links in %d parts, longest %d bytes)\n", g_mvl_host_n, g_nsent, maxlen); bad = 1; }
        g_link_role = 0;
    }
    bad |= test_link_install() + test_undodgeable();
    bad |= test_anim_install();
    bad |= test_replace();
    bad |= test_copies();
    bad |= test_link_api();
    bad |= test_lan_freeze();
    bad |= test_heroload();
    printf(bad ? "FAILED\n" : "OK: %d edits round-tripped, empty list ok, parser ok, files ok, link fields ok, anim ok, names ok, mods layer ok, added links ok\n", na);
    return bad;
}
