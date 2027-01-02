/* ornaments.c (included by version_proxy.c, 2027-01-02): part of Mixed looks. A hero's ornament moved, turned and resized, and up to four more at the same time, also those of other heroes.
 * An ornament is an entity of its own. A fighter's are made by FUN_14113ef18(customization, world, actor, list) in a match and FUN_14113edf0 (the same arguments) in the menus: for the places A, B, C
 * and rank the descriptor (customization +0x68) has a model or none; the entity hangs on that place's bone of the actor with a matrix (always the one that changes nothing, FUN_14113f128), gets
 * the actor's size and goes into the list, with which the game shows, hides and deletes it. So: another matrix and size there, and for more ornaments the same function once more with a copy of
 * the customization that has another descriptor. Nothing of it is in the fight itself, only pictures.
 * save\ornaments.ini: [KnightChampion] 0=<0>,x,y,z,size,turn,tilt,roll  (0: the ornament he wears, 1-4: more, their descriptor's id; mm, percent, degrees).
 * 5: the helmet. The pieces of armour are put together into one model of the fighter and have no place of their own there. So a helmet that is moved or resized is taken out of it (by its kind of
 * piece, as the menus do when another one is chosen) and hangs as an entity of its own on the head bone, where it was (the skeleton knows each bone's place at rest). Chest and arms bend with the
 * body, they cannot be done this way.
 * LAN: every PC tells its player's choices ("FHU1|ORN|<player>|<heroes with any, bits>|<hero>|<n>,<id>,x,y,z,size,turn,tilt,roll;..", one hero each half second); the others build his fighter
 * with them. The switch is the one of Mixed looks, and as there the host's counts for everybody. */
