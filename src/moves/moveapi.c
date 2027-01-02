/* ---- move names + the mods' move functions (API version 2, 2026-12-10) -------------------------------------------
 * Included from moves.c after moveanim.c.
 * Names: <mod>\movesets\movedb.json (made by analysis/re_tools movedb_*.py, shipped with OfflineTool's Moves tab) is
 * read once, on first use: heroes (display name, key, own and shared move ids) and moves (id -> name, attack ability
 * id). Only those parts are kept (~1 MB); the rest of the file is skipped.
 * Mods: their edits and animation copies go to separate lists (g_mv_mod, g_mva_mod) that sit on top of the files and
 * session edits (mv_own_list / mva_own_list), so fh_move reload never drops them. Never saved. A PC that joined a LAN
 * session uses the host's list, so the set functions refuse there (like give_modifier). */

struct mvdb_move { uint64_t id, ab; uint32_t name, group; int16_t hero; };
struct mvdb_hero { uint32_t name, key; uint32_t own, own_n, shared, shared_n; };     /* own/shared: index in ids */
static struct {
    int state;                                  /* 0 = not tried, 1 = loaded, -1 = failed */
    char *pool; size_t pool_n, pool_cap;        /* strings */
    struct mvdb_move *mv; int nmv, capmv;       /* sorted by id after loading */
    struct mvdb_hero hero[64]; int nhero;
    uint64_t *ids; size_t nids, capids;         /* heroes' move id lists */
} g_mvdb;
static SRWLOCK g_mvdb_lock = SRWLOCK_INIT;

static uint32_t mvdb_str(const char *s, size_t n) {
    if (g_mvdb.pool_n + n + 1 > g_mvdb.pool_cap) {
        size_t c = g_mvdb.pool_cap ? g_mvdb.pool_cap * 2 : 1 << 20;
        while (c < g_mvdb.pool_n + n + 1) c *= 2;
        char *p = realloc(g_mvdb.pool, c);
        if (!p) return 0;
        g_mvdb.pool = p; g_mvdb.pool_cap = c;
        if (!g_mvdb.pool_n) g_mvdb.pool[g_mvdb.pool_n++] = 0;   /* offset 0 = "" */
    }
    uint32_t o = (uint32_t)g_mvdb.pool_n;
    memcpy(g_mvdb.pool + o, s, n); g_mvdb.pool[o + n] = 0;
    g_mvdb.pool_n += n + 1;
    return o;
}
static int mvdb_id(uint64_t id) {
    if (g_mvdb.nids >= g_mvdb.capids) {
        size_t c = g_mvdb.capids ? g_mvdb.capids * 2 : 32768;
        uint64_t *p = realloc(g_mvdb.ids, c * sizeof(*p));
        if (!p) return 0;
        g_mvdb.ids = p; g_mvdb.capids = c;
    }
    g_mvdb.ids[g_mvdb.nids++] = id;
    return 1;
}

/* a minimal JSON reader (our own generated file: objects, arrays, strings, numbers, true/false/null) */
static const char *js_ws(const char *p) { while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++; return p; }
/* string at p (p at '"') into buf (cut to n-1, \u escapes become '?'); returns the position after it or NULL */
static const char *js_str(const char *p, char *buf, size_t n, size_t *len) {
    size_t k = 0;
    if (*p != '"') return NULL;
    for (p++; *p && *p != '"'; p++) {
        char c = *p;
        if (c == '\\') {
            p++;
            switch (*p) {
            case 'n': c = '\n'; break; case 't': c = '\t'; break; case 'r': c = '\r'; break;
            case 'b': c = '\b'; break; case 'f': c = '\f'; break;
            case 'u': c = '?'; for (int i = 0; i < 4 && p[1]; i++) p++; break;
            case 0: return NULL;
            default: c = *p;
            }
        }
        if (k + 1 < n) buf[k++] = c;
    }
    if (*p != '"') return NULL;
    if (n) buf[k < n ? k : n - 1] = 0;
    if (len) *len = k < n ? k : (n ? n - 1 : 0);
    return p + 1;
}
static const char *js_skip(const char *p) {             /* any value */
    int depth = 0;
    do {
        p = js_ws(p);
        if (*p == '"') { char t[1]; p = js_str(p, t, 1, NULL); if (!p) return NULL; }
        else if (*p == '{' || *p == '[') { depth++; p++; }
        else if (*p == '}' || *p == ']') { if (--depth < 0) return NULL; p++; }
        else if (*p == ',' || *p == ':') p++;
        else if (*p) { while (*p && !strchr(",:]}", *p) && *p != ' ' && *p != '\r' && *p != '\n' && *p != '\t') p++; }
        else return NULL;
    } while (depth > 0);
    return p;
}
static uint64_t js_hex(const char *s) { char *e; uint64_t v = _strtoui64(s, &e, 16); return *e ? 0 : v; }

