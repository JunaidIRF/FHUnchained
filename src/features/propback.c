/* propback.c (included by props.c, 2026-12-27): the solid parts of the objects when the fight goes back a few steps. On a LAN the other player's input comes a little late: the game then goes back to that step and does
 * the ones since then once more (up to 0.2 s, on a PC that joined several times a second). An object that was put in, moved or taken out in between has to be as it was for those steps, or a fighter who
 * stood against it goes on here and not on the other PC, and the match ends ("Recovering game state"). So each change is noted with what was there before; a step before it undoes it, and it comes again in
 * its own step (its order stays in solid and g_pl[].when). Alone the fight never goes back. */
#define BACK_N 512
struct in_fight { int nbody; void *shape[PROP_BODIES]; _Alignas(16) uint8_t like[PROP_BODIES][0xD0]; };
static struct in_fight g_in[PROPS_MAX];           /* the bodies as they are in the fight (prop.like is ahead of it) */
static struct back { uint32_t t, when, scan, scan_from; int i; LONG what; struct in_fight in; struct prop_put put; struct line_set line; float line_at[WALL_MAX * 2][3]; } g_back[BACK_N];      /* what: as solid; 4 = the wall lines came */
static int g_back_at, g_back_have;                 /* simulation, under props_step's lock */
static void body_in(struct prop_body *b, void *w) {
    void **shape = (void **)(*(uint8_t **)(b->like + 0xC0) + 0x170 + 0x80), *was = *shape;      /* RigidBody +0x80: a ready shape goes before its own (FUN_140e97b10) */
    uint32_t *group = (uint32_t *)((uint8_t *)shape - 0x20), was_g = *group;     /* RigidBody +0x60, the collision filter: all parts of the maps have 1. With the hidden object's */
    *group = 1;                                                                  /* own (fffc0001) a fighter could stand on it, but walked through its sides */
    if (b->shape) *shape = b->shape;
    ((void (*)(void *, void *))(g_game_base + 0x00BE2404))(b, w);
    *shape = was; *group = was_g;
}
static void bodies_out(struct prop *p, void *w) {
    for (int k = 0; k < PROP_BODIES; k++)
        if (p->body[k].like && (p->body[k].id & 0xffffff) != 0xffffff) ((void (*)(void *, void *))(g_game_base + 0x00BE2508))(&p->body[k], w);
}
static void back_note(int i, LONG what, uint32_t t) {        /* before the change, which belongs to the time t */
    if (!pl_active()) return;
    struct back *b = &g_back[g_back_at];
    const struct prop *p = &g_props[i];
    b->t = t; b->when = g_pl[i].when; b->scan = p->scan; b->scan_from = p->scan_from; b->i = i; b->what = what;
    b->put = p->put; b->line = g_line[i];
    memcpy(b->line_at, g_line_at[i], sizeof(b->line_at));
    if (what != 4) b->in = g_in[i];
    g_back_at = (g_back_at + 1) % BACK_N;
    if (g_back_have < BACK_N) g_back_have++;
}
static void back_undo(uint32_t now, void *w) {     /* the last change first */
    int n = 0;
    while (g_back_have) {
        struct back *b = &g_back[(g_back_at + BACK_N - 1) % BACK_N];
        struct prop *p = &g_props[b->i];
        if ((int32_t)(b->t - now) <= 0) break;
        g_back_at = (g_back_at + BACK_N - 1) % BACK_N; g_back_have--;
        if (b->what != 4) {
            if (p->solid || g_pl[b->i].when != b->when) { conlog("! props: %d can't go back to %u, it changes again already", p->num, now); continue; }
            if (b->what & 1) bodies_out(p, w);
            for (int k = 0; (b->what & 2) && k < b->in.nbody; k++) {
                struct prop_body one = { .like = b->in.like[k], .id = 0xffffff, .shape = b->in.shape[k] };
                body_in(&one, w);
                p->body[k].id = one.id;
            }
            g_in[b->i] = b->in;
            p->put = b->put;
            InterlockedExchange(&p->solid, b->what);
        }
        g_line[b->i] = b->line;
        memcpy(g_line_at[b->i], b->line_at, sizeof(b->line_at));
        p->scan = b->scan; p->scan_from = b->scan_from;
        n++;
    }
    if (!n) return;
    g_prop_changed = now;
    InterlockedIncrement(&g_line_ver);
    static LONG told;
    if (++told <= 20) conlog("~ props: back to %u: %d change(s) of objects undone, they come again", now, n);
}
/* main thread: the last change of its solid part could still have to be undone. The next one waits as long */
static int back_near(int i) { uint32_t w = g_pl[i].when, n = sim_seen(); return w > 1 && n >= w && n < w + 400; }
static void back_reset(void) { g_back_have = 0; for (int i = 0; i < PROPS_MAX; i++) g_in[i].nbody = 0; }
/* Whenever the time of the simulation is set, before anything is done at that time (hook_SimTime): the objects as they are at that time. (In the middle of a step, as it was until 12-27, the fighters had already
 * decided where to go; when the step was done once more they decided without the object) */
