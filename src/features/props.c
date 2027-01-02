/* props.c (included by fhu_core.inc.c, 2026-12-24): objects of the game's files (crates, trees, rocks, statues ...) put into the running match: fh_prop, API version 9
 * prop_add ... (research/findings/props.md).
 *
 * The way of the game's effect "FXSpawnedEntity" (cc1f0c, cc20c8, cc22a8, cc21fc): the object from the files is only a template. FUN_141065b6c(template, &copy) makes a copy,
 * FUN_140628638(world, copy) puts it into the world, FUN_141063cc8(copy, matrix) moves it, FUN_14062867c(copy) takes it out. The world is the +0xD0 (AssociatedWorld) of an
 * entity that is in it. Templates are loaded with all they link to (dataload.c) and let go of after the match.
 *
 * The fight has a physics world of its own, apart from the one of the entities (cloth, ragdolls ...): a copy is seen, but the fighters walk through it. The map's walls and floors get
 * into the fight's world with FUN_140be2404 when the match starts (FUN_140c1d5fc); the same is done here for the parts of a copy that have a collision shape (RigidBodyComponent), in a step
 * of the simulation. The ground check of a fighter (FUN_140c005b4) remembers what it hit, with a pointer to the component: a copy with a body is never deleted during the match, only
 * put far below the map. About half of the objects have a collision shape. It is used at any size (shape_scaled). The others are only a picture in the game's files; they get a box as big as their model (Mesh +0xB8: min, max; FUN_1406bc450 makes the game's boxes),
 * for a tree only the trunk, for grass, lights, smoke ... nothing. A body needs a component to belong to: that of one hidden object, the game's invisible ground (g_prop_owner).
 * LAN: proplan.c. */
#include "prop_table.h"
#include "walls.c"
#define PROP_N ((int)(sizeof(g_prop_table) / sizeof(g_prop_table[0])))
#define PROPS_MAX 512
#define PROP_BODIES 12
/* one body in the fight's physics world: what FUN_140be2404(this, world) and FUN_140be2508(this, world) want. like: +0x40 place, +0x50 rotation, +0xC0 the component with the shape */
struct prop_body { uint8_t *like; void *none; uint32_t id, pad; void *shape; };      /* shape: a box made here, NULL = the component's own */
static struct prop { int num, state; uint64_t id; const char *name; float x, y, z, heading, scale, pitch, roll; uint8_t *ent;       /* state: 1 loading, 2 there, 3 failed, 4 taken away */
    volatile LONG solid;                           /* what the fight has to do: 1 put the bodies in, 2 take them out, 3 out and in again (moved); 0 done */
    int nbody; struct prop_body body[PROP_BODIES]; _Alignas(16) uint8_t like[PROP_BODIES][0xD0]; int want, late, gone, ladder, looks, wait; ULONGLONG late_at; volatile uint32_t scan, scan_from; volatile LONG grounded; float ground, view[6], wide[6]; uint8_t *sized_ent; ULONGLONG moved;
    int broken, stage, hid; uint32_t down, counted; volatile uint32_t stood; float used;      /* FHU_PROP_BREAKS (propbreak.c): broken: it is out of the fight for a while, down: since when; stood: when somebody was on it last; used: seconds */
    int live, link, linked, phase, open, raised; uint32_t opened;      /* FHU_PROP_USE (proplive.c): live: 1 asked for, 2 part of the match (until its end), 9 not possible; link: what a lever shall move, linked: what it does; open: a gate that a lever opened, since opened */
    int draft, told; float said[7];                /* draft: in somebody's hand (API prop_draft): only on this PC and not solid. told: the others know it; said: x y z heading scale pitch roll as they were told, or will be */
    struct prop_put { float x, y, z, heading, scale, pitch, roll, box[6], raw[6], lo[2], hi[2], zz[2]; int nbody; } made, put;      /* where its solid parts were made for, and where they are in the fight (nbody 0 = none). All that the
                                                      simulation asks for is in put: it changes in the same step on every PC, the values below are ahead of it (moved, taken away, in somebody's hand) */
    float lo[2], hi[2], zz[2], box[6], model[6]; } g_props[PROPS_MAX];                      /* main thread; solid, body: also the simulation. lo, hi: the size of the game's own shape, its axes; hi = lo: not known; box: around its solid boxes, min and max; model: around its models, as in the files.
                                                      In made and put lo, hi, zz and box are around the object as it is tilted, turned back only by its heading; raw: box in its own axes. view: Entity +0x148 as it has to be; wide: the box of the files, when it is one for more than the model (flags in the wind) */
static int g_props_n, g_prop_num;
static volatile LONG g_brk_n;                      /* how many of them can break */
static volatile uint32_t g_prop_changed;           /* simulation time of the last change */
static void *volatile g_prop_fight;                /* the fight's physics world (+0x18 the hknp world); from hook_Ground */

static int prop_exact(const char *name) {          /* the list is in the order of _stricmp; -1 = not in it */
    int lo = 0, hi = PROP_N - 1;
    while (lo <= hi) { int m = (lo + hi) / 2, c = _stricmp(g_prop_table[m].name, name); if (!c) return m; if (c < 0) lo = m + 1; else hi = m - 1; }
    return -1;
}
static int prop_find(const char *name) {           /* the exact name, or the first one with this part; -1 = none */
    int e = prop_exact(name);
    if (e >= 0) return e;
    for (int i = 0; name[0] && i < PROP_N; i++) if (flow_has(g_prop_table[i].name, name)) return i;
    return -1;
}
/* an object that is a file of its own, or one out of the file of a map section (head): then only that one and what it needs are kept */
static int prop_descriptor(uint64_t id) { return id == 0x5a9e93e2 || id == 0xc2a40180 || id == 0xc286826a; }
static int prop_load(uint64_t id, uint64_t head) {
    int was = g_dl_prop_all;
    if (prop_descriptor(id)) g_dl_prop_all = 1;
    int r = dl_load_prop(head, id);
    g_dl_prop_all = was;
    return r;
}
static uint8_t *handle_obj(void *h);
/* the entity to copy: the object itself, or of a GameplayObjectDescriptor (the ballistas) its TemplateEntity, +0x28 */
static uint8_t *prop_template(const struct dl_req *r) { return rd_ok(r->obj, 0x40) && *(uint8_t **)r->obj == g_game_base + 0x03385970 ? (uint8_t *)handle_obj(*(void **)(r->obj + 0x28)) : r->obj; }
static const struct dl_req *prop_loaded(uint64_t id) {
    for (int k = 0; k < g_dl_n; k++) if (g_dl[k].state && (g_dl[k].inner ? g_dl[k].inner : g_dl[k].id) == id) return &g_dl[k];
    return NULL;
}
static uint8_t *prop_world(void) {
    uint8_t *f = api_fighter(api_local_name());
    if (!f) return NULL;
    uint8_t *ent = ((uint8_t *(*)(void *))(*(void ***)f)[5])(f);                   /* his Entity (see featanim.c) */
    uint8_t *w = rd_ok(ent, 0x100) ? *(uint8_t **)(ent + 0xD0) : NULL;
    return rd_ok(w, 0x200) ? w : NULL;
}
#include "propturn.c"
static float far_of(float x, float y) { return sqrtf(x * x + y * y); }      /* (hypotf is the C library's too; the square root is the processor's and exact) */
static uint32_t bits_sum(uint32_t h, const void *p, size_t n) { for (const uint8_t *b = p; n--; b++) h = (h ^ *b) * 16777619u; return h; }      /* for the log: the same on both PCs? */
static void prop_matrix(const struct prop *p, float *m) {         /* rows: right, forward, up, place */
    float t[9];
    turn_rows(p->heading, p->pitch, p->roll, t);
    const float r[16] = { t[0], t[1], t[2], 0, t[3], t[4], t[5], 0, t[6], t[7], t[8], 0, p->x, p->y, p->z, 1 };
    memcpy(m, r, sizeof(r));
}
/* Its box (Entity +0x148 BoundingVolume: min, max, +0x18 0 = a box, +0x20 the matrix): by it the game decides whether it is in the picture. A box of that kind goes along the axes of the WORLD, from the object's
 * place: the game adds only the place to it (FUN_1406b7fd0), not how it is turned. It is made here from its models (prop_model), its size and how it stands, for the scene too, as entity slot 24 does it at its end
 * (FUN_14033ffec = the scene's record of it in this frame: +0x7C bit 0 = another box, +0x40 min, +0x50 max). Slot 24 itself must not be asked: it asks the models, and a Mesh answers with a point at its middle
 * (ab2fb0). Until 12-28 the box was not turned with the object: anything long or with its middle elsewhere was gone in some directions of the camera when it was turned */
static int g_prop_whole;                          /* developer (fh_prop whole 1): never out of the picture, to compare (tests/live/live_props_turned.py) */
static void prop_box_put(struct prop *p) {
    uint8_t *e = p->ent;
    if (!*(uint8_t **)(e + 0xD0) || !(p->model[3] > p->model[0])) return;      /* (in the world: before that the scene has nothing of it) */
    float *v = (float *)(e + 0x148);
    float b[6];
    for (int i = 0; i < 6; i++) b[i] = p->wide[3] > p->wide[0] ? i < 3 ? fminf(p->model[i], p->wide[i]) : fmaxf(p->model[i], p->wide[i]) : p->model[i];
    const int as_before = g_prop_whole == 2;       /* (dev: the mistake of before, to see that the test finds it) */
    turn_box(as_before ? 0 : p->heading, as_before ? 0 : p->pitch, as_before ? 0 : p->roll, b, p->view);
    for (int i = 0; i < 6; i++) p->view[i] = g_prop_whole == 1 ? i < 3 ? -3000 : 3000 : p->view[i] * p->scale;
    memcpy(v, p->view, sizeof(p->view));
    *(int *)(e + 0x160) = 0;
    uint8_t *r = ((uint8_t *(*)(void *))(g_game_base + 0x0033FFEC))(e);
    if (!r) return;                                /* (not in the scene yet: again with the next move or frame) */
    for (int i = 0; i < 3; i++) ((float *)(r + 0x70))[i] = p->scale;      /* its size: the scene has a record for each frame, and the game writes the size only when it is another one, so an object that was moved had none in it (seen: big, small, big) */
    *(uint32_t *)(r + 0x7C) |= 5;                  /* 1 = another box, 4 = another size */
    ((void (*)(void *, void *, void *))(g_game_base + 0x006B9A40))(v, r + 0x40, r + 0x50);
    p->sized_ent = e;
}
static void prop_place(struct prop *p) {
    _Alignas(16) float m[16];
    float size[3] = { p->scale, p->scale, p->scale };
    prop_matrix(p, m);
    ((void (*)(void *, float *))(g_game_base + 0x01063CC8))(p->ent, m);
    ((void (*)(void *, float *))(g_game_base + 0x010661E0))(p->ent, size);       /* Entity +0x114 ScaleVector. In the matrix alone its bounds stay small, and it is gone when they leave the picture */
    prop_box_put(p);
}
static uint8_t *g_prop_owner;                      /* the RigidBodyComponent the boxes belong to */
static uint8_t *g_prop_owner_ent;
#define FIRE_AGAIN 8000                            /* ms: that long it burns (6 health after 0.9, 2.8, 4.8 and 6.8 s); who is in the fire still catches it again then */
#define PROP_OWNER 0x45943505ULL                   /* UI_GRD_Default_InsivibleGround */
/* 0 = nothing of it is solid, 1 = a box, 2 = a tree: only the trunk */
static int prop_kind(const char *n) {
    static const char *const no[] = { "_LIG_", "_AMB_", "_VIS_", "_GRA_", "Fog", "Smoke", "Fire", "Light", "Water", "Decal", "_DEC_", "Ripple", "Dust", "Particle", "Web", "Stain", "Blood", "Shadow", "Rain", "Snow",
        "Grass", "Fern", "Ivy", "Lotus", "Flower", "Roses", "Bush", "Arbust", "Leaves", "Rope", "Chain", "Hanging", "Distortion", "Projection", "Sky", "Cloud", "Floating", "Glow", "Ember" };
    if (flow_has(n, "_VEG_") && !flow_has(n, "Stump") && !flow_has(n, "Trunk") && !flow_has(n, "Log")) {
        for (size_t i = 0; i < sizeof(no) / sizeof(no[0]); i++) if (flow_has(n, no[i])) return 0;
        return 2;
    }
    for (size_t i = 0; i < sizeof(no) / sizeof(no[0]); i++) if (flow_has(n, no[i])) return 0;
    return 1;
}
/* the model of a Visual: a Mesh, or a LODSelector with one for each distance (+0x48 the handle of the nearest's) */
static const uint8_t *prop_mesh(uint8_t **h) {
    for (int k = 0; k < 2; k++) {
        uint8_t *o = rd_ok(h, 0x18) ? *h : NULL;
        if (!rd_ok(o, 0xF0)) return NULL;
        if (*(uint8_t **)o == g_game_base + 0x03334760) return rd_ok(o, 0xF8) ? o : NULL;
        if (*(uint8_t **)o != g_game_base + 0x03335BC0) return NULL;
        h = *(uint8_t ***)(o + 0x48);
    }
    return NULL;
}
static void *prop_box(const uint8_t *min, const uint8_t *max, struct prop *p, int kind) {       /* the model's own axes, its size times the prop's */
    float lo[3], hi[3];
    memcpy(lo, min, 12); memcpy(hi, max, 12);
    _Alignas(16) float half[4] = { 0 }, mid[4] = { 0 };
    for (int i = 0; i < 3; i++) {
        if (!(hi[i] > lo[i]) || !(fabsf(lo[i]) < 1000) || !(fabsf(hi[i]) < 1000)) return NULL;
        half[i] = (hi[i] - lo[i]) * 0.5f * p->scale; mid[i] = (hi[i] + lo[i]) * 0.5f * p->scale;
    }
    if (kind == 2) {
        if (half[2] < 0.6f * p->scale) return NULL;                                /* low plants */
        half[0] = half[1] = fminf(0.3f * p->scale, half[0]); mid[0] = mid[1] = 0;     /* the trunk stands at the model's middle */
    }
    if (half[0] < 0.02f && half[1] < 0.02f) return NULL;
    for (int i = 0; i < 3; i++) if (half[i] < 0.03f) half[i] = 0.03f;
    int one = !(p->box[3] > p->box[0]);
    for (int i = 0; i < 3; i++) { p->box[i] = one ? mid[i] - half[i] : fminf(p->box[i], mid[i] - half[i]); p->box[i + 3] = one ? mid[i] + half[i] : fmaxf(p->box[i + 3], mid[i] + half[i]); }
    return ((void *(*)(float *, float *, float))(g_game_base + 0x006BC450))(half, mid, 0);
}
static void prop_body_put(struct prop *p, uint8_t *comp, void *shape) {
    uint8_t *l = p->like[p->nbody];
    const float at[4] = { p->x, p->y, p->z, 1 };
    float q[4];
    turn_quat(p->heading, p->pitch, p->roll, q);
    memset(l, 0, sizeof(p->like[0]));
    memcpy(l + 0x40, at, 16); memcpy(l + 0x50, q, 16); memcpy(l + 0xC0, &comp, 8);
    struct prop_body *bd = &p->body[p->nbody++];
    if (!bd->like) bd->id = 0xffffff;
    bd->like = l; bd->shape = shape;
}
static const uint8_t *prop_shape(const uint8_t *comp);
/* how big it looks: around all its models; of an entity whose looks hang on it in another way (the game's spike barricades): its solid shape */
static void prop_model(struct prop *p) {
    uint8_t **c = *(uint8_t ***)(p->ent + 0xF0);
    int n = *(int *)(p->ent + 0xF8) & 0x3fff, any = 0;
    memset(p->model, 0, sizeof(p->model));
    for (int i = 0; rd_ok(c, 8 * (size_t)n) && i < n; i++) {
        const uint8_t *m = rd_ok(c[i], 0x60) && *(uint8_t **)c[i] == g_game_base + 0x033350F0 ? prop_mesh(*(uint8_t ***)(c[i] + 0x30)) : NULL;
        const float *a = m ? (const float *)(m + 0xB8) : NULL;
        if (!a || !(a[3] > a[0]) || !(fabsf(a[0]) < 1000 && fabsf(a[3]) < 1000)) continue;
        for (int k = 0; k < 3; k++) { p->model[k] = any ? fminf(p->model[k], a[k]) : a[k]; p->model[k + 3] = any ? fmaxf(p->model[k + 3], a[k + 3]) : a[k + 3]; }
        any = 1;
    }
    for (int i = 0; !any && rd_ok(c, 8 * (size_t)n) && i < n; i++) {
        const uint8_t *s = rd_ok(c[i], 0x200) && *(uint8_t **)c[i] == g_game_base + 0x033639C0 ? prop_shape(c[i]) : NULL;
        if (s) { memcpy(p->model, s + 0x30, 12); memcpy(p->model + 3, s + 0x40, 12); any = 1; }
    }
}
/* the MeshShape of a RigidBodyComponent, +0x30 min, +0x40 max; NULL = another kind */
static const uint8_t *prop_shape(const uint8_t *comp) {
    uint8_t **h = *(uint8_t ***)(comp + 0x170 + 0x50), *shape = rd_ok(h, 0x18) ? *h : NULL;
    return rd_ok(shape, 0xF0) && *(uint8_t **)shape == g_game_base + 0x032D6390 ? shape : NULL;
}
/* The solid shape of a RigidBodyComponent, whatever kind it is (a mesh, a box, a list of several ..): the game's ObjectShape. Slot 14 = the physics' own (hknp) shape, slot 16 (matrix, min, max) = its box */
static uint8_t *prop_solid(const uint8_t *comp, float *min, float *max) {
    uint8_t **h = *(uint8_t ***)(comp + 0x170 + 0x50), *o = rd_ok(h, 0x18) ? *h : NULL;
    if (!rd_ok(o, 0x50) || !rd_ok(*(void **)o, 17 * 8)) return NULL;
    void **vt = *(void ***)o;
    uint8_t *hk = ((uint8_t *(*)(void *))vt[14])(o);
    if (!hk) return NULL;
    _Alignas(16) float a[4], b[4];
    ((void (*)(void *, const void *, float *, float *))vt[16])(o, g_game_base + 0x04374E00, a, b);      /* (the game's own identity matrix) */
    for (int k = 0; k < 3; k++) { if (!(b[k] >= a[k]) || !(fabsf(a[k]) < 1000) || !(fabsf(b[k]) < 1000)) return NULL; min[k] = a[k]; max[k] = b[k]; }
    return hk;
}
/* The same shape bigger or smaller, for a resized object: a compound with this one shape in it, the way the game makes its lists of shapes (FUN_1406cd8c4). Each part of a compound (0x80 bytes) has a
 * matrix, a scale (+0x40, set with FUN_141fef2a0) and its shape (+0x50). Kept for the match: the same object is often moved. */