/* "heroes": [ { "name": "...", "key": "...", "own": [ids], "shared": [ids], ... }, ... ] */
static const char *mvdb_heroes(const char *p) {
    char k[64], v[256];
    p = js_ws(p); if (*p != '[') return NULL; p++;
    for (;;) {
        p = js_ws(p);
        if (*p == ']') return p + 1;
        if (*p == ',') { p++; continue; }
        if (*p != '{') return NULL;
        p++;
        struct mvdb_hero h = { 0 };
        int keep = g_mvdb.nhero < 64;
        for (;;) {
            p = js_ws(p);
            if (*p == '}') { p++; break; }
            if (*p == ',') { p++; continue; }
            size_t l;
            if (!(p = js_str(p, k, sizeof(k), NULL))) return NULL;
            p = js_ws(p); if (*p != ':') return NULL; p = js_ws(p + 1);
            if ((!strcmp(k, "name") || !strcmp(k, "key")) && *p == '"') {
                if (!(p = js_str(p, v, sizeof(v), &l))) return NULL;
                if (keep) { if (k[0] == 'n') h.name = mvdb_str(v, l); else h.key = mvdb_str(v, l); }
            } else if ((!strcmp(k, "own") || !strcmp(k, "shared")) && *p == '[') {
                uint32_t first = (uint32_t)g_mvdb.nids, cnt = 0;
                for (p++;;) {
                    p = js_ws(p);
                    if (*p == ']') { p++; break; }
                    if (*p == ',') { p++; continue; }
                    if (!(p = js_str(p, v, sizeof(v), NULL))) return NULL;
                    uint64_t id = js_hex(v);
                    if (keep && id && mvdb_id(id)) cnt++;
                }
                if (keep) { if (k[0] == 'o') { h.own = first; h.own_n = cnt; } else { h.shared = first; h.shared_n = cnt; } }
            } else if (!(p = js_skip(p))) return NULL;
        }
        if (keep) g_mvdb.hero[g_mvdb.nhero++] = h;
    }
}
/* "moves": { "<id>": { "n": "...", "a": "<ability id>", ... }, ... } */
static const char *mvdb_moves(const char *p) {
    char k[64], v[256];
    p = js_ws(p); if (*p != '{') return NULL; p++;
    for (;;) {
        p = js_ws(p);
        if (*p == '}') return p + 1;
        if (*p == ',') { p++; continue; }
        if (!(p = js_str(p, k, sizeof(k), NULL))) return NULL;
        p = js_ws(p); if (*p != ':') return NULL; p = js_ws(p + 1);
        if (*p != '{') { if (!(p = js_skip(p))) return NULL; continue; }
        struct mvdb_move m = { js_hex(k), 0, 0, 0, -1 };
        for (p++;;) {
            p = js_ws(p);
            if (*p == '}') { p++; break; }
            if (*p == ',') { p++; continue; }
            char f[16]; size_t l;
            if (!(p = js_str(p, f, sizeof(f), NULL))) return NULL;
            p = js_ws(p); if (*p != ':') return NULL; p = js_ws(p + 1);
            if ((!strcmp(f, "n") || !strcmp(f, "a") || !strcmp(f, "g")) && *p == '"') {
                if (!(p = js_str(p, v, sizeof(v), &l))) return NULL;
                if (f[0] == 'n') m.name = mvdb_str(v, l); else if (f[0] == 'g') m.group = mvdb_str(v, l); else m.ab = js_hex(v);
            } else if (!(p = js_skip(p))) return NULL;
        }
        if (!m.id) continue;
        if (g_mvdb.nmv >= g_mvdb.capmv) {
            int c = g_mvdb.capmv ? g_mvdb.capmv * 2 : 16384;
            struct mvdb_move *q = realloc(g_mvdb.mv, c * sizeof(*q));
            if (!q) return NULL;
            g_mvdb.mv = q; g_mvdb.capmv = c;
        }
        g_mvdb.mv[g_mvdb.nmv++] = m;
    }
}
static int mvdb_cmp(const void *a, const void *b) {
    uint64_t x = ((const struct mvdb_move *)a)->id, y = ((const struct mvdb_move *)b)->id;
    return x < y ? -1 : x > y;
}
static struct mvdb_move *mvdb_find(uint64_t id) {
    id = mvc_src(id);                          /* a private copy: as the move it was made from */
    int lo = 0, hi = g_mvdb.nmv;
    while (lo < hi) { int m = (lo + hi) / 2; if (g_mvdb.mv[m].id < id) lo = m + 1; else hi = m; }
    return lo < g_mvdb.nmv && g_mvdb.mv[lo].id == id ? &g_mvdb.mv[lo] : NULL;
}
static void mvdb_free(void) {
    free(g_mvdb.pool); free(g_mvdb.mv); free(g_mvdb.ids);
    memset(&g_mvdb, 0, sizeof(g_mvdb));
}
/* parse a whole movedb.json text (NUL-terminated); 1 = ok */
static int mvdb_parse(const char *text) {
    char k[64];
    const char *p = js_ws(text);
    if (!memcmp(p, "\xEF\xBB\xBF", 3)) p = js_ws(p + 3);
    if (*p != '{') return 0;
    for (p++;;) {
        p = js_ws(p);
        if (*p == '}') break;
        if (*p == ',') { p++; continue; }
        if (!(p = js_str(p, k, sizeof(k), NULL))) return 0;
        p = js_ws(p); if (*p != ':') return 0; p = js_ws(p + 1);
        if (!strcmp(k, "heroes")) p = mvdb_heroes(p);
        else if (!strcmp(k, "moves")) p = mvdb_moves(p);
        else p = js_skip(p);
        if (!p) return 0;
    }
    if (!g_mvdb.nmv || !g_mvdb.nhero) return 0;
    qsort(g_mvdb.mv, g_mvdb.nmv, sizeof(g_mvdb.mv[0]), mvdb_cmp);
    for (int h = 0; h < g_mvdb.nhero; h++)                    /* a move's hero = the first that owns it */
        for (uint32_t i = 0; i < g_mvdb.hero[h].own_n; i++) {
            struct mvdb_move *m = mvdb_find(g_mvdb.ids[g_mvdb.hero[h].own + i]);
            if (m && m->hero < 0) m->hero = (int16_t)h;
        }
    return 1;
}
/* loads once (any thread); 1 = names available */
static int mvdb_ready(void) {
    if (g_mvdb.state) return g_mvdb.state > 0;
    AcquireSRWLockExclusive(&g_mvdb_lock);
    if (!g_mvdb.state) {
        char path[MAX_PATH];
        mod_file(path, "movesets\\movedb.json");
        FILE *f = fopen(path, "rb");
        char *buf = NULL; long n = 0;
        if (f) {
            fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
            buf = (n > 0 && n < (64L << 20)) ? malloc((size_t)n + 1) : NULL;
            if (buf && fread(buf, 1, (size_t)n, f) == (size_t)n) buf[n] = 0; else { free(buf); buf = NULL; }
            fclose(f);
        }
        int ok = buf && mvdb_parse(buf);
        free(buf);
        if (ok) conlog("~ moves: names of %d moves and %d heroes from movesets\\movedb.json", g_mvdb.nmv, g_mvdb.nhero);
        else { mvdb_free(); conlog("! moves: movesets\\movedb.json missing or not readable: move names not available"); }
        g_mvdb.state = ok ? 1 : -1;
    }
    ReleaseSRWLockExclusive(&g_mvdb_lock);
    return g_mvdb.state > 0;
}
static const char *mvdb_name(uint64_t id) {
    struct mvdb_move *m = mvdb_ready() ? mvdb_find(id) : NULL;
    return m ? g_mvdb.pool + m->name : "";
}
/* the names of moves movedb.json has none for: emotes, paired emotes, executions, revives ... (movesets\movenames_extra.txt, made
 * by research/generators/movenames_extra.py from the move scan: "id_hex<TAB>name" sorted by id). Read on first use; "" = not there either */
