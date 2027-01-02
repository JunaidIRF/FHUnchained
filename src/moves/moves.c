/* ---- Move editor (fh_move) -------------------------------------------------
 * Included by version_proxy.c (uses its helpers). Changes values of a hero's
 * moves in the loaded game data. Found 2026-12-07 (see analysis/re_tools and
 * memory project_moveset-editing):
 *   move node   ActorFightDecisionClipNode (vtable rva 0x33D4A20, 0x4C8 bytes)
 *               +0x18 id (data id, stable), +0x3A0 type, +0x3A4 subtype,
 *               +0x3A8 stamina conditional object (+8 -> ActorFighClipNodeStaminaData),
 *               +0x3E0 defense phases (array of ActorDefenseClipPhase*, count +0x3E8 & 0x3FFF),
 *               +0x410 handle -> AbilityDescriptor, +0x430 AttackRange (float)
 *   stamina     ActorFighClipNodeStaminaData (vtable 0x33D4958): +8 StaminaCost (int)
 *   ability     AbilityDescriptor (vtable 0x3409550): +0x18 id, +0x38 -> properties,
 *               flags +0xB2 CanCauseChipDamage, +0xB4 CanUnbalance, +0xB6 CanKill,
 *               +0xB7 CanBleed, +0xB8 CanStun, +0xB9 CanGenerateRevenge
 *   properties  AbilityDescriptorPropertiesData (vtable 0x3409488): +8 HealthDamage,
 *               +0xC StaminaDamage, +0x10 BleedDamage, +0x14 KnockbackMultiplier,
 *               +0x18 KnockbackMultiplierOnBlock (floats), +0x20 Unblockable,
 *               +0x21 CanBeInterrupted (bytes)
 *   defense phase ActorDefenseClipPhase (vtable 0x33D4870): +0x23 SuperArmor
 * Live-verified in training: Unblockable, HealthDamage, StaminaCost.
 *
 * Loaded move nodes are tracked from their loader (serializer FUN_14144E944)
 * and clone (FUN_14144EDA8) until their destructor (FUN_14144F1F4), so the
 * editor never touches freed memory. Edits are kept by move or ability id and
 * written into every loaded copy; the game's own value is remembered per
 * (id, field) the first time it is changed and written back when the edit is
 * removed. Several moves can share one ability: ability values (damage...)
 * are edited per ability, move values (stamina cost, range, hyper armor) per
 * move.
 *
 * Edits: <mod>\movesets\*.txt, one per line:  ability <id hex> <field> <value>
 *                                             move <id hex> <field> <value>
 * (move fields also: length = frames until the move ends, link<N>_start / link<N>_end = the window of its N-th
 * link to another move, frames at 30 per second)
 * ('#' or ';' starts a comment). fh_move set/unset adds session edits.
 * LAN: every PC must fight with the same moves, so a PC that joined uses the
 * host's list (sent with the modifier list, "FHU1|MOVES|..."), and while a
 * LAN match runs nothing changes (changes wait for the match end). */
#include "fhswitch.h"

#include <math.h>
#include <stdlib.h>
#define MV_RVA_NODE_VT   0x033D4A20
#define MV_RVA_ABIL_VT   0x03409550
#define MV_RVA_PROPS_VT  0x03409488
#define MV_RVA_STAM_VT   0x033D4958
#define MV_RVA_PHASE_VT  0x033D4870

enum { MVO_PROPS, MVO_ABIL, MVO_EFFECT, MVO_NODE, MVO_STAM, MVO_PHASES, MVO_SPEED, MVO_DODGE };      /* (from MVO_NODE on: values of the move, before: of its ability) */
enum { MVT_F32, MVT_I32, MVT_U8 };
struct mv_field { const char *name; uint8_t obj, type; uint16_t off; const char *help; };
static const struct mv_field g_mv_fields[] = {
    /* speed first: in a pass a move's speed is applied before its explicit length / link edits */
    { "speed",           MVO_SPEED, MVT_F32, 0,    "playback speed in %, 100 = normal" },
    { "damage",          MVO_PROPS, MVT_F32, 0x08, "health damage" },
    { "stamina_damage",  MVO_PROPS, MVT_F32, 0x0C, "stamina damage to the target" },
    { "bleed",           MVO_PROPS, MVT_F32, 0x10, "bleed damage (the game doesn't use it: see effect)" },
    { "knockback",       MVO_PROPS, MVT_F32, 0x14, "knockback multiplier" },
    { "knockback_block", MVO_PROPS, MVT_F32, 0x18, "knockback multiplier when blocked" },
    { "unblockable",     MVO_PROPS, MVT_U8,  0x20, "1 = unblockable" },
    { "interruptible",   MVO_PROPS, MVT_U8,  0x21, "1 = can be interrupted" },
    { "chip_damage",     MVO_ABIL,  MVT_U8,  0xB2, "1 = deals chip damage when blocked" },
    { "can_unbalance",   MVO_ABIL,  MVT_U8,  0xB4, "1 = can unbalance" },
    { "can_kill",        MVO_ABIL,  MVT_U8,  0xB6, "1 = can kill" },
    { "can_bleed",       MVO_ABIL,  MVT_U8,  0xB7, "1 = can cause bleed" },
    { "can_stun",        MVO_ABIL,  MVT_U8,  0xB8, "1 = can stun" },
    { "revenge_gain",    MVO_ABIL,  MVT_U8,  0xB9, "1 = gives the target revenge" },
    { "stamina_cost",    MVO_STAM,  MVT_I32, 0x08, "stamina the move costs" },
    { "range",           MVO_NODE,  MVT_F32, 0x430, "attack range" },
    { "hyper_armor",     MVO_PHASES, MVT_U8, 0x23, "1 = super armor in all of the move's defense phases" },
    { "undodgeable",     MVO_DODGE, MVT_U8, 0,    "1 = a dodge doesn't help against it (with the game's blue glow)" },
    { "length",          MVO_NODE,  MVT_I32, 0x2F0, "length in frames (30 per second): the move ends there (recovery)" },
    { "effect",          MVO_EFFECT, MVT_U8, 0,    "what a hit leaves: 0 nothing, 1-4 and 6 bleed, 5 fire (fh_move effects)" },
};
#define MV_NFIELDS (int)(sizeof(g_mv_fields) / sizeof(g_mv_fields[0]))
/* Link windows (2026-12-08): field codes MV_LINK_BASE + 2 * k + (0 start, 1 end) = "link<k>_start" / "link<k>_end",
 * the k-th link of a move (DecisionGraphNode +0x60 array of DecisionClipBranching, in the data's order): its
 * DecisionBranchingTiming (+0x80) start +0xC / end +0x10, frames (30 per second). Closing a window (start and end
 * past the move's length) takes the link away, e.g. the feint of an attack. Checked live: Warden top heavy. */
#define MV_LINK_BASE 64
#define MV_LINKS     32
static int mv_is_link(int f) { return f >= MV_LINK_BASE && f < MV_LINK_BASE + 2 * MV_LINKS; }
static int mv_field_is_move(int f) { return mv_is_link(f) || g_mv_fields[f].obj >= MVO_NODE; }
static int mv_field_type(int f) { return mv_is_link(f) ? MVT_I32 : g_mv_fields[f].type; }
static const char *mv_field_name(int f, char *buf, size_t n) {
    if (!mv_is_link(f)) return g_mv_fields[f].name;
    snprintf(buf, n, "link%d_%s", (f - MV_LINK_BASE) / 2, (f - MV_LINK_BASE) & 1 ? "end" : "start");
    return buf;
}

struct mv_edit { uint64_t id; uint8_t field; uint8_t pad[3]; float val; };
#define MV_MAX 2048
static struct mv_edit g_mv_own[MV_MAX];     /* files + session edits of this PC */
static int g_mv_own_n;
static struct mv_edit g_mv_host[MV_MAX];    /* the host's list (a PC that joined) */
static int g_mv_host_n;
static struct mv_edit g_mv_mod[MV_MAX];     /* set by mods (API version 2): on top of g_mv_own, never saved */
static int g_mv_mod_n;
static struct mv_edit g_mv_cur[MV_MAX];     /* what is applied now (sorted by id, field) */
static int g_mv_cur_n;
static int g_mv_enabled = 1;                /* fh_move 0: none (offline.ini [moves] edits, remembered); who joined a LAN session has the host's anyway */
static SRWLOCK g_mv_lock = SRWLOCK_INIT;    /* own/host lists */
static int g_mv_files, g_mv_bad_lines;

/* ---- tracked nodes (open addressing set of pointers) */
#define MV_SET 65536
static uint8_t *volatile g_mv_nodes[MV_SET];
static volatile LONG g_mv_count, g_mv_added, g_mv_removed;
static SRWLOCK g_mv_set_lock = SRWLOCK_INIT;
#define MV_TOMB ((uint8_t *)1)

static unsigned mv_hash(const void *p) { uint64_t x = (uint64_t)(uintptr_t)p >> 4; x ^= x >> 17; x *= 0xed5ad4bbu; x ^= x >> 11; return (unsigned)x & (MV_SET - 1); }
static void mv_track(uint8_t *n) {
    if (!n || *(uint8_t **)n != g_game_base + MV_RVA_NODE_VT) return;
    AcquireSRWLockExclusive(&g_mv_set_lock);
    unsigned h = mv_hash(n), tomb = MV_SET;
    for (unsigned k = 0; k < MV_SET; k++, h = (h + 1) & (MV_SET - 1)) {
        uint8_t *v = g_mv_nodes[h];
        if (v == n) break;
        if (v == MV_TOMB && tomb == MV_SET) tomb = h;
        if (!v) {
            g_mv_nodes[tomb != MV_SET ? tomb : h] = n;
            g_mv_count++; g_mv_added++;
            g_mv_dirty = 1;
            break;
        }
    }
    ReleaseSRWLockExclusive(&g_mv_set_lock);
}
static void mv_untrack(uint8_t *n) {
    AcquireSRWLockExclusive(&g_mv_set_lock);
    unsigned h = mv_hash(n);
    for (unsigned k = 0; k < MV_SET; k++, h = (h + 1) & (MV_SET - 1)) {
        uint8_t *v = g_mv_nodes[h];
        if (!v) break;
        if (v == n) { g_mv_nodes[h] = MV_TOMB; g_mv_count--; g_mv_removed++; break; }
    }
    ReleaseSRWLockExclusive(&g_mv_set_lock);
}

