/* prophunt.c: "Prop hunt" for For Honor: Unchained, built only on the modding API (sdk/fhu_api.h, version 12).
 *
 * One fighter is the seeker, all others look like objects of the map (barrels, crates, stools ...) and hide.
 *   - Each round somebody else is the seeker. He sees nothing and can't move while the others hide.
 *   - A prop gets an object that stands on this map anyway (map_objects) and can roll three times for another one (R). H freezes it: no key moves it, the camera still turns. Q = shout, Space = jump.
 *   - It stands still like an object, makes no sound (mute_fighter), and has as much health as it is big (max_health).
 *   - Every now and then each prop has to shout something: a line of any hero in his own language (voice_cries), whoever the prop is.
 *   - The seeker has the Kunai, the Long Bow, Fury and the Lawbringer's bomb, aimed with the game's own crosshair; the first two are ready again after 5 seconds, the bomb after 30 (feat_set). Props near the
 *     place where the bomb goes off are outlined for a few seconds (FHU_EV_AREA, outline).
 *   - He can't lock on to props and the crosshair doesn't find them: they have no name and no health bar for him. Props can't attack.
 *   - He wins when all are found, the props when the time is over.
 * The host runs it: fh_gamemode prophunt, then a match without respawns (Elimination), e.g. fh_teamsize 1 1, fh_teamsize 2 5. Bots hide too, next to an object like theirs.
 * What everybody has to know is in S, which share() keeps the same on every PC; a joined PC only sends its wishes (another object, a shout, a jump). */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <ctype.h>
#include "fhu_api.h"

static const fhu_api *A;
enum { ST_OFF, ST_WAIT, ST_HIDE, ST_HUNT, ST_WON };
#define SEATS 48
#define ROLLS 3
#define BOMB_AREA 0x4CA007E2ULL                /* AreaOfEffect_FEAT00012_PugnoMortis */
#define SCAN 10.0f                             /* metres around the bomb */
#define SCAN_MS 6000
#define SCAN_COLOUR 0xFF2A10FF
static struct shared {                         /* the host's, the same on every PC */
    int32_t state, seconds, left, total, shout, winner;      /* winner: 1 the seeker, 2 the props */
    char seeker[48];
    int32_t n;
    struct { uint32_t who; uint8_t rolls, up; uint16_t look; } seat[SEATS];      /* look: its place in the list of the map's objects + 1 */
} S;
static int g_hide = 30, g_hunt = 180, g_every = 25;          /* seconds; this session only */
static char g_want[48] = "random";
static int g_key_roll = 'R', g_key_freeze = 'H', g_key_shout = 'Q', g_key_jump = VK_SPACE;
static unsigned g_seed;
static unsigned rnd(unsigned n) { g_seed = g_seed * 1103515245u + 12345u; return n ? (g_seed >> 8) % n : 0; }
static uint32_t who(const char *n) { uint32_t h = 2166136261u; for (; *n; n++) h = (h ^ (uint8_t)*n) * 16777619u; return h; }
static int active(void) { return !strcmp(A->gamemode(), "prophunt"); }

/* ---- the objects of this map a prop can be (every PC makes the same list: the map is the same) */
#define LOOKS 400
static struct { char object[64], nice[48]; float health; } g_look[LOOKS];
static int g_looks, g_looks_done;
static int has(const char *s, const char *t) { for (size_t k = strlen(t); *s; s++) if (!_strnicmp(s, t, k)) return 1; return 0; }
static void nice(const char *n, char *o, size_t len) {       /* GEN_PRO_K_BarrelStack_01A -> Barrel Stack */
    const char *p = strstr(n, "_PRO_");
    size_t k = 0;
    p = p ? p + 5 : n;
    if (p[0] && p[1] == '_') p += 2;
    for (const char *s = p; *s && k < len - 2; s++) {
        if (*s == '_') { if (s[1] >= '0' && s[1] <= '9') break; o[k++] = ' '; continue; }
        if (s > p && *s >= 'A' && *s <= 'Z' && s[-1] >= 'a' && s[-1] <= 'z') o[k++] = ' ';
        o[k++] = *s;
    }
    o[k] = 0;
}
/* a stool (half a metre) 55, a barrel (a metre) 80, the biggest (2 metres) 130: about a hero */
static float health_of(float volume) { float h = 30 + 50 * cbrtf(volume); return h > 150 ? 150 : floorf(h); }
static int by_name(const void *a, const void *b) { return strcmp((const char *)a, (const char *)b); }
static int looks_ready(void) {
    static const char *const no[] = { "Rope", "Chain", "Cloth", "Banner", "Flag", "Hang", "Fire", "Torch", "Lantern", "Lamp", "Light", "Candle", "Smoke", "Decal", "Broken", "Debris", "Wall", "Door", "Window", "Stair",
        "Ladder", "Bridge", "Roof", "Beam", "Plank", "Fence", "Pole", "Tarp", "Curtain", "Spike", "Water", "Invisible", "Brasero", "Brazier", "Barnacle" };
    if (g_looks_done) return 1;
    int n = A->map_objects();
    if (n < 0 || !A->in_match()) return 0;
    fhu_map_object o;
    g_looks = 0;
    for (int i = 0; i < n && g_looks < LOOKS; i++) {
        if (!A->map_object(i, &o) || !o.object[0] || !strstr(o.object, "_PRO_")) continue;
        float w = o.max[0] - o.min[0], d = o.max[1] - o.min[1], h = o.max[2] - o.min[2];
        if (w < 0.35f || d < 0.35f || h < 0.4f || w > 1.9f || d > 1.9f || h > 2.2f) continue;      /* about as big as a fighter, or smaller */
        int bad = 0;
        for (size_t k = 0; k < sizeof(no) / sizeof(no[0]) && !bad; k++) bad = has(o.object, no[k]);
        for (int k = 0; k < g_looks && !bad; k++) bad = !strcmp(g_look[k].object, o.object);
        if (bad) continue;
        snprintf(g_look[g_looks].object, 64, "%s", o.object);
        g_look[g_looks].health = health_of(w * d * h);
        nice(o.object, g_look[g_looks++].nice, 48);
    }
    static const char *const any[] = { "GEN_PRO_K_BarrelStack_01A", "GEN_PRO_F_Barrel_01A", "GEN_PRO_F_Crate_01A", "GEN_PRO_F_Crate_06A", "GEN_PRO_N_BarrelDamaged_01A" };
    for (int i = 0; g_looks < 5 && i < 5; i++) { snprintf(g_look[g_looks].object, 64, "%s", any[i]); g_look[g_looks].health = 80; nice(any[i], g_look[g_looks++].nice, 48); }      /* a map with nearly nothing */
    qsort(g_look, (size_t)g_looks, sizeof(g_look[0]), by_name);
    g_looks_done = 1;
    A->log("prophunt: %d kinds of objects on this map", g_looks);
    return 1;
}

