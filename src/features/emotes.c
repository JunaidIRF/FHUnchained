/* emotes.c (2026-12-19): emotes for mods (API version 8 play_emote, fh_emote). Included by fhu_core.inc.c after fh_input.
 * The input record of a tick (31 bytes; names from FUN_1414eb180) has the emote the player asks for in the low 4 bits of +0x18
 * (ActorEmote: 1 combat taunt, 2 combat honor, 3 free roam cheer, 4 free roam taunt, 6 paired). FUN_14152ace8(fighter, record)
 * stores this PC's record for the tick AND sends it to the other PCs, so an emote put in there is the same as a button press:
 * every PC sees it and a LAN match stays in sync. The game decides as always whether an emote can start now (standing, not in a
 * move; the combat emotes in guard mode, the others outside it). */
typedef void (*pfn_InSubmit)(uint8_t *fighter, const uint8_t *rec);
static pfn_InSubmit orig_InSubmit;
static volatile LONG g_emo_val;                  /* the emote asked for, 0 = none */
static volatile LONG g_emo_left;                 /* records still to carry it */
static void *volatile g_emo_f;                   /* the local fighter it is for */
static void hook_InSubmit(uint8_t *fighter, const uint8_t *rec) {
    uint8_t b[0x20];
    if (g_in_test) { memcpy(b, rec, 0x1f); input_tested(b); rec = b; }
    if (g_in_block) { if (rec != b) memcpy(b, rec, 0x1f); input_blocked(b); rec = b; }
    if (g_emo_left > 0 && g_emo_val && (void *)fighter == g_emo_f) {
        uint8_t r[0x20];
        memcpy(r, rec, 0x1f);
        r[0x18] = (uint8_t)((r[0x18] & 0xF0) | (g_emo_val & 0xF));
        InterlockedDecrement(&g_emo_left);
        orig_InSubmit(fighter, r);
        return;
    }
    orig_InSubmit(fighter, rec);
}
static int emote_hook(void) {                    /* installed when first needed */
    static const uint8_t e[] = { 0x48, 0x83, 0xEC, 0x38, 0x83, 0x4C, 0x24, 0x20, 0xFF };
    static int tried;
    if (!tried) {
        tried = 1;
        orig_InSubmit = (pfn_InSubmit)install_detour_to((void **)&orig_InSubmit, g_game_base + 0x0152ACE8, e, sizeof(e), (void *)hook_InSubmit, "InputSubmit");
    }
    return orig_InSubmit != NULL;
}
static int api_play_emote(int emote) {
    if (emote < 1 || emote > 6 || emote == 5 || !mods_in_match() || !emote_hook()) return 0;
    void *f = in_local_entity();
    if (!f) return 0;
    g_emo_left = 0;
    g_emo_f = f;
    g_emo_val = emote;
    MemoryBarrier();
    g_emo_left = 6;                              /* frames: a tick's record can be sent more than once */
    return 1;
}

/* ---- any of the hero's own emotes, in the middle of a match (2026-12-19; research/findings/emotes.md) ------------------------------
 * A fighter (+0x830 UnitEmoteCustomization: +0x20..+0x38 the handles of his four emotes) keeps a list "graph type -> emote moves"
 * in his synced state (part 0x24: +0x20 entries {root, graph type}, +0xC8 their count): types 1, 2 the combat slots, 3, 4 the
 * free roam slots. FUN_1414f76f4(state, override, graph type, 0, 1, 1) replaces an entry. The emote's override = the object of
 * its handle +0x300. All emotes of the hero are known in a match (variation +0x60 item packs, each +0x90 its emotes); only their
 * animations must be loaded: FUN_1412219ac(emote, 1, kind) takes a reference, FUN_141221858 = ready, FUN_141221be8 gives it back.
 * The swap is done at one simulation time on every PC (like the modifier changes); the emote then starts by the normal input
 * (hook_InSubmit), and the hero's own emote is put back when it is over. LAN: FHU1|EMO|<time>|<order>|<type>|<id>|<name> from the
 * host, FHU1|EMOREQ|<type>|<id>|<name> from a PC that joined. */