typedef void (*pfn_MvSer)(uint8_t *node, void *stream);
typedef uint8_t *(*pfn_MvClone)(uint8_t *src, uint8_t *dst, uint32_t flags);
typedef void (*pfn_MvDtor)(uint8_t *node);
static pfn_MvSer orig_MvSer;
static pfn_MvClone orig_MvClone;
static pfn_MvDtor orig_MvDtor;
static void hook_MvSer(uint8_t *node, void *stream) { orig_MvSer(node, stream); mv_track(node); }
static void mv_clone_check(uint8_t *src);           /* movelink.c: warns if the game copies a move we changed */
static void mv_linkwatch(void *console, const char *arg);   /* movelink.c: developer link watch */
static uint8_t *hook_MvClone(uint8_t *src, uint8_t *dst, uint32_t flags) { uint8_t *r = orig_MvClone(src, dst, flags); mv_clone_check(src); mv_track(r); return r; }
static void mv_anim_node_dying(uint8_t *node);
static void mvl_node_dying(uint8_t *node);
static void mvr_node_dying(uint8_t *node);          /* movereplace.c */
static void mvc_node_dying(uint8_t *node);          /* movecopy.c */
static void mvr_install_hooks(uint8_t *base);
static void md_node_dying(uint8_t *node);           /* movedodge.c: undodgeable attacks */
static uint32_t md_own_cosmetics(uint8_t *node, uint8_t ***arr);
static int md_apply(uint8_t *node, uint64_t id, int field, float val, int restore);
static int md_value(uint8_t *node, int own);
static void md_pass(void);
static volatile LONG g_md_n;
/* untrack first: it waits for a running pass (shared lock), so no copy can be installed on this node afterwards;
   then every copy on (or from) it is restored before the game's destructor releases +0x318 */
static void mv_not_ready(uint8_t *node);
static void hook_MvDtor(uint8_t *node) { mv_untrack(node); mv_not_ready(node); mvc_node_dying(node); mvr_node_dying(node); mv_anim_node_dying(node); mvl_node_dying(node); md_node_dying(node); orig_MvDtor(node); }

static void moves_install(uint8_t *base) {
    /* mov [rsp+0x18],rbx / push rbp */
    static const uint8_t ser_x[] = { 0x48, 0x89, 0x5C, 0x24, 0x18, 0x55 };
    /* mov [rsp+8],rbx / mov [rsp+0x10],rbp */
    static const uint8_t clo_x[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10 };
    /* mov [rsp+0x10],rbx / mov [rsp+0x18],rbp */
    static const uint8_t dtr_x[] = { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18 };
    orig_MvDtor = (pfn_MvDtor)install_detour_to((void **)&orig_MvDtor, base + 0x0144F1F4, dtr_x, sizeof(dtr_x), (void *)hook_MvDtor, "MoveNodeDtor");
    if (!orig_MvDtor) return;                /* no tracking without the destructor: stay off */
    orig_MvSer = (pfn_MvSer)install_detour_to((void **)&orig_MvSer, base + 0x0144E944, ser_x, sizeof(ser_x), (void *)hook_MvSer, "MoveNodeLoad");
    orig_MvClone = (pfn_MvClone)install_detour_to((void **)&orig_MvClone, base + 0x0144EDA8, clo_x, sizeof(clo_x), (void *)hook_MvClone, "MoveNodeClone");
    if (orig_MvSer) mvr_install_hooks(base);
}

/* ---- edits */
static int mv_field_find(const char *s) {
    for (int f = 0; f < MV_NFIELDS; f++) if (!_stricmp(s, g_mv_fields[f].name)) return f;
    int k, n = 0; char which[8] = "";
    if (sscanf(s, "link%d_%7[a-z]%n", &k, which, &n) == 2 && !s[n] && k >= 0 && k < MV_LINKS) {
        if (!strcmp(which, "start")) return MV_LINK_BASE + 2 * k;
        if (!strcmp(which, "end")) return MV_LINK_BASE + 2 * k + 1;
    }
    return -1;
}
static int mv_cmp(const void *a, const void *b) {
    const struct mv_edit *x = a, *y = b;
    if (x->id != y->id) return x->id < y->id ? -1 : 1;
    return (int)x->field - (int)y->field;
}
/* add or replace in a list; returns 0 if full */
static int mv_put(struct mv_edit *L, int *n, uint64_t id, int field, float val) {
    for (int i = 0; i < *n; i++)
        if (L[i].id == id && L[i].field == field) { L[i].val = val; return 1; }
    if (*n >= MV_MAX) return 0;
    memset(&L[*n], 0, sizeof(L[0]));
    L[*n].id = id; L[*n].field = (uint8_t)field; L[*n].val = val;
    (*n)++;
    return 1;
}
static int mv_del(struct mv_edit *L, int *n, uint64_t id, int field) {
    for (int i = 0; i < *n; i++)
        if (L[i].id == id && (field < 0 || L[i].field == field)) { L[i] = L[--(*n)]; i--; if (field >= 0) return 1; }
    return field < 0;
}

/* "ability|move <id> <field> <value>" -> 1 ok, 0 not an edit line, -1 bad */
static int mv_parse(const char *s, uint64_t *id, int *field, float *val) {
    char kind[16], idt[24], fld[32], vt[32];
    while (*s == ' ' || *s == '\t') s++;
    if (!*s || *s == '#' || *s == ';' || *s == '\r' || *s == '\n') return 0;
    if (sscanf(s, "%15s %23s %31s %31s", kind, idt, fld, vt) != 4) return -1;
    int f = mv_field_find(fld);
    if (f < 0) return -1;
    int is_move = !_stricmp(kind, "move") || !_stricmp(kind, "node");
    if (!is_move && _stricmp(kind, "ability")) return -1;
    if (is_move != mv_field_is_move(f)) return -1;           /* e.g. damage is an ability value */
    char *e;
    uint64_t v = _strtoui64(idt, &e, 16);
    if (*e || !v) return -1;
    float x = strtof(vt, &e);
    if (e == vt) return -1;
    *id = v; *field = f; *val = x;
    return 1;
}

static void mv_anim_load_begin(void);
static void mv_anim_load_commit(void);
static int mv_anim_load_line(const char *s, const char *file, int ln, int *bad);
static void mv_link_load_begin(void);
static void mv_link_load_commit(void);
static int mv_link_load_line(const char *s, const char *file, int ln, int *bad);
static int mv_anim_pass(void);
static int mv_anim_active(void);
static int mvl_active(void);
static void mva_load_heroes(const uint64_t *src, int n);   /* moveapi.c: load an absent hero's animations */
static void mvl_mod_clear_locked(void);
static uint32_t mvl_own_links(uint8_t *node, uint8_t ***arr);   /* movelink.c: the links without our clones */
static void mv_link_pass(void);
static void mvr_load_begin(void);                    /* movereplace.c */
static void mvr_load_commit(void);
static int mvr_load_line(const char *s, const char *file, int ln, int *bad);
static int mvr_pass(void);
static int mvr_active(void);
static void mvc_load_begin(void);                    /* movecopy.c */
static void mvc_load_commit(void);
static int mvc_load_line(const char *s, const char *file, int ln, int *bad);
static void mvc_pass(const struct mv_edit *ew, int en);
static int mvc_active(void);
static void mvc_mod_clear_locked(void);
static uint64_t mvc_src(uint64_t id);
#define MVC_IS(id) (((id) >> 60) == 0xC)
static void mvr_mod_clear_locked(void);
static void mvg_tick(void);                          /* movegate.c */
static int dl_waiting(void);                         /* features/dataload.c */
static void mva_queue_tick(void);                    /* moveapi.c */
static void mvg_begin(void);
static void mvg_end(void);
static void fx_tick(void);                           /* moveeffect.c */
static void mv_load_files(void) {
    char dir[MAX_PATH], pat[MAX_PATH];
    offline_ini_path(dir);
    g_mv_enabled = GetPrivateProfileIntA("moves", "edits", 1, dir) != 0;
    mod_file(dir, "movesets");
    CreateDirectoryA(dir, NULL);
    snprintf(pat, sizeof(pat), "%s\\*.txt", dir);
    struct mv_edit tmp[MV_MAX];
    mv_anim_load_begin();
    mv_link_load_begin();
    mvr_load_begin();
    mvc_load_begin();
    int n = 0, files = 0, bad = 0, full = 0;
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            char p[MAX_PATH], line[512];
            if (!_stricmp(fd.cFileName, "movenames_extra.txt")) continue;      /* move names, not edits (moveapi.c) */
            snprintf(p, sizeof(p), "%s\\%s", dir, fd.cFileName);
            FILE *f = fopen(p, "r");
            if (!f) continue;
            files++;
            int ln = 0;
            while (fgets(line, sizeof(line), f)) {
                ln++;
                char *s = line;
                if (ln == 1 && !memcmp(s, "\xEF\xBB\xBF", 3)) s += 3;     /* UTF-8 BOM (Notepad) */
                char *c = strpbrk(s, "#;");
                if (c && c != s) *c = 0;                            /* comment after a value */
                uint64_t id; int fld; float v;
                if (mv_anim_load_line(s, fd.cFileName, ln, &bad)) continue;    /* anim <dst> <src> */
                if (mv_link_load_line(s, fd.cFileName, ln, &bad)) continue;    /* link <dst> <template> <k> ... */
                if (mvc_load_line(s, fd.cFileName, ln, &bad)) continue;        /* copy, moveset, replace ... for */
                if (mvr_load_line(s, fd.cFileName, ln, &bad)) continue;        /* replace <dst> <src> */
                int r = mv_parse(s, &id, &fld, &v);
                if (r < 0) { if (bad++ < 10) conlog("! moves: %s line %d not understood: %.80s", fd.cFileName, ln, s); }
                else if (r > 0 && !mv_put(tmp, &n, id, fld, v) && !full++)
                    conlog("! moves: more than %d edits, %s line %d and later ones are left out", MV_MAX, fd.cFileName, ln);
            }
            fclose(f);
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    AcquireSRWLockExclusive(&g_mv_lock);
    memcpy(g_mv_own, tmp, sizeof(tmp[0]) * n);
    g_mv_own_n = n;
    ReleaseSRWLockExclusive(&g_mv_lock);
    mv_anim_load_commit();
    mv_link_load_commit();
    mvr_load_commit();
    mvc_load_commit();
    g_mv_files = files; g_mv_bad_lines = bad;
    g_mv_dirty = 1;
    conlog("~ moves: %d edit(s) from %d file(s) in movesets%s", n, files, bad ? " (some lines not understood, see above)" : "");
}