#include "ornament_table.h"
#define OR_RVA_MESH_VT 0x03334760   /* Mesh */
#define OR_KINDS (int)(sizeof(g_or_kinds) / sizeof(g_or_kinds[0]))
#define OR_X 5                                     /* 0 the equipped one, 1-4 more */
#define OR_HELM 5                                  /* the helmet, whichever he wears */
#define OR_N 6
#define OR_FIELDS 7
struct or_one { uint64_t id; int v[OR_FIELDS]; };                    /* x y z (mm) size (percent) turn tilt roll (degrees) */
struct or_set { struct or_one e[OR_N]; };
static const char *const g_or_names[OR_FIELDS] = { "x", "y", "z", "size", "turn", "tilt", "roll" };
static const int g_or_min[OR_FIELDS] = { -2000, -2000, -2000, 10, -180, -180, -180 }, g_or_max[OR_FIELDS] = { 2000, 2000, 2000, 500, 180, 180, 180 };
static struct or_set g_or_own[ML_HEROES];
static struct { volatile uint64_t player; volatile ULONGLONG at; uint64_t have; struct or_set s[ML_HEROES]; } g_or_peer[32];
static volatile LONG g_or_change;                 /* counted up with every change: what stands is put right */
static CRITICAL_SECTION g_or_cs; static volatile LONG g_or_cs_ready;
static void or_lock(void) { if (InterlockedCompareExchange(&g_or_cs_ready, 1, 0) == 0) { InitializeCriticalSection(&g_or_cs); g_or_cs_ready = 2; } while (g_or_cs_ready != 2) Sleep(0); EnterCriticalSection(&g_or_cs); }
static void or_unlock(void) { LeaveCriticalSection(&g_or_cs); }
static int or_plain(const struct or_one *o) { for (int i = 0; i < OR_FIELDS; i++) if (o->v[i] != (i == 3 ? 100 : 0)) return 0; return 1; }
static int or_is(int i, const struct or_one *o) { return i && i < OR_X ? o->id != 0 : !or_plain(o); }
static int or_any(const struct or_set *s) { for (int i = 0; i < OR_N; i++) if (or_is(i, &s->e[i])) return 1; return 0; }
static void or_clear(struct or_set *s) { memset(s, 0, sizeof(*s)); for (int i = 0; i < OR_N; i++) s->e[i].v[3] = 100; }
static int or_known(uint64_t id, int *kind, int *hero) {
    for (int k = 0; id && k < OR_KINDS; k++) for (int h = 0; h < ML_HEROES; h++) if (g_or_kinds[k].id[h] == id) { if (kind) *kind = k; if (hero) *hero = h; return 1; }
    return 0;
}
/* "<id>,x,y,z,size,turn,tilt,roll"; whatever comes from a file or another PC is brought into its limits */
static int or_parse(const char *t, struct or_one *o) {
    unsigned long long id; int v[OR_FIELDS];
    if (sscanf(t, "%llu,%d,%d,%d,%d,%d,%d,%d", &id, &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6]) != 8) return 0;
    o->id = or_known(id, NULL, NULL) ? id : 0;
    for (int i = 0; i < OR_FIELDS; i++) o->v[i] = v[i] < g_or_min[i] ? g_or_min[i] : v[i] > g_or_max[i] ? g_or_max[i] : v[i];
    return 1;
}
static int or_text(const struct or_one *o, char *b, size_t n) {
    return snprintf(b, n, "%llu,%d,%d,%d,%d,%d,%d,%d", (unsigned long long)o->id, o->v[0], o->v[1], o->v[2], o->v[3], o->v[4], o->v[5], o->v[6]);
}
static void or_load(void) {
    char p[MAX_PATH], v[120], k[4];
    mod_file(p, "save\\ornaments.ini");
    or_lock();
    for (int h = 0; h < ML_HEROES; h++) {
        or_clear(&g_or_own[h]);
        for (int i = 0; i < OR_N; i++) { snprintf(k, sizeof(k), "%d", i); if (GetPrivateProfileStringA(g_ml_heroes[h].name, k, "", v, sizeof(v), p)) or_parse(v, &g_or_own[h].e[i]); }
    }
    or_unlock();
    InterlockedIncrement(&g_or_change);
}
static void or_save(int h, int i) {
    char p[MAX_PATH], v[120], k[4];
    mod_file(p, "save\\ornaments.ini"); snprintf(k, sizeof(k), "%d", i);
    const struct or_one *o = &g_or_own[h].e[i];
    int keep = o->id || !or_plain(o);
    if (keep) or_text(o, v, sizeof(v));
    WritePrivateProfileStringA(g_ml_heroes[h].name, k, keep ? v : NULL, p);
}
/* ---- whose fighter is made: this PC's own player (also in the menus), another one of the LAN (his choices), or nobody's */
static uint64_t or_agent_of(uint8_t *cust) {       /* the player whose fighter this is, 0 = a bot or not found */
    uint8_t *m = *(uint8_t **)(g_game_base + 0x042BBA58), *s = rd_ok(m, 0xE0) ? *(uint8_t **)(m + 0xD8) : NULL;
    uint32_t n = rd_ok(s, 0x820) ? *(uint32_t *)(s + 0x818) & 0x3FFF : 0;
    uint8_t **a = n ? *(uint8_t ***)(s + 0x810) : NULL;
    for (uint32_t i = 0; i < n && rd_ok(a, 8 * (size_t)n); i++)
        if (rd_ok(a[i], 0xC8) && *(uint8_t **)(a[i] + 0xC0) == cust) return *(int *)(a[i] + 0x5C) == 0 ? *(uint64_t *)a[i] : 0;
    return 0;
}
static uint64_t or_menu_player(uint8_t *c) { uint64_t id = *(uint64_t *)(c + 0x320); return !id || id == (uint64_t)-1 || id == g_ml_player ? 0 : id; }      /* a menus' customizer (see hook_MenuHero): whose hero, 0 = this PC's */
static int or_hero_of(uint8_t *cust) {
    uint8_t *d = rd_ok(cust, 0x140) ? ml_obj(*(uint8_t **)(cust + 8)) : NULL, *v = rd_ok(d, 0x210) ? *(uint8_t **)(d + 0x208) : NULL;
    return rd_ok(v, 0x18) ? ml_hero_of((uint32_t)*(uint64_t *)(v + 0x10)) : -1;
}
static int or_set_of(uint64_t player, int h, struct or_set *out) {       /* player: 0 = this PC's */
    int r = 0;
    or_clear(out);
    if (h < 0 || !ml_on()) return 0;
    or_lock();
    if (!player || player == g_ml_player) { *out = g_or_own[h]; r = or_any(out); }
    else for (int i = 0; i < 32; i++) if (g_or_peer[i].player == player && (g_or_peer[i].have >> h & 1)) { *out = g_or_peer[i].s[h]; r = or_any(out); }
    or_unlock();
    return r;
}
/* ---- the models: a descriptor's are loaded once it is chosen and stay (a few small ones) */
static struct { uint64_t id; uint8_t *d; } g_or_have[256]; static int g_or_have_n;
static uint8_t *or_desc(uint64_t id, int *ready) {       /* main thread */
    *ready = 0;
    for (int i = 0; i < g_or_have_n; i++) if (g_or_have[i].id == id) { *ready = ((uint8_t (*)(uint8_t *))(g_game_base + 0x0122E5D8))(g_or_have[i].d) != 0; return g_or_have[i].d; }
    uint8_t *d = g_or_have_n < 256 && or_known(id, NULL, NULL) ? apo_obj(id) : NULL;
    if (!rd_ok(d, 0x1B0) || *(uint8_t **)d != g_game_base + 0x033B7B40) return NULL;
    ((void (*)(uint8_t *, uint64_t, int))(g_game_base + 0x0122E5F0))(d, 0, 0);       /* both bodies */
    g_or_have[g_or_have_n].id = id; g_or_have[g_or_have_n++].d = d;
    return d;
}
/* ---- where it hangs */
static void or_matrix(const struct or_one *o, float *m) {      /* rows: the three axes, the place */
    const float r = 0.01745329252f, a = o->v[4] * r, b = o->v[5] * r, c = o->v[6] * r;      /* turn (up axis), tilt (to the side axis), roll (forward axis) */
    const float ca = cosf(a), sa = sinf(a), cb = cosf(b), sb = sinf(b), cc = cosf(c), sc = sinf(c);
    const float M[16] = { ca * cc + sa * sb * sc, sa * cb, -ca * sc + sa * sb * cc, 0,
                          -sa * cc + ca * sb * sc, ca * cb, sa * sc + ca * sb * cc, 0,
                          cb * sc, -sb, cb * cc, 0,
                          o->v[0] * 0.001f, -o->v[1] * 0.001f, o->v[2] * 0.001f, 1 };      /* (a bone's y goes backwards) */
    memcpy(m, M, sizeof(M));
}
/* the middle of a model (an entity of the files), by the boxes of its meshes (Mesh +0xB8: min, max, 0 = a box): an ornament turns and grows around it, not around the bone */
static float or_mid(uint8_t *model, float *c) {      /* returns how far it reaches from its zero point */
    float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f }; int n = 0;
    float far2 = 0;
    c[0] = c[1] = c[2] = 0;
    if (!rd_ok(model, 0x1B0)) return 0;
    uint8_t **a = ((uint8_t **(*)(uint8_t *))(g_game_base + 0x01068C54))(model), **e = ((uint8_t **(*)(uint8_t *))(g_game_base + 0x01068CB8))(model);
    for (; a && a < e && rd_ok(a, 8); a++) {
        uint8_t *h = rd_ok(*a, 0x38) && (*a)[0x28] & 1 ? *(uint8_t **)(*a + 0x30) : NULL, *o = rd_ok(h, 0x18) ? ml_obj(h) : NULL;
        if (!rd_ok(o, 0xF8) || *(uint8_t **)o != g_game_base + OR_RVA_MESH_VT || *(int *)(o + 0xD0)) continue;
        const float *b = (const float *)(o + 0xB8);
        for (int i = 0; i < 3; i++) { if (b[i] < lo[i]) lo[i] = b[i]; if (b[3 + i] > hi[i]) hi[i] = b[3 + i]; }
        n++;
    }
    for (int i = 0; n && i < 3; i++) if (hi[i] - lo[i] < 5 && lo[i] > -5 && hi[i] < 5) { c[i] = (lo[i] + hi[i]) * 0.5f; const float d = fmaxf(fabsf(lo[i]), fabsf(hi[i])); far2 += d * d; }
    return sqrtf(far2);
}
/* The game decides by an entity's box whether it is in the picture (Entity +0x148, along the axes of the world, from its zero point; see props.c). An ornament has one of +-25 cm for all, and a helmet's
 * zero point is between the feet: so here it is a box around the zero point that holds the model however it is turned, for the scene's record of this frame too. Every frame: the game makes it anew */