static struct mvx { uint64_t id; uint32_t name; } *g_mvx;
static int g_mvx_n, g_mvx_state;
static char *g_mvx_pool;
static const char *mvx_name(uint64_t id) {
    if (!g_mvx_state) {
        AcquireSRWLockExclusive(&g_mvdb_lock);
        if (!g_mvx_state) {
            char path[MAX_PATH];
            mod_file(path, "movesets\\movenames_extra.txt");
            FILE *f = fopen(path, "rb");
            long n = 0;
            if (f) { fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET); }
            g_mvx_pool = n > 0 ? malloc((size_t)n + 1) : NULL;
            if (g_mvx_pool && fread(g_mvx_pool, 1, (size_t)n, f) == (size_t)n) {
                g_mvx_pool[n] = 0;
                int lines = 0;
                for (long i = 0; i < n; i++) lines += g_mvx_pool[i] == '\n';
                g_mvx = malloc(sizeof(*g_mvx) * (size_t)(lines + 1));
                for (char *p = g_mvx_pool; g_mvx && *p; ) {
                    char *e = strchr(p, '\n'), *t = strchr(p, '\t');
                    if (e) *e = 0;
                    if (t && (!e || t < e)) { *t = 0; g_mvx[g_mvx_n].id = _strtoui64(p, NULL, 16); g_mvx[g_mvx_n].name = (uint32_t)(t + 1 - g_mvx_pool); g_mvx_n++; }
                    if (!e) break;
                    p = e + 1;
                }
            }
            if (f) fclose(f);
            conlog("~ moves: %d extra move names (emotes, executions ...)", g_mvx_n);
            g_mvx_state = 1;
        }
        ReleaseSRWLockExclusive(&g_mvdb_lock);
    }
    int lo = 0, hi = g_mvx_n - 1;
    while (lo <= hi) { int m = (lo + hi) / 2; if (g_mvx[m].id == id) return g_mvx_pool + g_mvx[m].name; if (g_mvx[m].id < id) lo = m + 1; else hi = m - 1; }
    return "";
}
static const char *mvdb_hero_of(uint64_t id) {
    struct mvdb_move *m = mvdb_ready() ? mvdb_find(id) : NULL;
    return m && m->hero >= 0 ? g_mvdb.pool + g_mvdb.hero[m->hero].name : "";
}
/* ---- animation copies from a hero who is not in the match (2026-12-11, research/findings/anim_without_hero.md): loading
 * the hero's root set (his moves) and his <...>_MainAnimation_Content (WelderGroupAnimContent) brings his animation
 * groups into the match (verified live: Shugoki's TH group got its object, the copy onto Warden installed). Called by
 * the animation pass (main thread, no locks held) with the src moves that have no loaded group: in a match, each such
 * hero is loaded once per game (at most MVA_HEROLOADS); the copy installs on a later pass. Objects stay loaded. */
