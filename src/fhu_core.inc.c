/* fhu_core.inc.c: the modding API's core (sdk/fhu_api.h). Included at the end of version_proxy.c,
 * so it uses that file's internals directly.
 *
 * Mods: <mod folder>\mods\*.dll, loaded on the main thread at the first console update; each
 * exports fhu_mod_init(api). Events are queued from whatever thread the game is on (simulation,
 * flow, link) and handed to the mods on the main thread (fhu_tick, every frame). Screens are the
 * overlay's (overlay.cpp: overlay_add_screen ...).
 *
 * The game mode is per session (every start begins on the normal game; nothing saved).
 * LAN (FHU link, UDP 47815): mod messages "FHU1|M|<channel>|<hex>", the game mode "FHU1|MODE|name"
 * (host, every second), the round hold "FHU1|HOLD|<resolution start>" and its release
 * "FHU1|REL|<resolution start>|<length>" (host, repeated every 150 ms until the round end), so
 * every PC sets the same Resolution length before its simulation gets there. */

int overlay_add_screen(const char *name, fhu_screen_fn draw, void *user);
int overlay_add_hud(const char *name, fhu_screen_fn draw, void *user);
int overlay_image_load(const char *file);
int overlay_image_size(int img, int *w, int *h);
int overlay_open_screen(const char *name);
void overlay_close_screen(void);
const char *overlay_screen(void);
int overlay_pad(fhu_pad *out);
int overlay_modifier_count(void);
int overlay_modifier_get(int i, fhu_modifier *out);

/* ---- event queue ------------------------------------------------------------------------------ */
#define FHQ_MAX 128
#define FHU_LAN_MAX 600
struct fhq { int type, a, b, c, len; uint32_t sim; char s[64]; uint8_t data[FHU_LAN_MAX]; };
static struct fhq g_fhq[FHQ_MAX];
static int g_fhq_head, g_fhq_tail;              /* head = next to read, tail = next to write */
static SRWLOCK g_fhq_lock = SRWLOCK_INIT;
static volatile LONG g_fhq_drops;

static volatile LONG g_fhu_want[FHU_EV_COUNT];  /* a mod listens to that event */
static void fhu_post(int type, int a, int b, int c, const char *s, const void *data, int len) {
    if (type <= 0 || type >= FHU_EV_COUNT || !g_fhu_want[type]) return;
    AcquireSRWLockExclusive(&g_fhq_lock);
    int next = (g_fhq_tail + 1) % FHQ_MAX;
    if (next == g_fhq_head) {
        ReleaseSRWLockExclusive(&g_fhq_lock);
        if (InterlockedIncrement(&g_fhq_drops) <= 5) conlog("! mods api: event queue full, an event was dropped");
        return;
    }
    struct fhq *q = &g_fhq[g_fhq_tail];
    q->type = type; q->a = a; q->b = b; q->c = c;
    q->sim = sim_seen();
    snprintf(q->s, sizeof(q->s), "%s", s ? s : "");
    q->len = (data && len > 0) ? (len > FHU_LAN_MAX ? FHU_LAN_MAX : len) : 0;
    if (q->len) memcpy(q->data, data, q->len);
    g_fhq_tail = next;
    ReleaseSRWLockExclusive(&g_fhq_lock);
}

struct fhu_handler { int type; fhu_event_fn fn; void *user; };
static struct fhu_handler g_fhu_h[256];
static int g_fhu_hn;

static char g_fhu_dir[MAX_PATH];
#include "modguard.c"                            /* a mod that fails is switched off, the game goes on */
struct fhu_evcall { fhu_event_fn fn; const fhu_event *e; void *user; };
static void fhu_evcall_run(void *p) { struct fhu_evcall *c = p; c->fn(c->e, c->user); }
static void fhu_deliver(const fhu_event *e) {
    static const char *const nm[FHU_EV_COUNT] = { "", "its FHU_EV_FRAME handler", "its FHU_EV_MATCH_START handler", "its FHU_EV_ROUND_START handler",
        "its FHU_EV_ROUND_END handler", "its FHU_EV_ROUND_OVER handler", "its FHU_EV_SPAWN handler", "its FHU_EV_DEATH handler", "its FHU_EV_PLAYER_JOIN handler",
        "its FHU_EV_FLOW handler", "its FHU_EV_LAN handler", "its FHU_EV_GAMEMODE handler", "its FHU_EV_MOVE handler", "its FHU_EV_KILL handler",
        "its FHU_EV_SOLDIER_DEATH handler", "its FHU_EV_FEAT handler", "its FHU_EV_SCORE handler", "its FHU_EV_RESPAWN handler",
        "its FHU_EV_HIT handler", "its FHU_EV_AREA handler", "its FHU_EV_SHARE handler", "its FHU_EV_PLAYER_LEAVE handler", "its FHU_EV_LEVER handler" };
    for (int i = 0; i < g_fhu_hn; i++)
        if (g_fhu_h[i].type == e->type) {
            struct fhu_evcall c = { g_fhu_h[i].fn, e, g_fhu_h[i].user };
            fhx_guard_call((const void *)c.fn, nm[e->type], fhu_evcall_run, &c);
        }
}

/* ---- match state for the API --------------------------------------------------------------- */
struct fhu_pl { char name[48]; int team, bot; uint32_t spawn_t, death_t, respawn_t; uint8_t *fighter; uint64_t move; uint8_t *agent; uint64_t uid; };
#define FHU_PL_MAX 64                                   /* fighters a match can have (agent indices 0-63) */
static struct fhu_pl g_fhu_pl[FHU_PL_MAX];
static int g_fhu_pln;
static SRWLOCK g_fhu_pl_lock = SRWLOCK_INIT;
static volatile LONG g_fhu_round, g_fhu_wins[5];

static int fhu_rounds_to_win(void) {
    uint8_t *s = g_gp_session;
    if (!s || !rd_ok(s + 0x200, 0x10) || !*(int *)(s + 0x200)) return 0;
    int v = *(int *)(s + 0x204);
    return v > 0 && v < 1000 ? v : 0;
}

static void mlog_clear(void);
static void fa_reset(void);                      /* featanim.c */
static void fal_send(void);                      /* featlan.c */
static void pl_send(void);                       /* proplan.c */
static void pl_recv(const char *t);
static void pl_recv_ok(const char *t, uint32_t ip);
static void fal_recv(const char *t);
static void fal_recv_ok(const char *t, uint32_t ip);
static volatile LONG g_ft_lock;                 /* featgive.c */
static void ft_lock_set(int on, const char *who);
static volatile LONG g_ffa;                     /* ffa.c */
static void ffa_set(int on, const char *who);
static void camera_reset(void);                   /* camera.c */
static void hud_reset(void);                      /* hud.c */
static void rules_reset(void);                  /* rules.c */
static void rules_send(void);
static void rules_recv(const char *t);
static void fl_forget(void);                     /* fighters.c */
static void fl_send(void);
static void fl_recv(const char *t);
static void say_recv(const char *t);
static void jump_recv(const char *t);
static void win_recv(const char *t);
static void sh_recv(const char *t);
static volatile LONG g_in_block;
static void ftune_back(void);                    /* featgive.c */
static void ftune_send(void);
static void ftune_recv(const char *t);
#include "matchno.c"                           /* LAN: whose match the host's lists belong to */
static void om_lan_reset(void);                  /* oldmoves.c */
static void sthero_send(void);                   /* storyhero.c */
static void sthero_recv(const char *t);
static void sthero_tick(void);
static void or_send(void);                       /* ornaments.c */
static void or_recv(const char *t);
static void or_tick(void);
static void sw_recv(const char *t);              /* storywait.c */
static void sw_tick(void);
extern void ga_look_prepare(void);               /* overlay/game_assets.cpp */
static char g_fhu_mode[48];                     /* (below) */
static void om_link(const char *t, uint32_t ip);
static LONG mvg_match(void) { return g_match_no; }      /* moves/movegate.c */
static void fhu_match_start(void) {             /* hook_ModDeps: a match is loading */
    AcquireSRWLockExclusive(&g_fhu_pl_lock);
    g_fhu_pln = 0;
    ReleaseSRWLockExclusive(&g_fhu_pl_lock);
    InterlockedExchange(&g_fhu_round, 0);
    for (int i = 0; i < 5; i++) InterlockedExchange(&g_fhu_wins[i], 0);
    mlog_clear();                                /* the move names start empty each match */
    fa_reset();
    fw_reset();
    if (g_link_role != 2) { rk_set(0, "a new match"); ft_lock_set(0, "a new match"); rules_reset(); ffa_set(0, "a new match"); }
    match_forget(); match_new(); mvg_reset(); om_lan_reset();
    if (g_fhu_mode[0]) ga_look_prepare();
    camera_reset(); hud_reset();
    fhu_post(FHU_EV_MATCH_START, 0, 0, 0, NULL, NULL, 0);
}

/* bots that left the match (bot_remove, bot_change) go out of the list: it has 64 places, and the game gives the memory of their fighter to somebody else, who would be there under two
 * names then. Main thread, four times a second. A bot is there while his agent (player info +0x18, its id at +0) is one of the session's */
static uint8_t *g_bs_session;                    /* botspawn.c */
static void pl_prune(void) {
    static ULONGLONG next;
    ULONGLONG now = GetTickCount64();
    if (now < next || !g_bs_session || !mods_in_match()) return;
    next = now + 250;
    uint32_t na;
    uint8_t **ag = botwait_agents(g_bs_session + 0x7F0, &na);
    if (!ag || !na) return;                      /* (none at all: the match is over) */
    AcquireSRWLockExclusive(&g_fhu_pl_lock);
    for (int i = 0; i < g_fhu_pln; i++) {
        int here = !g_fhu_pl[i].bot || !g_fhu_pl[i].agent;
        for (uint32_t k = 0; !here && k < na; k++) here = ag[k] == g_fhu_pl[i].agent && rd_ok(ag[k], 8) && *(uint64_t *)ag[k] == g_fhu_pl[i].uid;
        if (here) continue;
        fhu_post(FHU_EV_PLAYER_LEAVE, g_fhu_pl[i].team, 2, 0, g_fhu_pl[i].name, NULL, 0);
        memmove(&g_fhu_pl[i], &g_fhu_pl[i + 1], sizeof(g_fhu_pl[0]) * (size_t)(g_fhu_pln - i - 1));
        g_fhu_pln--; i--;
    }
    ReleaseSRWLockExclusive(&g_fhu_pl_lock);
}
/* A player who left the session (the game's own console line, any thread). When the match ends for this PC everybody "leaves" at once, this player too: so it counts a moment later, if he is still in */
static char g_left[8][48];
static volatile LONG g_left_n;
static void fhu_player_left(const char *name) {
    if (!mods_in_match()) return;
    LONG k = InterlockedIncrement(&g_left_n) - 1;
    if (k < 8) snprintf(g_left[k], sizeof(g_left[0]), "%s", name);
}
static void left_tick(void) {                    /* main thread */
    static ULONGLONG at;
    if (!g_left_n) { at = 0; return; }
    if (!at) { at = GetTickCount64() + 400; return; }
    if (GetTickCount64() < at) return;
    char who[8][48];
    int n = g_left_n < 8 ? (int)g_left_n : 8, own = 0, team[8] = { 0 };
    memcpy(who, g_left, sizeof(who));
    InterlockedExchange(&g_left_n, 0);
    for (int i = 0; i < n; i++) own |= !strcmp(who[i], g_player_name[0]);
    if (own || !mods_in_match()) return;
    AcquireSRWLockExclusive(&g_fhu_pl_lock);
    for (int i = 0; i < n; i++) for (int k = 0; k < g_fhu_pln; k++) if (!g_fhu_pl[k].bot && !strcmp(g_fhu_pl[k].name, who[i])) {
        team[i] = g_fhu_pl[k].team;
        memmove(&g_fhu_pl[k], &g_fhu_pl[k + 1], sizeof(g_fhu_pl[0]) * (size_t)(g_fhu_pln - k - 1));
        g_fhu_pln--;
        break;
    }
    ReleaseSRWLockExclusive(&g_fhu_pl_lock);
    for (int i = 0; i < n; i++) { conlog("~ mods api: %s left the match", who[i]); fhu_post(FHU_EV_PLAYER_LEAVE, team[i], 1, 0, who[i], NULL, 0); }
}
/* spawn / death from the simulation thread; a rollback replays them at the same time: once only */
static void fhu_hero_event(int type, int kind, const struct fighter_who *w, uint32_t t, uint8_t *f) {
    const char *nm = w->name1 ? w->name1 : "";
    int joined = 0, dup = 0;
    AcquireSRWLockExclusive(&g_fhu_pl_lock);
    int i;
    for (i = 0; i < g_fhu_pln; i++) if (!strcmp(g_fhu_pl[i].name, nm) && g_fhu_pl[i].bot == (kind == 2)) break;
    if (i == g_fhu_pln && i < FHU_PL_MAX) {
        snprintf(g_fhu_pl[i].name, sizeof(g_fhu_pl[i].name), "%s", nm);
        g_fhu_pl[i].bot = kind == 2;
        g_fhu_pl[i].fighter = NULL; g_fhu_pl[i].move = 0; g_fhu_pl[i].agent = NULL;
        g_fhu_pl[i].spawn_t = g_fhu_pl[i].death_t = g_fhu_pl[i].respawn_t = 0xFFFFFFFF;
        g_fhu_pln++;
        joined = 1;
    }
    if (i < FHU_PL_MAX) {
        g_fhu_pl[i].team = w->team;
        if (f && type == FHU_EV_SPAWN) {
            for (int k = 0; k < g_fhu_pln; k++) if (k != i && g_fhu_pl[k].fighter == f) g_fhu_pl[k].fighter = NULL;      /* it was somebody else's */
            g_fhu_pl[i].fighter = f; g_fhu_pl[i].move = 0;
            uint8_t *p = rd_ok(f + 0x660, 8) ? *(uint8_t **)(f + 0x660) : NULL, *a = rd_ok(p, 0x20) ? *(uint8_t **)(p + 0x18) : NULL;
            g_fhu_pl[i].agent = rd_ok(a, 8) ? a : NULL; g_fhu_pl[i].uid = g_fhu_pl[i].agent ? *(uint64_t *)a : 0;
        }
        uint32_t *last = type == FHU_EV_SPAWN ? &g_fhu_pl[i].spawn_t : type == FHU_EV_RESPAWN ? &g_fhu_pl[i].respawn_t : &g_fhu_pl[i].death_t;
        dup = *last == t;
        *last = t;
    }
    ReleaseSRWLockExclusive(&g_fhu_pl_lock);
    if (joined) fhu_post(FHU_EV_PLAYER_JOIN, w->team, kind, 0, nm, NULL, 0);
    if (!dup) fhu_post(type, w->team, kind, 0, nm, NULL, 0);
}

