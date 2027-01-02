/* test_mixlooks.c: src/features/mixlooks.c against the GAME'S OWN MACHINE CODE (the exe loaded as data-only image):
 * made-up loadouts go through the game's FUN_141126654, the function the match takes a fighter's armour looks from. */
#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <stdarg.h>
#include <intrin.h>
#include <math.h>
static uint8_t *g_game_base;
static int bad;
static void ck(int ok, const char *w) { printf("%s  %s\n", ok ? "ok  " : "FAIL", w); if (!ok) bad++; }
static void console_print(void *c, const char *t) { (void)c; printf("    | %s\n", t); }
static void conlog(const char *f, ...) { va_list a; va_start(a, f); printf("    "); vprintf(f, a); printf("\n"); va_end(a); }
static int rd_ok(const void *p, size_t n) { MEMORY_BASIC_INFORMATION m; return (uintptr_t)p > 0xFFFF && n && VirtualQuery(p, &m, sizeof(m)) && m.State == MEM_COMMIT && !(m.Protect & (PAGE_NOACCESS | PAGE_GUARD)) && (uint8_t *)p + n <= (uint8_t *)m.BaseAddress + m.RegionSize; }
static void mod_file(char *p, const char *n) { GetTempPathA(MAX_PATH, p); strcat(p, strrchr(n, '\\') ? strrchr(n, '\\') + 1 : n); }
static void offline_ini_path(char *p) { mod_file(p, "fhu_test_offline.ini"); }
static int mods_in_match(void) { return 0; }
static void jump(uint8_t *t, void *to) { DWORD o; VirtualProtect(t, 14, PAGE_EXECUTE_READWRITE, &o); t[0] = 0xFF; t[1] = 0x25; memset(t + 2, 0, 4); memcpy(t + 6, &to, 8); }
#define install_detour_to(first, ...) install_detour(__VA_ARGS__)
static void *install_detour(uint8_t *t, const uint8_t *e, size_t n, void *h, const char *nm) {   /* like version_proxy.c's */
    if (memcmp(t, e, n)) { printf("FAIL  %s: unexpected bytes\n", nm); return NULL; }
    uint8_t *s = NULL;
    for (uintptr_t a = (uintptr_t)t & ~0xFFFFull; !s && a > (uintptr_t)t - 0x70000000; a -= 0x10000) s = VirtualAlloc((void *)a, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    s[0] = 0xFF; s[1] = 0x25; memset(s + 2, 0, 4); memcpy(s + 6, &h, 8);
    uint8_t *tr = s + 32; memcpy(tr, t, n); tr[n] = 0xFF; tr[n + 1] = 0x25; memset(tr + n + 2, 0, 4); void *bk = t + n; memcpy(tr + n + 6, &bk, 8);
    DWORD o; VirtualProtect(t, 16, PAGE_EXECUTE_READWRITE, &o);
    int32_t r = (int32_t)(s - (t + 5)); t[0] = 0xE9; memcpy(t + 1, &r, 4);
    return tr;
}
static volatile LONG g_link_role;
struct dl_req { uint64_t id; volatile LONG state; uint8_t *h; uint8_t *obj; ULONGLONG at; };   /* dataload.c's */
static struct dl_req g_dl[4]; static volatile LONG g_dl_n; static int g_dl_refuse;
static int dl_load(uint64_t id) { if (g_dl_refuse) return 0; g_dl[g_dl_n].id = id; g_dl[g_dl_n].state = 0; g_dl_n++; return 1; }
#include "gameexe.h"
static int g_apo_on;                                     /* apollyon.c, off here */
static int mv_lan_active(void) { return 0; }
#include "mixlooks.c"
static int apo_on(void) { return 0; }
static int apo_lo(uint8_t *lo) { (void)lo; return 0; }
static uint64_t apo_part(int p) { (void)p; return 0; }
static uint8_t *apo_obj(uint64_t id) { (void)id; return NULL; }
static char g_sent[2000]; static void link_send_all(const char *m, int n) { memcpy(g_sent, m, (size_t)n); g_sent[n] = 0; }
struct gear_hero { char internal[40]; }; static int g_gear_nheroes = 1; static int gear_load_heroes(void) { return 1; } static struct gear_hero *gear_hero_by_name(const char *n) { (void)n; return NULL; }
#include "ornaments.c"
static const char *sh_name(int k) { return g_ml_heroes[k].name; }
/* ornaments: what one PC sends arrives the same on another one; nonsense changes nothing and stays within the limits */
static void ornaments(void) {
    struct or_set a, got; char keep[2000];
    for (int h = 0; h < ML_HEROES; h++) or_clear(&g_or_own[h]);
    g_ml_on = 1; g_ml_player = 0x1111; g_link_role = 1;
    a = g_or_own[3]; a.e[0].v[2] = -35; a.e[1].id = g_or_kinds[36].id[3]; a.e[1].v[3] = 250; a.e[4].id = g_or_kinds[200].id[5]; a.e[4].v[0] = -2000; a.e[4].v[6] = 180; a.e[OR_HELM].v[3] = 110; g_or_own[3] = a;
    ck(a.e[1].id && a.e[4].id, "the table has the two ornaments of this test");
    or_send(); strcpy(keep, g_sent); ck(!strncmp(keep, "FHU1|ORN|1111|8|3|", 18) && strlen(keep) < 900, "the message of hero 3");
    g_ml_player = 0x2222; g_link_role = 2; g_ml_host = 1; for (int h = 0; h < ML_HEROES; h++) or_clear(&g_or_own[h]);
    or_recv(keep + 9); ck(or_set_of(0x1111, 3, &got) && !memcmp(&got, &a, sizeof(a)), "the other PC has the same");
    ck(!or_set_of(0x1111, 4, &got) && !or_set_of(0x3333, 3, &got) && !or_set_of(0, 3, &got), "only for that player and hero");
    g_ml_host = 0; ck(!or_set_of(0x1111, 3, &got), "the host has Mixed looks off: nothing"); g_ml_host = 1;
    static const char *const junk[] = { "", "|||", "1111", "1111|8|3|", "1111|8|99|1,5,1,1,1,1,1,1,1;", "1111|8|3|9,1,1,1,1,1,1,1,1;", "1111|8|3|1,77777,0,0,0,100,0,0,0;", "1111|8|3|1,1;;;;;;", "1111|8|-7|x", "2222|8|3|1,3554957897,0,0,0,100,0,0,0;", "1111|8|3|2,0,99999999,-99999999,0,99999,999,-999,0;0,0,5;" };
    for (size_t i = 0; i < sizeof(junk) / sizeof(junk[0]); i++) or_recv(junk[i]);
    or_set_of(0x1111, 3, &got); int in = 1; for (int i = 0; i < OR_N; i++) for (int f = 0; f < OR_FIELDS; f++) in &= got.e[i].v[f] >= g_or_min[f] && got.e[i].v[f] <= g_or_max[f];
    ck(in && !got.e[1].id, "nonsense: in the limits, no unknown ornament");
    or_recv("1111|0|-1|"); ck(!or_set_of(0x1111, 3, &got), "he has none any more");
    struct or_one o; float m[16]; memset(&o, 0, sizeof(o)); o.v[3] = 100; or_matrix(&o, m); int id = 1; for (int i = 0; i < 16; i++) id &= fabsf(m[i] - (i % 5 == 0)) < 1e-6f; ck(id, "nothing changed = the matrix that changes nothing");
    g_ml_on = 0; g_link_role = 0; g_ml_host = -1; g_ml_player = (uint64_t)-1;
    ck(or_install(), "the game's functions for ornaments are where they should be");
}
/* look objects: id, piece; handle = { object, refs, flags (bit 28 loaded), id } */
struct look { uint64_t id; int piece; uint64_t h[4]; uint8_t o[0x160]; };
static struct look L[] = { { 101, 0 }, { 102, 1 }, { 103, 2 }, { 201, 0 }, { 202, 1 }, { 203, 2 }, { 301, 0 }, { 302, 1 }, { 303, 2 },
    { 13694418262, 0 }, { 13694418281, 1 }, { 13694418300, 2 },      /* Captain Coalheart: one model, in the chest */
    { 601, 3 }, { 602, 4 }, { 603, 5 }, { 701, 3 }, { 702, 4 }, { 703, 5 } };
#define LN 18
/* weapon parts (piece 3-5 = item type 3-5): 60x own, 70x another hero's */

   /* 10x own, 20x another hero's */
static uint64_t empty_h[4] = { 0, 1, 0, 0 }, var_h[4], lo_mem[2][0x708 / 8], gear[2][3][0x150 / 8], *glist[2][3], wgear[3][0x150 / 8], *wlist[3], mgr[0x268 / 8], pl0[4], *plist[1], *llist[2], gmgr[16], list[4], ent[16];
static void *by_id(void *m, uint64_t id, uint64_t z) { (void)m; (void)z; for (int i = 0; i < LN; i++) if (L[i].id == id) { ++*(uint32_t *)(L[i].h + 1); return L[i].h; } ++*(uint32_t *)(empty_h + 1); return empty_h; }   /* one reference each, like the game's */
static uint64_t shown_list[3];
static void run(int lo, int weapon) {
    memset(ent, 0, sizeof(ent)); list[0] = (uint64_t)(uintptr_t)ent; list[1] = 8u << 14;         /* room for 8: the game's allocator is not needed */
    ((pfn_ArmorLooks)(g_game_base + ML_RVA_LOOKS))((uint8_t *)lo_mem[lo] + (weapon ? 0x128 : 0xD8), list);
}
static int got(uint64_t a, uint64_t b, uint64_t c) { return ((uint32_t)list[1] & 0x3FFF) == 3 && ent[0] == a && ent[2] == b && ent[4] == c && (uint32_t)ent[1] == 41; }
/* second half: FUN_140bc540c(look of a fighter, list) turns look ids into part objects. Warden's set 10x; another hero: default
 * set 20x (above) and a second set 30x, the one picked */
static uint8_t tls_room[0x800]; static void *tls_arr[64];        /* the game's code reads its thread block at +0x304: slot 40 is made for it */
static uint64_t hv[2][0x4C0 / 8], hv_h[2][4], defset_h[2][4], set[3][0x198 / 8], pack[2][0x100 / 8], pack_h[2][4], actor[0x400 / 8], actor_h[4], avt[16], cust[0x130 / 8], ids[8], out[4], out_parts[8];
static void handle(uint64_t *h, void *o, uint64_t id) { h[0] = (uint64_t)(uintptr_t)o; *(uint32_t *)((uint8_t *)h + 8) = 1; *(uint32_t *)((uint8_t *)h + 12) = 1u << 28; h[2] = id; }
#define AT(o, off) (*(void **)((uint8_t *)(o) + (off)))
static void heroes(void) {
    for (int s = 0; s < 3; s++) {                                /* set 0 Warden's, 1 the other hero's default, 2 the other hero's second */
        int h = s ? 1 : 0;
        for (int p = 0; p < 3; p++) { AT(set[s], 0x60 + 8 * p) = L[3 * s + p].o; AT(L[3 * s + p].o, 0x20) = set[s]; }
        AT(set[s], 0x58) = pack_h[h];
    }
    for (int h = 0; h < 2; h++) {
        handle(pack_h[h], pack[h], 900 + h); handle(hv_h[h], hv[h], 910 + h); handle(defset_h[h], set[h], 920 + h);
        AT(pack[h], 0x28) = hv_h[h]; AT(hv[h], 0x80) = defset_h[h];
    }
    handle(actor_h, actor, 930); AT(actor, 0) = avt; avt[7] = (uint64_t)(uintptr_t)(g_game_base + 0x0121F498);      /* its class is GameplayActorDescriptor */
    AT(actor, 0x208) = hv_h[0];                                  /* a Warden */
    AT(cust, 8) = actor_h; AT(cust, 0x18) = ids; *(uint32_t *)((uint8_t *)cust + 0x20) = 3 | 3u << 14;
}
static int parts(uint64_t a, uint64_t b, uint64_t c) {           /* the ids of the parts that come out, after the swap check */
    ids[0] = a; ids[2] = b; ids[4] = c;
    out[0] = (uint64_t)(uintptr_t)out_parts; out[1] = 8u << 14;
    ((void (*)(void *, void *))(g_game_base + 0x00BC540C))(cust, out);
    int n = (uint32_t)out[1] & 0x3FFF, r = 0;
    for (int i = 0; i < n; i++) for (int k = 0; k < LN; k++) if (out_parts[i] == (uint64_t)(uintptr_t)L[k].o) r = r * 1000 + (int)L[k].id;
    return r;
}
/* models: kind 1 = male and female, 2 = only male, 3 = only female; model ids 11 / 22, the empty handle has id 0 */
static uint64_t mod_h[2][4], mpart[0x160 / 8];
static void models(int kind) {
    uint8_t *none = g_game_base + ML_RVA_NOTHING; DWORD o; VirtualProtect(none, 32, PAGE_READWRITE, &o);
    memset(none, 0, 32); *(uint32_t *)(none + 8) = 1000;
    handle(mod_h[0], mod_h, 11); handle(mod_h[1], mod_h, 22); memset(mpart, 0, sizeof(mpart));
    if (kind == 4) { mod_h[1][2] = 1657083919; kind = 1; }        /* 4 = male, and the mannequin for the female body; 5 = only the mannequin, for both */
    if (kind == 5) { mod_h[0][2] = 1657083873; mod_h[1][2] = 1657083919; kind = 1; }
    AT(mpart, 0x140) = kind == 3 ? (void *)none : mod_h[0]; AT(mpart, 0x148) = kind == 2 ? (void *)none : mod_h[1];
}
static int body_shown(int kind, int body) { uint64_t *h = NULL; models(kind); ((void *(*)(void *, void *, int))(g_game_base + ML_RVA_MODEL))(mpart, &h, body); return (int)h[2]; }
static int load_count(int kind, int body) {                     /* which model's count goes up on load and back down on unload: 1 male, 2 female, 0 = not the same */
    models(kind); uint16_t *c = (uint16_t *)((uint8_t *)mpart + 0x152); c[0] = c[1] = 5;      /* in use already: nothing is really loaded here */
    ((void (*)(void *, uint64_t, int))(g_game_base + ML_RVA_LOAD))(mpart, 0, body);
    int up = c[0] == 6 && c[1] == 5 ? 1 : c[0] == 5 && c[1] == 6 ? 2 : 0;
    ((void (*)(void *, int))(g_game_base + ML_RVA_UNLOAD))(mpart, body);
    return c[0] == 5 && c[1] == 5 ? up : 0;
}
static LONG CALLBACK where(EXCEPTION_POINTERS *e) {               /* a crash in the game's code: say where */
    if (e->ExceptionRecord->ExceptionCode == 0xC0000005) { printf("FAIL  crash at rva %llx, address %llx\n", (unsigned long long)((uint8_t *)e->ContextRecord->Rip - g_game_base), (unsigned long long)e->ExceptionRecord->ExceptionInformation[1]); ExitProcess(3); }
    return EXCEPTION_CONTINUE_SEARCH;
}
int main(void) {
    AddVectoredExceptionHandler(1, where);
    setvbuf(stdout, NULL, _IONBF, 0);
    if (!(g_game_base = load_game_exe())) return 1;
    DWORD o; VirtualProtect(g_game_base + 0x046BC8B8, 16, PAGE_READWRITE, &o);
    *(void **)(g_game_base + 0x046BC8B8) = mgr; *(void **)(g_game_base + 0x046BC8C0) = gmgr; *(int *)((uint8_t *)gmgr + 0x30) = 5;
    jump(g_game_base + 0x0076C654, (void *)by_id);
    for (int i = 0; i < LN; i++) {
        *(void **)L[i].o = g_game_base + (L[i].piece > 2 ? ML_RVA_WPART_VT : ML_RVA_PART_VT); *(int *)(L[i].o + 0x28) = L[i].piece > 2 ? L[i].piece : 6 + L[i].piece;
        L[i].h[0] = (uint64_t)(uintptr_t)L[i].o; *(uint32_t *)((uint8_t *)L[i].h + 8) = 1; *(uint32_t *)((uint8_t *)L[i].h + 12) = 1u << 28; L[i].h[2] = L[i].id;
    }
    var_h[2] = 0x477A6FE6;                                       /* Warden */
    for (int l = 0; l < 2; l++) {
        uint8_t *lo = (uint8_t *)lo_mem[l];
        *(void **)(lo + 0x40) = var_h;
        for (int w = 0; w < 2; w++) {
            uint8_t *a = lo + (w ? 0x128 : 0xD8);
            *(void **)a = g_game_base + (w ? 0x033863D8 - 0x80 : ML_RVA_ARMOR_VT);
            *(void **)(a + 0x38) = glist[l]; *(uint32_t *)(a + 0x40) = 3 | 3u << 14;
            *(void **)(a + 0x20) = shown_list; *(uint32_t *)(a + 0x28) = 0;
        }
        for (int i = 0; i < 3; i++) {                            /* equipped: 101 102 103, gear score 3 * 5 + 20 + 6 = 41 */
            uint8_t *g = (uint8_t *)gear[l][i]; glist[l][i] = gear[l][i];
            g[0x20] = (uint8_t)i; *(void **)(g + 0x28) = L[i].h; g[0x44] = 3; *(int *)(g + 0x48) = 20; *(int *)(g + 0x4C) = 6;
        }
    }
    for (int i = 0; i < 3; i++) {                                /* loadout 0's weapon: 601 602 603 */
        uint8_t *g = (uint8_t *)wgear[i]; wlist[i] = wgear[i];
        g[0x20] = (uint8_t)(3 + i); *(void **)(g + 0x30) = L[12 + i].h; g[0x44] = 3; *(int *)(g + 0x48) = 20; *(int *)(g + 0x4C) = 6;
    }
    *(void **)((uint8_t *)lo_mem[0] + 0x128 + 0x38) = wlist;
    plist[0] = pl0; pl0[0] = 77; llist[0] = lo_mem[0]; pl0[1] = (uint64_t)(uintptr_t)llist; *(uint32_t *)((uint8_t *)pl0 + 0x10) = 1 | 1u << 14;   /* loadout 1 is nobody's */
    *(void **)((uint8_t *)mgr + 0x38) = plist; *(uint32_t *)((uint8_t *)mgr + 0x40) = 1 | 1u << 14;
    g_ml_player = 77;
    run(0, 0); ck(got(101, 102, 103), "the game's code alone: the equipped pieces' looks");
    void **old = (void **)__readgsqword(0x58);
    if (old) tls_arr[0] = old[0];
    tls_arr[40] = tls_room;
    __writegsqword(0x58, (uint64_t)(uintptr_t)tls_arr);
    VirtualProtect(g_game_base + 0x046E9688, 4, PAGE_READWRITE, &o); *(uint32_t *)(g_game_base + 0x046E9688) = 40;      /* _tls_index */
    heroes();
    ck(parts(101, 102, 103) == 101102103, "the game's code alone: a hero's own parts stay");
    ck(parts(301, 302, 303) == 201202203, "the game's code alone: another hero's second set becomes their DEFAULT set (the bug seen in a match)");
    ck(body_shown(2, 2) == 0, "the game's code alone: a male-only part on a female fighter shows nothing (the floating helmet)");
    ck(ml_install() && orig_PartLoad && orig_PartUnload && orig_PartModel, "hooks installed");
    g_ml_on = 1;
    ck(parts(301, 302, 303) == 301302303, "on: exactly the chosen parts");
    ck(parts(301, 102, 203) == 301102203, "on: mixed with own parts and default parts");
    ck(parts(101, 102, 103) == 101102103, "on: own parts as before");
    ck(body_shown(1, 1) == 11 && body_shown(1, 2) == 22, "a part with both models: each body its own");
    ck(body_shown(2, 1) == 11 && body_shown(2, 2) == 11, "only a male model: the female fighter gets it too");
    ck(body_shown(3, 1) == 22 && body_shown(3, 2) == 22, "only a female model: the male fighter gets it too");
    ck(body_shown(4, 1) == 11 && body_shown(4, 2) == 11, "the mannequin for the female body: she gets the real (male) one");
    ck(body_shown(5, 1) == 1657083873 && body_shown(5, 2) == 1657083919 && ml_mannequin((uint8_t *)mpart), "only the mannequin: it can still be worn, each body its own, and the list marks it");
    models(4); ck(!ml_mannequin((uint8_t *)mpart), "a piece with one real model is not marked as a mannequin");
    ck(load_count(4, 2) == 1 && load_count(2, 2) == 1 && load_count(1, 2) == 2 && load_count(3, 1) == 2 && load_count(1, 1) == 1, "load and unload count the same model that is shown");
    g_ml_on = 0;
    int w = ml_hero_named("KnightChampion"), k = ml_hero_named("SamuraiChampion");
    g_ml_want[w][0] = 201; g_ml_want[w][1] = 202; g_ml_want[w][2] = 203;
    run(0, 0); ck(got(101, 102, 103), "off: the normal looks");
    g_ml_on = 1;
    run(0, 0); ck(got(201, 202, 203), "on: the three chosen looks, gear score untouched");
    ck(glist[0][0] == gear[0][0] && *(void **)((uint8_t *)gear[0][0] + 0x28) == L[0].h, "the equipped gear itself is unchanged");
    g_ml_want[w][1] = 0; run(0, 0); ck(got(201, 102, 203), "chest normal: only helmet and arms replaced");
    g_ml_want[w][0] = 999; run(0, 0); ck(got(101, 102, 203), "a look that does not exist: the normal helmet");
    g_ml_want[w][0] = 202; run(0, 0); ck(got(101, 102, 203), "a chest chosen as helmet: refused");
    g_ml_want[w][0] = 201; run(1, 0); ck(got(101, 102, 103), "a loadout that is not the player's: untouched");
    g_ml_player = 78; run(0, 0); ck(got(101, 102, 103), "another player's loadout: untouched"); g_ml_player = 77;
    run(0, 1); ck(got(601, 602, 603), "armour chosen only: the weapon stays");
    g_ml_want[w][3] = 701; g_ml_want[w][4] = 702; g_ml_want[w][5] = 703;
    run(0, 1); ck(got(701, 702, 703), "a whole weapon of another hero: all three parts");
    run(0, 0); ck(got(201, 102, 203), "the armour as before");
    g_ml_want[w][3] = 0; run(0, 1); ck(got(601, 702, 703), "single parts: own blade, the other hero's rest");
    g_ml_want[w][3] = 702; run(0, 1); ck(got(601, 702, 703), "a hilt chosen as blade: refused");
    g_ml_on = 0; run(0, 1); ck(got(601, 602, 603), "off: the normal weapon"); g_ml_on = 1;
    g_ml_want[w][3] = g_ml_want[w][4] = g_ml_want[w][5] = 0;
    var_h[2] = 0x4B0AFADC; g_ml_want[k][2] = 203; run(0, 0); ck(got(101, 102, 203), "another hero uses their own choices");
    var_h[2] = 12345; run(0, 0); ck(got(101, 102, 103), "an unknown hero: untouched");
    var_h[2] = 0x477A6FE6; memset(g_ml_want, 0, sizeof(g_ml_want));
    ml_set(w, 0, 13694418281); run(0, 0); ck(got(13694418262, 13694418281, 13694418300), "a whole skin chosen as helmet: all three pieces of it");
    ck(!g_ml_want[w][0] && g_ml_want[w][1] == 13694418281 && !g_ml_want[w][2], "it is kept as the one piece that has the model");
    ml_set(w, 0, 201); run(0, 0); ck(got(201, 13694418281, 13694418300), "another helmet over the whole skin");
    ml_set(w, 2, 0); run(0, 0); ck(got(201, 102, 103), "arms normal: the whole skin goes, the helmet stays");
    memset(g_ml_want, 0, sizeof(g_ml_want)); ml_set(w, 0, 13694418262); run(0, 0); ck(got(13694418262, 13694418281, 13694418300), "its empty helmet chosen: the whole skin, never a missing head");
    g_ml_whole2[0] = (struct ml_whole_t){ 0, { 301, 302, 303 } }; g_ml_whole2_n = 1;      /* a hidden set that is one model (found at run time) */
    ml_set(w, 2, 301); run(0, 0); ck(got(301, 302, 303) && g_ml_want[w][0] == 301 && !g_ml_want[w][2], "a hidden one-model set chosen as arms: the whole set");
    g_ml_whole2_n = 0; memset(g_ml_want, 0, sizeof(g_ml_want));
    char f[MAX_PATH]; mod_file(f, "save\\mixed_looks.ini"); DeleteFileA(f);
    WritePrivateProfileStringA("KnightChampion", "helm", "13694418262", f); WritePrivateProfileStringA("VikingTank", "arms", "13694418281", f); WritePrivateProfileStringA("VikingTank", "helm", "201", f);
    int t = ml_hero_named("VikingTank"); ml_load();
    ck(!g_ml_want[w][0] && !g_ml_want[w][1], "a saved file with the empty helmet alone: the normal helmet back");
    ck(g_ml_want[t][1] == 13694418281 && !g_ml_want[t][0] && !g_ml_want[t][2], "a whole skin in the wrong place: sorted to its own piece");
    DeleteFileA(f);
    g_ml_want[w][0] = 201; g_ml_on = 1; g_link_role = 2;
    run(0, 0); ck(got(101, 102, 103), "joined, nothing from the host yet: normal looks, own switch or not");
    ml_host_says(0); run(0, 0); ck(got(101, 102, 103) && looks_host_state() == 1, "joined, the host has it off: off, although the own switch is on");
    g_ml_on = 0; ml_host_says(1); run(0, 0); ck(got(201, 102, 103) && looks_host_state() == 2, "joined, the host has it on: on, although the own switch is off");
    g_link_role = 1; ml_host_says(1); run(0, 0); ck(got(101, 102, 103), "hosting: the own switch counts");
    g_ml_on = 1; run(0, 0); ck(got(201, 102, 103) && looks_host_state() == 0, "hosting with it on"); g_link_role = 0;
    g_ml_want[w][0] = 201; g_ml_on = 0; run(0, 0); ck(got(101, 102, 103), "off again: the normal looks at once");
    { static uint64_t pk[0x158 / 8];
      ml_apo_tick(); ck(g_ml_apo_state == 1 && g_dl_n == 1 && g_dl[0].id == ML_APO_PACK, "Apollyon's pack is asked for");
      ml_apo_tick(); ck(g_ml_apo_state == 1, "  and waited for");
      g_dl[0].obj = (uint8_t *)pk; g_dl[0].state = 1; ml_apo_tick(); ck(g_ml_apo_state == 2 && g_ml_apo_pack == (uint8_t *)pk, "  and found once loaded");
      ml_apo_tick(); ck(g_dl_n == 1, "  only once"); }
    ornaments();
    printf(bad ? "FAILED\n" : "mixlooks: all ok\n");
    return bad;
}