#include "heroanim_table.h"
static int dl_load(uint64_t id);                /* dataload.c */
/* Characters that are no heroes have several contents. The guardian, the captain and the commander have the same moves, each brings the animations for a part of them (by the files: his own attacks and the
 * generic ones, once for each faction), and some moves only come with the root set of one of them: all of it for every one of the three. */
#define MVA_BREACH 0x16B4384B1, 0x786A0974, 0x149E6876E, 0x2665B1697, 0x2665B1539, 0x2665B15E3, 0x2665B163E, 0x26658C862, 0x26658D0ED, 0x26658D0EE, 0x26658A8EC, 0x26658A8ED, 0x26658C2B3, 0x26658C2B4, 0x26658C345, 0x26658C346, 0x26658AA5F, 0x26658B2B7, 0x26658D453, 0x26658BC24
static const struct { const char *key; uint64_t anim[20]; } g_mva_more[] = {
    { "NpcGuardian", { MVA_BREACH } }, { "NpcCaptain", { MVA_BREACH } }, { "NpcCommander", { MVA_BREACH } }, { "NpcApollyon", { 0x28645C0B1, 0x26657530E, 0x266574714 } },
};
static uint64_t g_mva_queue[64]; static int g_mva_queued;      /* main thread. One request takes up to 60 ms: one after the other, or the picture stops */
static void mva_queue_tick(void) {
    static int wait;
    if (!g_mva_queued || (mods_in_match() && ++wait < 6)) return;
    wait = 0;
    static int tries;
    if (dl_load(g_mva_queue[0]) || ++tries > 300) tries = 0, memmove(g_mva_queue, g_mva_queue + 1, sizeof(g_mva_queue[0]) * (size_t)--g_mva_queued);      /* (0: the loader is busy, later) */
}
static void mva_load_entry(size_t t) {          /* the moves and animations of a line of g_mva_heroanim */
    uint64_t id[24]; int n = 0;
    id[n++] = g_mva_heroanim[t].rootset; id[n++] = g_mva_heroanim[t].anim;
    for (size_t i = 0; i < sizeof(g_mva_more) / sizeof(g_mva_more[0]); i++)
        if (!strcmp(g_mva_more[i].key, g_mva_heroanim[t].key)) for (int k = 0; k < 20; k++) if (g_mva_more[i].anim[k] && g_mva_more[i].anim[k] != g_mva_heroanim[t].anim && g_mva_more[i].anim[k] != g_mva_heroanim[t].rootset) id[n++] = g_mva_more[i].anim[k];
    for (int i = 0; i < n; i++) { int there = 0; for (int k = 0; k < g_mva_queued; k++) there |= g_mva_queue[k] == id[i]; if (!there && g_mva_queued < 64) g_mva_queue[g_mva_queued++] = id[i]; }
}
#define MVA_HEROLOADS 24                         /* they stay loaded until the game is closed */
static int g_mva_heroload[MVA_HEROLOADS], g_mva_heroload_n;
static void mva_load_heroes(const uint64_t *src, int n) {
    if (!n || !mvg_match_on() || !mvdb_ready()) return;
    for (int i = 0; i < n; i++) {
        struct mvdb_move *m = mvdb_find(src[i]);
        if (!m || m->hero < 0) continue;
        int k = 0;
        while (k < g_mva_heroload_n && g_mva_heroload[k] != m->hero) k++;
        if (k < g_mva_heroload_n) continue;
        if (g_mva_heroload_n >= MVA_HEROLOADS) { static int told; if (!told++) conlog("! moves: %d heroes are loaded for moves of theirs, no more until the game is started again", MVA_HEROLOADS); continue; }
        const char *key = g_mvdb.pool + g_mvdb.hero[m->hero].key;
        for (size_t t = 0; t < sizeof(g_mva_heroanim) / sizeof(g_mva_heroanim[0]); t++) {
            if (strcmp(g_mva_heroanim[t].key, key)) continue;
            g_mva_heroload[g_mva_heroload_n++] = m->hero;
            mva_load_entry(t);
            conlog("~ moves: loading %s's moves and animations for a move copy", g_mvdb.pool + g_mvdb.hero[m->hero].name);
            break;
        }
    }
}
/* hero: display name or key ("Warden" / "Knight_..."), case ignored; its own moves first, then shared ones */
static uint64_t mvdb_lookup(const char *hero, const char *move) {
    if (!hero || !move || !*hero || !*move || !mvdb_ready()) return 0;
    for (int h = 0; h < g_mvdb.nhero; h++) {
        const struct mvdb_hero *H = &g_mvdb.hero[h];
        if (_stricmp(g_mvdb.pool + H->name, hero) && _stricmp(g_mvdb.pool + H->key, hero)) continue;
        for (int pass = 0; pass < 2; pass++) {
            uint32_t first = pass ? H->shared : H->own, n = pass ? H->shared_n : H->own_n;
            for (uint32_t i = 0; i < n; i++) {
                struct mvdb_move *m = mvdb_find(g_mvdb.ids[first + i]);
                if (m && !_stricmp(g_mvdb.pool + m->name, move)) return m->id;
            }
        }
        return 0;
    }
    return 0;
}

