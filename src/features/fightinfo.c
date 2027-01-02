/* fightinfo.c (2026-12-19): what happens in the fight, for the modding API (version 8). Included by version_proxy.c before its
 * hook table. Found in the game's code (research/findings/fight_info.md):
 *
 * Scoring events. FUN_1412c2428(event, manager, sender) posts every one of them (message class 0x41cc9610, 0x221c bytes):
 *   +0x2215 u32 ScoringType_* (1 ActorDeath, 5 ActorKill, 6 ActorKillAssist, 8 ActorExecution, 10 ActorPointCapture, 0x1f damage ...)
 *   +0x21cd handle of the fighter it is about (the dead one for ActorDeath, the killer for ActorKill)
 *   +0x21c5 handle of the other one (the killer for ActorDeath; none = fell, burned ...; the game already looks up who pushed)
 * Feats. FUN_141625820(list, time, fighter, FeatDescriptor, FeatAction_*) tells the game's parts what a feat does (2 = activated).
 * Fighter state. layout = *(f+0x998), this tick's storage = *(f+0xa28); the part at offset-table entry N:
 *   0x38 health, 0x3c stamina (the same struct: +0x10 now, +0x14 max, +0x18 min, +0x1c max with changes; all x100),
 *   0x6c score (Deaths[4], Kills[4] +0x54, KillStreak +0x80), 0x34 the four feats (0x1e0 each, descriptor at +0x1a0).
 * Place: f+0x40 x y z, f+0x50 the rotation quaternion (x y z w), z = up. Scoring kind f+0x52c8: 1 hero, 2 soldier, 3 captain.
 * A rollback replays a tick and posts again: an event already posted for the same fighters and time is dropped. */

#include <math.h>

#define FI_FIGHTER_VT 0x033E18A0

static uint8_t *fi_part(uint8_t *f, uint32_t entry) {
    uint8_t *lay = *(uint8_t **)(f + 0x998), *st = *(uint8_t **)(f + 0xa28);
    if (!rd_ok(lay, 0x80) || !st) return NULL;
    uint32_t i = *(uint32_t *)(lay + entry);
    if (i >= (*(uint32_t *)(lay + 0x10) & 0x3fff)) return NULL;
    uint8_t *rec = *(uint8_t **)(lay + 8) + (uint64_t)i * 0xc0 + 0x84;
    if (!rd_ok(rec, 4)) return NULL;
    uint8_t *p = st + *(uint32_t *)rec;
    return rd_ok(p, 0x98) ? p : NULL;
}
static int fi_is_fighter(uint8_t *f) {           /* a hero, captain or soldier of the fight */
    return rd_ok(f, 0x5300) && *(uint8_t **)f == g_game_base + FI_FIGHTER_VT;
}
static int fi_kind(uint8_t *f) {                 /* 1 player, 2 bot, 3 soldier / captain / other */
    int t = *(int *)(f + 0x798);
    return t == 5 ? 1 : t == 1 ? 2 : 3;
}
static uint8_t *fi_from_handle(const uint8_t *p) {   /* the scoring event's fighter handles (unaligned) */
    uint8_t *h;
    memcpy(&h, p, 8);
    if (!rd_ok(h, 0x18) || !(*(uint32_t *)(h + 0x10) & 0x100000)) return NULL;
    uint8_t *f = *(uint8_t **)(h + 8);
    return fi_is_fighter(f) ? f : NULL;
}

/* a localized string by its id (FUN_140faceec), "" = none */
static void loc_text(uint32_t id, char *out, size_t n) {
    out[0] = 0;
    uint8_t *s = NULL;
    if (!id || id == 0xFFFFFFFF) return;
    ((void (*)(uint8_t **, uint32_t))(g_game_base + 0x00FACEEC))(&s, id);
    if (rd_ok(s, 0x10) && *(uint32_t *)s > 0 && *(uint32_t *)s < 4000 && rd_ok(s, 0xc + *(uint32_t *)s))
        snprintf(out, n, "%.*s", (int)*(uint32_t *)s, (const char *)s + 0xc);
    if (s) ((void (*)(uint8_t **, uint8_t **, void *, void *))(g_game_base + 0x002FF2CC))(
        &s, &s, g_game_base + 0x042BBC76, g_game_base + 0x042BBC77);
}