/* ---- the host */
static struct seat { char name[48]; int team, bot, placed, free; ULONGLONG said; ULONGLONG back_at; int look, last_line; ULONGLONG shout_at; } g_seat[SEATS];
static struct { char name[48]; int times; } g_was[64]; static int g_nwas;       /* how often somebody was the seeker in this match */
static ULONGLONG g_t0, g_until, g_shout_at, g_next;
static int g_total;
static char g_ruled[64][48]; static int g_nruled;             /* who has rules of his own now */
static const char *const PROP_NOT[] = { "LockedOn", "SnappedOn", "AimedAt", "LightAttack", "StrongAttack", "ZoneAttack", "GuardBreak", "Throw", "Feats", "Revenge", "Specials", "Communication" };
static const char *const FREE[] = { "Lock", "LockTarget", "StanceChange" };         /* no guard mode: a bot near an enemy takes it up, a player presses the key by accident */
static const char *const STILL[] = { "Movement", "Dodge", "Sprint", "Roll", "Emote", "LightAttack", "StrongAttack", "ZoneAttack", "GuardBreak", "Feats" };
#define N(a) ((int)(sizeof(a) / sizeof((a)[0])))
static void rules(const char *name, const char *const *r, int n, int on) {
    int i = 0;
    for (int k = 0; k < n; k++) A->fighter_rule(name, r[k], on);
    while (i < g_nruled && strcmp(g_ruled[i], name)) i++;
    if (i == g_nruled && i < 64) snprintf(g_ruled[g_nruled++], 48, "%s", name);
}
static void himself(const char *name) { A->disguise(name, NULL, 1); A->mute_fighter(name, 0); }
static void all_normal(void) {                 /* everybody is himself again */
    for (int i = 0; i < g_nruled; i++) {
        for (int k = 0; k < N(PROP_NOT); k++) A->fighter_rule(g_ruled[i], PROP_NOT[k], -1);
        for (int k = 0; k < N(STILL); k++) A->fighter_rule(g_ruled[i], STILL[k], -1);
        for (int k = 0; k < N(FREE); k++) A->fighter_rule(g_ruled[i], FREE[k], -1);
        A->fighter_rule(g_ruled[i], "Hold", -1);
        himself(g_ruled[i]);
    }
    g_nruled = 0;
}
static struct seat *seat_of(const char *name) { for (int i = 0; i < S.n; i++) if (!strcmp(g_seat[i].name, name)) return &g_seat[i]; return NULL; }
static void look_like(int i, int look) {
    g_seat[i].look = look; S.seat[i].look = (uint16_t)(look + 1);
    if (!A->disguise(g_seat[i].name, g_look[look].object, 1)) A->log("prophunt: %s can't be %s", g_seat[i].name, g_look[look].object);
    A->mute_fighter(g_seat[i].name, 1);
    A->max_health(g_seat[i].name, g_look[look].health);
}
static void roll(struct seat *p) {
    int i = (int)(p - g_seat), to;
    if ((S.state != ST_HIDE && S.state != ST_HUNT) || !S.seat[i].up || !S.seat[i].rolls || g_looks < 2) return;
    do to = (int)rnd((unsigned)g_looks); while (to == p->look);
    S.seat[i].rolls--;
    look_like(i, to);
    A->log("prophunt: %s rolls %s, %d left", p->name, g_look[to].object, S.seat[i].rolls);
}
static fhu_voice g_cry[400]; static int g_cries;      /* what the props can shout: the lines of all heroes */
static struct { char name[48]; float health; } g_full[64]; static int g_nfull;       /* everybody's own greatest health, before he was a prop */
static void full_health(const char *name, float now) {        /* now: remember it (the first time); 0: give it back */
    int i = 0;
    while (i < g_nfull && strcmp(g_full[i].name, name)) i++;
    if (i == g_nfull) { if (now > 0 && i < 64) { snprintf(g_full[i].name, 48, "%s", name); g_full[g_nfull++].health = now; } return; }
    fhu_player_info o = { sizeof(o) };
    if (!now && A->player_info(name, &o) && fabsf(o.max_health - g_full[i].health) > 0.5f) A->max_health(name, g_full[i].health);
}
static void shout(struct seat *p) {
    p->shout_at = 0;
    p->said = GetTickCount64();
    if (!g_cries) { g_cries = A->voice_cries(g_cry, 400); if (g_cries > 400) g_cries = 400; }
    if (!g_cries) return;
    int l = (int)rnd((unsigned)g_cries);
    if (l == p->last_line) l = (l + 1) % g_cries;
    p->last_line = l;
    if (A->voice_play(p->name, g_cry[l].id)) A->log("prophunt: %s shouts %s", p->name, g_cry[l].name);
}
/* A bot goes beside an object of the map and looks like it. Is there room? A line down has to find ground at the object's own height, a line from there to the object has to be free up to it. The API's
 * line answers a moment later, so one question at a time: one bot after the other */