/* ---- live values (a loaded copy of the move) */
static uint8_t *mv_loaded_node(uint64_t id) {           /* g_mv_set_lock held (shared) */
    for (unsigned h = 0; h < MV_SET; h++) {
        uint8_t *n = g_mv_nodes[h];
        if (n && n != MV_TOMB && *(uint8_t **)n == g_game_base + MV_RVA_NODE_VT && *(uint64_t *)(n + 0x18) == id) return n;
    }
    return NULL;
}
/* the ability id of a move: from a loaded copy, else from movedb.json; 0 = none / unknown */
static uint64_t mv_ability_of(uint64_t id) {
    uint64_t ab = 0;
    AcquireSRWLockShared(&g_mv_set_lock);
    uint8_t *n = mv_loaded_node(id), *a = n ? mv_ability(n) : NULL;
    if (a) ab = *(uint64_t *)(a + 0x18);
    ReleaseSRWLockShared(&g_mv_set_lock);
    if (!ab && mvdb_ready()) { struct mvdb_move *m = mvdb_find(id); if (m) ab = m->ab; }
    return ab;
}
/* the value in the game now; 1 = read. speed = the edit in effect (100 without). */
static int mv_value_now(uint64_t id, int f, float *v) {
    if (f < 0) return 0;
    if (!mv_is_link(f) && g_mv_fields[f].obj == MVO_SPEED) {
        *v = 100.f;
        for (int i = 0; i < g_mv_cur_n; i++) if (g_mv_cur[i].id == id && g_mv_cur[i].field == f) *v = g_mv_cur[i].val;
        return 1;
    }
    int ok = 0;
    AcquireSRWLockShared(&g_mv_set_lock);
    uint8_t *node = mv_loaded_node(id), *p = NULL;
    if (!mv_is_link(f) && g_mv_fields[f].obj == MVO_DODGE) {
        if (node) *v = (float)md_value(node, 0);
        ReleaseSRWLockShared(&g_mv_set_lock);
        return node != NULL;
    }
    if (!mv_is_link(f) && g_mv_fields[f].obj == MVO_EFFECT) {
        if (node) *v = (float)fx_value(node, 0);
        ReleaseSRWLockShared(&g_mv_set_lock);
        return node != NULL;
    }
    int type = mv_field_type(f);
    if (node && mv_is_link(f)) {
        uint8_t *t = mv_link_timing(node, (f - MV_LINK_BASE) / 2);
        if (t) p = t + 0xC + 4 * ((f - MV_LINK_BASE) & 1);
    } else if (node && g_mv_fields[f].obj == MVO_PHASES) {
        uint8_t **arr = *(uint8_t ***)(node + 0x3E0);
        uint32_t cnt = *(uint32_t *)(node + 0x3E8) & 0x3FFF;
        if (arr && cnt <= 64 && rd_ok(arr, cnt * 8))
            for (uint32_t k = 0; k < cnt && !p; k++)
                if (rd_ok(arr[k], 0x28) && *(uint8_t **)arr[k] == g_game_base + MV_RVA_PHASE_VT) p = arr[k] + g_mv_fields[f].off;
    } else if (node) {
        uint8_t *o = mv_obj_ptr(node, mv_ability(node), g_mv_fields[f].obj);
        if (o) p = o + g_mv_fields[f].off;
    }
    if (p && rd_ok(p, 4)) {
        ok = 1;
        if (type == MVT_F32) *v = *(float *)p;
        else if (type == MVT_I32) *v = (float)*(int32_t *)p;
        else *v = (float)*(uint8_t *)p;
    }
    ReleaseSRWLockShared(&g_mv_set_lock);
    return ok;
}