/* the same event again (a rollback's replay)? */
#define FI_HIT 2000
static int fi_seen(int type, const void *a, const void *b, uint32_t t) {
    static struct seen { int type; const void *a, *b; uint32_t t; } ring[2][64];
    static int ats[2];
    struct seen *s = ring[type == FI_HIT];           /* hits are many: they don't push the others out */
    static SRWLOCK lk = SRWLOCK_INIT;
    int hit = 0;
    AcquireSRWLockExclusive(&lk);
    int at = ats[type == FI_HIT];
    for (int i = 0; i < 64 && !hit; i++) hit = s[i].type == type && s[i].a == a && s[i].b == b && s[i].t == t && type;
    if (!hit) { s[at].type = type; s[at].a = a; s[at].b = b; s[at].t = t; ats[type == FI_HIT] = (at + 1) % 64; }
    ReleaseSRWLockExclusive(&lk);
    return hit;
}

static void fi_pair_put(char *name, int32_t *team, int32_t *kind, uint8_t *f) {
    if (!f) { name[0] = 0; *team = 0; *kind = 0; return; }
    struct fighter_who w;
    fighter_who_get(f, &w);
    snprintf(name, 48, "%s", w.name1 ? w.name1 : "");
    *team = w.team;
    *kind = fi_kind(f);
}

static void fhu_post(int type, int a, int b, int c, const char *s, const void *data, int len);
static volatile LONG g_fhu_want[FHU_EV_COUNT];    /* fhu_core.inc.c */
static volatile LONG g_fi_logs;

typedef void (*pfn_ScorePost)(uint8_t *ev, void *mgr, void *sender);
static pfn_ScorePost orig_ScorePost;
static void hook_ScorePost(uint8_t *ev, void *mgr, void *sender) {
    uint32_t type = *(uint32_t *)(ev + 0x2215);
    if (type >= 1 && type <= 0x1f) {
        uint8_t *a = fi_from_handle(ev + 0x21cd), *b = fi_from_handle(ev + 0x21c5);
        uint32_t t = sim_time();
        if (a && !fi_seen((int)type, a, b, t)) {
            fhu_pair p;
            if (type == 1) {                     /* a death: who = the killer */
                fi_pair_put(p.who, &p.who_team, &p.who_kind, b == a ? NULL : b);
                fi_pair_put(p.other, &p.other_team, &p.other_kind, a);
                if (p.other_kind != 3) {
                    struct fighter_who w = { p.other_team, p.other, NULL };
                    fhu_hero_event(FHU_EV_DEATH, p.other_kind, &w, t, a);
                }
                fhu_post(p.other_kind == 3 ? FHU_EV_SOLDIER_DEATH : FHU_EV_KILL, p.who_team, p.who_kind, p.other_kind, p.who, &p, sizeof(p));
                if (p.other_kind != 3 && InterlockedIncrement(&g_fi_logs) <= 40)
                    conlog("~ fight: at %u %s was killed by %s", t, p.other, p.who[0] ? p.who : p.who_kind ? "a soldier" : "nobody (a fall, fire ...)");
            } else if (type != 5 && g_fhu_want[FHU_EV_SCORE]) {
                fi_pair_put(p.who, &p.who_team, &p.who_kind, a);
                fi_pair_put(p.other, &p.other_team, &p.other_kind, b);
                fhu_post(FHU_EV_SCORE, p.who_team, p.who_kind, (int)type, p.who, &p, sizeof(p));
            }
        }
    }
    orig_ScorePost(ev, mgr, sender);
}

