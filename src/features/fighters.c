/* fighters.c (included by fhu_core.inc.c after featsound.c, 2026-12-26): things about one fighter, for mods (API version 11): fighter_rule, hide_fighter, disguise, outline, voice_lines,
 * voice_play, input_block; and share, end_round, map_object, after, FHU_EV_AREA. Developer: fh_fighter. (research/findings/disguise.md)
 *
 * - A rule for one fighter: the game asks FUN_141501b4c(his context, crc32 of the switch) nearly everywhere; the context lies in the fighter (+0x620 .. +0x990). Answered here before the rules for all
 *   (rules.c). A change counts from one step of the simulation on, the same one on every PC.
 * - Not seen: Entity slot 22 (FUN_14106661c) with 1 hides an entity and remembers how it was, slot 23 gives that back. Done for his entity, all below it and what his skeleton holds (the weapon).
 * - A disguise: he is hidden, and a copy of an object (props.c) is where he is drawn, in every picture. It has no body, so he moves as always; every PC does it with the fighter it has itself.
 * - The outline: what the game's SilhouetteEvent does, FUN_14127c488(manager, entity, 0xffff, colour, colour inside, strength, with its children, no handle); FUN_14127c7ec takes it off.
 * - Voices: his FeedbackComponent has his sound sets (+0x60 handles, +0x68 count); a VoiceSoundSet's +0x40 are its entries { definition, SoundEvent * }; a SoundEvent: +8 the id, +0x10 its name, which
 *   says what it is (.._EMOTE_COMNEG01, .._KILLEXEC3, _ONO_ = without words). Played like the game does it: SoundPostEvent(event, the sound object of his entity).
 * - input_block: in the input record of this PC before the game stores and sends it (emotes.c hook_InSubmit), so a LAN match stays in step by itself.
 * LAN: the host's word for each fighter is one message with all of it, "FHU1|FTR|...", again every second. */
#define FL_MAX 64
#define FLR_N 8
#define FLR_LEAD 700                              /* ms: that far ahead a change is set when others are in the match */
static struct fl {
    char name[48];
    uint8_t *volatile f;                           /* his fighter now (main thread finds it) */
    struct flr { volatile uint32_t num, from; volatile int8_t on[RULE_N]; } rule[FLR_N];      /* his rules (-1 as always, 0, 1) from one step on until the next ones: the last changes, by number */
    uint32_t rules;                                /* the number of the last one, 0 = none */
    int hidden, mute, obj;                               /* obj: his disguise, its place in g_prop_table + 1 */
    float size;
    uint32_t ver;
    int shown;                                     /* this PC: 1 = he is hidden by us now */
    struct prop p;                                 /* the object */
    float at[4], off[3], was[3]; int going, set; ULONGLONG still, last;      /* where it is drawn: place and heading (fl_follow) */
} g_fl[FL_MAX];
static volatile LONG g_fl_n, g_fl_ruled;           /* ruled: somebody has a rule of his own */
static uint32_t g_fl_ver;
static uint32_t g_rule_hash[RULE_N];
static int g_hold_rule = -1;                       /* the place of "AllowHold" in them: not one of the game's; 1 = he is held where he is (fl_jump_step) */
typedef uint64_t (*pfn_Can)(uint8_t *ctx, uint32_t what);
static pfn_Can orig_Can;
static uint64_t hook_Can(uint8_t *ctx, uint32_t what) {
    for (LONG i = 0, n = g_fl_ruled ? g_fl_n : 0; i < n; i++) {
        uint8_t *f = g_fl[i].f;
        if (!f || (size_t)(ctx - f) >= 0x5300) continue;
        for (int k = 0; k < RULE_N; k++) if (g_rule_hash[k] == what) {
            uint32_t now = sim_time(), num = 0;
            int r = -1;
            for (int s = 0; s < FLR_N; s++) { const struct flr *q = &g_fl[i].rule[s]; if (q->num > num && now >= q->from) { num = q->num; r = q->on[k]; } }
            if (r >= 0) return (uint64_t)r;
            break;
        }
        break;
    }
    return orig_Can(ctx, what);
}
static struct fl *fl_get(const char *name, int make) {
    for (LONG i = 0; i < g_fl_n; i++) if (!_stricmp(g_fl[i].name, name)) return &g_fl[i];
    if (!make || !name[0] || strlen(name) >= 48 || g_fl_n >= FL_MAX) return NULL;
    struct fl *l = &g_fl[g_fl_n];
    memset(l, 0, sizeof(*l));
    snprintf(l->name, sizeof(l->name), "%s", name);
    l->size = 1;
    InterlockedIncrement(&g_fl_n);
    return l;
}
static void fl_forget(void) {                      /* a new match, or the old one is gone and its entities with it */
    InterlockedExchange(&g_fl_ruled, 0);
    InterlockedExchange(&g_fl_n, 0);
}
static int fl_rule(const struct fl *l, int k) { return l->rules ? l->rule[l->rules % FLR_N].on[k] : -1; }      /* the last word */
static void fl_rule_put(struct fl *l, uint32_t num, uint32_t from, const int8_t *on) {
    struct flr *q = &l->rule[num % FLR_N];
    q->num = 0;
    MemoryBarrier();
    for (int k = 0; k < RULE_N; k++) q->on[k] = on[k];
    q->from = from;
    MemoryBarrier();
    q->num = num;
    if (num > l->rules) l->rules = num;
    InterlockedExchange(&g_fl_ruled, 1);
    if (g_hold_rule >= 0 && on[g_hold_rule] == 1) { prop_hook(); InterlockedExchange(&g_jumps, 1); }
}
static volatile LONG g_fl_say;                     /* the link thread sends all soon */
static void fl_changed(struct fl *l) { l->ver = ++g_fl_ver; InterlockedExchange(&g_fl_say, 1); }
static int fl_host(const char *name) { return name && name[0] && g_link_role != 2 && mods_in_match(); }
static int api_fighter_rule(const char *name, const char *rule, int on) {
    char full[64];
    if (!orig_Can || !fl_host(name) || !rule) return 0;
    snprintf(full, sizeof(full), "%s%s", _strnicmp(rule, "Allow", 5) ? "Allow" : "", rule);
    int k = 0;
    while (k < RULE_N && _stricmp(g_rule_names[k], full)) k++;
    struct fl *l = k < RULE_N ? fl_get(name, on >= 0) : NULL;
    if (k == RULE_N) return 0;
    int v = on < 0 ? -1 : on ? 1 : 0;
    if (!l || fl_rule(l, k) == v) return 1;
    int8_t all[RULE_N];
    uint32_t from = sim_seen() + (lan_others() ? FLR_LEAD : 0);
    for (int i = 0; i < RULE_N; i++) all[i] = (int8_t)fl_rule(l, i);
    all[k] = (int8_t)v;
    fl_rule_put(l, l->rules && l->rule[l->rules % FLR_N].from == from ? l->rules : l->rules + 1, from, all);      /* (many at once are one change) */
    fl_changed(l);
    return 1;
}
static int api_hide_fighter(const char *name, int on) {
    struct fl *l = fl_host(name) ? fl_get(name, on) : NULL;
    if (!l) return fl_host(name) && !on;
    if (l->hidden != !!on) { l->hidden = !!on; fl_changed(l); }
    return 1;
}
static int api_mute_fighter(const char *name, int on) {
    struct fl *l = fl_host(name) ? fl_get(name, on) : NULL;
    if (!l) return fl_host(name) && !on;
    if (l->mute != !!on) { l->mute = !!on; fl_changed(l); }
    return 1;
}
static int api_max_health(const char *name, float amount) {
    if (!fl_host(name) || !(amount >= 1 && amount <= 5000)) return 0;
    struct fhmod m;
    memset(&m, 0, sizeof(m));
    m.who = FHM_NAMED;
    snprintf(m.target, sizeof(m.target), "%s", name);
    return fi_hp_schedule(&m, 6, amount, NULL);
}
static int api_disguise(const char *name, const char *object, float size) {
    int o = object && object[0] ? prop_find(object) : -1;
    if (!fl_host(name) || (object && object[0] && o < 0)) return 0;
    struct fl *l = fl_get(name, o >= 0);
    if (!l) return o < 0;
    if (!(size > 0.05f && size < 20)) size = 1;
    if (l->obj != o + 1 || l->size != size) { l->obj = o + 1; l->size = size; fl_changed(l); }
    return 1;
}
/* ---- how he looks: main thread, every frame, on every PC */
static uint8_t *fl_entity(uint8_t *f) {
    uint8_t *e = f ? ((uint8_t *(*)(void *))(*(void ***)f)[5])(f) : NULL;
    return rd_ok(e, 0x1d0) && *(uint8_t **)e == g_game_base + 0x0337AD90 ? e : NULL;
}
/* he and all that is his: below him (Entity +0xA0 Hierarchy: +0x48 its first child, +0x50 the next one beside it) and what his skeleton holds (the weapon): FUN_140dd4cec(it, i), as FUN_14127c488 does it */
static int fl_parts(uint8_t *e, uint8_t **out, int n, int max, int deep) {
    for (int g = 0; g < 64 && n < max && rd_ok(e, 0x1d0) && *(uint8_t **)e == g_game_base + 0x0337AD90; g++) {
        int twice = 0;
        for (int i = 0; i < n; i++) twice |= out[i] == e;
        if (!twice) out[n++] = e;
        uint8_t *h = *(uint8_t **)(e + 0xA0), *sk = twice || deep > 7 ? NULL : ((uint8_t *(*)(void *))(g_game_base + 0x01068730))(e);
        if (rd_ok(sk, 0xdf8)) {
            int side = ((uint8_t (*)(void *))(g_game_base + 0x005B1334))(sk), m = *(int *)(sk + 0xdc0 + side * 0x18) & 0x3fff;
            for (int i = 0; i < m && i < 64; i++) { uint8_t *x = ((uint8_t *(*)(void *, int))(g_game_base + 0x00DD4CEC))(sk, i); if (x && x != e) n = fl_parts(x, out, n, max, deep + 8); }
        }
        if (!rd_ok(h, 0x58)) return n;
        if (!twice && (deep & 7) < 7 && *(uint8_t **)(h + 0x48)) n = fl_parts(*(uint8_t **)(h + 0x48), out, n, max, deep + 1);
        if (!(deep & 7)) return n;                 /* (what is beside himself isn't his) */
        e = *(uint8_t **)(h + 0x50);
    }
    return n;
}
static void fl_seen(uint8_t **part, int n, int on) {
    for (int i = 0; i < n; i++) {
        uint8_t **vt = *(uint8_t ***)part[i];
        uint64_t s = *(uint64_t *)(part[i] + 0xC0);
        if (!on && !(s >> 0x11 & 1)) ((void (*)(void *, int))vt[22])(part[i], 1);      /* +0xC0 bit 0x11 IsHidden, bit 0x22: something has set it */
        if (on && (s >> 0x22 & 1)) ((void (*)(void *))vt[23])(part[i]);
    }
}
/* what isn't heard: the sounds of these entities (hook_SoundPost: the sound object's +0x28 is the handle of its entity). Read by any thread, written by the main one: a place is only ever given another entity */
#define MUTE_MAX 512
static uint8_t *volatile g_mute[MUTE_MAX];
static __thread int g_mute_not;                    /* this thread plays one of his lines (voice_post) */
static int fl_muted(const uint8_t *emitter) {
    if (g_mute_not || !emitter) return 0;
    uint8_t **h = *(uint8_t ***)(emitter + 0x28), *e = rd_ok(h, 8) ? *h : NULL;
    for (LONG i = 0, n = g_mute_n; e && i < n; i++) if (g_mute[i] == e) return 1;
    return 0;
}
/* His object goes. Out of the world it has to go at the end of the match, too: things of the map with a collision shape stand in a list of the fight's physics (sim +0x168, FUN_140c21f68) that lives on from match to match, and at
 * the next start all of the list become solid (FUN_140c1d5fc). An object left in it stood there unseen where it had been made, and pushed away who started in that place: on a LAN on one PC only, and the match after a
 * prop hunt broke (12-27) */