#define SCALED_MAX 512
static struct { uint8_t *hk; float scale; void *made; } g_scaled[SCALED_MAX];
static int g_scaled_n;
static void *shape_scaled(uint8_t *hk, float scale) {      /* main thread */
    for (int i = 0; i < g_scaled_n; i++) if (g_scaled[i].hk == hk && g_scaled[i].scale == scale) return g_scaled[i].made;
    uint8_t **tls = TlsGetValue(*(uint32_t *)(g_game_base + 0x046E98A0)), *heap = tls ? tls[0x58 / 8] : NULL;      /* the physics' memory of this thread */
    if (g_scaled_n >= SCALED_MAX || !heap) return NULL;
    _Alignas(16) uint8_t part[0x80] = { 0 }, info[0x40] = { 0 };
    _Alignas(16) const float size[4] = { scale, scale, scale, 1 };
    memcpy(part, g_game_base + 0x041DF110, 0x40);
    *(uint32_t *)(part + 0xC) = 0x3F000040;
    for (int k = 0; k < 4; k++) ((float *)(part + 0x40))[k] = 1;
    ((void (*)(void *, void *))(g_game_base + 0x01FEF1B4))(part, hk);                                /* (it holds the shape) */
    ((void (*)(void *, const void *))(g_game_base + 0x01FEF1F4))(part, g_game_base + 0x041DF110);
    ((void (*)(void *, const float *, int))(g_game_base + 0x01FEF2A0))(part, size, 0);
    *(uint32_t *)(part + 0x58) = 0xFFFF0000;                                                          /* its number: 0 */
    ((void *(*)(void *, void *, int, void *))(g_game_base + 0x01FEF43C))(info, part, 1, NULL);
    void *mem = ((void *(*)(void *, int))(*(void ***)heap)[1])(heap, 0xE0), *made = mem ? ((void *(*)(void *, void *))(g_game_base + 0x01FF08C0))(mem, info) : NULL;
    ((void (*)(void *))(g_game_base + 0x01FCD45C))(hk);                                              /* (the compound holds it now) */
    if (made) { g_scaled[g_scaled_n].hk = hk; g_scaled[g_scaled_n].scale = scale; g_scaled[g_scaled_n++].made = made; }
    return made;
}
static void shapes_release(void) {                 /* the match is over, no body has them any more */
    for (int i = 0; i < g_scaled_n; i++) ((void (*)(void *))(g_game_base + 0x01FCD45C))(g_scaled[i].made);
    g_scaled_n = 0;
}
/* a model can still be on its way when the object is put up (a busy disk): measured then, its box was too small and it was gone from far away (12-28). So it is measured again for some seconds */
static void prop_again(struct prop *p) {
    float was[6];
    memcpy(was, p->model, sizeof(was));
    p->looks++;
    prop_model(p);
    if (p->want == FHU_PROP_SPIKES && p->nbody) for (int k = 0; k < 3; k++) { p->model[k] = fminf(p->model[k], was[k]); p->model[k + 3] = fmaxf(p->model[k + 3], was[k + 3]); }      /* (theirs has their points in it, prop_bodies_make) */
    if (!memcmp(was, p->model, sizeof(was))) return;
    conlog("~ props: %d %s measured again: %.2f %.2f %.2f to %.2f %.2f %.2f, before %.2f %.2f %.2f to %.2f %.2f %.2f", p->num, p->name, p->model[0], p->model[1], p->model[2], p->model[3], p->model[4], p->model[5], was[0], was[1], was[2], was[3], was[4], was[5]);
    p->sized_ent = NULL;                           /* the box again */
    if (g_link_role != 2 && !p->draft && p->want && !(p->hi[0] > p->lo[0]) && !p->ladder) p->moved = GetTickCount64();      /* its solid part is a box like the model: that again too, for everybody */
}
static int g_lines_log;
/* the solid parts of the copy (main thread, before solid is set). 0 = the hidden object isn't there yet */
static int prop_bodies_make(struct prop *p) {
    uint8_t **c = *(uint8_t ***)(p->ent + 0xF0);
    int n = *(int *)(p->ent + 0xF8) & 0x3fff, kind = prop_kind(p->name), own = 0;
    if (!kind && p->want == FHU_PROP_WALL) kind = 1;
    p->nbody = 0; p->lo[0] = p->lo[1] = p->hi[0] = p->hi[1] = p->zz[0] = p->zz[1] = 0; memset(p->box, 0, sizeof(p->box));
    if (!p->want || p->want == FHU_PROP_FIRE || p->ladder || !rd_ok(c, 8 * (size_t)n)) return 1;
    if (p->want == FHU_PROP_SPIKES) {              /* solid is only the core, 0.6 m behind the points: a fighter is kept 0.4 m from it, so who is thrown gets into them (its own shape ends at them) */
        if (!g_prop_owner) return 0;
        for (int i = 0; i < n; i++) {
            const uint8_t *s = rd_ok(c[i], 0x200) && *(uint8_t **)c[i] == g_game_base + 0x033639C0 ? prop_shape(c[i]) : NULL;
            for (int k = 0; s && k < 3; k++) { p->model[k] = fminf(p->model[k], *(float *)(s + 0x30 + k * 4)); p->model[k + 3] = fmaxf(p->model[k + 3], *(float *)(s + 0x40 + k * 4)); }
        }
        float b[6];
        memcpy(b, p->model, sizeof(b));
        for (int k = 0; k < 2; k++) { float mid = (b[k] + b[k + 3]) * 0.5f, half = fmaxf(0.1f, (b[k + 3] - b[k]) * 0.5f - 0.6f / p->scale); b[k] = mid - half; b[k + 3] = mid + half; }
        void *box = p->model[3] > p->model[0] ? prop_box((uint8_t *)b, (uint8_t *)(b + 3), p, 1) : NULL;
        if (box) prop_body_put(p, g_prop_owner, box);
        return 1;
    }
    int more = 0;
    for (int i = 0; i < n; i++) {                  /* the game's own shapes, at any size */
        if (!rd_ok(c[i], 0x200) || *(uint8_t **)c[i] != g_game_base + 0x033639C0) continue;      /* RigidBodyComponent */
        float a[3], b[3];
        uint8_t *hk = prop_solid(c[i], a, b);
        void *made = hk && p->scale != 1 ? shape_scaled(hk, p->scale) : NULL;
        if (!hk || (p->scale != 1 && !made)) { conlog("! props: a solid part of %s can't be had", p->name); continue; }
        if (p->nbody >= PROP_BODIES) { more++; continue; }
        for (int k = 0; k < 3; k++) {
            float *lo = k < 2 ? p->lo + k : p->zz, *hi = k < 2 ? p->hi + k : p->zz + 1, x = a[k] * p->scale, y = b[k] * p->scale;
            *lo = own ? fminf(*lo, x) : x; *hi = own ? fmaxf(*hi, y) : y;
        }
        prop_body_put(p, c[i], made); own = 1;
        const float *m = (const float *)(c[i] + 0x170 + 0x10);      /* RigidBody's matrix */
        static int told;
        if (told < 40 && (fabsf(m[12]) + fabsf(m[13]) + fabsf(m[14]) > 0.01f || m[0] < 0.999f || m[5] < 0.999f)) { told++; conlog("~ props: %s part %d: matrix %.2f %.2f %.2f | %.2f %.2f %.2f, at %.2f %.2f %.2f", p->name, i, m[0], m[1], m[2], m[4], m[5], m[6], m[12], m[13], m[14]); }
    }
    if (more) conlog("! props: %s has %d solid parts more than fit", p->name, more);
    if (!own && g_lines_log) {                     /* developer (fh_prop probe line): what an object without a solid part is made of */
        char t[200]; int k = 0;
        for (int i = 0; i < n && k < 180; i++) k += snprintf(t + k, sizeof(t) - k, " %llx", rd_ok(c[i], 8) ? (unsigned long long)(*(uint8_t **)c[i] - g_game_base) : 0ULL);
        conlog("~ props: %s without a solid part, made of%s", p->name, k ? t : " nothing");
    }
    if (own || !kind) return 1;
    if (!g_prop_owner) return 0;
    for (int i = 0; i < n && p->nbody < PROP_BODIES; i++) {
        if (!rd_ok(c[i], 0x60) || *(uint8_t **)c[i] != g_game_base + 0x033350F0) continue;       /* Visual: +0x30 the handle of its Mesh */
        const uint8_t *mesh = prop_mesh(*(uint8_t ***)(c[i] + 0x30));
        void *box = mesh ? prop_box(mesh + 0xB8, mesh + 0xC4, p, kind) : NULL;
        if (box) prop_body_put(p, g_prop_owner, box);
    }
    return 1;
}
static int pl_active(void);
/* is one of its models still on its way? (Visual +0x30: the handle of its Mesh or LODSelector; a handle without an object = not loaded yet) */
static int prop_loading(const struct prop *p) {
    uint8_t **c = *(uint8_t ***)(p->ent + 0xF0);
    int n = *(int *)(p->ent + 0xF8) & 0x3fff;
    for (int i = 0; rd_ok(c, 8 * (size_t)n) && i < n; i++) {
        if (!rd_ok(c[i], 0x60) || *(uint8_t **)c[i] != g_game_base + 0x033350F0) continue;
        uint8_t **h = *(uint8_t ***)(c[i] + 0x30), *o = rd_ok(h, 0x18) ? *h : NULL;
        if (rd_ok(h, 0x18) && !o) return 1;
        if (!rd_ok(o, 0xF0) || *(uint8_t **)o != g_game_base + 0x03335BC0) continue;
        h = *(uint8_t ***)(o + 0x48);
        if (rd_ok(h, 0x18) && !*h) return 1;
    }
    return 0;
}
static int prop_bodies(struct prop *p) {           /* 0 = not possible yet, again in the next frame (p->late). A box made from half of the models would be another one on every PC of a LAN */
    if (p->want && prop_loading(p)) {
        if (!p->late_at) { p->late_at = GetTickCount64(); conlog("~ props: %d %s: a model is still being loaded", p->num, p->name); }
        if (pl_active() || GetTickCount64() - p->late_at < 10000) return 0;
    }
    if (p->late_at) { p->late_at = 0; prop_model(p); p->sized_ent = NULL; }
    int r = prop_bodies_make(p);
    p->made = (struct prop_put){ .x = p->x, .y = p->y, .z = p->z, .heading = p->heading, .scale = p->scale, .pitch = p->pitch, .roll = p->roll, .nbody = p->nbody };
    memcpy(p->made.raw, p->box, sizeof(p->box));
    float own[6] = { p->lo[0], p->lo[1], p->zz[0], p->hi[0], p->hi[1], p->zz[1] };
    if (p->pitch != 0 || p->roll != 0) turn_box(0, p->pitch, p->roll, own, own);
    if (p->pitch != 0 || p->roll != 0) turn_box(0, p->pitch, p->roll, p->box, p->made.box); else memcpy(p->made.box, p->box, sizeof(p->box));
    for (int k = 0; k < 2; k++) { p->made.lo[k] = own[k]; p->made.hi[k] = own[k + 3]; }
    p->made.zz[0] = own[2]; p->made.zz[1] = own[5];
    return r;
}
#include "propsum.c"
static void prop_owner_tick(void) {                /* main thread: the hidden object, once a match */
    if (g_prop_owner || !prop_load(PROP_OWNER, 0)) return;
    for (int k = 0; k < g_dl_n; k++) if (g_dl[k].id == PROP_OWNER && g_dl[k].state == 1 && rd_ok(g_dl[k].obj, 0x1d0)) {
        uint8_t *w = prop_world(), *copy = NULL;
        if (!w) return;
        ((void (*)(void *, uint8_t **))(g_game_base + 0x01065B6C))(g_dl[k].obj, &copy);
        if (!rd_ok(copy, 0x1d0)) return;
        struct prop far_ = { .ent = copy, .z = -3000, .scale = 1 };
        prop_place(&far_);
        ((void (*)(void *, void *))(g_game_base + 0x00628638))(w, copy);
        prop_place(&far_);
        uint8_t **c = *(uint8_t ***)(copy + 0xF0);
        int n = *(int *)(copy + 0xF8) & 0x3fff;
        for (int i = 0; i < n && rd_ok(c, 8 * (size_t)n); i++) if (rd_ok(c[i], 0x200) && *(uint8_t **)c[i] == g_game_base + 0x033639C0) { own_entity(copy, 0xfffe); g_prop_owner_ent = copy; g_prop_owner = c[i]; }
        return;
    }
}
/* The map's walls, ledges and ladders are lines (GameplaySimulationGuidanceLine: +0 +4 its two points, +0x10 the kind, 10 = Wall, +0x20 what holds the points, +0x40 on, +0x48 +0x50 the lines before
 * and after it). A fighter's own movement stops at the bodies above, but a throw or a knockback is an animation: only such lines stop it, and make him hit the wall. FUN_140e988e0 gives the
 * lines in a box; four of an object's own are added. Their points go round it to the left, the side to walk on is outside. They hang together in a ring (+0x48, +0x50): without it he is caught
 * at the end of a side at some angles (12-25). */
static float g_line_at[PROPS_MAX][WALL_MAX * 2][3];                                 /* line k: from the point 2k to 2k + 1 */
static _Alignas(16) uint8_t g_line_unit[0x100];     /* a GuidanceWorldUnitData with nothing but the points, +0x50 */
static struct line_set { volatile LONG on; int n; float x, y, r, low, top; _Alignas(8) uint8_t line[WALL_MAX][0x58]; } g_line[PROPS_MAX];      /* on: 1 walls round its box, 2 a ladder, 3 walls as measured */
static void line_put(int i, int k, uint32_t kind, uint8_t *owner, const float *a, const float *b, float z) {
    uint8_t *l = g_line[i].line[k];
    for (int j = 0; j < 2; j++) { float *q = g_line_at[i][k * 2 + j]; q[0] = (j ? b : a)[0]; q[1] = (j ? b : a)[1]; q[2] = z; }
    memset(l, 0, 0x58);
    *(uint32_t *)l = (i * WALL_MAX + k) * 2; *(uint32_t *)(l + 4) = (i * WALL_MAX + k) * 2 + 1;
    *(uint32_t *)(l + 8) = *(uint32_t *)(l + 0xC) = *(uint32_t *)(g_game_base + 0x03F61908);
    *(uint32_t *)(l + 0x10) = kind; *(uint8_t **)(l + 0x18) = owner; *(uint8_t **)(l + 0x20) = g_line_unit; l[0x40] = 1;
    *(void **)(g_line_unit + 0x50) = g_line_at;
}
/* A ladder of the game (GP_INT_N_Ladder05m ..., with a GameplaySimulationLadderComponent and an ActorTrajectory, the way up): two lines, 9 = LowerLadder at its foot and 8 = UpperLadder at the top,
 * +0x18 the ladder. With them he can climb it like one of the map's (FUN_14153d1d8). The way itself: slot 67 (n) gives its points, 0 the lowest and 3 the last. */
static int prop_ladder(const struct prop *p, float *foot, float *top) {
    uint8_t **c = rd_ok(p->ent, 0x100) ? *(uint8_t ***)(p->ent + 0xF0) : NULL, *way = NULL;
    int n = c ? *(int *)(p->ent + 0xF8) & 0x3fff : 0, is = 0;
    for (int i = 0; rd_ok(c, 8 * (size_t)n) && i < n; i++) {
        uint8_t *v = rd_ok(c[i], 0x60) ? *(uint8_t **)c[i] : NULL;
        if (v == g_game_base + 0x03340AA0) is = 1; else if (v == g_game_base + 0x033F4F68) way = c[i];
    }
    if (!is || !way || (*(int *)(way + 0x40) & 0x3fff) < 4) return 0;
    _Alignas(16) float a[4] = { 0 }, b[4] = { 0 };
    void (*at)(void *, int, float *) = ((void (**)(void *, int, float *))*(void ***)way)[67];
    at(way, 0, a); at(way, 3, b);
    memcpy(foot, a, 12); memcpy(top, b, 12);
    return 1;
}
static void prop_ladder_lines(int i) {
    const struct prop *p = &g_props[i];
    float e[2][3];
    if (!prop_ladder(p, e[0], e[1])) return;
    conlog("~ props: ladder %d from %.2f %.2f %.2f to %.2f %.2f %.2f, stands at %.2f %.2f %.2f", p->num, e[0][0], e[0][1], e[0][2], e[1][0], e[1][1], e[1][2], p->x, p->y, p->z);
    float rx, ry;
    turn_of(p->put.heading, &rx, &ry);
    rx *= 0.5f; ry *= -0.5f;
    for (int k = 0; k < 2; k++) line_put(i, k, k ? 8 : 9, p->ent, (float[2]){ e[k][0] - rx, e[k][1] - ry }, (float[2]){ e[k][0] + rx, e[k][1] + ry }, e[k][2]);
    g_line[i].x = p->put.x; g_line[i].y = p->put.y; g_line[i].r = 4; g_line[i].n = 2;
    InterlockedExchange(&g_line[i].on, 2);
}
/* Walls. A shape of the game: measured (walls.c), once for each kind of object, with rays in the fight's own world, so the object has to be in it first: 0.1 s after that, the lines come after 0.2 s,
 * on a LAN after 1 s, in the same step on every PC. How high the ground is under it is asked at each place: the middle of many objects is not at their foot (a door's is half way up). (Until 12-25 the names decided: nothing called Door, Gate or Arch was a wall, so a closed door was none.) A box made here is closed all round, and so is everything that
 * shall be a Wall (FHU_PROP_WALL). */