static struct { int bot, tries, step, look; float at[3], o[3], low; ULONGLONG when; } g_find;       /* low: under the lowest start place there is water, a pit ... */
static float lowest(void) {
    float at[64][3], low = 1e9f;
    int n = A->start_places(at[0], 64);
    for (int i = 0; i < n && i < 64; i++) if (at[i][2] < low) low = at[i][2];
    return n > 0 ? low - 0.7f : -1e9f;
}
static int spot(const fhu_player_info *s) {
    fhu_map_object o;
    int n = A->map_objects();
    for (int k = 0; k < 4000 && n > 0; k++) {
        if (!A->map_object((int)rnd((unsigned)n), &o) || !o.object[0]) continue;
        float dx = o.x - s->x, dy = o.y - s->y, d = dx * dx + dy * dy, a = (float)rnd(628) / 100.0f;
        if (k < 2000 && (d < 144 || d > 2500 || fabsf(o.z - s->z) > 12)) continue;      /* 12 to 50 m from the seeker */
        for (g_find.look = 0; g_find.look < g_looks && strcmp(g_look[g_find.look].object, o.object); g_find.look++) { }
        if (g_find.look == g_looks || o.z + o.min[2] < g_find.low) continue;
        g_find.o[0] = o.x; g_find.o[1] = o.y; g_find.o[2] = o.z + o.min[2];
        g_find.at[0] = o.x + 1.4f * cosf(a); g_find.at[1] = o.y + 1.4f * sinf(a); g_find.at[2] = g_find.o[2];
        return 1;
    }
    return 0;
}
static void bots_hide(ULONGLONG now) {         /* every frame while they hide */
    fhu_player_info s = { sizeof(s) };
    int b = 0;
    while (b < S.n && (!g_seat[b].bot || g_seat[b].placed || !S.seat[b].up || g_seat[b].back_at)) b++;
    if (b != g_find.bot) { g_find.bot = b; g_find.tries = g_find.step = 0; }
    if (b >= S.n || !A->player_info(S.seeker, &s)) return;
    struct seat *p = &g_seat[g_find.bot];
    fhu_trace h;
    float *a = g_find.at, *o = g_find.o;
    if (!g_find.step) {
        if (++g_find.tries > 25 || !spot(&s)) { A->log("prophunt: no hiding place for %s, he stays", p->name); p->placed = 1; return; }
        g_find.step = 1; g_find.when = now;
    }
    float from[3], to[3];
    if (g_find.step == 1) { from[0] = to[0] = a[0]; from[1] = to[1] = a[1]; from[2] = a[2] + 1.2f; to[2] = a[2] - 0.8f; }                  /* down */
    else { memcpy(from, a, 12); from[2] += 0.7f; to[0] = o[0]; to[1] = o[1]; to[2] = from[2]; }                                         /* to the object */
    int r = A->trace(from, to, 0, &h);
    if (now - g_find.when < 130 || !r) return;       /* (the answer to this question, not to the last one) */
    g_find.when = now;
    if (g_find.step == 1) {
        if (!h.hit || h.nz < 0.8f || fabsf(h.z - o[2]) > 0.5f) { g_find.step = 0; return; }
        a[2] = h.z; g_find.step = 2;
        return;
    }
    float dx = h.x - a[0], dy = h.y - a[1];
    if (h.hit && dx * dx + dy * dy < 0.3f) { g_find.step = 0; return; }      /* a wall between */
    A->teleport(p->name, a[0], a[1], a[2] + 0.1f);
    look_like(g_find.bot, g_find.look);
    p->placed = 1;
}
static void round_starts(const fhu_player *p, int n) {
    int pick = -1, best = 1 << 30, count = 0;
    for (int pass = 0; pass < 2 && pick < 0; pass++)         /* a player; without one a bot */
        for (int i = 0; i < n; i++) {
            fhu_player_info o = { sizeof(o) };
            int t = 0, bots = !strcmp(g_want, "bot");
            if (!A->player_info(p[i].name, &o) || !o.alive || (!pass && !!p[i].is_bot != bots)) continue;
            if (!pass && !bots && strcmp(g_want, "random") && !(strcmp(g_want, "me") ? has(p[i].name, g_want) : p[i].is_local)) continue;
            for (int k = 0; k < g_nwas; k++) if (!strcmp(g_was[k].name, p[i].name)) t = g_was[k].times;
            if (t < best) { best = t; count = 0; }
            if (t == best && !rnd((unsigned)++count)) pick = i;      /* any of those who were it least often */
        }
    if (pick < 0) return;
    int k = 0;
    while (k < g_nwas && strcmp(g_was[k].name, p[pick].name)) k++;
    if (k < 64) { if (k == g_nwas) { snprintf(g_was[g_nwas].name, 48, "%s", p[pick].name); g_was[g_nwas++].times = 0; } g_was[k].times++; }
    snprintf(S.seeker, sizeof(S.seeker), "%s", p[pick].name);
    fhu_player_info s = { sizeof(s) };
    S.n = 0;
    memset(&g_find, 0, sizeof(g_find));
    g_find.bot = -1; g_find.low = lowest();
    for (int i = 0; i < n && S.n < SEATS; i++) {
        fhu_player_info o = { sizeof(o) };
        if (i == pick || !A->player_info(p[i].name, &o) || !o.alive) continue;
        struct seat *q = &g_seat[S.n];
        memset(q, 0, sizeof(*q));
        snprintf(q->name, sizeof(q->name), "%.47s", p[i].name);
        q->team = p[i].team; q->bot = p[i].is_bot;
        full_health(q->name, o.max_health);
        S.seat[S.n].who = who(q->name); S.seat[S.n].rolls = ROLLS; S.seat[S.n].up = 1;
        S.n++;
        rules(q->name, PROP_NOT, N(PROP_NOT), 0);
        if (q->bot) { rules(q->name, STILL, N(STILL), 0); rules(q->name, FREE, N(FREE), 0); q->free = 1; }
        look_like(S.n - 1, (int)rnd((unsigned)g_looks));      /* (a bot gets another one with its place: bots_hide) */
    }
    rules(S.seeker, STILL, N(STILL), 0);       /* he waits */
    S.left = S.total = S.n; S.winner = 0;
    if (A->player_info(S.seeker, &s)) full_health(S.seeker, s.max_health);
    full_health(S.seeker, 0);
    static const struct { const char *name; float cooldown; } feats[4] = { { "FEAT00043_Kunai", 5 }, { "FEAT00083_LongBow", 5 }, { "FEAT00032_Fury", 0 }, { "FEAT00012_PugnoMortis", 30 } };      /* 0 = as it is */
    fhu_feat f;
    for (int i = 0; i < 4; i++) {
        if (A->feat_find(feats[i].name, &f) != 1 || !A->give_feat(S.seeker, f.id, i + 1)) { A->log("prophunt: no %s", feats[i].name); continue; }
        if (feats[i].cooldown > 0) A->feat_set(f.id, FHU_FEAT_COOLDOWN, feats[i].cooldown);
    }
    g_t0 = GetTickCount64();
    g_until = g_t0 + (ULONGLONG)g_hide * 1000;
    S.state = ST_HIDE;
    A->log("prophunt: %s is the seeker, %d props", S.seeker, S.n);
}
static void round_ends_now(void *u) {
    (void)u;
    if (S.state != ST_WON) return;
    int seeker = 1, other = 0;
    fhu_player p[64];
    int n = A->players(p, 64);
    for (int i = 0; i < n && i < 64; i++) if (!strcmp(p[i].name, S.seeker)) seeker = p[i].team;
    for (int i = 0; i < S.n; i++) if (g_seat[i].team != seeker) other = g_seat[i].team;
    A->end_round(S.winner == 1 ? seeker : other ? other : seeker == 1 ? 2 : 1);
}
static void won(int by) {
    S.winner = by; S.state = ST_WON; S.shout = 0;
    for (int i = 0; i < S.n; i++) if (S.seat[i].up) { himself(g_seat[i].name); A->fighter_rule(g_seat[i].name, "Hold", -1); }      /* here they were; nobody stays hanging in the air */
    A->log("prophunt: %s", by == 1 ? "the seeker has found everybody" : "the props win");
    A->after(3500, round_ends_now, NULL);
}
static void begin(void) {                      /* a round is about to begin */
    if (!A->is_host()) return;
    memset(&S, 0, sizeof(S));
    if (!active()) return;
    all_normal();
    A->free_for_all(1);                        /* the seeker is anybody, his own team are props too */
    A->keep_round(-1);
    g_t0 = GetTickCount64(); g_total = 0;
    S.state = ST_WAIT;
}
static void host_frame(ULONGLONG now) {
    static ULONGLONG last;
    if (!A->in_match()) { g_until += now - last; g_shout_at += now - last; }      /* paused by the menu: the time stands still too */
    last = now;
    if (S.state == ST_OFF || S.state == ST_WON || !A->in_match()) return;
    for (int i = 0; i < S.n && S.state == ST_HUNT; i++) if (g_seat[i].shout_at && now >= g_seat[i].shout_at && S.seat[i].up) shout(&g_seat[i]);
    if (S.state == ST_HIDE) bots_hide(now);
    if (now < g_next) return;
    g_next = now + 100;
    fhu_player_info o = { sizeof(o) };
    if (S.state == ST_WAIT) {                  /* until all are in: nobody new for 2 seconds */
        static fhu_player p[64];
        int n = A->players(p, 64), up = 0;
        if (n > 64) n = 64;
        for (int i = 0; i < n; i++) up += A->player_info(p[i].name, &o) && o.alive;
        if (up != g_total) { g_total = up; g_t0 = now; return; }
        if (looks_ready() && up > 1 && now - g_t0 > 2000 && A->fighting()) round_starts(p, n);
        return;
    }
    int left = 0;
    for (int i = 0; i < S.n; i++) {
        struct seat *q = &g_seat[i];
        if (!q->free && now - g_t0 > 1500) { q->free = 1; rules(q->name, FREE, N(FREE), 0); }      /* a player: his guard is down by then (input_block) */
        int up = A->player_info(q->name, &o) && o.alive;
        if (q->back_at) {                      /* a bot's hiding place was deadly: he comes back and gets another one */
            if (up) { q->back_at = 0; A->max_health(q->name, g_look[q->look].health); }
            else if (now >= q->back_at) { A->respawn(q->name); q->back_at = now + 3000; }
            left++;
            continue;
        }
        if (!up && S.seat[i].up && q->bot && S.state == ST_HIDE) { A->log("prophunt: %s fell while hiding, he comes back", q->name); q->back_at = now + 1200; q->placed = 0; left++; continue; }
        if (S.seat[i].up && !up) { himself(q->name); A->log("prophunt: %s is found", q->name); }
        S.seat[i].up = (uint8_t)up;
        left += up;
    }
    S.left = left;
    S.seconds = g_until > now ? (int)((g_until - now + 999) / 1000) : 0;
    int seeker = A->player_info(S.seeker, &o) && o.alive;
    if (!left) { won(1); return; }
    if (!seeker) { won(2); return; }
    if (S.state == ST_HIDE) {
        if (now < g_until) return;
        for (int i = 0; i < S.n; i++) g_seat[i].back_at = 0;
        rules(S.seeker, STILL, N(STILL), -1);
        S.state = ST_HUNT;
        g_until = now + (ULONGLONG)g_hunt * 1000;
        g_shout_at = now + (ULONGLONG)g_every * 1000;
        S.seconds = g_hunt;
        A->log("prophunt: the hunt begins");
        return;
    }
    if (now >= g_until) { won(2); return; }
    S.shout = g_shout_at > now ? (int)((g_shout_at - now + 999) / 1000) : 0;
    if (now >= g_shout_at) {                   /* one after the other, within three seconds; more often near the end */
        for (int i = 0; i < S.n; i++) if (S.seat[i].up) g_seat[i].shout_at = now + rnd(3000);
        g_shout_at = now + (ULONGLONG)(S.seconds <= 40 && g_every > 10 ? 10 : g_every) * 1000;
    }
}

