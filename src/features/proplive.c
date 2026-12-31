/* proplive.c (included by props.c, 2026-12-28): placed objects one can use: levers, traps, ballistas, ziplines .. the game's InteractiveObjects, with the game's own buttons, moves and rules.
 *
 * What makes an object of the map usable is that the match knows it: when the match starts, FUN_1419a8f58 gives each InteractiveObject to the session (FUN_14171ab58(director, object)), as a SessionMapIngredient. The
 * session makes an agent of it and a simulation proxy (+0x668 the object; the object's +0xFE0 is the proxy) that takes part in every step of the fight. The same call works for a copy in a running match, with four things more:
 * - the session takes such agents only while it asks for them itself ("RequestLocalAgents"): its flag +0x154F is set for the call
 * - it writes the object into the agent as a number and reads it back: ours are known by hook_HandleById (propsum.c)
 * - it stays in the match until that is over: taken out of the session (FUN_140b95254) it lost its proxy's object (FUN_141948bac) a step before the fight stopped asking for it (crash at 193d39f). One that is taken away is
 *   only put far off, one that is moved is used where it is then
 * - at the start the agents are made before the fight's calculation runs, and proxy and object get to know each other a little later. In a running match the proxy begins at once (FUN_140bec294): they are put together before */
#define LIVE_PROXY 0x6AFBCA93                      /* the proxy of an InteractiveObject (+0x1D0) */
#define LIVE_TAG 0xD128BECE                        /* the kind of what is in the agent's config (+0x40): +0x64, its data +0x68, there +0x20 the object */
typedef char (*pfn_SimAdd)(void *sim, uint8_t *agent);
static pfn_SimAdd orig_SimAdd;
static char hook_SimAdd(void *sim, uint8_t *agent) {
    uint8_t *proxy = *(uint8_t **)(agent + 0x150), *io = NULL;
    if (rd_ok(proxy, 0x670) && *(uint32_t *)(proxy + 0x1D0) == LIVE_PROXY && !*(uint8_t **)(proxy + 0x668)) {
        int at = 0;
        for (int k = 0x40; k < 0x1A0 && !at; k += 4) if (*(uint32_t *)(agent + k) == LIVE_TAG) at = k;
        const uint8_t *data = at ? *(uint8_t **)(agent + at + 4) : NULL;
        if (rd_ok(data, 0x39)) io = *(uint8_t **)(data + 0x20);
        conlog("~ props: live: agent %llx, proxy %p of %p (config at %x)", *(unsigned long long *)agent, (void *)proxy, (void *)io, at);
        if (io) { *(uint8_t **)(proxy + 0x668) = io; *(uint8_t **)(io + 0xFE0) = proxy; } else return 0;
    }
    return orig_SimAdd(sim, agent);
}
/* the object's part one can use, NULL = none */
static uint8_t *prop_io(const struct prop *p) {
    static const uint32_t kinds[] = { 0x3413470 /* InteractiveObject */, 0x34142c0 /* Lever */, 0x3414780 /* Trap */, 0x3416100 /* ProjectileLauncher */, 0x3414e08 /* Observable */ };
    uint8_t **c = p && rd_ok(p->ent, 0x100) ? *(uint8_t ***)(p->ent + 0xF0) : NULL;
    int n = c ? *(int *)(p->ent + 0xF8) & 0x3fff : 0;
    for (int i = 0; rd_ok(c, 8 * (size_t)n) && i < n; i++) for (size_t k = 0; k < sizeof(kinds) / sizeof(kinds[0]); k++) if (rd_ok(c[i], 0x10F0) && *(uint8_t **)c[i] == g_game_base + kinds[k]) return c[i];
    return NULL;
}
#define LIVE_LEVER 0x34142C0
#define LIVE_TRAP 0x3414780
#define LIVE_REACH 40.0f                           /* m: a lever looks that far for something to move */
#define LIVE_GATE_MS 1500.0f                       /* a gate is open or closed after that time */
static uint32_t live_kind(const uint8_t *io) { return io ? (uint32_t)(*(uint8_t **)io - g_game_base) : 0; }
static uint8_t *live_session(void) { uint8_t *net = *(uint8_t **)(g_game_base + 0x042BBA58), *ses = rd_ok(net, 0xE0) ? *(uint8_t **)(net + 0xD8) : NULL; return rd_ok(ses, 0x1570) ? ses : NULL; }
/* Does it watch an area (its InteractiveObjectTargetingSettings: +0xB18 one, +0x8C0 more; +0x38 the zone)? Who stands there is kept for all objects of the map in one block that is laid out when the match starts (object +0x1098
 * its places in it). There is none for one that comes later, and the game writes to it without a look (crashes at 19b43d9, 19ca0ca): the geysers, explosive traps, spike walls and fires can't be part of a running match so */
