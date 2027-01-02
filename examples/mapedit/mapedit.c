/* mapedit: a map editor (API version 10, 2026-12-25). fh_mapedit in a match (host) opens it: you leave your hero and fly over the map.
 *   - right mouse button held = look around, W A S D = fly, E / Q = up and down, Shift = fast, Ctrl = slow
 *   - Tab = the list of about 14000 objects of the game, with a search and groups. The one you choose hangs at the mouse, where it points on the map; click = put it there (and one more hangs at the
 *     mouse when it moves on), wheel = turn it, X + wheel = tilt it back and forward, C + wheel = tilt it to the side, T = upright again, Ctrl + wheel = its size, R / F = higher and lower, G = a grid,
 *     Esc = nothing in the hand
 *   - M (or an arrow key) = move it with the keys: arrows or W A S D as you look, Q / E = turn it, Shift = fast, Ctrl = finely; M again = back to the mouse and the flying
 *   - with an empty hand: click an object = take it up again, C = a copy of it, Delete = away with it, Z = undo
 *   - pointing at something of the map itself shows its name; when it is one of the objects that can be placed, C takes one like it into the hand
 *   - objects can be only seen, solid, spikes (who is thrown into them dies), fire (burns) or a wall (who is thrown at it is stunned: solid objects do that by themselves where they are closed, a wall
 *     does it on all sides, also a bush or a doorway); spikes and fires of the game are that by themselves
 *   - ballistas and levers are to be used as on the maps, once that is switched on in the list. A lever moves the nearest trap or gate, or what you connect it with: L at the lever, L at the other one. Any object can be its gate
 *   - ladders can be climbed (the group Ladders, 3 to 12 metres; they can't be made bigger or smaller)
 *   - the placed objects have a list too; a layout is kept in <mod folder>\maps\<name>.txt (also fh_prop save / load <name>, and the Map editor tab of OfflineTool)
 * Shows camera_get / camera_set, hud_show, trace, mouse, mouse_look, ray, line, prop_* and rule. Screens are drawn on another thread than the one the API wants to be called from, so the screen only
 * notes what to do and FHU_EV_FRAME does it (camera_set may be called from any thread). */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <stddef.h>
#include "fhu_api.h"

#define MAXP 512
#define RAD 0.0174533f
static const fhu_api *A;
enum { P_FLY, P_LIST, P_PLACED };
static volatile LONG g_page;
enum { DO_NOTHING, DO_TAKE, DO_PICK, DO_COPY, DO_PUT, DO_DROP, DO_REMOVE, DO_UNDO, DO_SAVE, DO_LOAD, DO_CLEAR, DO_NEXT, DO_LINK };
static volatile LONG g_do; static volatile LONG g_arg;       /* what the screen wants; the frame does it */
static char g_find[40], g_file[40] = "mymap", g_note[120]; static ULONGLONG g_note_at;
static int g_usable = -1;                        /* ballistas and levers can be used (props_usable) */
static int g_hits[20000], g_nhits, g_group, g_kind, g_freeze = 1, g_asked;
typedef struct obj {                             /* a fhu_prop, and how it is tilted */
    int32_t prop; char name[64]; float x, y, z, heading, size; int32_t solid, ready; float pitch, roll; } obj;
_Static_assert(offsetof(obj, pitch) == sizeof(fhu_prop) && offsetof(obj, x) == offsetof(fhu_prop, x) && offsetof(obj, solid) == offsetof(fhu_prop, solid), "obj begins like fhu_prop");
static obj g_there[MAXP]; static float g_box[MAXP][6]; static volatile LONG g_nthere;       /* what is there and how big it is */
static obj g_hand;                          /* the one that hangs at the mouse; prop 0 = none */
static float g_handbox[6];
static int g_new;                                /* it is a new one (else: taken up again, g_was) */
static obj g_was;
static float g_lift;                             /* metres above the point */
static int g_grid;                               /* 0 = off, else in half metres */
static fhu_camera g_cam; static int g_cam_on;
static float g_from[3], g_dir[3]; static int g_ray;          /* the line through the mouse (screen thread) */
static fhu_trace g_hit; static int g_hit_ok;
static ULONGLONG g_other_at;                     /* since when the line hits something else than g_hit */
static int g_keys;                               /* the keys move the object, not the mouse */
static float g_free[2];                          /* where they moved it, before the grid */
static int g_next;                               /* one was put down or copied: the next one (g_hand without a number) comes when the mouse moves on */
static int g_still, g_grab;                      /* taken up: it stays until the mouse moves, then keeps its distance to it */
static float g_off[3], g_from0[3], g_dir0[3]; static ULONGLONG g_still_at;
static int g_link;                               /* the lever that is being connected, 0 = none */
static int g_over = -1;                          /* the object under the mouse: its place in g_there */
static struct { int what; obj p; } g_undo[64]; static int g_nundo;      /* DO_PUT: it was added, DO_PICK: it was moved, DO_REMOVE: it was removed; p = as it was before */
static SRWLOCK g_lock = SRWLOCK_INIT;
static ULONGLONG g_last;                         /* when the screen was drawn last */