typedef void (*pfn_Lines)(const float *m, const float *min, const float *max, void *out, uint8_t only_on);
static pfn_Lines orig_Lines;
static int g_lines_log;
#define SCAN_FROM 100
#define SCAN_WAIT 200
#define SCAN_WAIT_LAN 1000                         /* some PCs know an object already, others have to measure a whole layout first, one kind a ground check */
#define SCANS_MAX 1024
static struct { uint64_t id; int foot; float scale, pitch, roll; struct walls w; } g_scan[SCANS_MAX];      /* foot: the ground's height in the object, in quarters of a metre */
static volatile LONG g_scan_n, g_scan_due;         /* due: somebody waits for his lines */
static int prop_foot(const struct prop *p) { return (int)floorf(p->ground * 4 + 0.5f); }
static const struct walls *walls_of(const struct prop *p) { for (LONG k = 0; k < g_scan_n; k++) if (g_scan[k].id == p->id && g_scan[k].foot == prop_foot(p) && g_scan[k].scale == p->put.scale && g_scan[k].pitch == p->put.pitch && g_scan[k].roll == p->put.roll) return &g_scan[k].w; return NULL; }
struct prop_ray { uint8_t *ph; int i; };
static int prop_hit(const uint8_t *co);
static float prop_ray(void *ctx, float x, float y, float z, float dx, float dy, float len) {      /* in the object's axes: how far to a part of it, through everything else */
    const struct prop_ray *c = ctx;
    const struct prop_put *p = &g_props[c->i].put;
    float cs, sn;
    turn_of(p->heading, &cs, &sn);
    const float wx = p->x + x * cs + y * sn, wy = p->y - x * sn + y * cs, vx = dx * cs + dy * sn, vy = -dx * sn + dy * cs;
    float at = 0;
    for (int k = 0; k < 6 && at < len; k++) {
        _Alignas(16) float from[4] = { wx + vx * at, wy + vy * at, p->z + z, 0 }, to[4] = { wx + vx * len, wy + vy * len, p->z + z, 0 };
        uint8_t *arr = c->ph + 0x7b0;
        ((char (*)(void *, float *, float *, void *, uint8_t, void *))(g_game_base + 0x00BF3A38))(*(void **)(c->ph + 0x160), from, to, c->ph + 0x798, 1, arr);
        uint32_t n = *(uint32_t *)(arr + 8) & 0x3fff;
        const uint8_t *q = *(uint8_t **)arr;
        float own = WALL_OPEN, other = WALL_OPEN;
        for (uint32_t j = 0; j < n; j++, q += 0x40) {
            float d = (*(float *)q - wx) * vx + (*(float *)(q + 4) - wy) * vy;
            if (prop_hit(*(uint8_t **)(q + 0x20)) == c->i + 1) own = fminf(own, d); else other = fminf(other, d);
        }
        if (own < WALL_OPEN) return fmaxf(own, 0);
        if (other >= WALL_OPEN) break;
        at = fmaxf(other, at) + 0.02f;
    }
    return WALL_OPEN;
}
/* the ground under it, in its own height: the first thing below its foot (its place, or its lower end when that is above it) that is not itself. Nothing there: that foot */
static float prop_ground(uint8_t *ph, int i, float z0) {
    const struct prop_put *p = &g_props[i].put;
    const float up = fmaxf(z0, 0) + 0.3f, down = fminf(z0, 0) - 1;
    float at = up;
    for (int k = 0; k < 8 && at > down; k++) {
        _Alignas(16) float from[4] = { p->x, p->y, p->z + at, 0 }, to[4] = { p->x, p->y, p->z + down, 0 };
        uint8_t *arr = ph + 0x7b0;
        ((char (*)(void *, float *, float *, void *, uint8_t, void *))(g_game_base + 0x00BF3A38))(*(void **)(ph + 0x160), from, to, ph + 0x798, 1, arr);
        uint32_t n = *(uint32_t *)(arr + 8) & 0x3fff;
        const uint8_t *q = *(uint8_t **)arr;
        float map = -1e9f, prop = -1e9f;
        for (uint32_t j = 0; j < n; j++, q += 0x40) { float z = *(float *)(q + 8) - p->z; if (prop_hit(*(uint8_t **)(q + 0x20))) prop = fmaxf(prop, z); else map = fmaxf(map, z); }
        if (map > -1e8f) return fminf(map, up);
        if (prop < -1e8f) break;
        at = fminf(prop, at) - 0.02f;
    }
    return fmaxf(z0, 0);
}
static void walls_step(uint8_t *ph) {              /* simulation, a fighter's ground check (hook_Ground) */
    static volatile LONG busy;
    if (!g_scan_due || InterlockedExchange(&busy, 1)) return;
    uint32_t now = sim_time();
    for (int i = 0; i < g_props_n; i++) {
        struct prop *p = &g_props[i];
        if (!p->scan || (int32_t)(now - p->scan_from) < 0) continue;
        const struct prop_put *u = &p->put;
        const int own = u->hi[0] > u->lo[0];
        if (!p->grounded) { p->ground = prop_ground(ph, i, own ? u->zz[0] : u->box[2]); MemoryBarrier(); p->grounded = 1; }
        if (!own || p->want == FHU_PROP_WALL || walls_of(p) || g_scan_n >= SCANS_MAX) continue;
        LARGE_INTEGER a, b, f; QueryPerformanceCounter(&a); QueryPerformanceFrequency(&f);
        struct prop_ray c = { ph, i };
        struct walls *w = &g_scan[g_scan_n].w;
        const float foot = prop_foot(p) * 0.25f;
        walls_measure(prop_ray, &c, u->lo, u->hi, foot, u->zz[1], w);
        g_scan[g_scan_n].id = p->id; g_scan[g_scan_n].foot = prop_foot(p); g_scan[g_scan_n].scale = u->scale; g_scan[g_scan_n].pitch = u->pitch; g_scan[g_scan_n].roll = u->roll;
        InterlockedIncrement(&g_scan_n);
        QueryPerformanceCounter(&b);
        conlog("~ props: %s measured: %s, %d wall line(s); %.1f x %.1f m, %.1f to %.1f high, the ground at %.2f (%.1f ms)", p->name, w->rect ? "closed all round" : "open", w->rect ? 4 : w->n, u->hi[0] - u->lo[0], u->hi[1] - u->lo[1], u->zz[0], u->zz[1], p->ground, (b.QuadPart - a.QuadPart) * 1000.0 / f.QuadPart);
        if (g_lines_log) for (int k = 0; k < w->n; k++) conlog("~ props:   wall %.2f %.2f -> %.2f %.2f", w->seg[k][0], w->seg[k][1], w->seg[k][2], w->seg[k][3]);
        break;                                     /* one a step is enough */
    }
    InterlockedExchange(&busy, 0);
}
static void prop_walls(int i, const struct walls *w) {      /* w: as measured, NULL = all round its box */
    const struct prop *o_ = &g_props[i];
    const struct prop_put *p = &o_->put;
    int own = p->hi[0] > p->lo[0], n = 0;
    const float x0 = own ? p->lo[0] : p->box[0], y0 = own ? p->lo[1] : p->box[1], x1 = own ? p->hi[0] : p->box[3], y1 = own ? p->hi[1] : p->box[4], low = own ? p->zz[0] : p->box[2], high = own ? p->zz[1] : p->box[5];
    const int all_ = o_->want == FHU_PROP_WALL;     /* asked for: also one that is low or hangs, as high as a fighter */
    const float z0 = all_ ? fminf(low, o_->ground) : low, z1 = all_ ? fmaxf(high, o_->ground + 2) : high;
    if (!(x1 > x0) || !(y1 > y0) || z1 - o_->ground < 0.5f || z0 - o_->ground > 1.6f) return;              /* low: he steps or falls over it; or it hangs above him */
    const float round_[4][4] = { { x1, y0, x1, y1 }, { x1, y1, x0, y1 }, { x0, y1, x0, y0 }, { x0, y0, x1, y0 } };
    float c, s;
    turn_of(p->heading, &c, &s);
    for (int all = w ? w->n : 4; n < all; n++) {
        const float *q = w ? w->seg[n] : round_[n];
        line_put(i, n, 10, NULL, (float[2]){ p->x + q[0] * c + q[1] * s, p->y - q[0] * s + q[1] * c }, (float[2]){ p->x + q[2] * c + q[3] * s, p->y - q[2] * s + q[3] * c }, p->z + o_->ground);
    }
    if (!n) return;
    for (int a = 0; a < n; a++) {                  /* joined where one ends and the next begins, like the maps': so he gets round the corners */
        const float *o = g_line_at[i][a * 2], *e = o + 3;
        float most = 0.3f; int next = -1;
        for (int b = 0; b < n; b++) { const float *f = g_line_at[i][b * 2]; float d = far_of(e[0] - f[0], e[1] - f[1]), way = ((e[0] - o[0]) * (f[3] - f[0]) + (e[1] - o[1]) * (f[4] - f[1])) / (far_of(e[0] - o[0], e[1] - o[1]) * far_of(f[3] - f[0], f[4] - f[1]) + 1e-6f); if (a != b && d < most && way > -0.7f /* not back to back */ && !*(uint8_t **)(g_line[i].line[b] + 0x48)) { most = d; next = b; } }
        if (next >= 0) { *(uint8_t **)(g_line[i].line[a] + 0x50) = g_line[i].line[next]; *(uint8_t **)(g_line[i].line[next] + 0x48) = g_line[i].line[a]; }
    }
    g_line[i].x = p->x; g_line[i].y = p->y; g_line[i].low = p->z + z0; g_line[i].top = p->z + z1; g_line[i].r = far_of(fmaxf(fabsf(x0), fabsf(x1)), fmaxf(fabsf(y0), fabsf(y1))); g_line[i].n = n;
    InterlockedExchange(&g_line[i].on, w ? 3 : 1);
    conlog("~ props: %d has %d wall line(s), sum %08x", o_->num, n, bits_sum(2166136261u, g_line_at[i], (size_t)n * 24));
}
static void prop_lines(int i, int on, uint32_t now) {      /* simulation */
    struct prop *p = &g_props[i];
    InterlockedExchange(&g_line[i].on, 0);
    p->scan = 0;
    if (!on || !p->put.nbody || p->want == FHU_PROP_SPIKES) return;      /* (a line would stop who is thrown into spikes before them) */
    p->grounded = 0;
    p->scan_from = now + SCAN_FROM;
    p->scan = now + (pl_active() ? SCAN_WAIT_LAN : SCAN_WAIT);
    InterlockedExchange(&g_scan_due, 1);
}
/* his wall lines lead him round it there, like the map's: the contact at x y with the side n belongs to one of them */
static int prop_line_at(int i, float x, float y, float nx, float ny) {
    if (g_line[i].on != 3) return g_line[i].on == 1;
    for (int k = 0; k < g_line[i].n; k++) {
        const float *a = g_line_at[i][k * 2], *b = g_line_at[i][k * 2 + 1];
        float ex = b[0] - a[0], ey = b[1] - a[1], l = sqrtf(ex * ex + ey * ey), s = ((x - a[0]) * ex + (y - a[1]) * ey) / l, o = ((x - a[0]) * ey - (y - a[1]) * ex) / l;
        if (s > -0.1f && s < l + 0.1f && fabsf(o) < 0.4f && (nx * ey - ny * ex) / l > 0.5f) return 1;
    }
    return 0;
}
/* Each fighter's physics keeps the lines of his last 8 boxes (+0x240, 0x80 bytes each, +0x60 when it was used, 0 = empty) and finds them by the box's exact place, for ever: back on the same spot
 * he met the lines of an object that was gone. So that is emptied once for everybody after each change */
typedef void *(*pfn_LineCache)(uint8_t *ph, const float *m, const float *min, const float *max);
static pfn_LineCache orig_LineCache;
static volatile LONG g_line_ver;
static void *hook_LineCache(uint8_t *ph, const float *m, const float *min, const float *max) {
    while (!*(void *volatile *)&orig_LineCache) YieldProcessor();      /* (being installed right now) */
    static struct { uint8_t *ph; LONG ver; } seen[1024];           /* a place may be shared: then it is emptied too often */
    LONG v = g_line_ver;
    if (v) {
        uint32_t h = (uint32_t)(((uintptr_t)ph >> 4) * 2654435761u) >> 22;
        if (seen[h].ph != ph || seen[h].ver != v) { for (int i = 0; i < 8; i++) *(uint32_t *)(ph + 0x2A0 + i * 0x80) = 0; seen[h].ver = v; seen[h].ph = ph; }
    }
    return orig_LineCache(ph, m, min, max);
}
static int g_lines_off;
static void hook_Lines(const float *m, const float *min, const float *max, void *out, uint8_t only_on) {      /* several threads. m: rows and place of the box */
    while (!*(void *volatile *)&orig_Lines) YieldProcessor();      /* (being installed right now) */
    orig_Lines(m, min, max, out, only_on);
    if (g_lines_off || !out) return;
    float r = 0;
    for (int k = 0; k < 3; k++) { float a = fmaxf(fabsf(min[k]), fabsf(max[k])); r += a * a; }
    r = sqrtf(r);
    for (int i = 0; i < g_props_n; i++) {
        if (!g_line[i].on) continue;
        float d = far_of(g_line[i].x - m[12], g_line[i].y - m[13]);
        if (d > r + g_line[i].r) continue;
        const int wall = g_line[i].on != 2;        /* the box is 1 m up and down from his feet, m[14]; a wall is one for him where the object is at the height of his body, wherever its line lies */
        if (wall && (m[14] + 0.5f > g_line[i].top || m[14] + 1.6f < g_line[i].low)) continue;
        for (int k = 0; k < g_line[i].n; k++) {
            /* in the box's own axes: does the line go through it */
            const float *a = g_line_at[i][k * 2], *b = g_line_at[i][k * 2 + 1];
            float t0 = 0, t1 = 1;
            for (int x = 0; x < 3 - wall && t0 <= t1; x++) {
                float p = 0, q = 0;
                for (int j = 0; j < 3; j++) { p += (a[j] - m[12 + j]) * m[x * 4 + j]; q += (b[j] - a[j]) * m[x * 4 + j]; }
                if (fabsf(q) < 1e-5f) { if (p < min[x] || p > max[x]) t1 = -1; continue; }
                float u = (min[x] - p) / q, v = (max[x] - p) / q;
                t0 = fmaxf(t0, fminf(u, v)); t1 = fminf(t1, fmaxf(u, v));
            }
            if (t0 > t1) continue;
            uint8_t *l = g_line[i].line[k];
            ((void (*)(void *, uint8_t **))(g_game_base + 0x0030DBFC))(out, &l);
            if (g_lines_log > 0) { g_lines_log--; conlog("~ props: line %d of %d (z %.2f) for a box at %.1f %.1f %.2f, z %.2f to %.2f, reach %.1f", k, g_props[i].num, a[2], m[12], m[13], m[14], min[2], max[2], r); }
        }
    }
}
static int prop_pending(int i) { return g_props[i].solid != 0; }
static int prop_prepared(int i);
static void prop_text(int i, char *out, size_t n);
static void prop_apply(int i, const char *what);
static int back_near(int i);
#include "proplan.c"
#include "propback.c"                            /* props_step */
/* what the fight has to do with the solid parts: alone in its next step, in a LAN match when every PC is ready */
static void steps_tick(void);
static void prop_change(struct prop *p, LONG what) {
    int i = (int)(p - g_props);
    memcpy(p->said, &p->x, sizeof(p->said)); p->told = 1;
    if (g_link_role != 2) { if (pl_active()) pl_changed(i); else { g_pl[i].ver = 0; g_pl[i].when = 1; } }
    InterlockedExchange(&p->solid, what);
}
/* The death on spikes. The maps' traps (InteractiveObject) kill with an InteractiveObjectEnergyStateEffect (slot 20, FUN_1419c23bc): 10000 damage with the ActorGraphOverrideContext
 * IO_Death_Spike_Override, which has the moves "Dead Static Spike Front / Right / Back / Left": he stays stuck in them. A trap that is put into a match later isn't one of the fight's map objects,
 * so its effect never comes. Ours: the game's own match event "kill" (FUN_1412f2a98 type 11, on every PC in the same step), which makes the same damage, with that context added.
 * The context comes from the smallest file that has it; its moves are fetched like the effect does it (FUN_14120cd2c, given back with FUN_14120cde8). */
#define SPIKE_DEATH 0xd2e31d3cULL
#define SPIKE_FILE 0x165926f1dULL
static uint8_t *volatile g_spike_ov;               /* the context, its moves asked for */
/* Fire: a GP_INT_FireDamageVolume of the maps does two things to who comes in (its targeting's EnterEffects): the modifier Modifier_Generic_FireDamageOverTime (flames on him, FUN_1419c42e0) and the
 * move HitReaction_Fire_Custom of the context IO_Trap_Fire (FUN_1419c0178). The same way: a match event with the value 8 (both) or 9 (he is still in it: the modifier again). */