static void or_box(uint8_t *e, float reach) {
    float *v = (float *)(e + 0x148), b[6] = { -reach, -reach, -reach, reach, reach, reach };
    if (!(reach > 0) || !memcmp(v, b, sizeof(b)) || !*(uint8_t **)(e + 0xD0)) return;
    uint8_t *rec = ((uint8_t *(*)(void *))(g_game_base + 0x0033FFEC))(e);
    if (!rec) return;
    memcpy(v, b, sizeof(b)); *(int *)(e + 0x160) = 0;
    *(uint32_t *)(rec + 0x7C) |= 1;
    ((void (*)(void *, void *, void *))(g_game_base + 0x006B9A40))(v, rec + 0x40, rec + 0x50);
}
static const uint32_t g_or_bone[4] = { 0x0CE36A29, 0x95EA3B93, 0xE2ED0B05, 0x446B3301 };       /* ORNAMENT_ANCHOR_A, _B, _C, _RANK */
#define OR_BONE_HEAD 0x07C159A2                     /* (a bone's number is the crc32 of its name) */
#define OR_BONE_REF  0x2C52CBB0                     /* Reference: the places at rest count from it, it is 1.07 m up itself */
/* where the head bone is at rest (place, turn) in the space the models are made in */
static int or_head(uint8_t *sk, const float *mid, float *pos, float *q) {
    uint32_t na = rd_ok(sk, 0x100) ? *(uint32_t *)(sk + 0xF0) & 0x3FFF : 0; uint8_t **ad = na ? *(uint8_t ***)(sk + 0xE8) : NULL; float up = 0; int got = 0;
    for (int k = -1; k < (int)na && !got; k++) {
        uint8_t *o = ml_obj(k < 0 ? *(uint8_t **)(sk + 0xE0) : ad[k]);
        uint32_t n = rd_ok(o, 0xB0) ? *(uint32_t *)(o + 0x30) & 0x3FFF : 0; uint8_t **b = n ? *(uint8_t ***)(o + 0x28) : NULL;
        for (uint32_t i = 0; i < n && rd_ok(b, 8 * (size_t)n); i++) {
            if (!rd_ok(b[i], 0xA0)) continue;
            uint32_t id = *(uint32_t *)(b[i] + 0x50);
            if (id == OR_BONE_REF) up = *(float *)(b[i] + 0x38);
            if (id == OR_BONE_HEAD) { memcpy(pos, b[i] + 0x10, 12); memcpy(q, b[i] + 0x20, 16); got = 1; }
        }
    }
    if (fabsf(mid[2] - pos[2]) > fabsf(mid[2] - pos[2] - up)) pos[2] += up;      /* models count from the ground */
    return got;
}
/* the matrix of a helmet: turned and moved around its own middle as an ornament is (the models have the same axes: to the side, back, up), then into the space the skeleton is at rest in (forward, left,
 * up: a quarter turn) and from there into the head bone's */