/* ---- the round hold (Resolution length, see hook_SessEvent) ----------------------------------- */
static volatile LONG g_fhu_hold;                /* host: 1 = holding, 2 = released (until the round end) */
static volatile uint32_t g_fhu_hold_start, g_fhu_rel_len;
/* client: what the host asked for */
static volatile LONG g_fhu_rx_hold;             /* 1 hold, 2 release */
static volatile uint32_t g_fhu_rx_start, g_fhu_rx_len;

static uint32_t fhu_res_start(void) {           /* the current Resolution's start, 0 = none */
    uint8_t *rec = phase_record();
    if (!rec || !*(uint32_t *)(rec + 0x20)) return 0;
    return *(uint32_t *)(rec + 0x24);
}
static void fhu_res_set(uint32_t len) {         /* this PC's Resolution length (restored at the round end) */
    uint8_t *st = match_settings();
    if (!st) return;
    if (!g_res_settings) { g_res_settings = st; g_res_saved = *(uint32_t *)(st + 0x64); }
    *(uint32_t *)(st + 0x64) = len;
}
static void fhu_round_over(void) {              /* round end scene over: forget the hold */
    InterlockedExchange(&g_fhu_hold, 0);
    InterlockedExchange(&g_fhu_rx_hold, 0);
}

static int api_hold_round(int hold) {
    if (g_link_role == 2) return 0;             /* host only */
    uint32_t start = fhu_res_start();
    if (!start) return 0;                       /* no round end right now */
    if (hold) {
        if (g_fhu_hold == 1 && g_fhu_hold_start == start) return 1;
        g_fhu_hold_start = start;
        fhu_res_set(3600000);
        InterlockedExchange(&g_fhu_hold, 1);
        conlog("~ mods api: round held (resolution start %u)", start);
    } else {
        if (g_fhu_hold != 1 || g_fhu_hold_start != start) return 0;
        uint32_t now = (uint32_t)(*(int64_t *)(g_game_base + 0x4494758) / 1000);
        uint32_t len = now - start + 1500;
        g_fhu_rel_len = len;
        fhu_res_set(len);
        InterlockedExchange(&g_fhu_hold, 2);
        conlog("~ mods api: round released (length %u)", len);
    }
    return 1;
}

/* client: apply what the host asked for once this PC's own Resolution with that start is there */
static void fhu_hold_tick(void) {
    LONG rx = g_fhu_rx_hold;
    if (!rx || g_link_role != 2) return;
    uint32_t start = fhu_res_start();
    if (!start || start != g_fhu_rx_start) return;
    static uint32_t done_start, done_len;
    uint32_t len = rx == 1 ? 3600000 : g_fhu_rx_len;
    if (done_start == start && done_len == len) return;
    done_start = start; done_len = len;
    fhu_res_set(len);
    conlog("~ mods api: host's round %s (resolution start %u, length %u)", rx == 1 ? "hold" : "release", start, len);
}

/* ---- LAN ------------------------------------------------------------------------------------- */
static char g_fhu_mode[48];                     /* the game mode ("" = normal) */
static void fhu_mode_set(const char *name, int from_host);
static void fhu_self_handle(const char *t, uint32_t ip);
static volatile LONG g_selfmods;                /* host: fh_selfmods */

#include "lancheck.c"                          /* are version and mods the same on all PCs */
static int ml_own_on(void);                     /* mixlooks.c: the host's Mixed looks switch, for everyone */
static void ml_host_says(int on);
static void apo_link(const char *t, uint32_t ip);      /* apollyon.c */

static void fhu_link_periodic(void) {           /* link thread: host, every second and every 150 ms */
    if (g_link_role) {
        static ULONGLONG last_same; static char all[1400];
        if (GetTickCount64() - last_same >= 2000) { last_same = GetTickCount64(); link_send_all(all, lc_say(all, sizeof(all))); }
    }
    static ULONGLONG last_sh;
    if (GetTickCount64() - last_sh >= 1000) { last_sh = GetTickCount64(); sthero_send(); or_send(); }
    diffver_send();
    if (g_link_role == 2) return;
    char m[200];
    if (g_link_role == 1 && g_match_no) link_send_all(m, snprintf(m, sizeof(m), "FHU1|NEWM|%ld", (long)g_match_no));
    static ULONGLONG last_mode;
    ULONGLONG now = GetTickCount64();
    if (now - last_mode >= 1000) {
        last_mode = now;
        int k = snprintf(m, sizeof(m), "FHU1|MODE|%s", g_fhu_mode);
        link_send_all(m, k);
        link_send_all(m, snprintf(m, sizeof(m), "FHU1|SELF|%d", (int)g_selfmods));
        link_send_all(m, snprintf(m, sizeof(m), "FHU1|NOST|%d", (int)g_mods_nostory));
        link_send_all(m, snprintf(m, sizeof(m), "FHU1|LOOKS|%d", ml_own_on()));
        ftune_send();
        bk_link_send();
        sold_send();
    }
    rules_send();
    fal_send();
    pl_send();
    fl_send();
    LONG h = g_fhu_hold;
    if (h == 1) link_send_all(m, snprintf(m, sizeof(m), "FHU1|HOLD|%u", g_fhu_hold_start));
    else if (h == 2) link_send_all(m, snprintf(m, sizeof(m), "FHU1|REL|%u|%u", g_fhu_hold_start, g_fhu_rel_len));
}

/* returns 1 if the message was the API's */
static int fhu_link_handle(const char *t, uint32_t ip) {
    if (!strncmp(t, "M|", 2)) {
        const char *ch = t + 2, *bar = strchr(ch, '|');
        if (!bar || bar - ch >= 48) return 1;
        char chan[48];
        memcpy(chan, ch, bar - ch);
        chan[bar - ch] = 0;
        uint8_t data[FHU_LAN_MAX];
        int n = 0;
        for (const char *h = bar + 1; h[0] && h[1] && n < FHU_LAN_MAX; h += 2) {
            unsigned v;
            if (sscanf(h, "%2x", &v) != 1) break;
            data[n++] = (uint8_t)v;
        }
        int from_host = g_link_role == 2 && ip == g_hmods_ip;
        fhu_post(FHU_EV_LAN, from_host, 0, 0, chan, data, n);
        return 1;
    }
    if (!strncmp(t, "DIFFVER|", 8)) { diffver_recv(); return 1; }
    if (!strncmp(t, "SAME|", 5)) { lc_recv(t + 5); return 1; }
    if (!strncmp(t, "NEWM|", 5)) { if (g_link_role == 2) match_host_says(atol(t + 5)); return 1; }
    if (match_old()) {                           /* these are still the ones of the match before */
        static const char *const lists[] = { "FTR|", "FTU|", "FSET|", "CARRY|", "PROP|", "SOLD|", "JUMP|", "SAY|", "SH|", "WIN|", "HOLD|", "REL|" };
        for (int i = 0; i < (int)(sizeof(lists) / sizeof(lists[0])); i++) if (!strncmp(t, lists[i], strlen(lists[i]))) return 1;
    }
    if (!strncmp(t, "MODE|", 5)) {
        if (g_link_role == 2) fhu_mode_set(t + 5, 1);
        return 1;
    }
    if (!strncmp(t, "SELF|", 5)) {
        if (g_link_role == 2) InterlockedExchange(&g_host_selfmods, t[5] == '1');
        return 1;
    }
    if (!strncmp(t, "NOST|", 5)) { if (g_link_role == 2) InterlockedExchange(&g_host_nostory, t[5] == '1'); return 1; }
    if (!strncmp(t, "LOOKS|", 6)) { ml_host_says(t[6] == '1'); return 1; }
    if (!strncmp(t, "ORN|", 4)) { or_recv(t + 4); return 1; }
    if (!strncmp(t, "CARRY|", 6)) { if (g_link_role == 2) fal_recv(t + 6); return 1; }
    if (!strncmp(t, "APO", 3)) { apo_link(t + 3, ip); return 1; }
    if (!strncmp(t, "OLD", 3)) { om_link(t + 3, ip); return 1; }
    if (!strncmp(t, "SHERO|", 6)) { sthero_recv(t + 6); return 1; }
    if (!strncmp(t, "SWAIT|", 6)) { sw_recv(t + 6); return 1; }
    if (!strncmp(t, "PROP|", 5)) { if (g_link_role == 2) pl_recv(t + 5); return 1; }
    if (!strncmp(t, "PROPOK|", 7)) { if (g_link_role != 2) pl_recv_ok(t + 7, ip); return 1; }
    if (!strncmp(t, "MOVEON|", 7)) { if (g_link_role == 2) mvg_recv(t + 7); return 1; }
    if (!strncmp(t, "MOVEOK|", 7)) { if (g_link_role != 2) mvg_recv(t + 7); return 1; }
    if (!strncmp(t, "CARRYOK|", 8)) { if (g_link_role != 2) fal_recv_ok(t + 8, ip); return 1; }
    if (!strncmp(t, "SOLD|", 5)) { if (g_link_role == 2) sold_recv(t + 5); return 1; }
    if (!strncmp(t, "BOTHAVE|", 8)) { if (g_link_role != 2) bk_link_have(t + 8, ip); return 1; }
    if (!strncmp(t, "BOTKIND|", 8)) { if (g_link_role == 2) bk_link_recv(t + 8); return 1; }
    if (!strncmp(t, "RULES|", 6)) { if (g_link_role == 2) rules_recv(t + 6); return 1; }
    if (g_link_role == 2 && (!strncmp(t, "FTR|", 4) || !strncmp(t, "FTU|", 4))) { fl_recv(t); return 1; }
    if (g_link_role == 2 && !strncmp(t, "FSET|", 5)) { ftune_recv(t + 5); return 1; }
    if (g_link_role == 2 && !strncmp(t, "JUMP|", 5)) { jump_recv(t + 5); return 1; }
    if (g_link_role == 2 && !strncmp(t, "SAY|", 4)) { say_recv(t + 4); return 1; }
    if (g_link_role == 2 && !strncmp(t, "WIN|", 4)) { win_recv(t + 4); return 1; }
    if (g_link_role == 2 && !strncmp(t, "SH|", 3)) { sh_recv(t + 3); return 1; }
    if (!strncmp(t, "SELFREQ|", 8)) { fhu_self_handle(t + 8, ip); return 1; }
    if (!strncmp(t, "HOLD|", 5) || !strncmp(t, "REL|", 4)) {
        if (g_link_role != 2) return 1;
        unsigned st = 0, len = 0;
        if (t[0] == 'H' && sscanf(t + 5, "%u", &st) == 1) {
            if (g_fhu_rx_hold != 2 || g_fhu_rx_start != st) { g_fhu_rx_start = st; InterlockedExchange(&g_fhu_rx_hold, 1); }
        } else if (t[0] == 'R' && sscanf(t + 4, "%u|%u", &st, &len) == 2) {
            g_fhu_rx_start = st; g_fhu_rx_len = len;
            InterlockedExchange(&g_fhu_rx_hold, 2);
        }
        return 1;
    }
    return 0;
}

static int api_lan_send(const char *channel, const void *data, int len) {
    if (!channel || !channel[0] || strlen(channel) >= 48 || strchr(channel, '|') || len < 0 || len > FHU_LAN_MAX) return 0;
    char m[1500];
    int k = snprintf(m, sizeof(m), "FHU1|M|%s|", channel);
    const uint8_t *d = (const uint8_t *)data;
    for (int i = 0; i < len && k < (int)sizeof(m) - 3; i++) k += snprintf(m + k, sizeof(m) - k, "%02x", d[i]);
    link_send_all(m, k);
    return 1;
}

/* ---- fh_selfmods: players give themselves modifiers in the host's match ------------------------
 * Host: g_selfmods (fh_selfmods 1/0, saved in offline.ini [mods] selfmods), sent as "FHU1|SELF|n"
 * every second. A PC that joined: fh_mods add/remove (and API give_modifier for its own name) in the
 * match go to the host as "FHU1|SELFREQ|<id>|<op>|<entry>" (target forced to the asker's own name);
 * the host schedules them like its own changes (every PC gets them). Simple trust, by design. */
static void fhu_selfmods_set(int on) {
    InterlockedExchange(&g_selfmods, on ? 1 : 0);
    char path[MAX_PATH];
    mod_file(path, "offline.ini");
    WritePrivateProfileStringA("mods", "selfmods", on ? "1" : "0", path);
}
static int fhu_self_request(const struct fhmod *mp, int op, char *msg, size_t n) {
    struct fhmod m = *mp;
    const char *me = g_player_name[0];
    if (!me[0]) { snprintf(msg, n, "Set your player name first (OfflineTool, Settings)."); return 0; }
    m.who = FHM_NAMED;
    snprintf(m.target, sizeof(m.target), "%s", me);
    char e[200], out[300];
    link_fmt_entry(e, sizeof(e), &m);
    static unsigned seq;
    unsigned id = (GetTickCount() << 8) ^ (++seq);
    int k = snprintf(out, sizeof(out), "FHU1|SELFREQ|%u|%d|%s", id, op, e);
    link_send_all(out, k);
    link_send_all(out, k);                      /* twice: the host takes each request once */
    snprintf(msg, n, "Asked the host to %s %s (level %d) for you.", op == FHE_ADD ? "add" : "remove", m.name, m.level + 1);
    conlog("~ mods: %s", msg);
    return 1;
}
static void fhu_self_handle(const char *t, uint32_t ip) {   /* host: "SELFREQ|id|op|entry" */
    if (g_link_role == 2) return;
    unsigned id = 0;
    int op = 0, used = 0;
    if (sscanf(t, "%u|%d|%n", &id, &op, &used) < 2 || !used || (op != FHE_ADD && op != FHE_REMOVE)) return;
    static struct { unsigned id; uint32_t ip; } seen[32];
    static int ns;
    for (int i = 0; i < 32; i++) if (seen[i].id == id && seen[i].ip == ip) return;
    seen[ns].id = id; seen[ns].ip = ip; ns = (ns + 1) % 32;
    struct fhmod m;
    if (!link_parse_entry(t + used, &m, NULL) || m.who != FHM_NAMED || !m.target[0]) return;
    if (!g_selfmods) { conlog("~ mods: %s asked for %s, fh_selfmods is off", m.target, m.name); return; }
    if (!mods_in_match()) return;
    mod_desc(&m);
    if (mods_schedule(&m, op)) conlog("~ mods: fh_selfmods: %s %s for %s", op == FHE_ADD ? "add" : "remove", m.name, m.target);
}