static int live_watches(const uint8_t *io) { return *(uint8_t **)(io + 0xB18 + 0x38) != NULL || *(int *)(io + 0xB18 + 0x10) != 0 || (*(uint32_t *)(io + 0x8C8) & 0x3fff) != 0; }
static int prop_live(struct prop *p) {             /* main thread, host */
    uint8_t *io = prop_io(p), *ses = live_session();
    if (!io || !ses) return 0;
    if (live_watches(io)) { conlog("~ props: %d %s can't be used: it watches an area", p->num, p->name); return 0; }
    static const uint8_t e[] = { 0x48, 0x89, 0x5C, 0x24, 0x18, 0x55, 0x56, 0x57, 0x41, 0x56 };
    if (!orig_SimAdd) orig_SimAdd = (pfn_SimAdd)install_detour_to((void **)&orig_SimAdd, g_game_base + 0x00BEC294, e, sizeof(e), (void *)hook_SimAdd, "SimAgentAdd");
    static const uint8_t c10h[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10 };
    if (!orig_HandleById) orig_HandleById = (pfn_HandleById)install_detour_to((void **)&orig_HandleById, g_game_base + 0x0076C654, c10h, sizeof(c10h), (void *)hook_HandleById, "HandleById");
    if (!orig_SimAdd || !orig_HandleById) return 0;
    const uint8_t was = ses[0x154F];
    ses[0x154F] = 1;
    ((void (*)(void *, void *))(g_game_base + 0x0171AB58))(((void *(*)(void))(g_game_base + 0x0171730C))(), io);
    ses[0x154F] = was;
    return 1;
}
/* what a lever moves: what it was linked to, or the nearest trap, or the nearest gate or door */
static struct prop *live_target(const struct prop *l) {
    struct prop *best = NULL;
    float far_away = LIVE_REACH;
    if (l->link) for (int i = 0; i < g_props_n; i++) if (g_props[i].num == l->link && g_props[i].state == 2 && !g_props[i].gone) return &g_props[i];
    for (int gates = 0; gates < 2 && !best; gates++) for (int i = 0; i < g_props_n; i++) {
        struct prop *q = &g_props[i];
        if (q == l || q->state != 2 || q->gone || q->draft) continue;
        const uint8_t *io = q->want == FHU_PROP_USE && q->live == 2 ? prop_io(q) : NULL;
        if (gates ? io || !(flow_has(q->name, "Gate") || flow_has(q->name, "Door") || flow_has(q->name, "Portcul")) || !q->nbody : live_kind(io) != LIVE_TRAP) continue;
        float d = far_of(far_of(q->x - l->x, q->y - l->y), q->z - l->z);
        if (d < far_away) { far_away = d; best = q; }
    }
    return best;
}
/* a lever of the game sets off the traps in its list (+0x10F8, handles; FUN_1419537c0), when they are of the kind that waits for one (+0x10F4 = 1) */
static void live_connect(struct prop *l, uint8_t *io) {
    struct prop *t = live_target(l);
    uint8_t *trap = t && t->want == FHU_PROP_USE && t->live == 2 ? prop_io(t) : NULL;
    if (live_kind(trap) != LIVE_TRAP) trap = NULL;
    if ((t ? t->num : 0) == l->linked) return;
    l->linked = t ? t->num : 0;
    if (trap) {
        void *h = ((void *(*)(void *, void *))(g_game_base + 0x0076C6E8))(g_game_base + DL_RVA_HMGR, trap);
        *(int *)(trap + 0x10F4) = 1;
        if (*(uint32_t *)(io + 0x1100) & 0x3fff) **(void ***)(io + 0x10F8) = h; else ((void (*)(void *, void **, int))(g_game_base + 0x00312A64))(io + 0x10F8, &h, 0);
    }
    /* when it comes up again (+0x1118, as in FUN_1419b9f58): 0 never, 1 at once, 2 after +0x111C ms, 3 when its trap is done */
    *(int *)(io + 0x1118) = trap ? 3 : 2; *(uint32_t *)(io + 0x111C) = trap ? 20000 : 1500;
    conlog(t ? "~ props: lever %d moves %d %s%s" : "~ props: lever %d moves nothing", l->num, t ? t->num : 0, t ? t->name : "", trap ? "" : " (as a gate)");
}
/* where the lever is in its move: 4 = he pulls it, 5 = it is down (as in Lever's slot 132) */
static int live_phase(const uint8_t *io) {
    const uint8_t *px = *(uint8_t **)(io + 0xFE0), *def = rd_ok(px, 0x790) ? *(uint8_t **)(px + 0x750) : NULL;
    if (!rd_ok(def, 0x40)) return 0;
    const uint8_t *st = ((uint8_t *(*)(const void *, void *, uint32_t))(g_game_base + 0x00BFD388))(def, *(void **)(px + 0x780), *(uint32_t *)(def + 0x24));
    const uint8_t *clip = rd_ok(st, 0x24) ? *(uint8_t **)(st + 8) : NULL;
    return rd_ok(clip, 0x378) ? *(int *)(clip + 0x374) : 0;
}
static void live_gates(struct prop *p, uint32_t now) {       /* a plain object that a lever opens: up by its own height, and out of the fight as long */
    const float t = p->opened ? fminf((now - p->opened) / LIVE_GATE_MS, 1) : 1, up = p->open ? t : 1 - t;
    if (!p->opened) return;
    if (t < 1 || p->raised != p->open) brk_at(p, 0, 0, up * (p->model[5] - p->model[2]) * p->scale * 0.97f);
    if (t < 1 || p->raised == p->open) return;
    p->raised = p->open;
    if (!p->open && !p->solid) { prop_place(p); prop_change(p, 3); }
}
static void live_pulled(struct prop *l) {
    struct prop *t = live_target(l);
    const int gate = t && !(t->want == FHU_PROP_USE && t->live == 2 && live_kind(prop_io(t)) == LIVE_TRAP);
    if (gate && !t->solid && !t->moved && !t->broken && !t->draft) { t->open = !t->open; t->opened = sim_seen(); if (t->open) prop_change(t, 2); }
    conlog("~ props: lever %d is pulled%s", l->num, gate ? t->open ? ", the gate opens" : ", the gate closes" : "");
    fhu_post(FHU_EV_LEVER, l->num, t ? t->num : 0, gate && t->open, "", NULL, 0);
}
#define LIVE_DEFAULT 0                             /* not finished: icons of these objects were seen hanging in the air, cause not known */
static int g_live_on = -1;                         /* offline.ini [props] usable: 0 = they are only solid, nothing of the above happens */
static int live_on(void) { if (g_live_on < 0) { char p[MAX_PATH]; offline_ini_path(p); g_live_on = GetPrivateProfileIntA("props", "usable", LIVE_DEFAULT, p) != 0; } return g_live_on; }
static int api_props_usable(int on) {              /* 1 / 0 = switch and remember, -1 = ask */
    if (on >= 0) { char p[MAX_PATH]; offline_ini_path(p); g_live_on = on != 0; WritePrivateProfileStringA("props", "usable", on ? "1" : "0", p); }
    return live_on();
}
static void live_tick(void) {                      /* main thread, every frame of a match, host */
    const uint32_t now = sim_seen();
    for (int i = 0; i < g_props_n; i++) {
        struct prop *p = &g_props[i];
        if (p->opened && (p->moved || p->draft)) { p->opened = 0; p->open = p->raised = 0; }      /* (put somewhere else it is closed again) */
        if (p->opened && p->state == 2) live_gates(p, now);
        if ((p->want != FHU_PROP_USE && !p->live) || (p->state != 2 && !p->live) || !p->ent) continue;
        uint8_t *io = prop_io(p);
        if (!io) continue;
        const uint64_t agent = *(uint64_t *)(io + 0x140);
        if (!p->live && p->state == 2 && !p->gone && !p->draft && !p->moved && !p->solid && !agent && !*(void **)(io + 0xFE0) && !pl_active() && live_on()) { p->live = prop_live(p) ? 1 : 9; p->linked = -1; continue; }
        if (p->live == 1 && agent) { p->live = 2; conlog("~ props: %d %s can be used (agent %llx)", p->num, p->name, (unsigned long long)agent); }
        if (p->live == 2 && p->state == 2 && live_kind(io) == LIVE_LEVER) {
            live_connect(p, io);
            const int ph = live_phase(io);
            if (ph != p->phase) { conlog("~ props: lever %d: %d -> %d", p->num, p->phase, ph); if (ph == 5) live_pulled(p); p->phase = ph; }
        }
    }
}