/* the feat's name is looked up on the main thread just before the event is delivered (fi_before_deliver) */
static void fi_feat_fill(fhu_feat *o, uint8_t *desc) {
    memset(o, 0, sizeof(*o));
    if (!rd_ok(desc, 0x460)) return;
    o->id = ((uint64_t (*)(void *))(g_game_base + 0x00769948))(desc);
    o->text_id = *(uint32_t *)(desc + 0x2d8);    /* UIData +0x250, DisplayName +0x88 */
    o->cooldown = *(float *)(desc + 0x74);
}
static uint8_t *fi_feat_at(uint8_t *f, int slot) {
    uint8_t *p = fi_part(f, 0x34);
    if (!p || slot < 0 || slot > 3 || !rd_ok(p + slot * 0x1e0 + 0x1a0, 8)) return NULL;
    uint8_t *d = *(uint8_t **)(p + slot * 0x1e0 + 0x1a0);
    return rd_ok(d, 0x460) ? d : NULL;
}
/* whom it was used on: the feat's part +0 (a handle), set in the same tick as the use (+0x1B0 = that time), for some feats just after the
 * notification: so it is read here, when the event is delivered. The fighter and the time wait in the event's target field. */
struct fi_feat_wait { uint8_t *f; uint32_t t; };
static void fi_feat_target(fhu_feat *o) {
    struct fi_feat_wait w;
    memcpy(&w, o->target, sizeof(w));
    memset(o->target, 0, sizeof(o->target));
    uint8_t *p = o->slot && fi_is_fighter(w.f) ? fi_part(w.f, 0x34) : NULL;
    if (!p || !rd_ok(p + (o->slot - 1) * 0x1e0, 0x1b8)) return;
    p += (o->slot - 1) * 0x1e0;
    uint8_t *g = *(uint32_t *)(p + 0x1b0) == w.t ? fi_from_handle(p) : NULL;
    if (g && g != w.f) fi_pair_put(o->target, &o->target_team, &o->target_kind, g);
}
/* every contact: FUN_141527030(whom it reached, attack info, result, ..): attack info +0x98 = the attacker's handle; result: the health change = (+0x1F98) - (+0x1F94) - (+0x1F9C),
 * +0x1FC8 AgentAbilityResultCategory (0 none, 1 hit, 2 block, 3 miss), +0x1FCC ActorDefenseCategory (0 none, 1 regular, 2 deflect, 3 super, 4 parry, 5 hyper, 6 evade, 7 bad block) */
typedef void (*pfn_AbilityDone)(uint8_t *f, uint8_t *info, uint8_t *res, uint32_t a, uint32_t b);
static pfn_AbilityDone orig_AbilityDone;
static uint64_t fhu_fighter_move(uint8_t *f);
static void fxl_parry(void);                      /* fxlog.c */
static void hook_AbilityDone(uint8_t *f, uint8_t *info, uint8_t *res, uint32_t a, uint32_t b) {
    int cat = *(int *)(res + 0x1FC8), def = *(int *)(res + 0x1FCC);
    if (def == 4) fxl_parry();
    if (g_fhu_want[FHU_EV_HIT] && cat && fi_is_fighter(f)) {
        uint8_t *by = fi_from_handle(info + 0x98);
        uint32_t t = sim_time();
        if (!fi_seen(FI_HIT, f, by, t)) {
            fhu_hit h;
            memset(&h, 0, sizeof(h));
            fi_pair_put(h.who, &h.who_team, &h.who_kind, by == f ? NULL : by);
            fi_pair_put(h.other, &h.other_team, &h.other_kind, f);
            h.result = def == 4 ? FHU_HIT_PARRY : def == 2 ? FHU_HIT_DEFLECT : def == 6 ? FHU_HIT_DODGE : cat == 1 ? FHU_HIT_HIT : cat == 3 ? FHU_HIT_MISSED : def == 3 ? FHU_HIT_SUPERIOR : FHU_HIT_BLOCK;
            float d = *(float *)(res + 0x1F98) - *(float *)(res + 0x1F94) - *(float *)(res + 0x1F9C);
            h.damage = d < 0 && d > -100000.0f ? -d : 0;
            h.move = by && by != f ? fhu_fighter_move(by) : 0;
            fhu_post(FHU_EV_HIT, h.who_team, h.who_kind, h.result, h.who, &h, sizeof(h));
        }
    }
    orig_AbilityDone(f, info, res, a, b);
}
typedef uint8_t (*pfn_FeatNotify)(void *list, uint32_t t, uint8_t *f, uint8_t *feat, uint32_t action);
static pfn_FeatNotify orig_FeatNotify;
static uint8_t hook_FeatNotify(void *list, uint32_t t, uint8_t *f, uint8_t *feat, uint32_t action) {
    static volatile LONG uses;
    if (action == 2 && fi_is_fighter(f) && rd_ok(feat, 0x460) && !fi_seen(1000, f, feat, t)) {
        fhu_feat o;
        fi_feat_fill(&o, feat);
        for (int i = 0; i < 4 && !o.slot; i++) if (fi_feat_at(f, i) == feat) o.slot = i + 1;
        struct fi_feat_wait wait = { f, t };
        memcpy(o.target, &wait, sizeof(wait));
        struct fighter_who w;
        fighter_who_get(f, &w);
        fhu_post(FHU_EV_FEAT, w.team, fi_kind(f), o.slot, w.name1 ? w.name1 : "", &o, sizeof(o));
        if (InterlockedIncrement(&uses) <= 500)
            conlog("~ fight: at %u %s used feat %d (%llx)", t, w.name1 ? w.name1 : "?", o.slot, (unsigned long long)o.id);
    }
    if (action >= 11 && action <= 19 && fi_is_fighter(f) && rd_ok(feat, 0x460) && !fi_seen(1000, f, feat, t)) {   /* the game said no */
        static volatile LONG logs;
        struct fighter_who w;
        fighter_who_get(f, &w);
        static const char *const why[] = { "it is passive or its own condition isn't met (Second Wind: health is full)", "it is active already", "cooldown", "its conditions", "unlock level not reached",
                                           "no charges left", "no valid target", "not now (fight state)", "fake alive" };
        if (InterlockedIncrement(&logs) <= 500)
            conlog("~ fight: at %u %s's feat %llx was refused: %s", t, w.name1 ? w.name1 : "?",
                   (unsigned long long)((uint64_t (*)(void *))(g_game_base + 0x00769948))(feat), why[action - 11]);
    }
    return orig_FeatNotify(list, t, f, feat, action);
}

