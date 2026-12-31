/* featgive.c (included by fhu_core.inc.c, 2026-12-22): any feat into a hero's feat slot during a match, for mods (API version 9
 * give_feat, feat_get, feat_find) and fh_feat.
 *
 * The game's own way (its test command DTestScriptEquipFeat, FUN_1415ed544 "equip feat (featName) on player with index (index)", and the
 * bots, FUN_14180d4b4): the fighter event 0x48e3ebba, sent with FUN_140bf3034(DAT_144632538, fighter, 0x48e3ebba, data) like the match
 * events (fightinfo.c fi_match_event): the game sends it to every PC and runs it at the same moment. data (0x10 bytes, made by
 * FUN_1417b3028): +0 the FeatDescriptor, +8 the slot 0-3, +0xC flags (the test command sends 0). Sent across by the feat's object id
 * (FUN_1417b3038), so the feat must be loaded on every PC. The fighter's handler FUN_14154b8ec puts it into his feat state (part 0x34,
 * 0x1E0 bytes a slot, the feat at +0x1A0) through the feat controller FUN_1416267f8 (fighter +0x4CA0): no check that it is one of his
 * hero's feats. The feat's own slot is its tier: descriptor +0x438 - 1.
 *
 * The feats (feat_table.h): all of them are loaded in every match, the story's own (Campaign_*) too, although those are only in one data
 * file (seen in Hero Tactics, 2026-12-22). Nearly all of the story's have tier 1. */
#include "feat_table.h"
#define FT_N ((int)(sizeof(g_ft_feats) / sizeof(g_ft_feats[0])))
static void *g_ft_handle[FT_N];                 /* looked up once (one reference kept, like mod_desc) */
#define FT_PIC 3                                 /* the cards show HUDTexture (+0xF8): the white sign; +0x8 is the same on a dark square */

static uint8_t *ft_desc(int i) {
    if (i < 0 || i >= FT_N) return NULL;
    if (!g_ft_handle[i])
        g_ft_handle[i] = ((void *(*)(void *, uint64_t, uint64_t))(g_game_base + 0x0076C654))(g_game_base + 0x03E85C60, g_ft_feats[i].id, 0);
    uint8_t *d = handle_obj(g_ft_handle[i]);
    return d && rd_ok(d, 0x460) ? d : NULL;
}
static int ft_has(const char *s, const char *part) {     /* part in s, any case */
    for (size_t k = strlen(part); *s; s++) if (!_strnicmp(s, part, k)) return 1;
    return 0;
}
static int ft_index(uint64_t id) {
    for (int i = 0; i < FT_N; i++) if (g_ft_feats[i].id == id) return i;
    return -1;
}

/* 0 = past the last, 1 = loaded now (can be given), 2 = in the game but not loaded in this match. Main thread */
static int api_feat_get(int i, fhu_feat *out) {
    if (i < 0 || i >= FT_N) return 0;
    uint8_t *d = ft_desc(i);
    if (out) {
        if (d) fi_feat_fill(out, d);
        else memset(out, 0, sizeof(*out));
        out->id = g_ft_feats[i].id;
        if (d) loc_text(out->text_id, out->name, sizeof(out->name));
        if (!out->name[0]) snprintf(out->name, sizeof(out->name), "%s", g_ft_feats[i].name);
        out->slot = d ? *(uint8_t *)(d + 0x438) : 0;       /* the feat's own slot (tier 1-4) */
    }
    return d ? 1 : 2;
}
/* by the game's internal name (FEAT00026_DoomBanner, Campaign_FeatPickup_FireStorm ...) or its name in the menus; 1/2 as feat_get */
static int api_feat_find(const char *name, fhu_feat *out) {
    if (!name || !name[0]) return 0;
    for (int i = 0; i < FT_N; i++) if (!_stricmp(g_ft_feats[i].name, name)) return api_feat_get(i, out);
    fhu_feat f;
    for (int i = 0; i < FT_N; i++) if (api_feat_get(i, &f) == 1 && !_stricmp(f.name, name)) { if (out) *out = f; return 1; }
    return 0;
}