#define EMO_EMOTE_VT  0x033B73F0
#define EMO_CUSTOM_VT 0x03386458
#define EMO_RING 32
static const int k_emo_want[5] = { 0, 2, 1, 3, 4 };       /* graph type -> the input's emote value (checked live) */
struct emo_swap { uint32_t t; int seq, gt, asked; uint64_t id; char name[48]; };
static struct emo_swap g_emos[EMO_RING];
static volatile LONG g_emos_n;
static struct { uint8_t *e; uint64_t id; } g_emo_held[24];     /* loaded by us, the newest last */
static int g_emo_heldn;

static uint64_t emo_id(uint8_t *e) { return ((uint64_t (*)(void *))(g_game_base + 0x00769948))(e); }
static int emo_ok(uint8_t *e) { return rd_ok(e, 0x318) && *(uint8_t **)e == g_game_base + EMO_EMOTE_VT; }
static uint8_t *emo_custom(uint8_t *f) {
    uint8_t *c = fi_is_fighter(f) ? *(uint8_t **)(f + 0x830) : NULL;
    return rd_ok(c, 0x48) && *(uint8_t **)c == g_game_base + EMO_CUSTOM_VT ? c : NULL;
}
static uint8_t *emo_slot(uint8_t *f, int gt) {            /* the hero's own emote of a graph type */
    static const int at[5] = { 0, 0x30, 0x38, 0x20, 0x28 };
    uint8_t *c = emo_custom(f), *e = c && gt >= 1 && gt <= 4 ? handle_obj(*(void **)(c + at[gt])) : NULL;
    return emo_ok(e) ? e : NULL;
}
static uint8_t *emo_ctx(uint8_t *e) {                     /* its override */
    uint8_t *x = handle_obj(*(void **)(e + 0x300));
    return rd_ok(x, 0xA0) ? x : NULL;
}
static uint8_t *emo_root(uint8_t *e) {                    /* its moves: the override's first root */
    uint8_t *x = emo_ctx(e);
    return x && (*(uint32_t *)(x + 0x58) & 0x3fff) && rd_ok(*(void **)(x + 0x50), 8) ? handle_obj(**(void ***)(x + 0x50)) : NULL;
}
static int emo_paired(uint8_t *e) { uint8_t *x = emo_ctx(e); return x && (*(uint32_t *)(x + 0x58) & 0x3fff) > 1; }
/* every emote of the fighter's hero: fn(emote, user) != 0 stops; returns that emote */
static uint8_t *emo_each(uint8_t *f, int (*fn)(uint8_t *e, void *user), void *user) {
    uint8_t *own = NULL;
    for (int g = 1; g <= 4 && !own; g++) own = emo_slot(f, g);
    uint8_t *pack = own ? handle_obj(*(void **)(own + 0x58)) : NULL;
    uint8_t *var = rd_ok(pack, 0x158) ? handle_obj(*(void **)(pack + 0x28)) : NULL;
    if (!rd_ok(var, 0x70)) return NULL;
    uint8_t **ph = *(uint8_t ***)(var + 0x60);
    int np = *(uint32_t *)(var + 0x68) & 0x3fff;
    if (np > 1000 || !rd_ok(ph, 8 * (size_t)np)) return NULL;
    for (int i = 0; i < np; i++) {
        uint8_t *p = handle_obj(ph[i]);
        if (!rd_ok(p, 0x158)) continue;
        uint8_t **eh = *(uint8_t ***)(p + 0x90);
        int ne = *(uint32_t *)(p + 0x98) & 0x3fff;
        if (ne > 200 || !rd_ok(eh, 8 * (size_t)ne)) continue;
        for (int j = 0; j < ne; j++) { uint8_t *e = handle_obj(eh[j]); if (emo_ok(e) && fn(e, user)) return e; }
    }
    return NULL;
}
static int emo_is(uint8_t *e, void *user) { return emo_id(e) == *(uint64_t *)user; }
static uint8_t *emo_find(uint8_t *f, uint64_t id) { return emo_each(f, emo_is, &id); }
static int emo_combat(uint8_t *e) { int t = *(int *)(e + 0x64); return t == 2 || t == 3; }
static int emo_ready(uint8_t *e) { return ((uint8_t (*)(void *))(g_game_base + 0x01221858))(e) != 0; }