static float turned(float h) { return fmodf(fmodf(h, 360) + 360, 360); }
static float signed_(float h) { h = turned(h); return h > 180 ? h - 360 : h; }
static void note(const char *t) { snprintf(g_note, sizeof(g_note), "%s", t); g_note_at = GetTickCount64(); }
static int has(const char *s, const char *t) {
    for (; *s; s++) { size_t i = 0; while (t[i] && tolower((unsigned char)s[i]) == tolower((unsigned char)t[i])) i++; if (!t[i]) return 1; }
    return !*t;
}
/* "GEN_PRO_K_BarrelStack_01A" -> "Barrel Stack 01A" */
static const char *nice(const char *n, char *o, size_t len) {
    const char *p = n;
    for (int k = 0; k < 4; k++) { const char *u = strchr(p, '_'); if (!u || u - p > 5 || !u[1]) break; int low = 0; for (const char *c = p; c < u; c++) low |= islower((unsigned char)*c); if (low) break; p = u + 1; }
    size_t k = 0;
    for (const char *c = p; *c && k + 2 < len; c++) {
        if (*c == '_') { o[k++] = ' '; continue; }
        if (c > p && isupper((unsigned char)*c) && islower((unsigned char)c[-1])) o[k++] = ' ';
        o[k++] = *c;
    }
    o[k] = 0;
    return o;
}
/* the groups go by the part of the name that the game's makers used for it */
static const char *g_groups[] = { "Everything", "Things", "Buildings and walls", "Rocks, ground, water", "Trees and plants", "Lights, fire, smoke, weather", "Traps: spikes and fires", "Ladders", "Backdrops of the maps", "Experimental" };
static int ends(const char *s, const char *t) { size_t a = strlen(s), b = strlen(t); return a >= b && !strcmp(s + a - b, t); }
static int trap(const char *n) {                 /* the spike traps and fires that do all they do on the maps */
    return has(n, "GP_INT_FireDamageVolume") ? ends(n, "LargeFire") || ends(n, "LargeFire_B") || ends(n, "LargeFire_Village") || ends(n, "MediumFire")
                                             : has(n, "GP_INT_") && (has(n, "SpikeWall") || has(n, "SpikeBarricade")) && !has(n, "_C_");
}
static int group_of(const char *n) {
    if (trap(n)) return 6;
    if (has(n, "_INT_N_Ladder") && ends(n, "m")) return 7;
    if (has(n, "GP_INT_") && !has(n, "FireDamageVisual") && !has(n, "Loot_Token")) return 9;       /* the other things of the game's events: many only stand there, or do less than on the maps */
    if (has(n, "_VIS_")) return 8;
    static const char *const fx[] = { "_LIG_", "_AMB_", "GFX_", "Ashfeld_", "Myre_", "Valkenheim_", "Fire", "Smoke", "Torch", "Light", "Fog", "Candle", "Glow", "Ember" };
    for (size_t i = 0; i < sizeof(fx) / sizeof(fx[0]); i++) if (has(n, fx[i])) return 5;
    return has(n, "_VEG_") ? 4 : has(n, "_ROC_") || has(n, "_GRD_") || has(n, "_TER_") || has(n, "_WAT_") || has(n, "_GRA_") ? 3 : has(n, "_STR_") || has(n, "_ARC_") || has(n, "_BLD_") ? 2 : 1;
}
/* what it does: the first one goes by the object */
static const char *g_kinds[] = { "As it should", "Only seen", "Solid", "Spikes: deadly to be thrown into", "Fire: burns who stands in it", "Wall: stuns who is thrown at it", "Breaks under who stands on it", "Can be used, as on the maps" };
static int kind_auto(const char *n) {
    if (has(n, "GP_INT_") && has(n, "Spike")) return FHU_PROP_SPIKES;        /* the game's own spike traps; all others with "Spike" in their name only look like it (or are stands, stakes, rocks) */
    if (has(n, "GP_INT_") && (has(n, "FireDamageVolume") || (has(n, "FirePropagation") && !has(n, "_Oil")))) return FHU_PROP_FIRE;      /* and its fires */
    static const char *const use[] = { "Ballista", "Lever", "PitCover" };
    if (has(n, "GP_INT_") && !has(n, "_Spear") && !has(n, "Broken") && !has(n, "Contents") && !has(n, "Cauldron")) for (size_t i = 0; i < sizeof(use) / sizeof(use[0]); i++) if (has(n, use[i])) return FHU_PROP_USE;      /* the game's own things to use */
    if (has(n, "BreakableIce")) return FHU_PROP_BREAKS;                     /* the ice of Ice Brawlers */
    return FHU_PROP_SOLID;
}
static int kind_of(const char *n) { return g_kind ? g_kind - 1 : kind_auto(n); }
static void find(void) {
    g_nhits = 0;
    const char *n;
    for (int i = 0; (n = A->prop_name(i)) && g_nhits < 20000; i++) { char t[80]; if ((!g_group || group_of(n) == g_group) && (has(n, g_find) || has(nice(n, t, sizeof(t)), g_find))) g_hits[g_nhits++] = i; }
}