/* ---- game modes ------------------------------------------------------------------------------ */
struct fhu_gm { char name[48]; char desc[160]; };
static struct fhu_gm g_fhu_gm[16];
static int g_fhu_gmn;

static void fhu_mode_set(const char *name, int from_host) {
    char nm[48];
    snprintf(nm, sizeof(nm), "%s", name ? name : "");
    if (!_stricmp(nm, "off") || !_stricmp(nm, "normal") || !_stricmp(nm, "none")) nm[0] = 0;
    if (!strcmp(nm, g_fhu_mode)) return;
    snprintf(g_fhu_mode, sizeof(g_fhu_mode), "%s", nm);
    conlog("~ mods api: game mode %s%s", nm[0] ? nm : "normal", from_host ? " (from the host)" : "");
    fhu_post(FHU_EV_GAMEMODE, 0, 0, 0, nm, NULL, 0);
}

static int api_add_gamemode(const char *name, const char *desc) {
    if (!name || !name[0] || strlen(name) >= 48 || strchr(name, ' ') || strchr(name, '|') || g_fhu_gmn >= 16) return 0;
    for (int i = 0; i < g_fhu_gmn; i++) if (!_stricmp(g_fhu_gm[i].name, name)) return 1;
    snprintf(g_fhu_gm[g_fhu_gmn].name, sizeof(g_fhu_gm[0].name), "%s", name);
    snprintf(g_fhu_gm[g_fhu_gmn].desc, sizeof(g_fhu_gm[0].desc), "%s", desc ? desc : "");
    g_fhu_gmn++;
    return 1;
}
static const char *api_gamemode(void) { return g_fhu_mode; }
/* for the in-game tool: the mods' game modes. i >= 0 the name and description of one; -2 the name of the one that is on; returns how many there are */
int fhx_gamemode(int i, char *name, int nn, char *desc, int dn) {
    if (i == -2 && name) snprintf(name, nn, "%s", g_fhu_mode);
    if (i >= 0 && i < g_fhu_gmn) { if (name) snprintf(name, nn, "%s", g_fhu_gm[i].name); if (desc) snprintf(desc, dn, "%s", g_fhu_gm[i].desc); }
    return g_fhu_gmn;
}

/* fh_gamemode [name|off]: the host's choice; on a PC that joined, it shows the host's */
static void fhu_gamemode_cmd(void *console, const char *a) {
    char msg[600];
    while (*a == ' ') a++;
    if (!*a) {
        int k = snprintf(msg, sizeof(msg), "Game mode: %s.", g_fhu_mode[0] ? g_fhu_mode : "normal");
        for (int i = 0; i < g_fhu_gmn && k < (int)sizeof(msg) - 60; i++) k += snprintf(msg + k, sizeof(msg) - k, "%s%s", i ? ", " : " There are: ", g_fhu_gm[i].name);
        if (!g_fhu_gmn) snprintf(msg + k, sizeof(msg) - k, " No mod adds one.");
        console_print(console, msg);
        return;
    }
    if (g_link_role == 2) { console_print(console, "In someone else's session the host sets the game mode."); return; }
    char nm[48];
    int n = 0;
    while (a[n] && a[n] != ' ' && n < 47) { nm[n] = a[n]; n++; }
    nm[n] = 0;
    int off = fh_is_off(nm) || !_stricmp(nm, "normal") || !_stricmp(nm, "none");
    int found = off;
    for (int i = 0; i < g_fhu_gmn && !found; i++)
        if (!_stricmp(g_fhu_gm[i].name, nm)) { snprintf(nm, sizeof(nm), "%s", g_fhu_gm[i].name); found = 1; }
    if (!found) { snprintf(msg, sizeof(msg), "No game mode \"%s\" (fh_gamemode lists them).", nm); console_print(console, msg); return; }
    fhu_mode_set(off ? "" : nm, 0);
    snprintf(msg, sizeof(msg), off ? "Game mode: normal." : "Game mode: %s, until you close the game", nm);
    console_print(console, msg);
}

/* ---- commands added by mods ----------------------------------------------------------------- */
struct fhu_cmdent { struct fh_cmd c; struct fh_arg arg; char name[48]; char help[200]; fhu_command_fn fn; void *user; };
static struct fhu_cmdent g_fhu_cmd[64];
static volatile LONG g_fhu_cmdn;

static int api_add_command(const char *name, const char *help, const char *args, fhu_command_fn fn, void *user) {
    if (!name || _strnicmp(name, "fh_", 3) || strlen(name) >= 48 || strchr(name, ' ') || !fn) return 0;
    for (size_t k = 0; k < sizeof(fh_cmds) / sizeof(fh_cmds[0]); k++)
        if (!_stricmp(fh_cmds[k].name, name)) return 0;          /* a built-in command */
    if (!_stricmp(name, "fh_gamemode") || !_stricmp(name, "fh_selfmods")) return 0;
    LONG n = g_fhu_cmdn;
    for (LONG i = 0; i < n; i++) if (!_stricmp(g_fhu_cmd[i].name, name)) return 0;
    if (n >= 64) return 0;
    struct fhu_cmdent *e = &g_fhu_cmd[n];
    snprintf(e->name, sizeof(e->name), "%s", name);
    snprintf(e->help, sizeof(e->help), "%s", help ? help : "");
    e->fn = fn; e->user = user;
    e->c.vtbl = fh_vtable; e->c.link[0] = e->c.link[1] = NULL;
    e->arg.kind = 0;
    snprintf(e->arg.name, sizeof(e->arg.name), "%s", args ? args : "");
    e->c.name = e->name; e->c.help = e->help; e->c.arg = (args && args[0]) ? &e->arg : NULL;   /* the console's hint, e.g. <name | off> */
    MemoryBarrier();
    InterlockedExchange(&g_fhu_cmdn, n + 1);
    return 1;
}

static int fhu_is_mod_command(const void *cmd) { return (const uint8_t *)cmd >= (const uint8_t *)g_fhu_cmd && (const uint8_t *)cmd < (const uint8_t *)g_fhu_cmd + sizeof(g_fhu_cmd); }
/* fh_register_commands: the mods' commands into the console list (autocomplete) */
static void fhu_register_mod_commands(void *console) {
    uint8_t *c = (uint8_t *)console;
    LONG n = g_fhu_cmdn;
    for (LONG k = 0; k < n; k++) {
        unsigned count = *(unsigned *)(c + 0x2b0) & 0x3fff;
        uint8_t **arr = *(uint8_t ***)(c + 0x2a8);
        int present = 0;
        for (unsigned i = 0; arr && i < count; i++) {
            uint32_t *name = arr[i] ? *(uint32_t **)arr[i] : NULL;
            if (name && !strcmp((const char *)name + 0xC, g_fhu_cmd[k].name)) present = 1;
        }
        if (present) continue;
        void **entry = calloc(1, 16);
        if (!entry) break;
        ((void (*)(void **, const char *))(g_game_base + 0x0030033C))(&entry[0], g_fhu_cmd[k].name);
        entry[1] = &g_fhu_cmd[k].c;
        ((void (*)(void *, void ***, int))(g_game_base + 0x0030DB04))(c + 0x2a8, (void ***)&entry, 0);
    }
}

static void *g_fhu_console;                     /* for api_print */
struct fhu_cmdcall { fhu_command_fn fn; const char *a; void *user; };
static void fhu_cmdcall_run(void *p) { struct fhu_cmdcall *c = p; c->fn(c->a, c->user); }
static void help_command(void *console, const char *a) {         /* fh_help [command] */
    static const char *const page[] = {
        "Match    fh_maxplayers  fh_teamsize  fh_humans  fh_bots  fh_startdelay  fh_mods  fh_selfmods  fh_afkkick  fh_closelobby  fh_allowdiffver",
        "Fight    fh_fighters  fh_teleport  fh_emote  fh_enemyemotes  fh_movelog  fh_spectate",
        "Heroes   fh_gear  fh_looks  fh_ornament  fh_move  fh_oldmoves  fh_npcmoves  fh_apollyon",
        "Modes    fh_arcade  fh_arcadecoop  fh_storycoop  fh_storyunlock  fh_gamemode  fh_prop",
        "Sound    fh_maxvoices  fh_soundlimits  fh_soundthreshold  fh_soundducking",
        "Other    fh_overlay  fh_menu  fh_menuscene  fh_modlist  fh_console  fh_consolekey  fh_devnames  fh_location" };
    char w[48] = "", m[400];
    sscanf(a ? a : "", "%47s", w);
    if (w[0]) {
        char n[56];
        snprintf(n, sizeof(n), "%s%s", _strnicmp(w, "fh_", 3) ? "fh_" : "", w);
        const struct fh_cmd *c = NULL;
        for (size_t i = 0; i < sizeof(fh_cmds) / sizeof(fh_cmds[0]) && !c; i++) if (!_stricmp(fh_cmds[i].name, n)) c = &fh_cmds[i];
        for (LONG i = 0; i < g_fhu_cmdn && !c; i++) if (!_stricmp(g_fhu_cmd[i].name, n)) c = &g_fhu_cmd[i].c;
        if (!c) { snprintf(m, sizeof(m), "No command '%s' (fh_help)", w); console_print(console, m); return; }
        int k = snprintf(m, sizeof(m), "%s", c->name);
        for (int i = 0; i < fh_vt_argc((struct fh_cmd *)c) && k < (int)sizeof(m) - 40; i++) k += snprintf(m + k, sizeof(m) - k, " <%s>", c->arg[i].name);
        console_print(console, m);
        snprintf(m, sizeof(m), "  %s", c->help);
        console_print(console, m);
        return;
    }
    for (size_t i = 0; i < sizeof(page) / sizeof(page[0]); i++) console_print(console, page[i]);
    int k = snprintf(m, sizeof(m), "Mods    ");
    for (LONG i = 0; i < g_fhu_cmdn && k < (int)sizeof(m) - 60; i++) k += snprintf(m + k, sizeof(m) - k, " %s ", g_fhu_cmd[i].name);
    if (g_fhu_cmdn) console_print(console, m);
    console_print(console, "fh_help <command> = what it does. A command alone shows its value.");
}
static void modlist_command(void *console, const char *a) {      /* fh_modlist */
    char m[400];
    (void)a;
    static char all[4000];
    int k = snprintf(all, sizeof(all), "Mods: "), on = 0;
    for (LONG i = 0; i < g_mg_n && k < (int)sizeof(all) - 80; i++) if (!g_mg[i].off) k += snprintf(all + k, sizeof(all) - k, "%s%s", on++ ? ", " : "", g_mg[i].name);
    console_print(console, on ? all : "No mods loaded");
    for (LONG i = 0; i < g_mg_n; i++) if (g_mg[i].off) {
        snprintf(m, sizeof(m), "Crashed: %s (%s)", g_mg[i].name, g_mg[i].why);
        console_print(console, m);
    }
}
/* fh_command: 1 = it was fh_gamemode or a mod's command */
static int fhu_try_command(void *console, const char *line) {
    const char *a;
    g_fhu_console = console;
    if ((a = fh_word(line, "fh_gamemode"))) { fhu_gamemode_cmd(console, a); return 1; }
    if ((a = fh_word(line, "fh_selfmods"))) {
        int v = fh_bool_arg(a);
        if (v >= 0) fhu_selfmods_set(v);
        if (g_link_role == 2)
            console_print(console, g_host_selfmods ? "This host lets you give yourself modifiers (fh_mods add <name>)."
                                                   : "This host doesn't let you give yourself modifiers.");
        else
            console_print(console, g_selfmods ? "fh_selfmods 1: players can give themselves modifiers (saved)"
                                              : "fh_selfmods 0: only the host gives modifiers (saved)");
        return 1;
    }
    LONG n = g_fhu_cmdn;
    for (LONG i = 0; i < n; i++)
        if ((a = fh_word(line, g_fhu_cmd[i].name))) {
            while (*a == ' ') a++;
            struct fhu_cmdcall cc = { g_fhu_cmd[i].fn, a, g_fhu_cmd[i].user };
            char what[80];
            snprintf(what, sizeof(what), "its command %s", g_fhu_cmd[i].name);
            fhx_guard_call((const void *)cc.fn, what, fhu_cmdcall_run, &cc);
            return 1;
        }
    return 0;
}