/* ---- health and stamina changes by mods: like the modifier changes (mods_schedule), about 1 s ahead and at the same tick on
 * every PC (and in every replay). The host decides; LAN message FHU1|HP|<time>|<order>|<1 health, 2 stamina, 3 teleport a bot>|<who>|
 * <amount x100>|<x>|<y>|<z> (cm)|<name>. */
#define FIH_MAX 64
struct fi_hp { uint32_t t; int seq, what, amount, cm[3]; struct fhmod m; };
static struct fi_hp g_fih[FIH_MAX];              /* a ring: the last 64 changes of this match */
static volatile LONG g_fih_n;
static void link_send_all(const char *msg, int len);

static void fi_hp_reset(void) { g_fih_n = 0; g_fi_logs = 0; }
static void prop_hook(void);
static void fi_hp_put(const struct fi_hp *h) {
    if (h->what == 5) prop_hook();               /* hook_SimTime does it (props.c) */
    g_fih[g_fih_n % FIH_MAX] = *h;
    MemoryBarrier();
    g_fih_n++;
}
static void fi_hp_send(const struct fi_hp *h) {
    char b[200], nm[32];
    snprintf(nm, sizeof(nm), "%s", h->m.target);
    for (char *c = nm; *c; c++) if (*c == '|') *c = ' ';
    int k = snprintf(b, sizeof(b), "FHU1|HP|%u|%d|%d|%d|%d|%d|%d|%d|%s", h->t, h->seq, h->what, h->m.who, h->amount, h->cm[0], h->cm[1], h->cm[2], nm);
    link_send_all(b, k);
}
static void fi_hp_resend(void) {                 /* the link thread, until the change's time */
    LONG n = g_fih_n;
    uint32_t now = sim_seen();
    for (LONG i = n > FIH_MAX ? n - FIH_MAX : 0; i < n; i++) if (g_fih[i % FIH_MAX].t > now) fi_hp_send(&g_fih[i % FIH_MAX]);
}
static int fi_hp_schedule(const struct fhmod *m, int what, float amount, const float *xyz) {
    struct fi_hp h;
    memset(&h, 0, sizeof(h));
    h.m = *m;
    h.what = what;
    h.amount = (int)(amount * 100.0f);
    for (int i = 0; xyz && i < 3; i++) h.cm[i] = (int)(xyz[i] * 100.0f);
    if ((!h.amount && !xyz) || !mods_in_match()) return 0;
    LONG n = g_fih_n;
    if (n >= FIH_MAX && g_fih[n % FIH_MAX].t + 2000 > sim_seen()) return 0;   /* more than 64 within about a second */
    h.t = (sim_seen() + 1000 + 99) / 100 * 100;
    h.seq = (int)n;
    fi_hp_put(&h);
    if (g_link_role == 1) fi_hp_send(&h);
    return 1;
}
static void fi_hp_recv(const char *t) {          /* a PC that joined: after "HP|" */
    struct fi_hp h;
    memset(&h, 0, sizeof(h));
    int used = 0;
    if (g_link_role != 2 || sscanf(t, "%u|%d|%d|%d|%d|%d|%d|%d|%n", &h.t, &h.seq, &h.what, &h.m.who, &h.amount, &h.cm[0], &h.cm[1], &h.cm[2], &used) < 8 || !used) return;
    if (h.what < 1 || h.what > 6 || h.m.who < 0 || h.m.who > FHM_WHO_MAX) return;
    snprintf(h.m.target, sizeof(h.m.target), "%s", t + used);
    LONG n = g_fih_n;
    for (LONG i = n > FIH_MAX ? n - FIH_MAX : 0; i < n; i++) if (g_fih[i % FIH_MAX].t == h.t && g_fih[i % FIH_MAX].seq == h.seq) return;
    uint32_t now = sim_seen();
    if (!now || h.t > now + 10000) return;       /* not in the match yet, or from an older match */
    if (h.t <= now) { conlog("! fight: the host's health change came too late (for %u, this PC is at %u): this PC may go out of sync", h.t, now); return; }
    fi_hp_put(&h);
}
/* the start row (SpawnPoint) of a team, chosen like FUN_141905714 does it: the map's list (DAT_14436a4a0 +0x48, count +0x50), FUN_14170cc58
 * (row, team, 0) = a start row of this team, FUN_14170db68(row, number) = open for this number, +0x190 1 = not for heroes */