#define FIRE_CONTEXT 0x238dbc63eULL
#define FIRE_MOD 0x4d33ce40ULL
#define FIRE_MOVE 0xd37f4d98ULL
#define FIRE_FILE 0x14f561651ULL
#define FIRE_IN 8.0f
#define FIRE_MORE 9.0f
static uint8_t *volatile g_fire_ov, *volatile g_fire_mod;
static void fire_event(uint8_t *f, int in) {
    uint8_t *mod = g_fire_mod, *ov = g_fire_ov;
    if (mod) {
        _Alignas(16) uint8_t r[0xB80] = { 0 };     /* +0xAD9 the modifier, +0xAE9 how many choose it, +0xAED where it comes from */
        for (int i = 0; i < 16; i++) ((void (*)(void *))(g_game_base + 0x012B5DCC))(r + i * 0xAD);
        ((void (*)(void *))(g_game_base + 0x0155B934))(r);
        memcpy(r + 0xAD9, &mod, 8); memcpy(r + 0xAE9, &(int){ 1 }, 4); memcpy(r + 0xAED, &(int){ 2 }, 4);
        ((void (*)(void *, void *, void *))(g_game_base + 0x0155B99C))(r, f, f);       /* (only taken from a fighter or an object of the fight) */
    }
    uint8_t *h = in && ov ? ((uint8_t *(*)(void *, uint64_t, uint64_t))(g_game_base + 0x0076C654))(g_game_base + DL_RVA_HMGR, FIRE_MOVE, 0) : NULL, *clip = rd_ok(h, 0x18) ? *(uint8_t **)h : NULL;
    static LONG told;
    if (InterlockedIncrement(&told) <= 20) conlog("~ props: fire on %p: modifier %p, context %p, move %p%s", (void *)f, (void *)mod, (void *)ov, (void *)clip, in ? ", comes in" : "");
    if (clip && ((void *(*)(void *))(g_game_base + 0x01525CA8))(f)) {
        void *s[4] = { 0 };                        /* from whom, to whom, the move */
        ((void (*)(void *))(g_game_base + 0x0152494C))(s);
        ((void (*)(void *, void *))(g_game_base + 0x00BE5F2C))(s, f);
        ((void (*)(void *, void *))(g_game_base + 0x00BE5F2C))(s + 1, f);
        s[2] = clip;
        ((void (*)(void *, void *, void *))(g_game_base + 0x01524AF4))(s, f, ((void *(*)(void))(g_game_base + 0x019628A4))());
    }
}
static void apo_event(uint8_t *f);
typedef void (*pfn_MatchEvent)(uint8_t *mgr, uint8_t *ev);
static pfn_MatchEvent orig_MatchEvent;
static void hook_MatchEvent(uint8_t *mgr, uint8_t *ev) {      /* ev: +0 a place, +0xC the fighter's number, +0x10 type, +0x14 value */
    while (!*(void *volatile *)&orig_MatchEvent) YieldProcessor();      /* (being installed right now) */
    uint8_t *ov = g_spike_ov;
    float what = *(int *)(ev + 0x10) == 11 ? *(float *)(ev + 0x14) : 0;
    int burn = what == FIRE_IN || what == FIRE_MORE;
    if (!burn && what != 10.0f && (!ov || what != SPIKE_KILL)) { orig_MatchEvent(mgr, ev); return; }
    void *f = ((void *(*)(void *, uint32_t))(g_game_base + 0x00BF2A30))(*(void **)(mgr + 0xC0), *(uint32_t *)(ev + 0xC));
    if (!f || !(f = ((void *(*)(void *))(g_game_base + 0x014D3974))(f))) return;
    if (burn) { fire_event(f, what == FIRE_IN); return; }
    if (what == 10.0f) { apo_event(f); return; }   /* apollyon.c */
    _Alignas(16) uint8_t r[0x400] = { 0 };         /* the damage: +0x98 from whom, +0xA8 the context, +0xC4 the death's kind, +0xF8 to whom */
    ((void (*)(void *))(g_game_base + 0x00483478))(r);
    ((void (*)(void *))(g_game_base + 0x00581380))(r + 0xF8);
    ((void (*)(void *))(g_game_base + 0x0158FC30))(r);
    ((void (*)(void *, void *))(g_game_base + 0x00BE5F2C))(r + 0xF8, f);
    ((void (*)(void *, void *))(g_game_base + 0x00BE5F2C))(r + 0x98, NULL);
    *(uint8_t **)(r + 0xA8) = ov;
    *(int *)(r + 0xDC) = 2;
    ((void (*)(void *, float, int))(g_game_base + 0x017EC20C))(r, 10000.0f, 0);
    *(int *)(r + 0xC4) = 2;
    ((void (*)(void *, void *, void *))(g_game_base + 0x01590378))(r, mgr, ((void *(*)(void))(g_game_base + 0x019628A4))());
}
/* it can't be had on this PC: alone the trap comes without it. On a LAN it must not: the others would do something else in the same step. It never gets ready then, so it is only seen, everywhere */
static int hazard_without(const char *what) {
    static ULONGLONG at;
    if (GetTickCount64() - at > 10000) { at = GetTickCount64(); conlog("! props: %s could not be loaded", what); }
    return !mv_lan_active();
}
static int event_hook(void) {
    static const uint8_t b[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x55, 0x56, 0x57, 0x41, 0x54 };
    return orig_MatchEvent || (orig_MatchEvent = (pfn_MatchEvent)install_detour_to((void **)&orig_MatchEvent, g_game_base + 0x012F2A98, b, sizeof(b), (void *)hook_MatchEvent, "MatchEvent"));
}
/* the same for a fire: its modifier and the context with its move (fetched like the two effects do it) */
static int fire_ready(void) {
    if (!event_hook()) return 1;
    if (g_fire_mod && g_fire_ov) {
        uint8_t *h = *(uint8_t **)(g_fire_ov + 0x90);
        return (!h || !(*(uint32_t *)(h + 0x10) & 0x3fff)) && ((char (*)(void *))(g_game_base + 0x014D2FF0))(g_fire_mod);
    }
    const struct dl_req *o = prop_loaded(FIRE_CONTEXT), *m = prop_loaded(FIRE_MOD);
    if (!o || !m) { int a = o || dl_load_inner(FIRE_FILE, FIRE_CONTEXT), b = m || dl_load_inner(FIRE_FILE, FIRE_MOD); return (!a || !b) && !g_dl_drop_at && hazard_without("the burning"); }
    if (!o->state || !m->state) return 0;
    if (o->state != 1 || m->state != 1 || !rd_ok(o->obj, 0xA0) || *(uint8_t **)o->obj != g_game_base + 0x033DA798 || !rd_ok(m->obj, 0x118)) return hazard_without("the burning");
    ((void (*)(void *, char))(g_game_base + 0x0120CD2C))(o->obj, 0);
    ((void (*)(void *))(g_game_base + 0x014D30A8))(m->obj);
    g_fire_ov = o->obj; g_fire_mod = m->obj;
    conlog("~ props: the game's burning is there");
    return 0;
}
/* main thread, before a trap comes into the match: 1 = the death can come (or can't be had: then it is the plain one), 0 = not yet */
static int spike_ready(void) {
    if (g_spike_ov) { uint8_t *h = *(uint8_t **)(g_spike_ov + 0x90); return !h || !(*(uint32_t *)(h + 0x10) & 0x3fff); }       /* what is still on its way (the effect's slot 15) */
    if (!event_hook()) return 1;
    const struct dl_req *r = prop_loaded(SPIKE_DEATH);
    if (!r) return !dl_load_inner(SPIKE_FILE, SPIKE_DEATH) && !g_dl_drop_at && hazard_without("the death on spikes");
    if (!r->state) return 0;
    if (r->state != 1 || !rd_ok(r->obj, 0xA0) || *(uint8_t **)r->obj != g_game_base + 0x033DA798) return hazard_without("the death on spikes");
    ((void (*)(void *, char))(g_game_base + 0x0120CD2C))(r->obj, 0);
    g_spike_ov = r->obj;
    conlog("~ props: the death on spikes is there");
    return 0;
}
static void spike_release(void) {
    uint8_t *o[2] = { g_spike_ov, g_fire_ov }, *m = g_fire_mod;
    g_spike_ov = g_fire_ov = g_fire_mod = NULL;
    for (int i = 0; i < 2; i++) if (o[i]) ((void (*)(void *))(g_game_base + 0x0120CDE8))(o[i]);
    if (m) ((void (*)(void *))(g_game_base + 0x014D318C))(m);
}
#include "propbreak.c"
#include "proplive.c"
static int prop_climbed(const struct prop *p);
static void prop_take(struct prop *p) {            /* (see the top: with a body it is only put away; a ladder too, the fight knows it) */
    const int own = p->draft && !p->told;          /* nobody else ever had it */
    p->draft = 0;
    if (p->ent && ((!own && (p->nbody || p->ladder || pl_active())) || p->live)) {
        if (p->live) p->x = p->y = -20000;         /* (part of the match until its end; its sign on the map goes away with it) */
        p->z = -3000; p->state = 4; p->moved = 0;
        prop_place(p);
        prop_change(p, 2);
        return;
    }
    if (p->ent) ((void (*)(void *))(g_game_base + 0x0062867C))(p->ent);
    p->ent = NULL; p->state = 4;
    if (pl_active() && !own) prop_change(p, 2);
}
static int g_part_n, g_part_at;
/* a copy leaves the world, if it is still in one: then it is no longer in the list of solid things either, which lives on into the next match (fighters.c, fl_drop) */
static void copy_out(uint8_t *e) { if (rd_ok(e, 0x1d0) && *(uint8_t **)e == g_game_base + 0x0337AD90 && *(void **)(e + 0xD0)) ((void (*)(void *))(g_game_base + 0x0062867C))(e); }
static void props_gone(void) { for (int i = 0; i < g_props_n; i++) copy_out(g_props[i].ent); own_reset(); spike_release(); shapes_release(); g_scan_n = 0;      /* (measured again in every match: at another angle a wall can come out 6 cm away, and the other PC of a LAN has not seen the same objects before) */
    g_part_n = g_part_at = 0; for (int i = 0; i < PROPS_MAX; i++) g_line[i].on = 0; g_props_n = 0; g_prop_fight = NULL; g_prop_owner = g_prop_owner_ent = NULL; pl_reset(); back_reset(); }     /* the world is gone, and its entities with it */
/* The match is over (hook_AllOut). The flow message EngineStopped can't be waited for: it doesn't come when a match made on the CREATE MATCH page is left for the main menu, and in the next
 * match the old objects, gone with their map, were put into the fight again (crash at be2434, found by a player 12-24) */
static volatile LONG g_props_over;
static void prop_watch_tick(void);
static void props_hazards(void);
static void props_tick(void) {                      /* main thread, every frame */
    prop_watch_tick();
    steps_tick();
    own_time_tick();
    props_hazards();
    if (g_props_n && mods_in_match()) { brk_tick(); if (g_link_role != 2) live_tick(); }
    if (InterlockedExchange(&g_props_over, 0)) props_gone();
    if (!mods_in_match()) g_part_n = g_part_at = 0;      /* the next map's */
    if (g_props_n && mods_in_match()) prop_owner_tick();
    if (mods_in_match() && pl_active()) pl_tick();
    for (int i = 0; i < g_props_n; i++) {
        struct prop *p = &g_props[i];
        if (p->gone && p->state != 4 && !(p->solid && pl_set(i)) && !back_near(i) && !(p->ladder && prop_climbed(p))) { p->gone = 0; prop_take(p); }
        if (p->state == 2 && !p->gone && p->ent) {
            if (p->looks < 60 && !((++p->wait + i) & 15)) prop_again(p);
            if (p->sized_ent != p->ent) prop_box_put(p);      /* (it wasn't in the scene yet) */
            else if (memcmp(p->ent + 0x148, p->view, sizeof(p->view))) {      /* the game has made the box anew (entity slot 24, when something of the object changes) */
                static LONG told;
                const float *v = (const float *)(p->ent + 0x148);
                if (++told <= 20) conlog("~ props: %d %s: the game made its box anew (%.2f %.2f %.2f to %.2f %.2f %.2f), put right", p->num, p->name, v[0], v[1], v[2], v[3], v[4], v[5]);
                prop_box_put(p);
            }
        }
        if (p->state == 2 && p->moved && !p->draft && !(p->solid && pl_set(i)) && !back_near(i) && GetTickCount64() - p->moved > 300) {      /* (solid and not set: the change before is still being told, this one takes its place) */
            p->moved = 0; p->late = !prop_bodies(p);
            brk_whole(p);
            prop_change(p, p->late ? 0 : 3);
        }
        if (p->state == 2 && p->late && prop_bodies(p)) { p->late = 0; InterlockedExchange(&p->solid, p->broken ? 2 : 3); }      /* (the hidden object is there now) */
        if (p->state != 1) continue;
        const struct dl_req *r = prop_loaded(p->id);
        if (!r) continue;
        uint8_t *w = r->state == 1 ? prop_world() : NULL;
        if (r->state == 1 && !w) continue;
        if ((p->want == FHU_PROP_SPIKES && !spike_ready()) || (p->want == FHU_PROP_FIRE && !fire_ready())) continue;
        uint8_t *tpl = r->state == 1 ? prop_template(r) : NULL;
        if (r->state != 1 || !rd_ok(tpl, 0x1d0)) { p->state = 3; conlog("! props: %s could not be loaded", p->name); continue; }
        uint8_t *copy = NULL;
        ((void (*)(void *, uint8_t **))(g_game_base + 0x01065B6C))(tpl, &copy);
        if (!rd_ok(copy, 0x1d0)) { p->state = 3; conlog("! props: no copy of %s", p->name); continue; }
        p->ent = copy; p->state = 2;
        own_entity(copy, i);
        prop_model(p);
        p->stage = -1;
        if (brk_object(p)) brk_show(p, 100);         /* (it has a model for each stage of its damage: only the whole one) */
        if (*(int *)(copy + 0x160) == 2) memcpy(p->wide, copy + 0x148, sizeof(p->wide));
        prop_place(p);
        ((void (*)(void *, void *))(g_game_base + 0x00628638))(w, copy);
        prop_place(p);
        float foot[3], top[3];
        p->ladder = prop_ladder(p, foot, top);
        if (p->ladder && (p->scale != 1 || p->pitch != 0 || p->roll != 0)) { p->scale = 1; p->pitch = p->roll = 0; prop_place(p); }              /* the way up keeps its length, and he climbs it upright */
        if (p->draft) { p->late = 0; }
        else if (g_link_role != 2 && memcmp(p->said, &p->x, sizeof(p->said))) { p->late = 0; p->moved = p->moved ? p->moved : 1; }      /* moved while it was loading: the others hear of its new place first */
        else { p->late = !prop_bodies(p); if (!p->late) InterlockedExchange(&p->solid, p->broken ? 2 : 3); }
        conlog("~ props: %d %s at %.1f %.1f %.1f (entity %p, world %p)", p->num, p->name, p->x, p->y, p->z, (void *)copy, (void *)w);
    }
}
/* developer: fh_prop probe <n>: the next n ground checks of the fight (FUN_140c005b4: character physics, dt, place, ..): what they hit */
typedef void (*pfn_Ground)(uint8_t *ph, void *b, float *at, float c, float d, uint8_t *out);
static pfn_Ground orig_Ground;
static volatile LONG g_prop_probe, g_prop_grid;
static float g_prop_gap = 1;
static int prop_hit(const uint8_t *co);
/* trace (version 10): what a line hits in the fight's world. Asked for by the main thread, answered by the next step of the fight (hook_Ground, with that fighter's own list for the hits): the answer
 * is always the one to the last question that was answered, a step or two old */