/* The feat's UI data (UIFeatDescriptorData, inline at descriptor +0x250): +0x88 DisplayName, +0xB8 Description (text id +0 of each, so
 * descriptor +0x2D8 / +0x308); pictures (UITextureResource, 0x28 bytes, +0x10 = handle of the picture, its id at handle +0x10): +0x8
 * RewardTexture, +0x30, +0x60, +0xF8 HUDTexture, +0x120, +0x148. */
static const uint16_t g_ft_pic_at[] = { 0x8, 0x30, 0x60, 0xf8, 0x120, 0x148 };
static uint64_t ft_picture(uint8_t *d, int k) {
    uint8_t *h = rd_ok(d, 0x460) ? *(uint8_t **)(d + 0x250 + g_ft_pic_at[k] + 0x10) : NULL;
    return rd_ok(h, 0x18) ? *(uint64_t *)(h + 0x10) : 0;
}
/* version 9: the feat's description in the game's language; 1 = there is one */
static int api_feat_text(uint64_t feat_id, char *out, int len) {
    int i = ft_index(feat_id);
    uint8_t *d = i >= 0 ? ft_desc(i) : NULL;
    if (!out || len <= 0) return 0;
    out[0] = 0;
    if (!d) return 0;
    loc_text(*(uint32_t *)(d + 0x308), out, len);
    return out[0] != 0;
}
/* for the overlay's cards (overlay.cpp): the id of the feat's picture, 0 = not a feat or none */
uint64_t fhx_feat_picture(uint64_t feat_id) {
    int i = ft_index(feat_id);
    uint8_t *d = i >= 0 ? ft_desc(i) : NULL;
    return d ? ft_picture(d, FT_PIC) : 0;
}

/* Locked feats (version 9 lock_feats): the game asks FUN_141501c88(fighter's feat context, the feat's own slot 1-4) whether a feat may be used.
 * How depends on the mode's FeatsUnlock (match settings +0x164: 0 BountyLevel = the kills in Elimination, 1 AlwaysUnlocked, 2 ExternalEvent,
 * 3 ManualUnlock = only feats handed out with flag 1 of the event above; bit 8 of the slot's +0x1D5 = unlocked, also what the HUD's lock
 * shows). With lock_feats on, the answer is like the one of ManualUnlock in every mode; the mode's settings stay as they are.
 * One difference: ManualUnlock looks at the slot with the feat's tier as its number; here a given feat counts in any slot, so that more than one
 * of the story's feats can be used. All PCs run the
 * same simulation, so the host's setting goes to the others with the rules (rules.c). */
static volatile LONG g_ft_lock;
typedef uint8_t (*pfn_FeatUnlocked)(uint8_t *ctx, uint32_t slot);
static pfn_FeatUnlocked orig_FeatUnlocked;
static uint8_t hook_FeatUnlocked(uint8_t *ctx, uint32_t slot) {
    if (slot < 1 || slot > 4 || !rule_extra_now(RX_FEATS)) return orig_FeatUnlocked(ctx, slot);
    uint8_t *lay = *(uint8_t **)(ctx + 8);
    uint8_t *p = ((uint8_t *(*)(void *, void *, uint32_t))(g_game_base + 0x00BFD33C))(lay, *(void **)(ctx + 0x90), *(uint32_t *)(lay + 0x34));
    for (int s = 0; p && s < 4; s++, p += 0x1e0) {
        uint8_t *d = *(uint8_t **)(p + 0x1a0);
        if (d && d[0x438] == slot && (p[0x1d5] & 8)) return 1;
    }
    return 0;
}
static void ft_lock_set(int on, const char *who) {
    if (InterlockedExchange(&g_ft_lock, on ? 1 : 0) == (on ? 1 : 0)) return;
    conlog(on ? "~ feats: locked, only given ones can be used (%s)" : "~ feats: the mode's own unlocking again (%s)", who);
}
static int api_lock_feats(int on) {              /* host */
    if (!orig_FeatUnlocked || g_link_role == 2) return 0;
    ft_lock_set(on, "a mod");
    rule_extra_set(RX_FEATS, on ? 1 : 0);
    return 1;
}
#include "featanim.c"
/* Using a given feat. The hero's animation does it (featanim.c). For what it doesn't start (a hero whose moveset isn't known, a boss) the feat is used from here
 * without one: the same call (FUN_141625a94) at the first moment the game's own check says it can be used (FUN_14161c768 = 9: unlocked, not active, no cooldown,
 * a charge left, its condition, a target; FUN_14161c8d4: the place was confirmed; FUN_1414f6614: not in a state without feats).
 * In the simulation step of every PC, from the replicated input (fighter +0xAE0: +0x1B 0x40 pressed, 0x80 cancelled, +0x1C & 7 the slot). */