/* ---- the game's own values, kept per (id, field, phase) */
struct mv_orig { uint64_t id; uint8_t field; uint8_t phase; uint8_t used; uint32_t bits; };
#define MV_ORIG 8192
static struct mv_orig g_mv_orig[MV_ORIG];
static int g_mv_orig_n;
static struct mv_orig *mv_orig_get(uint64_t id, int field, int phase, int create) {
    for (int i = 0; i < g_mv_orig_n; i++)
        if (g_mv_orig[i].id == id && g_mv_orig[i].field == field && g_mv_orig[i].phase == phase) return &g_mv_orig[i];
    if (!create || g_mv_orig_n >= MV_ORIG) return NULL;
    struct mv_orig *o = &g_mv_orig[g_mv_orig_n++];
    o->id = id; o->field = (uint8_t)field; o->phase = (uint8_t)phase; o->used = 0; o->bits = 0;
    return o;
}

static int mv_size(int type) { return type == MVT_U8 ? 1 : 4; }
static uint32_t mv_bits(int type, float v) {
    if (type == MVT_F32) { uint32_t b; memcpy(&b, &v, 4); return b; }
    if (type == MVT_I32) return (uint32_t)(int32_t)v;
    return v != 0.0f ? 1u : 0u;
}
/* write the value (or the game's own back when restore) at p; remembers the
 * game's own the first time. Returns 1 if memory changed. */
static int mv_write(uint8_t *p, uint64_t id, int field, int phase, float val, int restore) {
    int type = mv_field_type(field);
    int sz = mv_size(type);
    if (!rd_ok(p, sz)) return 0;
    uint32_t cur = 0;
    memcpy(&cur, p, sz);
    struct mv_orig *o = mv_orig_get(id, field, phase, !restore);
    if (!o) return 0;
    if (!o->used) { o->bits = cur; o->used = 1; }
    uint32_t want = restore ? o->bits : mv_bits(type, val);
    if (!memcmp(&cur, &want, sz)) return 0;
    memcpy(p, &want, sz);
    return 1;
}

/* the node's ability. Tracked nodes are alive, so their handle is read directly
 * (no VirtualQuery per node: this runs over every loaded move); handle flags
 * +0xc bit 26 = invalid. Only the objects actually written are checked with rd_ok. */
static int mv_ptr_ok(const void *p) { uintptr_t v = (uintptr_t)p; return v >= 0x10000 && v < 0x7FFFFFFFFFFF && !(v & 7); }
static uint8_t *mv_ability(uint8_t *node) {
    uint8_t *h = *(uint8_t **)(node + 0x410);
    if (!mv_ptr_ok(h) || ((*(uint32_t *)(h + 0xc) >> 26) & 1)) return NULL;
    uint8_t *ab = *(uint8_t **)h;
    return mv_ptr_ok(ab) && *(uint8_t **)ab == g_game_base + MV_RVA_ABIL_VT ? ab : NULL;
}
static uint8_t *mv_obj_ptr(uint8_t *node, uint8_t *ab, int obj) {
    uint8_t *o;
    switch (obj) {
    case MVO_NODE: return node;
    case MVO_ABIL: return ab;
    case MVO_PROPS:
        if (!ab || !rd_ok(ab + 0x38, 8)) return NULL;
        o = *(uint8_t **)(ab + 0x38);
        return rd_ok(o, 0x28) && *(uint8_t **)o == g_game_base + MV_RVA_PROPS_VT ? o : NULL;
    case MVO_STAM:
        o = *(uint8_t **)(node + 0x3B0);
        return rd_ok(o, 0x20) && *(uint8_t **)o == g_game_base + MV_RVA_STAM_VT ? o : NULL;
    }
    return NULL;
}

/* is obj an object of the class whose type-registry header is at rva? Every engine object's vtable slot 7 is
 * 'lea rax,[header]; ret' (48 8D 05 disp32 C3). Results are cached per vtable. */
#define MV_HDR_BRANCHING 0x0400D2C0      /* DecisionClipBranching (record 0x14400D300 - 0x40) */
#define MV_HDR_BR_TIMING 0x0400D7A0      /* DecisionBranchingTiming (record 0x14400D7E0 - 0x40) */
static int mv_class_is(const uint8_t *obj, uint32_t hdr_rva) {
    static struct { const uint8_t *vt; uint32_t hdr; } cache[16];
    static volatile LONG next;
    if (!mv_ptr_ok(obj) || !rd_ok(obj, 8)) return 0;
    const uint8_t *vt = *(const uint8_t *const *)obj;
    for (int i = 0; i < 16; i++) if (cache[i].vt == vt) return cache[i].hdr == hdr_rva;
    if (vt < g_game_base || vt >= g_game_base + 0x6000000 || !rd_ok(vt + 7 * 8, 8)) return 0;
    const uint8_t *f = *(const uint8_t *const *)(vt + 7 * 8);
    if (f < g_game_base || f >= g_game_base + 0x6000000 || !rd_ok(f, 8)) return 0;
    uint32_t hdr = 0;
    if (f[0] == 0x48 && f[1] == 0x8D && f[2] == 0x05 && f[7] == 0xC3) {
        int32_t d; memcpy(&d, f + 3, 4);
        hdr = (uint32_t)(f + 7 + d - g_game_base);
    }
    LONG i = InterlockedIncrement(&next) & 15;
    cache[i].vt = NULL; cache[i].hdr = hdr; cache[i].vt = vt;
    return hdr == hdr_rva;
}
/* the timing object of a node's k-th link, or NULL */
static uint8_t *mv_link_timing(uint8_t *node, int k) {      /* the game's own links only (not added ones) */
    uint8_t **arr;
    uint32_t cnt = mvl_own_links(node, &arr);
    if (!mv_ptr_ok(arr) || k < 0 || (uint32_t)k >= cnt || cnt > 256 || !rd_ok(arr + k, 8)) return NULL;
    uint8_t *br = arr[k];
    if (!mv_class_is(br, MV_HDR_BRANCHING) || !rd_ok(br + 0x80, 8)) return NULL;
    uint8_t *t = *(uint8_t **)(br + 0x80);
    return mv_class_is(t, MV_HDR_BR_TIMING) && rd_ok(t, 0x18) ? t : NULL;
}

/* ---- speed (2026-12-08): the move's whole timeline scaled, the way the game makes its out-of-stamina moves
 * slower (e.g. Warden top heavy 30 frames, animation phase 30, animation sync 0.9 s / frame 27 -> OOS 39 / 39 /
 * 1.2 s / frame 36; the animation is fitted to the timeline). speed = % (100 = the game's, 150 = 1.5x faster).
 * Scaled together: length (+0x2F0), every link window, every clip event frame, cosmetic and clip tag windows, all
 * phase durations (welder +0x320/+0x338, movement +0x380, defense +0x3E0, physics +0x3F8; scaled by their running
 * sum so they still add up to the new length), and each welder phase's AmoAnimationSettings sync point (+0x4
 * seconds, +0x8 frame). Every object is checked by its class (type-registry header) and its owner pointer (the
 * node). The game's values are kept per move id (first loaded copy) and written back when the edit goes; explicit
 * length / link edits of the same move still apply on top (and restore to the speed-scaled value). */
#define MV_HDR_WELDER_PH  0x03F7AA70
#define MV_HDR_MOVE_PH    0x0408B390
#define MV_HDR_DEF_PH     0x0408B690
#define MV_HDR_PHYS_PH    0x0408B780
#define MV_HDR_COSMETIC   0x0409F160
#define MV_HDR_FIGHT_TIME 0x0408B5A0
#define MV_HDR_FEEDBACK   0x03FCDE50     /* FeedbackAnimTiming: a sound/effect cue of the move, times in ms */
enum { SPK_FRAME, SPK_SEC, SPK_DUR, SPK_MS, SPK_SYNC_SEC, SPK_SYNC_FRAME };
struct mv_spitem { uint32_t *p; uint8_t kind; uint8_t group; int16_t assoc; int16_t ref; };   /* assoc: field code or -1; ref: item of the phase (sync) */
#define MV_SPITEMS 256
#define MV_SPEEDS  256
struct mv_spsnap { uint64_t id; int n; uint32_t v[MV_SPITEMS]; uint8_t kind[MV_SPITEMS]; };
static struct mv_spsnap *g_mv_spd;            /* allocated on first use */
static int g_mv_spd_n;
static const struct mv_edit *mv_find(const struct mv_edit *L, int n, uint64_t id);
static const struct mv_edit *g_mv_pass_want;  /* the wanted list of the running pass (explicit edits win) */
static int g_mv_pass_nw;
static int mv_field_index(const char *name) { for (int f = 0; f < MV_NFIELDS; f++) if (!strcmp(g_mv_fields[f].name, name)) return f; return -1; }