static struct { volatile LONG ask, busy; float from[4], to[4]; int ignore; } g_trace;
static SRWLOCK g_trace_lock = SRWLOCK_INIT;
static struct { int hit, prop; float at[3], normal[3]; ULONGLONG when; char name[80]; } g_traced;
static int prop_of_box(const float *at), prop_box_at(const float *at);
static struct prop *prop_num(int num);
/* Rays of our own go into the list the fighter has for his (+0x7b0: hits of 0x40 bytes, how many). It is given back as it was: a ray of the map editor is asked on one PC only */
struct hits_kept { uint32_t n; _Alignas(16) uint8_t at[32][0x40]; };
static void hits_keep(struct hits_kept *k, const uint8_t *arr) { k->n = *(const uint32_t *)(arr + 8) & 0x3fff; if (k->n && k->n <= 32) memcpy(k->at, *(uint8_t *const *)arr, k->n * 0x40); }
static void hits_back(const struct hits_kept *k, uint8_t *arr) {
    uint32_t *n = (uint32_t *)(arr + 8), room = *n >> 14 & 0x3fff;
    if (k->n > 32 || room < k->n) return;         /* (never seen: it has a few) */
    if (k->n) memcpy(*(uint8_t **)arr, k->at, k->n * 0x40);
    *n = (*n & ~0x3fffu) | k->n;
}
static void trace_step(uint8_t *ph) {
    if (!g_trace.ask || InterlockedExchange(&g_trace.busy, 1)) return;
    _Alignas(16) float from[4], to[4];
    AcquireSRWLockShared(&g_trace_lock); memcpy(from, g_trace.from, 16); memcpy(to, g_trace.to, 16); int ignore = g_trace.ignore; ReleaseSRWLockShared(&g_trace_lock);
    InterlockedExchange(&g_trace.ask, 0);
    uint8_t *arr = ph + 0x7b0;
    ((char (*)(void *, float *, float *, void *, uint8_t, void *))(g_game_base + 0x00BF3A38))(*(void **)(ph + 0x160), from, to, ph + 0x798, 1, arr);
    uint32_t n = *(uint32_t *)(arr + 8) & 0x3fff;
    const uint8_t *h = *(uint8_t **)arr, *best = NULL;
    int num = 0;
    for (uint32_t i = 0; i < n; i++, h += 0x40) {
        if (best && *(float *)(h + 0x30) >= *(float *)(best + 0x30)) continue;
        int p = prop_hit(*(uint8_t **)(h + 0x20));
        p = p > 0 ? g_props[p - 1].num : p < 0 ? prop_of_box((const float *)h) : 0;
        if (!p || p != ignore) { best = h; num = p; }
    }
    AcquireSRWLockExclusive(&g_trace_lock);
    g_traced.hit = best != NULL; g_traced.prop = 0; g_traced.name[0] = 0; g_traced.when = GetTickCount64();
    if (best) {
        memcpy(g_traced.at, best, 12); memcpy(g_traced.normal, best + 16, 12);
        g_traced.prop = num;
        const uint8_t *co = *(uint8_t **)(best + 0x20), *e = rd_ok(co, 0x30) ? *(uint8_t **)(co + 0x20) : NULL, *s = rd_ok(e, 0x20) ? *(uint8_t **)(e + 8) : NULL;       /* its entity; +8 the name: length, .., text at +0xC */
        uint32_t len = rd_ok(s, 0x10) ? *(uint32_t *)s : 0;
        const struct prop *p = num ? prop_num(num) : NULL;
        if (p) snprintf(g_traced.name, sizeof(g_traced.name), "%s", p->name);
        else if (len && len < sizeof(g_traced.name) && rd_ok(s, 0xC + len)) { memcpy(g_traced.name, s + 0xC, len); g_traced.name[len] = 0; }
    }
    ReleaseSRWLockExclusive(&g_trace_lock);
    InterlockedExchange(&g_trace.busy, 0);
}
/* developer: fh_prop probe walls <text>: the map's own wall lines round its nearest object with that name, in the object's axes (what the level designers gave it; to compare with what is measured) */
static volatile LONG g_near_ask; static float g_near_m[12], g_near_box[6]; static char g_near_name[64];
static void lines_near(uint8_t *ph) {
    (void)ph;
    if (!g_near_ask || !InterlockedExchange(&g_near_ask, 0) || !orig_Lines) return;
    const float *m = g_near_m, *bx = g_near_box;
    _Alignas(16) float w[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, m[9], m[10], m[11], 1 };
    float r = 1.5f; for (int k = 0; k < 6; k++) if (k % 3 < 2) r = fmaxf(r, fabsf(bx[k]) + 1.5f);
    _Alignas(16) float lo[4] = { -r, -r, bx[2] - 1.5f, 0 }, hi[4] = { r, r, bx[5] + 0.5f, 0 };
    struct { uint8_t **p; uint32_t n; uint32_t pad; } out = { 0 };
    orig_Lines(w, lo, hi, &out, 0);
    conlog("~ props: %s of the map, model %.2f %.2f to %.2f %.2f, %.2f to %.2f high: %u line(s) near", g_near_name, bx[0], bx[1], bx[3], bx[4], bx[2], bx[5], out.n & 0x3fff);
    for (uint32_t i = 0; i < (out.n & 0x3fff) && i < 60; i++) {
        _Alignas(16) float a[4], b[4]; float q[2][3];
        ((void (*)(void *, float *, float *))(g_game_base + 0x00BDDD5C))(out.p[i], a, b);
        for (int e = 0; e < 2; e++) for (int k = 0; k < 3; k++) { const float *v = e ? b : a; q[e][k] = (v[0] - m[9]) * m[k * 3] + (v[1] - m[10]) * m[k * 3 + 1] + (v[2] - m[11]) * m[k * 3 + 2]; }
        conlog("~ props:   kind %d%s: %.2f %.2f %.2f -> %.2f %.2f %.2f", *(int *)(out.p[i] + 0x10), out.p[i][0x40] ? "" : " (off)", q[0][0], q[0][1], q[0][2], q[1][0], q[1][1], q[1][2]);
    }
}
static const struct prop *prop_last(void) { const struct prop *p = NULL; for (int i = 0; i < g_props_n; i++) if (g_props[i].state == 2 && (!p || g_props[i].num > p->num)) p = &g_props[i]; return p; }
static void hook_Ground(uint8_t *ph, void *b, float *at, float c, float d, uint8_t *out) {
    while (!*(void *volatile *)&orig_Ground) YieldProcessor();      /* (being installed right now) */
    if (sim_time() - g_prop_changed < 300) {       /* the rays it remembers (8 of 0x60 bytes, +0x20 = one is there) are out of date; bit 4 = cast now */
        for (int i = 0; i < 8; i++) *(float *)(ph + 0xD10 + i * 0x60 + 0x20) = *(float *)(ph + 0xA10 + i * 0x60 + 0x20) = 0;      /* (+0xA10: the same for steps to the side, FUN_140c0037c) */
        ph[0x170] |= 0x10;
    }
    orig_Ground(ph, b, at, c, d, out);
    g_prop_fight = *(void **)(ph + 0x160);
    if (g_trace.ask || g_scan_due) {
        struct hits_kept keep;
        hits_keep(&keep, ph + 0x7b0);
        trace_step(ph);
        walls_step(ph);
        hits_back(&keep, ph + 0x7b0);
    }
    lines_near(ph);
    if (g_prop_probe <= 0) return;
    if (g_prop_grid == 2) {                        /* fh_prop probe side: the fighter's own check for a step (FUN_140bf3bcc with his shape) from where he is through the last prop */
        const struct prop *p = prop_last();
        if (!p || !p->ent || fabsf(at[0] - p->x) + fabsf(at[1] - p->y) > 12) return;     /* (another fighter) */
        g_prop_grid = 0; g_prop_probe = 0;
        for (int k = 0; k < 4; k++) {
            _Alignas(16) float from[4] = { at[0], at[1], at[2] + 0.4f * k, at[3] }, to[4] = { 2 * p->x - at[0], 2 * p->y - at[1], at[2] + 0.4f * k, at[3] };
            uint8_t *arr = ph + 0x7b0;
            ((void (*)(void *, void *, float *, float *, void *, uint8_t, void *))(g_game_base + 0x00BF3BCC))(*(void **)(ph + 0x160), *(void **)(ph + 0x778), from, to, ph + 0x798, 1, arr);
            uint32_t n = *(uint32_t *)(arr + 8) & 0x3fff;
            conlog("~ props: side check at %.1f %.1f %.1f to %.1f %.1f: %u hit(s), shape %p, filter %x", from[0], from[1], from[2], to[0], to[1], n, *(void **)(ph + 0x778), *(uint32_t *)(ph + 0x798));
            uint8_t *h = *(uint8_t **)arr;
            for (uint32_t i = 0; i < n && i < 6; i++, h += 0x40) { uint8_t *co = *(uint8_t **)(h + 0x20), *e = rd_ok(co, 0x30) ? *(uint8_t **)(co + 0x20) : NULL;
                conlog("~ props:   at %.2f %.2f %.2f normal %.2f %.2f %.2f after %.2f: %s", *(float *)h, *(float *)(h + 4), *(float *)(h + 8), *(float *)(h + 16), *(float *)(h + 20), *(float *)(h + 24), *(float *)(h + 0x30), e == p->ent ? "the prop" : co == g_prop_owner ? "a box" : "the map"); }
        }
        return;
    }
    if (g_prop_grid) {                             /* fh_prop probe grid: rays from 12 m above to 6 m below, 15 x 15, g_prop_gap m apart, around the last prop: which hit it, how high */
        const struct prop *p = prop_last();
        g_prop_grid = 0;
        if (p && p->ent) {
            uint8_t *sw = **(uint8_t ***)(ph + 0x160), *cs = *(uint8_t **)(p->ent + 0xF0);
            int nc = *(int *)(p->ent + 0xF8) & 0x3fff;
            uint8_t *c = nc > 1 ? *(uint8_t **)(cs + 8) : NULL;
            conlog("~ props: the fight's physics world %p, the prop's %p, body %x, filter of the check %x", *(void **)(sw + 0x18), c ? *(void **)(c + 0x1e8) : NULL, c ? *(uint32_t *)(c + 0x1e4) : 0, *(uint32_t *)(ph + 0x798));
        }
        for (int iy = 7; p && iy >= -7; iy--) {
            char row[200]; int k = 0;
            for (int ix = -7; ix <= 7; ix++) {
                _Alignas(16) float from[4] = { p->x + ix * g_prop_gap, p->y + iy * g_prop_gap, p->z + 12, 0 }, to[4] = { p->x + ix * g_prop_gap, p->y + iy * g_prop_gap, p->z - 6, 0 };
                uint8_t *arr = ph + 0x7b0;
                ((char (*)(void *, float *, float *, void *, uint8_t, void *))(g_game_base + 0x00BF3A38))(*(void **)(ph + 0x160), from, to, ph + 0x798, 1, arr);
                uint32_t n = *(uint32_t *)(arr + 8) & 0x3fff, own = 0; float z = 0;
                uint8_t *h = *(uint8_t **)arr;
                for (uint32_t i = 0; i < n; i++, h += 0x40) { uint8_t *co = *(uint8_t **)(h + 0x20); if (prop_hit(co)) { own++; if (own == 1) z = *(float *)(h + 8); } }
                k += snprintf(row + k, sizeof(row) - k, "%6.1f/%u", own ? (double)(z - p->z) : 99.9, n);
            }
            conlog("~ props: grid y%+d:%s", iy, row);
        }
    }
    static float last[4];
    float z = *(float *)(ph + 0x175);
    if (fabsf(at[2] - last[2]) < 0.05f && fabsf(at[0] - last[0]) < 0.05f && last[3] == z) return;
    last[0] = at[0]; last[1] = at[1]; last[2] = at[2]; last[3] = z;
    InterlockedDecrement(&g_prop_probe);
    uint8_t *co = *(uint8_t **)(ph + 0x1dd), *ent = rd_ok(co, 0x30) ? *(uint8_t **)(co + 0x20) : NULL;
    conlog("~ props: ground at %.2f %.2f %.2f: z %.2f, flags %02x %02x, down to %.2f, on %p of entity %p (%llx)", at[0], at[1], at[2], z, ph[0x170], ph[0x24a], c + d, (void *)co, (void *)ent, rd_ok(ent, 0x20) ? (unsigned long long)*(uint64_t *)(ent + 0x18) : 0);
}
/* A fighter on the ground is not stopped by solid shapes: the maps have lines along their walls for that (GameplaySimulationGuidanceLine, type Wall), made when the map was built. His own
 * check of a step (FUN_140bf3bcc with his shape, +0x778) only runs in the air. So near an object it is done here, after the game has worked out his speed for this step
 * (FUN_140c01c38, slot 105 of his physics: start, end in ms, steps a second, place, speed), and the part of the speed that goes into the object is taken off: he slides along it.
 * His shape begins about half a metre above the ground: lower things he steps over, as on the map. The same numbers on every PC of a LAN match, as the objects get solid in the same step. */
typedef void (*pfn_Step)(uint8_t *ph, uint64_t t0, uint32_t t1, float rate, float *at, float *speed, float *p7);
static pfn_Step orig_Step;
static int g_prop_steplog;
static int prop_hit(const uint8_t *co) {           /* is it a part of one of the objects: its place in g_props + 1; -1 = one of the boxes */
    if (co == g_prop_owner) return -1;
    const uint8_t *e = rd_ok(co, 0x30) ? *(uint8_t **)(co + 0x20) : NULL;
    for (int i = 0; e && i < g_props_n; i++) if (g_props[i].ent == e) return i + 1;
    return 0;
}
/* v becomes the nearest speed that goes into none of the walls (their normals): itself, along one of them, or none (a corner) */
#define STEP_WALLS 6
static void step_along(float *v, const float (*wall)[2], int n) {
    float best[2] = { 0, 0 }, most = 0;
    for (int k = -1; k < n; k++) {
        float into = k < 0 ? 0 : v[0] * wall[k][0] + v[1] * wall[k][1], x = k < 0 ? v[0] : v[0] - wall[k][0] * into, y = k < 0 ? v[1] : v[1] - wall[k][1] * into, l = x * x + y * y;
        int ok = l > most;
        for (int i = 0; i < n && ok; i++) ok = i == k || x * wall[i][0] + y * wall[i][1] > -0.02f * sqrtf(l);
        if (ok) { best[0] = x; best[1] = y; most = l; }
    }
    v[0] = best[0]; v[1] = best[1];
}
/* The way along the side of an object he stands at, from the box around the game's shape: v without its part into that side. Those shapes have posts and boards that stick out; by the contacts alone
 * he was caught between two of them, on the map his line there is a straight one. 0 = he is inside the box (under an arch), or there is no way along (he walks straight into it) */
static int step_side(const struct prop_put *p, const float *at, const float *v, float *side) {
    if (!(p->hi[0] > p->lo[0]) || !(p->hi[1] > p->lo[1])) return 0;
    float cs, sn, far_ = 0;
    turn_of(p->heading, &cs, &sn);
    const float ax[2][2] = { { cs, -sn }, { sn, cs } };
    int on = -1;
    for (int k = 0; k < 2; k++) {
        float d = (at[0] - p->x) * ax[k][0] + (at[1] - p->y) * ax[k][1], out = fmaxf(p->lo[k] - d, d - p->hi[k]);
        if (out > far_) { far_ = out; on = k; }
    }
    if (on < 0) return 0;
    float along = v[0] * ax[!on][0] + v[1] * ax[!on][1];
    side[0] = ax[!on][0] * along; side[1] = ax[!on][1] * along;
    return along * along > 0.03f * (v[0] * v[0] + v[1] * v[1]);
}
static volatile LONG g_jumps;
static void fl_jump_step(uint8_t *ph, float rate, const float *at, float *speed);
/* The last steps of all fighters, bit for bit. When the game goes back because two PCs of a LAN were not the same any more ("Recovering game state") both write theirs down (fh_steps.txt in the game folder): the first line that
 * differs says where it began */
#define STEPS_N 4096
static struct { uint32_t now; float at[3], in[3], out[3]; } g_steps[STEPS_N];
static volatile LONG g_steps_n, g_steps_ask; static volatile uint32_t g_steps_top;
static void steps_note(const float *at, const float *in, const float *out) {
    uint32_t now = sim_time(), top = g_steps_top;
    if (now > top || now < 2000) g_steps_top = now;
    else if (now + 700 < top) { g_steps_top = now; InterlockedCompareExchange(&g_steps_ask, (LONG)top, 0); }
    if (g_steps_ask) return;                       /* (until it is written) */
    LONG i = (InterlockedIncrement(&g_steps_n) - 1) & (STEPS_N - 1);
    g_steps[i].now = now; memcpy(g_steps[i].at, at, 12); memcpy(g_steps[i].in, in, 12); memcpy(g_steps[i].out, out, 12);
}
static void steps_tick(void) {                     /* main thread */
    LONG top = g_steps_ask;
    if (!top) return;
    char path[MAX_PATH];
    game_dir_file(path, "fh_steps.txt");
    FILE *f = fopen(path, "a");
    if (f) {
        LONG n = g_steps_n, from = n > STEPS_N ? n - STEPS_N : 0;
        fprintf(f, "# the game went back at step %ld: step, place, speed the game wants, speed after our checks (bits)\n", top);
        for (LONG k = from; k < n; k++) { const uint32_t *u = (const uint32_t *)&g_steps[k & (STEPS_N - 1)]; if (u[0] + 4000 > (uint32_t)top) fprintf(f, "%u  %08x %08x %08x  %08x %08x %08x  %08x %08x %08x\n", u[0], u[1], u[2], u[3], u[4], u[5], u[6], u[7], u[8], u[9]); }
        fclose(f);
    }
    conlog("! LAN: the game went back at %ld (the PCs were not the same any more): fh_steps.txt", top);
    g_steps_n = 0;
    InterlockedExchange(&g_steps_ask, 0);
}
static void step_ours(uint8_t *ph, float rate, float *at, float *speed, float *p7);
static void hook_Step(uint8_t *ph, uint64_t t0, uint32_t t1, float rate, float *at, float *speed, float *p7) {
    while (!*(void *volatile *)&orig_Step) YieldProcessor();      /* (being installed right now) */
    orig_Step(ph, t0, t1, rate, at, speed, p7);
    float in[3] = { speed[0], speed[1], speed[2] };
    step_ours(ph, rate, at, speed, p7);
    steps_note(at, in, speed);
}
static volatile LONG g_sum_ask;
/* fh_prop sum (developer): the game's own sums of the state of a fighter who stands on a placed object, with the number of the object as it is and as the PCs of a LAN get it */
static void sum_step(uint8_t *ph) {
    uint8_t *ground = *(uint8_t **)(ph + 0x1D5);
    uint64_t ours = ground ? own_number(NULL, ground, 0xbff95c) : 0;
    static int no;
    if (!ours && ++no >= 60 && InterlockedExchange(&g_sum_ask, 0)) {
        const uint8_t *s = rd_ok(ground, 0x20) ? *(uint8_t **)(ground + 8) : NULL;
        uint32_t len = rd_ok(s, 0x10) ? *(uint32_t *)s : 0;
        conlog("~ props: he stands on %.*s (entity %p, number %llx), none of ours", len < 80 ? (int)len : 0, len < 80 ? (const char *)s + 0xC : "", (void *)ground, ground ? (unsigned long long)orig_NumberOf(*(void **)(g_game_base + 0x042BB870), ground) : 0ULL);
    }
    if (ours) no = 0;
    if (!ours || !InterlockedExchange(&g_sum_ask, 0)) return;
    uint32_t (*sum)(void *, void *) = (*(uint32_t (***)(void *, void *))ph)[81];
    LONG was = g_own_n;
    uint32_t with = sum(ph, ph + 0x170);
    g_own_n = 0;                                   /* as before this change */
    uint32_t without = sum(ph, ph + 0x170);
    uint64_t real = orig_NumberOf(*(void **)(g_game_base + 0x042BB870), ground);
    g_own_n = was;
    conlog("~ props: he stands on object %d, its number here %llx, in the sums %llx; sum %08x, with the number of this PC %08x", (int)(ours >> 8 & 0xffff) - 1, (unsigned long long)real, (unsigned long long)ours, with, without);
}
static void step_ours(uint8_t *ph, float rate, float *at, float *speed, float *p7) {
    if (g_sum_ask) sum_step(ph);
    brk_stood(ph, at);
    if (g_jumps) fl_jump_step(ph, rate, at, speed);          /* fighters.c */
    if (!(rate > 1)) return;
    if (g_prop_steplog > 0 && !g_props_n) { g_prop_steplog--; conlog("~ props: step at %.2f %.2f %.2f, rate %.1f, speed %.2f %.2f (p7 %.2f %.2f)", at[0], at[1], at[2], rate, speed[0], speed[1], p7[0], p7[1]); }
    int near_ = 0;
    for (int i = 0; i < g_props_n && !near_; i++) { const struct prop_put *p = &g_props[i].put; near_ = p->nbody && fabsf(p->x - at[0]) < 30 && fabsf(p->y - at[1]) < 30; }
    if (!near_) return;
    void *sim = *(void **)(ph + 0x160), *shape = *(void **)(ph + 0x778);
    float was[2] = { speed[0], speed[1] }, l = sqrtf(was[0] * was[0] + was[1] * was[1]), wall[STEP_WALLS][2];
    int nw = 0, own = 0;                           /* own: the last object with a shape of the game he touched, + 1 */
    for (int k = 0; k < STEP_WALLS && sim && shape && l > 0.01f; k++) {
        float now = sqrtf(speed[0] * speed[0] + speed[1] * speed[1]);
        if (now < 0.01f) break;
        float d = 1 / rate + 0.03f / now;           /* this step and 3 cm more */
        _Alignas(16) float from[4] = { at[0], at[1], at[2], at[3] }, to[4] = { at[0] + speed[0] * d, at[1] + speed[1] * d, at[2], at[3] };
        uint8_t *arr = ph + 0x7b0;
        ((void (*)(void *, void *, float *, float *, void *, uint8_t, void *))(g_game_base + 0x00BF3BCC))(sim, shape, from, to, ph + 0x798, 1, arr);
        uint32_t n = *(uint32_t *)(arr + 8) & 0x3fff;
        int more = 0;
        const uint8_t *h = *(uint8_t **)arr;
        for (uint32_t i = 0; i < n && nw < STEP_WALLS; i++, h += 0x40) {
            float nx = *(float *)(h + 16), ny = *(float *)(h + 20), nl = sqrtf(nx * nx + ny * ny);
            int hit = prop_hit(*(uint8_t **)(h + 0x20));
            if (nl < 0.5f || *(float *)(h + 24) > 0.64f || !hit) continue;           /* (its top, stairs and ramps up to 50 degrees: he walks up; or the map) */
            int of = hit > 0 ? hit - 1 : prop_box_at((const float *)h);
            if (of >= 0 && !g_lines_off && prop_line_at(of, *(float *)h, *(float *)(h + 4), nx / nl, ny / nl)) continue;              /* its own wall lines lead him round it, like the map's */
            if (speed[0] * nx + speed[1] * ny > -0.001f * nl) continue;
            wall[nw][0] = nx / nl; wall[nw++][1] = ny / nl; more = 1;
            if (hit > 0) own = hit;
            if (g_prop_steplog > 0) conlog("~ props:   contact %d.%d at %.2f %.2f %.2f normal %.2f %.2f %.2f after %.2f", k, (int)i, *(float *)h, *(float *)(h + 4), *(float *)(h + 8), nx, ny, *(float *)(h + 24), *(float *)(h + 0x30));
        }
        if (!more) break;
        speed[0] = was[0]; speed[1] = was[1];
        step_along(speed, (const float (*)[2])wall, nw);
        float side[2];
        if (own && step_side(&g_props[own - 1].put, at, was, side) && speed[0] * side[0] + speed[1] * side[1] < 0.01f) {      /* caught, or the wrong way round something that sticks out */
            step_along(side, (const float (*)[2])wall, nw);
            speed[0] = side[0]; speed[1] = side[1];
        }
        /* as at the map's walls: he turns along it and keeps more of his speed than the angle alone would leave (measured: 62 % at 65 degrees) */
        float c = sqrtf(speed[0] * speed[0] + speed[1] * speed[1]) / l, t = (c - 0.05f) / 0.25f;
        if (c > 0.05f) { t = t > 1 ? 1 : t; t = t * t * (3 - 2 * t); float f = 1 + (1 / sqrtf(c) - 1) * t; speed[0] *= f; speed[1] *= f; }
    }
    if (g_prop_steplog > 0 && (was[0] != 0 || was[1] != 0)) { g_prop_steplog--; conlog("~ props: step at %.2f %.2f %.2f, rate %.1f, speed %.2f %.2f -> %.2f %.2f (p7 %.2f %.2f)", at[0], at[1], at[2], rate, was[0], was[1], speed[0], speed[1], p7[0], p7[1]); }
}
/* The fight's physics world stays from one match to the next (the body numbers go on). When a match ends the game takes its own solid parts out of it (FUN_140c1d6c8: the simulation's
 * physics, the world at +0x1E0), and ours have to go with them: left in, they pointed to freed memory and the next match crashed (12-24). */