/* ---- main thread ---- */
static void undo_add(int what, const obj *p) {
    if (g_nundo == 64) { memmove(g_undo, g_undo + 1, 63 * sizeof(g_undo[0])); g_nundo--; }
    g_undo[g_nundo].what = what; g_undo[g_nundo++].p = *p;
}
static void freeze(int on) {                     /* nobody fights or walks while you build */
    static const char *const r[] = { "Movement", "Sprint", "LightAttack", "StrongAttack", "ZoneAttack", "GuardBreak", "Throw", "Dodge" };
    static int is;
    if (is == on) return;
    is = on;
    for (size_t i = 0; i < sizeof(r) / sizeof(r[0]); i++) A->rule(r[i], on ? 0 : -1);
}
static void game_hud(int on) { for (int i = FHU_HUD_TOP; i <= FHU_HUD_RETICLE; i++) A->hud_show(i, on); }
static void stay(void) { g_still = g_grab = 1; g_still_at = GetTickCount64(); memcpy(g_from0, g_from, 12); memcpy(g_dir0, g_dir, 12); memset(g_off, 0, 12); g_free[0] = g_hand.x; g_free[1] = g_hand.y; }
static void put(const obj *p) { A->prop_move(p->prop, &p->x, p->heading, p->size); A->prop_tilt(p->prop, p->pitch, p->roll); }
static void axes(const obj *p, float *m) {        /* its right, its front, its up */
    float c = cosf(p->heading * RAD), s = sinf(p->heading * RAD), cp = cosf(p->pitch * RAD), sp = sinf(p->pitch * RAD), cr = cosf(p->roll * RAD), sr = sinf(p->roll * RAD);
    const float right[3] = { c, -s, 0 }, up[3] = { -s * sp, -c * sp, cp };
    m[3] = s * cp; m[4] = c * cp; m[5] = sp;
    for (int k = 0; k < 3; k++) { m[k] = right[k] * cr - up[k] * sr; m[6 + k] = up[k] * cr + right[k] * sr; }
}
static int take_new(const char *name, float heading, float size, int solid, float pitch, float roll) {       /* a new one into the hand */
    float at[3] = { g_hand.x, g_hand.y, g_hand.z };
    int p = A->prop_add(name, at, heading, size, solid | FHU_PROP_DRAFT);      /* the other PCs of a LAN match get it when it is put down */
    if (!p) { note("Not possible now (only in a match, on LAN only the host; at most 512 objects)"); g_hand.prop = 0; return 0; }
    snprintf(g_hand.name, sizeof(g_hand.name), "%s", name);
    g_hand.prop = p; g_hand.heading = heading; g_hand.size = size; g_hand.solid = solid; g_hand.pitch = pitch; g_hand.roll = roll; g_new = 1;
    if (pitch != 0 || roll != 0) A->prop_tilt(p, pitch, roll);
    return 1;
}
static int g_swap;
static void let_go(void) {                     /* nothing in the hand any more: a new one is gone, one that was there is where it was */
    if (g_hand.prop && g_new) A->prop_remove(g_hand.prop);
    else if (g_hand.prop) { put(&g_was); A->prop_draft(g_was.prop, 0); }
    g_hand.prop = 0; g_swap = 0;
}
static void on_plane(const fhu_trace *h, const float *from, const float *dir, float *at) {      /* the plane that was hit last, met by the line of now: the answers of trace are a moment old */
    float t = 12;
    if (h->hit) {
        float q = (h->x - from[0]) * h->nx + (h->y - from[1]) * h->ny + (h->z - from[2]) * h->nz, dn = dir[0] * h->nx + dir[1] * h->ny + dir[2] * h->nz;
        float d = sqrtf((h->x - from[0]) * (h->x - from[0]) + (h->y - from[1]) * (h->y - from[1]) + (h->z - from[2]) * (h->z - from[2]));
        t = dn < -0.02f ? q / dn : d;
        if (!(t > 0.5f) || t > d * 1.5f + 2) t = d;
    }
    for (int i = 0; i < 3; i++) at[i] = from[i] + dir[i] * t;
}
static void on_frame(const fhu_event *e, void *u) {
    (void)e; (void)u;
    static obj last;
    if (!A->in_match() && g_asked) { g_asked = 0; g_freeze = 1; }
    if (strcmp(A->screen(), "mapedit") || !A->in_match()) {       /* closed: the camera and the fight are the game's again */
        if (g_cam_on) {
            g_cam_on = 0; g_next = g_keys = 0; A->camera_set(NULL); freeze(0); game_hud(1);
            let_go();
        }
        return;
    }
    if (!g_asked) {                          /* with somebody else in the match he goes on playing, if you don't choose otherwise */
        fhu_player p[64];
        int n = A->players(p, 64);
        g_asked = 1;
        for (int k = 0; k < n && k < 64; k++) if (!p[k].is_bot && !p[k].is_local) g_freeze = 0;
    }
    freeze(g_freeze);
    game_hud(0);
    AcquireSRWLockExclusive(&g_lock);
    LONG what = InterlockedExchange(&g_do, DO_NOTHING);
    int i = g_arg, n = g_nthere;
    if (what == DO_TAKE || what == DO_COPY || what == DO_PICK) {
        let_go();
        g_hand.prop = 0; g_next = g_keys = g_still = g_grab = 0; memset(g_off, 0, 12);
    }
    if (what == DO_NEXT && g_next) { obj h = g_hand; g_next = 0; take_new(h.name, h.heading, h.size, h.solid, h.pitch, h.roll); }
    if (what == DO_TAKE) {
        const char *name = A->prop_name(i);
        g_lift = 0;
        if (g_hit_ok) { g_hand.x = g_hit.x; g_hand.y = g_hit.y; g_hand.z = g_hit.z; }
        if (name) take_new(name, floorf((g_cam.heading + 180) / 15 + 0.5f) * 15, 1, kind_of(name), 0, 0);
        g_page = P_FLY;
    }
    if (what == DO_COPY && i >= 0 && i < n) { g_hand = g_there[i]; g_hand.prop = 0; g_new = 1; g_lift = 0; stay(); g_grab = 0; g_next = 1; note("Copied: it comes when the mouse moves"); }
    if (what == DO_PICK && i >= 0 && i < n) {
        g_hand = g_was = g_there[i]; g_new = 0; g_swap = 0;
        if (!A->prop_draft(g_hand.prop, 1)) { obj h = g_hand; g_swap = h.prop; take_new(h.name, h.heading, h.size, h.solid, 0, 0); }      /* (a ladder on a LAN: another one, this goes when it is put down) */
         g_lift = 0; g_page = P_FLY; stay();
        fhu_camera c = g_cam;                    /* from the list: go there */
        float dx = g_hand.x - c.x, dy = g_hand.y - c.y, dz = g_hand.z - c.z;
        if (dx * dx + dy * dy + dz * dz > 40 * 40) { g_cam.x = g_hand.x - 8 * sinf(c.heading * RAD); g_cam.y = g_hand.y - 8 * cosf(c.heading * RAD); g_cam.z = g_hand.z + 5; g_cam.pitch = -30; }
    }
    if (what == DO_PUT && g_hand.prop) {
        undo_add(g_new ? DO_PUT : DO_PICK, g_new ? &g_hand : &g_was);
        put(&g_hand); A->prop_draft(g_hand.prop, 0);
        if (g_swap) { undo_add(DO_REMOVE, &g_was); A->prop_remove(g_swap); g_swap = 0; g_new = 0; }
        g_hand.prop = 0;
        if (g_new) { stay(); g_grab = 0; g_next = 1; } else g_keys = 0;
    }
    if (what == DO_DROP) g_next = g_keys = 0;
    if (what == DO_DROP) let_go();
    if (what == DO_REMOVE && i >= 0 && i < n) { undo_add(DO_REMOVE, &g_there[i]); A->prop_remove(g_there[i].prop); }
    if (what == DO_UNDO) {
        if (!g_nundo) note("Nothing to undo");
        else {
            obj p = g_undo[--g_nundo].p; int w = g_undo[g_nundo].what;
            if (w == DO_PUT) A->prop_remove(p.prop);
            else if (w == DO_PICK) put(&p);
            else { int now = A->prop_add(p.name, &p.x, p.heading, p.size, p.solid); if (p.pitch != 0 || p.roll != 0) A->prop_tilt(now, p.pitch, p.roll); for (int k = 0; k < g_nundo; k++) if (g_undo[k].p.prop == p.prop) g_undo[k].p.prop = now; }
            note(w == DO_PUT ? "Undone: it is gone again" : w == DO_PICK ? "Undone: back where it was" : "Undone: it is there again");
        }
    }
    if (what == DO_LINK && i >= 0 && i < n) {      /* L at a lever, then L at what it shall move */
        char t[80], q[120];
        if (has(g_there[i].name, "Lever") && g_link != g_there[i].prop) { g_link = g_there[i].prop; note("Point at the gate, door or trap it shall move and press L (L at the lever again: whatever is nearest)"); }
        else if (!g_link) note("L connects a lever: point at the lever first");
        else { int same = g_link == g_there[i].prop, ok = A->prop_link(g_link, same ? 0 : g_there[i].prop); g_link = 0; snprintf(q, sizeof(q), !ok ? "Not possible: the lever has to be one to use" : same ? "The lever moves what is nearest" : "The lever moves %.80s now", nice(g_there[i].name, t, sizeof(t))); note(q); }
    }
    if (what == DO_CLEAR) { A->prop_remove(0); g_hand.prop = 0; g_next = g_nundo = 0; }
    char m[120];
    if (what == DO_SAVE) { int k = A->props_save(g_file); if (k < 0) note("Not saved: use letters, digits, _ and - in the name"); else { snprintf(m, sizeof(m), "Saved %d objects as %s", k, g_file); note(m); } }
    if (what == DO_LOAD) { int k = A->props_load(g_file); if (k < 0) snprintf(m, sizeof(m), "There is no layout called %s", g_file); else snprintf(m, sizeof(m), "Loaded %d objects of %s", k, g_file); note(m); }
    /* what the mouse points at, and the object in the hand goes there */
    if (g_ray && g_page == P_FLY) {
        float to[3] = { g_from[0] + g_dir[0] * 150, g_from[1] + g_dir[1] * 150, g_from[2] + g_dir[2] * 150 };
        fhu_trace t;
        if (A->trace(g_from, to, g_hand.prop, &t)) {
            ULONGLONG now = GetTickCount64();    /* at an edge it hits this and that in turn: something that is far from the last one counts when it stays for a moment */
            float a[3], b[3];
            on_plane(&g_hit, g_from, g_dir, a); on_plane(&t, g_from, g_dir, b);
            if (!g_hit_ok || (t.hit == g_hit.hit && (t.nz < 0.5f) == (g_hit.nz < 0.5f) && fabsf(a[0] - b[0]) + fabsf(a[1] - b[1]) + fabsf(a[2] - b[2]) < 0.6f)) g_other_at = 0;
            else if (!g_other_at) g_other_at = now;
            if (!g_other_at || now - g_other_at > 120) { g_hit = t; g_hit_ok = 1; g_other_at = 0; }
        }
    }
    if (g_hand.prop && memcmp(&g_hand, &last, sizeof(last))) { put(&g_hand); last = g_hand; }
    n = 0;
    for (int k = 0; n < MAXP && A->prop_get(k, (fhu_prop *)&g_there[n]); k++) {
        A->prop_tilted(g_there[n].prop, &g_there[n].pitch, &g_there[n].roll);
        float *b = g_box[n];
        if (!A->prop_bounds(g_there[n].prop, b, b + 3)) for (int i = 0; i < 6; i++) b[i] = i < 3 ? -0.3f : 0.3f;      /* (a light, a flame: something to point at) */
        if (g_there[n].prop == g_hand.prop) { memcpy(g_handbox, b, sizeof(g_handbox)); continue; }
        n++;
    }
    g_nthere = n;
    ReleaseSRWLockExclusive(&g_lock);
}