static void fl_drop(struct fl *l) {
    if (l->p.ent && l->p.state == 2) copy_out(l->p.ent);
    memset(&l->p, 0, sizeof(l->p));
}
/* Where the object is drawn. While he goes: where he is drawn himself (his Entity's rows right, forward, up, place: smoother than the fight's own steps, 30 a second). Standing, or held (the rule Hold): the place he has in
 * the fight, which doesn't move at all then, while his picture sways, shifts its feet and looks around, and swings by 8 cm when he hangs in the air. From one to the other the difference fades in a tenth of a second */
static void fl_follow(struct fl *l, const float *m, const float *sim) {
    ULONGLONG now = GetTickCount64();
    if (now == l->last && l->set) return;
    float h = atan2f(m[4], m[5]) * 57.29578f, dt = l->last ? (now - l->last) / 1000.0f : 0, fade = expf(-20 * dt), d[3], v[3];
    for (int i = 0; i < 3; i++) { d[i] = m[12 + i] - l->at[i]; v[i] = sim[i] - l->was[i]; }
    if (!l->set || d[0] * d[0] + d[1] * d[1] + d[2] * d[2] > 9) { memcpy(l->at, m + 12, 12); l->at[3] = h; l->off[0] = l->off[1] = l->off[2] = 0; l->going = 1; l->still = now; l->set = 1; }      /* the first time, and when he was sent somewhere else */
    if (v[0] * v[0] + v[1] * v[1] + v[2] * v[2] > 0.005f * 0.005f) l->still = now;
    memcpy(l->was, sim, 12); l->last = now;
    int going = now - l->still < 150;
    const float *to = going ? m + 12 : sim;
    if (going != l->going) { for (int i = 0; i < 3; i++) l->off[i] = l->at[i] - to[i]; l->going = going; }
    for (int i = 0; i < 3; i++) { l->off[i] *= fade; if (fabsf(l->off[i]) < 0.0005f) l->off[i] = 0; l->at[i] = to[i] + l->off[i]; }
    if (going) l->at[3] += (fmodf(h - l->at[3] + 540, 360) - 180) * (1 - fade);
}
static void fl_object(struct fl *l, uint8_t *e) {
    struct prop *p = &l->p;
    uint64_t id = l->obj ? g_prop_table[l->obj - 1].id : 0;
    if (p->id != id) {
        fl_drop(l);
        if (!id) return;
        p->id = id; p->name = g_prop_table[l->obj - 1].name; p->scale = l->size;
        p->state = prop_load(id, g_prop_table[l->obj - 1].head) ? 1 : 3;
    }
    if (p->state == 1) {
        prop_hook();                               /* the end of the match has to be known: fl_reset */
        const struct dl_req *r = prop_loaded(id);
        uint8_t *w = prop_world(), *copy = NULL;
        if (!r || !w) return;
        if (r->state != 1 || !rd_ok(r->obj, 0x1d0)) { p->state = 3; conlog("! disguise: %s could not be loaded", p->name); return; }
        ((void (*)(void *, uint8_t **))(g_game_base + 0x01065B6C))(r->obj, &copy);
        if (!rd_ok(copy, 0x1d0)) { p->state = 3; return; }
        p->ent = copy; p->state = 2;
        prop_model(p);
        if (e) memcpy(&p->x, e + 0x50, 12);
        prop_place(p);
        ((void (*)(void *, void *))(g_game_base + 0x00628638))(w, copy);
        conlog("~ disguise: %s is %s, %.1f x %.1f x %.1f m", l->name, p->name, (p->model[3] - p->model[0]) * l->size, (p->model[4] - p->model[1]) * l->size, (p->model[5] - p->model[2]) * l->size);
    }
    if (p->state != 2 || !e) return;
    fl_follow(l, (const float *)(e + 0x20), (const float *)(l->f + 0x40));
    p->scale = l->size;
    p->heading = l->at[3];
    float a = p->heading * 0.0174533f, c = cosf(a), s = sinf(a), x = (p->model[0] + p->model[3]) * 0.5f * p->scale, y = (p->model[1] + p->model[4]) * 0.5f * p->scale;
    p->x = l->at[0] - (c * x + s * y); p->y = l->at[1] - (-s * x + c * y); p->z = l->at[2] - p->model[2] * p->scale;      /* its middle over his feet, its foot on the ground */
    prop_place(p);
}
/* ---- outlines, this PC's own */
#define OL_MAX 64
static struct { char name[48]; int prop; uint32_t rgba, on_rgba; ULONGLONG until, again; uint8_t *on; int self; } g_ol[OL_MAX];     /* on: the entity that has it now; self: a fighter as he is */
static int api_outline(const char *name, int prop, uint32_t rgba, int ms) {
    int at = -1;
    if (!mods_in_match() || (!(name && name[0]) && !prop)) return 0;
    for (int i = 0; i < OL_MAX; i++) if (g_ol[i].until || g_ol[i].on) { if (name && name[0] ? !_stricmp(g_ol[i].name, name) : g_ol[i].prop == prop && !g_ol[i].name[0]) { at = i; break; } } else if (at < 0) at = i;
    if (at < 0) return 0;
    if (!g_ol[at].on || (name && name[0] ? _stricmp(g_ol[at].name, name) : g_ol[at].prop != prop)) { snprintf(g_ol[at].name, 48, "%s", name ? name : ""); g_ol[at].prop = name && name[0] ? 0 : prop; }
    g_ol[at].rgba = rgba;
    g_ol[at].until = ms > 0 ? GetTickCount64() + (ULONGLONG)ms : 0;
    return 1;
}
/* A fighter has an effect of the game (FXSilhouette) that gives his parts their team's line or takes every line away, in each frame. So for the parts of a fighter with a line of ours the answer
 * is ours, in the game's two functions themselves (2027-01-02; ten times a second against it was seldom seen) */