/* the timed values of a node in a fixed order; returns the count (0 = not a valid node layout) */
static int mv_speed_items(uint8_t *node, struct mv_spitem *it) {
    int n = 0, grp = 0;
    static int f_len = -2;
    if (f_len == -2) f_len = mv_field_index("length");
#define SP_ADD(ptr, k, g, a) do { if (n >= MV_SPITEMS || !rd_ok((ptr), 4)) return 0; it[n].p = (uint32_t *)(ptr); it[n].kind = (k); it[n].group = (g); it[n].assoc = (int16_t)(a); it[n].ref = -1; n++; } while (0)
    SP_ADD(node + 0x2F0, SPK_FRAME, 0, f_len);
    uint8_t **arr; uint32_t cnt;
    cnt = mvl_own_links(node, &arr);   /* added links: not scaled,
                                                                       and the item list stays the same with or without them */
    if (cnt && (!mv_ptr_ok(arr) || cnt > MV_LINKS * 4 || !rd_ok(arr, cnt * 8))) return 0;
    for (uint32_t k = 0; k < cnt; k++) {
        uint8_t *t = mv_link_timing(node, (int)k);
        if (!t || *(uint8_t **)(t + 0x18) != node) continue;                       /* a link without timing */
        SP_ADD(t + 0xC, SPK_FRAME, 0, k < MV_LINKS ? MV_LINK_BASE + 2 * (int)k : -1);
        SP_ADD(t + 0x10, SPK_FRAME, 0, k < MV_LINKS ? MV_LINK_BASE + 2 * (int)k + 1 : -1);
    }
    static const uint16_t ev_off[] = { 0x2D8, 0x368 };
    for (int a = 0; a < 2; a++) {
        arr = *(uint8_t ***)(node + ev_off[a]); cnt = *(uint32_t *)(node + ev_off[a] + 8) & 0x3FFF;
        if (!cnt) continue;
        if (!mv_ptr_ok(arr) || cnt > 128 || !rd_ok(arr, cnt * 8)) return 0;
        for (uint32_t k = 0; k < cnt; k++)
            if (mv_ptr_ok(arr[k]) && rd_ok(arr[k], 0x20) && *(uint8_t **)(arr[k] + 0x18) == node) SP_ADD(arr[k] + 8, SPK_FRAME, 0, -1);
    }
    cnt = md_own_cosmetics(node, &arr);                        /* without the glow of an undodgeable attack */
    if (cnt && (!mv_ptr_ok(arr) || cnt > 128 || !rd_ok(arr, cnt * 8))) return 0;
    for (uint32_t k = 0; k < cnt; k++)
        if (mv_class_is(arr[k], MV_HDR_COSMETIC) && *(uint8_t **)(arr[k] + 0x18) == node) {
            SP_ADD(arr[k] + 0xC, SPK_FRAME, 0, -1); SP_ADD(arr[k] + 0x10, SPK_FRAME, 0, -1);
        }
    arr = *(uint8_t ***)(node + 0x418); cnt = *(uint32_t *)(node + 0x420) & 0x3FFF;
    if (cnt && (!mv_ptr_ok(arr) || cnt > 128 || !rd_ok(arr, cnt * 8))) return 0;
    for (uint32_t k = 0; k < cnt; k++) {
        uint8_t *tg = arr[k];
        if (!mv_ptr_ok(tg) || !rd_ok(tg, 0x30)) continue;
        uint8_t *t = *(uint8_t **)(tg + 0x28);
        if (mv_class_is(t, MV_HDR_FIGHT_TIME) && *(uint8_t **)(t + 0x18) == node) {
            SP_ADD(t + 0xC, SPK_FRAME, 0, -1); SP_ADD(t + 0x10, SPK_FRAME, 0, -1);
        }
    }
    /* sound / effect cues (2026-12-10): DecisionObjectClipNode +0x350 array of FeedbackAnimTiming, +0x30 start and
     * +0x34 end in ms (live: a 30-frame move 0..133, an 11 s move up to ~4200). Not scaled before = sounds early on
     * slowed moves (the "stuck a moment" at low speed). Each object belongs to one node (checked live: 25628 of 5455 moves,
     * none shared), so they are scaled per node like the clip events. */
    arr = *(uint8_t ***)(node + 0x350); cnt = *(uint32_t *)(node + 0x358) & 0x3FFF;
    if (cnt && (!mv_ptr_ok(arr) || cnt > 64 || !rd_ok(arr, cnt * 8))) return 0;
    for (uint32_t k = 0; k < cnt; k++)
        if (mv_class_is(arr[k], MV_HDR_FEEDBACK) && rd_ok(arr[k], 0x40)) {
            SP_ADD(arr[k] + 0x30, SPK_MS, 0, -1); SP_ADD(arr[k] + 0x34, SPK_MS, 0, -1);
        }
    static const struct { uint16_t off; uint32_t hdr; } ph[] = {
        { 0x320, MV_HDR_WELDER_PH }, { 0x338, MV_HDR_WELDER_PH }, { 0x380, MV_HDR_MOVE_PH }, { 0x3E0, MV_HDR_DEF_PH }, { 0x3F8, MV_HDR_PHYS_PH } };
    for (int a = 0; a < 5; a++) {
        arr = *(uint8_t ***)(node + ph[a].off); cnt = *(uint32_t *)(node + ph[a].off + 8) & 0x3FFF;
        if (!cnt) continue;
        if (!mv_ptr_ok(arr) || cnt > 64 || !rd_ok(arr, cnt * 8)) return 0;
        grp++;
        for (uint32_t k = 0; k < cnt; k++) {
            uint8_t *p = arr[k];
            if (!mv_class_is(p, ph[a].hdr) || *(uint8_t **)(p + 8) != node) return 0;  /* a phase list must be whole */
            SP_ADD(p + 0x10, SPK_DUR, grp, -1);
            int dur_item = n - 1;
            if (ph[a].hdr == MV_HDR_WELDER_PH && rd_ok(p + 0x60, 8)) {
                uint8_t *am = *(uint8_t **)(p + 0x60);                                /* AmoAnimationSettings */
                if (mv_ptr_ok(am) && rd_ok(am, 0x10)) {
                    float sec; memcpy(&sec, am + 4, 4);
                    int32_t fr = *(int32_t *)(am + 8);
                    if (fr >= 0 && fr < 20000 && sec >= 0 && fabsf(sec - fr / 30.0f) < 0.05f) {   /* seconds = frame / 30 */
                        /* the animation's sync point: when slowing down, the game's own rule (its out-of-stamina
                         * moves keep it the same number of frames before the phase end: TH 27/30 -> 36/39) */
                        SP_ADD(am + 4, SPK_SYNC_SEC, 0, -1); it[n - 1].ref = (int16_t)dur_item;
                        SP_ADD(am + 8, SPK_SYNC_FRAME, 0, -1); it[n - 1].ref = (int16_t)dur_item;
                    }
                }
            }
        }
    }
#undef SP_ADD
    return n;
}

static struct mv_spsnap *mv_spsnap_get(uint64_t id, int create) {
    for (int i = 0; i < g_mv_spd_n; i++) if (g_mv_spd[i].id == id) return &g_mv_spd[i];
    if (!create) return NULL;
    if (!g_mv_spd && !(g_mv_spd = calloc(MV_SPEEDS, sizeof(*g_mv_spd)))) return NULL;
    if (g_mv_spd_n >= MV_SPEEDS) return NULL;
    struct mv_spsnap *s = &g_mv_spd[g_mv_spd_n++];
    s->id = id; s->n = 0;
    return s;
}
static int mv_edit_wanted(uint64_t id, int field) {
    for (const struct mv_edit *e = g_mv_pass_want ? mv_find(g_mv_pass_want, g_mv_pass_nw, id) : NULL;
         e && e < g_mv_pass_want + g_mv_pass_nw && e->id == id; e++) if (e->field == field) return 1;
    return 0;
}
static int mv_apply_speed(uint8_t *node, uint64_t id, float pct, int restore) {
    struct mv_spitem it[MV_SPITEMS];
    int n = mv_speed_items(node, it);
    if (!n) return 0;
    struct mv_spsnap *s = mv_spsnap_get(id, !restore);
    if (!s) return 0;
    if (!s->n) {                                   /* first time: the game's values (explicit edits: their originals) */
        for (int i = 0; i < n; i++) {
            struct mv_orig *o = it[i].assoc >= 0 ? mv_orig_get(id, it[i].assoc, 0, 0) : NULL;
            s->v[i] = o && o->used ? o->bits : *it[i].p;
            s->kind[i] = it[i].kind;
        }
        s->n = n;
    }
    if (s->n != n) return 0;                       /* another layout than the first copy: leave it */
    if (pct < 25.0f) pct = 25.0f;
    if (pct > 400.0f) pct = 400.0f;
    float f = 100.0f / pct;
    int changed = 0;
    uint32_t cum = 0, ncum = 0; int grp = -1;
    uint32_t neww[MV_SPITEMS];
    for (int i = 0; i < n; i++) {
        uint32_t o = s->v[i], w = o;
        if (!restore) {
            if (it[i].kind == SPK_SYNC_SEC || it[i].kind == SPK_SYNC_FRAME) {
                int r = it[i].ref;
                int32_t ofr;                                               /* the old sync frame */
                if (it[i].kind == SPK_SYNC_FRAME) ofr = (int32_t)o;
                else { float x; memcpy(&x, &o, 4); ofr = (int32_t)lroundf(x * 30.0f); }
                int32_t nfr;
                if (pct < 100.0f && r >= 0 && r < i) {                     /* slower: same distance to the end */
                    int32_t od = (int32_t)s->v[r], nd = (int32_t)neww[r];
                    nfr = nd - (od - ofr);
                    if (nfr < 0) nfr = 0;
                } else nfr = (int32_t)lroundf(ofr * f);                    /* faster: proportional (tested in play) */
                if (it[i].kind == SPK_SYNC_FRAME) w = (uint32_t)nfr;
                else if (it[i].kind == SPK_SYNC_SEC && pct >= 100.0f) { float x; memcpy(&x, &o, 4); x *= f; memcpy(&w, &x, 4); }
                else { float x = nfr / 30.0f; memcpy(&w, &x, 4); }
            }
            else if (it[i].kind == SPK_SEC) { float x; memcpy(&x, &o, 4); x *= f; memcpy(&w, &x, 4); }
            else if (it[i].kind == SPK_MS) { if ((int32_t)o > 0) w = (uint32_t)lroundf(o * f); }   /* any length, no 9999 rule */
            else if (it[i].kind == SPK_DUR) {
                if (it[i].group != grp) { grp = it[i].group; cum = ncum = 0; }
                cum += o;
                uint32_t nc = (uint32_t)lroundf(cum * f);
                w = nc > ncum ? nc - ncum : (o ? 1 : 0);
                ncum += w;
            } else if ((int32_t)o >= 0 && o < 9999) {                     /* 9999 and up = a link that is off */
                w = (uint32_t)lroundf(o * f);
                if (i == 0 && w < 1) w = 1;                                /* length */
            }
        }
        struct mv_orig *eo = it[i].assoc >= 0 ? mv_orig_get(id, it[i].assoc, 0, 0) : NULL;
        if (eo && eo->used) eo->bits = w;        /* an explicit edit of this value goes back to the speed value */
        neww[i] = w;
        if (it[i].assoc >= 0 && mv_edit_wanted(id, it[i].assoc)) continue;   /* the explicit edit wins */
        if (*it[i].p != w) { *it[i].p = w; changed++; }
    }
    return changed;
}