typedef void (*pfn_AllOut)(uint8_t *sim);
static pfn_AllOut orig_AllOut;
static volatile LONG g_fl_over;                    /* fighters.c */
typedef void (*pfn_AllIn)(uint8_t *sim);
static pfn_AllIn orig_AllIn;
static void hook_AllIn(uint8_t *sim) {           /* the fight begins: all that is solid on the map comes into its world */
    while (!*(void *volatile *)&orig_AllIn) YieldProcessor();      /* (being installed right now) */
    g_steps_top = 0;                               /* a new match, its time begins again */
    orig_AllIn(sim);
    conlog("~ props: the fight begins with %u solid things of the map", *(uint32_t *)(sim + 0x170) & 0x3fff);
}
static volatile LONG g_bst_over;                   /* boosts.c */
static void bst_tick(uint32_t now);
static void keep_work(uint32_t t), keep_reset(void);      /* keep.c */
/* FUN_140beda60(simulation, time): the simulation's time is set, by its one thread, before anything is done at that time; -1 between its work */
typedef void (*pfn_SimTime)(void *sim, uint32_t t);
static pfn_SimTime orig_SimTime;
static void hook_SimTime(void *sim, uint32_t t) {
    while (!*(void *volatile *)&orig_SimTime) YieldProcessor();
    orig_SimTime(sim, t);
    if (t == 0xffffffffu) return;
    if (g_props_n) props_step(t);
    if (g_fih_n || g_bst_over) bst_tick(t);
}
static volatile LONG g_sim_run;                    /* counts the pieces of time */
/* developer (fh_lan runs): what was calculated when, the last ones into fh_runs.txt. R from to, W work begins, M the fighters' modifiers (hook_ModUpd) */
static struct { char k; uint32_t a, b, run; } g_runs[4096]; static volatile LONG g_runs_n, g_runs_on;
static void run_note(char k, uint32_t a, uint32_t b) { if (!g_runs_on) return; LONG i = (InterlockedIncrement(&g_runs_n) - 1) & 4095; g_runs[i].k = k; g_runs[i].a = a; g_runs[i].b = b; g_runs[i].run = g_sim_run; }
static void runs_write(void) {
    char path[MAX_PATH]; game_dir_file(path, "fh_runs.txt"); FILE *f = fopen(path, "w"); if (!f) return;
    LONG n = g_runs_n; for (LONG i = n > 4000 ? n - 4000 : 0; i < n; i++) fprintf(f, "%c %u %u run %u\n", g_runs[i & 4095].k, g_runs[i & 4095].a, g_runs[i & 4095].b, g_runs[i & 4095].run);
    fclose(f);
}
/* FUN_140bee234(simulation, from, to, ..): a piece of time is calculated, both ends too; from is often a time that was done already */
typedef void (*pfn_SimRun)(void *sim, uint32_t from, uint32_t to, uint32_t *done, void *p5);
static pfn_SimRun orig_SimRun;
static void hook_SimRun(void *sim, uint32_t from, uint32_t to, uint32_t *done, void *p5) {
    while (!*(void *volatile *)&orig_SimRun) YieldProcessor();
    InterlockedIncrement(&g_sim_run);
    run_note('R', from, to);
    orig_SimRun(sim, from, to, done, p5);
}
/* FUN_140bedc0c(simulation, t): the work at the time t begins (it can come more than once for the same time) */
typedef void (*pfn_SimWork)(void *sim, uint32_t t);
static pfn_SimWork orig_SimWork;
static void hook_SimWork(void *sim, uint32_t t) {
    while (!*(void *volatile *)&orig_SimWork) YieldProcessor();
    run_note('W', t, 0);
    keep_work(t);
    orig_SimWork(sim, t);
}
static void hook_AllOut(uint8_t *sim) {
    while (!*(void *volatile *)&orig_AllOut) YieldProcessor();      /* (being installed right now) */
    InterlockedExchange(&g_fl_over, 1);
    InterlockedExchange(&g_bst_over, 1);
    keep_reset();
    int n = 0;
    for (int i = 0; i < g_props_n; i++) {
        struct prop *p = &g_props[i];
        for (int k = 0; k < PROP_BODIES; k++)
            if (p->body[k].like && (p->body[k].id & 0xffffff) != 0xffffff) { ((void (*)(void *, void *))(g_game_base + 0x00BE2508))(&p->body[k], sim + 0x1E0); n++; }
        p->solid = 0;
        InterlockedExchange(&g_line[i].on, 0);
    }
    g_prop_fight = NULL;
    if (g_props_n) InterlockedExchange(&g_props_over, 1);      /* props_tick forgets them */
    if (n) conlog("~ props: %d solid part(s) out of the fight's world, it is emptied", n);
    orig_AllOut(sim);
}
static void prop_hook(void) {                    /* from the main or the link thread */
    static SRWLOCK lock = SRWLOCK_INIT;
    AcquireSRWLockExclusive(&lock);
    static const uint8_t out[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20 };
    if (!orig_AllOut) orig_AllOut = (pfn_AllOut)install_detour_to((void **)&orig_AllOut, g_game_base + 0x00C1D6C8, out, sizeof(out), (void *)hook_AllOut, "FightWorldOut");
    static const uint8_t in[] = { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x48, 0x89, 0x74, 0x24, 0x20 };
    if (!orig_AllIn) orig_AllIn = (pfn_AllIn)install_detour_to((void **)&orig_AllIn, g_game_base + 0x00C1D5FC, in, sizeof(in), (void *)hook_AllIn, "FightWorldIn");
    static const uint8_t ti[] = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20 };
    if (!orig_SimTime) orig_SimTime = (pfn_SimTime)install_detour_to((void **)&orig_SimTime, g_game_base + 0x00BEDA60, ti, sizeof(ti), (void *)hook_SimTime, "SimTime");
    static const uint8_t ru[] = { 0x4C, 0x89, 0x4C, 0x24, 0x20, 0x44, 0x89, 0x44, 0x24, 0x18 };
    if (!orig_SimRun) orig_SimRun = (pfn_SimRun)install_detour_to((void **)&orig_SimRun, g_game_base + 0x00BEE234, ru, sizeof(ru), (void *)hook_SimRun, "SimRun");
    static const uint8_t wo[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10 };
    if (!orig_SimWork) orig_SimWork = (pfn_SimWork)install_detour_to((void **)&orig_SimWork, g_game_base + 0x00BEDC0C, wo, sizeof(wo), (void *)hook_SimWork, "SimWork");
    static const uint8_t e[] = { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x70, 0x10 };
    static const uint8_t st[] = { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10, 0x48, 0x89, 0x70, 0x18 };
    if (!orig_Step) orig_Step = (pfn_Step)install_detour_to((void **)&orig_Step, g_game_base + 0x00C01C38, st, sizeof(st), (void *)hook_Step, "FighterStep");
    static const uint8_t ln[] = { 0x4C, 0x8B, 0xDC, 0x48, 0x83, 0xEC, 0x68, 0x49, 0x8D, 0x43, 0x08, 0x49, 0x89, 0x4B, 0xD8 };
    static const uint8_t lc[] = { 0x45, 0x33, 0xDB, 0x4C, 0x8D, 0x91, 0x60, 0x02, 0x00, 0x00 };
    if (!orig_LineCache) orig_LineCache = (pfn_LineCache)install_detour_to((void **)&orig_LineCache, g_game_base + 0x00BE57B8, lc, sizeof(lc), (void *)hook_LineCache, "GuidanceCache");
    if (!orig_Lines) orig_Lines = (pfn_Lines)install_detour_to((void **)&orig_Lines, g_game_base + 0x00E988E0, ln, sizeof(ln), (void *)hook_Lines, "GuidanceLines");
    if (!orig_Ground) orig_Ground = (pfn_Ground)install_detour_to((void **)&orig_Ground, g_game_base + 0x00C005B4, e, sizeof(e), (void *)hook_Ground, "GroundCheck");
    ReleaseSRWLockExclusive(&lock);
}
/* one of the boxes was hit at that place: whose it is (they all belong to the hidden object), the one whose side is nearest */
static int prop_box_at(const float *at) {          /* its place in g_props, -1 = nobody's */
    int is = -1;
    float best = 0.5f;
    for (int i = 0; i < g_props_n; i++) {
        const struct prop_put *q = &g_props[i].put;
        if (!q->nbody || !(q->raw[3] > q->raw[0])) continue;
        float t[9], dx = at[0] - q->x, dy = at[1] - q->y, dz = at[2] - q->z, out = -1e9f;
        turn_rows(q->heading, q->pitch, q->roll, t);
        for (int k = 0; k < 3; k++) { float l = dx * t[k * 3] + dy * t[k * 3 + 1] + dz * t[k * 3 + 2]; out = fmaxf(out, fmaxf(q->raw[k] - l, l - q->raw[k + 3])); }
        if (fabsf(out) < best) { best = fabsf(out); is = i; }
    }
    return is;
}
static int prop_of_box(const float *at) { int i = prop_box_at(at); return i >= 0 ? g_props[i].num : 0; }
/* The objects of the map itself, for the name in a trace: the fight's bodies are simple ones (many walls have none, much belongs to "WorldDivision Terrain"). The map's are entities with the names
 * of the list. Read once a match, a quarter of a block of the handle manager per frame (dataload.c, dl_snap): class Entity, in this world, with a model. Only copies are kept: any of them may go. */
#define PARTS_MAX 12000
struct map_part { char name[64]; float m[12], box[6]; int in_list; };      /* m: right, forward, up, place (Entity +0x20 .. +0x5F); box: around its models */
static struct map_part *g_part;
static int g_part_n, g_part_at;                    /* how many; the next handle to look at, -1 = all done */
static void parts_step(void) {                     /* main thread, in a match */
    uint8_t *mgr = g_game_base + DL_RVA_HMGR, *list = *(uint8_t **)(mgr + 0xE8), *w = prop_world();
    int blocks = (int)(*(uint32_t *)(mgr + 0xF0) & 0x3fff), b = g_part_at / DL_BLOCK, from = g_part_at % DL_BLOCK;
    if (g_part_at < 0 || !w) return;
    dla_guard();
    if (!g_part) g_part = HeapAlloc(GetProcessHeap(), 0, PARTS_MAX * sizeof(g_part[0]));
    if (!g_part || b >= blocks || g_part_n >= PARTS_MAX) { conlog("~ props: the map has %d objects with a name", g_part_n); g_part_at = -1; return; }
    g_part_at += DL_BLOCK / 4;
    const uint8_t *h = rd_ok(list, (size_t)blocks * 16) ? *(uint8_t **)(list + b * 16) : NULL;
    if (!rd_ok(h, DL_BLOCK * 0x18)) return;
    for (int i = from; i < from + DL_BLOCK / 4 && g_part_n < PARTS_MAX; i++) {
        const uint8_t *e = *(uint8_t *const *)(h + i * 0x18);
        if (!e || !(*(const uint32_t *)(h + i * 0x18 + 0xC) >> 28 & 1) || dla_rd(e) != (uint64_t)(g_game_base + 0x0337AD90) || dla_rd(e + 0xD0) != (uint64_t)w || !rd_ok(e, 0x1d0)) continue;
        const uint8_t *s = *(uint8_t *const *)(e + 8);
        uint32_t len = rd_ok(s, 0x10) ? *(const uint32_t *)s : 0;
        struct map_part *q = &g_part[g_part_n];
        int own = 0;
        if (len < 8 || len >= sizeof(q->name) || !rd_ok(s, 0xC + len)) continue;
        memcpy(q->name, s + 0xC, len); q->name[len] = 0;
        if (q->name[3] != '_' || !(!strncmp(q->name, "GEN", 3) || !strncmp(q->name, "GP_INT", 6) || (isdigit((unsigned char)q->name[1]) && isdigit((unsigned char)q->name[2])))) { if (strncmp(q->name, "GP_INT", 6)) continue; }
        for (int k = 0; k < g_props_n; k++) own |= g_props[k].ent == e;
        if (own) continue;
        struct prop as = { .ent = (uint8_t *)e };
        prop_model(&as);
        if (!(as.model[3] > as.model[0])) continue;
        const float *m = (const float *)(e + 0x20), *size = (const float *)(e + 0x114);
        for (int r = 0; r < 4; r++) memcpy(q->m + r * 3, m + r * 4, 12);
        for (int k = 0; k < 6; k++) { float z = size[k % 3]; q->box[k] = as.model[k] * (z > 0.01f && z < 100 ? z : 1); }
        char base[64]; snprintf(base, sizeof(base), "%s", q->name);
        size_t n = strlen(base);
        while (n > 4 && base[n - 4] == '_' && isdigit((unsigned char)base[n - 1]) && isdigit((unsigned char)base[n - 2]) && isdigit((unsigned char)base[n - 3])) base[n -= 4] = 0;
        if (n > 4 && !strcmp(base + n - 4, "_GRP")) base[n - 4] = 0;
        q->in_list = prop_exact(base) >= 0;
        g_part_n++;
    }
}
/* the one a line shows: where it ends (hit: that far away the fight's bodies stop it) the smallest box there. When that is a big one (a house, the ground), a small thing before it that has no body;
 * without a hit the nearest small one, or the smallest */