/* ---- the api table --------------------------------------------------------------------------- */
static void api_log(const char *fmt, ...) {
    char b[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    conlog("~ mod: %s", b);
}
static void api_print(const char *text) {
    void *c = g_fhu_console ? g_fhu_console : g_console_obj;
    if (c && text) console_print(c, text);
}
static int api_on(int type, fhu_event_fn fn, void *user) {
    if (type <= 0 || type >= FHU_EV_COUNT || !fn || g_fhu_hn >= 256) return 0;
    g_fhu_h[g_fhu_hn].type = type; g_fhu_h[g_fhu_hn].fn = fn; g_fhu_h[g_fhu_hn].user = user;
    g_fhu_hn++;
    InterlockedExchange(&g_fhu_want[type], 1);
    return 1;
}
static int api_is_host(void) { return g_link_role != 2; }
static int api_in_match(void) { return mods_in_match(); }
static const char *api_local_name(void) { return g_player_name[0]; }
static int api_players(fhu_player *out, int max) {
    const char *me = api_local_name();
    AcquireSRWLockShared(&g_fhu_pl_lock);
    int n = g_fhu_pln;
    for (int i = 0; out && i < n && i < max; i++) {
        snprintf(out[i].name, sizeof(out[i].name), "%s", g_fhu_pl[i].name);
        out[i].team = g_fhu_pl[i].team;
        out[i].is_bot = g_fhu_pl[i].bot;
        out[i].is_local = !g_fhu_pl[i].bot && me[0] && !_stricmp(g_fhu_pl[i].name, me);
    }
    ReleaseSRWLockShared(&g_fhu_pl_lock);
    return n;
}
static int api_local_team(void) {
    fhu_player p[FHU_PL_MAX];
    int n = api_players(p, FHU_PL_MAX);
    for (int i = 0; i < n && i < FHU_PL_MAX; i++) if (p[i].is_local) return p[i].team;
    return 0;
}
static int api_round_number(void) { return (int)g_fhu_round; }
static int api_round_wins(int team) { return team >= 1 && team <= 4 ? (int)g_fhu_wins[team] : 0; }
static int api_modifier_find(uint64_t id, fhu_modifier *out) {
    int n = overlay_modifier_count();
    fhu_modifier m;
    for (int i = 0; i < n; i++)
        if (overlay_modifier_get(i, &m) && m.id == id) { if (out) *out = m; return 1; }
    return 0;
}

static void api_target(const char *target, struct fhmod *m) {
    const char *t = target ? target : "all";
    if (!_stricmp(t, "all") || !t[0]) m->who = FHM_ALL;
    else if (!_stricmp(t, "players")) m->who = FHM_PLAYERS;
    else if (!_stricmp(t, "bots")) m->who = FHM_BOTS;
    else if (!_stricmp(t, "team1")) m->who = FHM_TEAM1;
    else if (!_stricmp(t, "team2")) m->who = FHM_TEAM2;
    else if (!_stricmp(t, "team3")) m->who = FHM_TEAM3;
    else if (!_stricmp(t, "team4")) m->who = FHM_TEAM4;
    else { m->who = FHM_NAMED; snprintf(m->target, sizeof(m->target), "%s", t); }
}
/* version 8: src/features/fightinfo.c */
static uint8_t *api_fighter(const char *name) {  /* a hero's fighter by name, NULL = not in the match (now) */
    uint8_t *f = NULL;
    if (!name || !mods_in_match()) return NULL;
    AcquireSRWLockShared(&g_fhu_pl_lock);
    for (int i = 0; i < g_fhu_pln; i++) if (!_stricmp(g_fhu_pl[i].name, name)) { f = g_fhu_pl[i].fighter; break; }
    ReleaseSRWLockShared(&g_fhu_pl_lock);
    return fi_is_fighter(f) ? f : NULL;
}
static int api_player_info(const char *name, fhu_player_info *out) {
    uint8_t *f = api_fighter(name);
    if (!f || !out || out->size < 8) return 0;
    fi_info(f, out);
    return 1;
}
static int api_player_feat(const char *name, int slot, fhu_feat *out) {
    uint8_t *f = api_fighter(name), *d = f ? fi_feat_at(f, slot - 1) : NULL;
    if (!d || !out) return 0;
    fi_feat_fill(out, d);
    out->slot = slot;
    loc_text(out->text_id, out->name, sizeof(out->name));
    return 1;
}
static int api_add_energy(const char *target, int what, float amount) {
    if (g_link_role == 2 || !(amount > -100000.0f && amount < 100000.0f)) return 0;
    struct fhmod m;
    memset(&m, 0, sizeof(m));
    api_target(target, &m);
    return fi_hp_schedule(&m, what, amount, NULL);
}
static int api_add_health(const char *target, float amount) { return api_add_energy(target, 1, amount); }
static int api_add_stamina(const char *target, float amount) { return api_add_energy(target, 2, amount); }
static int api_teleport(const char *name, float x, float y, float z) {
    uint8_t *f = api_fighter(name);
    float p[3] = { x, y, z };
    if (!f || !(fabsf(x) < 10000 && fabsf(y) < 10000 && fabsf(z) < 10000)) return 0;
    if (fi_kind(f) == 1) return fi_match_event(f, FI_EV_TELEPORT, 0, p);
    if (g_link_role == 2) return 0;              /* the game's event only finds players: bots by our own schedule */
    struct fhmod m;
    memset(&m, 0, sizeof(m));
    m.who = FHM_NAMED;
    snprintf(m.target, sizeof(m.target), "%s", name);
    return fi_hp_schedule(&m, 3, 0, p);
}
static int api_kill(const char *name) { uint8_t *f = api_fighter(name); return f && fi_match_event(f, FI_EV_KILL, 0, NULL); }
/* version 9: a fallen hero comes back a second later at one of his start places, also in modes without respawns (fightinfo.c fi_hp_tick, what 4:
 * on every PC in the same simulation step). Host only */
static int api_respawn(const char *name) {
    fhu_player_info o = { sizeof(o) };
    if (g_link_role == 2 || !api_player_info(name, &o) || o.alive) return 0;
    struct fhmod m;
    memset(&m, 0, sizeof(m));
    m.who = FHM_NAMED;
    snprintf(m.target, sizeof(m.target), "%s", name);
    return fi_hp_schedule(&m, 4, 1, NULL);
}
static int api_set_health(const char *name, float percent) {
    uint8_t *f = api_fighter(name);
    uint8_t *hp = f ? fi_part(f, 0x38) : NULL;             /* the game's message stands a fallen one up again, half alive: not with this */
    return hp && *(int *)(hp + 0x10) > *(int *)(hp + 0x18) && percent >= 0 && percent <= 100 && fi_match_event(f, FI_EV_SET_HEALTH, percent, NULL);
}
static int api_set_stamina(const char *name, float percent) {
    uint8_t *f = api_fighter(name);
    return f && percent >= 0 && percent <= 100 && fi_match_event(f, FI_EV_SET_STAMINA, percent, NULL);
}
static int api_set_timer(int seconds) { return seconds >= 0 && seconds < 36000 && fi_match_event(NULL, FI_EV_TIMER, (float)seconds, NULL); }
/* a command's text in which full names of players with a space ("[BOT]Fire 18") are one word: a 1 for the space, which fi_name_like takes back */
static const char *fi_names_whole(const char *a, char *o, size_t len, const fhu_player *p, int n) {
    snprintf(o, len, "%s", a ? a : "");
    for (char *s = o; *s; s++) {
        size_t best = 0;
        if (s != o && s[-1] != ' ') continue;
        for (int i = 0; i < n; i++) { size_t k = strlen(p[i].name); if (k > best && strchr(p[i].name, ' ') && !_strnicmp(s, p[i].name, k) && (!s[k] || s[k] == ' ')) best = k; }
        for (size_t i = 0; i < best; i++) if (s[i] == ' ') s[i] = 1;
    }
    return o;
}
static const char *fi_name_like(const char *text, fhu_player *p, int n) {    /* a player by his name or a part of it ("me" = you) */
    char part[64];
    if (!_stricmp(text, "me")) return api_local_name();
    snprintf(part, sizeof(part), "%s", text);
    for (char *s = part; *s; s++) if (*s == 1) *s = ' ';
    size_t k = strlen(part);
    for (int i = 0; i < n; i++) if (!_stricmp(p[i].name, part)) return p[i].name;
    for (int i = 0; k && i < n; i++) for (const char *s = p[i].name; *s; s++) if (!_strnicmp(s, part, k)) return p[i].name;
    return NULL;
}
static void timer_command(void *console, const char *a) {
    int s = a && a[0] ? atoi(a) : -1;
    console_print(console, s >= 0 && api_set_timer(s) ? "fh_timer: set" : "fh_timer <seconds>: the round's time, in a match, on the host (developer)");
}
static void teleport_command(void *console, const char *a) {     /* fh_teleport <who> <x> <y> <z> | <who> to <whom> */
    fhu_player p[FHU_PL_MAX];
    char who[48] = "", whom[48] = "", m[200], b[200];
    float x = 0, y = 0, z = 0;
    int n = mods_in_match() ? api_players(p, FHU_PL_MAX) : 0, ok = 0;
    if (n > FHU_PL_MAX) n = FHU_PL_MAX;
    a = fi_names_whole(a, b, sizeof(b), p, n);
    if (!n) { console_print(console, "fh_teleport: only in a match"); return; }
    if (sscanf(a ? a : "", "%47s to %47s", who, whom) == 2) {
        const char *f = fi_name_like(who, p, n), *t = fi_name_like(whom, p, n);
        fhu_player_info o = { sizeof(o) };
        if (f && t && api_player_info(t, &o)) {                  /* 1.5 m in front of him */
            float r = o.heading * 3.14159265f / 180.0f;
            ok = api_teleport(f, o.x + 1.5f * sinf(r), o.y + 1.5f * cosf(r), o.z + 0.1f);
            snprintf(m, sizeof(m), ok ? "fh_teleport: %s to %s" : "fh_teleport: not possible now (only the host can)", f, t);
        } else snprintf(m, sizeof(m), "fh_teleport: nobody with that name (fh_fighters)");
    } else if (sscanf(a ? a : "", "%47s %f %f %f", who, &x, &y, &z) == 4) {
        const char *f = fi_name_like(who, p, n);
        ok = f && api_teleport(f, x, y, z);
        snprintf(m, sizeof(m), ok ? "fh_teleport: %s to %.1f %.1f %.1f" : f ? "fh_teleport: not possible now (only the host can)" : "fh_teleport: nobody with that name (fh_fighters)", f ? f : "", x, y, z);
    } else snprintf(m, sizeof(m), "Usage: fh_teleport <who> to <whom> | <who> <x> <y> <z>   (who = part of a name, or me)");
    console_print(console, m);
}
static void respawn_command(void *console, const char *a) {      /* fh_respawn <who> (developer) */
    fhu_player p[FHU_PL_MAX];
    char m[120];
    int n = mods_in_match() ? api_players(p, FHU_PL_MAX) : 0;
    const char *f = a && a[0] && n ? fi_name_like(a, p, n > FHU_PL_MAX ? FHU_PL_MAX : n) : NULL;
    snprintf(m, sizeof(m), !f ? "Usage: fh_respawn <who> (in a match; who = part of a name, or me)" : api_respawn(f) ? "fh_respawn: %s comes back" : "fh_respawn: %s hasn't fallen (or you aren't the host)", f ? f : "");
    console_print(console, m);
}
static int api_play_emote(int emote);            /* emotes.c */
static int api_emote_list(const char *player, fhu_emote_info *out, int max);
static int api_play_emote_id(uint64_t id);
static int api_load_emote(uint64_t id);
static int api_fighting(void) { return fhx_fighting(); }
#include "rules.c"                               /* rule, fh_rule */
#include "hud.c"                                 /* the game's own HUD: hud_show, hud_text, hud_score, hud_side, fh_hud */
#include "ffa.c"                                 /* free_for_all, start_places, fh_ffa */
#include "camera.c"                              /* to_screen, marker */
#include "props.c"                               /* objects put into the match, fh_prop */
#include "boosts.c"                              /* boosts, boost_move, fh_boosts */
#include "featgive.c"                            /* give_feat, feat_get, feat_find, fh_feat */
#include "featsound.c"                           /* the sounds of feats a hero doesn't bring along */
#include "fighters.c"                            /* one fighter: his rules, a disguise, outlines, voices; share, end_round ... */
#include "keep.c"                                /* what they remember, when the fight goes back a few steps */
#include "fxpool.c"                              /* effects that would be missing after some matches */
#include "modview.c"                             /* which modifiers a fighter has, their pictures over him */
static void fighters_command(void *console, const char *a) {
    (void)a;
    fhu_player p[FHU_PL_MAX];
    char b[300];
    int n = mods_in_match() ? api_players(p, FHU_PL_MAX) : 0;
    if (!n) { console_print(console, "fh_fighters: not in a match"); return; }
    for (int i = 0; i < n && i < FHU_PL_MAX; i++) {
        fhu_player_info o = { sizeof(o) };
        if (!api_player_info(p[i].name, &o)) { snprintf(b, sizeof(b), "%s: not here now", p[i].name); console_print(console, b); continue; }
        snprintf(b, sizeof(b), "%s  team %d%s  HP %.0f/%.0f  ST %.0f/%.0f  at %.1f %.1f %.1f  K %d  D %d  soldiers %d",
                 p[i].name, p[i].team, o.alive ? "" : "  dead", o.health, o.max_health, o.stamina, o.max_stamina, o.x, o.y, o.z, o.kills, o.deaths, o.soldier_kills);
        console_print(console, b);
        if (p[i].is_bot) continue;
        int k = snprintf(b, sizeof(b), "    feats: "), fn = 0;
        for (int s = 1; s <= 4 && k < (int)sizeof(b) - 70; s++) {
            fhu_feat ft;
            if (api_player_feat(p[i].name, s, &ft)) k += snprintf(b + k, sizeof(b) - k, "%s%s", fn++ ? ", " : "", ft.name[0] ? ft.name : "?");
        }
        if (fn) console_print(console, b);
    }
}

/* target: name | team1-4 | all | players | bots; level 1-3. In a match: this match only (not added
 * to the list for later matches), on every PC 1 s later. Outside a match: added to the list. */
static int api_give_modifier(const char *target, uint64_t id, int level, char *msg, int msg_len) {
    char tmp[200];
    if (!msg || msg_len <= 0) { msg = tmp; msg_len = sizeof(tmp); }
    fhu_modifier mi;
    if (!api_modifier_find(id, &mi)) { snprintf(msg, msg_len, "Unknown modifier %llu.", (unsigned long long)id); return 0; }
    if (g_link_role == 2) {                     /* a PC that joined: only for yourself, if the host allows */
        const char *t0 = target ? target : "";
        if (g_host_selfmods && mods_in_match() && g_player_name[0][0] && !_stricmp(t0, g_player_name[0])) {
            struct fhmod r;
            memset(&r, 0, sizeof(r));
            r.id = id;
            r.level = (level < 1 ? 1 : level > 3 ? 3 : level) - 1;
            snprintf(r.name, sizeof(r.name), "%s", mi.title);
            return fhu_self_request(&r, FHE_ADD, msg, (size_t)msg_len);
        }
        snprintf(msg, msg_len, g_host_selfmods ? "Here you can only give yourself modifiers, during the match."
                                               : "Only the host can give modifiers (unless the host turns on fh_selfmods).");
        return 0;
    }
    struct fhmod m;
    memset(&m, 0, sizeof(m));
    m.id = id;
    m.level = (level < 1 ? 1 : level > 3 ? 3 : level) - 1;
    snprintf(m.name, sizeof(m.name), "%s", mi.title);
    api_target(target, &m);
    if (mods_in_match()) {
        if (!mod_desc(&m)) { snprintf(msg, msg_len, "%s isn't loaded in this match.", m.name); return 0; }
        if (!mods_schedule(&m, level == 0 ? FHE_REMOVE : FHE_ADD)) { snprintf(msg, msg_len, "Too many modifier changes in this match."); return 0; }
        snprintf(msg, msg_len, "%s (level %d) for %s in 1 second.", m.name, m.level + 1, mods_target_text(&m));
        conlog("~ mods api: %s %s", level == 0 ? "take away" : "give", msg);
        return 1;
    }
    return mods_add_entry(&m, msg, (size_t)msg_len);
}

static void api_ui_sound(int which) { fhx_ui_sound(which); }
static int api_add_screen(const char *name, fhu_screen_fn draw, void *user) { return overlay_add_screen(name, draw, user); }
static int api_open_screen(const char *name) { return overlay_open_screen(name); }
static void api_close_screen(void) { overlay_close_screen(); }
static const char *api_screen(void) { return overlay_screen(); }

/* moves (version 2): src/moves/moveapi.c */
static int api_move_find(const char *hero, const char *move, uint64_t *id) {
    uint64_t v = mvdb_lookup(hero, move);
    if (id) *id = v;
    return v != 0;
}
static const char *api_move_name(uint64_t id) { const char *n = mvdb_name(id); return n[0] ? n : mvx_name(id); }   /* emotes, executions ... too */
static const char *api_move_hero(uint64_t id) { return mvdb_hero_of(id); }
static int api_move_set(uint64_t id, const char *field, float v) { return mv_mod_set(id, field, v); }
static int api_move_unset(uint64_t id, const char *field) { return mv_mod_unset(id, field); }
static int api_move_get(uint64_t id, const char *field, float *v) {
    float t;
    int ok = field && mv_value_now(id, mv_field_find(field), &t);
    if (ok && v) *v = t;
    return ok;
}
static int api_move_anim(uint64_t id, uint64_t src) { return mv_mod_anim(id, src); }
static void api_move_clear(void) { mv_mod_clear(); }
static int api_move_default(uint64_t id, const char *field, float *v) {
    float t;
    int ok = field && mv_value_default(id, mv_field_find(field), &t);
    if (ok && v) *v = t;
    return ok;
}
static int api_move_list(const char *hero, int attacks_only, uint64_t *ids, int max) { return mvdb_moves_of(hero, attacks_only, ids, max); }
static const char *api_hero_at(int i) { return mvdb_hero_at(i); }

static uint64_t api_player_move(const char *name);   /* version 3, below */
/* version 4: added links (src/moves/movelink.c) */
static int api_move_link(uint64_t id, uint64_t tmpl, int k, int start, int end) { return mv_mod_link(id, tmpl, k, start, end); }
static int api_move_unlink(uint64_t id, uint64_t tmpl, int k) { return mv_mod_unlink(id, tmpl, k); }
static int api_move_links(uint64_t id, uint64_t *targets, int max) { return mv_mod_links(id, targets, max); }
static int api_move_add_feint(uint64_t id) { return mv_mod_add_feint(id); }
static int api_move_add_feints(const char *hero) { return mv_mod_add_feints(hero); }
/* version 6 */
static int api_move_replace(uint64_t id, uint64_t src) { return mv_mod_replace(id, src); }
static int api_image_load(const char *file) { return overlay_image_load(file); }
static int api_image_size(int img, int *w, int *h) { return overlay_image_size(img, w, h); }
static int api_command(const char *line) {      /* version 7: the console's own queue (game_console), like typed */
    if (!line || !line[0] || strlen(line) > 500) return 0;
    int ok = game_console_try(line);
    conlog(ok ? "~ mods api: command %s" : "! mods api: command refused (queue full): %s", line);
    return ok;
}
/* version 9: what mods keep between sessions: save\mods.ini, one section for each */
static int save_ok(const char *mod, const char *key) { return mod && mod[0] && strlen(mod) < 48 && !strpbrk(mod, "]\r\n") && key && key[0] && strlen(key) < 64 && !strpbrk(key, "=\r\n") && key[0] != ';' && key[0] != '['; }
static int api_save_get(const char *mod, const char *key, char *out, int len) {
    char path[MAX_PATH];
    if (!out || len < 1) return 0;
    out[0] = 0;
    if (!save_ok(mod, key)) return 0;
    mod_file(path, "save\\mods.ini");
    return GetPrivateProfileStringA(mod, key, "", out, (DWORD)len, path) > 0;
}
static int api_save_set(const char *mod, const char *key, const char *value) {
    char path[MAX_PATH];
    if (!save_ok(mod, key) || (value && (strlen(value) > 1000 || strpbrk(value, "\r\n")))) return 0;
    mod_file(path, "save\\mods.ini");
    return WritePrivateProfileStringA(mod, key, value, path) != 0;
}

static fhu_api g_fhu_api = {
    FHU_API_VERSION, sizeof(fhu_api),
    api_log, api_print, api_add_command, api_on,
    api_is_host, api_in_match, api_local_name, api_local_team, api_players, api_round_number, api_round_wins,
    fhu_rounds_to_win, overlay_modifier_count, overlay_modifier_get, api_modifier_find,
    api_give_modifier, api_hold_round, api_ui_sound, api_lan_send,
    api_add_screen, api_open_screen, api_close_screen, api_screen,
    api_add_gamemode, api_gamemode,
    g_fhu_dir,
    api_move_find, api_move_name, api_move_hero, api_move_set, api_move_unset, api_move_get, api_move_anim,
    api_move_clear, api_move_default, api_move_list, api_hero_at,
    api_player_move,
    api_move_link, api_move_unlink, api_move_links, api_move_add_feint, api_move_add_feints,
    api_move_replace, api_image_load, api_image_size,
    api_command, overlay_add_hud,
    api_player_info, api_player_feat, api_add_health, api_add_stamina, api_play_emote,
    api_emote_list, api_play_emote_id, api_load_emote, api_fighting,
    api_teleport, api_kill, api_set_health, api_set_stamina, api_set_timer, overlay_pad,
    api_bot_add, api_bot_remove, api_give_feat, api_feat_get, api_feat_find, api_feat_text, api_keep_round, api_respawn, api_lock_feats, api_rule, api_boosts, api_boost_move, api_free_for_all, api_start_places,
    api_bot_add_as, api_bot_kind, api_place_feat, api_soldier_add, api_soldiers, api_soldiers_kill, api_feat_left, api_soldier_list, api_save_get, api_save_set, api_bot_change,
    api_prop_add, api_prop_move, api_prop_remove, api_prop_get, api_prop_name, api_props_save, api_props_load,
    api_prop_bounds, api_camera_get, api_camera_set, api_trace,
    api_hud_show, api_hud_text, api_hud_score, api_hud_side,
    api_fighter_rule, api_hide_fighter, api_disguise, api_outline, api_voice_lines, api_voice_play, api_input_block, api_end_round,
    api_map_objects, api_map_object, api_share, api_after, api_feat_set, api_mute_fighter, api_max_health, api_jump, api_voice_cries, api_prop_draft,
    api_prop_tilt, api_prop_tilted,
    api_prop_link, api_props_usable
};

/* ---- loading ----------------------------------------------------------------------------------- */
static HMODULE g_fhu_mods[32];
static int g_fhu_modn;

static struct { fhu_mod_init_fn fn; int r; } g_fhu_initcall;
static void fhu_initcall_run(void *p) { (void)p; g_fhu_initcall.r = g_fhu_initcall.fn(&g_fhu_api); }
/* name = the file under mods\ ("x.dll" or "x\x.dll"). An update first: <name>.new replaces it (a loaded DLL can't be
 * overwritten while the game runs). The mod's own folder is searched for other DLLs it needs. */
static void fhu_load_one(const char *name) {
    char dll[MAX_PATH], upd[MAX_PATH];
    snprintf(dll, sizeof(dll), "%s\\mods\\%s", g_fhu_dir, name);
    snprintf(upd, sizeof(upd), "%s.new", dll);
    if (GetFileAttributesA(upd) != INVALID_FILE_ATTRIBUTES) {
        if (MoveFileExA(upd, dll, MOVEFILE_REPLACE_EXISTING)) conlog("~ mods api: updated %s", name);
        else conlog("! mods api: couldn't update %s (error %lu)", name, GetLastError());
    }
    if (g_fhu_modn >= 32) { conlog("! mods api: more than 32 mods, %s left out", name); return; }
    char sn[64];
    mg_short(name, sn, sizeof(sn));
    HMODULE m = LoadLibraryExA(dll, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!m) { conlog("! mods api: %s didn't load (error %lu)", name, GetLastError()); return; }
    fhu_mod_init_fn init = (fhu_mod_init_fn)(void *)GetProcAddress(m, "fhu_mod_init");
    if (!init) { conlog("! mods api: %s has no fhu_mod_init, skipped", name); FreeLibrary(m); return; }
    mg_add(sn, m);
    g_fhu_initcall.fn = init; g_fhu_initcall.r = 1;
    if (!fhx_guard_call((const void *)init, "fhu_mod_init", fhu_initcall_run, NULL)) return;     /* said by mg_tick */
    int r = g_fhu_initcall.r;
    if (r != 0) { conlog("! mods api: %s refused to load (%d)", name, r); return; }
    g_fhu_mods[g_fhu_modn++] = m;
    conlog("~ mods api: loaded %s", name);
    lc_mod(dll, sn);
}
static int fhu_is_file(const char *name, const char *ext) {
    char p[MAX_PATH];
    snprintf(p, sizeof(p), "%s\\mods\\%s%s", g_fhu_dir, name, ext);
    DWORD a = GetFileAttributesA(p);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static void fhu_load_mods(void) {
    mod_file(g_fhu_dir, "");
    size_t l = strlen(g_fhu_dir);
    while (l && (g_fhu_dir[l - 1] == '\\' || g_fhu_dir[l - 1] == '/')) g_fhu_dir[--l] = 0;
    char path[MAX_PATH], pat[MAX_PATH];
    mod_file(path, "offline.ini");
    WritePrivateProfileStringA("mods", "gamemode", NULL, path);     /* per session now: drop an old saved one */
    g_selfmods = GetPrivateProfileIntA("mods", "selfmods", 0, path) ? 1 : 0;
    g_mods_nostory = GetPrivateProfileIntA("mods", "nostory", 1, path) ? 1 : 0;
    WIN32_FIND_DATAA fd;
    HANDLE h;
    /* mods\x\x.dll (a mod with its own folder) and mods\x.dll; both = only the folder's. A new mod may also come as
     * only x.dll.new. Names first, then load: a mod may write files while it loads. */
    static char names[64][128];
    int n = 0;
    snprintf(pat, sizeof(pat), "%s\\mods\\*", g_fhu_dir);
    if ((h = FindFirstFileA(pat, &fd)) != INVALID_HANDLE_VALUE) {
        do {
            char rel[2 * MAX_PATH + 8], base[MAX_PATH];
            size_t k = strlen(fd.cFileName);
            if (k > 56 || fd.cFileName[0] == '.') continue;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                snprintf(rel, sizeof(rel), "%s\\%s.dll", fd.cFileName, fd.cFileName);
                if (!fhu_is_file(rel, "") && !fhu_is_file(rel, ".new")) continue;      /* just files for a mod */
            } else {
                strcpy(base, fd.cFileName);
                if (k > 8 && !_stricmp(base + k - 8, ".dll.new")) base[k - 4] = 0;
                k = strlen(base);
                if (k < 5 || _stricmp(base + k - 4, ".dll")) continue;
                snprintf(rel, sizeof(rel), "%.*s\\%s", (int)(k - 4), base, base);
                if (fhu_is_file(rel, "") || fhu_is_file(rel, ".new")) { conlog("! mods api: %s left out, %s is used", fd.cFileName, rel); continue; }
                strcpy(rel, base);
            }
            int dup = 0;
            for (int i = 0; i < n; i++) dup |= !_stricmp(names[i], rel);               /* x.dll and x.dll.new */
            if (!dup && n < 64) snprintf(names[n++], sizeof(names[0]), "%.127s", rel);
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    if (!n) conlog("~ mods api: no mods (%s)", pat);
    for (int i = 0; i < n; i++) fhu_load_one(names[i]);
    HMODULE own = NULL;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (const char *)(void *)lc_dll, &own) && GetModuleFileNameA(own, pat, sizeof(pat))) lc_dll(pat);
    {                                           /* the game modes the loaded mods add, for OfflineTool */
        char list[MAX_PATH];
        snprintf(list, sizeof(list), "%s\\mods\\gamemodes.txt", g_fhu_dir);
        FILE *f = fopen(list, "w");
        if (f) {
            fprintf(f, "# Game modes added by the loaded mods (written by Unchained at start): name<TAB>description\n");
            for (int i = 0; i < g_fhu_gmn; i++) fprintf(f, "%s\t%s\n", g_fhu_gm[i].name, g_fhu_gm[i].desc);
            fclose(f);
        }
    }
}

/* main thread, every frame (hook_ConsoleUpdate) */
/* ---- the move each hero is doing (API version 3): fighter (spawn hook) +0x668 = its Actor, Actor +0x368 =
 * ActorDecisionHandler (registry field), handler +0x48 = the fight layer's AgentDecisionEntry, +0x18 there = the
 * current clip node, node +0x18 = the move id. Checked live 2026-12-10 (both fighters of a match). Every step is
 * checked (class, vtable, readable), so a fighter that is gone gives 0, never a crash. */
#define FHU_RVA_ACTOR_HDR    0x03E5C680
#define FHU_RVA_DECISION_VT  0x033E26F0
static uint8_t *fhu_fighter_clip(uint8_t *f) {               /* the node of his current move */
    if (!f || !rd_ok(f + 0x668, 8)) return 0;
    uint8_t *act = *(uint8_t **)(f + 0x668);
    if (!mv_class_is(act, FHU_RVA_ACTOR_HDR) || !rd_ok(act + 0x368, 8)) return 0;
    uint8_t *h = *(uint8_t **)(act + 0x368);
    if (!mv_ptr_ok(h) || !rd_ok(h, 0x68) || *(uint8_t **)h != g_game_base + FHU_RVA_DECISION_VT) return 0;
    uint8_t *clip = *(uint8_t **)(h + 0x48 + 0x18);
    if (!mv_ptr_ok(clip) || !rd_ok(clip, 0x20)) return 0;
    uint8_t *vt = *(uint8_t **)clip;
    if (vt < g_game_base || vt >= g_game_base + 0x6000000) return 0;
    return clip;
}
static uint64_t fhu_fighter_move(uint8_t *f) { uint8_t *c = fhu_fighter_clip(f); return c ? *(uint64_t *)(c + 0x18) : 0; }
/* Move names on screen (2026-12-18: to see which move name is which while playing). Every move a fighter starts goes
 * into a short list the overlay shows top left (overlay.cpp draw_hud): the newest on top, each for a few seconds. Names as in the
 * moveset editor (movedb.json). Idle / walking / guard-stance moves are left out. offline.ini [hud] movelog 0 off, 1 own moves,
 * 2 everyone (a lasting preference, off by default); fh_movelog off|mine|all. */
#define MLOG_N 12
static struct { char who[48]; char move[96]; int local, team; ULONGLONG t; } g_mlog[MLOG_N];
static volatile LONG g_mlog_head, g_mlog_count;
static int g_mlog_mode = -1;
static SRWLOCK g_mlog_lock = SRWLOCK_INIT;
static int mlog_mode(void) {
    if (g_mlog_mode < 0) { char p[MAX_PATH]; offline_ini_path(p); g_mlog_mode = GetPrivateProfileIntA("hud", "movelog", 0, p); }
    return g_mlog_mode;
}
static int mlog_skip(const char *n) {            /* idle and walking: not a "move" the player wants to see */
    static const char *const pre[] = { "Idle", "Combat_Strafe", "Nav_", "Navigation", "StanceChange", "Locomotion", "Walk", "Turn" };
    for (size_t i = 0; i < sizeof(pre) / sizeof(pre[0]); i++) if (!_strnicmp(n, pre[i], strlen(pre[i]))) return 1;
    return 0;
}
/* for OfflineTool's Moves tab: the last moves with their ids into save\last_moves.txt while somebody asks (fh_movelog watch <seconds>), the newest first */
static struct { uint64_t id; int local; char who[48], move[96]; } g_mwatch[40];
static int g_mwatch_n, g_mwatch_new;
static ULONGLONG g_mwatch_until;
static void mwatch_add(const char *who, int local, uint64_t mv, const char *name) {
    memmove(g_mwatch + 1, g_mwatch, sizeof(g_mwatch) - sizeof(g_mwatch[0]));
    g_mwatch[0].id = mv; g_mwatch[0].local = local;
    snprintf(g_mwatch[0].who, sizeof(g_mwatch[0].who), "%s", who ? who : ""); snprintf(g_mwatch[0].move, sizeof(g_mwatch[0].move), "%s", name);
    if (g_mwatch_n < (int)(sizeof(g_mwatch) / sizeof(g_mwatch[0]))) g_mwatch_n++;
    g_mwatch_new = 1;
}
static void mwatch_tick(void) {                  /* main thread, like the moves above */
    static ULONGLONG next;
    ULONGLONG now = GetTickCount64();
    if (!g_mwatch_new || now > g_mwatch_until || now < next) return;
    char path[MAX_PATH], tmp[MAX_PATH + 8];
    next = now + 250; g_mwatch_new = 0;
    mod_file(path, "save\\last_moves.txt"); snprintf(tmp, sizeof(tmp), "%s.new", path);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    for (int i = 0; i < g_mwatch_n; i++) fprintf(f, "%llx|%d|%s|%s\n", (unsigned long long)g_mwatch[i].id, g_mwatch[i].local, g_mwatch[i].who, g_mwatch[i].move);
    fprintf(f, "end\n");
    fclose(f);
    MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING);
}
static void mlog_add(const char *who, int team, uint64_t mv) {
    int mode = mlog_mode(), watch = GetTickCount64() < g_mwatch_until;
    if (!mode && !watch) return;
    const char *me = api_local_name();
    int local = who && me && !strcmp(who, me);
    if (watch) {
        const char *w = mvdb_name(mv);
        if (!w || !w[0]) w = mvx_name(mv);
        if (w && w[0] && !mlog_skip(w)) mwatch_add(who, local, mv, w);
    }
    if (!mode) return;
    if (mode == 1 && !local) return;
    const char *n = mvdb_name(mv);
    if (!n || !n[0]) n = mvx_name(mv);           /* emotes, executions, revives ... */
    char hex[24];
    if (!n || !n[0]) { snprintf(hex, sizeof(hex), "move %llx", (unsigned long long)mv); n = hex; }
    else if (mlog_skip(n)) return;
    AcquireSRWLockExclusive(&g_mlog_lock);
    int i = g_mlog_head = (g_mlog_head + 1) % MLOG_N;
    snprintf(g_mlog[i].who, sizeof(g_mlog[i].who), "%s", who ? who : "");
    snprintf(g_mlog[i].move, sizeof(g_mlog[i].move), "%s", n);
    g_mlog[i].local = local; g_mlog[i].team = team; g_mlog[i].t = GetTickCount64();
    if (g_mlog_count < MLOG_N) g_mlog_count++;
    ReleaseSRWLockExclusive(&g_mlog_lock);
}
/* the overlay (render thread): entry k (0 = newest); 1 = there is one. *age_ms since it started */
int fhx_movelog(int k, char *who, int wn, char *move, int mn, int *age_ms, int *local) {
    int ok = 0;
    AcquireSRWLockShared(&g_mlog_lock);
    if (k >= 0 && k < g_mlog_count && mlog_mode()) {
        int i = ((g_mlog_head - k) % MLOG_N + MLOG_N) % MLOG_N;
        snprintf(who, wn, "%s", g_mlog[i].who); snprintf(move, mn, "%s", g_mlog[i].move);
        *age_ms = (int)(GetTickCount64() - g_mlog[i].t); *local = g_mlog[i].local; ok = 1;
    }
    ReleaseSRWLockShared(&g_mlog_lock);
    return ok;
}
int fhx_movelog_mode(void) { return mlog_mode(); }
static void mlog_clear(void) { AcquireSRWLockExclusive(&g_mlog_lock); g_mlog_count = 0; ReleaseSRWLockExclusive(&g_mlog_lock); }
static void movelog_command(void *console, const char *a) {
    char w[16] = "", p[MAX_PATH], m[160];
    int secs = 0;
    sscanf(a ? a : "", "%15s %d", w, &secs);
    if (!_stricmp(w, "watch")) { g_mwatch_until = GetTickCount64() + (secs > 0 && secs <= 120 ? secs : 30) * 1000ULL; return; }
    int v = fh_is_off(w) ? 0 : fh_is_on(w) || !_stricmp(w, "mine") ? 1 : !_stricmp(w, "all") || !strcmp(w, "2") ? 2 : w[0] ? -1 : mlog_mode();
    if (v < 0) { console_print(console, "Usage: fh_movelog 1 (your moves) | all (everyone's) | 0"); return; }
    g_mlog_mode = v;
    offline_ini_path(p);
    WritePrivateProfileStringA("hud", "movelog", v ? (v == 1 ? "1" : "2") : "0", p);
    snprintf(m, sizeof(m), "fh_movelog %s (saved)", v == 0 ? "0: off" : v == 1 ? "1: your moves" : "all: everyone's moves");
    console_print(console, m);
}
static void mvv_tick(void);                     /* moves/movevoice.c */
static void fhu_moves_tick(void) {
    mwatch_tick();
    if (!mods_in_match()) return;
    struct { uint8_t *f; char name[48]; int team, bot; uint64_t move; } cur[FHU_PL_MAX];
    int n = 0;
    AcquireSRWLockShared(&g_fhu_pl_lock);
    for (int i = 0; i < g_fhu_pln && n < FHU_PL_MAX; i++) {
        if (!g_fhu_pl[i].fighter) continue;
        cur[n].f = g_fhu_pl[i].fighter; cur[n].team = g_fhu_pl[i].team; cur[n].bot = g_fhu_pl[i].bot; cur[n].move = g_fhu_pl[i].move;
        memcpy(cur[n].name, g_fhu_pl[i].name, sizeof(cur[n].name));
        n++;
    }
    ReleaseSRWLockShared(&g_fhu_pl_lock);
    for (int i = 0; i < n; i++) {
        uint64_t mv = fhu_fighter_move(cur[i].f);
        if (!mv || mv == cur[i].move) continue;
        AcquireSRWLockExclusive(&g_fhu_pl_lock);
        for (int j = 0; j < g_fhu_pln; j++) if (g_fhu_pl[j].fighter == cur[i].f) g_fhu_pl[j].move = mv;
        ReleaseSRWLockExclusive(&g_fhu_pl_lock);
        fhu_post(FHU_EV_MOVE, cur[i].team, cur[i].bot ? 2 : 1, 0, cur[i].name, &mv, 8);
        mlog_add(cur[i].name, cur[i].team, mv);
    }
}
static uint64_t api_player_move(const char *name) {
    uint64_t r = 0;
    if (!name || !mods_in_match()) return 0;
    AcquireSRWLockShared(&g_fhu_pl_lock);
    for (int i = 0; i < g_fhu_pln; i++) if (!_stricmp(g_fhu_pl[i].name, name)) { r = g_fhu_pl[i].move; break; }
    ReleaseSRWLockShared(&g_fhu_pl_lock);
    return r;
}