static struct { uint8_t *volatile e[32]; volatile LONG n; volatile uint32_t rgba; } g_olp[OL_MAX]; static volatile LONG g_olp_any;
static int olp_of(const uint8_t *e, uint32_t *rgba) {
    for (int i = 0; g_olp_any && e && i < OL_MAX; i++) for (LONG k = 0, n = g_olp[i].n; k < n; k++) if (g_olp[i].e[k] == e) { *rgba = g_olp[i].rgba; return 1; }
    return 0;
}
typedef void (*pfn_LineOn)(void *mgr, uint8_t *e, uint32_t mask, const uint8_t *line, const uint8_t *fill, uint8_t how, uint8_t all, void *pic);
typedef void (*pfn_LineOff)(void *mgr, uint8_t *e, uint32_t mask);
static pfn_LineOn orig_LineOn; static pfn_LineOff orig_LineOff;
static void hook_LineOn(void *mgr, uint8_t *e, uint32_t mask, const uint8_t *line, const uint8_t *fill, uint8_t how, uint8_t all, void *pic) {
    uint32_t v;
    if (olp_of(e, &v)) { uint8_t c[4] = { (uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v }, in[4] = { 0 }; orig_LineOn(mgr, e, mask, c, in, 0xFE, all, pic); return; }
    orig_LineOn(mgr, e, mask, line, fill, how, all, pic);
}
static void hook_LineOff(void *mgr, uint8_t *e, uint32_t mask) { uint32_t v; if (!olp_of(e, &v)) orig_LineOff(mgr, e, mask); }
static void ol_install(void) {
    static const uint8_t a[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x44, 0x89, 0x44, 0x24, 0x18 }, b[] = { 0x4C, 0x8B, 0xDC, 0x49, 0x89, 0x5B, 0x08, 0x49, 0x89, 0x6B, 0x18, 0x49, 0x89, 0x73, 0x20 };
    static int done;
    if (done) return;
    done = 1;
    orig_LineOn = (pfn_LineOn)install_detour_to((void **)&orig_LineOn, g_game_base + 0x0127C488, a, sizeof(a), (void *)hook_LineOn, "LineOn");
    orig_LineOff = (pfn_LineOff)install_detour_to((void **)&orig_LineOff, g_game_base + 0x0127C7EC, b, sizeof(b), (void *)hook_LineOff, "LineOff");
}
static void ol_put(uint8_t *e, uint32_t rgba) {
    static void *none;
    void *mgr = *(void **)(g_game_base + 0x04368000);
    if (!mgr || !rd_ok(e, 0x1d0)) return;
    if (!rgba) { (orig_LineOff ? orig_LineOff : (pfn_LineOff)(g_game_base + 0x0127C7EC))(mgr, e, 0xFFFF); return; }
    if (!none) none = ((void *(*)(void *, uint64_t, uint64_t))(g_game_base + 0x0076C654))(g_game_base + 0x03E85C60, 0, 0);
    uint8_t c[4] = { (uint8_t)(rgba >> 24), (uint8_t)(rgba >> 16), (uint8_t)(rgba >> 8), (uint8_t)rgba }, in[4] = { 0 };
    (orig_LineOn ? orig_LineOn : (pfn_LineOn)(g_game_base + 0x0127C488))(mgr, e, 0xFFFF, c, in, 0xFE, 1, &none);      /* 0xFE: the broad, soft line (0xFF: a thin one) */
}
/* A fighter as he is: his own entity has no picture (+0x178), and then the game's function does nothing, not for his armour and weapons either (v0.0.1: no line around a hero).
 * So each of his parts gets it, and ten times a second the ones that are new. i: his place in g_ol */
static void ol_parts(int i0, uint8_t *e, uint32_t rgba) {
    uint8_t *part[96]; int n = fl_parts(e, part, 0, 96, 0);
    int with = 0, k = 0; static int told;
    ol_install();
    g_olp[i0].rgba = rgba;
    for (int i = 0; rgba && i < n && k < 32; i++) if (*(uint64_t *)(part[i] + 0x178)) g_olp[i0].e[k++] = part[i];      /* (mostly the same ones in the same places) */
    InterlockedExchange(&g_olp[i0].n, k);
    if (k) g_olp_any = 1;
    for (int i = 0; i < n; i++) if (*(uint64_t *)(part[i] + 0x178)) { ol_put(part[i], rgba); with++; }
    if (told != (with << 8 | n) ) { told = with << 8 | n; conlog("~ outline: %d parts, %d with a picture, %08x", n, with, rgba); }
}
static void ol_tick(void) {
    ULONGLONG now = GetTickCount64();
    for (int i = 0; i < OL_MAX; i++) {
        if (!g_ol[i].until && !g_ol[i].on) continue;
        uint8_t *e = NULL; int dis = 0;
        if (g_ol[i].until > now) {
            struct fl *l = g_ol[i].name[0] ? fl_get(g_ol[i].name, 0) : NULL;
            struct prop *p = g_ol[i].prop ? prop_num(g_ol[i].prop) : NULL;
            e = l && l->obj ? (l->p.state == 2 ? l->p.ent : NULL) : g_ol[i].name[0] ? fl_entity(api_fighter(g_ol[i].name)) : p && p->state == 2 ? p->ent : NULL; dis = l && l->obj;
        }
        int self = e && g_ol[i].name[0] && !dis;
        if (e == g_ol[i].on && (!e || g_ol[i].rgba == g_ol[i].on_rgba)) {
            if (g_ol[i].until <= now) g_ol[i].until = 0;
            if (!e || !self || now < g_ol[i].again) continue;
        } else if (g_ol[i].on && e != g_ol[i].on) { InterlockedExchange(&g_olp[i].n, 0); if (!g_ol[i].self) ol_put(g_ol[i].on, 0); else if (fl_entity(api_fighter(g_ol[i].name)) == g_ol[i].on) ol_parts(i, g_ol[i].on, 0); }      /* (a hero who is gone has taken his along. Another colour for the same one is only put over the old: off and on again in one frame, and it is gone) */
        if (e && self) { ol_parts(i, e, g_ol[i].rgba); g_ol[i].again = now + 100; } else if (e) ol_put(e, g_ol[i].rgba);
        g_ol[i].on = e; g_ol[i].on_rgba = g_ol[i].rgba; g_ol[i].self = self;
    }
}
static void ol_lost(const uint8_t *e) { for (int i = 0; i < OL_MAX; i++) if (g_ol[i].on == e && e) { InterlockedExchange(&g_olp[i].n, 0); if (!g_ol[i].self) ol_put(g_ol[i].on, 0); g_ol[i].on = NULL; } }      /* before the entity goes */
/* ---- jumping, and being held in a place: in the physics step of the fighter himself (props.c hook_Step: his place and his speed for this step, in m/s), so he really is there. From one step of the
 * simulation on, the same on every PC; the numbers depend on nothing but the time since then and what is around him.
 * On the ground a fighter is kept from walls by lines along them and not by their shapes (props.c), and those know nothing of a jump: so the way of each step is tried with his shape (FUN_140bf3bcc, as his own
 * check in the air does it), and the part of the speed that goes into something is taken off: he slides along walls, bumps against a roof, and stands on what he comes down on. */
#define JUMP_V 4.9f                                /* m/s up; with JUMP_G that is 1.2 m high and 0.98 s long */
#define JUMP_G 10.0f
static struct jump { volatile uint32_t t, end; uint32_t seq; char name[48]; uint8_t *volatile f; float dir[2], from; int told; } g_jump[16];      /* end: he is down again; from: how high he stood */
static volatile LONG g_jump_n;                     /* host: how many so far */
static int g_jump_log;
/* the way of this step, tried: 1 = he comes to stand on something */
static int jump_clear(uint8_t *ph, float rate, const float *at, float *v) {
    void *sim = *(void **)(ph + 0x160), *shape = *(void **)(ph + 0x778);
    uint8_t *arr = ph + 0x7b0;
    float d = 1 / rate;
    if (!sim) return 0;
    if (v[2] < 0) {                                /* down: a ray from his knees to where his feet would be */
        _Alignas(16) float a[4] = { at[0] + v[0] * d, at[1] + v[1] * d, at[2] + 0.6f, 0 }, b[4] = { a[0], a[1], at[2] + v[2] * d - 0.02f, 0 };
        ((char (*)(void *, float *, float *, void *, uint8_t, void *))(g_game_base + 0x00BF3A38))(sim, a, b, ph + 0x798, 1, arr);
        const uint8_t *h = *(uint8_t **)arr;
        float top = -1e9f;
        for (uint32_t i = 0, n = *(uint32_t *)(arr + 8) & 0x3fff; i < n; i++, h += 0x40) if (*(float *)(h + 24) > 0.6f && *(float *)(h + 8) > top) top = *(float *)(h + 8);
        if (top > -1e8f) { v[2] = (top - at[2]) * rate; return 1; }
    }
    for (int k = 0; k < 4 && shape; k++) {
        float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        if (l < 0.01f) return 0;
        float e = d + 0.04f / l;                   /* this step and 4 cm more */
        _Alignas(16) float from[4] = { at[0], at[1], at[2], 0 }, to[4] = { at[0] + v[0] * e, at[1] + v[1] * e, at[2] + v[2] * e, 0 };
        ((void (*)(void *, void *, float *, float *, void *, uint8_t, void *))(g_game_base + 0x00BF3BCC))(sim, shape, from, to, ph + 0x798, 1, arr);
        const uint8_t *h = *(uint8_t **)arr;
        int hit = 0;
        for (uint32_t i = 0, n = *(uint32_t *)(arr + 8) & 0x3fff; i < n; i++, h += 0x40) {
            const float *q = (const float *)(h + 16);
            float into = v[0] * q[0] + v[1] * q[1] + v[2] * q[2];
            if (into > -0.01f) continue;
            for (int x = 0; x < 3; x++) v[x] -= q[x] * into;
            hit = 1;
        }
        if (!hit) return 0;
    }
    v[0] = v[1] = 0; if (v[2] > 0) v[2] = 0;       /* a corner with no way out */
    return 0;
}
static int fl_held(const struct fl *l, uint32_t now) {
    uint32_t num = 0;
    int r = -1;
    for (int s = 0; g_hold_rule >= 0 && s < FLR_N; s++) { const struct flr *q = &l->rule[s]; if (q->num > num && now >= q->from) { num = q->num; r = q->on[g_hold_rule]; } }
    return r == 1;
}
static int step_is(const uint8_t *f, const float *at) { const float *p = (const float *)(f + 0x40); return fabsf(p[0] - at[0]) < 0.02f && fabsf(p[1] - at[1]) < 0.02f && fabsf(p[2] - at[2]) < 0.3f; }
static void fl_jump_step(uint8_t *ph, float rate, const float *at, float *speed) {
    uint32_t now = sim_time();
    if (g_jump_log > 100) { g_jump_log--; const float *q = g_fl_n && g_fl[0].f ? (const float *)(g_fl[0].f + 0x40) : at; conlog("~ jump: step at %u, %.3f %.3f %.3f speed %.2f %.2f %.2f rate %.1f, the first is at %.3f %.3f %.3f", now, at[0], at[1], at[2], speed[0], speed[1], speed[2], rate, q[0], q[1], q[2]); }
    if (!(rate > 1)) return;
    for (LONG i = 0, n = g_fl_ruled ? g_fl_n : 0; i < n; i++) {        /* held: he stays, also in the air */
        uint8_t *f = g_fl[i].f;
        if (!f || !fl_held(&g_fl[i], now) || !step_is(f, at)) continue;
        if (g_jump_log > 0) { g_jump_log--; conlog("~ jump: held at %u, %.3f %.3f %.3f speed %.2f %.2f %.2f rate %.1f", now, at[0], at[1], at[2], speed[0], speed[1], speed[2], rate); }
        speed[0] = speed[1] = speed[2] = 0;
        *(float *)(ph + 0x199) = 0;                /* how fast he falls: it would grow all the time, and he would hit the ground with it when he is let go */
        for (int k = 0; k < 16; k++) if (g_jump[k].f == f && g_jump[k].t && now >= g_jump[k].t && now < g_jump[k].end) g_jump[k].end = now;      /* (then he falls) */
        return;
    }
    for (int i = 0; i < 16; i++) {
        struct jump *j = &g_jump[i];
        uint8_t *f = j->f;
        if (!f || !j->t || now < j->t || now >= j->end || !step_is(f, at)) continue;
        float s = (now - j->t) / 1000.0f, v[3] = { speed[0], speed[1], JUMP_V - JUMP_G * s }, l = v[0] * v[0] + v[1] * v[1];
        if (l < j->dir[0] * j->dir[0] + j->dir[1] * j->dir[1]) {          /* as fast as at the take-off, where he steers to */
            float want = sqrtf(j->dir[0] * j->dir[0] + j->dir[1] * j->dir[1]), k = l > 0.25f ? want / sqrtf(l) : 0;
            v[0] = k > 0 ? v[0] * k : j->dir[0]; v[1] = k > 0 ? v[1] * k : j->dir[1];
        }
        if (s < 0.06f) j->from = at[2];
        if (s > JUMP_V / JUMP_G && !j->told) { j->told = 1; conlog("~ jump: %s is %.2f m up", j->name, at[2] - j->from); }
        int down = jump_clear(ph, rate, at, v);
        memcpy(speed, v, 12);
        if (g_jump_log > 0) { g_jump_log--; conlog("~ jump: at %u (%.2f s) %.2f %.2f %.2f speed %.2f %.2f %.2f%s", now, s, at[0], at[1], at[2], speed[0], speed[1], speed[2], down ? " down" : ""); }
        if (down && now + 34 < j->end) j->end = now + 34;       /* (this step can come again) */
    }
}
static void jump_put(uint32_t seq, uint32_t t, const char *name, float x, float y) {
    struct jump *j = &g_jump[seq % 16];
    j->t = 0; MemoryBarrier();
    j->end = t + 2500; j->told = 0; j->seq = seq; snprintf(j->name, sizeof(j->name), "%s", name); j->f = api_fighter(name); j->dir[0] = x; j->dir[1] = y;
    MemoryBarrier(); j->t = t;
    InterlockedExchange(&g_jumps, 1);
}
/* The way goes over the link in mm/s. Every PC, the host too, has exactly mm / 1000.0f: cut off a second time ((int)(3.33f * 1000) = 3329) one PC jumped a hair slower than the other, and the match ended (12-27) */
static int jump_mm(float v) { return (int)lroundf(v * 1000); }
static void jump_send(const struct jump *j) {      /* host: also from the link thread, again and again until it begins */
    char m[160];
    link_send_all(m, snprintf(m, sizeof(m), "FHU1|JUMP|%u|%u|%d|%d|%s", j->seq, j->t, jump_mm(j->dir[0]), jump_mm(j->dir[1]), j->name));
}
static int api_jump(const char *name, const float *speed) {
    fhu_player_info o = { sizeof(o) };
    if (!fl_host(name) || !api_player_info(name, &o) || !o.alive) return 0;
    prop_hook();
    uint32_t now = sim_seen();
    for (int i = 0; i < 16; i++) if (g_jump[i].t && !_stricmp(g_jump[i].name, name) && now < g_jump[i].end) return 0;      /* he is up */
    jump_put((uint32_t)InterlockedIncrement(&g_jump_n), now + (lan_others() ? 300 : 0), name, speed ? jump_mm(speed[0]) / 1000.0f : 0, speed ? jump_mm(speed[1]) / 1000.0f : 0);      /* as the others get it */
    if (lan_others()) for (int i = 0; i < 2; i++) jump_send(&g_jump[g_jump_n % 16]);      /* at once: the others have 300 ms */
    return 1;
}
/* ---- voices */
#define VOICE_SET_VT 0x033690D8
#define DYN_SET_VT 0x03364510                     /* DynamicSoundSet: the same, some heroes have their emotes and executions in one */
static uint8_t *fl_voice(uint8_t *f, int i, uint32_t id) {      /* the i-th sound of all his voice sets, or the one with that id */
    uint8_t *e = fl_entity(f), *fb = e ? ((uint8_t *(*)(void *, void *))(g_game_base + 0x01067E70))(e, g_game_base + 0x03FCE120) : NULL;
    void **h = rd_ok(fb, 0x70) ? *(void ***)(fb + 0x60) : NULL;
    int n = h ? *(int *)(fb + 0x68) & 0x3fff : 0;
    for (int k = 0; rd_ok(h, 8 * (size_t)n) && k < n; k++) {
        uint8_t *s = rd_ok(h[k], 8) ? *(uint8_t **)h[k] : NULL;
        if (!rd_ok(s, 0x60) || (*(uint8_t **)s != g_game_base + VOICE_SET_VT && *(uint8_t **)s != g_game_base + DYN_SET_VT)) continue;
        uint8_t **a = *(uint8_t ***)(s + 0x40);
        int m = *(int *)(s + 0x48) & 0x3fff;
        for (int j = 0; rd_ok(a, 8 * (size_t)m) && j < m; j++) {
            uint8_t *v = rd_ok(a[j], 0x10) ? *(uint8_t **)(a[j] + 8) : NULL;
            if (!rd_ok(v, 0x30) || !*(uint32_t *)(v + 8)) continue;
            const char *nm = *(const char **)(v + 0x10);
            if (!rd_ok(nm, 8) || strncmp(nm, "Play_AI_", 8)) continue;      /* (a dynamic set can have other sounds too) */
            if (id ? *(uint32_t *)(v + 8) == id : i-- == 0) return v;
        }
    }
    return NULL;
}
static void voice_fill(fhu_voice *o, const uint8_t *v) {
    const char *n = *(const char *const *)(v + 0x10);
    memset(o, 0, sizeof(*o));
    o->id = *(const uint32_t *)(v + 8);
    if (rd_ok(n, 1)) for (int i = 0; i < (int)sizeof(o->name) - 1 && rd_ok(n + i, 1) && n[i]; i++) o->name[i] = n[i];
    n = o->name;
    o->kind = strstr(n, "COMNEG") || strstr(n, "WANNAFIGHT") ? FHU_VOICE_TAUNT : strstr(n, "COMPOS") ? FHU_VOICE_CHEER : strstr(n, "KILLEX") ? FHU_VOICE_KILL : strstr(n, "_FEAT_") ? FHU_VOICE_FEAT : strstr(n, "_EMOTE_") ? FHU_VOICE_EMOTE : FHU_VOICE_OTHER;
    o->words = o->kind != FHU_VOICE_OTHER && !strstr(n, "ONO") && !strstr(n, "EMLAUG") && !strstr(n, "SFX");
}
static int api_voice_lines(const char *name, fhu_voice *out, int max) {
    uint8_t *f = api_fighter(name), *v;
    int n = 0;
    for (int i = 0; f && i < 2000 && (v = fl_voice(f, i, 0)) != NULL; i++) {
        fhu_voice o;
        voice_fill(&o, v);
        int twice = 0;                             /* (some are in more than one entry) */
        for (int k = 0; out && k < n && k < max; k++) twice |= out[k].id == o.id;
        if (twice) continue;
        if (out && n < max) out[n] = o;
        n++;
    }
    return n;
}
/* The lines of all heroes, for anybody (voice_cries): what they shout in their own language at their special attacks. Such a line is in the sound bank of its hero, which the game only loads with him, so it is loaded here the
 * first time (Wwise's LoadBank as in featsound.c), 0.5 to 1.3 MB, and goes again soon after. A SoundEvent of the fighter's own is copied for it, with the other number: as loud and heard as far as his taunts. */
#include "voice_table.h"
#define VC_N ((int)(sizeof(g_vc_lines) / sizeof(g_vc_lines[0])))
static uint8_t *g_vc_event[VC_N];
static int vc_find(uint32_t id) { int i = 0; while (i < VC_N && g_vc_lines[i].event != id) i++; return i < VC_N ? i : -1; }
static int vc_there(uint32_t id) {                 /* is the event in a loaded bank (as hook_AkPostEvent) */
    uint8_t *mgr = *(uint8_t **)(g_game_base + 0x0470D568);
    void **e = mgr ? ((void **(*)(void *, uint32_t))(g_game_base + 0x020A1B30))(mgr + 0xC0, id) : NULL;
    if (e) ((void (*)(void *))((void **)*e)[2])(e);
    return e != NULL;
}
static uint8_t *vc_event(uint8_t *f, int i) {
    if (g_vc_event[i]) return g_vc_event[i];
    uint8_t *v, *like = NULL;
    fhu_voice o;
    for (int k = 0; k < 2000 && !like && (v = fl_voice(f, k, 0)) != NULL; k++) { voice_fill(&o, v); if (o.words && (o.kind == FHU_VOICE_TAUNT || o.kind == FHU_VOICE_CHEER)) like = v; }
    uint8_t *c = like && rd_ok(like, 0x60) ? HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, 0x80) : NULL;
    if (!c) return NULL;
    memcpy(c, like, 0x60);
    *(uint32_t *)(c + 8) = g_vc_lines[i].event; *(const char **)(c + 0x10) = g_vc_lines[i].name;
    return g_vc_event[i] = c;
}
static int api_voice_cries(fhu_voice *out, int max) {
    for (int i = 0; out && i < VC_N && i < max; i++) {
        memset(&out[i], 0, sizeof(out[i]));
        out[i].id = g_vc_lines[i].event; out[i].kind = FHU_VOICE_CRY; out[i].words = 1;
        snprintf(out[i].name, sizeof(out[i].name), "%s", g_vc_lines[i].name);
    }
    return VC_N;
}
static uint32_t voice_post(uint8_t *f, uint32_t id) {        /* this PC; main thread. 0 = not heard */
    int cry = vc_find(id);
    uint8_t *v = fl_voice(f, 0, id), *e = fl_entity(f);
    if (!v && cry >= 0) v = vc_event(f, cry);
    void *at = NULL;
    if (!v || !e || !orig_SoundPost) return 0;
    ((void *(*)(void **, void *, uint32_t))(g_game_base + 0x00ECC3D8))(&at, e, 0xFFFFFFFF);      /* the sound object of his entity, one reference */
    if (!at) return 0;
    g_mute_not = 1;
    uint32_t r = (uint32_t)orig_SoundPost((uint64_t)v, (uint64_t)at, 0, 0, 0, 0, 0, 0);
    g_mute_not = 0;
    if (InterlockedDecrement((volatile LONG *)((uint8_t *)at + 8)) == 0) (*(void (***)(void *))at)[1](at);
    return r;
}
/* The game's sound memory is 20 MB (more only with bigmatch_audio), and what stays in it is gone for everything else: with every hero's voice left in it, no new line was heard after a dozen (12-27, 52 = no
 * memory, then 2 for each). So a bank goes again VC_REST after its last line, at once when more than VC_MOST are there; FUN_1420a1200(bank id, 0, 0) = Wwise's UnloadBank, as the game does it. */