static void emo_load(uint8_t *e) {                        /* main thread: keep its animations loaded (the last 24) */
    uint64_t id = emo_id(e);
    for (int i = 0; i < g_emo_heldn; i++) if (g_emo_held[i].id == id) return;
    if (g_emo_heldn == 24) {
        uint8_t *o = g_emo_held[0].e;
        if (emo_ok(o) && emo_id(o) == g_emo_held[0].id) ((void (*)(void *, int))(g_game_base + 0x01221BE8))(o, 0);
        memmove(g_emo_held, g_emo_held + 1, sizeof(g_emo_held[0]) * 23);
        g_emo_heldn = 23;
    }
    ((void (*)(void *, int, int))(g_game_base + 0x012219AC))(e, 1, 0);
    g_emo_held[g_emo_heldn].e = e; g_emo_held[g_emo_heldn].id = id;
    g_emo_heldn++;
}

/* An emote's objects and sounds (the violin, the card ...): its effect tables (emote +0x68, e.g. "6_EMOTE_Shared_Instruments_HorkosViole") and
 * sounds must be in the hero's feedback component, or only his arms move. At the spawn the game puts in those of the four equipped emotes
 * (FUN_141751354); this is what its hero menu does for another emote on a hero who is there already (FUN_141797c1c). Adding one twice does
 * nothing. fighter +0x668 Actor, +0x20 its Entity. Main thread, once the emote is loaded, on every PC. */
static struct { uint8_t *ent; uint64_t id; } g_emo_fx[64];
static volatile LONG g_emo_fxn;
static void emo_attach(uint8_t *f, uint8_t *e) {
    uint8_t *actor = *(uint8_t **)(f + 0x668), *ent = rd_ok(actor, 0x28) ? *(uint8_t **)(actor + 0x20) : NULL;
    uint64_t id = emo_id(e);
    if (!rd_ok(ent, 0x200)) return;
    LONG n = g_emo_fxn;
    for (LONG i = n > 64 ? n - 64 : 0; i < n; i++) if (g_emo_fx[i % 64].ent == ent && g_emo_fx[i % 64].id == id) return;
    for (int g = 1; g <= 4; g++) if (emo_slot(f, g) == e) return;        /* equipped: the game did it */
    uint8_t *fb = ((uint8_t *(*)(void *, void *))(g_game_base + 0x01067E70))(ent, g_game_base + 0x03FCE120);
    if (!rd_ok(fb, 0x200) || *(uint8_t **)fb != g_game_base + 0x03380C58) { conlog("! emotes: no feedback component, %llx plays without its objects", (unsigned long long)id); return; }
    int had = *(uint32_t *)(fb + 0x38) & 0x3fff;
    ((void (*)(void *, void *, int))(g_game_base + 0x010C8AD4))(fb, e + 0x68, 0);      /* the effect tables */
    ((void (*)(void *, void *, int))(g_game_base + 0x0113AA7C))(ent, e, 0);            /* the sounds */
    ((void (*)(void *, int))(g_game_base + 0x010C8824))(fb, 0);                        /* the component's lookup from the list again */
    g_emo_fx[n % 64].ent = ent; g_emo_fx[n % 64].id = id;
    g_emo_fxn = n + 1;
    conlog("~ emotes: %llx: %d effect table(s) added", (unsigned long long)id, (int)(*(uint32_t *)(fb + 0x38) & 0x3fff) - had);
}
static void emo_reset(void) { g_emos_n = 0; g_emo_fxn = 0; }
static void emo_put(const struct emo_swap *s) { g_emos[g_emos_n % EMO_RING] = *s; MemoryBarrier(); g_emos_n++; }
static void emo_clean(char *o, size_t n, const char *nm) { snprintf(o, n, "%s", nm); for (char *c = o; *c; c++) if (*c == '|') *c = ' '; }
static void emo_send(const struct emo_swap *s) {
    char b[180], nm[48];
    emo_clean(nm, sizeof(nm), s->name);
    int k = snprintf(b, sizeof(b), "FHU1|EMO|%u|%d|%d|%llx|%s", s->t, s->seq, s->gt, (unsigned long long)s->id, nm);
    link_send_all(b, k);
}
static void emo_resend(void) {                            /* the link thread (host), until the swap's time */
    LONG n = g_emos_n;
    uint32_t now = sim_seen();
    for (LONG i = n > EMO_RING ? n - EMO_RING : 0; i < n; i++) if (g_emos[i % EMO_RING].t > now) emo_send(&g_emos[i % EMO_RING]);
}
/* the tick for a change: with others in the match lan_ms ahead (a step of 100 ms is always a tick), alone the tick after the next
 * (ticks are at x00, x33, x66 ms) */