/* one edit (or restore) on one loaded node; returns values changed */
static int fx_apply(uint8_t *ab, uint64_t id, float val, int restore);      /* moveeffect.c */
static int mv_apply_node(uint8_t *node, uint8_t *ab, uint64_t id, int field, float val, int restore) {
    if (!mv_is_link(field) && g_mv_fields[field].obj == MVO_SPEED) return mv_apply_speed(node, id, val, restore);
    if (mv_is_link(field)) {
        uint8_t *t = mv_link_timing(node, (field - MV_LINK_BASE) / 2);
        return t ? mv_write(t + 0xC + 4 * ((field - MV_LINK_BASE) & 1), id, field, 0, val, restore) : 0;
    }
    const struct mv_field *F = &g_mv_fields[field];
    if (F->obj == MVO_DODGE) return md_apply(node, id, field, val, restore);
    if (F->obj == MVO_EFFECT) return ab ? fx_apply(ab, id, val, restore) : 0;
    if (F->obj == MVO_PHASES) {
        uint8_t **arr = *(uint8_t ***)(node + 0x3E0);
        uint32_t cnt = *(uint32_t *)(node + 0x3E8) & 0x3FFF;
        int c = 0;
        if (!arr || cnt > 64 || !rd_ok(arr, cnt * 8)) return 0;
        for (uint32_t k = 0; k < cnt; k++) {
            uint8_t *ph = arr[k];
            if (rd_ok(ph, 0x28) && *(uint8_t **)ph == g_game_base + MV_RVA_PHASE_VT)
                c += mv_write(ph + F->off, id, field, (int)k, val, restore);
        }
        return c;
    }
    uint8_t *o = mv_obj_ptr(node, ab, F->obj);
    return o ? mv_write(o + F->off, id, field, 0, val, restore) : 0;
}

static const struct mv_edit *mv_find(const struct mv_edit *L, int n, uint64_t id) {
    int lo = 0, hi = n;                       /* first entry with this id (L sorted) */
    while (lo < hi) { int m = (lo + hi) / 2; if (L[m].id < id) lo = m + 1; else hi = m; }
    return lo < n && L[lo].id == id ? &L[lo] : NULL;
}

/* this PC's list: the files + session edits with the mods' edits on top (same move and field: the mod's).
 * g_mv_lock held. Returns the count (at most MV_MAX). */
static int mv_own_list(struct mv_edit *out) {
    int n = g_mv_own_n;
    memcpy(out, g_mv_own, sizeof(out[0]) * n);
    for (int i = 0; i < g_mv_mod_n; i++) mv_put(out, &n, g_mv_mod[i].id, g_mv_mod[i].field, g_mv_mod[i].val);
    return n;
}

/* the list that should be in effect now */
static int mv_wanted(struct mv_edit *out) {
    int n = 0;
    if (!g_mv_enabled && g_link_role != 2) return 0;
    AcquireSRWLockShared(&g_mv_lock);
    if (g_link_role == 2) {                   /* joined: the host's list, nothing until it came */
        if (g_mv_host_at) { n = g_mv_host_n; memcpy(out, g_mv_host, sizeof(out[0]) * n); }
    } else n = mv_own_list(out);
    ReleaseSRWLockShared(&g_mv_lock);
    qsort(out, n, sizeof(out[0]), mv_cmp);
    return n;
}

/* another PC is in this session (hosting alone against bots is not LAN) */
static int mv_lan_active(void) {
    if (g_link_role == 2) return 1;
    if (g_link_role != 1) return 0;
    ULONGLONG now = GetTickCount64();
    for (int i = 0; i < LINK_PEERS; i++) if (g_peers[i].ip && now - g_peers[i].seen < 15000) return 1;
    return 0;
}

/* ---- the places in g_mv_nodes with a move that some line is about: looked up once for all parts of a pass, and only when moves were loaded or the lines
 * changed. (All of the 65536 places for each part: 12 ms every two seconds with many changes, 2027-01-01) */
static unsigned g_mvs[MV_SET], g_mvs_n;
static void mvs_scan(const struct mv_edit *want, int nw, const struct mv_edit *gone, int ng);
static void mvs_put(uint8_t *n) {                                   /* one that was made in this pass */
    AcquireSRWLockShared(&g_mv_set_lock);
    unsigned h = mv_hash(n);
    for (unsigned k = 0; k < MV_SET && g_mv_nodes[h]; k++, h = (h + 1) & (MV_SET - 1)) if (g_mv_nodes[h] == n) { if (g_mvs_n < MV_SET) g_mvs[g_mvs_n++] = h; break; }
    ReleaseSRWLockShared(&g_mv_set_lock);
}
static ULONGLONG g_mv_last_pass;
static double g_mv_pass_ms, g_mv_pass_worst;          /* fh_move slow shows them */
static volatile LONG g_mv_written, g_mv_hits;
static int g_mv_waiting_logged;
static void cache_check(const char *where);            /* features/flowcmd.c */
static void moves_tick(void) {
    if (!orig_MvDtor) return;
    static int loaded;
    if (!loaded) { loaded = 1; mv_load_files(); }
    static LONG last_role = -1;                    /* joined / left a session: other list */
    if (g_link_role != last_role) { last_role = g_link_role; g_mv_dirty = 1; }
    mvg_tick();
    mva_queue_tick();
    /* what was asked for is loaded: another pass. New moves ask for one themselves, but those of the guardian and the others are in memory already, only his animations come */
    static int was;
    int w = dl_waiting();
    if (was && !w) g_mv_dirty = 1;
    was = w;
    ULONGLONG now = GetTickCount64();
    /* a pass when something changed (moves loaded, edits changed), at most 4 per
     * second; with edits in effect also every 2 s (copies made since) */
    if (now - g_mv_last_pass < 250) return;
    if (!g_mv_dirty && ((!g_mv_cur_n && !mv_anim_active() && !mvl_active() && !mvr_active() && !mvc_active() && !g_md_n) || now - g_mv_last_pass < 2000)) return;
    /* LAN match running: every PC must keep the same moves until it ends */
    static struct mv_edit want[MV_MAX];
    int nw = mv_wanted(want);
    int same = nw == g_mv_cur_n && !memcmp(want, g_mv_cur, sizeof(want[0]) * nw);
    if (!same && mv_lan_active() && mods_in_match()) {
        if (!g_mv_waiting_logged) { g_mv_waiting_logged = 1; conlog("~ moves: changes wait for the end of this LAN match (every PC must fight with the same moves)"); }
        if (!g_mv_cur_n) { g_mv_dirty = 0; return; }
        nw = g_mv_cur_n; memcpy(want, g_mv_cur, sizeof(want[0]) * nw);   /* keep the current ones written */
        same = 1;
    }
    g_mv_waiting_logged = same ? g_mv_waiting_logged : 0;
    /* edits dropped since the last pass: write the game's own values back */
    static struct mv_edit gone[MV_MAX];
    int ng = 0;
    for (int i = 0; i < g_mv_cur_n; i++) {
        const struct mv_edit *w = mv_find(want, nw, g_mv_cur[i].id);
        int keep = 0;
        for (; w && w < want + nw && w->id == g_mv_cur[i].id; w++) if (w->field == g_mv_cur[i].field) keep = 1;
        if (!keep) gone[ng++] = g_mv_cur[i];
    }
    qsort(gone, ng, sizeof(gone[0]), mv_cmp);
    g_mv_dirty = 0;
    g_mv_last_pass = now;
    LARGE_INTEGER q0, q1, qf; QueryPerformanceCounter(&q0);
    int changed = 0, hits = 0;
    mvs_scan(want, nw, gone, ng);
    mvg_begin();
    cache_check("moves: begin");
    mvc_pass(want, nw);                                /* new copies first: this pass writes their values */
    cache_check("moves: copies");
    g_mv_pass_want = want; g_mv_pass_nw = nw;          /* speed: explicit length / link edits of a move win */
    AcquireSRWLockShared(&g_mv_set_lock);
    for (unsigned h = 0; h < g_mvs_n && (nw || ng); h++) {
        uint8_t *node = g_mv_nodes[g_mvs[h]];
        if (!node || node == MV_TOMB || *(uint8_t **)node != g_game_base + MV_RVA_NODE_VT) continue;
        uint64_t nid = *(uint64_t *)(node + 0x18);
        uint8_t *ab = mv_ability(node);
        uint64_t aid = ab ? *(uint64_t *)(ab + 0x18) : 0;
        for (int pass = 0; pass < 2; pass++) {                  /* 0 = restore dropped, 1 = apply wanted */
            const struct mv_edit *L = pass ? want : gone;
            int n = pass ? nw : ng;
            for (int which = 0; which < 2; which++) {            /* move id, ability id */
                uint64_t id = which ? aid : nid;
                if (!id) continue;
                for (const struct mv_edit *e = mv_find(L, n, id); e && e < L + n && e->id == id; e++) {
                    if (mv_field_is_move(e->field) != !which) continue;
                    hits++;
                    changed += mv_apply_node(node, ab, id, e->field, e->val, !pass);
                }
            }
        }
    }
    ReleaseSRWLockShared(&g_mv_set_lock);
    memcpy(g_mv_cur, want, sizeof(want[0]) * nw);
    g_mv_cur_n = nw;
    g_mv_written += changed;
    g_mv_hits = hits;
    cache_check("moves: values");
    mv_anim_pass(); cache_check("moves: animations");
    mv_link_pass(); cache_check("moves: links");
    md_pass();
    mvr_pass(); cache_check("moves: replaced");
    mvg_end();
    fx_tick();
    QueryPerformanceCounter(&q1); QueryPerformanceFrequency(&qf);
    double ms = (double)(q1.QuadPart - q0.QuadPart) * 1000 / qf.QuadPart;
    static double worst; static int slow_n;
    if (ms > worst) worst = ms;
    if (ms > 10 && slow_n++ < 40) conlog("~ moves: this pass took %.1f ms", ms);      /* (making copies, loading heroes; the ones after that must be short) */
    g_mv_pass_ms = ms; g_mv_pass_worst = worst;
    if (changed || ng) conlog("~ moves: %d edit(s) active, %d value(s) changed in memory, %d restored edit(s); %ld moves loaded",
                              nw, changed, ng, (long)g_mv_count);
}