static int or_helm_matrix(uint8_t *sk, const struct or_one *o, const float *mid, float scale, float *m) {
    float u[16], L[9], t[3], p[3] = { 0, 0, 0 }, q[4] = { 0, 0, 0, 1 }; const float s = o->v[3] * 0.01f; float rest[3] = { mid[0] / scale, mid[1] / scale, mid[2] / scale };
    if (!or_head(sk, rest, p, q)) return 0;
    or_matrix(o, u);
    static const float K[9] = { 0, 1, 0, -1, 0, 0, 0, 0, 1 };       /* rows: where the model's side, back and up are in the skeleton's space */
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) { L[3 * i + j] = 0; for (int a = 0; a < 3; a++) L[3 * i + j] += u[4 * i + a] * K[3 * a + j]; }
    for (int j = 0; j < 3; j++) { t[j] = -p[j] * scale; for (int a = 0; a < 3; a++) t[j] += (mid[a] + u[12 + a]) * K[3 * a + j] - s * mid[a] * L[3 * a + j]; }
    const float x = q[0], y = q[1], z = q[2], w = q[3], R[9] = { 1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y), 2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x), 2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y) };
    memset(m, 0, 64); m[15] = 1;
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) for (int a = 0; a < 3; a++) m[4 * i + j] += L[3 * i + a] * R[3 * a + j];
    for (int j = 0; j < 3; j++) for (int a = 0; a < 3; a++) m[12 + j] += t[a] * R[3 * a + j];
    return 1;
}
/* not every hero has every place (the ornaments for shoulders): then it hangs on the head, and can be moved from there */
static int or_has_bone(uint8_t *sk, uint32_t id) { return (((uint32_t (*)(uint8_t *, uint32_t))(g_game_base + 0x005AA0E4))(sk, id) & 0xFFFF) < 0xFFF; }
static int or_hang(int slot, uint8_t *actor, uint8_t *ent, const struct or_one *o, const float *mid) {       /* FUN_14113f128 with a matrix of ours; mid: the model's middle at its normal size */
    __attribute__((aligned(16))) float m[16]; __attribute__((aligned(16))) uint64_t a[8], b[8];
    uint8_t *sk = actor ? ((uint8_t *(*)(uint8_t *))(g_game_base + 0x01068730))(actor) : NULL;
    if (!sk || slot < 0 || slot > 4) return 0;
    if (slot == 4) { if (!or_helm_matrix(sk, o, mid, *(float *)(actor + 0x114), m)) return 0; }
    else or_matrix(o, m);
    const float s = o->v[3] * 0.01f;
    for (int i = 0; i < 3 && slot < 4; i++) m[12 + i] += mid[i] - s * (mid[0] * m[i] + mid[1] * m[4 + i] + mid[2] * m[8 + i]);      /* the middle stays where it is */
    void *q = ((void *(*)(uint8_t *, void *, uint32_t))(g_game_base + 0x005AA088))(sk, a, slot < 4 && or_has_bone(sk, g_or_bone[slot]) ? g_or_bone[slot] : OR_BONE_HEAD);
    q = ((void *(*)(void *, void *))(g_game_base + 0x01062A0C))(b, q);
    ((void (*)(uint8_t *, void *, const float *))(g_game_base + 0x01064098))(ent, q, m);
    ((void (*)(void *))(g_game_base + 0x00487410))(a);
    return 1;
}
static void or_size(uint8_t *ent, const float *base, int percent) {
    float s[3] = { base[0] * percent * 0.01f, base[1] * percent * 0.01f, base[2] * percent * 0.01f };
    ((void (*)(uint8_t *, const float *))(g_game_base + 0x010661E0))(ent, s);
}
/* ---- what stands now, so that a change shows at once. Handles: the game's own (+0 the object, emptied when it is deleted; +8 holders) */
typedef void (*pfn_OrnSpawn)(uint8_t *cust, void *world, uint8_t *actor, void *list);
static pfn_OrnSpawn orig_OrnSpawn, orig_OrnSpawnMenu;
static uint8_t *or_hold(void *obj) { return ((uint8_t *(*)(void *, void *))(g_game_base + 0x0076C6E8))(g_game_base + 0x03E85C60, obj); }
static void or_drop(uint8_t *h) { if (h && InterlockedDecrement((volatile LONG *)(h + 8)) == 0 && !(*(uint32_t *)(h + 0xC) & 0xC0FFFFFF)) ((void (*)(void *, void *))(g_game_base + 0x0076C870))(g_game_base + 0x03E85C60, h); }
static struct or_live { uint8_t *ent, *actor; uint64_t player, id; int hero, i, slot; float base[3], mid[3], reach; struct or_one now; } g_or_live[256];
static struct or_body { uint8_t *actor; uint64_t player; int hero, menu; uint8_t cust[0x140], *own; void *world, *list; pfn_OrnSpawn fn; uint64_t helm; } g_or_body[96];      /* fighters; those of the menus can get more */
#define OR_BODIES 96
static volatile DWORD g_or_thread; static struct or_set g_or_cur; static struct or_body g_or_now; static int g_or_i;
typedef void (*pfn_OrnAttach)(int slot, uint8_t *actor, uint8_t *ent);
static pfn_OrnAttach orig_OrnAttach;
static void hook_OrnAttach(int slot, uint8_t *actor, uint8_t *ent) {
    if (g_or_thread == GetCurrentThreadId() && g_or_i == OR_HELM) slot = 4;
    const struct or_one *o = &g_or_cur.e[g_or_i];
    const int ours = g_or_thread == GetCurrentThreadId() && ent && rd_ok(ent, 0x120);
    float base[3], mid[3], reach = 0;
    if (ours) {
        uint8_t *d = *(uint8_t **)(g_or_now.cust + 0x68), *hd = ml_obj(*(uint8_t **)(g_or_now.cust + 8));
        memcpy(base, ent + 0x114, sizeof(base));
        reach = or_mid(d && rd_ok(hd, 0x200) ? ((uint8_t *(*)(uint8_t *, int, int))(g_game_base + 0x0122E8B0))(d, *(int *)(hd + 0x1F8), slot & 3) : NULL, mid);
        for (int i = 0; i < 3; i++) mid[i] *= base[i];
    }
    uint8_t *sk = ours && g_or_i && slot < 4 ? ((uint8_t *(*)(uint8_t *))(g_game_base + 0x01068730))(actor) : NULL;
    if (!ours || (or_plain(o) && slot < 4 && !(sk && !or_has_bone(sk, g_or_bone[slot]))) || !or_hang(slot, actor, ent, o, mid)) orig_OrnAttach(slot & 3, actor, ent);
    if (!ours) return;
    if (o->v[3] != 100) or_size(ent, base, o->v[3]);
    for (int k = 0; k < 256; k++) {
        struct or_live *l = &g_or_live[k];
        if (l->ent && ml_obj(l->ent)) continue;
        or_drop(l->ent); or_drop(l->actor);
        l->actor = or_hold(actor); l->player = g_or_now.player; l->hero = g_or_now.hero; l->i = g_or_i; l->id = o->id; l->slot = slot; memcpy(l->base, base, sizeof(base)); memcpy(l->mid, mid, sizeof(mid)); l->reach = or_plain(o) && !g_or_i ? 0 : reach * base[0]; l->now = *o;
        l->ent = or_hold(ent);
        break;
    }
}
static void or_one_more(struct or_body *b, int i) {        /* his ornament no. i */
    int ready; uint8_t *d = or_desc(g_or_cur.e[i].id, &ready);
    if (!d || !ready) { static int told; if (told++ < 20) conlog("~ ornaments: %s no. %d is not %s", g_ml_heroes[b->hero].name, i, d ? "loaded yet" : "in this game"); return; }
    *(uint8_t **)(b->cust + 0x68) = d; g_or_i = i;
    b->fn(b->cust, b->world, ml_obj(b->actor), b->list);
}
/* ---- the helmet */
static uint8_t *or_helm_part(uint8_t *cust) {      /* the piece he wears now */
    uint64_t l[4] = { 0 }; uint8_t *part = NULL;
    ((void (*)(void *, int))(g_game_base + 0x00BFD940))(l, 0);
    ((void (*)(uint8_t *, void *))(g_game_base + 0x00BC540C))(cust, l);
    uint32_t n = (uint32_t)l[1] & 0x3FFF; uint8_t **a = (uint8_t **)(uintptr_t)l[0];
    for (uint32_t i = 0; i < n && rd_ok(a, 8 * (size_t)n); i++) if (rd_ok(a[i], 0x160) && *(uint8_t **)a[i] == g_game_base + ML_RVA_PART_VT && *(int *)(a[i] + 0x28) == 6) part = a[i];
    ((void (*)(void *))(g_game_base + 0x002F6FA4))(l);
    return part;
}
static uint8_t *or_helm_kind(void) { uint8_t *c = *(uint8_t **)(g_game_base + 0x0436A660); return rd_ok(c, 0x90) ? *(uint8_t **)(c + 0x50 + 8 * 6) : NULL; }      /* what the helmet's meshes are listed under (FUN_141232fb4) */
static uint8_t *or_helm_model(uint8_t *part, int body) { return rd_ok(part, 0x160) ? ml_obj(*(uint8_t **)(part + (ml_body(part, body) == 2 ? 0x148 : 0x140))) : NULL; }
static void or_helm_out(uint8_t *actor) {          /* out of the fighter's model (the second half of FUN_14122fe88: the skeleton stays, the ornaments hang on it) */
    uint8_t *v = ((uint8_t *(*)(uint8_t *, void *))(g_game_base + 0x01067E70))(actor, ((void *(*)(void))(g_game_base + 0x00AE439C))()), *kind = or_helm_kind(), *res[2] = { 0 };
    uint8_t **a = ((uint8_t **(*)(uint8_t *))(g_game_base + 0x01068C54))(actor), **e = ((uint8_t **(*)(uint8_t *))(g_game_base + 0x01068CB8))(actor);
    if (!kind || !rd_ok(v, 0x48) || !*(uint8_t **)(v + 0x40)) return;
    ((void (*)(void *, uint8_t *, uint8_t))(g_game_base + 0x00AE37D8))(res, *(uint8_t **)(v + 0x40), 0);
    for (; a && a < e; a++) { uint8_t *c = rd_ok(*a, 0x48) ? *(uint8_t **)(*a + 0x40) : NULL; if (rd_ok(c, 0x28) && *(uint8_t **)c == g_game_base + 0x03337098) ((void (*)(uint8_t *, uint8_t *))(g_game_base + 0x00AE2588))(c, kind); }
    ((void (*)(void *))(g_game_base + 0x00AE3800))(res);
}
static int or_helm_in(uint8_t *actor) {            /* is it (again) part of the fighter's model? The menus build him anew for another piece, colour or material */
    uint8_t **a = ((uint8_t **(*)(uint8_t *))(g_game_base + 0x01068C54))(actor), **e = ((uint8_t **(*)(uint8_t *))(g_game_base + 0x01068CB8))(actor), *kind = or_helm_kind();
    for (; kind && a && a < e; a++) {
        uint8_t *c = rd_ok(*a, 0x48) ? *(uint8_t **)(*a + 0x40) : NULL;
        if (!rd_ok(c, 0x28) || *(uint8_t **)c != g_game_base + 0x03337098) continue;
        uint32_t n = *(uint32_t *)(c + 0x20) & 0x3FFF; uint8_t **l = n ? *(uint8_t ***)(c + 0x18) : NULL;
        for (uint32_t i = 0; i < n && rd_ok(l, 8 * (size_t)n); i++) { uint8_t *h = rd_ok(l[i], 0x18) ? *(uint8_t **)(l[i] + 0x10) : NULL; if (rd_ok(h, 0x18) && ml_obj(h) == kind) return 1; }
    }
    return 0;
}
static void or_helm_back(struct or_body *b, uint8_t *actor) {
    uint8_t *part = b->helm ? apo_obj(b->helm) : NULL, *hd = ml_obj(*(uint8_t **)(b->cust + 8)), *model = rd_ok(hd, 0x200) ? or_helm_model(part, *(int *)(hd + 0x1F8)) : NULL, *kind = or_helm_kind();
    or_helm_out(actor);
    if (model && kind) ((void (*)(uint8_t *, uint8_t *, uint8_t *, int, int))(g_game_base + 0x0122FC40))(actor, model, kind, 0, 1);
}
static int or_helm_on(struct or_body *b, uint8_t *cust) {      /* main thread; b->actor lives, g_or_cur is his */
    static uint8_t fake[0x1B0]; uint8_t *like = apo_obj(g_or_kinds[1].id[b->hero]), *part = or_helm_part(cust), *hd = ml_obj(*(uint8_t **)(b->cust + 8)), *actor = ml_obj(b->actor);
    if (!rd_ok(like, 0x1B0) || !part || !rd_ok(hd, 0x200) || !actor || !or_helm_model(part, *(int *)(hd + 0x1F8))) { conlog("~ ornaments: %s: no helmet to move", g_ml_heroes[b->hero].name); return 0; }
    memcpy(fake, like, sizeof(fake));              /* an ornament that has the helmet's model at the first place */
    for (int i = 0; i < 8; i++) *(uint8_t **)(fake + 0x160 + 8 * i) = g_game_base + ML_RVA_NOTHING;
    *(uint8_t **)(fake + 0x160) = *(uint8_t **)(fake + 0x180) = *(uint8_t **)(part + (ml_body(part, *(int *)(hd + 0x1F8)) == 2 ? 0x148 : 0x140));
    uint8_t *was = *(uint8_t **)(b->cust + 0x68);
    *(uint8_t **)(b->cust + 0x68) = fake; g_or_i = OR_HELM; b->helm = ml_id(part);
    or_helm_out(actor);
    b->fn(b->cust, b->world, actor, b->list);
    *(uint8_t **)(b->cust + 0x68) = was;
    return 1;
}
static void or_spawn(pfn_OrnSpawn fn, uint8_t *cust, void *world, uint8_t *actor, void *list, int menu) {
    int h = or_hero_of(cust);
    uint64_t who = h < 0 ? 0 : menu ? or_menu_player((uint8_t *)world) : or_agent_of(cust);
    int ours = h >= 0 && actor && (menu || who) && ml_on();
    if (!ours) { fn(cust, world, actor, list); return; }
    or_set_of(who, h, &g_or_cur);
    g_or_now.player = who; g_or_now.hero = h; g_or_now.world = world; g_or_now.list = list; g_or_now.fn = fn; memcpy(g_or_now.cust, cust, sizeof(g_or_now.cust)); g_or_now.actor = or_hold(actor);
    g_or_thread = GetCurrentThreadId(); g_or_i = 0;
    fn(cust, world, actor, list);
    int more = 0;
    for (int i = 1; i < OR_X; i++) if (g_or_cur.e[i].id) { or_one_more(&g_or_now, i); more++; }
    g_or_now.own = cust; g_or_now.menu = menu; g_or_now.helm = 0;
    int helm = !or_plain(&g_or_cur.e[OR_HELM]) && or_helm_on(&g_or_now, cust);
    g_or_thread = 0;
    static int told; if ((more || helm || !or_plain(&g_or_cur.e[0])) && told++ < 60) conlog("~ ornaments: %s of %llx: %d more%s%s", g_ml_heroes[h].name, (unsigned long long)(who ? who : g_ml_player), more, or_plain(&g_or_cur.e[0]) ? "" : ", the equipped one is moved", helm ? ", the helmet too" : "");
    int at = -1;
    for (int k = 0; k < OR_BODIES && at < 0; k++) if (!g_or_body[k].actor || !ml_obj(g_or_body[k].actor)) at = k;
    if (at < 0) { or_drop(g_or_now.actor); return; }
    or_drop(g_or_body[at].actor); g_or_body[at] = g_or_now;
}
/* The menus: a hero there is built step by step by FUN_141794168(customizer), every frame (+0x160 the actor, +0x1A0 his customization, +0x310 the ornaments are done, +0x320 the player, +0x331 the armour is done,
 * +0x334 the colours are done). Without an equipped ornament it leaves the step with the ornaments out (FUN_141793ef0), so it is asked for here. */