static void input_tick(void);
static void emote_tick(void);                /* emotes.c */
static void oldmoves_tick(void);             /* oldmoves.c */
static void apo_tick(void);                  /* apollyon.c */
static void menuscene_tick(void);            /* menuscene.c */
static void fhu_tick(void) {
    dl_drop_tick();                               /* dataload.c */
    fa_main();                                    /* featanim.c */
    pl_prune();
    props_tick();                                 /* props.c */
    lc_tick();                                    /* lancheck.c */
    left_tick();
    mw_time_tick(GetTickCount());
    mw_tick(GetTickCount());                      /* modview.c */
    fxl_tick();                                   /* fxlog.c */
    if (g_link_role == 2) { bk_join_tick(); sold_tick(); }
    static int loaded;
    if (!loaded) { loaded = 1; fhu_load_mods(); }
    char failed[400];
    if (mg_tick(failed, sizeof(failed))) {
        if (g_console_obj) console_print(g_console_obj, failed);
        if (g_fhu_hold == 1) api_hold_round(0);          /* it may have held the round */
    }
    fhu_hold_tick();
    fhu_moves_tick();
    input_tick();
    mvv_tick();
    emote_tick();
    oldmoves_tick();
    sthero_tick();
    or_tick();
    sw_tick();
    featsound_tick();
    fl_tick();
    apo_tick();
    menuscene_tick();
    for (int guard = 0; guard < FHQ_MAX; guard++) {
        struct fhq q;
        AcquireSRWLockExclusive(&g_fhq_lock);
        if (g_fhq_head == g_fhq_tail) { ReleaseSRWLockExclusive(&g_fhq_lock); break; }
        q = g_fhq[g_fhq_head];
        g_fhq_head = (g_fhq_head + 1) % FHQ_MAX;
        ReleaseSRWLockExclusive(&g_fhq_lock);
        if (q.type == FHU_EV_FEAT && q.len == (int)sizeof(fhu_feat)) {    /* the feat's name: looked up here, on the main thread */
            fhu_feat ft;
            memcpy(&ft, q.data, sizeof(ft));
            loc_text(ft.text_id, ft.name, sizeof(ft.name));
            fi_feat_target(&ft);
            memcpy(q.data, &ft, sizeof(ft));
        }
        fhu_event e = { q.type, q.a, q.b, q.c, q.s, q.len ? q.data : NULL, q.len, q.sim };
        fhu_deliver(&e);
    }
    if (g_fhu_hn) {
        fhu_event e = { FHU_EV_FRAME, 0, 0, 0, "", NULL, 0, sim_seen() };
        fhu_deliver(&e);
    }
}