static void ft_use_tick(uint8_t *f, uint32_t now) {
    if (!fi_is_fighter(f)) return;
    int player = fi_kind(f) == 1;                            /* bots: only a given feat with a confirmed place (place_feat) */
    uint8_t *st = fi_part(f, 0x34), *in = f + 0xAE0, *hp = fi_part(f, 0x38), *mn = fi_part(f, 0x24);
    if (!st || !hp || !mn || *(int *)(hp + 0x10) <= *(int *)(hp + 0x18)) return;
    for (int s = 0; s < 4; s++) if (*(void **)(st + s * 0x1e0 + 0x1a0) && (st[s * 0x1e0 + 0x1d5] & 8)) { fa_seen(f, now); break; }
    if (in[0x1B] & 0x80) { if (player) { fa_cancel(f); return; } }      /* cancelled */
    for (uint32_t s = 0; s < 4; s++) {
        uint8_t *q = st + s * 0x1e0, *d = *(uint8_t **)(q + 0x1a0);
        fa_changed(f, q, s);
        int pressed = (in[0x1B] & 0x40) && (in[0x1C] & 7) == s;
        if (pressed && player) fa_pressed(f, s, now);
        if (!d || !(q[0x1d5] & 8) || !d[0x439] || *(int *)(d + 0x64) != 0 || (!player && !(q[0x1d6] & 0xe))) continue;
        if (!player) q[0x1d5] |= 4;                           /* "its own condition is met": the game works that out for players only */
        if (!fa_direct(f, d, s, !player, ((player && pressed) || (q[0x1d6] & 0xe)) && ((char (*)(void *))(g_game_base + 0x0161C8D4))(q), now)) continue;
        if (((int (*)(void *, int, void *))(g_game_base + 0x0161C768))(q, 0, NULL) != 9 || !((char (*)(void *))(g_game_base + 0x0161C8D4))(q)
            || ((char (*)(void *))(g_game_base + 0x014F6614))(mn)) continue;
        static volatile LONG logs;
        float at[3];
        memcpy(at, q + 0x18c, sizeof(at));                    /* the confirmed place (0x7f7fffff = none) */
        if ((q[0x1d6] & 6) && InterlockedIncrement(&logs) <= 100) conlog("~ feats: at %u slot %u goes to %.1f %.1f %.1f", now, s + 1, at[0], at[1], at[2]);
        ((void (*)(void *, uint32_t, void *, uint32_t, void *))(g_game_base + 0x01625A94))(f + 0x4CA0, now, st, s, NULL);
        fa_used(f, s, now);
        return;
    }
}

static void featlock_install(uint8_t *base) {
    fa_install(base);
    static const uint8_t e[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10 };
    orig_FeatUnlocked = (pfn_FeatUnlocked)install_detour_to((void **)&orig_FeatUnlocked, base + 0x01501C88, e, sizeof(e), (void *)hook_FeatUnlocked, "FeatUnlocked");
}

/* host, in a match: 1 = sent (every PC puts it in at the same moment) */
static int api_give_feat(const char *name, uint64_t feat_id, int slot) {
    uint8_t *f = api_fighter(name);
    int i = ft_index(feat_id);
    uint8_t *d = i >= 0 ? ft_desc(i) : NULL;
    if (g_link_role == 2 || !f || !d || slot < 0 || slot > 4) return 0;
    if (!slot) slot = *(uint8_t *)(d + 0x438);
    if (slot < 1 || slot > 4) slot = 1;
    uint8_t data[0x10];
    memset(data, 0, sizeof(data));
    ((void (*)(void *))(g_game_base + 0x017B3028))(data);
    *(uint8_t **)data = d;
    *(int *)(data + 8) = slot - 1;
    if (rule_extra_now(RX_FEATS)) data[0xc] |= 1;                /* unlocked at once */
    int r = ((int (*)(void *, void *, uint32_t, void *))(g_game_base + 0x00BF3034))(*(void **)(g_game_base + 0x04632538), f, 0x48e3ebba, data);
    conlog(r != -1 ? "~ feats: %s gets %s in slot %d" : "! feats: the game refused %s's feat %s", name, g_ft_feats[i].name, slot);
    return r != -1;
}