/* ---- the screen ---- */
static void ask(int what, int arg) { g_arg = arg; InterlockedExchange(&g_do, what); }
static void box(const fhu_ui *ui, const obj *p, const float *b, uint32_t c) {       /* the edges of its box */
    float m[9], v[8][3];
    if (!(b[3] > b[0])) return;
    axes(p, m);
    for (int i = 0; i < 8; i++) for (int k = 0; k < 3; k++) v[i][k] = (&p->x)[k] + b[i & 1 ? 3 : 0] * m[k] + b[i & 2 ? 4 : 1] * m[3 + k] + b[i & 4 ? 5 : 2] * m[6 + k];
    for (int i = 0; i < 8; i++) for (int e = 1; e < 8; e <<= 1) if (!(i & e)) ui->line(v[i], v[i | e], 2, c);
}
static float ray_box(const float *from, const float *dir, const obj *p, const float *b) {      /* how far away the line meets it, -1 = not */
    if (!(b[3] > b[0])) return -1;
    float m[9], o[3] = { 0 }, v[3] = { 0 }, t0 = 0, t1 = 1e9f;
    axes(p, m);
    for (int i = 0; i < 3; i++) for (int k = 0; k < 3; k++) { o[i] += (from[k] - (&p->x)[k]) * m[i * 3 + k]; v[i] += dir[k] * m[i * 3 + k]; }
    for (int i = 0; i < 3; i++) {
        if (fabsf(v[i]) < 1e-6f) { if (o[i] < b[i] || o[i] > b[i + 3]) return -1; continue; }
        float a = (b[i] - o[i]) / v[i], c = (b[i + 3] - o[i]) / v[i];
        if (a > c) { float t = a; a = c; c = t; }
        if (a > t0) t0 = a;
        if (c < t1) t1 = c;
    }
    return t0 <= t1 ? t0 : -1;
}
static void fly(const fhu_ui *ui, const fhu_mouse *m, float dt) {
    if (m->down & 2) { ui->mouse_look(); g_cam.heading += m->dx * 0.12f; g_cam.pitch -= m->dy * 0.12f; }
    if (g_cam.pitch > 89) g_cam.pitch = 89;
    if (g_cam.pitch < -89) g_cam.pitch = -89;
    if (g_keys && (g_hand.prop || g_next)) return;      /* the keys are the object's */
    int ctrl = ui->key_down(FHU_KEY_CTRL);
    float v = (ui->key_down(FHU_KEY_SHIFT) ? 30.0f : ctrl ? 2.0f : 9.0f) * dt, h = g_cam.heading * RAD, p = g_cam.pitch * RAD;
    float f = (float)(ui->key_down('W') - ui->key_down('S')) * v, r = (float)(ui->key_down('D') - ui->key_down('A')) * v;
    g_cam.x += f * sinf(h) * cosf(p) + r * cosf(h); g_cam.y += f * cosf(h) * cosf(p) - r * sinf(h);
    g_cam.z += f * sinf(p) + (float)(ui->key_down('E') - ui->key_down('Q')) * v;
}
/* the keys move the object: away, closer, left and right as you look; with a grid along its lines, one step for each press */
static void keys(const fhu_ui *ui, float dt) {
    static int was; static float held;
    int f = (ui->key_down(FHU_KEY_UP) || ui->key_down('W')) - (ui->key_down(FHU_KEY_DOWN) || ui->key_down('S')), r = (ui->key_down(FHU_KEY_RIGHT) || ui->key_down('D')) - (ui->key_down(FHU_KEY_LEFT) || ui->key_down('A'));
    int ctrl = ui->key_down(FHU_KEY_CTRL), now = (f + 1) * 3 + r + 1, step = g_grid && now != was && (f || r);
    float h = g_grid ? floorf(g_cam.heading / 90 + 0.5f) * 90 * RAD : g_cam.heading * RAD, v = (ui->key_down(FHU_KEY_SHIFT) ? 8.0f : ctrl ? 0.3f : 2.0f) * dt;
    held = now == was ? held + dt : 0; was = now;
    if (step) { v = g_grid * 0.5f; g_free[0] = g_hand.x; g_free[1] = g_hand.y; } else if (g_grid && held < 0.35f) v = 0;
    g_free[0] += v * (f * sinf(h) + r * cosf(h)); g_free[1] += v * (f * cosf(h) - r * sinf(h));
    g_hand.heading += (float)(ui->key_down('E') - ui->key_down('Q')) * (ctrl ? 15 : 90) * dt;
    float up = (float)(ui->key_down('R') - ui->key_down('F')) * (ctrl ? 0.3f : 1.5f) * dt;
    g_hand.z += up; g_lift += up;
    g_hand.x = g_free[0]; g_hand.y = g_free[1];
    if (g_grid) { float g = g_grid * 0.5f; g_hand.x = floorf(g_hand.x / g + 0.5f) * g; g_hand.y = floorf(g_hand.y / g + 0.5f) * g; }
}
/* the object of the list that a part of the map is a copy of ("GEN_PRO_K_Crate_03A_012" -> "GEN_PRO_K_Crate_03A"), -1 = none */
static int like(const char *n) {
    static char was[80]; static int is = -1;
    if (!strcmp(was, n)) return is;
    char s[80];
    snprintf(was, sizeof(was), "%s", n); snprintf(s, sizeof(s), "%s", n); is = -1;
    size_t k = strlen(s);
    while (k > 4 && isdigit((unsigned char)s[k - 1]) && isdigit((unsigned char)s[k - 2]) && isdigit((unsigned char)s[k - 3]) && s[k - 4] == '_') s[k -= 4] = 0;      /* _012 */
    if (k > 4 && !strcmp(s + k - 4, "_GRP")) s[k - 4] = 0;
    const char *t;
    for (int i = 0; (t = A->prop_name(i)); i++) if (!_stricmp(t, s)) { is = i; break; }
    if (is < 0 && has(n, "Ballista")) for (int i = 0; (t = A->prop_name(i)); i++) if (!strcmp(t, "GEN_PRO_K_Ballista_04A")) { is = i; break; }      /* the ones to shoot with are made by the fight, not by the map: the same as a thing */
    return is;
}
static void draw_fly(const fhu_ui *ui, float dt) {
    char s[80], b[200];
    fhu_mouse m;
    ui->begin(0, 0);
    ui->mouse(&m);
    AcquireSRWLockExclusive(&g_lock);
    fly(ui, &m, dt);
    g_ray = ui->ray(m.x, m.y, g_from, g_dir);
    int looking = (m.down & 2) != 0, have = g_hand.prop != 0 || g_next;
    int arrow = ui->key_down(FHU_KEY_UP) || ui->key_down(FHU_KEY_DOWN) || ui->key_down(FHU_KEY_LEFT) || ui->key_down(FHU_KEY_RIGHT);
    if (have && (ui->key('M') || (arrow && !g_keys))) {
        A->ui_sound(1);
        g_keys = !g_keys;
        g_free[0] = g_hand.x; g_free[1] = g_hand.y;
        if (!g_keys) stay();                     /* the mouse has it again: no jump */
    }
    int moved = (g_dir[0] * g_dir0[0] + g_dir[1] * g_dir0[1] + g_dir[2] * g_dir0[2] < 0.9998f) || fabsf(g_from[0] - g_from0[0]) + fabsf(g_from[1] - g_from0[1]) + fabsf(g_from[2] - g_from0[2]) > 0.2f;
    if (g_next && (g_keys ? arrow || ui->key_down('W') || ui->key_down('A') || ui->key_down('S') || ui->key_down('D') : g_ray && moved)) ask(DO_NEXT, 0);
    if (g_hand.prop) {
        int ctrl = ui->key_down(FHU_KEY_CTRL), shift = ui->key_down(FHU_KEY_SHIFT);
        int x = ui->key_down('X'), y = ui->key_down('C'), climb = has(g_hand.name, "_INT_N_Ladder");
        if ((x || y || ui->key('T')) && climb) { if (m.wheel != 0 || !(x || y)) note("Ladders stay upright, or nobody could climb them"); }
        else if (ui->key('T')) g_hand.pitch = g_hand.roll = 0;
        else if (x) g_hand.pitch = turned(g_hand.pitch + m.wheel * (shift ? 1 : 15));
        else if (y) g_hand.roll = turned(g_hand.roll + m.wheel * (shift ? 1 : 15));
        if (ctrl) g_hand.size *= powf(1.1f, m.wheel); else if (!x && !y) g_hand.heading += m.wheel * (shift ? 1 : 15);
        if (g_hand.size < 0.05f) g_hand.size = 0.05f;
        if (g_hand.size > 20) g_hand.size = 20;
        float up = g_keys ? 0 : (float)(ui->key_down('R') - ui->key_down('F')) * 1.5f * dt;
        g_lift += up;
        if (g_keys) keys(ui, dt);
        else if (g_still && (!moved || (g_grab && GetTickCount64() - g_still_at < 200))) g_hand.z += up;     /* (by then the line goes through it to what is behind) */
        else if (g_ray) {
            float at[3], push[3] = { 0 };
            fhu_trace none = { 0 };
            on_plane(g_hit_ok ? &g_hit : &none, g_from, g_dir, at);
            int wall = g_hit.nz < 0.5f, tilted_ = g_hand.pitch != 0 || g_hand.roll != 0;
            if (g_hit_ok && g_hit.hit && (wall || tilted_) && g_handbox[3] > g_handbox[0]) {       /* a wall (or a ceiling): beside it, not in it. Tilted: on the ground, not deeper in it than upright */
                float a[9], in = 0, up_ = 0;
                obj flat = g_hand; flat.pitch = flat.roll = 0;
                for (int j = 0; j < (wall ? 1 : 2); j++) {
                    axes(j ? &flat : &g_hand, a);
                    for (int i = 0; i < 8; i++) {
                        float d = 0;
                        for (int k = 0; k < 3; k++) d += (g_handbox[i & 1 ? 3 : 0] * a[k] + g_handbox[i & 2 ? 4 : 1] * a[3 + k] + g_handbox[i & 4 ? 5 : 2] * a[6 + k]) * (&g_hit.nx)[k];
                        if (d < *(j ? &up_ : &in)) *(j ? &up_ : &in) = d;
                    }
                }
                in = fminf(in - up_, 0);
                push[0] = -g_hit.nx * in; push[1] = -g_hit.ny * in; push[2] = -g_hit.nz * in;
            }
            if (g_still && g_grab) {             /* where he took it: it keeps that distance to the mouse, if it isn't far */
                float a0[3];                     /* where the mouse pointed then */
                on_plane(g_hit_ok ? &g_hit : &none, g_from0, g_dir0, a0);
                g_off[0] = g_hand.x - a0[0] - push[0]; g_off[1] = g_hand.y - a0[1] - push[1]; g_off[2] = g_hand.z - g_lift - a0[2] - push[2];
                if (fabsf(g_off[0]) + fabsf(g_off[1]) + fabsf(g_off[2]) > 5) memset(g_off, 0, 12);
            }
            g_still = 0;
            for (int i = 0; i < 3; i++) at[i] += push[i] + g_off[i];
            if (g_grid) { float g = g_grid * 0.5f; at[0] = floorf(at[0] / g + 0.5f) * g; at[1] = floorf(at[1] / g + 0.5f) * g; }
            g_hand.x = at[0]; g_hand.y = at[1]; g_hand.z = at[2] + g_lift;
        }
        box(ui, &g_hand, g_handbox, 0xFFE9A0C0);
    }
    /* the one under the mouse */
    float best = g_hit_ok && g_hit.hit ? sqrtf((g_hit.x - g_from[0]) * (g_hit.x - g_from[0]) + (g_hit.y - g_from[1]) * (g_hit.y - g_from[1]) + (g_hit.z - g_from[2]) * (g_hit.z - g_from[2])) + 1.5f : 150;
    g_over = -1;
    for (int i = 0; i < g_nthere && !have && !looking && g_ray; i++) { float t = ray_box(g_from, g_dir, &g_there[i], g_box[i]); if (t >= 0 && t < best) { best = t; g_over = i; } }
    int over = g_over, placed = g_nthere;
    obj o = have ? g_hand : over >= 0 ? g_there[over] : g_hand;
    if (over >= 0) box(ui, &o, g_box[over], 0x8FD3FFFF);
    char map[80] = "";
    if (!have && !looking && over < 0 && g_ray && g_hit_ok && !g_hit.prop) snprintf(map, sizeof(map), "%s", g_hit.name);
    int same = map[0] ? like(map) : -1;
    ReleaseSRWLockExclusive(&g_lock);
    /* what it is */
    char tilt[60] = "";
    if (o.pitch != 0 || o.roll != 0) snprintf(tilt, sizeof(tilt), "   tilted %.0f %s, %.0f %s", fabsf(signed_(o.pitch)), signed_(o.pitch) < 0 ? "forward" : "back", fabsf(signed_(o.roll)), signed_(o.roll) < 0 ? "left" : "right");
    if (have || over >= 0) snprintf(b, sizeof(b), "%s   turned %.0f%s   size %.2f%s%s", nice(o.name, s, sizeof(s)), turned(o.heading), tilt, o.size, o.solid == FHU_PROP_SPIKES ? "   spikes" : o.solid == FHU_PROP_FIRE ? "   fire" : o.solid == FHU_PROP_WALL ? "   wall" : o.solid == FHU_PROP_BREAKS ? "   breaks" : o.solid == FHU_PROP_USE ? "   to use" : o.solid ? "" : "   only seen", have && g_lift > 0.01f ? "   lifted" : have && g_lift < -0.01f ? "   lowered" : "");
    else if (map[0]) snprintf(b, sizeof(b), same >= 0 ? "Of the map: %s   C: take one like it" : "Of the map: %s   (can't be placed)", same >= 0 ? A->prop_name(same) : map);
    else snprintf(b, sizeof(b), "%d placed. Tab: choose an object. Click one to move it.", placed);
    ui->rect(60, 60, ui->text_width(FHU_FONT_VALUE, b) + 40, 56, 0x000000A0);
    ui->text(80, 72, FHU_FONT_VALUE, b, 1, 0);
    if (g_grid) { snprintf(b, sizeof(b), "Grid %.1f m", g_grid * 0.5f); ui->text(80, 124, FHU_FONT_SMALL, b, 0.8f, 0); }
    if (g_note[0] && GetTickCount64() - g_note_at < 5000) ui->text(80, g_grid ? 150 : 124, FHU_FONT_SMALL, g_note, 0.9f, 900);
    fhu_legend H[] = { { FHU_KEY_MOUSE, "Put it here" }, { 'M', g_keys ? "Move with the mouse" : "Move with the keys" }, { 'G', "Grid" }, { FHU_KEY_TAB, "Objects" }, { FHU_KEY_ESC, "Empty hand" } };
    static const fhu_legend E[] = { { FHU_KEY_MOUSE, "Take" }, { 'C', "Copy" }, { FHU_KEY_DELETE, "Remove" }, { 'Z', "Undo" }, { FHU_KEY_1, "Placed objects" }, { FHU_KEY_TAB, "Objects" }, { FHU_KEY_ESC, "Close" } };
    if (g_usable < 0) g_usable = A->props_usable(-1);
    int c = ui->footer(have && g_keys ? "{W}{A}{S}{D} or arrows: move   {Q}{E} turn   {X}{C}{WHEEL} tilt   {T} upright   {R}{F} up, down   {SHIFT} fast   {CTRL} finely   {CTRL}{WHEEL} size"
                            : have ? "{WHEEL} turn   {X}{WHEEL} tilt back, forward   {C}{WHEEL} to the side   {T} upright   {SHIFT} finely   {CTRL}{WHEEL} size   {R}{F} up, down   {RMB} look"
                            : g_usable ? "{RMB} hold: look   {W}{A}{S}{D} fly   {E}{Q} up, down   {SHIFT} fast   {CTRL} slow   {L} connect a lever"
                            : "{RMB} hold: look   {W}{A}{S}{D} fly   {E}{Q} up, down   {SHIFT} fast   {CTRL} slow", have ? H : E, have ? 5 : 7);
    int click = m.pressed & 1 && c < 0;
    if (have) {
        if (click && !looking) { if (g_hand.prop) { A->ui_sound(1); ask(DO_PUT, 0); } }
        else if (c == 1) { A->ui_sound(1); g_keys = !g_keys; g_free[0] = g_hand.x; g_free[1] = g_hand.y; if (!g_keys) stay(); }
        else if (c == 2 || ui->key('G')) { static const int g[] = { 0, 1, 2, 4 }; int i = 0; while (i < 3 && g[i] != g_grid) i++; g_grid = g[(i + 1) % 4]; A->ui_sound(1); }
        else if (c == 3 || ui->key(FHU_KEY_TAB)) { A->ui_sound(1); g_page = P_LIST; }
        else if (c == 4 || ui->key(FHU_KEY_ESC)) { A->ui_sound(2); ask(DO_DROP, 0); }
    } else {
        if (click && over >= 0) { A->ui_sound(1); ask(DO_PICK, over); }
        else if ((c == 1 || ui->key('C')) && over >= 0) { A->ui_sound(1); ask(DO_COPY, over); }
        else if ((c == 1 || ui->key('C')) && same >= 0) { A->ui_sound(1); ask(DO_TAKE, same); }
        else if ((c == 2 || ui->key(FHU_KEY_DELETE)) && over >= 0) { A->ui_sound(1); ask(DO_REMOVE, over); }
        else if (g_usable && ui->key('L') && over >= 0) { A->ui_sound(1); ask(DO_LINK, over); }
        else if (c == 3 || ui->key('Z')) { A->ui_sound(1); ask(DO_UNDO, 0); }
        else if (c == 4 || ui->key(FHU_KEY_1)) { A->ui_sound(1); g_page = P_PLACED; }
        else if (c == 5 || ui->key(FHU_KEY_TAB)) { A->ui_sound(1); g_page = P_LIST; }
        else if (c == 6 || ui->key(FHU_KEY_ESC)) { A->ui_sound(2); ui->close(); }
    }
    ui->end();
}
static void draw_list(const fhu_ui *ui) {
    char t[120];
    int first = 0, last = -1, placed = g_page == P_PLACED, n = placed ? (int)g_nthere : g_nhits, top = placed ? 1 : 5;
    float x = FHU_OPT_X, r = FHU_OPT_ROW, y = FHU_OPT_Y + (placed ? 0 : 3 * r) + 64, w = 900;      /* y: the list */
    int rows = placed ? 8 : 5;
    ui->begin(0.45f, 0);
    ui->page_title("Map editor");
    if (!placed) {
        if (ui->edit(x, y - 5 * r, w, "Search", g_find, sizeof(g_find), "all objects")) find();
        if (ui->choice(x, y - 4 * r, w, "Group", g_groups, 10, &g_group)) find();
        ui->choice(x, y - 3 * r, w, "What it does", g_kinds, 8, &g_kind);
        ui->toggle(x, y - 2 * r, w, "Nobody moves while you build", &g_freeze);
        if (g_usable < 0) g_usable = A->props_usable(-1);
        if (ui->toggle(x, y - r, w, "Ballistas, levers (unfinished)", &g_usable)) A->props_usable(g_usable);
    } else ui->edit(x, y - r, w, "Name of the layout", g_file, sizeof(g_file), "-");
    int f = ui->focused();
    ui->list_begin(placed, x, y + 12, w, rows * r, r, n, f >= top ? f - top : -1, &first, &last);
    for (int i = 0; i < n; i++) {
        if (i < first || i > last) { ui->skip(1); continue; }
        obj p;
        if (placed) { AcquireSRWLockShared(&g_lock); p = g_there[i]; ReleaseSRWLockShared(&g_lock); } else snprintf(p.name, sizeof(p.name), "%s", A->prop_name(g_hits[i]));
        if (ui->list_item(x, ui->list_row_y(i), w, nice(p.name, t, sizeof(t)))) ask(placed ? DO_PICK : DO_TAKE, placed ? i : g_hits[i]);
    }
    ui->list_end();
    if (!n) ui->text(x + 20, y + 30, FHU_FONT_DESC, placed ? "Nothing is placed yet." : "No object has that name.", 0.8f, 0);
    f = ui->focused() - top;
    if (!placed && f >= 0 && f < n) ui->text(x, y + rows * r + 24, FHU_FONT_SMALL, A->prop_name(g_hits[f]), 0.7f, 0);
    char c0[60];
    snprintf(c0, sizeof(c0), placed ? "%d placed" : "%d objects", n);
    ui->text(x + w - ui->text_width(FHU_FONT_SMALL, c0), y + rows * r + 24, FHU_FONT_SMALL, c0, 0.7f, 0);
    if (g_note[0] && GetTickCount64() - g_note_at < 5000) ui->text(x + w + 40, y, FHU_FONT_DESC, g_note, 1, 700);
    static const fhu_legend L[] = { { FHU_KEY_1, "Placed objects" }, { FHU_KEY_ESC, "Back" } };
    static const fhu_legend P[] = { { FHU_KEY_1, "Add objects" }, { FHU_KEY_2, "Save" }, { FHU_KEY_3, "Load" }, { FHU_KEY_4, "Remove this one" }, { FHU_KEY_5, "Remove all" }, { FHU_KEY_ESC, "Back" } };
    int c = ui->footer(placed ? "Enter takes an object into the hand again. A layout is kept in the maps folder." : "Enter takes the object into the hand: point with the mouse and click to put it there.", placed ? P : L, placed ? 6 : 2);
    if (!ui->editing()) {
        if (c == 0 || ui->key(FHU_KEY_1)) { A->ui_sound(1); g_page = placed ? P_LIST : P_PLACED; ui->set_focus(placed ? 5 : 1); }
        else if (c == (placed ? 5 : 1) || ui->key(FHU_KEY_ESC) || ui->key(FHU_KEY_TAB)) { A->ui_sound(2); g_page = P_FLY; }
        else if (placed && (c == 1 || ui->key(FHU_KEY_2))) { A->ui_sound(1); ask(DO_SAVE, 0); }
        else if (placed && (c == 2 || ui->key(FHU_KEY_3))) { A->ui_sound(1); ask(DO_LOAD, 0); }
        else if (placed && (c == 3 || ui->key(FHU_KEY_4)) && f >= 0 && f < n) { A->ui_sound(1); ask(DO_REMOVE, f); }
        else if (placed && (c == 4 || ui->key(FHU_KEY_5))) { A->ui_sound(1); ask(DO_CLEAR, 0); }
    }
    ui->end();
}
static void draw(const fhu_ui *ui, void *user) {
    (void)user;
    ULONGLONG now = GetTickCount64();
    LARGE_INTEGER q, hz;
    static LARGE_INTEGER was;
    QueryPerformanceCounter(&q); QueryPerformanceFrequency(&hz);
    float dt = (float)(q.QuadPart - was.QuadPart) / (float)hz.QuadPart;
    was = q;
    if (!(dt > 0) || dt > 0.2f) dt = 0;
    if (!g_cam_on || now - g_last > 1000) { if (A->camera_get(&g_cam)) { g_cam.fov = 0; g_cam_on = 1; } }      /* it begins where the game's camera is */
    g_last = now;
    if (g_page == P_FLY) draw_fly(ui, dt); else draw_list(ui);
    if (g_cam_on) A->camera_set(&g_cam);
}
static void cmd(const char *args, void *user) {
    (void)args; (void)user;
    if (!A->in_match()) { A->print("fh_mapedit: only in a match"); return; }
    if (!A->is_host()) { A->print("fh_mapedit: on LAN only the host can put objects into the match"); return; }
    g_note[0] = 0;
    find();
    g_page = P_FLY; g_hand.prop = 0; g_hit_ok = 0; g_nundo = 0;
    A->open_screen("mapedit");
}
__declspec(dllexport) int fhu_mod_init(const fhu_api *api) {
    if (!api || api->version < 14 || api->size < sizeof(fhu_api)) return 1;
    A = api;
    api->add_screen("mapedit", draw, NULL);
    api->on(FHU_EV_FRAME, on_frame, NULL);
    api->add_command("fh_mapedit", "Map editor: fly over the map and put objects of the game into the running match", "", cmd, NULL);
    return 0;
}