/* hook_SessEvent: the MatchPhase changes (1 Warmup, 3 Resolution, 4 EndOfMatch) */
static void fhu_phase(int ev) {
    if (ev == 1) {
        LONG r = InterlockedIncrement(&g_fhu_round);
        InterlockedExchange(&g_rk_win, 0);
        fhu_post(FHU_EV_ROUND_START, r, 0, 0, NULL, NULL, 0);
    } else if (ev == 3) {
        uint8_t *rec = phase_record();
        int w = rec ? *(int *)(rec + 0x28) : 0;
        if (w < 1 || w > 4) w = 0;              /* no winner: a draw */
        LONG wins = w ? InterlockedIncrement(&g_fhu_wins[w]) : 0;
        int rtw = fhu_rounds_to_win();
        int over = w && rtw > 0 && wins >= rtw;
        conlog("~ mods api: round %ld won by team %d (%ld of %d)%s", (long)g_fhu_round, w, (long)wins, rtw, over ? ", match over" : "");
        fhu_post(FHU_EV_ROUND_END, w, (int)g_fhu_round, over, NULL, NULL, 0);
    } else if (ev == 4) {
        fhu_round_over();
        fhu_post(FHU_EV_ROUND_OVER, (int)g_fhu_round, 0, 0, NULL, NULL, 0);
    }
}