#define VC_REST 6000                               /* the longest line is 4.6 s */
#define VC_MOST 6
static struct vc_bank { uint32_t bank; volatile LONG st; ULONGLONG used; } g_vcb[32];      /* st: 0 free, 1 loading, 2 there, ours, 3 could not be loaded, 4 there, the game's */
typedef int (*pfn_LoadBank)(uint32_t bank, void *done, void *cookie, int pool);
static pfn_LoadBank orig_LoadBank;
static struct vc_bank *vc_bank(uint32_t bank) { for (int i = 0; i < 32; i++) if (g_vcb[i].st && g_vcb[i].bank == bank) return &g_vcb[i]; return NULL; }
static void vc_loaded(uint32_t bank, const void *mem, int result, int pool, void *cookie) {      /* the sound engine's thread; 1 = loaded, 69 = was there */
    (void)mem; (void)pool; (void)cookie;
    struct vc_bank *b = vc_bank(bank);
    if (b) InterlockedCompareExchange(&b->st, result == 1 ? 2 : result == 69 ? 4 : 3, 1);
    if (result != 1 && result != 69) conlog("! voice: sound bank %u could not be loaded (%d)", bank, result);
}
static int vc_drop(struct vc_bank *b) {            /* 1 = it was ours and is gone */
    if (InterlockedCompareExchange(&b->st, 0, 2) != 2) return 0;
    ((void (*)(uint32_t, void *, void *))(g_game_base + 0x020A1200))(b->bank, NULL, NULL);
    return 1;
}
static int hook_LoadBank(uint32_t bank, void *done, void *cookie, int pool) {      /* the game wants one for a hero of the match: its own, not ours */
    while (!*(void *volatile *)&orig_LoadBank) YieldProcessor();
    struct vc_bank *b = done == (void *)vc_loaded ? NULL : vc_bank(bank);
    if (b && !vc_drop(b)) InterlockedCompareExchange(&b->st, 4, 1);
    return orig_LoadBank(bank, done, cookie, pool);
}
static int vc_oldest(ULONGLONG rest) {             /* the one that was quiet the longest goes, if it was for that long */
    struct vc_bank *o = NULL;
    for (int i = 0; i < 32; i++) if (g_vcb[i].st == 2 && (!o || g_vcb[i].used < o->used)) o = &g_vcb[i];
    return o && GetTickCount64() - o->used > rest && vc_drop(o);
}
static void vc_load(uint32_t bank) {               /* main thread */
    static const uint8_t e[] = { 0x4C, 0x8B, 0xDC, 0x48, 0x81, 0xEC, 0xD8, 0x00, 0x00, 0x00 };
    if (!orig_LoadBank && !(orig_LoadBank = (pfn_LoadBank)install_detour_to((void **)&orig_LoadBank, g_game_base + 0x020A1160, e, sizeof(e), (void *)hook_LoadBank, "LoadBank"))) return;
    struct vc_bank *b = vc_bank(bank);
    if (b && b->st == 1) return;                   /* on its way */
    for (int i = 0; i < 32 && !b; i++) if (!g_vcb[i].st || g_vcb[i].st >= 3) b = &g_vcb[i];
    if (!b) return;
    b->bank = bank; b->used = GetTickCount64(); InterlockedExchange(&b->st, 1);
    orig_LoadBank(bank, (void *)vc_loaded, NULL, -1);
}
static void vc_use(int cry) { struct vc_bank *b = cry >= 0 ? vc_bank(g_vc_lines[cry].bank) : NULL; if (b) b->used = GetTickCount64(); }
static void vc_tick(void) {                        /* main thread */
    static ULONGLONG next;
    ULONGLONG t = GetTickCount64();
    if (!orig_LoadBank || t < next) return;
    next = t + 250;
    int n = 0;
    for (int i = 0; i < 32; i++) n += g_vcb[i].st == 2;
    vc_oldest(n > VC_MOST ? 5000 : VC_REST);
}
static int api_after(int ms, fhu_after_fn fn, void *user);
static struct { char name[48]; uint32_t id; int tries; } g_vc_wait[16]; static int g_vc_waits;
static void vc_again(void *u) {                    /* its bank should be there by now: up to 3 seconds */
    int i = (int)(intptr_t)u;
    if (!mods_in_match()) return;
    int cry = vc_find(g_vc_wait[i].id);
    if (!vc_there(g_vc_wait[i].id)) {
        struct vc_bank *b = cry >= 0 ? vc_bank(g_vc_lines[cry].bank) : NULL;
        if (b && b->st == 3 && g_vc_wait[i].tries < 40) { while (vc_oldest(5000)) { } g_vc_wait[i].tries += 20; vc_load(b->bank); }      /* no memory: once more without the others */
        if (g_vc_wait[i].tries++ < 60) api_after(50, vc_again, u); else conlog("! voice: the bank of event %u does not come", g_vc_wait[i].id);
        return;
    }
    vc_use(cry);
    uint8_t *f = api_fighter(g_vc_wait[i].name);
    if (f) voice_post(f, g_vc_wait[i].id);
}
static void voice_say(const char *name, uint8_t *f, uint32_t id) {          /* on every PC */
    int cry = vc_find(id);
    vc_use(cry);
    if (cry < 0 || vc_there(id)) { voice_post(f, id); return; }
    int i = g_vc_waits++ % 16;
    snprintf(g_vc_wait[i].name, sizeof(g_vc_wait[i].name), "%s", name); g_vc_wait[i].id = id; g_vc_wait[i].tries = 0;
    vc_load(g_vc_lines[cry].bank);
    api_after(50, vc_again, (void *)(intptr_t)i);
}
static struct { uint32_t seq, id; char name[48]; int sent; } g_say[16];
static volatile LONG g_say_n;                      /* host: said so far; the link thread sends each three times */
static uint32_t g_said[32]; static int g_said_n;   /* a PC that joined: the last ones it played */
static struct { volatile LONG full; uint32_t seq, id; char name[48]; } g_say_rx[8];
static int api_voice_play(const char *name, uint32_t id) {
    uint8_t *f = fl_host(name) ? api_fighter(name) : NULL;
    if (!f || (vc_find(id) < 0 && !fl_voice(f, 0, id))) return 0;
    static uint32_t first;                         /* (not from 1 again when the host has started his game anew) */
    LONG n = g_say_n;
    if (!first) first = (uint32_t)GetTickCount64() | 1;
    g_say[n % 16].id = id; g_say[n % 16].seq = first + (uint32_t)n; snprintf(g_say[n % 16].name, 48, "%s", name); g_say[n % 16].sent = 0;
    InterlockedIncrement(&g_say_n);
    voice_say(name, f, id);                        /* (not heard = too far away to be heard on this PC: on another one he may be near) */
    return 1;
}
/* ---- this PC's input */
static volatile LONG g_in_block;
static void input_blocked(uint8_t *r) {            /* the record of a tick (names: emotes.c) */
    LONG b = g_in_block;
    if (b & FHU_INPUT_MOVE) { r[0xC] = r[0xD] = 0; r[0x1A] &= ~0x40; r[0x1C] &= ~0x90; r[0x1D] &= ~0x9A; r[0x1E] &= ~0x11; }
    if (b & FHU_INPUT_FIGHT) { r[0x19] = (uint8_t)((r[0x19] & 0x07) | 0x40) /* combat mode 1 = free, as in every record of somebody who isn't in guard mode; 0 made him take his guard up */; r[0x1A] &= 0x78; r[0x1B] &= ~0x38; r[0x1C] &= ~0x78; r[0x1D] &= ~0x27; r[0x1E] &= ~0x06; memset(r + 0xF, 0, 8); }
    if (b & FHU_INPUT_FEATS) { r[0x1B] &= ~0xC0; r[0x1C] = (uint8_t)((r[0x1C] & ~7) | 4); }
    if (b & FHU_INPUT_EMOTES) r[0x18] &= 0xF0;
}
/* developer: keys nobody pressed (fh_fighter press <mask> <ms>), to see what a block does: 1 the stick to the south, 2 a light attack from above, 4 feat 1, 16 bow, 64 the bomb: feat 2 and 4 */
static volatile LONG g_in_test; static ULONGLONG g_in_test_end; static int g_in_rec;
static void input_tested(uint8_t *r) {
    if (g_in_rec > 0) { char h[80]; for (int i = 0; i < 0x1f; i++) snprintf(h + i * 2, 3, "%02x", r[i]); g_in_rec--; conlog("~ input: record %s", h); }
    if (GetTickCount64() > g_in_test_end) { g_in_test = 0; return; }
    if (g_in_test & 1) r[0xD] = 0x81;
    if (g_in_test & 2) { r[0x1A] = (uint8_t)((r[0x1A] & ~7) | 4); r[0x1C] |= 0x40; }
    int feat = g_in_test & 4 ? 0 : g_in_test & 16 ? 1 : g_in_test & 64 ? 3 : -1;
    if (feat >= 0) { r[0x1C] = (uint8_t)((r[0x1C] & ~7) | feat); r[0x1B] = (uint8_t)((r[0x1B] & 0x3F) | 0x40); }
}
/* developer: the click while a feat is aimed (fh_fighter click): the game asks its InputAction FeatActivateFromTargetingLight (InputActionMap +0x558, the actor's +0x468) with FUN_141116a88 */
typedef uint8_t (*pfn_ActionOn)(void *action);
static pfn_ActionOn orig_ActionOn; static void *volatile g_click; static ULONGLONG g_click_end;
static uint8_t hook_ActionOn(void *action) { return g_click && action == g_click && GetTickCount64() < g_click_end ? 1 : orig_ActionOn(action); }
static int fl_click(void) {
    static const uint8_t c[] = { 0x48, 0x83, 0xEC, 0x28, 0x0F, 0xB7, 0x91, 0xB8, 0x00, 0x00, 0x00 };
    uint8_t *f = api_fighter(api_local_name()), *actor = f ? *(uint8_t **)(f + 0x668) : NULL, *map = rd_ok(actor, 0x470) ? *(uint8_t **)(actor + 0x468) : NULL;
    if (!orig_ActionOn) orig_ActionOn = (pfn_ActionOn)install_detour_to((void **)&orig_ActionOn, g_game_base + 0x01116A88, c, sizeof(c), (void *)hook_ActionOn, "InputActionOn");
    if (!orig_ActionOn || !rd_ok(map, 0x560)) return 0;
    g_click_end = GetTickCount64() + 120;
    g_click = *(void **)(map + 0x558);
    return g_click != NULL;
}
static int emote_hook(void);
static int api_input_block(int what) {
    if (what && (!mods_in_match() || !emote_hook())) return 0;
    if (InterlockedExchange(&g_in_block, what & 15) != (what & 15)) conlog("~ input: %s", what & 15 ? "a mod blocks some of the keys" : "all keys again");
    return 1;
}
/* ---- the end of a round (roundkeep.c hook_RoundDecide): written in the same step on every PC */
static int api_end_round(int team) {
    if (!orig_RoundDecide || g_link_role == 2 || team < 1 || team > 8 || !mods_in_match()) return 0;
    g_rk_win_at = sim_seen() + (lan_others() ? 700 : 0);
    MemoryBarrier();
    InterlockedExchange(&g_rk_win, team);
    conlog("~ round: team %d wins it (a mod)", team);
    return 1;
}
/* ---- an area of effect begins (a bomb goes off, a banner stands, a catapult's stone lands). FUN_141a1e984(manager, what): +0x30 its description (+0x20 the handle of its AreaOfEffectArchetype),
 * +0x20 the place, +0x60 the handle of whose it is; the archetype's +0x20 are its stages, one after the other: +0x3C what it does, +0x44 how long, +0x4C the radius */