/* version 9: the place for an aimed feat (Catapult, Arrow Storm ...) in slot 1-4, as if it had been aimed at and confirmed: the message 0x5348d9dd of the
 * game's aiming { target, x y z, slot }, which every PC gets at the same moment. Main thread, host. 0 = no feat there that is aimed */
static uint64_t ft_target(uint8_t *f, const float *xyz) {     /* what the messages have at +0 for their target (FUN_140be5f2c): the fighter who stands there, up to 3 m away, or 0 */
    static fhu_player p[FHU_PL_MAX];
    uint8_t *sol[64], *best = NULL;
    float bd = 9.0f;
    int n = api_players(p, FHU_PL_MAX), k = sol_list(0, sol, 64);
    if (n > FHU_PL_MAX) n = FHU_PL_MAX;
    if (k > 64) k = 64;
    for (int i = 0; i < n + k; i++) {
        uint8_t *o = i < n ? api_fighter(p[i].name) : sol[i - n], *hp = o && o != f && fi_is_fighter(o) ? fi_part(o, 0x38) : NULL;
        if (!hp || *(int *)(hp + 0x10) <= *(int *)(hp + 0x18)) continue;
        float dx = *(float *)(o + 0x40) - xyz[0], dy = *(float *)(o + 0x44) - xyz[1], dz = *(float *)(o + 0x48) - xyz[2], d = dx * dx + dy * dy + dz * dz;
        if (d < bd) { bd = d; best = o; }
    }
    return best ? *(uint64_t *)(best + 0xd0) : 0;
}
static int api_place_feat(const char *name, int slot, const float *xyz) {
    uint8_t *f = api_fighter(name), *st = f ? fi_part(f, 0x34) : NULL;
    if (g_link_role == 2 || !g_ft_lock || !st || !xyz || slot < 1 || slot > 4) return 0;
    uint8_t *d = *(uint8_t **)(st + (slot - 1) * 0x1e0 + 0x1a0);
    uint8_t *aim = d ? ((uint8_t *(*)(void *))(g_game_base + 0x0161F724))(d) : NULL;
    if (!aim || !(aim[0x12c] || aim[0x12d])) {               /* thrown (Fire Flask, Javelin, Kunai ...): the message of the throw's aiming, 0xd370d340 (FUN_141564dd0) */
        uint8_t *shot = d ? ((uint8_t *(*)(void *))(g_game_base + 0x0161FA94))(d) : NULL, t[0x40];
        if (!shot) return 0;
        /* the way it flies (FUN_1419ce858): start + direction * speed (+0x4C) * t, down by gravity (9.81 * +0x98) * t * t / 2, for as long as its range (+0x90) lasts */
        float from[3] = { *(float *)(f + 0x40), *(float *)(f + 0x44), *(float *)(f + 0x48) + 1.6f }, to[3] = { xyz[0], xyz[1], xyz[2] + 1.0f }, dir[3], speed = *(float *)(shot + 0x4c), g = 9.81f * *(float *)(shot + 0x98);
        if (!(speed > 1.0f && speed < 500.0f)) speed = 20.0f;
        if (!(g >= 0.0f && g < 500.0f)) g = 0.0f;
        float dx = to[0] - from[0], dy = to[1] - from[1], h = to[2] - from[2], r = sqrtf(dx * dx + dy * dy), s2 = speed * speed, up;
        if (r < 0.5f) r = 0.5f;
        if (g < 0.01f) up = h / r;                 /* tan of the angle: straight, or the flatter of the two arcs that hit; too far = 45 degrees */
        else { float q = s2 * s2 - g * (g * r * r + 2 * h * s2); up = q >= 0 ? (s2 - sqrtf(q)) / (g * r) : 1.0f; }
        float c = 1.0f / sqrtf(1.0f + up * up);
        dir[0] = dx / r * c; dir[1] = dy / r * c; dir[2] = up * c;
        from[0] += dx / r * 0.6f; from[1] += dy / r * 0.6f;        /* from the hand, not from inside him */
        memset(t, 0, sizeof(t));
        ((void (*)(void *))(g_game_base + 0x017B35D8))(t);
        memcpy(t + 8, from, 12); memcpy(t + 0x14, to, 12); memcpy(t + 0x20, dir, 12);      /* where it starts, where it lands, its direction (length 1) */
        *(float *)(t + 0x2c) = *(float *)(shot + 0x90) / (speed * c);
        *(int *)(t + 0x30) = slot - 1;
        *(uint64_t *)t = ft_target(f, xyz);
        return ((int (*)(void *, void *, uint32_t, void *))(g_game_base + 0x00BF3034))(*(void **)(g_game_base + 0x04632538), f, 0xd370d340, t) != -1;
    }
    uint8_t data[0x20];
    memset(data, 0, sizeof(data));
    ((void (*)(void *))(g_game_base + 0x017B372C))(data);
    *(uint64_t *)data = ft_target(f, xyz);         /* a feat for one fighter (Harsh Judgment ...) */
    memcpy(data + 8, xyz, 12);
    *(int *)(data + 0x14) = slot - 1;
    return ((int (*)(void *, void *, uint32_t, void *))(g_game_base + 0x00BF3034))(*(void **)(g_game_base + 0x04632538), f, 0x5348d9dd, data) != -1;
}