/* ---- the mods' lists */
static int mv_mod_set(uint64_t move, const char *field, float v) {
    int f = field ? mv_field_find(field) : -1;
    if (!move || f < 0 || g_link_role == 2 || v != v || v > 1e9f || v < -1e9f) return 0;
    uint64_t key = mv_field_is_move(f) ? move : mv_ability_of(move);
    if (!key) return 0;
    AcquireSRWLockExclusive(&g_mv_lock);
    int ok = mv_put(g_mv_mod, &g_mv_mod_n, key, f, v);
    ReleaseSRWLockExclusive(&g_mv_lock);
    g_mv_dirty = 1;
    return ok;
}
/* field NULL or "" = every change of the move (its ability's too) */
static int mv_mod_unset(uint64_t move, const char *field) {
    int f = field && *field ? mv_field_find(field) : -1;
    if (!move || (field && *field && f < 0) || g_link_role == 2) return 0;
    uint64_t ab = mv_ability_of(move);
    AcquireSRWLockExclusive(&g_mv_lock);
    if (f >= 0) mv_del(g_mv_mod, &g_mv_mod_n, mv_field_is_move(f) ? move : ab, f);
    else { mv_del(g_mv_mod, &g_mv_mod_n, move, -1); if (ab) mv_del(g_mv_mod, &g_mv_mod_n, ab, -1); }
    ReleaseSRWLockExclusive(&g_mv_lock);
    g_mv_dirty = 1;
    return 1;
}
static int mv_mod_anim(uint64_t move, uint64_t src) {
    if (!move || move == src || g_link_role == 2) return 0;
    AcquireSRWLockExclusive(&g_mv_lock);
    int ok = src ? mva_put(g_mva_mod, &g_mva_mod_n, move, src) : (mva_del(g_mva_mod, &g_mva_mod_n, move), 1);
    ReleaseSRWLockExclusive(&g_mv_lock);
    g_mv_dirty = 1;
    return ok;
}
static void mv_mod_clear(void) {
    AcquireSRWLockExclusive(&g_mv_lock);
    g_mv_mod_n = 0; g_mva_mod_n = 0; mvl_mod_clear_locked(); mvr_mod_clear_locked(); mvc_mod_clear_locked();
    ReleaseSRWLockExclusive(&g_mv_lock);
    g_mv_dirty = 1;
}