static void *fi_start_row(uint8_t *f, int team) {
    uint8_t *m = *(uint8_t **)(g_game_base + 0x0436A4A0);
    uint32_t n = rd_ok(m, 0x58) ? *(uint32_t *)(m + 0x50) & 0x3fff : 0;
    uint8_t **list = n ? *(uint8_t ***)(m + 0x48) : NULL;
    if (!n || !rd_ok(list, 8 * n)) return NULL;
    uint32_t i = ((uint32_t (*)(void *))(g_game_base + 0x014D3CBC))(f);
    if (i > 1000) i = 0; else if (i >= 200) i -= 200; else if (i >= 100) i -= 100;
    for (uint32_t k = 0; k < n; k++)
        if (list[k] && *(int *)(list[k] + 0x190) != 1 && ((char (*)(void *, int, int))(g_game_base + 0x0170CC58))(list[k], team, 0)
            && ((char (*)(void *, uint32_t))(g_game_base + 0x0170DB68))(list[k], i)) return list[k];
    return NULL;
}
/* the soldiers and officers of the match (any mode's, and those of soldier_add), from their updates: they have no name to ask for */
#define SOL_MAX 256
static struct { uint8_t *f; volatile LONG t; LONG team; } g_sol[SOL_MAX];
static volatile LONG g_sol_want;                  /* 1 once a mod or command asked for them */
static void sol_seen(uint8_t *f, uint32_t now) {
    static SRWLOCK lk = SRWLOCK_INIT;
    if (!f || *(uint8_t **)f != g_game_base + FI_FIGHTER_VT || fi_kind(f) != 3) return;     /* (every tick: no rd_ok) */
    for (int i = 0; i < SOL_MAX; i++) if (g_sol[i].f == f) { g_sol[i].t = (LONG)now; return; }
    struct fighter_who w;
    fighter_who_get(f, &w);
    AcquireSRWLockExclusive(&lk);
    for (int i = 0; i < SOL_MAX; i++) if (!g_sol[i].f || (LONG)now - g_sol[i].t > 5000 || (LONG)now < g_sol[i].t - 60000) { g_sol[i].team = w.team; g_sol[i].t = (LONG)now; g_sol[i].f = f; break; }
    ReleaseSRWLockExclusive(&lk);
}
static int sol_alive(uint8_t *f) { uint8_t *hp = fi_is_fighter(f) ? fi_part(f, 0x38) : NULL; return hp && *(int *)(hp + 0x10) > *(int *)(hp + 0x18); }
/* those of a team that are alive, 0 = any team: fills up to max, returns how many there are */
static int sol_list(int team, uint8_t **out, int max) {
    int n = 0;
    LONG now = g_sim_max;
    g_sol_want = 1;
    if (!mods_in_match()) return 0;
    for (int i = 0; i < SOL_MAX; i++) {
        if (!g_sol[i].f || now - g_sol[i].t > 1000 || now < g_sol[i].t - 60000 || (team && g_sol[i].team != team) || !sol_alive(g_sol[i].f)) continue;
        if (n < max) out[n] = g_sol[i].f;
        n++;
    }
    return n;
}
/* every fighter's update, each tick (hook_ModUpd): the changes for exactly now */
static void fi_hp_tick(uint8_t *f, uint32_t now) {
    LONG n = g_fih_n;
    if (!n) return;
    int kind = 0;
    struct fighter_who w;
    for (LONG i = n > FIH_MAX ? n - FIH_MAX : 0; i < n; i++) {
        struct fi_hp *h = &g_fih[i % FIH_MAX];
        if ((h->t != now && !(h->what == 6 && h->t + 100 == now)) || h->what == 5) continue;      /* 5 = a boost moves (boosts.c) */
        if (!kind) {
            if (!fi_is_fighter(f)) return;
            kind = fi_kind(f);
            if (kind == 3) return;
            fighter_who_get(f, &w);
        }
        if (!mods_target_hit(&h->m, kind, &w)) continue;
        if (h->what == 3) {                      /* what the game's teleport event does for a player (FUN_1412f2a98, type 7), facing as before */
            float q[4], pos[4] = { h->cm[0] / 100.0f, h->cm[1] / 100.0f, h->cm[2] / 100.0f, 0 };
            memcpy(q, f + 0x50, 16);
            float dir[4] = { 2 * (q[0] * q[1] - q[3] * q[2]), 1 - 2 * (q[0] * q[0] + q[2] * q[2]), 2 * (q[1] * q[2] + q[3] * q[0]), 0 };
            uint8_t *actor = *(uint8_t **)(f + 0x668);
            if (rd_ok(actor, 0x1C0)) ((void (*)(void *, int, void *, uint32_t))(g_game_base + 0x0049F2DC))(actor, 1, pos, now);
            ((void (*)(void *, void *, void *, void *, char, char))(g_game_base + 0x0152AAB4))(f, pos, dir, f, 1, 0);
            if (InterlockedIncrement(&g_fi_logs) <= 60) conlog("~ fight: at %u %s teleported to %.1f %.1f %.1f", now, w.name1 ? w.name1 : "?", pos[0], pos[1], pos[2]);
            continue;
        }
        uint8_t *p = fi_part(f, h->what == 1 || h->what == 6 ? 0x38 : 0x3c), *hp = fi_part(f, 0x38);
        if (h->what == 6) {                      /* the greatest health (api max_health): he keeps the same share of it */
            int now_ = p ? *(int *)(p + 0x10) : 0, max = p ? *(int *)(p + 0x1c) : 0, min = p ? *(int *)(p + 0x18) : 0;
            if (!p || now_ <= min || max <= 0) continue;                     /* (in one step he can't have more than the greatest health he had before: so that first, and the health itself three steps later) */
            if (h->t == now) { h->cm[0] = (int)((int64_t)now_ * 10000 / max); *(int *)(p + 0x14) = *(int *)(p + 0x1c) = h->amount; }
            int v = (int)((int64_t)h->amount * h->cm[0] / 10000);
            *(int *)(p + 0x10) = v <= min ? min + 100 : v > h->amount ? h->amount : v;
            if (h->t != now && InterlockedIncrement(&g_fi_logs) <= 60) conlog("~ fight: at %u %s has %.0f of %.0f health now", now, w.name1 ? w.name1 : "?", *(int *)(p + 0x10) / 100.0f, h->amount / 100.0f);
            continue;
        }
        if (h->what == 4) {                      /* a fallen hero comes back (api respawn): the game's own two messages to the respawn manager */
            void *mgr = ((void *(*)(void))(g_game_base + 0x012E5890))();     /* (FUN_1412e5890), as its scripts send them: only inside a simulation step */
            if (!mgr || !hp || *(int *)(hp + 0x10) > *(int *)(hp + 0x18)) continue;
            void *row = fi_start_row(f, w.team);         /* without one it takes a respawn point, and Elimination has none */
            ((void (*)(void *, uint32_t, void *, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t))(g_game_base + 0x012E5B40))(
                mgr, now, f, 0, (uint64_t)(uintptr_t)row, 0xffffffffu, 1, 0, 0);   /* on the list, with no wait */
            ((void (*)(void *, void *))(g_game_base + 0x012E5E98))(mgr, f);  /* now */
            if (InterlockedIncrement(&g_fi_logs) <= 60) conlog("~ fight: at %u %s is brought back%s", now, w.name1 ? w.name1 : "?", row ? "" : " (no start row found)");
            continue;
        }
        if (!p || !hp || *(int *)(hp + 0x10) <= *(int *)(hp + 0x18)) continue;       /* the dead stay dead */
        float before = *(int *)(p + 0x10) / 100.0f, a = h->amount / 100.0f;
        if (h->what == 1 && before + a < 1.0f) a = 1.0f - before;                    /* it can't kill: at least 1 is left */
        ((float (*)(uint8_t *, float, char))(g_game_base + 0x014EDFB8))(p, a, 1);    /* the game's own change, with its limits */
        if (InterlockedIncrement(&g_fi_logs) <= 60)
            conlog("~ fight: at %u %s %s %.0f -> %.0f", now, w.name1 ? w.name1 : "?", h->what == 1 ? "health" : "stamina", before, *(int *)(p + 0x10) / 100.0f);
    }
}