/* ---- every PC: its own player */
static int g_frozen;
static ULONGLONG g_seen_until;                 /* a prop: the seeker sees his outline that long */
enum { WANT_ROLL = 1, WANT_SHOUT, WANT_JUMP, WANT_HOLD, WANT_GO };
static struct ask { uint32_t seq; char name[48]; int32_t what; float speed[2]; } g_ask; static int g_ask_left; static ULONGLONG g_ask_at;
static int my_seat(void) { uint32_t h = who(A->local_name()); for (int i = 0; i < S.n && i < SEATS; i++) if (S.seat[i].who == h) return i; return -1; }
static int im_seeker(void) { return S.seeker[0] && !strcmp(S.seeker, A->local_name()); }
static int pressed(int key, uint32_t pad) {    /* now, not held */
    static uint8_t was[256];
    static uint32_t pad_was;
    fhu_pad pd = { 0 };
    int down = (GetAsyncKeyState(key) & 0x8000) != 0, p = A->pad(&pd) && (pd.buttons & pad), r = A->fighting() && ((down && !was[key & 255]) || (p && !(pad_was & pad)));
    was[key & 255] = (uint8_t)down;
    pad_was = p ? pad_was | pad : pad_was & ~pad;
    return r;
}
static void asked(const struct ask *q) {      /* host: what a player wants */
    struct seat *p = seat_of(q->name);
    if (!p || (S.state != ST_HIDE && S.state != ST_HUNT) || !S.seat[p - g_seat].up) return;
    if (q->what == WANT_ROLL) roll(p);
    if (q->what == WANT_SHOUT && GetTickCount64() - p->said > 700) shout(p);
    if (q->what == WANT_JUMP) A->jump(p->name, q->speed);
    if (q->what == WANT_HOLD || q->what == WANT_GO) A->fighter_rule(p->name, "Hold", q->what == WANT_HOLD ? 1 : -1);      /* exactly where he is, in the air too */
}
static void want(int what, const float *speed) {
    struct ask q = { (uint32_t)GetTickCount64(), "", what, { 0 } };
    snprintf(q.name, sizeof(q.name), "%s", A->local_name());
    if (speed) memcpy(q.speed, speed, sizeof(q.speed));
    if (A->is_host()) { asked(&q); return; }
    g_ask = q;
    g_ask_left = 4; g_ask_at = 0;              /* sent four times, one may get lost; the host does it once */
}
static void freeze(void) { g_frozen = !g_frozen; want(g_frozen ? WANT_HOLD : WANT_GO, NULL); }
static float g_speed[2];                       /* how fast the player goes, for the jump */
static void measure(ULONGLONG now) {
    static float was[2]; static ULONGLONG at;
    fhu_player_info o = { sizeof(o) };
    if (now - at < 100 || !A->player_info(A->local_name(), &o)) return;
    float dt = (now - at) / 1000.0f;
    for (int i = 0; i < 2; i++) { float x = i ? o.y : o.x; g_speed[i] = dt < 0.5f ? (x - was[i]) / dt : 0; if (fabsf(g_speed[i]) > 7) g_speed[i] = 0; was[i] = x; }
    at = now;
}
static void player_frame(ULONGLONG now) {
    static int block, shown, plain;
    int me = my_seat(), prop = me >= 0 && S.seat[me].up, on = S.state == ST_HIDE || S.state == ST_HUNT;      /* (also while the menu pauses a match without other PCs: in_match says no then) */
    if (g_ask_left && now >= g_ask_at) { g_ask_left--; g_ask_at = now + 120; A->lan_send("prophunt", &g_ask, sizeof(g_ask)); }
    if (!on || !prop) g_frozen = 0;
    if (on && prop) {
        if (pressed(g_key_freeze, FHU_PAD_DOWN)) { freeze(); A->ui_sound(g_frozen ? 1 : 2); }
        if (pressed(g_key_roll, FHU_PAD_UP) && S.seat[me].rolls) { want(WANT_ROLL, NULL); A->ui_sound(1); }
        if (pressed(g_key_shout, FHU_PAD_LEFT)) want(WANT_SHOUT, NULL);
        measure(now);
        if (pressed(g_key_jump, FHU_PAD_A) && !g_frozen) want(WANT_JUMP, g_speed);
    }
    int b = !on ? 0 : prop ? (g_frozen ? FHU_INPUT_ALL : FHU_INPUT_FIGHT | FHU_INPUT_FEATS | FHU_INPUT_EMOTES) : im_seeker() && S.state == ST_HIDE ? FHU_INPUT_ALL : 0;
    if (b != block && (A->input_block(b) || !b)) block = b;
    static int away;                           /* the seeker who waits: the camera is far away from the map too, so that there is nothing to see behind a menu, the scoreboard or the console either */
    int blind = on && im_seeker() && S.state == ST_HIDE;
    if (blind || away) {
        static const fhu_camera nowhere = { 0, 0, -6000, 0, -89, 10 };
        A->camera_set(blind ? &nowhere : NULL);
        away = blind;
    }
    int hide = on && im_seeker();              /* names, health bars and the round map would tell him */
    if (hide != shown) { shown = hide; A->hud_show(FHU_HUD_FIGHTERS, !hide); A->hud_show(FHU_HUD_MAP, !hide); A->hud_show(FHU_HUD_CHAT, !hide); }      /* (bots call for help in the Quick Chat) */
    if ((on && prop) != plain) { plain = on && prop; A->hud_show(FHU_HUD_FEATS, !plain); }      /* a prop has none */
}
/* the bar at the top (the game's own): the seeker on one side, the props on the other, how many are left, what is going on and the time */
static void top_bar(ULONGLONG now) {
    static char was[2][64];
    static ULONGLONG next;
    char t[2][64] = { "", "" };
    if (S.state >= ST_HIDE && A->in_match()) {
        int hunter = im_seeker();
        snprintf(t[0], 64, "%s", S.state == ST_HIDE ? "HIDE" : S.state == ST_HUNT ? "HUNT" : S.winner == 1 ? "ALL FOUND" : "PROPS WIN");
        if (S.state != ST_WON) snprintf(t[1], 64, "%d:%02d", (int)S.seconds / 60, (int)S.seconds % 60);
        else snprintf(t[1], 64, " ");
        A->hud_score(0, hunter ? 1 : S.left); A->hud_score(1, hunter ? S.left : 1);
        if (now >= next) {
            static fhu_player p[64];
            int n = A->players(p, 64);
            next = now + 500;
            for (int i = 0; i < n && i < 64; i++) {
                fhu_player_info o = { sizeof(o) };
                int seeker = !strcmp(p[i].name, S.seeker);
                if (!p[i].is_local && A->player_info(p[i].name, &o)) A->hud_side(p[i].name, seeker ? !hunter : S.total > 4 && !o.alive ? -1 : hunter);      /* there is room for four */
            }
        }
    }
    for (int i = 0; i < 2; i++) if (strcmp(was[i], t[i])) { A->hud_text(i ? FHU_HUD_TIMER : FHU_HUD_ROUND, t[i]); strcpy(was[i], t[i]); }
}
static fhu_area g_bomb; static ULONGLONG g_bomb_at;           /* the last one, and when it goes off */
static void bomb_goes_off(void);
static void on_frame(const fhu_event *e, void *u) {
    (void)e; (void)u;
    ULONGLONG now = GetTickCount64();
    if (A->is_host()) host_frame(now);
    else if (S.state == ST_HIDE) looks_ready();              /* (for the names) */
    if (!A->is_host() && !active()) S.state = ST_OFF;
    if (g_bomb_at && now >= g_bomb_at) bomb_goes_off();
    player_frame(now);
    top_bar(now);
}
static void on_area(const fhu_event *e, void *u) {           /* the bomb is on its way; every PC hears of it */
    (void)u;
    const fhu_area *a = (const fhu_area *)e->data;
    if (S.state != ST_HUNT || a->id != BOMB_AREA || strcmp(a->who, S.seeker)) return;
    g_bomb = *a; g_bomb_at = GetTickCount64() + (ULONGLONG)(a->delay * 1000);
}
static void bomb_goes_off(void) {              /* on the seeker's PC the props there are outlined, a prop there is told so */
    const fhu_area *a = &g_bomb;
    g_bomb_at = 0;
    if (S.state != ST_HUNT) return;
    float r = SCAN;
    fhu_player p[64];
    int n = A->players(p, 64), hits = 0;
    for (int i = 0; i < n && i < 64; i++) {
        fhu_player_info o = { sizeof(o) };
        if (!strcmp(p[i].name, S.seeker) || !A->player_info(p[i].name, &o) || !o.alive) continue;
        float dx = o.x - a->x, dy = o.y - a->y, dz = o.z - a->z;
        if (dx * dx + dy * dy + dz * dz > r * r) continue;
        hits++;
        if (p[i].is_local) g_seen_until = GetTickCount64() + SCAN_MS;
        if (im_seeker()) A->outline(p[i].name, 0, SCAN_COLOUR, SCAN_MS);
    }
    A->log("prophunt: the bomb at %.0f %.0f %.0f shows %d props (%.1f m)", a->x, a->y, a->z, hits, r);
}
static void on_lan(const fhu_event *e, void *u) {
    (void)u;
    if (!A->is_host() || strcmp(e->s, "prophunt") || e->len != (int)sizeof(g_ask)) return;
    memcpy(&g_ask, e->data, sizeof(g_ask));    /* (the host has none of its own) */
    g_ask.name[sizeof(g_ask.name) - 1] = 0;
    static struct { uint32_t name, seq; } done[SEATS + 1];
    uint32_t h = who(g_ask.name);
    int i = 0;
    while (i < SEATS && done[i].name && done[i].name != h) i++;
    if (done[i].name == h && done[i].seq == g_ask.seq) return;      /* once */
    done[i].name = h; done[i].seq = g_ask.seq;
    asked(&g_ask);
}
static void on_match(const fhu_event *e, void *u) {
    (void)e; (void)u;
    g_nwas = g_nruled = g_nfull = 0; g_looks_done = 0; g_seen_until = 0;
    if (active() && A->is_host()) A->lock_feats(1);          /* only what is given out can be used */
    begin();
}
static void on_round(const fhu_event *e, void *u) { (void)e; (void)u; begin(); }
static void on_flow(const fhu_event *e, void *u) { (void)u; if (!strcmp(e->s, "ExitSession") || !strcmp(e->s, "QuitToMainMenu")) S.state = ST_OFF; }
static void on_mode(const fhu_event *e, void *u) {
    (void)e; (void)u;
    if (active() || S.state == ST_OFF) return;
    S.state = ST_OFF;
    if (A->is_host()) { all_normal(); A->keep_round(0); A->free_for_all(0); A->lock_feats(0); }
}