typedef void (*pfn_Area)(uint8_t *mgr, uint8_t *w);
static pfn_Area orig_Area;
static void hook_Area(uint8_t *mgr, uint8_t *w) {
    if (g_fhu_want[FHU_EV_AREA] && rd_ok(w, 0x90)) {
        uint8_t *d = *(uint8_t **)(w + 0x30), *a = rd_ok(d, 0x28) ? handle_obj(*(void **)(d + 0x20)) : NULL, *by = fi_from_handle(w + 0x60);
        uint32_t t = sim_time();
        if (rd_ok(a, 0x160) && !fi_seen(1001, a, by, t)) {
            fhu_area o;
            memset(&o, 0, sizeof(o));
            fi_pair_put(o.who, &o.who_team, &o.who_kind, by);
            o.id = ((uint64_t (*)(void *))(g_game_base + 0x00769948))(a);
            memcpy(&o.x, w + 0x20, 12);
            uint8_t *st = *(uint8_t **)(a + 0x20);
            int n = *(int *)(a + 0x28) & 0x3fff;
            float at = 0, any = 0;                 /* its radius and moment: those of the stage that does something (1 kills, 2 hurts, 3 gives a modifier); what comes before is the time until then */
            char sg[200] = "";
            for (int i = 0, k = 0; i < n && i < 32; i++) {
                uint8_t *s = rd_ok(st, 8 * (size_t)n) ? ((uint8_t **)st)[i] : NULL;
                if (!rd_ok(s, 0x140)) break;
                int kind = *(int *)(s + 0x3C);
                float r = *(float *)(s + 0x4C), len = *(float *)(s + 0x44);
                if (k < 160) k += snprintf(sg + k, sizeof(sg) - k, " %d:%.1f m %.1f s", kind, r, len);
                if (r > any && r < 200) any = r;
                if (!o.radius && kind >= 1 && kind <= 3 && r > 0 && r < 200) { o.radius = r; o.delay = at; }
                if (len > 0 && len < 600) at += len;
            }
            if (!o.radius) o.radius = any;
            static volatile LONG logs;
            if (InterlockedIncrement(&logs) <= 200) conlog("~ fight: at %u an area %llx of %s at %.1f %.1f %.1f, radius %.1f, in %.1f s (stages%s)", t, (unsigned long long)o.id, o.who[0] ? o.who : "nobody", o.x, o.y, o.z, o.radius, o.delay, sg);
            fhu_post(FHU_EV_AREA, o.who_team, o.who_kind, 0, o.who, &o, sizeof(o));
        }
    }
    orig_Area(mgr, w);
}
/* ---- the map's own objects (props.c parts_step) */
static volatile LONG g_part_want;
static int api_map_objects(void) { if (!mods_in_match()) return 0; prop_hook(); g_part_want = 1; return g_part_at < 0 ? g_part_n : -1; }
static int api_map_object(int i, fhu_map_object *o) {
    if (!mods_in_match() || g_part_at >= 0 || i < 0 || i >= g_part_n || !o) return 0;
    const struct map_part *q = &g_part[i];
    memset(o, 0, sizeof(*o));
    snprintf(o->name, sizeof(o->name), "%s", q->name);
    memcpy(&o->x, q->m + 9, 12);
    o->heading = atan2f(q->m[3], q->m[4]) * 57.29578f;
    if (o->heading < 0) o->heading += 360;
    memcpy(o->min, q->box, 12); memcpy(o->max, q->box + 3, 12);
    if (q->in_list) {                              /* the name prop_add and disguise take: without the number of the copy */
        size_t n = strlen(o->name);
        snprintf(o->object, sizeof(o->object), "%s", o->name);
        while (n > 4 && o->object[n - 4] == '_' && isdigit((unsigned char)o->object[n - 1]) && isdigit((unsigned char)o->object[n - 2]) && isdigit((unsigned char)o->object[n - 3])) o->object[n -= 4] = 0;
        if (n > 4 && !strcmp(o->object + n - 4, "_GRP")) o->object[n - 4] = 0;
    }
    return 1;
}
/* ---- share: a piece of the host's memory that every PC has */
#define SH_MAX 16
static struct sh { char name[48]; uint8_t *mine; int len; uint8_t sent[FHU_LAN_MAX]; uint32_t seq; ULONGLONG at;      /* host: as sent last */
    uint8_t rx[FHU_LAN_MAX]; uint32_t rx_seq, had; } g_sh[SH_MAX];