#define PART_SMALL 40.0f                           /* cubic metres */
static float part_size(const struct map_part *q) { return (q->box[3] - q->box[0] + 0.1f) * (q->box[4] - q->box[1] + 0.1f) * (q->box[5] - q->box[2] + 0.1f); }
static int part_in(const struct map_part *q, const float *from, const float *d, float len, float hit) {      /* is the place where the line ends in its box */
    for (int k = 0; k < 3; k++) {
        float o = 0;
        for (int c = 0; c < 3; c++) o += (from[c] + d[c] / len * hit - q->m[9 + c]) * q->m[k * 3 + c];
        if (o < q->box[k] - 0.3f || o > q->box[k + 3] + 0.3f) return 0;
    }
    return hit > 0;
}
static const struct map_part *part_on(const float *from, const float *to, float hit) {
    float d[3] = { to[0] - from[0], to[1] - from[1], to[2] - from[2] }, len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), size = 1e30f, first = 1e30f;
    const struct map_part *at = NULL, *before = NULL;
    if (!(len > 0.01f)) return NULL;
    for (int i = 0; i < g_part_n; i++) {
        const struct map_part *q = &g_part[i];
        float a = -1e9f, z = 1e9f, big = 1;
        for (int k = 0; k < 3 && a <= z; k++) {
            const float *x = q->m + k * 3;
            float o = 0, v = 0;
            for (int c = 0; c < 3; c++) { o += (from[c] - q->m[9 + c]) * x[c]; v += d[c] / len * x[c]; }
            big *= q->box[k + 3] - q->box[k] + 0.1f;
            if (fabsf(v) < 1e-6f) { if (o < q->box[k] || o > q->box[k + 3]) a = 2e9f; continue; }
            float t0 = (q->box[k] - o) / v, t1 = (q->box[k + 3] - o) / v;
            a = fmaxf(a, fminf(t0, t1)); z = fminf(z, fmaxf(t0, t1));
        }
        if (a > z || z < 0) continue;
        if (hit > 0 ? a <= hit + 0.3f && z >= hit - 0.3f : a > 0 && a < 200) { if (big < size) { size = big; at = q; } }
        if (a > 0 && a < (hit > 0 ? hit : 200) && big < PART_SMALL && a < first) { first = a; before = q; }
    }
    if (before && (!hit || size >= PART_SMALL)) return before;
    /* what can't be placed is often only the collision or the use of a thing that can: that one, when it is not much bigger */
    if (at && !at->in_list) for (int i = 0, one = -1; i < g_part_n; i++) {
        const struct map_part *q = &g_part[i];
        if (!q->in_list || !part_in(q, from, d, len, hit)) continue;
        float big = part_size(q);
        if (big < size * 8 + 1 && (one < 0 || big < part_size(&g_part[one]))) one = i;
        if (one >= 0) at = &g_part[one];
    }
    return at;
}
static int api_trace(const float *from, const float *to, int ignore, fhu_trace *o) {      /* main thread */
    if (!mods_in_match() || !from || !to || !o) return 0;
    prop_hook();
    AcquireSRWLockExclusive(&g_trace_lock);
    memcpy(g_trace.from, from, 12); memcpy(g_trace.to, to, 12); g_trace.from[3] = g_trace.to[3] = 0; g_trace.ignore = ignore;
    int r = g_traced.when && GetTickCount64() - g_traced.when < 1000;
    if (r) { o->hit = g_traced.hit; o->prop = g_traced.prop; memcpy(&o->x, g_traced.at, 12); memcpy(&o->nx, g_traced.normal, 12); memcpy(o->name, g_traced.name, sizeof(o->name)); }
    ReleaseSRWLockExclusive(&g_trace_lock);
    InterlockedExchange(&g_trace.ask, 1);
    parts_step();
    if (r && !o->prop) {
        float dx = o->x - from[0], dy = o->y - from[1], dz = o->z - from[2];
        const struct map_part *q = part_on(from, to, o->hit ? sqrtf(dx * dx + dy * dy + dz * dz) : 0);
        if (q) snprintf(o->name, sizeof(o->name), "%s", q->name);
    }
    return r;
}
static int prop_at_ok(const float *a, float heading) { return a && isfinite(heading) && fabsf(a[0]) < 1e5f && fabsf(a[1]) < 1e5f && fabsf(a[2]) < 1e5f; }     /* (a NaN is not less) */
/* main thread, in a match: the number of the prop, 0 = no such name or no room */
static int api_prop_add(const char *name, const float *xyz, float heading, float scale, int solid) {
    char *e;
    const int draft = (solid & FHU_PROP_DRAFT) != 0;
    solid &= ~FHU_PROP_DRAFT;
    int i = name ? prop_find(name) : -1;
    uint64_t id = i >= 0 ? g_prop_table[i].id : name ? _strtoui64(name, &e, 16) : 0, head = i >= 0 ? g_prop_table[i].head : 0;
    if (id && i < 0 && *e == ':') head = _strtoui64(e + 1, &e, 16);      /* developer: <id>:<the first object of its file> */
    if (!id || (i < 0 && *e) || !prop_at_ok(xyz, heading) || !mods_in_match() || g_link_role == 2 || !prop_load(id, head)) return 0;
    int at = 0;
    while (at < g_props_n && (g_props[at].state != 4 || g_props[at].ent)) at++;          /* a free one, or a new one */
    if (at >= PROPS_MAX) return 0;
    prop_hook();
    struct prop *p = &g_props[at];
    memset(p, 0, sizeof(*p));
    if (at == g_props_n) g_props_n++;
    p->num = ++g_prop_num; p->state = 1; p->id = id; p->name = i >= 0 ? g_prop_table[i].name : "an object";
    p->x = xyz[0]; p->y = xyz[1]; p->z = xyz[2]; p->heading = heading; p->scale = scale > 0.01f && scale < 100 ? scale : 1; p->want = solid;
    if (draft) { p->draft = 1; return p->num; }
    prop_change(p, 0);                             /* (its number goes out now; the solid part is set once it is loaded) */
    return p->num;
}
/* LAN: is the object of place i as far as the host's last word wants it (main thread) */
static int prop_prepared(int i) {
    const struct prop *p = &g_props[i];
    return i < g_props_n && !p->moved && (p->state == 4 || (p->state == 2 && !p->late && p->solid));
}
static void prop_text(int i, char *out, size_t n) {
    const struct prop *p = &g_props[i];
    uint32_t f[7];
    memcpy(f, p->said, 28);                        /* x y z heading scale pitch roll: bit for bit the same on every PC, and as they were when the change was made: it can be on its way again already */
    snprintf(out, n, "%d|%d|%llx|%08x|%08x|%08x|%08x|%08x|%08x|%08x|%d", p->num, p->state == 4 || p->state == 3 ? 0 : p->broken ? 2 : 1, (unsigned long long)p->id, f[0], f[1], f[2], f[3], f[4], f[5], f[6], p->want);
}
static void prop_apply(int i, const char *what) {  /* a PC that joined, main thread: make place i like the host's */
    int num, there, want; unsigned long long id; unsigned f[7];
    if (sscanf(what, "%d|%d|%llx|%x|%x|%x|%x|%x|%x|%x|%d", &num, &there, &id, &f[0], &f[1], &f[2], &f[3], &f[4], &f[5], &f[6], &want) != 11) return;
    struct prop *p = &g_props[i];
    prop_hook();
    if (i >= g_props_n || p->num != num) {         /* a new one */
        if (i < g_props_n && p->state != 4) prop_take(p);
        if (!there) { if (i >= g_props_n) { memset(p, 0, sizeof(*p)); p->num = num; p->state = 4; } else p->num = num; if (i >= g_props_n) g_props_n = i + 1; return; }
        for (int k = g_props_n; k < i; k++) { memset(&g_props[k], 0, sizeof(g_props[k])); g_props[k].state = 4; }
        int n = 0;
        while (n < PROP_N && g_prop_table[n].id != id) n++;
        memset(p, 0, sizeof(*p));
        p->num = num; p->id = id; p->name = n < PROP_N ? g_prop_table[n].name : "an object"; p->want = want; p->broken = there == 2; p->state = prop_load(id, n < PROP_N ? g_prop_table[n].head : 0) ? 1 : 3;
        memcpy(&p->x, f, 28);
        if (i >= g_props_n) g_props_n = i + 1;
        return;
    }
    if (!there) { if (p->state != 4) prop_take(p); return; }
    memcpy(&p->x, f, 28);
    if (there == 2 && !p->broken) p->down = 0;
    if (there == 1) brk_whole(p);
    p->broken = there == 2;
    if (p->state == 2) { prop_place(p); p->late = !prop_bodies(p); InterlockedExchange(&p->solid, p->late ? 0 : p->broken ? 2 : 3); }
}
static void prop_tilt_new(int num, float pitch, float roll);
static struct prop *prop_num(int num) { for (int i = 0; i < g_props_n; i++) if (g_props[i].num == num && g_props[i].state != 4 && !g_props[i].gone) return &g_props[i]; return NULL; }
static int api_prop_move(int num, const float *xyz, float heading, float scale) {      /* seen at once; the solid part follows when it stands still for 0.3 s (props_tick) */
    struct prop *p = prop_num(num);
    if (!p || !prop_at_ok(xyz, heading) || p->state == 3 || g_link_role == 2) return 0;
    p->x = xyz[0]; p->y = xyz[1]; p->z = xyz[2]; p->heading = heading;
    if (scale > 0.01f && scale < 100 && !p->ladder) p->scale = scale;
    if (p->state == 2) { prop_place(p); if (!p->draft) p->moved = GetTickCount64(); }
    return 1;
}
static int api_prop_tilt(int num, float pitch, float roll) {      /* the same way as api_prop_move */
    struct prop *p = prop_num(num);
    if (!p || !isfinite(pitch) || !isfinite(roll) || fabsf(pitch) > 1e5f || fabsf(roll) > 1e5f || p->state == 3 || g_link_role == 2 || (p->ladder && (pitch != 0 || roll != 0))) return 0;
    if (p->pitch == pitch && p->roll == roll) return 1;
    p->pitch = pitch; p->roll = roll;
    if (p->state == 2) { prop_place(p); if (!p->draft) p->moved = GetTickCount64(); }
    return 1;
}
/* one that was added this moment */
static void prop_tilt_new(int num, float pitch, float roll) { struct prop *p = prop_num(num); if (!p || !isfinite(pitch) || !isfinite(roll)) return; p->pitch = pitch; p->roll = roll; if (!p->draft) prop_change(p, 0); }
static int api_prop_tilted(int num, float *pitch, float *roll) {
    const struct prop *p = prop_num(num);
    if (pitch) *pitch = p ? p->pitch : 0;
    if (roll) *roll = p ? p->roll : 0;
    return p != NULL;
}
static int api_prop_link(int lever, int target) {   /* what a placed lever moves; 0 = the nearest trap or gate again */
    struct prop *p = prop_num(lever);
    if (!p || p->want != FHU_PROP_USE || g_link_role == 2 || (target && (target == lever || !prop_num(target)))) return 0;
    p->link = target;
    return 1;
}
static int api_prop_draft(int num, int on) {        /* 1: from now on what happens to it is only seen here; 0: everybody gets it as it is now */
    struct prop *p = prop_num(num);
    if (p && on && p->told && p->ladder && pl_active()) return 0;      /* who climbs it is where the ladder is: it can't be in two places */
    if (!p || p->state == 3 || g_link_role == 2 || p->draft == !!on) return p && p->draft == !!on;
    p->draft = !!on;
    if (on) return 1;
    if (!p->told) {
        if (p->state == 2) p->late = !prop_bodies(p);
        prop_change(p, p->state == 2 && !p->late ? 3 : 0);
    } else if (memcmp(p->said, &p->x, sizeof(p->said))) p->moved = 1;      /* (props_tick, in the next frame) */
    return 1;
}
static int api_prop_remove(int num) {               /* 0 = all */
    int n = 0;
    for (int i = 0; g_link_role != 2 && i < g_props_n; i++) if (g_props[i].state != 4 && !g_props[i].gone && (!num || g_props[i].num == num)) { g_props[i].gone = 1; n++; }        /* props_tick */
    return n;
}
static int api_prop_get(int i, fhu_prop *out) {     /* the i-th one there; main thread */
    for (int k = 0; k < g_props_n; k++) {
        const struct prop *p = &g_props[k];
        if (p->state == 4 || p->gone || i-- > 0) continue;
        if (!out) return 1;
        memset(out, 0, sizeof(*out));
        out->prop = p->num; snprintf(out->name, sizeof(out->name), "%s", p->name);
        out->x = p->x; out->y = p->y; out->z = p->z; out->heading = p->heading; out->size = p->scale; out->solid = p->want; out->ready = p->state == 2;
        return 1;
    }
    return 0;
}
static int api_prop_bounds(int num, float *min, float *max) {
    for (int k = 0; k < g_props_n; k++) {
        const struct prop *p = &g_props[k];
        if (p->num != num || p->state != 2 || !(p->model[3] > p->model[0])) continue;
        for (int i = 0; i < 3; i++) { if (min) min[i] = p->model[i] * p->scale; if (max) max[i] = p->model[i + 3] * p->scale; }
        return 1;
    }
    return 0;
}
static const char *api_prop_name(int i) { return i >= 0 && i < PROP_N ? g_prop_table[i].name : NULL; }
/* <mod folder>\\maps\\<file>.txt: "name x y z heading size solid pitch roll" in each line, and the line of what a lever moves; the last three can be left out */
static int prop_file(char *path, const char *file) {
    if (!file || !file[0] || strlen(file) > 60) return 0;
    for (const char *c = file; *c; c++) if (!(isalnum((unsigned char)*c) || *c == '_' || *c == '-' || *c == ' ')) return 0;
    char rel[100];
    mod_file(path, "maps");
    CreateDirectoryA(path, NULL);
    snprintf(rel, sizeof(rel), "maps\\%s.txt", file);
    mod_file(path, rel);
    return 1;
}
static int api_props_save(const char *file) {       /* how many, -1 = not possible */
    char path[MAX_PATH];
    FILE *f = prop_file(path, file) ? fopen(path, "w") : NULL;
    if (!f) return -1;
    int n = 0;
    fprintf(f, "# objects for fh_prop load: name, place (x y z), heading, size, what it does (0 only seen, 1 solid, 2 spikes, 3 fire, 4 wall, 5 breaks under who stands on it, 6 as on the maps: to use), degrees tilted back and to the right, a lever's gate (its line)\n");
    for (int i = 0; i < g_props_n; i++) if ((g_props[i].state == 1 || g_props[i].state == 2) && !g_props[i].gone && !(g_props[i].draft && !g_props[i].told)) {
        const struct prop *p = &g_props[i];
        fprintf(f, "%s %.3f %.3f %.3f %.1f %.3f %d", p->name, p->x, p->y, p->z, p->heading, p->scale, p->want);
        int at = 0, k = 0;                         /* what a lever was linked to: its line */
        for (int j = 0; p->link && j < g_props_n; j++) if ((g_props[j].state == 1 || g_props[j].state == 2) && !g_props[j].gone && !(g_props[j].draft && !g_props[j].told)) { k++; if (g_props[j].num == p->link) at = k; }
        if (at) fprintf(f, " %.1f %.1f %d\n", p->pitch, p->roll, at); else fprintf(f, p->pitch != 0 || p->roll != 0 ? " %.1f %.1f\n" : "\n", p->pitch, p->roll);
        n++;
    }
    fclose(f);
    return n;
}
static int api_props_load(const char *file) {       /* adds them to what is there; how many, -1 = no such file */
    char path[MAX_PATH], l[300], name[100];
    FILE *f = prop_file(path, file) ? fopen(path, "r") : NULL;
    if (!f) return -1;
    static int nums[PROPS_MAX], links[PROPS_MAX];
    int n = 0, line = 0;
    memset(nums, 0, sizeof(nums)); memset(links, 0, sizeof(links));
    while (fgets(l, sizeof(l), f)) {
        float x, y, z, h = 0, s = 1, pitch = 0, roll = 0;
        int solid = 1, num, link = 0;
        if (l[0] == '#' || sscanf(l, "%99s %f %f %f %f %f %d %f %f %d", name, &x, &y, &z, &h, &s, &solid, &pitch, &roll, &link) < 4) continue;
        const int at = line++;
        if ((num = api_prop_add(name, (float[3]){ x, y, z }, h, s, solid)) != 0) { n++; if (pitch != 0 || roll != 0) prop_tilt_new(num, pitch, roll); if (at < PROPS_MAX) { nums[at] = num; links[at] = link; } } else conlog("! props: %s: %.80s not possible", file, name);
    }
    for (int i = 0; i < PROPS_MAX; i++) if (nums[i] && links[i] > 0 && links[i] <= PROPS_MAX && nums[links[i] - 1]) api_prop_link(nums[i], nums[links[i] - 1]);
    fclose(f);
    return n;
}
/* Objects that hurt (FHU_PROP_SPIKES, FHU_PROP_FIRE): the host decides, through the ways of api->kill and add_health, which are the same on every PC. Only heroes. A throw moves the thrown one by his
 * animation, not by the speed that hook_Step sees: so it goes by where he is while something is done to him. */