/* ---- what is drawn (render thread: it only reads) */
static void middle(const fhu_ui *ui, float y, int font, const char *t, float alpha) { ui->text(960 - ui->text_width(font, t) * 0.5f, y, font, t, alpha, 0); }
static void hud(const fhu_ui *ui, void *u) {
    (void)u;
    char t[120];
    int st = S.state, me = my_seat(), hunter = im_seeker();
    if (st < ST_HIDE || !A->in_match()) return;
    if (st == ST_WON) {
        ui->rect(560, 280, 800, 140, 0x00000090);
        middle(ui, 300, FHU_FONT_TITLE, S.winner == 1 ? "THE SEEKER WINS" : "THE PROPS WIN", 1);
        snprintf(t, sizeof(t), "Found %d of %d", (int)(S.total - S.left), (int)S.total);
        middle(ui, 370, FHU_FONT_DESC, t, 1);
        return;
    }
    if (st == ST_HIDE && hunter) {             /* he sees nothing yet */
        ui->rect(-1200, -600, 4320, 2280, 0x000000FF);
        middle(ui, 430, FHU_FONT_TITLE, "YOU ARE THE SEEKER", 1);
        snprintf(t, sizeof(t), "The props are hiding: %d", (int)S.seconds);
        middle(ui, 510, FHU_FONT_LIST, t, 1);
        middle(ui, 570, FHU_FONT_DESC, "Feats: Kunai, Long Bow, Fury and the bomb. The bomb shows the props around it.", 0.8f);
        return;
    }
    float y = FHU_OBJ_Y;
    ui->objective_title(FHU_OBJ_X, y, "Prop hunt");
    y += 62;
    if (hunter) {
        snprintf(t, sizeof(t), "Find the props %d/%d", (int)(S.total - S.left), (int)S.total);
        y += ui->objective(FHU_OBJ_X, y, 460, t, 0) + 4;
    } else if (me >= 0) {
        y += ui->objective(FHU_OBJ_X, y, 460, !S.seat[me].up ? "You were found" : st == ST_HIDE ? "Hide" : "Don't be found", S.seat[me].up ? 0 : 2) + 4;
        if (S.seat[me].up) {
            int look = S.seat[me].look - 1;
            if (g_looks_done && look >= 0 && look < g_looks) { snprintf(t, sizeof(t), "You are: %s", g_look[look].nice); ui->text(FHU_OBJ_X + 8, y + 6, FHU_FONT_DESC, t, 1, 0); y += 34; }
            snprintf(t, sizeof(t), S.seat[me].rolls ? "%c   Another object (%d left)" : "No more rolls", g_key_roll, S.seat[me].rolls);
            ui->text(FHU_OBJ_X + 8, y + 6, FHU_FONT_DESC, t, S.seat[me].rolls ? 1 : 0.5f, 0); y += 34;
            snprintf(t, sizeof(t), g_frozen ? "%c   Move again" : "%c   Freeze", g_key_freeze);
            ui->text(FHU_OBJ_X + 8, y + 6, FHU_FONT_DESC, t, 1, 0); y += 34;
            snprintf(t, sizeof(t), "%c   Shout", g_key_shout);
            ui->text(FHU_OBJ_X + 8, y + 6, FHU_FONT_DESC, t, 1, 0); y += 34;
            if (g_frozen) middle(ui, 880, FHU_FONT_LIST, "FROZEN", 1);
            if (GetTickCount64() < g_seen_until) middle(ui, 830, FHU_FONT_LIST, "THE SEEKER SEES YOU", 1);
        }
    }
    if (st == ST_HUNT && S.shout > 0) { snprintf(t, sizeof(t), "Next shout in %d", (int)S.shout); ui->text(FHU_OBJ_X + 8, y + 8, FHU_FONT_SMALL, t, 0.8f, 0); }
    if (st == ST_HIDE && S.seconds <= 3 && S.seconds > 0) { snprintf(t, sizeof(t), "%d", (int)S.seconds); middle(ui, 300, FHU_FONT_TITLE, t, 1); }
}
static void cmd(const char *a, void *u) {
    (void)u;
    char w[3][48] = { "", "", "" }, m[160];
    int n = sscanf(a ? a : "", "%47s %47s %47s", w[0], w[1], w[2]), v = atoi(w[1]);
    static const char *const names[] = { "off", "waiting", "hide", "hunt", "won" };
    if (n == 2 && !strcmp(w[0], "hide") && v >= 3 && v <= 300) { g_hide = v; snprintf(m, sizeof(m), "Prop hunt: %d seconds to hide", v); }
    else if (n == 2 && !strcmp(w[0], "hunt") && v >= 10 && v <= 1800) { g_hunt = v; snprintf(m, sizeof(m), "Prop hunt: %d seconds to find them", v); }
    else if (n == 2 && !strcmp(w[0], "shout") && v >= 5 && v <= 600) { g_every = v; snprintf(m, sizeof(m), "Prop hunt: the props shout every %d seconds", v); }
    else if (n == 2 && !strcmp(w[0], "seeker")) { snprintf(g_want, sizeof(g_want), "%s", w[1]); snprintf(m, sizeof(m), "Prop hunt: the seeker of the next round: %s", g_want); }
    else if (n == 3 && !strcmp(w[0], "key") && w[2][0] && !w[2][1] && isalnum((unsigned char)w[2][0]) && (!strcmp(w[1], "roll") || !strcmp(w[1], "freeze") || !strcmp(w[1], "shout"))) {
        int k = toupper((unsigned char)w[2][0]);
        char b[2] = { (char)k, 0 };
        if (w[1][0] == 'r') g_key_roll = k; else if (w[1][0] == 'f') g_key_freeze = k; else g_key_shout = k;
        A->save_set("prophunt", w[1], b);
        snprintf(m, sizeof(m), "Prop hunt: %s is on %c (saved)", w[1], k);
    } else if (n == 1 && !strcmp(w[0], "roll")) { want(WANT_ROLL, NULL); snprintf(m, sizeof(m), "Prop hunt: rolled"); }           /* the same as the keys, for tests */
    else if (n == 1 && !strcmp(w[0], "freeze")) { freeze(); snprintf(m, sizeof(m), "Prop hunt: %s", g_frozen ? "frozen" : "not frozen"); }
    else if (n == 1 && !strcmp(w[0], "say")) { want(WANT_SHOUT, NULL); snprintf(m, sizeof(m), "Prop hunt: shouted"); }
    else if (n == 1 && !strcmp(w[0], "jump")) { want(WANT_JUMP, g_speed); snprintf(m, sizeof(m), "Prop hunt: jumped"); }
    else if (n == 1 && !strcmp(w[0], "objects")) { for (int i = 0; i < g_looks; i++) A->log("  %s (%s), %.0f health", g_look[i].object, g_look[i].nice, g_look[i].health); snprintf(m, sizeof(m), "Prop hunt: %d objects (in the log)", g_looks); }
    else if (n > 0) snprintf(m, sizeof(m), "fh_prophunt hide | hunt | shout <seconds>, seeker random | me | bot | <name>, key roll | freeze | shout <key>");
    else snprintf(m, sizeof(m), "Prop hunt: %s, seeker %s, %d of %d props left, %d s", names[S.state], S.seeker[0] ? S.seeker : "-", (int)S.left, (int)S.total, (int)S.seconds);
    A->print(m);
}
__declspec(dllexport) int fhu_mod_init(const fhu_api *api) {
    A = api;
    if (api->version < 12 || api->size < sizeof(fhu_api)) return 1;
    g_seed = (unsigned)GetTickCount64();
    char k[4];
    if (api->save_get("prophunt", "roll", k, sizeof(k)) && k[0]) g_key_roll = k[0];
    if (api->save_get("prophunt", "freeze", k, sizeof(k)) && k[0]) g_key_freeze = k[0];
    if (api->save_get("prophunt", "shout", k, sizeof(k)) && k[0]) g_key_shout = k[0];
    api->add_gamemode("prophunt", "One seeker, everybody else hides as an object of the map");
    api->add_command("fh_prophunt", "Prop hunt: status; hide, hunt, shout <seconds>, seeker random | me | bot | <name>, key ...", "hide|hunt|shout|seeker|key", cmd, NULL);
    api->add_hud("prophunt", hud, NULL);
    api->share("prophunt", &S, sizeof(S));
    api->on(FHU_EV_FRAME, on_frame, NULL);
    api->on(FHU_EV_AREA, on_area, NULL);
    api->on(FHU_EV_MATCH_START, on_match, NULL);
    api->on(FHU_EV_ROUND_START, on_round, NULL);
    api->on(FHU_EV_GAMEMODE, on_mode, NULL);
    api->on(FHU_EV_FLOW, on_flow, NULL);
    api->on(FHU_EV_LAN, on_lan, NULL);
    return 0;
}