static uint32_t emo_when(uint32_t lan_ms) {
    uint32_t t = sim_seen();
    if (g_link_role == 1) return (t + lan_ms + 99) / 100 * 100;
    for (int i = 0; i < 2; i++) { uint32_t r = t % 100; t += r < 33 ? 33 - r : r < 66 ? 66 - r : 100 - r; }
    return t;
}
/* host or alone: the swap for everyone. Others have to load the emote first: 1.5 s; alone the next ticks will do */
static void emo_schedule(const char *name, int gt, uint64_t id) {
    struct emo_swap s;
    memset(&s, 0, sizeof(s));
    s.t = emo_when(1500);
    s.seq = (int)g_emos_n; s.gt = gt; s.id = id;
    snprintf(s.name, sizeof(s.name), "%s", name);
    emo_put(&s);
    if (g_link_role == 1) emo_send(&s);
}
static void emo_ask(const char *name, int gt, uint64_t id) {
    if (g_link_role != 2) { emo_schedule(name, gt, id); return; }
    char b[160], nm[48];
    emo_clean(nm, sizeof(nm), name);
    int k = snprintf(b, sizeof(b), "FHU1|EMOREQ|%d|%llx|%s", gt, (unsigned long long)id, nm);
    link_send_all(b, k);
}
static int emo_link_recv(const char *t) {                 /* 1 = it was ours */
    unsigned tt = 0;
    int seq = 0, gt = 0, used = 0;
    unsigned long long id = 0;
    if (!strncmp(t, "EMOREQ|", 7)) {
        if (g_link_role == 1 && mods_in_match() && sscanf(t + 7, "%d|%llx|%n", &gt, &id, &used) >= 2 && used && gt >= 1 && gt <= 4 && id)
            emo_schedule(t + 7 + used, gt, id);
        return 1;
    }
    if (strncmp(t, "EMO|", 4)) return 0;
    if (g_link_role != 2 || sscanf(t + 4, "%u|%d|%d|%llx|%n", &tt, &seq, &gt, &id, &used) < 4 || !used || gt < 1 || gt > 4) return 1;
    LONG n = g_emos_n;
    for (LONG i = n > EMO_RING ? n - EMO_RING : 0; i < n; i++) if (g_emos[i % EMO_RING].t == tt && g_emos[i % EMO_RING].seq == seq) return 1;
    uint32_t now = sim_seen();
    if (!now || tt > now + 10000) return 1;
    if (tt <= now) { conlog("! emotes: the host's emote change came too late (for %u, this PC is at %u): this PC may go out of sync", tt, now); return 1; }
    struct emo_swap s;
    memset(&s, 0, sizeof(s));
    s.t = tt; s.seq = seq; s.gt = gt; s.id = id;
    snprintf(s.name, sizeof(s.name), "%s", t + 4 + used);
    emo_put(&s);
    return 1;
}
/* every fighter's update, each tick (hook_ModUpd): the swaps for exactly now */
static void emo_sim_tick(uint8_t *f, uint32_t now) {
    LONG n = g_emos_n;
    for (LONG i = n > EMO_RING ? n - EMO_RING : 0; i < n; i++) {
        struct emo_swap *s = &g_emos[i % EMO_RING];
        if (s->t != now || !fi_is_fighter(f) || fi_kind(f) == 3) continue;
        struct fighter_who w;
        fighter_who_get(f, &w);
        if (!w.name1 || _stricmp(w.name1, s->name)) continue;
        /* the first root only, as the game keeps it: a paired emote has two ("..._Waiting" and, graph type 10, the part with the
         * partner, which the game puts in itself when somebody answers) */
        uint8_t *e = emo_find(f, s->id), *x = e ? emo_root(e) : NULL, *st = fi_part(f, 0x24);
        if (x && st) ((void (*)(void *, void *, int, char, char))(g_game_base + 0x014F782C))(st, x, s->gt, 1, 1);
        conlog("%s emotes: at %u %s slot %d = %llx%s", x && st ? "~" : "!", now, s->name, s->gt, (unsigned long long)s->id, x && st ? "" : " NOT DONE (emote not found)");
    }
}
static int emo_active(uint8_t *f, int gt, uint8_t *e) {    /* is that emote in the slot now? */
    uint8_t *st = fi_part(f, 0x24), *root = emo_root(e);
    if (!st || !root || !rd_ok(st, 0xD0)) return 0;
    for (int i = 0; root && i < st[0xC8] && i < 14; i++) {
        uint8_t *r;
        memcpy(&r, st + 0x20 + i * 12, 8);
        if (r == root && *(int *)(st + 0x28 + i * 12) == gt) return 1;
    }
    return 0;
}