/* ---- reading (api->player_info, player_feat; fh_fighters) ---- */
static void fi_info(uint8_t *f, fhu_player_info *o) {
    uint32_t size = o->size;
    fhu_player_info r;
    memset(&r, 0, sizeof(r));
    r.x = *(float *)(f + 0x40); r.y = *(float *)(f + 0x44); r.z = *(float *)(f + 0x48);
    memcpy(r.rot, f + 0x50, 16);
    /* heading around the up axis (z): degrees 0-360, 0 = +y, growing to the right (clockwise seen from above) */
    float qx = r.rot[0], qy = r.rot[1], qz = r.rot[2], qw = r.rot[3];
    float fx = 2 * (qx * qy - qw * qz), fy = 1 - 2 * (qx * qx + qz * qz);
    r.heading = (float)(atan2(fx, fy) * 180.0 / 3.14159265358979);
    if (r.heading < 0) r.heading += 360.0f;
    uint8_t *p = fi_part(f, 0x38);
    if (p) { r.health = *(int *)(p + 0x10) / 100.0f; r.max_health = *(int *)(p + 0x1c) / 100.0f; r.alive = *(int *)(p + 0x10) > *(int *)(p + 0x18); }
    if ((p = fi_part(f, 0x3c))) { r.stamina = *(int *)(p + 0x10) / 100.0f; r.max_stamina = *(int *)(p + 0x1c) / 100.0f; }
    if ((p = fi_part(f, 0x6c))) {
        for (int i = 0; i < 4; i++) r.deaths += ((int *)p)[i];
        r.kills = ((int *)(p + 0x54))[1];
        r.soldier_kills = ((int *)(p + 0x54))[2];
        r.kill_streak = *(int *)(p + 0x80);
    }
    r.size = size;
    memcpy(o, &r, size < sizeof(r) ? size : sizeof(r));
}
/* ---- the game's own match events (2026-12-19; its gp_teleport_player and Dev Cheats use them): message 0x373d577b to the scoring manager, sent
 * to every PC and done at the same simulation time (the next 100 ms step) by the game itself (FUN_140bf131c; handler FUN_1412f2a98). Only the
 * host's PC may send one. Data (made by FUN_1417a80c0): +0 x y z, +0xC the fighter's number (fighter +0x10), +0x10 MatchCheatType_*, +0x14 a
 * value, +0x20 team. Main thread. */