static void props_step(uint32_t now) {
    static SRWLOCK lock = SRWLOCK_INIT;
    void *w = g_prop_fight;
    if (!w) return;
    AcquireSRWLockExclusive(&lock);
    back_undo(now, w);
    int due = 0;
    for (int i = 0; i < g_props_n; i++) {
        struct prop *p = &g_props[i];
        LONG what = p->solid;
        if (p->scan) {                             /* measured by now? */
            const int boxed = !(p->put.hi[0] > p->put.lo[0]) || p->want == FHU_PROP_WALL || (g_scan_n >= SCANS_MAX && !walls_of(p)), go = (int32_t)(now - p->scan) >= 0 && p->grounded;
            const struct walls *m = go && !boxed ? walls_of(p) : NULL;
            if (go && (boxed || m)) { back_note(i, 4, p->scan); p->scan = 0; prop_walls(i, !m || m->rect ? NULL : m); g_prop_changed = now; InterlockedIncrement(&g_line_ver); } else due = 1;
        }
        if (!what || !pl_due(i, now)) continue;
        g_prop_changed = now;
        const uint32_t t = pl_active() ? g_pl[i].when : now;
        back_note(i, what, t);
        if (what & 2) bodies_out(p, w);
        g_in[i].nbody = what & 1 ? p->nbody : 0;
        for (int k = 0; (what & 1) && k < p->nbody; k++) { body_in(&p->body[k], w); memcpy(g_in[i].like[k], p->body[k].like, 0xD0); g_in[i].shape[k] = p->body[k].shape; }
        p->put = p->made;
        if (!(what & 1)) { p->put.nbody = 0; memset(p->put.box, 0, sizeof(p->put.box)); }
        prop_lines(i, what & 1, t);
        due |= p->scan != 0;
        if ((what & 1) && p->ladder) prop_ladder_lines(i);
        InterlockedIncrement(&g_line_ver);
        conlog("~ props: at %u %d %s, size %.2f, %d solid part(s), %s, body %x, sum %08x", now, p->num, what == 2 ? "is out" : "is in the fight", p->scale, p->nbody, !p->nbody ? "none" : p->hi[0] > p->lo[0] ? "its own" : "a box", p->nbody ? p->body[0].id : 0, bits_sum(bits_sum(2166136261u, &p->put, sizeof(p->put)), p->like[0] + 0x40, 32));
        if (p->want == FHU_PROP_SPIKES && (what & 1)) conlog("~ props: %d spikes: model %.1f %.1f to %.1f %.1f, %.1f high; solid %.1f %.1f to %.1f %.1f", p->num, p->model[0], p->model[1], p->model[3], p->model[4], p->model[5], p->box[0], p->box[1], p->box[3], p->box[4]);
        InterlockedExchange(&p->solid, 0);
    }
    InterlockedExchange(&g_scan_due, due);
    ReleaseSRWLockExclusive(&lock);
}