typedef void (*pfn_MenuHero)(uint8_t *c);
static pfn_MenuHero orig_MenuHero;
static void hook_MenuHero(uint8_t *c) {
    orig_MenuHero(c);
    if (!ml_on() || !rd_ok(c, 0x340) || !*(uint8_t **)(c + 0x160) || !c[0x331] || c[0x32D] || *(uint8_t **)(c + 0x1A0 + 0x68)) return;
    struct or_set s;
    const int h = or_hero_of(c + 0x1A0);
    if (!or_set_of(or_menu_player(c), h, &s)) return;
    int room = 0;                                  /* (+0x310 stays set when another hero is shown, so: has this one been made already?) */
    for (int k = 0; k < OR_BODIES; k++) {
        uint8_t *a = g_or_body[k].actor ? ml_obj(g_or_body[k].actor) : NULL;
        if (!a) room = 1; else if (a == *(uint8_t **)(c + 0x160) && g_or_body[k].hero == h) return;
    }
    if (room) ((void (*)(uint8_t *, uint64_t))(g_game_base + 0x01793EF0))(c, 1);
}
static int or_menu_his(const struct or_body *b, uint8_t *actor) {      /* does the customizer still have this actor, and with this hero? */
    uint8_t *c = (uint8_t *)b->world;
    return rd_ok(c, 0x340) && *(uint8_t **)(c + 0x160) == actor && b->own == c + 0x1A0 && or_hero_of(b->own) == b->hero;
}
static void or_menu_told(uint8_t *c) {             /* something was added to his list: what FUN_141793ef0 does after it */
    uint8_t *m = rd_ok(c, 0x340) ? *(uint8_t **)(c + 0x2E0) : NULL;
    if (m) { ((void (*)(uint8_t *))(g_game_base + 0x0031274C))(m + 0x2D0); ((void (*)(uint8_t *, void *, uint32_t, int))(g_game_base + 0x016E9514))(m + 0x2D0, *(void **)(c + 0x2F8), *(uint32_t *)(c + 0x300) & 0x3FFF, 0); }
    c[0x310] = 1; c[0x334] = 0;
}
static void hook_OrnSpawn(uint8_t *cust, void *world, uint8_t *actor, void *list) { or_spawn(orig_OrnSpawn, cust, world, actor, list, 0); }
static void hook_OrnSpawnMenu(uint8_t *cust, void *world, uint8_t *actor, void *list) { or_spawn(orig_OrnSpawnMenu, cust, world, actor, list, 1); }
static int or_install(void) {
    static const uint8_t s[] = { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x68, 0x18, 0x48, 0x89, 0x70, 0x20 };
    static const uint8_t m[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10 }, a[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x7C, 0x24, 0x10 };
    if (!orig_OrnAttach) orig_OrnAttach = (pfn_OrnAttach)install_detour_to((void **)&orig_OrnAttach, g_game_base + 0x0113F128, a, sizeof(a), (void *)hook_OrnAttach, "OrnAttach");
    if (orig_OrnAttach && !orig_OrnSpawnMenu) orig_OrnSpawnMenu = (pfn_OrnSpawn)install_detour_to((void **)&orig_OrnSpawnMenu, g_game_base + 0x0113EDF0, m, sizeof(m), (void *)hook_OrnSpawnMenu, "OrnSpawnMenu");
    if (orig_OrnSpawnMenu && !orig_OrnSpawn) orig_OrnSpawn = (pfn_OrnSpawn)install_detour_to((void **)&orig_OrnSpawn, g_game_base + 0x0113EF18, s, sizeof(s), (void *)hook_OrnSpawn, "OrnSpawn");
    static const uint8_t h[] = { 0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57 };
    if (orig_OrnSpawn && !orig_MenuHero) orig_MenuHero = (pfn_MenuHero)install_detour_to((void **)&orig_MenuHero, g_game_base + 0x01794168, h, sizeof(h), (void *)hook_MenuHero, "MenuHero");
    return orig_OrnSpawn != NULL;
}
/* main thread, every frame: loads what is chosen, and puts right what stands after a change */
static void or_tick(void) {
    static LONG done = -1; static ULONGLONG next; static int on = -1;
    if (!orig_OrnSpawn || g_ml_player == (uint64_t)-1) return;
    ULONGLONG t = GetTickCount64();
    int wait = 0;
    if (on != ml_on()) { on = ml_on(); InterlockedIncrement(&g_or_change); }
    if (t > next) {                                /* (again every second: what was not loaded yet) */
        next = t + 1000;
        if (on) { or_lock(); uint64_t ids[256]; int n = 0;
            for (int h = 0; h < ML_HEROES; h++) for (int i = 1; i < OR_X; i++) {
                if (g_or_own[h].e[i].id && n < 256) ids[n++] = g_or_own[h].e[i].id;
                for (int p = 0; p < 32; p++) if (g_or_peer[p].player && (g_or_peer[p].have >> h & 1) && g_or_peer[p].s[h].e[i].id && n < 256) ids[n++] = g_or_peer[p].s[h].e[i].id;
            }
            or_unlock();
            for (int i = 0; i < n; i++) { int ready; or_desc(ids[i], &ready); }
        }
        for (int k = 0; k < OR_BODIES; k++) {      /* the menus: another helmet chosen, or the same one put back into the model */
            struct or_body *b = &g_or_body[k]; uint8_t *a = b->actor && b->menu && b->helm ? ml_obj(b->actor) : NULL;
            if (!a || !or_menu_his(b, a)) continue;
            uint8_t *part = or_helm_part(b->own); int shown = 0;
            for (int q = 0; q < 256; q++) {
                struct or_live *l = &g_or_live[q]; uint8_t *ent = l->ent && l->actor == b->actor && l->i == OR_HELM ? ml_obj(l->ent) : NULL;
                if (!ent || !l->now.v[3]) continue;
                shown = 1;
                if (part && ml_id(part) != b->helm) { struct or_one none = l->now; none.v[3] = 0; or_size(ent, l->base, 0); l->now = none; or_drop(l->ent); or_drop(l->actor); l->ent = l->actor = NULL; b->helm = 0; InterlockedIncrement(&g_or_change); }
            }
            if (shown && b->helm && or_helm_in(a)) or_helm_out(a);
        }
        InterlockedCompareExchange(&done, -1, g_or_change);
    }
    for (int k = 0; k < 256; k++) { struct or_live *l = &g_or_live[k]; uint8_t *e = l->ent && l->reach > 0 && l->now.v[3] ? ml_obj(l->ent) : NULL; if (e) or_box(e, l->reach * fmaxf(l->now.v[3] * 0.01f, 1)); }
    if (done == g_or_change) return;
    LONG c = g_or_change;
    for (int k = 0; k < 256; k++) {
        struct or_live *l = &g_or_live[k];
        uint8_t *e = l->ent ? ml_obj(l->ent) : NULL, *a = e ? ml_obj(l->actor) : NULL;
        if (!l->ent) continue;
        if (!e || !a) { or_drop(l->ent); or_drop(l->actor); l->ent = l->actor = NULL; continue; }
        struct or_set s; or_set_of(l->player, l->hero, &s);
        struct or_one o = s.e[l->i];
        if (l->i == OR_HELM ? or_plain(&o) : l->i && o.id != l->id) o.v[3] = 0;     /* taken away or another one: gone until he is made again (no size) */
        if (!memcmp(o.v, l->now.v, sizeof(o.v))) continue;
        if (l->i == OR_HELM && (!o.v[3]) != (!l->now.v[3])) for (int q = 0; q < OR_BODIES; q++) if (g_or_body[q].actor == l->actor) { if (o.v[3]) or_helm_out(a); else or_helm_back(&g_or_body[q], a); }
        or_hang(l->slot, a, e, &o, l->mid); or_size(e, l->base, o.v[3]); l->now = o; l->now.id = l->id;
        if (!l->reach && !l->i) l->reach = sqrtf(l->mid[0] * l->mid[0] + l->mid[1] * l->mid[1] + l->mid[2] * l->mid[2]) + 0.5f * l->base[0];      /* (the equipped one, changed for the first time) */
    }
    for (int k = 0; k < OR_BODIES; k++) {          /* the menus: a new one is put on at once */
        struct or_body *b = &g_or_body[k];
        uint8_t *a = b->actor ? ml_obj(b->actor) : NULL;
        if (!b->actor) continue;
        if (!a) { or_drop(b->actor); b->actor = NULL; continue; }
        if (b->menu && !or_menu_his(b, a)) { or_drop(b->actor); b->actor = NULL; continue; }
        if (!b->menu || mods_in_match() || !or_set_of(b->player, b->hero, &g_or_cur)) continue;
        for (int i = 1; i < OR_X; i++) {
            int there = 0, ready;
            if (!g_or_cur.e[i].id) continue;
            for (int q = 0; q < 256; q++) if (g_or_live[q].ent && g_or_live[q].actor == b->actor && g_or_live[q].i == i && g_or_live[q].id == g_or_cur.e[i].id) there = 1;
            if (there) continue;
            if (!or_desc(g_or_cur.e[i].id, &ready) || !ready) { wait = 1; continue; }
            g_or_now = *b; g_or_thread = GetCurrentThreadId(); or_one_more(&g_or_now, i); g_or_thread = 0; or_menu_told((uint8_t *)b->world);
        }
        if (!b->helm && !or_plain(&g_or_cur.e[OR_HELM])) { g_or_now = *b; g_or_thread = GetCurrentThreadId(); if (or_helm_on(&g_or_now, b->own)) b->helm = g_or_now.helm; g_or_thread = 0; or_menu_told((uint8_t *)b->world); }
    }
    done = wait ? -1 : c;
}
/* ---- LAN */
static void or_send(void) {                        /* link thread, every second */
    static int at; char m[900]; uint64_t have = 0;
    if (!g_link_role || g_ml_player == (uint64_t)-1 || !ml_on()) return;
    or_lock();
    for (int h = 0; h < ML_HEROES; h++) if (or_any(&g_or_own[h])) have |= 1ULL << h;
    int h = at;
    for (int k = 0; k < ML_HEROES; k++) { h = (at + k) % ML_HEROES; if (have >> h & 1) break; }
    at = (h + 1) % ML_HEROES;
    int n = snprintf(m, sizeof(m), "FHU1|ORN|%llx|%llx|%d|", (unsigned long long)g_ml_player, (unsigned long long)have, have ? h : -1);
    for (int i = 0; have && i < OR_N; i++) { const struct or_one *o = &g_or_own[h].e[i]; if (or_is(i, o)) { n += snprintf(m + n, sizeof(m) - n, "%d,", i); n += or_text(o, m + n, sizeof(m) - n); m[n++] = ';'; m[n] = 0; } }
    or_unlock();
    link_send_all(m, n);
}
static void or_recv(const char *t) {               /* link thread: after "FHU1|ORN|" */
    unsigned long long id, have; int h, at = 0, p = 0; struct or_set s;
    if (sscanf(t, "%llx|%llx|%d|%n", &id, &have, &h, &p) != 3 || !id || !p || h >= ML_HEROES || id == g_ml_player) return;
    or_clear(&s);
    for (const char *e = t + p; *e; e++) { int i = atoi(e); const char *c = strchr(e, ','); if (!c || i < 0 || i >= OR_N || !or_parse(c + 1, &s.e[i])) break; if (!(e = strchr(e, ';'))) break; }
    or_lock();
    for (int i = 0; i < 32; i++) { if (g_or_peer[i].player == id) { at = i; break; } if (g_or_peer[i].at < g_or_peer[at].at) at = i; }
    if (g_or_peer[at].player != id) { memset(&g_or_peer[at], 0, sizeof(g_or_peer[at])); g_or_peer[at].player = id; for (int i = 0; i < ML_HEROES; i++) or_clear(&g_or_peer[at].s[i]); }
    int diff = g_or_peer[at].have != have || (h >= 0 && memcmp(&g_or_peer[at].s[h], &s, sizeof(s)));
    g_or_peer[at].have = have; if (h >= 0) g_or_peer[at].s[h] = s;
    g_or_peer[at].at = GetTickCount64();
    or_unlock();
    if (diff) InterlockedIncrement(&g_or_change);
}
/* ---- ornaments_list.txt for the in-game page: number|name|picture|the heroes that have it, bits|kind */
static int or_list(void) {
    char p[MAX_PATH], name[120]; int n = 0;
    mod_file(p, "ornaments_list.txt");
    FILE *f = fopen(p, "wb");
    if (!f) return -1;
    for (int k = 0; k < OR_KINDS; k++) {
        uint64_t bits = 0, pic = 0; name[0] = 0;
        for (int h = 0; h < ML_HEROES; h++) {
            uint8_t *d = g_or_kinds[k].id[h] ? apo_obj(g_or_kinds[k].id[h]) : NULL;
            if (!rd_ok(d, 0x1B0) || *(uint8_t **)d != g_game_base + 0x033B7B40) continue;
            bits |= 1ULL << h;
            if (!name[0]) ml_text(*(uint32_t *)(d + 0x68 + 0x88), name, sizeof(name));
            if (!pic) pic = ml_pic(d + 0x68);
        }
        if (bits) { fprintf(f, "%d|%s|%llu|%llx|%s\n", k, name[0] ? name : g_or_kinds[k].kind, (unsigned long long)pic, (unsigned long long)bits, g_or_kinds[k].kind); n++; }
    }
    fclose(f);
    return n;
}
static const char *sh_name(int k);                 /* storyhero.c: the hero as the menus call him */
static void ornament_command(void *console, const char *a) {      /* fh_ornament <hero> <0-4> <setting> <value> */
    char w[5][48] = { { 0 } }, m[200]; int n = sscanf(a, "%47s %47s %47s %47s %47s", w[0], w[1], w[2], w[3], w[4]), k = 0, h = -1, i = -1, f = -1;
    if (n > 0 && !_stricmp(w[0], "list")) { snprintf(m, sizeof(m), "fh_ornament: %d kinds in ornaments_list.txt", or_list()); console_print(console, m); return; }
    if (n > 0 && !_stricmp(w[0], "reload")) { or_load(); console_print(console, "fh_ornament: ornaments.ini read again"); return; }
    if (n > 0 && !_stricmp(w[0], "now")) {          /* what stands on this PC (tests: the same on every PC of a LAN) */
        int c = 0;
        for (int q = 0; q < 256; q++) {
            const struct or_live *l = &g_or_live[q]; uint8_t *e = l->ent ? ml_obj(l->ent) : NULL; int kind = -1; char t[120];
            if (!e || !l->now.v[3] || (!l->i && or_plain(&l->now))) continue;
            or_known(l->id, &kind, NULL); or_text(&l->now, t, sizeof(t));
            snprintf(m, sizeof(m), "  %llx %s %d: %s, %s, real size %.2f", (unsigned long long)(l->player ? l->player : g_ml_player), g_ml_heroes[l->hero].name, l->i, l->i == OR_HELM ? "helmet" : kind < 0 ? "-" : g_or_kinds[kind].kind, t, *(float *)(e + 0x114));
            console_print(console, m); c++;
        }
        if (!c) console_print(console, "  no changed ornaments here");
        return;
    }
    if (!g_gear_nheroes) gear_load_heroes();
    if (n > 1) {
        struct gear_hero *g = gear_hero_by_name(w[0]); k = 1;
        if (!g) { snprintf(m, sizeof(m), "%s %s", w[0], w[1]); g = gear_hero_by_name(m); k = 2; }
        h = g ? ml_hero_named(g->internal) : ml_hero_named(w[0]); if (!g) k = 1;
    }
    if (h < 0 || k >= n) goto usage;
    i = !_stricmp(w[k], "helmet") || !_stricmp(w[k], "helm") ? OR_HELM : w[k][0] >= '0' && w[k][0] <= '9' ? atoi(w[k]) : -1;
    if (i < 0 || i >= OR_N) goto usage;
    if (!orig_OrnSpawn && !or_install()) { console_print(console, "fh_ornament: not possible with this game version"); return; }
    struct or_one *o = &g_or_own[h].e[i];
    if (k + 1 < n) {
        const char *s = w[k + 1], *v = k + 2 < n ? w[k + 2] : "";
        or_lock();
        if (!_stricmp(s, "reset")) { uint64_t id = o->id; memset(o, 0, sizeof(*o)); o->v[3] = 100; o->id = id; }
        else if (!_stricmp(s, "off") || (!_stricmp(s, "id") && fh_is_off(v))) { memset(o, 0, sizeof(*o)); o->v[3] = 100; }
        else if (!_stricmp(s, "id") && i && i < OR_X) {
            uint64_t id = _strtoui64(v, NULL, 10);
            if (id < (uint64_t)OR_KINDS) { int kind = (int)id; id = g_or_kinds[kind].id[h]; for (int q = 0; q < ML_HEROES && !id; q++) id = g_or_kinds[kind].id[q]; }      /* a number of the list: this hero's own, or another one's */
            if (or_known(id, NULL, NULL)) o->id = id; else f = -2;
        }
        else {
            for (int q = 0; q < OR_FIELDS; q++) if (!_stricmp(s, g_or_names[q])) f = q;
            if (f >= 0 && v[0]) { int x = atoi(v); o->v[f] = x < g_or_min[f] ? g_or_min[f] : x > g_or_max[f] ? g_or_max[f] : x; } else f = -2;
        }
        or_unlock();
        if (f == -2) goto usage;
        or_save(h, i); InterlockedIncrement(&g_or_change);
    }
    int kind = -1; or_known(o->id, &kind, NULL);
    char which[16]; if (i == OR_HELM) strcpy(which, "helmet"); else snprintf(which, sizeof(which), "%d", i);
    snprintf(m, sizeof(m), "fh_ornament: %s %s: %s, x %d y %d z %d size %d turn %d tilt %d roll %d%s", sh_name(h), which, !i ? "the equipped one" : i == OR_HELM ? "the one this hero wears" : kind < 0 ? "none" : g_or_kinds[kind].kind,
             o->v[0], o->v[1], o->v[2], o->v[3], o->v[4], o->v[5], o->v[6], ml_on() ? "" : " (off: fh_looks 1)");
    console_print(console, m);
    return;
usage:
    console_print(console, "Usage: fh_ornament <hero> <0-4 | helmet> <x | y | z | size | turn | tilt | roll | id | off | reset> <value>");
    console_print(console, "  0 = the equipped one, 1-4 = more; x y z in mm, size in percent; id: a number of ornaments_list.txt");
}
/* for the in-game page (overlay_ornaments.inc) */
int fhx_ornament_kind(uint64_t id) { int k; return or_known(id, &k, NULL) ? k : -1; }
int fhx_looks_hero(const char *internal) { return ml_hero_named(internal); }