enum { FI_EV_TELEPORT = 7, FI_EV_SET_HEALTH = 10, FI_EV_KILL = 11, FI_EV_TIMER = 0x16, FI_EV_SET_STAMINA = 0x19 };
/* An event of ours for every PC, done at the next 100 ms step as the game does it (FUN_140bf3034). With others in the match it gets lead ms more: a PC keeps only the last 0.4 s open, and an event
 * for a step before that ends the match there (error 6-162 "Event received too late", 2027-01-02: one slow frame of the host was enough, in survival with bots still loading). */
#define EV_LEAD 500
#define SPIKE_KILL 7.0f                            /* the value of a death on spikes (props.c), which a kill does not use: it has to fit his flight, so without the lead */
static int lan_others(void);                              /* botspawn.c */
static int event_post(uint32_t lead, void *target, uint32_t type, void *data) {
    void **w = *(void ***)(g_game_base + 0x04632538);
    if (!lead || !lan_others()) return ((int (*)(void *, void *, uint32_t, void *))(g_game_base + 0x00BF3034))(w, target, type, data);
    uint8_t *self = *w, *s = *(uint8_t **)self, *q = *(uint8_t **)(self + 0x40);      /* FUN_140bf131c with a later time */
    if (*(int *)(s + 8) == -1 || *(int *)(s + 4) != -1 || !s[0x52] || s[0x53] || (*(uint32_t *)(q + 0x20) & 0x3fff) >= 0x3fe0) return -1;
    uint32_t t = ((uint32_t)(*(int64_t *)(g_game_base + 0x4494758) / 1000 + lead) / 100 + 1) * 100;
    uint32_t *e = ((uint32_t *(*)(void *, uint32_t, void *, uint32_t, void *))(g_game_base + 0x00C1C75C))(q, t, target, type, data);
    if (!e) return -1;
    if (*(void **)(self + 8)) ((void (*)(void *, uint32_t, uint16_t, uint32_t, void *, uint64_t, uint32_t))(g_game_base + 0x00B8C3CC))(*(void **)(self + 8), e[0], (uint16_t)e[1], e[3],
        e[6] & 0xfffc000 ? *(void **)(e + 4) : NULL, e[6] & 0x3fff, e[2]);
    return (int)e[0];
}
static int fi_match_event(uint8_t *f, int type, float value, const float *xyz) {
    uint8_t d[0x40];
    uint8_t *ses = *(uint8_t **)(g_game_base + 0x0436A5A0);
    if (g_link_role == 2 || !mods_in_match() || !ses || !((char (*)(void *))(g_game_base + 0x0171C780))(ses + 0x20)) return 0;
    memset(d, 0, sizeof(d));
    ((void (*)(void *))(g_game_base + 0x017A80C0))(d);
    if (xyz) memcpy(d, xyz, 12);
    if (f) {
        memcpy(d + 0xC, f + 0x10, 4);
        *(int *)(d + 0x20) = ((int (*)(void *))(*(void ***)f)[0x148 / 8])(f);
    }
    *(int *)(d + 0x10) = type;
    *(float *)(d + 0x14) = value;
    int r = event_post(type == FI_EV_KILL && value == SPIKE_KILL ? 0 : EV_LEAD, ses + 0x20 + 0xB90, 0x373d577b, d);
    if (r == -1) conlog("! fight: the game refused match event %d", type);
    return r != -1;
}
static void teleport_command(void *console, const char *a);
static void timer_command(void *console, const char *a);
static void fighters_command(void *console, const char *a);
static void feat_command(void *console, const char *a);              /* featgive.c */
static volatile LONG g_emos_n;                            /* emotes.c: emote changes in the middle of a match */
static void emo_sim_tick(uint8_t *f, uint32_t now);
static void emo_reset(void);
static void emo_resend(void);
static int emo_link_recv(const char *t);