static volatile LONG g_sh_n;
static SRWLOCK g_sh_lock = SRWLOCK_INIT;
static int api_share(const char *name, void *data, int len) {
    if (!name || !name[0] || strlen(name) >= 48 || strchr(name, '|') || !data || len < 1 || len > FHU_LAN_MAX || g_sh_n >= SH_MAX) return 0;
    for (LONG i = 0; i < g_sh_n; i++) if (!strcmp(g_sh[i].name, name)) return 0;
    struct sh *s = &g_sh[g_sh_n];
    memset(s, 0, sizeof(*s));
    snprintf(s->name, sizeof(s->name), "%s", name);
    s->mine = data; s->len = len;
    InterlockedIncrement(&g_sh_n);
    return 1;
}
static void sh_tick(void) {
    ULONGLONG now = GetTickCount64();
    for (LONG i = 0; i < g_sh_n; i++) {
        struct sh *s = &g_sh[i];
        if (g_link_role == 2) {
            int got = 0;
            AcquireSRWLockExclusive(&g_sh_lock);
            if (s->rx_seq != s->had) { got = 1; s->had = s->rx_seq; memcpy(s->sent, s->rx, (size_t)s->len); }
            ReleaseSRWLockExclusive(&g_sh_lock);
            if (!got) continue;
            memcpy(s->mine, s->sent, (size_t)s->len);
            fhu_post(FHU_EV_SHARE, 0, 0, 0, s->name, NULL, 0);
        } else if (g_link_role == 1) {
            int other = memcmp(s->sent, s->mine, (size_t)s->len) != 0;
            if (now - s->at < (ULONGLONG)(other ? 80 : 1000)) continue;      /* a change at once (12 a second at most), and all the time again: one may get lost */
            if (other) { memcpy(s->sent, s->mine, (size_t)s->len); s->seq++; }
            s->at = now;
            char m[1400];
            int k = snprintf(m, sizeof(m), "FHU1|SH|%s|%u|", s->name, s->seq);
            for (int b = 0; b < s->len; b++) k += snprintf(m + k, sizeof(m) - k, "%02x", s->sent[b]);
            link_send_all(m, k);
        }
    }
}
static void sh_recv(const char *t) {               /* <name>|<number>|<bytes> */
    const char *a = strchr(t, '|'), *b = a ? strchr(a + 1, '|') : NULL;
    if (!b) return;
    for (LONG i = 0; i < g_sh_n; i++) {
        struct sh *s = &g_sh[i];
        if (strlen(s->name) != (size_t)(a - t) || strncmp(s->name, t, (size_t)(a - t)) || strlen(b + 1) != (size_t)s->len * 2) continue;
        uint32_t seq = (uint32_t)strtoul(a + 1, NULL, 10) + 1;
        uint8_t d[FHU_LAN_MAX];
        for (int k = 0; k < s->len; k++) { unsigned v; if (sscanf(b + 1 + k * 2, "%2x", &v) != 1) return; d[k] = (uint8_t)v; }
        AcquireSRWLockExclusive(&g_sh_lock);
        if (seq != s->rx_seq) { memcpy(s->rx, d, (size_t)s->len); s->rx_seq = seq; }
        ReleaseSRWLockExclusive(&g_sh_lock);
    }
}
/* ---- after: later, once */
static struct { fhu_after_fn fn; void *user; ULONGLONG at; } g_aft[64];
static int api_after(int ms, fhu_after_fn fn, void *user) {
    for (int i = 0; fn && ms >= 0 && i < 64; i++) if (!g_aft[i].fn) { g_aft[i].user = user; g_aft[i].at = GetTickCount64() + (ULONGLONG)ms; g_aft[i].fn = fn; return 1; }
    return 0;
}
static void aft_call(void *p) { int i = (int)(intptr_t)p; fhu_after_fn fn = g_aft[i].fn; void *u = g_aft[i].user; g_aft[i].fn = NULL; fn(u); }
static void aft_tick(void) {
    ULONGLONG now = GetTickCount64();
    for (int i = 0; i < 64; i++) if (g_aft[i].fn && now >= g_aft[i].at) { const void *fn = (const void *)g_aft[i].fn; if (!fhx_guard_call(fn, "after", aft_call, (void *)(intptr_t)i)) g_aft[i].fn = NULL; }
}
/* ---- LAN: how he looks "FHU1|FTR|<place>|<number>|<1 hidden + 2 muted>|<object id>|<size, bits>|<name>", a change of his rules "FHU1|FTU|<place>|<number>|<from step>|<a sign for each rule: 0, 1 or ->|<name>": the last one
 * every second, one that is still to come in every message round */