/* is he in one of the emote's moves? By the move's root (node +0x28): waiting for a partner ("Waiting_ChestBump") is part of it too */
static int emo_playing(uint8_t *f, uint8_t *e) {
    uint8_t *c = fhu_fighter_clip(f), *x = emo_ctx(e);
    const char *mv = api_move_name(fhu_fighter_move(f));
    if (mv && (strstr(mv, "mote") || strstr(mv, "MOTE"))) return 1;
    int n = x ? *(uint32_t *)(x + 0x58) & 0x3fff : 0;
    void **r = x ? *(void ***)(x + 0x50) : NULL;
    if (!rd_ok(c, 0x30) || n > 16 || !rd_ok(r, 8 * (size_t)n)) return 0;
    for (int i = 0; i < n; i++) if (*(uint8_t **)(c + 0x28) && handle_obj(r[i]) == *(uint8_t **)(c + 0x28)) return 1;
    return 0;
}

/* Paired emotes with enemies: who may join is decided on the PC of the one who joins, by the target filter of FUN_14156c34c: within 3 m, not
 * locked on, the other one's move has the paired tag, and of his own team, unless the game's option EnableEmoteHostileTargeting is on (off here).
 * fh_enemyemotes turns that option on; offline.ini [emotes] enemies (a lasting preference, off by default). */
static int g_emo_enemies = -1;
static uint8_t *emo_hostile_option(void) {                 /* FUN_14066d574(options, index): the option object, value +0x78 */
    uint32_t ix = *(uint32_t *)(g_game_base + 0x04369FFC);
    uint8_t **t = *(uint8_t ***)(g_game_base + 0x042BBA48), *a;
    if (!rd_ok(t, 8) || !rd_ok(a = *t + ((ix & 0x3f) << 3), 8) || !rd_ok(a = *(uint8_t **)a, 0x20)) return NULL;
    if (!rd_ok(a = *(uint8_t **)(a + 0x18) + ((ix >> 6 & 0x3ff) << 3), 8) || !rd_ok(a = *(uint8_t **)a, 0x48)) return NULL;
    if (!rd_ok(a = *(uint8_t **)(a + 0x40) + (ix >> 16) * 8, 8) || !rd_ok(a = *(uint8_t **)a, 0x80)) return NULL;
    return *(uint32_t *)(a + 0x20) == 0x42736B74 ? a : NULL;     /* crc32 of the name */
}
static int emo_enemies_apply(void) {
    uint8_t *o = emo_hostile_option();
    if (o) o[0x78] = (uint8_t)(g_emo_enemies == 1);
    return o != NULL;
}
static void emo_enemies_tick(void) {                       /* main thread; once a second in a match */
    static ULONGLONG next;
    ULONGLONG now = GetTickCount64();
    if (now < next || !mods_in_match()) return;
    next = now + 1000;
    if (g_emo_enemies < 0) { char p[MAX_PATH]; offline_ini_path(p); g_emo_enemies = GetPrivateProfileIntA("emotes", "enemies", 0, p) == 1; }
    if (!g_emo_enemies) return;
    static int said;
    int ok = emo_enemies_apply();
    if (!said++) conlog(ok ? "~ emotes: paired emotes with enemies on" : "! emotes: the option for paired emotes with enemies was not found");
}
static void enemyemotes_command(void *console, const char *a) {
    char p[MAX_PATH];
    offline_ini_path(p);
    int v = fh_bool_arg(a ? a : "");
    if (v >= 0) {
        g_emo_enemies = v;
        WritePrivateProfileStringA("emotes", "enemies", g_emo_enemies ? "1" : "0", p);
        if (!emo_enemies_apply()) conlog("~ emotes: the option for paired emotes with enemies is not there yet");
    } else if (g_emo_enemies < 0) g_emo_enemies = GetPrivateProfileIntA("emotes", "enemies", 0, p) == 1;
    console_print(console, g_emo_enemies ? "fh_enemyemotes 1: you can join paired emotes of enemies (saved)" : "fh_enemyemotes 0: only of team mates, as in the normal game (saved)");
}