/* version 9: how often the feat in slot 1-4 can still be used: 0 = used up (the game takes it out of the slot a moment later: an
 * empty slot is 0 too), -1 = no limit. The slot's +0x1B4; only feats with descriptor
 * +0x43B count (the story's pickups: flasks, javelins ...), FUN_1416267f8 */
static int api_feat_left(const char *name, int slot) {
    uint8_t *f = api_fighter(name), *st = f && slot >= 1 && slot <= 4 ? fi_part(f, 0x34) : NULL;
    uint8_t *d = st ? *(uint8_t **)(st + (slot - 1) * 0x1e0 + 0x1a0) : NULL;
    return !st ? -1 : !d ? 0 : d[0x43b] ? *(int *)(st + (slot - 1) * 0x1e0 + 0x1b4) : -1;
}

/* version 11: a value of a feat in this match, for everyone who has it: the cooldown (descriptor +0x74, seconds). The host's go to the others, "FHU1|FSET|<feat>:<what>:<value x100>,..", every second; the
 * game's own is back after the match */
#define FTUNE_N 16
static struct ftune { uint64_t id; int what, v, was, on; } g_ftune[FTUNE_N];      /* on: it is in the game now, was = the game's own */
static volatile LONG g_ftune_n;
static int ftune_put(struct ftune *t, int v, int read) {
    int i = ft_index(t->id);
    uint8_t *d = i >= 0 ? ft_desc(i) : NULL;
    if (!d) return 0;
    if (read) t->was = (int)(*(float *)(d + 0x74) * 100 + 0.5f);
    *(float *)(d + 0x74) = v / 100.0f;
    return 1;
}
static void ftune_back(void) {                     /* main thread, or before the heroes of a match are in */
    LONG n = InterlockedExchange(&g_ftune_n, 0);
    for (LONG i = 0; i < n; i++) if (g_ftune[i].on) { ftune_put(&g_ftune[i], g_ftune[i].was, 0); g_ftune[i].on = 0; }
}
static int ftune_set(uint64_t id, int what, int v) {
    LONG i = 0, n = g_ftune_n;
    while (i < n && (g_ftune[i].id != id || g_ftune[i].what != what)) i++;
    if (i < n && g_ftune[i].v == v && g_ftune[i].on) return 1;
    if (i >= FTUNE_N) return 0;
    if (i == n) { memset(&g_ftune[i], 0, sizeof(g_ftune[i])); g_ftune[i].id = id; g_ftune[i].what = what; }
    if (!ftune_put(&g_ftune[i], v, !g_ftune[i].on)) return 0;
    g_ftune[i].v = v; g_ftune[i].on = 1;
    if (i == n) InterlockedIncrement(&g_ftune_n);
    conlog("~ feats: %llx: cooldown %.1f s in this match (the game's own: %.1f)", (unsigned long long)id, v / 100.0f, g_ftune[i].was / 100.0f);
    return 1;
}
static int api_feat_set(uint64_t id, int what, float value) {
    if (g_link_role == 2 || !mods_in_match() || what != FHU_FEAT_COOLDOWN || !(value >= 0 && value <= 3600)) return 0;
    return ftune_set(id, what, (int)(value * 100 + 0.5f));
}
static void ftune_send(void) {                     /* link thread, host */
    char m[900];
    int k = snprintf(m, sizeof(m), "FHU1|FSET|");
    for (LONG i = 0; i < g_ftune_n; i++) k += snprintf(m + k, sizeof(m) - k, "%llx:%d:%d,", (unsigned long long)g_ftune[i].id, g_ftune[i].what, g_ftune[i].v);
    if (g_ftune_n) link_send_all(m, k);
}
static struct { volatile LONG full; char t[900]; } g_ftune_rx;
static void ftune_recv(const char *t) { if (!g_ftune_rx.full) { snprintf(g_ftune_rx.t, sizeof(g_ftune_rx.t), "%s", t); InterlockedExchange(&g_ftune_rx.full, 1); } }
static void ftune_flush(void) { InterlockedExchange(&g_ftune_rx.full, 0); }
static void ftune_tick(void) {                     /* main thread, a PC that joined */
    if (!g_ftune_rx.full) return;
    unsigned long long id; int what, v, used;
    for (const char *t = g_ftune_rx.t; mods_in_match() && sscanf(t, "%llx:%d:%d,%n", &id, &what, &v, &used) == 3; t += used) if (what == FHU_FEAT_COOLDOWN) ftune_set(id, what, v);
    InterlockedExchange(&g_ftune_rx.full, 0);
}