/* ---- LAN: FHU1|MOVES|<hash>|<part>|<parts>|<id>,<field>,<value>|... */
static uint32_t mv_list_hash(const struct mv_edit *L, int n) {
    uint32_t h = 2166136261u;
    for (int i = 0; i < n; i++) {
        const uint8_t *p = (const uint8_t *)&L[i];
        for (size_t k = 0; k < sizeof(L[i]); k++) { if (k >= 9 && k < 12) continue; h = (h ^ p[k]) * 16777619u; }
    }
    return h ^ (uint32_t)n;
}
static void link_send_moves(void) {
    static struct mv_edit L[MV_MAX];
    int n = 0;
    if (g_mv_enabled) {
        AcquireSRWLockShared(&g_mv_lock);
        n = mv_own_list(L);
        ReleaseSRWLockShared(&g_mv_lock);
    }
    qsort(L, n, sizeof(L[0]), mv_cmp);
    uint32_t h = mv_list_hash(L, n);
    int per = 24, parts = n ? (n + per - 1) / per : 1;     /* entry <= ~50 chars: a part stays under 1300 bytes */
    for (int p = 0; p < parts; p++) {
        char m[1400];
        int k = snprintf(m, sizeof(m), "FHU1|MOVES|%08x|%d|%d", h, p, parts);
        for (int i = p * per; i < n && i < (p + 1) * per && k < (int)sizeof(m) - 64; i++) {
            char nb[24];
            k += snprintf(m + k, sizeof(m) - k, "|%llx,%s,%.9g", (unsigned long long)L[i].id, mv_field_name(L[i].field, nb, sizeof(nb)), L[i].val);
        }
        if (k > (int)sizeof(m) - 1) k = (int)sizeof(m) - 1;
        link_send_all(m, k);
    }
}
static void moves_link_recv(const char *t, uint32_t ip) {
    if (g_link_role != 2) return;
    static uint32_t cur_hash;
    static int parts_n;
    static uint64_t have;
    static struct mv_edit got[MV_MAX];
    static int got_n;
    unsigned hash; int part, parts, used = 0;
    if (sscanf(t, "%8x|%d|%d%n", &hash, &part, &parts, &used) < 3 || parts < 1 || parts > 60 || part < 0 || part >= parts) return;
    if (hash != cur_hash || parts != parts_n) { cur_hash = hash; parts_n = parts; have = 0; got_n = 0; }
    if (have & (1ull << part)) return;
    const char *p = t + used;
    while (*p == '|') {
        p++;
        char fld[32]; unsigned long long id; float v; int u = 0;
        if (sscanf(p, "%llx,%31[^,],%f%n", &id, fld, &v, &u) < 3) break;
        int f = mv_field_find(fld);
        if (f >= 0 && id) mv_put(got, &got_n, id, f, v);
        p += u;
        while (*p && *p != '|') p++;
    }
    have |= 1ull << part;
    if (have != (parts >= 64 ? ~0ull : (1ull << parts) - 1)) return;
    static uint32_t applied_hash = 1;
    AcquireSRWLockExclusive(&g_mv_lock);
    memcpy(g_mv_host, got, sizeof(got[0]) * got_n);
    g_mv_host_n = got_n;
    g_mv_host_at = GetTickCount64();
    ReleaseSRWLockExclusive(&g_mv_lock);
    if (applied_hash != hash) {
        applied_hash = hash;
        g_mv_dirty = 1;
        conlog("~ link: move edits from the host %u.%u.%u.%u: %d edit(s)", ip >> 24, (ip >> 16) & 0xFF, (ip >> 8) & 0xFF, ip & 0xFF, got_n);
    }
    have = 0;                                 /* collect the next copy fresh */
}
/* Is the move ready? It is tracked as soon as it is read from the file, but only then the loader binds its links to it (link +0x58 = the move), one after
 * the other. A link of ours that was there too early would be taken for one of the game's. Ready = all its links are bound, and were 200 ms ago already (the loader is through with
 * it). Main thread (the passes) */
#define MV_RDY 8192
static struct { uint8_t *volatile n; ULONGLONG at; } g_mv_rdy[MV_RDY];
static unsigned g_mv_rdy_ms = 200;                 /* the unit tests set 0 */
static int mv_bound(uint8_t *n) {
    uint8_t *g = *(uint8_t *volatile *)(n + 0x28), **l = *(uint8_t **volatile *)(n + 0x60);
    uint32_t c = *(volatile uint32_t *)(n + 0x68) & 0x3FFF;
    if (!mv_ptr_ok(g) || *(volatile uint32_t *)(n + 0x20) != 5) return 0;
    if (c && (c > 256 || !mv_ptr_ok(l) || !rd_ok(l, c * 8))) return 0;
    for (uint32_t k = 0; k < c; k++) if (mv_ptr_ok(l[k]) && (!rd_ok(l[k], 0x60) || *(uint8_t *volatile *)(l[k] + 0x58) != n)) return 0;
    return 1;
}
static void mv_not_ready(uint8_t *n) {              /* it goes away: another one can come to the same place */
    unsigned h = mv_hash(n) & (MV_RDY - 1);
    for (int i = 0; i < 16; i++, h = (h + 1) & (MV_RDY - 1)) if (g_mv_rdy[h].n == n) g_mv_rdy[h].n = NULL;
}
static int mv_ready(uint8_t *n) {
    ULONGLONG now = GetTickCount64();
    unsigned h = mv_hash(n) & (MV_RDY - 1);
    if (!mv_bound(n)) return 0;
    for (int i = 0; i < 16; i++, h = (h + 1) & (MV_RDY - 1)) if (g_mv_rdy[h].n == n) return now - g_mv_rdy[h].at >= g_mv_rdy_ms;
    h = mv_hash(n) & (MV_RDY - 1);
    for (int i = 0; i < 16; i++, h = (h + 1) & (MV_RDY - 1)) if (!g_mv_rdy[h].n) { g_mv_rdy[h].at = now; MemoryBarrier(); g_mv_rdy[h].n = n; return !g_mv_rdy_ms; }
    h = mv_hash(n) & (MV_RDY - 1);                 /* full there: the first one has to wait once more */
    g_mv_rdy[h].n = NULL; MemoryBarrier(); g_mv_rdy[h].at = now; MemoryBarrier(); g_mv_rdy[h].n = n;
    return 0;
}
#include "movegate.c"                         /* LAN: another hero's moves from the same step on every PC */
#include "moveanim.c"                         /* animation copies (anim <dst> <src>) */
#include "moveeffect.c"                       /* bleed and fire (effect) */
#include "moveapi.c"                          /* move names (movedb.json) and the mods' move functions */
#include "movelink.c"                         /* added links (developer: fh_move link / unlink / links) */
#include "movedodge.c"                         /* undodgeable attacks: the dodge tag and the blue glow */
#include "movereplace.c"                      /* whole-move copies (replace <dst> <src>) */
#include "movecopy.c"                         /* private copies of moves (copy <new id> <src>) */