static uint64_t api_player_move(const char *name);          /* fhu_core.inc.c */
static const char *mvdb_name(uint64_t id);                 /* moveapi.c */
static int hazard_thrown(const char *name) {       /* he is thrown, pushed or knocked over, or falls ("Contact_Throw_Front_Link"; who throws plays "Throw_Front") */
    static const char *const w[] = { "Contact_Throw", "Contact_Impale", "Contact_Attack_Impale", "Unbalance", "Stagger", "Falling", "Hits_Bump" };
    uint64_t m = api_player_move(name);
    const char *mv = m ? mvdb_name(m) : NULL;
    for (size_t i = 0; mv && i < sizeof(w) / sizeof(w[0]); i++) if (flow_has(mv, w[i])) return 1;
    return 0;
}
static int prop_climbed(const struct prop *p) {    /* somebody is on this ladder: taken away under him, the game crashed */
    static fhu_player pl[FHU_PL_MAX];
    int n = api_players(pl, FHU_PL_MAX);
    for (int i = 0; i < n && i < FHU_PL_MAX; i++) {
        fhu_player_info o = { sizeof(o) };
        uint64_t m = api_player_move(pl[i].name);
        const char *mv = m ? mvdb_name(m) : NULL;
        if (mv && flow_has(mv, "Ladder") && api_player_info(pl[i].name, &o) && o.alive && hypotf(o.x - p->x, o.y - p->y) < 3) return 1;
    }
    return 0;
}
/* a fire's own area, as on the maps: a cylinder (GameplaySimulationZone of its targeting settings, +0xB18 +0x38: +0x10 how high, +0x14 the radius, +0x68 where it begins). 0 = it has none */
static int fire_area(const struct prop *p, float *r, float *lo, float *hi) {
    uint8_t **c = rd_ok(p->ent, 0x100) ? *(uint8_t ***)(p->ent + 0xF0) : NULL;
    int n = c ? *(int *)(p->ent + 0xF8) & 0x3fff : 0;
    for (int i = 0; rd_ok(c, 8 * (size_t)n) && i < n; i++) {
        if (!rd_ok(c[i], 0x10F0) || *(uint8_t **)c[i] != g_game_base + BRK_IO) continue;
        const uint8_t *z = *(uint8_t **)(c[i] + 0xB18 + 0x38);
        if (!rd_ok(z, 0x80) || *(int *)(z + 0x70) != 2) return 0;
        *r = *(float *)(z + 0x14) * p->scale; *lo = *(float *)(z + 0x68) * p->scale; *hi = *lo + *(float *)(z + 0x10) * p->scale;
        return *r > 0.1f && *r < 50 && *hi > *lo;
    }
    return 0;
}
static int hazard_in(const struct prop *p, const fhu_player_info *o, float more) {       /* he stands in it, or closer than <more> metres to it */
    float r, lo, hi;
    if (p->want == FHU_PROP_FIRE && fire_area(p, &r, &lo, &hi)) return hypotf(o->x - p->x, o->y - p->y) < r && o->z - p->z > lo && o->z - p->z < hi;
    float b[6], h = p->heading * 0.0174533f, dx = o->x - p->x, dy = o->y - p->y, x = dx * cosf(h) - dy * sinf(h), y = dx * sinf(h) + dy * cosf(h), z = o->z - p->z, s = p->scale;
    turn_box(0, p->pitch, p->roll, p->model, b);
    if (z < -1.5f || z > fmaxf(1.5f, b[5] * s)) return 0;
    if (!(b[3] > b[0])) return x * x + y * y < (0.8f * s + more) * (0.8f * s + more);     /* (flames alone have no model) */
    return x > b[0] * s - more && x < b[3] * s + more && y > b[1] * s - more && y < b[4] * s + more;
}
/* in the fight: on a LAN every PC has it loaded then, with the death or the burning that belongs to it (proplan.c) */
static int hazard_on(const struct prop *p) { return !p->draft && p->state == 2 && !p->solid && !p->late; }
static void props_hazards(void) {                  /* main thread, every frame */
    static ULONGLONG next_fire, dead_at[FHU_PL_MAX];
    static struct { ULONGLONG in, at; } fire[FHU_PL_MAX];                     /* when he was in a fire last, when he caught it */
    static struct { ULONGLONG t; float x, y, vx, vy; } way[FHU_PL_MAX];       /* how fast he flies */
    int spikes = 0, fires = 0;
    if (g_link_role == 2 || !g_props_n || !mods_in_match()) return;
    for (int i = 0; i < g_props_n; i++) if (hazard_on(&g_props[i])) { spikes |= g_props[i].want == FHU_PROP_SPIKES; fires |= g_props[i].want == FHU_PROP_FIRE; }
    ULONGLONG now = GetTickCount64();
    int burn = fires && now >= next_fire;
    if (!spikes && !burn) return;
    if (burn) next_fire = now + 100;
    static fhu_player pl[FHU_PL_MAX];
    int n = api_players(pl, FHU_PL_MAX);
    for (int i = 0; i < n && i < FHU_PL_MAX; i++) {
        fhu_player_info o = { sizeof(o) };
        int thrown = spikes && now >= dead_at[i] && hazard_thrown(pl[i].name);
        if ((!thrown && !burn) || !api_player_info(pl[i].name, &o) || !o.alive) continue;
        fhu_player_info then = o;                  /* where he is when the death begins, a tenth of a second from now */
        if (thrown) {
            float s = (now - way[i].t) * 0.001f;
            if (s > 0.3f) { way[i].t = now; way[i].x = o.x; way[i].y = o.y; way[i].vx = way[i].vy = 0; }
            else if (s > 0.045f) { way[i].vx = (o.x - way[i].x) / s; way[i].vy = (o.y - way[i].y) / s; way[i].t = now; way[i].x = o.x; way[i].y = o.y; }
            if (hypotf(way[i].vx, way[i].vy) < 20) { then.x += way[i].vx * 0.1f; then.y += way[i].vy * 0.1f; }
        }
        int in = 0;
        for (int k = 0; k < g_props_n; k++) {
            const struct prop *p = &g_props[k];
            if (!hazard_on(p)) continue;
            if (thrown && p->want == FHU_PROP_SPIKES && (hazard_in(p, &then, 0) || hazard_in(p, &o, 0.1f))) {
                dead_at[i] = now + 3000;
                conlog("~ props: %s was thrown into the spikes of object %d", pl[i].name, p->num);
                uint8_t *f = api_fighter(pl[i].name);
                if (f) fi_match_event(f, FI_EV_KILL, SPIKE_KILL, NULL);
                break;
            }
            if (burn && !in && p->want == FHU_PROP_FIRE && hazard_in(p, &o, 0.3f)) in = 1;
        }
        if (in && (now - fire[i].in > 400 || now - fire[i].at > FIRE_AGAIN)) {          /* he comes in, or he is still in it */
            uint8_t *f = api_fighter(pl[i].name);
            conlog("~ props: %s is in a fire%s", pl[i].name, now - fire[i].in > 400 ? "" : " still");
            if (f && fi_match_event(f, FI_EV_KILL, now - fire[i].in > 400 ? FIRE_IN : FIRE_MORE, NULL)) fire[i].at = now;
        }
        if (in) fire[i].in = now;
    }
}
/* for OfflineTool's Map editor tab: what is in the match, into maps\_running.txt a few times a second while somebody asks (fh_prop watch <seconds>) */
static ULONGLONG g_prop_watch;
static void prop_watch_tick(void) {                /* main thread */
    static ULONGLONG next;
    ULONGLONG now = GetTickCount64();
    if (now > g_prop_watch || now < next || !mods_in_match()) return;
    next = now + 300;
    char path[MAX_PATH], tmp[MAX_PATH + 8];
    if (!prop_file(path, "_running")) return;
    snprintf(tmp, sizeof(tmp), "%s.new", path);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    float at[64][3];
    int n = api_start_places(at[0], 64);
    for (int i = 0; i < n && i < 64; i++) fprintf(f, "start %.2f %.2f %.2f\n", at[i][0], at[i][1], at[i][2]);
    fhu_player pl[FHU_PL_MAX];
    n = api_players(pl, FHU_PL_MAX);
    for (int i = 0; i < n && i < FHU_PL_MAX; i++) {
        fhu_player_info o = { sizeof(o) };
        if (api_player_info(pl[i].name, &o) && o.alive) fprintf(f, "fighter %.2f %.2f %.2f %d %d %.0f\n", o.x, o.y, o.z, pl[i].team == api_local_team(), pl[i].is_local, o.heading);
    }
    for (int i = 0; i < g_props_n; i++) if ((g_props[i].state == 1 || g_props[i].state == 2) && !g_props[i].gone) {
        const struct prop *p = &g_props[i];
        const float s = p->scale;
        float b[6];
        turn_box(0, p->pitch, p->roll, p->model, b);
        fprintf(f, "object %d %s %.3f %.3f %.3f %.1f %.3f %d %.2f %.2f %.2f %.2f %.1f %.1f\n", p->num, p->name, p->x, p->y, p->z, p->heading, s, p->want, b[0] * s, b[1] * s, b[3] * s, b[4] * s, p->pitch, p->roll);
    }
    fprintf(f, "end\n");
    fclose(f);
    MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING);
}
static void prop_command(void *console, const char *a) {
    char w[16] = "", name[100] = "", m[200];
    float x, y, z, h = 0, s = 1, pitch = 0, roll = 0;
    int n = 0, solid = 1;
    sscanf(a ? a : "", "%15s %99s", w, name);
    if (!_stricmp(w, "probe")) {
        prop_hook();
        if (!_stricmp(name, "grid")) { if (sscanf(a, "%*s %*s %f", &g_prop_gap) != 1 || !(g_prop_gap > 0.01f)) g_prop_gap = 1; InterlockedExchange(&g_prop_grid, 1); }
        if (!_stricmp(name, "side")) InterlockedExchange(&g_prop_grid, 2);
        if (!_stricmp(name, "walls")) {
            char t[64] = ""; fhu_player_info o = { sizeof(o) };
            const struct map_part *near_ = NULL; float best = 1e9f;
            sscanf(a, "%*s %*s %63s", t);
            if (!mods_in_match() || !api_player_info(api_local_name(), &o)) { console_print(console, "fh_prop: only in a match"); return; }
            for (int i = 0; i < 400 && g_part_at >= 0; i++) parts_step();
            for (int i = 0; i < g_part_n; i++) { float dd = hypotf(g_part[i].m[9] - o.x, g_part[i].m[10] - o.y); if (dd < best && flow_has(g_part[i].name, t)) { best = dd; near_ = &g_part[i]; } }
            if (near_) { memcpy(g_near_m, near_->m, sizeof(g_near_m)); memcpy(g_near_box, near_->box, sizeof(g_near_box)); snprintf(g_near_name, sizeof(g_near_name), "%s", near_->name); InterlockedExchange(&g_near_ask, 1); }
            snprintf(m, sizeof(m), near_ ? "fh_prop probe walls: %s at %.2f %.2f %.2f, %.0f m away: its lines go to the log" : "fh_prop probe walls: nothing on this map with that name", near_ ? near_->name : "", near_ ? near_->m[9] : 0, near_ ? near_->m[10] : 0, near_ ? near_->m[11] : 0, best);
            console_print(console, m);
            return;
        }
        if (!_stricmp(name, "line")) { g_lines_log = 40; sscanf(a, "%*s %*s %d", &g_lines_log); g_lines_off = g_lines_log < 0; console_print(console, g_lines_off ? "fh_prop probe line: off" : "fh_prop probe line: on"); return; }
        if (!_stricmp(name, "step")) { g_prop_steplog = 40; sscanf(a, "%*s %*s %d", &g_prop_steplog); console_print(console, "fh_prop probe step: 40 steps go to the log"); return; }
        InterlockedExchange(&g_prop_probe, atoi(name) > 0 ? atoi(name) : 1);
        console_print(console, orig_Ground ? "fh_prop probe: the next ground checks go to the log" : "fh_prop probe: not possible");
        return;
    }
    if (!_stricmp(w, "watch")) { int t = atoi(name); g_prop_watch = GetTickCount64() + (t > 0 && t <= 120 ? t : 30) * 1000ULL; return; }
    if (!_stricmp(w, "whole")) { g_prop_whole = atoi(name); for (int i = 0; i < g_props_n; i++) g_props[i].sized_ent = NULL; console_print(console, "fh_prop whole"); return; }      /* dev */
    if (!_stricmp(w, "all")) { g_dl_prop_all = atoi(name); console_print(console, "fh_prop all: the next objects come with everything they link to"); return; }
    if (!_stricmp(w, "lan")) { g_pl_alone = atoi(name); console_print(console, g_pl_alone ? "fh_prop lan 1: as in a LAN match" : "fh_prop lan 0"); return; }
    if (!_stricmp(w, "sum")) { InterlockedExchange(&g_sum_ask, 1); console_print(console, "Stand on a placed object, then see fh_console.log"); return; }      /* dev */
    if (!_stricmp(w, "numbers")) { g_own_off = !atoi(name); console_print(console, g_own_off ? "fh_prop numbers 0: the game's own numbers" : "fh_prop numbers 1"); return; }      /* dev */
    if (!_stricmp(w, "sums")) { own_time(); console_print(console, "Measuring for 5 seconds, then see fh_console.log"); return; }      /* dev */
    if (!_stricmp(w, "parts")) {                    /* developer: the map's own objects, the nearest that is in the list */
        fhu_player_info o = { sizeof(o) };
        const struct map_part *near_ = NULL;
        float best = 1e9f;
        if (!mods_in_match() || !api_player_info(api_local_name(), &o)) { console_print(console, "fh_prop: only in a match"); return; }
        for (int i = 0; i < 400 && g_part_at >= 0; i++) parts_step();
        for (int i = 0; i < g_part_n; i++) {
            const struct map_part *q = &g_part[i];
            float dd = hypotf(q->m[9] - o.x, q->m[10] - o.y);
            if (q->in_list && dd > 4 && dd < best && fabsf(q->m[11] - o.z) < 3 && q->box[5] > 0.6f && (!name[0] || flow_has(q->name, name))) { best = dd; near_ = q; }
        }
        snprintf(m, sizeof(m), near_ ? "fh_prop parts: %d, near you: %s at %.2f %.2f %.2f" : "fh_prop parts: %d", g_part_n, near_ ? near_->name : "", near_ ? near_->m[9] : 0, near_ ? near_->m[10] : 0, near_ ? near_->m[11] : 0);
        console_print(console, m);
        return;
    }
    if (!_stricmp(w, "list")) {
        int c = 0, all = 0;
        m[0] = 0;
        for (int i = 0; i < PROP_N; i++) {
            if (name[0] && !flow_has(g_prop_table[i].name, name)) continue;
            if (++all > 40) continue;
            if (c + (int)strlen(g_prop_table[i].name) > 106) { console_print(console, m); c = 0; }
            c += snprintf(m + c, sizeof(m) - c, "%s%s", c ? ", " : "  ", g_prop_table[i].name);
        }
        if (c) console_print(console, m);
        snprintf(m, sizeof(m), "fh_prop list: %d of %d%s", all, PROP_N, all > 40 ? " (first 40 shown; add a text)" : "");
    } else if (!_stricmp(w, "add") && name[0]) {
        int k = sscanf(a, "%*s %*s %f %f %f %f %f %d %f %f", &x, &y, &z, &h, &s, &solid, &pitch, &roll);
        fhu_player_info o = { sizeof(o) };
        if (k < 3) {                                /* 3 m in front of you, facing you */
            if (k >= 1) s = x;
            if (!api_player_info(api_local_name(), &o)) { console_print(console, "fh_prop: only in a match"); return; }
            x = o.x + 3 * sinf(o.heading * 0.0174533f); y = o.y + 3 * cosf(o.heading * 0.0174533f); z = o.z; h = o.heading + 180;
        }
        n = api_prop_add(name, (float[3]){ x, y, z }, h, s, solid);
        if (n && (pitch != 0 || roll != 0)) prop_tilt_new(n, pitch, roll);
        const struct prop *p = prop_num(n);
        snprintf(m, sizeof(m), p ? "fh_prop: %d %s comes" : "fh_prop: no such object (fh_prop list)", n, p ? p->name : "");
    } else if (!_stricmp(w, "tilt") && sscanf(a, "%*s %d %f %f", &n, &pitch, &roll) >= 2) {
        snprintf(m, sizeof(m), api_prop_tilt(n, pitch, roll) ? "fh_prop: %d tilted" : "fh_prop: no number %d, or a ladder (they stay upright)", n);
    } else if (!_stricmp(w, "usable")) {
        const int on = api_props_usable(name[0] ? atoi(name) != 0 : -1);
        snprintf(m, sizeof(m), "fh_prop usable %d: placed ballistas and levers %s", on, on ? "can be used (unfinished, not on a LAN)" : "are only solid");
    } else if (!_stricmp(w, "link") && sscanf(a, "%*s %d %d", &n, &solid) == 2) {
        snprintf(m, sizeof(m), api_prop_link(n, solid) ? solid ? "fh_prop: %d moves %d now" : "fh_prop: %d moves what is nearest" : "fh_prop: no lever %d or no object %d", n, solid);
    } else if (!_stricmp(w, "move") && (solid = sscanf(a, "%*s %d %f %f %f %f %f %f %f", &n, &x, &y, &z, &h, &s, &pitch, &roll)) >= 4) {
        if (solid >= 7) api_prop_tilt(n, pitch, roll);
        snprintf(m, sizeof(m), api_prop_move(n, (float[3]){ x, y, z }, h, s) ? "fh_prop: %d moved" : "fh_prop: no number %d", n);
    } else if ((!_stricmp(w, "save") || !_stricmp(w, "load")) && name[0]) {
        n = !_stricmp(w, "save") ? api_props_save(name) : api_props_load(name);
        if (n < 0) snprintf(m, sizeof(m), "fh_prop %s: not possible (names: letters, digits, _ and - ; load: no such file)", w);
        else snprintf(m, sizeof(m), "fh_prop %s: %d object(s), FHUnchained\\maps\\%s.txt", w, n, name);
    } else if (!_stricmp(w, "size") && name[0]) {        /* developer: how big it is where it stands */
        float lo[3], hi[3];
        if (api_prop_bounds(atoi(name), lo, hi)) snprintf(m, sizeof(m), "fh_prop size: %.2f x %.2f x %.2f m, box %.2f %.2f %.2f to %.2f %.2f %.2f", hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2], lo[0], lo[1], lo[2], hi[0], hi[1], hi[2]);
        else snprintf(m, sizeof(m), "fh_prop size: no number %s, or not there yet", name);
    } else if (!_stricmp(w, "remove") && name[0]) {
        snprintf(m, sizeof(m), "fh_prop: %d removed", api_prop_remove(!_stricmp(name, "all") ? 0 : atoi(name) ? atoi(name) : -1));
    } else {
        for (int i = 0; i < g_props_n; i++) {
            const struct prop *p = &g_props[i];
            if (p->state == 4 || p->gone) continue;
            snprintf(m, sizeof(m), "  %d %s at %.1f %.1f %.1f, heading %.0f, size %.2f%s%s", p->num, p->name, p->x, p->y, p->z, p->heading, p->scale, p->pitch != 0 || p->roll != 0 ? ", tilted" : "", p->state == 1 ? " (loading)" : p->state == 3 ? " (failed)" : p->want == FHU_PROP_FIRE ? ", fire" : !p->nbody ? "" : p->want == FHU_PROP_SPIKES ? ", solid, spikes" : p->want == FHU_PROP_WALL ? ", wall" : p->want == FHU_PROP_BREAKS ? p->broken ? ", broken" : ", breaks" : p->live == 2 ? ", in use" : p->open ? ", open" : ", solid");
            console_print(console, m);
        }
        console_print(console, "fh_prop add <name> [x y z] [heading] [size] [0 seen | 1 solid | 2 spikes | 3 fire | 4 wall | 5 breaks | 6 usable]");
        console_print(console, "fh_prop move <n> x y z ... | tilt <n> <back> <right> (degrees) | remove <n> / all");
        snprintf(m, sizeof(m), "fh_prop list [text] | save <file> | load <file> | usable 1 / 0");
    }
    console_print(console, m);
}