static void feat_command(void *console, const char *a) {      /* fh_feat <who> <feat> [slot] | fh_feat list [text] */
    char w[48] = "", rest[200] = "", m[300];
    if (sscanf(a ? a : "", "%47s %199[^\n]", w, rest) < 1) w[0] = 0;
    if (!_stricmp(w, "info")) {                                 /* developer: the feat's pictures and description */
        fhu_feat f;
        int st = api_feat_find(rest, &f), i = st ? ft_index(f.id) : -1;
        uint8_t *d = i >= 0 ? ft_desc(i) : NULL;
        if (!d) { console_print(console, "fh_feat info: no such feat loaded"); return; }
        char t[200];
        api_feat_text(f.id, t, sizeof(t));
        snprintf(m, sizeof(m), "%s (%llx): %s", f.name, (unsigned long long)f.id, t);
        console_print(console, m);
        int k = snprintf(m, sizeof(m), "  pictures:");
        for (int j = 0; j < 6; j++) k += snprintf(m + k, sizeof(m) - k, " +%x=%llx", g_ft_pic_at[j], (unsigned long long)ft_picture(d, j));
        console_print(console, m);
        return;
    }
    if (!_stricmp(w, "allow")) {                                /* developer: feats in this match also in a mode without them */
        if (rest[0]) api_rule("AllowFeats", rest[0] == '1' ? 1 : -1);
        console_print(console, rule_get(0xd4395562) == 1 ? "fh_feat allow 1: feats work in every mode (this match)" : "fh_feat allow 0: as the mode has it");
        return;
    }
    if (!_stricmp(w, "carrier")) { g_fa_force = atoi(rest); fa_reset(); console_print(console, g_fa_force ? "fh_feat carrier: this one for every borrowed move" : "fh_feat carrier 0: chosen as usual"); return; }
    if (!_stricmp(w, "anim")) { if (rest[0]) { g_fa_on = orig_FeatCond && orig_FeatEvent ? atoi(rest) : 0; g_fal_alone = g_fa_on == 3; if (!g_fa_on) fa_reset(); } console_print(console, g_fa_on ? "fh_feat anim 1: given feats with an animation" : "fh_feat anim 0: without"); return; }
    if (!_stricmp(w, "place")) {                                /* developer: an aimed feat of a fighter goes to where another one is */
        char who1[48] = "", who2[48] = "";
        int sl = 1;
        static fhu_player pp[FHU_PL_MAX];
        int np1 = api_players(pp, FHU_PL_MAX);
        fhu_player_info to;
        const char *n1 = sscanf(rest, "%47s %d %47s", who1, &sl, who2) == 3 ? fi_name_like(who1, pp, np1) : NULL, *n2 = n1 ? fi_name_like(who2, pp, np1) : NULL;
        int ok = 0;
        memset(&to, 0, sizeof(to)); to.size = sizeof(to);
        if (n2 && api_player_info(n2, &to)) { float at[3] = { to.x, to.y, to.z }; ok = api_place_feat(n1, sl, at); }
        console_print(console, ok ? "fh_feat place: sent" : "fh_feat place <who> <slot> <at whom>: needs fh_feat lock 1 and an aimed feat in that slot (host)");
        return;
    }
    if (!_stricmp(w, "lock")) {                                 /* developer: only given feats */
        if (rest[0]) api_lock_feats(rest[0] == '1');
        console_print(console, g_ft_lock ? "fh_feat lock 1: only given feats can be used (this match)" : "fh_feat lock 0: as the mode has it");
        return;
    }
    if (!_stricmp(w, "slots")) {                                /* developer: the four slots, * = can be used */
        static fhu_player pl[FHU_PL_MAX];
        int c = mods_in_match() ? api_players(pl, FHU_PL_MAX) : 0;
        const char *n = c ? fi_name_like(rest[0] ? rest : "me", pl, c > FHU_PL_MAX ? FHU_PL_MAX : c) : NULL;
        uint8_t *f = n ? api_fighter(n) : NULL, *pt = f ? fi_part(f, 0x34) : NULL;
        int k = snprintf(m, sizeof(m), pt ? "fh_feat slots:" : "fh_feat slots: only in a match");
        for (int s = 1; pt && s <= 4; s++) {
            fhu_feat t;
            int has = api_player_feat(n, s, &t);
            uint8_t *q = pt + (s - 1) * 0x1e0;
            k += snprintf(m + k, sizeof(m) - k, "  %d%s %s", s, q[0x1d5] & 8 ? "*" : "", has ? t.name : "-");
            if (has) k += snprintf(m + k, sizeof(m) - k, " (%02x %02x %d use %d)", q[0x1d5], q[0x1d6], *(int *)(q + 0x1b4), ((int (*)(void *, int, void *))(g_game_base + 0x0161C768))(q, 0, NULL));
        }
        console_print(console, m);
        return;
    }
    if (!_stricmp(w, "list")) {
        int shown = 0, n = 0, all = 0;
        fhu_feat f;
        for (int i = 0; i < FT_N; i++) {
            int st = api_feat_get(i, &f);
            if (rest[0] && !ft_has(g_ft_feats[i].name, rest) && !ft_has(f.name, rest)) continue;
            all++;
            if (st != 1) continue;
            n++;
            if (shown < 30) {
                snprintf(m, sizeof(m), "  %-44s %s (slot %d)", g_ft_feats[i].name, f.name, f.slot);
                console_print(console, m);
                shown++;
            }
        }
        snprintf(m, sizeof(m), "fh_feat list: %d loaded now of %d%s", n, all, n > shown ? " (first 30 shown; add a text)" : "");
        console_print(console, m);
        return;
    }
    fhu_player p[FHU_PL_MAX];
    int np = mods_in_match() ? api_players(p, FHU_PL_MAX) : 0, slot = 0;
    if (np > FHU_PL_MAX) np = FHU_PL_MAX;
    const char *who = w[0] && np ? fi_name_like(w, p, np) : NULL;
    size_t L = strlen(rest);
    if (L > 2 && rest[L - 2] == ' ' && rest[L - 1] >= '1' && rest[L - 1] <= '4') { slot = rest[L - 1] - '0'; rest[L - 2] = 0; }
    fhu_feat f;
    int st = rest[0] ? api_feat_find(rest, &f) : 0;
    if (!rest[0] || !w[0]) snprintf(m, sizeof(m), "Usage: fh_feat <who> <feat> [slot 1-4] | fh_feat list [text]   (who = part of a name, or me)");
    else if (!np) snprintf(m, sizeof(m), "fh_feat: only in a match");
    else if (!who) snprintf(m, sizeof(m), "fh_feat: nobody with that name (fh_fighters)");
    else if (!st) snprintf(m, sizeof(m), "fh_feat: no feat '%s' (fh_feat list)", rest);
    else if (st == 2) snprintf(m, sizeof(m), "fh_feat: %s is not loaded in this match", rest);
    else snprintf(m, sizeof(m), api_give_feat(who, f.id, slot) ? "fh_feat: %s gets %s" : "fh_feat: not possible now (only the host can)", who, f.name);
    console_print(console, m);
}