/* ---- fh_rootset (developer, 2026-12-11; research/findings/old_movesets.md): EXPERIMENT. The local player's fighter uses
 * another decision root set (= moveset): its ActorDecisionHandler (fighter +0x668 Actor, +0x368 handler) keeps the
 * root set object at +0x58 (found live). The set must be loaded first: fh_loadset <id> (e.g. b5f4500c = the
 * launch-era Warden). `fh_rootset reset` writes the original back (only if the handler still holds ours). Unknown
 * yet: whether the handler reads +0x58 again for later decisions, and what a respawn does. */
#define FHU_RVA_ROOTSET_VT 0x033D31A0
static uint8_t *g_rs_h[8], *g_rs_old[8], *g_rs_new[8];
static int g_rs_n;
static uint8_t *fhu_handler_of(uint8_t *f) {
    if (!f || !rd_ok(f + 0x668, 8)) return NULL;
    uint8_t *act = *(uint8_t **)(f + 0x668);
    if (!mv_class_is(act, FHU_RVA_ACTOR_HDR) || !rd_ok(act + 0x368, 8)) return NULL;
    uint8_t *h = *(uint8_t **)(act + 0x368);
    return mv_ptr_ok(h) && rd_ok(h, 0x68) && *(uint8_t **)h == g_game_base + FHU_RVA_DECISION_VT ? h : NULL;
}
static int fhu_is_rootset(uint8_t *o) { return mv_ptr_ok(o) && rd_ok(o, 0x20) && *(uint8_t **)o == g_game_base + FHU_RVA_ROOTSET_VT; }
/* the loaded ActorDecisionRootSet object with this id (+0x18): a scan of the game's private read-write memory for
 * its vtable (the loader's handle for a root set id is a small redirect object, not the set). About a second. */