static struct { volatile LONG full; char t[260]; } g_fl_rx[128];
static void fl_send(void) {                        /* link thread, host, every 150 ms */
    static int again; static ULONGLONG last;
    ULONGLONG now = GetTickCount64();
    uint32_t sim = sim_seen();
    char m[300], nm[48], r[RULE_N + 1];
    if (InterlockedExchange(&g_fl_say, 0)) again = 4;
    int all = now - last > 1000;
    if (all) last = now;
    for (LONG i = 0; (all || again > 0) && i < g_fl_n; i++) {
        const struct fl *l = &g_fl[i];
        uint32_t s;
        memcpy(&s, &l->size, 4);
        snprintf(nm, sizeof(nm), "%s", l->name);
        for (char *c = nm; *c; c++) if (*c == '|') *c = ' ';
        link_send_all(m, snprintf(m, sizeof(m), "FHU1|FTR|%ld|%u|%d|%llx|%x|%s", (long)i, l->ver, l->hidden | l->mute << 1, l->obj ? (unsigned long long)g_prop_table[l->obj - 1].id : 0, s, nm));
        for (int q = 0; q < FLR_N; q++) {
            const struct flr *u = &l->rule[q];
            uint32_t num = u->num, from = u->from;
            if (!num || (num != l->rules && from + 300 < sim)) continue;
            for (int k = 0; k < RULE_N; k++) r[k] = u->on[k] < 0 ? '-' : (char)('0' + u->on[k]);
            r[RULE_N] = 0;
            if (u->num == num) link_send_all(m, snprintf(m, sizeof(m), "FHU1|FTU|%ld|%u|%u|%s|%s", (long)i, num, from, r, nm));
        }
    }
    if (again > 0) again--;
    for (int i = 0; i < 16; i++) if (g_say[i].seq && g_say[i].sent < 3) {
        g_say[i].sent++;
        link_send_all(m, snprintf(m, sizeof(m), "FHU1|SAY|%u|%u|%s", g_say[i].seq, g_say[i].id, g_say[i].name));
    }
    for (int i = 0; i < 16; i++) if (g_jump[i].t && sim < g_jump[i].t + 100) jump_send(&g_jump[i]);
    LONG w = g_rk_win;
    if (w && sim_seen() < g_rk_win_at + 4000) link_send_all(m, snprintf(m, sizeof(m), "FHU1|WIN|%ld|%u", (long)w, g_rk_win_at));
}
static void fl_recv(const char *t) {               /* link thread, a PC that joined: "FTR|.." or "FTU|..", for the main thread */
    for (int i = 0; i < 128; i++) if (!g_fl_rx[i].full) { snprintf(g_fl_rx[i].t, sizeof(g_fl_rx[i].t), "%s", t); InterlockedExchange(&g_fl_rx[i].full, 1); return; }
}
static void say_recv(const char *t) {
    unsigned seq, id; int at = 0;
    if (sscanf(t, "%u|%u|%n", &seq, &id, &at) != 2 || !at) return;
    for (int i = 0; i < 32; i++) if (g_said[i] == seq) return;
    for (int i = 0; i < 8; i++) if (!g_say_rx[i].full) {
        g_said[g_said_n++ % 32] = seq;
        g_say_rx[i].seq = seq; g_say_rx[i].id = id; snprintf(g_say_rx[i].name, 48, "%s", t + at);
        InterlockedExchange(&g_say_rx[i].full, 1);
        return;
    }
}
static struct { volatile LONG full; char t[100]; } g_jump_rx[4];
static void jump_recv(const char *t) { for (int i = 0; i < 4; i++) if (!g_jump_rx[i].full) { snprintf(g_jump_rx[i].t, sizeof(g_jump_rx[i].t), "%s", t); InterlockedExchange(&g_jump_rx[i].full, 1); return; } }
static void jump_apply(const char *t) {
    unsigned seq, at; int x, y, k = 0;
    if (sscanf(t, "%u|%u|%d|%d|%n", &seq, &at, &x, &y, &k) != 4 || !k || g_jump[seq % 16].t == at) return;
    prop_hook();
    if (sim_seen() >= at) conlog("! jump: LAN: the host's message came late (%u, now %u)", at, sim_seen());
    jump_put(seq, at, t + k, x / 1000.0f, y / 1000.0f);
}
static void fl_flush(void) {                       /* what came and wasn't looked at yet */
    for (int i = 0; i < 128; i++) InterlockedExchange(&g_fl_rx[i].full, 0);
    for (int i = 0; i < 4; i++) InterlockedExchange(&g_jump_rx[i].full, 0);
    for (int i = 0; i < 8; i++) InterlockedExchange(&g_say_rx[i].full, 0);
}
static void win_recv(const char *t) { int team; unsigned at; if (sscanf(t, "%d|%u", &team, &at) == 2 && team >= 1 && team <= 8) { g_rk_win_at = at; MemoryBarrier(); InterlockedExchange(&g_rk_win, team); } }
static struct fl *fl_named(const char *nm) {       /* ('|' in a name came as a blank); he may not be here yet: his state comes again in a second */
    char o[48];
    for (LONG k = 0; k < g_fl_n; k++) {
        snprintf(o, sizeof(o), "%s", g_fl[k].name);
        for (char *c = o; *c; c++) if (*c == '|') *c = ' ';
        if (!strcmp(o, nm)) return &g_fl[k];
    }
    fhu_player p[FHU_PL_MAX];
    int n = api_players(p, FHU_PL_MAX);
    for (int k = 0; k < n && k < FHU_PL_MAX; k++) {
        snprintf(o, sizeof(o), "%s", p[k].name);
        for (char *c = o; *c; c++) if (*c == '|') *c = ' ';
        if (!strcmp(o, nm)) return fl_get(p[k].name, 1);
    }
    return NULL;
}
static void fl_apply(const char *t) {              /* main thread, a PC that joined */
    int i, hidden, at = 0; unsigned num, from, s; unsigned long long id; char r[RULE_N + 8]; struct fl *l = NULL;
    if (!strncmp(t, "FTU|", 4)) {
        if (sscanf(t + 4, "%d|%u|%u|%57[-01]|%n", &i, &num, &from, r, &at) != 4 || !at || strlen(r) != RULE_N || !num || !(l = fl_named(t + 4 + at)) || l->rule[num % FLR_N].num >= num) {
            if (!at || !l || !num || l->rule[num % FLR_N].num != num || l->rule[num % FLR_N].from != from) return;      /* the same number again: with one more rule in it, or nothing new */
        }
        int8_t on[RULE_N];
        for (int k = 0; k < RULE_N; k++) on[k] = r[k] == '-' ? -1 : (int8_t)(r[k] - '0');
        int other = l->rule[num % FLR_N].num != num;
        for (int k = 0; k < RULE_N && !other; k++) other = l->rule[num % FLR_N].on[k] != on[k];
        if (other) fl_rule_put(l, num, from, on);
        return;
    }
    if (sscanf(t + 4, "%d|%u|%d|%llx|%x|%n", &i, &num, &hidden, &id, &s, &at) != 5 || !at || !(l = fl_named(t + 4 + at)) || l->ver == num) return;
    l->hidden = hidden & 1; l->mute = hidden >> 1 & 1; memcpy(&l->size, &s, 4); l->obj = 0;
    for (int n = 0; id && n < PROP_N; n++) if (g_prop_table[n].id == id) { l->obj = n + 1; break; }
    l->ver = num;
}
static volatile LONG g_fl_over;                    /* hook_AllOut: the match is over, its entities go */
static void prop_hook(void);
static void fl_reset(void) { for (LONG i = 0; i < g_fl_n; i++) fl_drop(&g_fl[i]); ftune_back(); InterlockedExchange(&g_jumps, 0); for (int i = 0; i < 16; i++) { g_jump[i].t = 0; g_jump[i].f = NULL; } InterlockedExchange(&g_mute_n, 0); fl_forget(); InterlockedExchange(&g_in_block, 0); InterlockedExchange(&g_rk_win, 0); g_part_want = 0; for (int i = 0; i < OL_MAX; i++) { g_ol[i].on = NULL; g_ol[i].until = 0; g_olp[i].n = 0; } g_olp_any = 0; }
static void fl_tick(void) {                        /* main thread, every frame */
    vc_tick();
    aft_tick();
    sh_tick();
    if (InterlockedExchange(&g_fl_over, 0)) fl_reset();
    if (!mods_in_match()) return;
    if (g_part_want && g_part_at >= 0) parts_step();
    if (g_link_role == 2) {
        for (int i = 0; i < 128; i++) if (g_fl_rx[i].full) { fl_apply(g_fl_rx[i].t); InterlockedExchange(&g_fl_rx[i].full, 0); }
        for (int i = 0; i < 4; i++) if (g_jump_rx[i].full) { jump_apply(g_jump_rx[i].t); InterlockedExchange(&g_jump_rx[i].full, 0); }
        for (int i = 0; i < 8; i++) if (g_say_rx[i].full) { uint8_t *f = api_fighter(g_say_rx[i].name); if (f) voice_say(g_say_rx[i].name, f, g_say_rx[i].id); InterlockedExchange(&g_say_rx[i].full, 0); }
    }
    static uint8_t *part[96];
    LONG mutes = 0;
    ftune_tick();
    for (LONG i = 0; i < g_fl_n; i++) {
        struct fl *l = &g_fl[i];
        uint8_t *f = api_fighter(l->name), *e = f ? fl_entity(f) : NULL;
        l->f = f;
        int hide = l->hidden || l->obj, np = e && (hide || l->shown || l->mute) ? fl_parts(e, part, 0, 96, 0) : 0;
        if (np && (hide || l->shown)) { fl_seen(part, np, !hide); l->shown = hide; }
        for (int k = 0; l->mute && k < np && mutes < MUTE_MAX; k++) g_mute[mutes++] = part[k];
        if (l->obj || l->p.id) { if (l->p.ent && l->p.id != (l->obj ? g_prop_table[l->obj - 1].id : 0)) ol_lost(l->p.ent); fl_object(l, e); }
    }
    InterlockedExchange(&g_mute_n, mutes);
    ol_tick();
}
/* fh_fighter (developer): rule <who> <rule> 1|0|-1; hide <who> 1|0; look <who> <object>|0 [size]; line <who> <object number>; voices <who> [play <n> | all]; block <mask>; press <mask> <ms>; objects [part]; win <team> */
static void AkVoiceEnd(uint32_t type, uint8_t *info) {       /* Wwise: 8 = the length is known, 1 = over */
    if (type == 8 && rd_ok(info, 0x40)) conlog("~ voice: event %u, %.0f ms", *(uint32_t *)(info + 0x14), *(float *)(info + 0x30));      /* (+0x24, +0x28: which sound it chose) */
}
static uint32_t g_vm_id[400]; static volatile LONG g_vm_n, g_vm_at; static char g_vm_who[48]; static int g_vm_wait;
static void vm_next(void *u) {                     /* measure his lines, one after the other */
    (void)u;
    uint8_t *f = api_fighter(g_vm_who), *e = f ? fl_entity(f) : NULL;
    if (!e || g_vm_at >= g_vm_n) { conlog("~ voice: measured %ld", (long)g_vm_at); return; }
    void *at = NULL;
    uint32_t id = g_vm_id[g_vm_at];
    int cry = vc_find(id);
    if (cry >= 0 && !vc_there(id) && g_vm_wait < 60) {         /* its bank first */
        if (!g_vm_wait++) ((int (*)(uint32_t, void *, void *, int))(g_game_base + 0x020A1160))(g_vc_lines[cry].bank, (void *)vc_loaded, NULL, -1);
        api_after(50, vm_next, NULL);
        return;
    }
    g_vm_at++; g_vm_wait = 0;
    ((void *(*)(void **, void *, uint32_t))(g_game_base + 0x00ECC3D8))(&at, e, 0xFFFFFFFF);
    uint32_t r = at ? orig_AkPostEvent(id, (uint64_t)at, 9, (void *)AkVoiceEnd, NULL, NULL, 0) : 0;
    if (!r) conlog("! voice: event %u does not play", id);
    api_after(120, vm_next, NULL);
}
static void fighter_command(void *console, const char *a) {
    char w[4][64] = { "", "", "", "" }, m[200], b[300];
    fhu_player p[FHU_PL_MAX];
    int np = mods_in_match() ? api_players(p, FHU_PL_MAX) : 0;
    if (np > FHU_PL_MAX) np = FHU_PL_MAX;
    int n = sscanf(fi_names_whole(a, b, sizeof(b), p, np), "%63s %63s %63s %63s", w[0], w[1], w[2], w[3]), ok = 0;
    const char *who = n > 1 && np ? fi_name_like(w[1], p, np) : NULL;
    if (!strcmp(w[0], "rule") && n == 4 && who) ok = api_fighter_rule(who, w[2], atoi(w[3]));
    else if (!strcmp(w[0], "hide") && n == 3 && who) ok = api_hide_fighter(who, atoi(w[2]));
    else if (!strcmp(w[0], "look") && n >= 3 && who) ok = api_disguise(who, strcmp(w[2], "0") ? w[2] : NULL, n > 3 ? (float)atof(w[3]) : 1);
    else if (!strcmp(w[0], "line") && n >= 3) ok = api_outline(atoi(w[1]) ? NULL : who, atoi(w[1]), (uint32_t)strtoul(w[2], NULL, 16), n > 3 ? atoi(w[3]) : 5000);
    else if (!strcmp(w[0], "mute") && n == 1) { snprintf(m, sizeof(m), "fh_fighter mute: %ld entities, %ld + %ld sounds not played so far", (long)g_mute_n, (long)g_mute_hits[0], (long)g_mute_hits[1]); console_print(console, m); return; }
    else if (!strcmp(w[0], "click")) ok = fl_click();
    else if (!strcmp(w[0], "at") && who) {         /* where his object is drawn, and he himself */
        struct fl *l = fl_get(who, 0);
        uint8_t *e = fl_entity(api_fighter(who));
        const float *m4 = e ? (const float *)(e + 0x20) : NULL;
        if (!l || !m4 || !l->set) snprintf(m, sizeof(m), "fh_fighter at: %s has no object", who);
        else snprintf(m, sizeof(m), "fh_fighter at: object %.4f %.4f %.4f %.2f, he %.4f %.4f %.4f, in the fight %.4f %.4f %.4f", l->at[0], l->at[1], l->at[2], l->at[3], m4[12], m4[13], m4[14], l->was[0], l->was[1], l->was[2]);
        console_print(console, m);
        return;
    }
    else if (!strcmp(w[0], "block") && n == 2) ok = api_input_block(atoi(w[1]));
    else if (!strcmp(w[0], "press") && n == 3) { ok = emote_hook(); g_in_test_end = GetTickCount64() + (ULONGLONG)atoi(w[2]); g_in_rec = 2; g_in_test = atoi(w[1]) | 8; }
    else if (!strcmp(w[0], "event") && who) { void *at = NULL; uint8_t *e = fl_entity(api_fighter(who)); if (e) ((void *(*)(void **, void *, uint32_t))(g_game_base + 0x00ECC3D8))(&at, e, 0xFFFFFFFF); ok = at && orig_AkPostEvent((uint32_t)strtoul(w[2], NULL, 10), (uint64_t)at, 9, (void *)AkVoiceEnd, NULL, NULL, 0); }
    else if (!strcmp(w[0], "mute") && who) ok = api_mute_fighter(who, atoi(w[2]));
    else if (!strcmp(w[0], "health") && who) ok = api_max_health(who, (float)atof(w[2]));
    else if (!strcmp(w[0], "jump") && who) { float d[2] = { (float)atof(w[2]), (float)atof(w[3]) }; if (g_jump_log < 40) g_jump_log = 40; ok = api_jump(who, d); }
    else if (!strcmp(w[0], "steps") && n == 2) { g_jump_log = atoi(w[1]); ok = 1; }          /* dev */
    else if (!strcmp(w[0], "kill") && who) ok = api_kill(who);
    else if (!strcmp(w[0], "win") && n == 2) ok = api_end_round(atoi(w[1]));
    else if (!strcmp(w[0], "voices") && who) {
        static fhu_voice v[400];
        int k = api_voice_lines(who, v, 400);
        if (k > 400) k = 400;
        if (!strcmp(w[2], "cry")) ok = n == 4 && atoi(w[3]) >= 0 && atoi(w[3]) < VC_N && api_voice_play(who, g_vc_lines[atoi(w[3])].event);
        else if (!strcmp(w[2], "cries") && orig_AkPostEvent) { g_vm_at = 0; for (g_vm_n = 0; g_vm_n < VC_N && g_vm_n < 400; g_vm_n++) g_vm_id[g_vm_n] = g_vc_lines[g_vm_n].event; snprintf(g_vm_who, 48, "%s", who); vm_next(NULL); ok = 1; }
        else if (!strcmp(w[2], "play")) ok = atoi(w[3]) < k && api_voice_play(who, v[atoi(w[3])].id);
        else {
            for (int i = 0; i < k; i++) conlog("  voice %d: %u kind %d words %d %s", i, v[i].id, v[i].kind, v[i].words, v[i].name);
            snprintf(m, sizeof(m), "fh_fighter: %s has %d voice lines (in the log)", who, k); console_print(console, m);
            if (!strcmp(w[2], "all") && orig_AkPostEvent) { g_vm_n = g_vm_at = 0; for (int i = 0; i < k && g_vm_n < 256; i++) if (v[i].words) g_vm_id[g_vm_n++] = v[i].id; snprintf(g_vm_who, 48, "%s", who); vm_next(NULL); }
            return;
        }
    } else if (!strcmp(w[0], "objects")) {
        int k = api_map_objects(), can = 0; fhu_map_object o;
        for (int i = 0; i < k; i++) if (api_map_object(i, &o) && o.object[0]) { can++; if (n > 1 && flow_has(o.name, w[1])) conlog("  object %s at %.1f %.1f %.1f, %.1f x %.1f x %.1f", o.object, o.x, o.y, o.z, o.max[0] - o.min[0], o.max[1] - o.min[1], o.max[2] - o.min[2]); }
        snprintf(m, sizeof(m), "fh_fighter: the map has %d objects, %d of them can be placed", k, can); console_print(console, m);
        return;
    } else { console_print(console, "fh_fighter rule <who> <rule> <v> | hide <who> 1 | look <who> <object> [size] | voices <who> [play <n>]"); return; }
    console_print(console, ok ? "fh_fighter: done" : "fh_fighter: not possible now");
}
static void fighters_install(uint8_t *base) {
    static const uint8_t can[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20 }, area[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x18 };
    for (int i = 0; i < RULE_N; i++) { g_rule_hash[i] = flow_hash(g_rule_names[i]); if (!strcmp(g_rule_names[i], "AllowHold")) g_hold_rule = i; }
    orig_Can = (pfn_Can)install_detour_to((void **)&orig_Can, base + 0x01501B4C, can, sizeof(can), (void *)hook_Can, "FighterCan");
    orig_Area = (pfn_Area)install_detour_to((void **)&orig_Area, base + 0x01A1E984, area, sizeof(area), (void *)hook_Area, "AreaBegins");
}