static uint32_t g_mvs_f[2048], g_mvs_was[2048];                     /* 65536 bits: an id that is in no line is (nearly always) not in here */
static unsigned mvs_h(uint64_t id) { return (unsigned)((id * 0x9E3779B97F4A7C15ull) >> 48); }
static void mvs_add(uint64_t id) { unsigned h = mvs_h(id); if (id) g_mvs_f[h >> 5] |= 1u << (h & 31); }
static int mvs_has(uint64_t id) { unsigned h = mvs_h(id); return id && (MVC_IS(id) || (g_mvs_f[h >> 5] >> (h & 31) & 1)); }
static void mvs_scan(const struct mv_edit *want, int nw, const struct mv_edit *gone, int ng) {
    static int added = -1; static ULONGLONG at, when; static int was_ab;
    int ab = 0;
    memset(g_mvs_f, 0, sizeof(g_mvs_f));
    for (int p = 0; p < 2; p++) for (int i = 0; i < (p ? ng : nw); i++) { const struct mv_edit *e = p ? &gone[i] : &want[i]; mvs_add(e->id); if (!mv_field_is_move(e->field)) ab = 1; }
    AcquireSRWLockShared(&g_mv_lock);
#define L(a, n, x, y) for (int i = 0; i < n; i++) { mvs_add(a[i].x); mvs_add(a[i].y); }
    L(g_mvl_want, g_mvl_want_n, dst, tmpl) L(g_mvl_mod, g_mvl_mod_n, dst, tmpl) L(g_mvl_host, g_mvl_host_n, dst, tmpl) L(g_mvl_cur, g_mvl_cur_n, dst, tmpl)
    L(g_mva_own, g_mva_own_n, dst, src) L(g_mva_mod, g_mva_mod_n, dst, src) L(g_mva_host, g_mva_host_n, dst, src) L(g_mva_cur, g_mva_cur_n, dst, src)
    L(g_mvr_own, g_mvr_own_n, dst, src) L(g_mvr_mod, g_mvr_mod_n, dst, src) L(g_mvr_host, g_mvr_host_n, dst, src) L(g_mvr_cur, g_mvr_cur_n, dst, src) L(g_mvr_feat, g_mvr_feat_n, dst, src)
    L(g_mvc_own, g_mvc_own_n, id, src) L(g_mvc_mod, g_mvc_mod_n, id, src) L(g_mvc_host, g_mvc_host_n, id, src) L(g_mvc_cur, g_mvc_cur_n, id, src)
    L(g_mvc_own, g_mvc_own_n, own, own) L(g_mvc_mod, g_mvc_mod_n, own, own) L(g_mvc_host, g_mvc_host_n, own, own) L(g_mvc_cur, g_mvc_cur_n, own, own)
#undef L
    ReleaseSRWLockShared(&g_mv_lock);
    ULONGLONG now = GetTickCount64();
    AcquireSRWLockShared(&g_mv_set_lock);
    int a = (int)g_mv_added;
    if (a != added) when = now;                    /* (a move is in the list before it has its id: looked at again for some seconds) */
    if (a != added || ab != was_ab || now - when < 6000 || now - at > 30000 || memcmp(g_mvs_f, g_mvs_was, sizeof(g_mvs_f))) {
        added = a; at = now; was_ab = ab; memcpy(g_mvs_was, g_mvs_f, sizeof(g_mvs_f));
        unsigned n = 0;
        for (unsigned k = 0; k < MV_SET; k++) {
            uint8_t *v = g_mv_nodes[k];
            if (!v || v == MV_TOMB || *(uint8_t **)v != g_game_base + MV_RVA_NODE_VT) continue;
            int hit = mvs_has(*(uint64_t *)(v + 0x18));
            if (!hit && ab) { uint8_t *x = mv_ability(v); hit = x && mvs_has(*(uint64_t *)(x + 0x18)); }
            if (hit) g_mvs[n++] = k;
        }
        g_mvs_n = n;
    }
    ReleaseSRWLockShared(&g_mv_set_lock);
}