static uint8_t *fhu_find_rootset(uint64_t id) {
    const uint64_t vt = (uint64_t)(uintptr_t)(g_game_base + FHU_RVA_ROOTSET_VT);
    static uint64_t buf[(1 << 20) / 8 + 4];       /* copies of 1 MB: a region freed meanwhile fails the copy, no crash */
    MEMORY_BASIC_INFORMATION mi;
    HANDLE me = GetCurrentProcess();
    for (uint8_t *p = (uint8_t *)0x10000; p < (uint8_t *)0x7FFFFFFF0000ULL && VirtualQuery(p, &mi, sizeof(mi)); p = (uint8_t *)mi.BaseAddress + mi.RegionSize) {
        if (mi.State != MEM_COMMIT || mi.Type != MEM_PRIVATE || (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(mi.Protect & PAGE_READWRITE)) continue;
        for (size_t off = 0; off < mi.RegionSize; off += (1 << 20) - 32) {      /* chunks overlap: no object split */
            size_t n = mi.RegionSize - off < (1u << 20) ? mi.RegionSize - off : (1u << 20);
            SIZE_T got = 0;
            if (!ReadProcessMemory(me, (uint8_t *)mi.BaseAddress + off, buf, n, &got) || got < 32) continue;
            size_t cnt = got / 8;
            for (size_t i = 0; i + 3 < cnt; i++)
                if (buf[i] == vt && buf[i + 3] == id) return (uint8_t *)mi.BaseAddress + off + i * 8;
        }
    }
    return NULL;
}
static void rootset_command(void *console, const char *a) {
    char w[40] = "", m[220];
    sscanf(a ? a : "", "%39s", w);
    if (!w[0] || !_stricmp(w, "reset")) {
        int n = 0;
        for (int i = 0; i < g_rs_n; i++)
            if (mv_ptr_ok(g_rs_h[i]) && rd_ok(g_rs_h[i], 0x68) && *(uint8_t **)g_rs_h[i] == g_game_base + FHU_RVA_DECISION_VT
                && *(uint8_t **)(g_rs_h[i] + 0x58) == g_rs_new[i]) { *(uint8_t *volatile *)(g_rs_h[i] + 0x58) = g_rs_old[i]; n++; }
        if (w[0]) { snprintf(m, sizeof(m), "fh_rootset: %d fighter(s) back to their own moveset", n); console_print(console, m); conlog("~ %s", m); g_rs_n = 0; }
        else console_print(console, "Usage: fh_rootset <id hex> | reset   (developer; load it first with fh_loadset)");
        return;
    }
    char *e; uint64_t id = _strtoui64(w, &e, 16);
    if (!id || *e) { console_print(console, "fh_rootset: give the root set id in hex"); return; }
    uint8_t *rs = fhu_find_rootset(id);
    if (!rs) { snprintf(m, sizeof(m), "fh_rootset: %llx isn't loaded, fh_loadset %llx first", (unsigned long long)id, (unsigned long long)id); console_print(console, m); return; }
    uint8_t *h = NULL;
    const char *me = api_local_name();
    AcquireSRWLockShared(&g_fhu_pl_lock);
    for (int i = 0; i < g_fhu_pln && !h; i++)
        if (!g_fhu_pl[i].bot && g_fhu_pl[i].fighter && me && !strcmp(g_fhu_pl[i].name, me)) h = fhu_handler_of(g_fhu_pl[i].fighter);
    ReleaseSRWLockShared(&g_fhu_pl_lock);
    if (!h) { console_print(console, "fh_rootset: your fighter was not found (in a match only)"); return; }
    uint8_t *old = *(uint8_t **)(h + 0x58);
    if (!fhu_is_rootset(old)) { console_print(console, "fh_rootset: unexpected handler layout, nothing changed"); return; }
    if (old == rs) { console_print(console, "fh_rootset: already using it"); return; }
    if (g_rs_n >= 8) { console_print(console, "fh_rootset: reset first"); return; }
    g_rs_h[g_rs_n] = h; g_rs_old[g_rs_n] = old; g_rs_new[g_rs_n] = rs; g_rs_n++;
    *(uint8_t *volatile *)(h + 0x58) = rs;
    snprintf(m, sizeof(m), "fh_rootset: now %llx (was %llx), fh_rootset reset = back",
             (unsigned long long)*(uint64_t *)(rs + 0x18), (unsigned long long)*(uint64_t *)(old + 0x18));
    console_print(console, m); conlog("~ %s", m);
}

#include "movevoice.c"                       /* voice <move> ...: what is heard with a move */
#include "oldmoves.c"                        /* fh_oldmoves: the launch-era moveset for your hero */
#include "menuscene.c"                       /* fh_menuscene: the main menu's background scene */

/* ---- fh_input (developer, 2026-12-11): presses attack/feint inputs for the local fighter, for unattended tests.
 * The game builds each fighter's compact input state at agent +0xAE0 every tick in FUN_1415387fc (copies the input
 * record, then FUN_141538968 fills the bits); the moves' input conditions read it (ActorInputStateDecisionCondition
 * vf21 -> FUN_14152acb4 -> comparer FUN_1414190f4). Our hook runs after the builder and sets bits of that state for
 * the local fighter only (the builder's agent is the fighter object of the spawn hook: +0x668 = its Actor).
 * State bits (offsets from +0xAE0; all checked live 2026-12-11, build/reports/live_input.txt):
 *   +0x1A & 7 light stance (2 left, 3 right, 4 top), +0x1C & 0x40 light held, +0x19 bits 3-5 heavy stance,
 *   +0x1C & 0x20 heavy held, +0x1D & 1 cancel (= feint), +0x19 bits 6-7 combat mode (1 free, 2 guard),
 *   +0x1A bits 3-5 wanted guard stance, +0xF (8 bytes, unaligned) the lock target's handle object (a fighter's own
 *   handle is at fighter +0xD0; +8 there = the fighter). Locked attacks also want the "just pressed" byte at agent
 *   +0x2BF0 (light) / +0x2BF1 (heavy), which the builder clears every tick. Without guard mode the free (_OOL_)
 *   attacks come, which have no feints.
 *   fh_input <step>[, <step>...]   steps: light <l|r|t> [ticks], heavy <l|r|t> [ticks], feint [ticks], feat <1-4> [ticks], wait <ticks>,
 *                                  raw <off hex> <mask hex> <value hex> [ticks]   (default 2 ticks a step)
 *   fh_input lock [on|<name>|off]: hold guard mode locked on a fighter (no name: another team's first fighter)
 *   fh_input guard <l|r|t|off>: hold the guard stance (in guard mode an attack needs its side: guard l, light l)
 *   fh_input off | probe | (no value = status) */
struct in_step { int nset, ticks, rec, zone; uint16_t off[6]; uint8_t mask[6], val[6]; char text[24]; };   /* off: from the agent */
#define IN_STEPS 24
static struct in_step g_in_st[IN_STEPS];
static volatile LONG g_in_n, g_in_pos, g_in_left, g_in_calls, g_in_hits, g_in_hooked;
static void *volatile g_in_ent;
static volatile LONG g_in_lock;                    /* fh_input lock on: guard mode held in every tick */
static void *volatile g_in_target;                 /* its lock target: that fighter's handle object (fighter +0xD0) */
static char g_in_tname[48];                        /* the target's name ("" = the first fighter of another team) */
static volatile LONG g_in_guard;                   /* fh_input guard <dir>: guard stance held (+0x1A bits 3-5), 0 = off */
static void *volatile g_in_seen[8][2];
typedef void (*pfn_inbuild)(uint8_t *agent);
static pfn_inbuild orig_InBuild;
/* fh_input parry 1 (developer, 2026-12-23): the hero parries by himself, to look at what a parry plays without anybody at the PC. The lock target's move has its
 * parry window as tag 8 (frames of 1/30 s, moves/movedodge.c); the side comes from the move's name (Attack_RH ...) */
static int g_in_parry; static volatile LONG g_in_parries;
static const char *mvdb_name(uint64_t id);
static void in_parry(uint8_t *agent, uint8_t *in) {      /* in: the tick's input record, before the builder copies it (what a parry is comes from there) */
    static uint8_t *clip; static int from, to, dir; static uint32_t t0;
    uint8_t *h = g_in_target, *f = h && rd_ok(h, 0x20) ? *(uint8_t **)(h + 8) : NULL, *c = f ? fhu_fighter_clip(f) : NULL;
    if (c != clip) {
        clip = c; t0 = sim_time(); from = to = -1; dir = 0;
        const char *n = c ? mvdb_name(*(uint64_t *)(c + 0x18)) : NULL;
        uint32_t cnt = 0;
        uint8_t **arr = n && strstr(n, "Strike") ? md_tags(c, &cnt) : NULL;
        for (uint32_t k = 0; arr && k < cnt; k++) if (mv_ptr_ok(arr[k]) && rd_ok(arr[k], 0x30) && *(int *)(arr[k] + 0x20) == 8) {
            uint8_t *t = *(uint8_t **)(arr[k] + 0x28);
            if (mv_ptr_ok(t) && rd_ok(t, 0x18)) { from = *(int *)(t + 0xC); to = *(int *)(t + 0x10); }
        }
        const char *p = n ? strchr(n, '_') : NULL;
        for (; p && !dir; p = strchr(p + 1, '_')) if ((p[2] == 'H' || p[2] == 'L') && p[3] == '_') dir = p[1] == 'R' ? 2 : p[1] == 'L' ? 3 : p[1] == 'T' ? 4 : 0;
        if (g_in_parry % 2 == 0 && dir && dir < 4) dir = 5 - dir;
    }
    int ticks = (int)((sim_time() - t0) * 30 / 1000) - 1;      /* (this can be called more than once in a step) */
    if (!dir) return;
    in[0x1A] = (uint8_t)((in[0x1A] & 0xC7) | (dir << 3));
    if (g_in_parry > 2 || from < 0 || ticks < from || ticks > to) return;      /* 3, 4: only the guard */
    in[0x1D] |= 0x20;                               /* IsParrying (the names of the input state: FUN_1414eb180) */
    static uint32_t last; if (last != t0) { last = t0; InterlockedIncrement(&g_in_parries); }
}
static void hook_InBuild(uint8_t *agent) {
    LONG at = g_in_pos;
    if (at < g_in_n && g_in_st[at].rec && (void *)agent == g_in_ent) {    /* a feat: into the tick's input record (FUN_140be5060), which the feat
                                                                          * code reads itself and the builder copies; same layout from +0 */
        struct in_step *s = &g_in_st[at];
        uint32_t t;
        uint8_t *r = ((uint8_t *(*)(void *, uint32_t *))(g_game_base + 0x00BE5060))(agent, &t);
        for (int k = 0; r && k < s->nset; k++) r[s->off[k] - 0xAE0] = (uint8_t)((r[s->off[k] - 0xAE0] & ~s->mask[k]) | (s->val[k] & s->mask[k]));
    }
    if (g_in_parry && g_in_lock && (void *)agent == g_in_ent) {
        uint32_t t;
        uint8_t *r = ((uint8_t *(*)(void *, uint32_t *))(g_game_base + 0x00BE5060))(agent, &t);
        if (r) { r[0x19] = (uint8_t)((r[0x19] & 0x3F) | 0x80); if (g_in_target) { void *h = g_in_target; memcpy(r + 0x0F, &h, 8); }; in_parry(agent, r); }
    }
    orig_InBuild(agent);
    InterlockedIncrement(&g_in_calls);
    void *ent = *(void **)(agent + 0xA08), *want = g_in_ent;
    if (!want || (void *)agent != want) {
        for (int i = 0; i < 8; i++) {                 /* probe: the first agents seen */
            if (g_in_seen[i][0] == agent) break;
            if (!g_in_seen[i][0]) { g_in_seen[i][0] = agent; g_in_seen[i][1] = ent; break; }
        }
        return;
    }
    InterlockedIncrement(&g_in_hits);
    uint8_t *in = agent + 0xAE0;
    if (g_in_lock) {                                  /* combat mode 2 (guard) as FUN_1415387fc derives it */
        in[0x19] = (uint8_t)((in[0x19] & 0x3F) | 0x80);
        void *t = g_in_target;                        /* +0xF (unaligned): the lock target's handle, like the bots' */
        if (t) memcpy(in + 0x0F, &t, 8);
    }
    if (g_in_guard) in[0x1A] = (uint8_t)((in[0x1A] & 0xC7) | ((g_in_guard & 7) << 3));
    LONG pos = g_in_pos, n = g_in_n;
    if (pos >= n) return;
    struct in_step *s = &g_in_st[pos];
    for (int k = 0; !s->zone && k < s->nset; k++) agent[s->off[k]] = (uint8_t)((agent[s->off[k]] & ~s->mask[k]) | (s->val[k] & s->mask[k]));
    if (--g_in_left <= 0) {
        pos++;
        g_in_left = pos < n ? g_in_st[pos].ticks : 0;
        g_in_pos = pos;
    }
}
static int in_hook(void) {
    static const uint8_t e[10] = { 0x48, 0x89, 0x5c, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18 };
    if (g_in_hooked) return orig_InBuild != NULL;
    g_in_hooked = 1;
    orig_InBuild = (pfn_inbuild)install_detour_to((void **)&orig_InBuild, g_game_base + 0x015387FC, e, sizeof(e), (void *)hook_InBuild, "InputStateBuild");
    return orig_InBuild != NULL;
}
static void *in_local_entity(void) {             /* the local fighter (spawn hook): the builder's agent */
    void *r = NULL;
    const char *me = api_local_name();
    AcquireSRWLockShared(&g_fhu_pl_lock);
    for (int i = 0; i < g_fhu_pln && !r; i++)
        if (!g_fhu_pl[i].bot && g_fhu_pl[i].fighter && me && !strcmp(g_fhu_pl[i].name, me)) r = g_fhu_pl[i].fighter;
    ReleaseSRWLockShared(&g_fhu_pl_lock);
    return r;
}
/* the lock target's handle: fighter +0xD0 = its own handle object (+8 = the fighter, +0x10 flags; checked live: a
 * bot's lock target at its state +0xF is the player's fighter +0xD0). Main thread, every frame while lock is on. */
static void *in_target_handle(void) {
    void *r = NULL;
    const char *me = api_local_name();
    int myteam = 0;
    AcquireSRWLockShared(&g_fhu_pl_lock);
    for (int i = 0; i < g_fhu_pln; i++)
        if (!g_fhu_pl[i].bot && me && !strcmp(g_fhu_pl[i].name, me)) myteam = g_fhu_pl[i].team;
    for (int pass = 0; pass < 2 && !r; pass++)        /* no name: another team first, then anyone else */
    for (int i = 0; i < g_fhu_pln && !r; i++) {
        uint8_t *f = g_fhu_pl[i].fighter;
        if (!f || (me && !g_fhu_pl[i].bot && !strcmp(g_fhu_pl[i].name, me))) continue;
        if (g_in_tname[0] ? _stricmp(g_fhu_pl[i].name, g_in_tname) != 0 : (pass == 0 && g_fhu_pl[i].team == myteam)) continue;
        if (!rd_ok(f + 0xD0, 8)) continue;
        uint8_t *h = *(uint8_t **)(f + 0xD0);
        if (mv_ptr_ok(h) && rd_ok(h, 0x20) && *(uint8_t **)(h + 8) == f && (*(uint32_t *)(h + 0x10) & 0x100000)) r = h;
    }
    ReleaseSRWLockShared(&g_fhu_pl_lock);
    return r;
}
static int in_dir(const char *w) {
    if (!_stricmp(w, "l") || !_stricmp(w, "left")) return 2;
    if (!_stricmp(w, "r") || !_stricmp(w, "right")) return 3;
    if (!_stricmp(w, "t") || !_stricmp(w, "top") || !_stricmp(w, "u") || !_stricmp(w, "up")) return 4;
    return 0;
}
static void in_set(struct in_step *s, int off, int mask, int val) {     /* off: in the state (+0xAE0), or >= 0x1000 */
    if (off < 0x1000) off += 0xAE0;
    if (s->nset < 6) { s->off[s->nset] = (uint16_t)off; s->mask[s->nset] = (uint8_t)mask; s->val[s->nset] = (uint8_t)val; s->nset++; }
}
/* one step from text; 0 = bad */
static int in_parse_step(const char *t, struct in_step *s) {
    char w[5][16] = { "", "", "", "", "" };
    int nw = sscanf(t, "%15s %15s %15s %15s %15s", w[0], w[1], w[2], w[3], w[4]);
    memset(s, 0, sizeof(*s));
    s->ticks = 2;
    snprintf(s->text, sizeof(s->text), "%s", t);
    int used = 1;
    if (nw < 1) return 0;
    if (!_stricmp(w[0], "light") || !_stricmp(w[0], "heavy")) {
        int d = nw > 1 ? in_dir(w[1]) : 0;
        if (!d) return 0;
        /* + the "just pressed" byte the locked attacks' conditions also want (agent +0x2BF0 light, +0x2BF1 heavy) */
        if (w[0][0] == 'l' || w[0][0] == 'L') { in_set(s, 0x1A, 0x07, d); in_set(s, 0x1C, 0x40, 0x40); in_set(s, 0x2BF0, 0xFF, 1); }
        else { in_set(s, 0x19, 0x38, d << 3); in_set(s, 0x1C, 0x20, 0x20); in_set(s, 0x2BF1, 0xFF, 1); }
        used = 2;
    } else if (!_stricmp(w[0], "zone")) {                /* light and heavy at once: that is what the zone attack's condition looks at */
        int d = nw > 1 ? in_dir(w[1]) : 0;
        if (!d) return 0;
        in_set(s, 0x1A, 0x07, d); in_set(s, 0x19, 0x38, d << 3); in_set(s, 0x1C, 0x60, 0x60);
        s->rec = s->zone = 1;                        /* into the input record, like a player's: the builder makes the buffered zone press of it (FUN_14158e0e0, part +0x8C, +0x168) */
        used = 2;
    } else if (!_stricmp(w[0], "feat")) {                /* the feat in slot 1-4: +0x1C & 7 = the slot (4 = none), +0x1B & 0x40 pressed */
        int k = nw > 1 ? atoi(w[1]) : 0;
        if (k < 1 || k > 4) return 0;
        in_set(s, 0x1C, 0x07, k - 1); in_set(s, 0x1B, 0xC0, 0x40);
        s->rec = 1;
        used = 2;
    } else if (!_stricmp(w[0], "feint")) {
        in_set(s, 0x1D, 0x01, 0x01);
    } else if (!_stricmp(w[0], "dodge")) {               /* pressed now: +0x1D & 2 and the byte +0x2BF4 (FUN_1414190f4) */
        in_set(s, 0x1D, 0x02, 0x02); in_set(s, 0x2BF4, 0xFF, 1);
        if (nw > 1 && !_stricmp(w[1], "f")) { in_set(s, 0x0D, 0xFF, 127); used = 2; }      /* forward: the left stick, +0xC x, +0xD y */
    } else if (!_stricmp(w[0], "guardbreak")) {
        in_set(s, 0x1D, 0x04, 0x04); in_set(s, 0x1C, 0x08, 0x08); in_set(s, 0x2BF3, 0xFF, 1);
    } else if (!_stricmp(w[0], "walk")) {                /* walk <degrees> [ticks]: the left stick, 0 = +y of the map, 90 = +x (+0xC x, +0xD y) */
        float r = nw > 1 ? (float)atof(w[1]) * 0.0174533f : 0;
        in_set(s, 0x0C, 0xFF, (int)(127 * sinf(r)) & 0xFF); in_set(s, 0x0D, 0xFF, (int)(127 * cosf(r)) & 0xFF);
        used = nw > 1 ? 2 : 1;
    } else if (!_stricmp(w[0], "wait")) {
        if (nw < 2) return 0;
    } else if (!_stricmp(w[0], "raw")) {
        unsigned o, m, v;
        if (nw < 4 || sscanf(w[1], "%x", &o) != 1 || sscanf(w[2], "%x", &m) != 1 || sscanf(w[3], "%x", &v) != 1 || o > 0x1F) return 0;
        in_set(s, (int)o, (int)m, (int)v);
        used = 4;
    } else return 0;
    if (nw > used) {
        int k = atoi(w[used]);
        if (k < 1 || k > 600) return 0;
        s->ticks = k;
    }
    return 1;
}
static void input_command(void *console, const char *a) {
    char m[300], buf[400];
    while (a && *a == ' ') a++;
    if (!a || !*a) {
        snprintf(m, sizeof(m), "fh_input: %s, step %ld/%ld, builder calls %ld, ours %ld",
                 orig_InBuild ? "hooked" : "not hooked", g_in_pos, g_in_n, g_in_calls, g_in_hits);
        console_print(console, m);
        console_print(console, "Usage: fh_input light|heavy|zone <l|r|t> [ticks], feint, dodge, guardbreak, walk <deg>, wait <ticks> | lock [1|0|name] | guard <l|r|t|0> | 0");
        return;
    }
    if (!_strnicmp(a, "guard", 5) && (!a[5] || a[5] == ' ')) {
        const char *v = a + 5;
        while (*v == ' ') v++;
        int d = in_dir(v);
        if (!d && !fh_is_off(v)) { console_print(console, "fh_input guard <l|r|t|0>"); return; }
        if (!in_hook()) { console_print(console, "fh_input: hook not installed (unexpected game code)"); return; }
        g_in_ent = in_local_entity();
        g_in_guard = d;
        snprintf(m, sizeof(m), "fh_input guard: %s", d ? v : "off");
        console_print(console, m); conlog("~ %s", m);
        return;
    }
    if (!_strnicmp(a, "parry", 5) && (!a[5] || a[5] == ' ')) {
        g_in_parry = a[5] ? atoi(a + 6) : 0; g_in_guard = 0;
        snprintf(m, sizeof(m), "fh_input parry %d: %ld tried so far (needs fh_input lock 1)", g_in_parry, (long)g_in_parries);
        console_print(console, m);
        return;
    }
    if (fh_is_off(a)) { g_in_parry = 0; g_in_n = 0; g_in_lock = 0; g_in_guard = 0; console_print(console, "fh_input: off"); return; }
    if (!_strnicmp(a, "lock", 4) && (!a[4] || a[4] == ' ')) {
        const char *v = a + 4;
        while (*v == ' ') v++;
        if (!in_hook()) { console_print(console, "fh_input: hook not installed (unexpected game code)"); return; }
        g_in_ent = in_local_entity();
        int on = !fh_is_off(v);
        snprintf(g_in_tname, sizeof(g_in_tname), "%s", on && !fh_is_on(v) ? v : "");
        g_in_target = on ? in_target_handle() : NULL;
        g_in_lock = on;
        if (on) snprintf(m, sizeof(m), "fh_input lock: on, target %s%s (guard mode held; fh_input lock 0 = back)",
                         g_in_tname[0] ? g_in_tname : "the first fighter of another team", g_in_target ? "" : " NOT FOUND");
        else snprintf(m, sizeof(m), "fh_input lock: off");
        console_print(console, m); conlog("~ %s", m);
        return;
    }
    if (!in_hook()) { console_print(console, "fh_input: hook not installed (unexpected game code)"); return; }
    void *ent = in_local_entity();
    if (!_stricmp(a, "probe")) {
        snprintf(m, sizeof(m), "fh_input probe: your fighter %p, builder calls %ld, ours %ld", ent, g_in_calls, g_in_hits);
        console_print(console, m); conlog("~ %s", m);
        for (int i = 0; i < 8 && g_in_seen[i][0]; i++) {
            snprintf(m, sizeof(m), "  agent %p entity %p", g_in_seen[i][0], g_in_seen[i][1]);
            console_print(console, m); conlog("~ %s", m);
        }
        g_in_ent = ent;
        return;
    }
    if (!ent) { console_print(console, "fh_input: your fighter was not found (in a match only)"); return; }
    struct in_step st[IN_STEPS];
    int n = 0;
    snprintf(buf, sizeof(buf), "%s", a);
    for (char *p = buf, *q; p && *p; p = q) {
        q = strchr(p, ',');
        if (q) *q++ = 0;
        while (*p == ' ') p++;
        if (!*p) continue;
        if (n >= IN_STEPS || !in_parse_step(p, &st[n])) {
            snprintf(m, sizeof(m), "fh_input: bad step \"%s\" (or more than %d steps)", p, IN_STEPS);
            console_print(console, m);
            return;
        }
        n++;
    }
    g_in_n = 0;                                       /* the hook stops before the steps change */
    MemoryBarrier();
    memcpy(g_in_st, st, sizeof(st[0]) * n);
    g_in_ent = ent;
    g_in_pos = 0;
    g_in_left = n ? st[0].ticks : 0;
    MemoryBarrier();
    g_in_n = n;
    snprintf(m, sizeof(m), "fh_input: %d step(s) started", n);
    console_print(console, m); conlog("~ %s: %s", m, a);
}
#include "emotes.c"                              /* play_emote, fh_emote */
/* main thread, every frame: logs each step as it starts, with the move the fighter is doing */
static void input_tick(void) {
    static LONG last = -1, lastn = 0;
    static uint64_t lastmv;
    if (g_in_lock) g_in_target = in_target_handle();  /* respawns: a new fighter, a new handle */
    LONG n = g_in_n, pos = g_in_pos;
    if (!n) { last = -1; return; }
    if (n != lastn) { last = -1; lastn = n; }
    uint64_t mv = 0;
    const char *me = api_local_name();
    AcquireSRWLockShared(&g_fhu_pl_lock);
    for (int i = 0; i < g_fhu_pln; i++)
        if (!g_fhu_pl[i].bot && g_fhu_pl[i].fighter && me && !strcmp(g_fhu_pl[i].name, me)) { mv = g_fhu_pl[i].move; break; }
    ReleaseSRWLockShared(&g_fhu_pl_lock);
    if (pos != last) {
        last = pos;
        if (pos < n) conlog("~ input: step %ld/%ld \"%s\" starts, move %llx", pos + 1, n, g_in_st[pos].text, (unsigned long long)mv);
        else conlog("~ input: all %ld steps done, move %llx", n, (unsigned long long)mv);
    }
    if (mv != lastmv) { lastmv = mv; conlog("~ input: move now %llx (step %ld/%ld)", (unsigned long long)mv, pos < n ? pos + 1 : n, n); }
}
