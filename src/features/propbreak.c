/* propbreak.c (included by props.c, 2026-12-28): objects that break when somebody stands on them for a while (FHU_PROP_BREAKS), like the ice of the game's Ice Brawlers.
 *
 * The game's (GP_INT_C02_BreakableIce_Patch_..) are InteractiveObjects with 100 health, which a modifier takes while somebody is on them, six stages of it (InteractiveObjectHealthStage, +0xA48: +0x54 from, +0x58 to in
 * percent, +0x68 its effects: which of the three models is seen, cracks, sounds) and RespawnDelayMS (+0x8E4, 10 s). A copy that comes into a running match isn't one of the fight's map objects, so nothing of that happens by itself
 * (as with the spikes): here the health is counted for it and its own effects are asked for (slot 13 (effect, 0, entity)), with the game's times. Every other object can have it too: it only trembles before it breaks.
 * LAN: every PC counts for what is seen; that it breaks and comes back is said by the host and happens in the same step on all of them, as a change of its solid part (proplan.c). */
static int prop_box_at(const float *at);
#define BRK_IO 0x03413470                          /* InteractiveObject */
#define BRK_SEEN 0x0341DDC8                        /* InteractiveObjectVisibilityEffect */
#define BRK_FEEL 0x0341D3B0                        /* InteractiveObjectFeedbackSystemEffect: +0x40 0 = at the object itself */
#define BRK_SECONDS 12.0f                          /* so long somebody has to be on it, all in all (measured in Ice Brawlers: 3.5 of the 100 every 0.42 s; it doesn't heal) */
#define BRK_GONE_MS 10000
static void brk_stood(uint8_t *ph, const float *at) {        /* simulation, a fighter's step: what is he on */
    if (!g_brk_n) return;
    const uint8_t *on = *(uint8_t **)(ph + 0x1D5);
    if (!on) return;
    int i = -1;
    if (on == g_prop_owner_ent) i = prop_box_at(at); else for (int k = 0; k < g_props_n && i < 0; k++) if (g_props[k].ent == on) i = k;
    if (i >= 0 && g_props[i].want == FHU_PROP_BREAKS && g_props[i].put.nbody) g_props[i].stood = sim_time();
}
static uint8_t *brk_object(const struct prop *p) {
    uint8_t **c = rd_ok(p->ent, 0x100) ? *(uint8_t ***)(p->ent + 0xF0) : NULL;
    int n = c ? *(int *)(p->ent + 0xF8) & 0x3fff : 0;
    for (int i = 0; rd_ok(c, 8 * (size_t)n) && i < n; i++) if (rd_ok(c[i], 0x10F0) && *(uint8_t **)c[i] == g_game_base + BRK_IO) return c[i];
    return NULL;
}
/* how it looks with so much left, in percent (0 = broken) */
static void brk_show(struct prop *p, float left) {
    uint8_t *io = brk_object(p), **st = io ? *(uint8_t ***)(io + 0xA48) : NULL;
    int n = io ? *(int *)(io + 0xA50) & 0x3fff : 0, is = -1;
    for (int i = 0; rd_ok(st, 8 * (size_t)n) && i < n; i++) if (rd_ok(st[i], 0x80) && left >= *(float *)(st[i] + 0x54) && (is < 0 || *(float *)(st[i] + 0x54) > *(float *)(st[is] + 0x54))) is = i;
    if (is < 0 || p->stage == is) return;
    p->stage = is;
    uint8_t **e = *(uint8_t ***)(st[is] + 0x68);
    int k = *(int *)(st[is] + 0x70) & 0x3fff;
    for (int i = 0; rd_ok(e, 8 * (size_t)k) && i < k; i++) {
        if (!rd_ok(e[i], 0x50)) continue;
        const uint8_t *vt = *(uint8_t **)e[i];
        if (vt == g_game_base + BRK_SEEN || (vt == g_game_base + BRK_FEEL && !*(int *)(e[i] + 0x40))) ((void (*)(void *, int, void *))(*(void ***)e[i])[13])(e[i], 0, p->ent);
    }
}
static void brk_models(struct prop *p, int on) {
    uint8_t **c = *(uint8_t ***)(p->ent + 0xF0);
    int k = *(int *)(p->ent + 0xF8) & 0x3fff;
    for (int i = 0; rd_ok(c, 8 * (size_t)k) && i < k; i++) if (rd_ok(c[i], 0x60) && *(uint8_t **)c[i] == g_game_base + 0x033350F0) ((void (*)(void *, int))(g_game_base + 0x0106224C))(c[i], on);
    p->hid = !on;
}
static void brk_at(struct prop *p, float x, float y, float z) {      /* seen a little beside its place */
    _Alignas(16) float m[16];
    prop_matrix(p, m);
    m[12] += x; m[13] += y; m[14] += z;
    ((void (*)(void *, float *))(g_game_base + 0x01063CC8))(p->ent, m);
}
static void brk_whole(struct prop *p) {            /* as new. (All its models, then the stage's effects hide the others again) */
    if (p->hid) { brk_models(p, 1); p->stage = -1; }
    if (p->down && p->state == 2) prop_place(p);
    p->broken = 0; p->used = 0; p->down = 0; p->stood = 0;
}
static void brk_tick(void) {                       /* main thread, every frame */
    int n = 0;
    uint32_t now = sim_seen();
    for (int i = 0; i < g_props_n; i++) {
        struct prop *p = &g_props[i];
        if (p->want != FHU_PROP_BREAKS || p->state == 4) continue;
        n++;
        if (p->state != 2 || p->gone || p->draft) { p->counted = now; continue; }
        const uint32_t dt = now - p->counted < 500 ? now - p->counted : 0;
        p->counted = now;
        if (!p->broken) {
            if (p->stood && now - p->stood < 250 && !p->solid) p->used += dt * 0.001f;
            float left = 100 * (1 - p->used / BRK_SECONDS);
            brk_show(p, fmaxf(left, 1));
            if (left < 30 && !brk_object(p) && !p->moved) {        /* it trembles */
                brk_at(p, 0.012f * (float)((int)(now / 40) % 3 - 1), 0.012f * (float)((int)(now / 60) % 3 - 1), 0);
            }
            if (left <= 0 && g_link_role != 2 && !p->solid && !p->moved && !back_near(i)) { p->broken = 1; p->down = 0; prop_change(p, 2); conlog("~ props: %d %s breaks", p->num, p->name); }
        } else if (!p->solid) {                    /* it is out of the fight now, on all PCs */
            if (!p->down) { p->down = now ? now : 1; brk_show(p, 0); }
            const float t = (now - p->down) * 0.001f;
            /* the game's ice: its last stage has hidden the slab, the edge stays as on the map, the splash is the stage's effect. Everything else falls */
            if (!brk_object(p)) { if (t < 1.5f) brk_at(p, 0, 0, -4.9f * t * t); else if (!p->hid) brk_models(p, 0); }
            if (g_link_role != 2 && now - p->down > BRK_GONE_MS && !p->moved && !back_near(i)) { brk_whole(p); prop_change(p, 3); conlog("~ props: %d %s is whole again", p->num, p->name); }
        }
    }
    g_brk_n = n;
}