/* the local player's wish: load -> swap -> press -> wait until it is over -> his own emote back */
static struct { int state, gt, seen, swapped; uint64_t id; ULONGLONG t, idle; uint8_t *f, *e; } g_emow;
static void emote_tick(void) {                             /* main thread, every frame */
    emo_enemies_tick();
    LONG n = g_emos_n;
    for (LONG i = n > EMO_RING ? n - EMO_RING : 0; i < n; i++) {       /* every PC loads what is going to be swapped in */
        struct emo_swap *s = &g_emos[i % EMO_RING];
        if (s->asked == 2) continue;
        uint8_t *f = api_fighter(s->name), *e = f ? emo_find(f, s->id) : NULL;
        if (!e || s->t + 5000 < sim_seen()) { s->asked = 2; continue; }
        if (!s->asked) { s->asked = 1; emo_load(e); }
        if (emo_ready(e)) { emo_attach(f, e); s->asked = 2; }
    }
    if (!g_emow.state) return;
    ULONGLONG now = GetTickCount64();
    uint8_t *f = in_local_entity(), *e = f && f == g_emow.f && mods_in_match() && emo_ok(g_emow.e) && emo_id(g_emow.e) == g_emow.id ? g_emow.e : NULL;
    if (!e) { g_emow.state = 0; return; }
    switch (g_emow.state) {
    case 1:                                                /* loading */
        if (emo_ready(e)) { emo_attach(f, e); if (now - g_emow.t > 60) conlog("~ emotes: %llx took %d ms to load", (unsigned long long)g_emow.id, (int)(now - g_emow.t)); emo_ask(api_local_name(), g_emow.gt, g_emow.id); g_emow.state = 2; g_emow.t = now; g_emow.swapped = 1; }
        else if (now - g_emow.t > 5000) { conlog("! emotes: %llx did not load in 5 s", (unsigned long long)g_emow.id); g_emow.state = 0; }
        break;
    case 2:                                                /* the swap is on its way */
        if (emo_active(f, g_emow.gt, e)) { api_play_emote(k_emo_want[g_emow.gt]); g_emow.state = 3; g_emow.t = now; g_emow.seen = 0; }
        else if (now - g_emow.t > 4000) { conlog("! emotes: the change to %llx did not come", (unsigned long long)g_emow.id); g_emow.state = 0; }
        break;
    case 3: {                                              /* playing: over when his move is no emote any more */
        int emo = emo_playing(f, e);
        if (emo) { g_emow.seen = 1; g_emow.idle = 0; break; }
        if (!g_emow.seen && now - g_emow.t < 1500) break;
        if (!g_emow.idle) g_emow.idle = now;
        if (now - g_emow.idle < 400) break;
        uint8_t *own = g_emow.swapped ? emo_slot(f, g_emow.gt) : NULL;
        if (own && emo_id(own) != g_emow.id) emo_ask(api_local_name(), g_emow.gt, emo_id(own));
        g_emow.state = 0;
        break; }
    }
}
static int api_play_emote_id(uint64_t id) {
    if (!mods_in_match() || !emote_hook()) return 0;
    uint8_t *f = in_local_entity(), *e = f ? emo_find(f, id) : NULL;
    if (!e || !emo_ctx(e)) return 0;
    int combat = emo_combat(e);
    for (int g = combat ? 1 : 3; g <= (combat ? 2 : 4); g++)           /* already in a slot: just press */
        if (emo_active(f, g, e) && emo_ready(e)) {
            if (!api_play_emote(k_emo_want[g])) return 0;
            if (g_emow.state == 3 && g_emow.gt == g) { g_emow.t = GetTickCount64(); g_emow.seen = 0; g_emow.idle = 0; }
            return 1;
        }
    memset(&g_emow, 0, sizeof(g_emow));
    g_emow.f = f; g_emow.e = e; g_emow.id = id; g_emow.gt = combat ? 2 : 4; g_emow.t = GetTickCount64();
    emo_load(e);
    g_emow.state = 1;
    return 1;
}
static int api_load_emote(uint64_t id) {
    uint8_t *f = mods_in_match() ? in_local_entity() : NULL, *e = f ? emo_find(f, id) : NULL;
    if (!e) return 0;
    emo_load(e);
    return 1;
}
struct emo_lister { uint8_t *f; fhu_emote_info *out; int n, max; };
static int emo_list_one(uint8_t *e, void *user) {
    struct emo_lister *l = user;
    if (l->out && l->n < l->max) {
        fhu_emote_info *o = &l->out[l->n];
        memset(o, 0, sizeof(*o));
        o->id = emo_id(e);
        o->combat = emo_combat(e);
        o->paired = emo_paired(e);
        loc_text(*(uint32_t *)(e + 0x278), o->name, sizeof(o->name));      /* UIData +0x1F0, DisplayName +0x88 */
        for (int g = 1; g <= 4; g++) if (emo_slot(l->f, g) == e) o->slot = g;
    }
    l->n++;
    return 0;
}
static int api_emote_list(const char *player, fhu_emote_info *out, int max) {
    struct emo_lister l = { player && player[0] ? api_fighter(player) : (uint8_t *)in_local_entity(), out, 0, max };
    if (!l.f || !mods_in_match()) return 0;
    emo_each(l.f, emo_list_one, &l);
    return l.n;
}
static int emo_has(const char *s, const char *part) {     /* part in s, any case */
    size_t k = strlen(part);
    for (; *s; s++) if (!_strnicmp(s, part, k)) return 1;
    return 0;
}
static void emote_command(void *console, const char *a) {
    static fhu_emote_info L[400];
    char m[200];
    while (a && *a == ' ') a++;
    if (!a || !*a) {
        console_print(console, "Usage: fh_emote <name or part of it> | 1-4 (equipped) | list");
        return;
    }
    if (!mods_in_match()) { console_print(console, "fh_emote: only in a match"); return; }
    int v = atoi(a);
    if (v >= 1 && v <= 6 && v != 5 && !a[1]) {
        console_print(console, api_play_emote(v <= 4 ? k_emo_want[v] : v) ? "fh_emote: asked for it" : "fh_emote: not now");
        return;
    }
    int n = api_emote_list(NULL, L, 400), hit = -1;
    if (n > 400) n = 400;
    if (!_stricmp(a, "list")) {
        static char all[12000];                  /* the names in a row, wrapped by console_print */
        for (int k = 0; k < 3; k++) {
            static const char *const kind[3] = { "Free roam: ", "For two: ", "Combat: " };
            int at = snprintf(all, sizeof(all), "%s", kind[k]), c = 0;
            for (int i = 0; i < n && at < (int)sizeof(all) - 80; i++)
                if (L[i].name[0] && (L[i].combat ? 2 : L[i].paired ? 1 : 0) == k) at += snprintf(all + at, sizeof(all) - at, "%s%s%s", c++ ? ", " : "", L[i].name + (k == 1 && !strncmp(L[i].name, "(Paired) ", 9) ? 9 : 0), L[i].slot ? " *" : "");
            if (c) console_print(console, all);
        }
        snprintf(m, sizeof(m), "fh_emote: %d emotes, * = equipped", n);
        console_print(console, m);
        return;
    }
    for (int i = 0; i < n && hit < 0; i++) if (!_stricmp(L[i].name, a)) hit = i;
    for (int i = 0; i < n && hit < 0; i++) if (emo_has(L[i].name, a)) hit = i;
    if (hit < 0) { console_print(console, "fh_emote: no such emote (fh_emote list)"); return; }
    snprintf(m, sizeof(m), api_play_emote_id(L[hit].id) ? "fh_emote: %s" : "fh_emote: %s can't be played now", L[hit].name);
    console_print(console, m);
}