/* ---- fh_move */
static void mv_print_edit(void *console, const struct mv_edit *e) {
    char msg[200], nb[24];
    int mv = mv_field_is_move(e->field);
    const char *nm = mv ? mvdb_name(e->id) : "", *hero = mv ? mvdb_hero_of(e->id) : "";
    snprintf(msg, sizeof(msg), "  %s %llx %s %g%s%s%s%s", mv ? "move" : "ability",
             (unsigned long long)e->id, mv_field_name(e->field, nb, sizeof(nb)), e->val,
             *nm ? "   (" : "", hero, *hero && *nm ? " " : "", *nm ? nm : "");
    if (*nm) strncat(msg, ")", sizeof(msg) - strlen(msg) - 1);
    console_print(console, msg);
}
static int moves_command(void *console, const char *a) {
    char msg[300], w[24] = "";
    sscanf(a, "%23s", w);
    if (!orig_MvDtor) { console_print(console, "fh_move: not possible with this game version"); return 1; }
    if (!w[0] || !_stricmp(w, "status")) {
        snprintf(msg, sizeof(msg), "fh_move %s%s, %d edits, %d animations, %d replaced moves", g_mv_enabled ? "1: edits apply" : "0: edits off",
                 g_link_role != 2 ? "" : g_mv_host_at ? " (the host's list)" : " (waiting for the host's list)", g_mv_cur_n, g_mva_cur_n, g_mvr_cur_n);
        conlog("~ fh_move: %d edit(s) from %d file(s), %d in effect, %d animation(s) installed, %d replaced in effect, %ld moves loaded",
               g_mv_own_n, g_mv_files, g_mv_cur_n, g_mva_inst_n, g_mvr_tab ? g_mvr_tab->n : 0, (long)g_mv_count);
        console_print(console, msg);
        console_print(console, "Usage: fh_move reload | list | 1 | 0 | fields | set | unset | anim | unanim | replace | unreplace");
    } else if (!_stricmp(w, "reload")) {
        mv_load_files();
        snprintf(msg, sizeof(msg), "fh_move: loaded %d edits, %d animations, %d replaced moves from %d file(s)%s", g_mv_own_n, g_mva_own_n, g_mvr_own_n, g_mv_files,
                 g_mv_bad_lines ? " (some lines are wrong, see the log)" : "");
        console_print(console, msg);
    } else if (fh_is_on(w) || fh_is_off(w)) {
        char ini[MAX_PATH];
        g_mv_enabled = fh_is_on(w);
        g_mv_dirty = 1;
        offline_ini_path(ini);
        WritePrivateProfileStringA("moves", "edits", g_mv_enabled ? "1" : "0", ini);
        console_print(console, g_mv_enabled ? "fh_move 1: your move changes are on (saved)" : "fh_move 0: your move changes are off, the game's own moves (saved)");
    } else if (!_stricmp(w, "effects")) {
        console_print(console, "What a hit leaves (fh_move set ability <id> effect <n>):  0 nothing");
        for (int i = 0; i < FX_N; i++) { snprintf(msg, sizeof(msg), "  %d  %s%s", i + 1, FX[i].name, g_fx_ready >> i & 1 ? "  (loaded)" : ""); console_print(console, msg); }
    } else if (!_stricmp(w, "fields")) {
        for (int f = 0; f < MV_NFIELDS; f++) {
            snprintf(msg, sizeof(msg), "  %-16s %-7s %s", g_mv_fields[f].name, mv_field_is_move(f) ? "move" : "ability", g_mv_fields[f].help);
            console_print(console, msg);
        }
        console_print(console, "  link<N>_start    move    when link N opens (frames)");
        console_print(console, "  link<N>_end      move    when it closes");
    } else if (!_stricmp(w, "anim") || !_stricmp(w, "unanim")) {
        const char *rest = a; while (*rest == ' ') rest++;
        uint64_t d = 0, sr = 0; char *e; char t1[24] = "", t2[24] = "";
        int nf = sscanf(rest + strlen(w), "%23s %23s", t1, t2);
        d = nf >= 1 ? _strtoui64(t1, &e, 16) : 0;
        if (nf >= 1 && *e) d = 0;
        if (!_stricmp(w, "anim")) {
            sr = nf >= 2 ? _strtoui64(t2, &e, 16) : 0;
            if (nf >= 2 && *e) sr = 0;
            if (!d || !sr || d == sr) { console_print(console, "Usage: fh_move anim <move id> <move id whose animation it gets>"); return 1; }
            AcquireSRWLockExclusive(&g_mv_lock); int ok = mva_put(g_mva_own, &g_mva_own_n, d, sr); ReleaseSRWLockExclusive(&g_mv_lock);
            if (!ok) { snprintf(msg, sizeof(msg), "fh_move anim: the list is full (%d)", MV_ANIMS); console_print(console, msg); return 1; }
        } else {
            if (!d) { console_print(console, "Usage: fh_move unanim <move id hex>"); return 1; }
            AcquireSRWLockExclusive(&g_mv_lock); mva_del(g_mva_own, &g_mva_own_n, d); ReleaseSRWLockExclusive(&g_mv_lock);
        }
        g_mv_dirty = 1;
        snprintf(msg, sizeof(msg), "fh_move %s: done (%d animation cop(ies); session only)", w, g_mva_own_n);
        console_print(console, msg);
    } else if (!_stricmp(w, "replace") || !_stricmp(w, "unreplace")) {
        const char *rest = a; while (*rest == ' ') rest++;
        char t1[24] = "", t2[24] = "", *e = "";
        int nf = sscanf(rest + strlen(w), "%23s %23s", t1, t2), ok = 1;
        uint64_t d = nf >= 1 ? _strtoui64(t1, &e, 16) : 0, sr = 0;
        if (*e) d = 0;
        if (nf >= 2) { sr = _strtoui64(t2, &e, 16); if (*e) sr = 0; }
        int put = !_stricmp(w, "replace");
        if (!d || (put && (!sr || d == sr))) {
            console_print(console, put ? "Usage: fh_move replace <move id> <move id to do instead>"
                                       : "Usage: fh_move unreplace <move id hex>");
            return 1;
        }
        AcquireSRWLockExclusive(&g_mv_lock);
        if (put) ok = mvr_put(g_mvr_own, &g_mvr_own_n, d, sr); else mva_del(g_mvr_own, &g_mvr_own_n, d);
        ReleaseSRWLockExclusive(&g_mv_lock);
        g_mv_dirty = 1;
        if (!ok) snprintf(msg, sizeof(msg), "fh_move replace: the list is full (%d)", MV_REPLS);
        else snprintf(msg, sizeof(msg), "fh_move %s: done (%d replaced, until you close the game)%s", w, g_mvr_own_n, g_mvr_hooks ? "" : "; NOT AVAILABLE, see version_proxy.log");
        console_print(console, msg);
    } else if (!_stricmp(w, "copy") || !_stricmp(w, "uncopy") || !_stricmp(w, "moveset") || !_stricmp(w, "unmoveset") || !_stricmp(w, "voice") || !_stricmp(w, "unvoice")) {
        const char *rest = a; while (*rest == ' ') rest++;
        struct mv_copy x; int ok = 1, put = _strnicmp(w, "un", 2) != 0;
        memset(&x, 0, sizeof(x));
        if (!put) { x.kind = w[2] == 'm' ? MVC_KIND_SET : w[2] == 'v' ? MVC_KIND_VOICE : MVC_KIND_COPY; x.id = _strtoui64(rest + strlen(w), NULL, 16); }
        if (put ? mvc_parse(rest, &x) != 1 : !x.id) {
            console_print(console, "Usage: fh_move copy <new id> <move id> [chain <move id>] [react] | moveset <set> <set> | voice <move> other|shout|off | un... <id>");
            return 1;
        }
        AcquireSRWLockExclusive(&g_mv_lock);
        if (put) ok = mvc_put(g_mvc_own, &g_mvc_own_n, &x); else mvc_del(g_mvc_own, &g_mvc_own_n, &x);
        ReleaseSRWLockExclusive(&g_mv_lock);
        g_mv_dirty = 1;
        if (!ok) snprintf(msg, sizeof(msg), "fh_move copy: the list is full (%d)", MV_COPIES);
        else snprintf(msg, sizeof(msg), "fh_move %s: done (%d copies, until you close the game)", w, g_mvc_own_n);
        console_print(console, msg);
    } else if (!_stricmp(w, "slow")) {                                 /* developer: this PC as if it loaded so much slower (movegate.c) */
        g_mvg_slow = atoi(a + strcspn(a, "wW") + 1);
        snprintf(msg, sizeof(msg), "fh_move slow: %d ms; %ld pair(s) of heroes; the last pass took %.2f ms, the longest %.1f ms", g_mvg_slow, (long)g_mvg_n, g_mv_pass_ms, g_mv_pass_worst); console_print(console, msg);
        for (LONG i = 0; i < g_mvg_n; i++) if (g_mvg[i].seen || g_mvg[i].on) conlog("~ moves: pair %llx %llx: ready %ld, from %u", (unsigned long long)g_mvg[i].dst, (unsigned long long)g_mvg[i].src, (long)g_mvg[i].ready, g_mvg[i].on);
    } else if (!_stricmp(w, "reactlog")) {
        g_mvc_rlog = atoi(a + strcspn(a, "gG") + 1);
        snprintf(msg, sizeof(msg), "fh_move reactlog: %ld; taken so far: %ld", (long)g_mvc_rlog, (long)g_mvc_reacted); console_print(console, msg);
    } else if (!_stricmp(w, "copydiff")) {
        const char *rest = a; while (*rest == ' ') rest++;
        mvc_diff(console, _strtoui64(rest + strlen(w), NULL, 16));
    } else if (!_stricmp(w, "linkwatch")) {
        const char *v = a;
        while (*v == ' ') v++;
        while (*v && *v != ' ') v++;
        mv_linkwatch(console, v);
    } else if (!_stricmp(w, "add") || !_stricmp(w, "unadd")) {
        struct mv_xlink x; char t[200]; int ok = 1, put = !_stricmp(w, "add");
        const char *rest = a; while (*rest == ' ') rest++;
        if (!put) { snprintf(t, sizeof(t), "%s", rest + 2); rest = t; }
        if (mvl_add_parse(rest, &x) != 1) {
            console_print(console, "Usage: fh_move add <in move> <move to start> <button> [start end] | unadd <in move> <move to start> <button>");
            snprintf(msg, sizeof(msg), "  buttons:");
            for (int i = 0; i < MVL_BUTTONS; i++) { size_t l = strlen(msg); snprintf(msg + l, sizeof(msg) - l, " %s", g_mvl_buttons[i].name); }
            console_print(console, msg);
            return 1;
        }
        AcquireSRWLockExclusive(&g_mv_lock);
        if (put) ok = mvl_put(g_mvl_want, &g_mvl_want_n, &x); else mvl_del(g_mvl_want, &g_mvl_want_n, x.dst, x.tmpl, x.k);
        ReleaseSRWLockExclusive(&g_mv_lock);
        g_mv_dirty = 1;
        snprintf(msg, sizeof(msg), ok ? "fh_move %s: done (until you close the game)" : "fh_move %s: the list is full (256 added links)", w);
        console_print(console, msg);
    } else if (!_stricmp(w, "link") || !_stricmp(w, "unlink") || !_stricmp(w, "links")) {
        char t0[24] = "", t1[24] = "", t2[16] = "";
        int nf = sscanf(a, "%*s %23s %23s %15s", t0, t1, t2);
        uint64_t d = nf >= 1 ? _strtoui64(t0, NULL, 16) : 0;
        if (!d) { console_print(console, "Usage: fh_move links <move> | link <move> <from move> <k> [start end] | unlink <move>"); return 1; }
        if (!_stricmp(w, "links")) { mv_link_list(console, d); return 1; }
        struct mv_xlink x;
        if (!_stricmp(w, "link") && mv_link_parse(a, &x) != 1) {      /* the same rules as a movesets file line */
            console_print(console, "Usage: fh_move link <move> <from move> <k> [start end]   (k: see fh_move links <from move>)");
            return 1;
        }
        int ok = 1;
        AcquireSRWLockExclusive(&g_mv_lock);
        if (!_stricmp(w, "link")) ok = mvl_put(g_mvl_want, &g_mvl_want_n, &x);
        else mvl_del(g_mvl_want, &g_mvl_want_n, d, nf >= 3 ? _strtoui64(t1, NULL, 16) : 0, nf >= 3 ? atoi(t2) : 0);   /* one line, or all of the move's */
        int n = g_mvl_want_n;
        ReleaseSRWLockExclusive(&g_mv_lock);
        if (!ok) console_print(console, "fh_move link: the list is full (256 added links)");
        g_mv_dirty = 1;
        snprintf(msg, sizeof(msg), "fh_move %s: done (%d added links, until you close the game)", w, n);
        console_print(console, msg);
    } else if (!_stricmp(w, "list")) {
        snprintf(msg, sizeof(msg), "fh_move: %d edit(s) in effect:", g_mv_cur_n);
        console_print(console, msg);
        for (int i = 0; i < g_mv_cur_n && i < 60; i++) mv_print_edit(console, &g_mv_cur[i]);
        for (int i = 0; i < g_mva_cur_n; i++) {
            snprintf(msg, sizeof(msg), "  anim %llx %llx   (%s %s <- %s %s)", (unsigned long long)g_mva_cur[i].dst, (unsigned long long)g_mva_cur[i].src,
                     mvdb_hero_of(g_mva_cur[i].dst), mvdb_name(g_mva_cur[i].dst), mvdb_hero_of(g_mva_cur[i].src), mvdb_name(g_mva_cur[i].src));
            console_print(console, msg);
        }
        for (int i = 0; i < g_mvc_cur_n; i++) {
            static const char *const kind[] = { "copy", "moveset", "replace for", "voice" };
            snprintf(msg, sizeof(msg), "  %s %llx %llx %llx%s   (%s %s)", kind[g_mvc_cur[i].kind & 3], (unsigned long long)g_mvc_cur[i].id, (unsigned long long)g_mvc_cur[i].src, (unsigned long long)g_mvc_cur[i].own,
                     g_mvc_cur[i].flags & MVC_REACT ? " react" : "", mvdb_hero_of(g_mvc_cur[i].src), mvdb_name(g_mvc_cur[i].src));
            console_print(console, msg);
        }
        for (int i = 0; i < g_mvr_cur_n; i++) {
            snprintf(msg, sizeof(msg), "  replace %llx %llx   (%s %s is %s %s)", (unsigned long long)g_mvr_cur[i].dst, (unsigned long long)g_mvr_cur[i].src,
                     mvdb_hero_of(g_mvr_cur[i].dst), mvdb_name(g_mvr_cur[i].dst), mvdb_hero_of(g_mvr_cur[i].src), mvdb_name(g_mvr_cur[i].src));
            console_print(console, msg);
        }
    } else if (!_stricmp(w, "set") || !_stricmp(w, "unset")) {
        const char *rest = a;
        while (*rest == ' ') rest++;
        rest += strlen(w);
        uint64_t id; int f; float v;
        if (!_stricmp(w, "set")) {
            if (mv_parse(rest, &id, &f, &v) != 1) {
                console_print(console, "Usage: fh_move set <ability|move> <id> <field> <value>   (fields: fh_move fields)");
                return 1;
            }
            AcquireSRWLockExclusive(&g_mv_lock);
            mv_put(g_mv_own, &g_mv_own_n, id, f, v);
            ReleaseSRWLockExclusive(&g_mv_lock);
        } else {
            char kind[16], idt[24], fld[32] = "";
            int nf = sscanf(rest, "%15s %23s %31s", kind, idt, fld);
            char *e;
            id = nf >= 2 ? _strtoui64(idt, &e, 16) : 0;
            f = nf >= 3 ? mv_field_find(fld) : -1;
            if (nf < 2 || !id || (nf >= 3 && f < 0)) { console_print(console, "Usage: fh_move unset <ability|move> <id hex> [field]"); return 1; }
            AcquireSRWLockExclusive(&g_mv_lock);
            mv_del(g_mv_own, &g_mv_own_n, id, f);
            ReleaseSRWLockExclusive(&g_mv_lock);
        }
        g_mv_dirty = 1;
        snprintf(msg, sizeof(msg), "fh_move %s: done (%d edits, until you close the game)%s", w, g_mv_own_n,
                 g_link_role == 2 ? "; you joined a session, so the host's list is used" : "");
        console_print(console, msg);
    } else {
        console_print(console, "Usage: fh_move reload | list | 1 | 0 | fields | set | unset | anim | unanim | replace | unreplace");
    }
    return 1;
}