/* the game's own value (before any edit): the speed snapshot (length, link windows), else the edit's remembered
 * original, else the value now. speed: 100. 1 = known. */
static float mv_bits_float(int type, uint32_t b) {
    if (type == MVT_F32) { float x; memcpy(&x, &b, 4); return x; }
    if (type == MVT_I32) return (float)(int32_t)b;
    return (float)(b & 0xFF);
}
static int mv_value_default(uint64_t id, int f, float *v) {
    if (f < 0) return 0;
    if (!mv_is_link(f) && g_mv_fields[f].obj == MVO_SPEED) { *v = 100.f; return 1; }
    if (!mv_is_link(f) && g_mv_fields[f].obj == MVO_DODGE) {
        AcquireSRWLockShared(&g_mv_set_lock);
        uint8_t *node = mv_loaded_node(id);
        if (node) *v = (float)md_value(node, 1);
        ReleaseSRWLockShared(&g_mv_set_lock);
        return node != NULL;
    }
    if (!mv_is_link(f) && g_mv_fields[f].obj == MVO_EFFECT) {
        AcquireSRWLockShared(&g_mv_set_lock);
        uint8_t *node = mv_loaded_node(id);
        if (node) *v = (float)fx_value(node, 1);
        ReleaseSRWLockShared(&g_mv_set_lock);
        return node != NULL;
    }
    int type = mv_field_type(f), found = 0;
    if (mv_field_is_move(f)) {
        struct mv_spsnap *s = mv_spsnap_get(id, 0);
        if (s && s->n) {
            AcquireSRWLockShared(&g_mv_set_lock);
            uint8_t *node = mv_loaded_node(id);
            struct mv_spitem it[MV_SPITEMS];
            int n = node ? mv_speed_items(node, it) : 0;
            for (int i = 0; i < n && i < s->n && !found; i++)
                if (it[i].assoc == f) { *v = mv_bits_float(type, s->v[i]); found = 1; }
            ReleaseSRWLockShared(&g_mv_set_lock);
            if (found) return 1;
        }
    }
    uint64_t key = mv_field_is_move(f) ? id : mv_ability_of(id);
    struct mv_orig *o = key ? mv_orig_get(key, f, 0, 0) : NULL;
    if (o && o->used) { *v = mv_bits_float(type, o->bits); return 1; }
    return mv_value_now(id, f, v);
}

/* a hero's moves (own ones; attacks_only: those with an attack ability); returns the count, fills up to max */
static int mvdb_moves_of(const char *hero, int attacks_only, uint64_t *ids, int max) {
    if (!hero || !*hero || !mvdb_ready()) return 0;
    for (int h = 0; h < g_mvdb.nhero; h++) {
        const struct mvdb_hero *H = &g_mvdb.hero[h];
        if (_stricmp(g_mvdb.pool + H->name, hero) && _stricmp(g_mvdb.pool + H->key, hero)) continue;
        int n = 0;
        for (uint32_t i = 0; i < H->own_n; i++) {
            uint64_t id = g_mvdb.ids[H->own + i];
            struct mvdb_move *m = mvdb_find(id);
            if (attacks_only && (!m || !m->ab)) continue;
            if (ids && n < max) ids[n] = id;
            n++;
        }
        return n;
    }
    return 0;
}
static const char *mvdb_hero_at(int i) {
    return mvdb_ready() && i >= 0 && i < g_mvdb.nhero ? g_mvdb.pool + g_mvdb.hero[i].name : NULL;
}
