/* mixlooks.c (included from version_proxy.c): mixed looks, any hero's helmet, chest and arms on any hero (2026-12-16).
 * offline.ini [looks] mixed_armor=1 (default 0: no hook, the game's code stays as it is). The choices are in their own file,
 * save\mixed_looks.ini ([KnightChampion] helm= chest= arms= look ids): gear.ini, the loadouts and the equipped gear are never
 * written, so switching it off gives the normal look back.
 * How: a fighter's look is built from a loadout by FUN_14113d730 -> FUN_141140610, and the list of its armour looks comes from
 * FUN_141126654(armour part of the loadout, list): the look ids of the three equipped pieces (HeroGear list +0x38), or the shown
 * parts (+0x20) when fewer than three are equipped. After that function the chosen look ids replace the normal ones in the
 * list it made, only for loadouts of the local player. Nothing in the game's data changes, so off needs no undoing.
 * Then FUN_140bc540c turns the ids into parts, and gives a part that is not from the fighter's own hero up for the DEFAULT part
 * of the hero it is from (seen in a match: the right heroes, but always their default pieces). It asks FUN_14123304c(part) for
 * the part's hero, the only place that does; 0 = no hero known, the part is taken as it is. So: always 0 (also after "off":
 * a part loaded under one answer must be unloaded under the same; without chosen looks no foreign part comes by anyway).
 * A part has a male (+0x140) and a female (+0x148) model; about 1450 of the 4500 have only one, and a fighter of the other body
 * then showed nothing there (seen with Arakure in Lawbringer's armour: a floating helmet). Load, unload and show (FUN_141232cfc,
 * _de8, _ff0) get the body that exists. A hero's own parts always have their body, so nothing changes for them.
 * (Two earlier versions changed the loadout's shown parts: the menus' data was right, the match ignored it. 12-16, live.) */
#include "fhswitch.h"
/* Weapons (12-17): every hero's weapon is three parts (item types 3, 4, 5; blade, hilt, guard / shield / second head ...), each with
 * a right-hand (+0x128) and a left-hand (+0x130) model. Their ids come from the same FUN_141126654, called for the loadout's
 * weapon part; there is no check of the hero or the body after it. A hand the hero has no weapon in is skipped by the game
 * (FUN_14122fc40), so another hero's shield only shows on heroes who hold something on the left. */
#define ML_RVA_LOOKS   0x01126654   /* (armour or weapon part of a loadout, list of { uint64 look id, uint32 gear score, pad }) */
#define ML_RVA_PARTHERO 0x0123304C  /* (part object) -> the hero (variation) its set belongs to */
#define ML_RVA_LOAD    0x01232CFC   /* (part, priority, body): body 1 male, 2 female, 0 both */
#define ML_RVA_UNLOAD  0x01232DE8   /* (part, body) */
#define ML_RVA_MODEL   0x01232FF0   /* (part, out handle, body) */
#define ML_RVA_NOTHING 0x03E85DF8   /* the empty handle */
#define ML_RVA_ARMOR_VT 0x033863D8  /* UnitArmorCustomization */
#define ML_RVA_PART_VT 0x033B7E08   /* GameplayActorArmorPartDescriptor */
#define ML_RVA_WEAPON_VT 0x03386358 /* UnitWeaponCustomization (loadout +0x128), same layout as the armour one */
#define ML_RVA_WPART_VT 0x033B7E70  /* GameplayActorWeaponPartDescriptor */
#define ML_NO_MODEL 1873139505ULL   /* Weapon_Generic_Common_Empty */
static const struct { uint32_t id; const char *name; } g_ml_heroes[] = {   /* GameplayActorVariationDescriptor ids */
    { 0x477A6FE6, "KnightChampion" }, { 0x477A70EC, "SamuraiAssassin" }, { 0x477A711E, "VikingTank" }, { 0x4B0AFADC, "SamuraiChampion" },
    { 0x4B0AFBA8, "SamuraiTank" }, { 0x4B0AFBAC, "KnightTank" }, { 0x4B0AFBB0, "VikingAssassin" }, { 0x4FF42CCC, "VikingChampion" },
    { 0x50F046F2, "KnightAssassin" }, { 0x50F046F8, "KnightHybrid" }, { 0x50F046FE, "SamuraiHybrid" }, { 0x50F04704, "VikingHybrid" },
    { 0x969B4963, "KnightDLC1Centurion" }, { 0x969B496E, "SamuraiDLC1Ninja" }, { 0xB0E6098D, "KnightDLC2Gladiator" },
    { 0xB0E6099A, "VikingDLC2Highlander" }, { 0xBEBACEE7, "SamuraiDLC3Ronin" }, { 0xC103992B, "VikingDLC3Huntress" },
    { 0xD2384034, "ChineseDLC4General" }, { 0xD2384035, "ChineseDLC4Shaolin" }, { 0xD23840AD, "KnightH023Darkwarden" },
    { 0xD2384103, "ChineseDLC5Bodyguard" }, { 0xD2384104, "ChineseDLC5OldMaster" }, { 0xD238422A, "SamuraiH024Manslayer" },
    { 0xD23842F6, "VikingH025Zealot" }, { 0xD2384351, "ChineseH026Betrayer" }, { 0xD23843D3, "KnightH027Warmonger" },
    { 0xD2384513, "KnightH028Gryphon" }, { 0xD3958104, "SamuraiH029Faceless" }, { 0xD3958206, "OutlandersH030PirateQueen" },
    { 0xD3958257, "OutlandersH031Medjay" }, { 0xD3958274, "OutlandersH032Gazelle" }, { 0xD3958304, "OutlandersH033Aztec" },
    { 0xD3958425, "VikingH034Varangian" }, { 0xD395856E, "SamuraiH035Benkei" }, { 0xD3958697, "OutlandersH036Mongol" },
    { 0xD39586FD, "OutlandersH037Fencer" }, { 0xD3958769, "ChineseH038Titan" }, { 0xD39587BF, "SamuraiH039Brawler" },
};
#define ML_HEROES (int)(sizeof(g_ml_heroes) / sizeof(g_ml_heroes[0]))
#define ML_P 6
static const char *const g_ml_pieces[ML_P] = { "helm", "chest", "arms", "weapon1", "weapon2", "weapon3" };     /* item type 6, 7, 8 and 3, 4, 5 */
static uint64_t g_ml_want[sizeof(g_ml_heroes) / sizeof(g_ml_heroes[0])][ML_P];   /* look ids, 0 = the normal piece */
static volatile int g_ml_on;                     /* this PC's own switch */
/* LAN: the host's switch counts for everyone (FHU1|LOOKS|0/1 from fhu_link_periodic, every second). A player who joined with the
 * switch off still gets the hooks then: every PC builds the others' fighters from the look ids they sent (checked in the code:
 * GameplaySessionPlayer's customization), and without them it would show other heroes' pieces as their default ones. */
static volatile LONG g_ml_host = -1;             /* joined: what the host said; -1 = nothing yet (then normal looks) */
static int ml_on(void) { return g_link_role == 2 ? g_ml_host == 1 : g_ml_on; }
static int ml_own_on(void) { return g_ml_on; }
static void ml_host_says(int on) {               /* link thread */
    if (g_link_role != 2) return;
    if (InterlockedExchange(&g_ml_host, on) != on) conlog("~ link: the host has mixed looks %s", on ? "on" : "off");
}
/* 91 of the 127 hero skins are one model in one of their three pieces (the carrier), the other two are empty: alone they only made
 * the head or the body vanish (seen with a Warden with Captain Coalheart's "helmet"). Such a skin is chosen as a whole: only its
 * carrier is kept as the choice, and the pieces without a choice of their own get the skin's empty ones. */
#include "looks_whole.h"
#define ML_WHOLE (int)(sizeof(g_ml_whole) / sizeof(g_ml_whole[0]))
/* sets the game has but never offers (story characters, event bosses); those that are one model join the table above once the game's
 * data is there (ml_hidden_init: the ids of their parts are asked from the game) */
#include "looks_hidden.h"
#define ML_HIDDEN (int)(sizeof(g_ml_hidden) / sizeof(g_ml_hidden[0]))
static struct ml_whole_t g_ml_whole2[ML_HIDDEN + 640];      /* + the Breach characters' and soldiers' looks */
static int g_ml_whole2_n;
static const struct ml_whole_t *ml_whole_at(int i) { return i < ML_WHOLE ? &g_ml_whole[i] : &g_ml_whole2[i - ML_WHOLE]; }
static int ml_whole(uint64_t id, int any) {      /* the one-model skin with this carrier (any: or with this piece at all), -1 = none */
    for (int i = 0; id && i < ML_WHOLE + g_ml_whole2_n; i++)
        for (int p = 0; p < 3; p++) if (ml_whole_at(i)->part[p] == id && (any || p == ml_whole_at(i)->carrier)) return i;
    return -1;
}
static int ml_hidden(uint64_t set) { for (int i = 0; i < ML_HIDDEN; i++) if (g_ml_hidden[i].set == set) return i; return -1; }
static int apo_on(void);                         /* apollyon.c: the Warden (0) wears hers */
static uint64_t apo_part(int p);
static int apo_lo(uint8_t *lo);
static uint64_t ml_wanted(int h, int p) {        /* what hero h shows as piece p; 0 = the normal piece */
    if (g_apo_on && !mv_lan_active() && !h) return apo_part(p);
    if (!ml_on()) return 0;
    if (g_ml_want[h][p] || p > 2) return g_ml_want[h][p];
    for (int q = 0; q < 3; q++) { int w = q == p ? -1 : ml_whole(g_ml_want[h][q], 0); if (w >= 0) return ml_whole_at(w)->part[p]; }
    return 0;
}
static void ml_set(int h, int p, uint64_t id) {  /* a choice; a one-model skin takes all three pieces, whichever was asked for */
    if (p > 2) { g_ml_want[h][p] = id; return; }
    int w = ml_whole(id, 1);
    if (w >= 0) { for (int q = 0; q < 3; q++) g_ml_want[h][q] = 0; g_ml_want[h][ml_whole_at(w)->carrier] = ml_whole_at(w)->part[ml_whole_at(w)->carrier]; return; }
    if (!id) for (int q = 0; q < 3; q++) if (ml_whole(g_ml_want[h][q], 0) >= 0) g_ml_want[h][q] = 0;      /* normal again: the whole skin goes */
    g_ml_want[h][p] = id;
}
static void ml_save(int h) {
    char f[MAX_PATH], v[40];
    mod_file(f, "save\\mixed_looks.ini");
    for (int p = 0; p < ML_P; p++) {
        snprintf(v, sizeof(v), "%llu", (unsigned long long)g_ml_want[h][p]);
        WritePrivateProfileStringA(g_ml_heroes[h].name, g_ml_pieces[p], g_ml_want[h][p] ? v : NULL, f);
    }
}
static uint64_t g_ml_player = (uint64_t)-1;
static volatile LONG g_ml_applied;
typedef void (*pfn_ArmorLooks)(uint8_t *part, uint64_t *list);
static pfn_ArmorLooks orig_ArmorLooks;
typedef void *(*pfn_PartHero)(void *part);
static pfn_PartHero orig_PartHero;
static void *hook_PartHero(void *part) { (void)part; return NULL; }
/* what a model handle holds: 2 = a real model, 1 = the developers' blank mannequin (rig_template_common_medm / _medf _helm, _chest, _arms),
 * 0 = nothing. 83 pieces of the hidden sets are only the mannequin (Ragnar's set is just his head); they stay in the list, marked,
 * on purpose. Others have it for one body only: there the real one is used */
static int ml_kind(uint8_t *handle) {
    if (!handle || handle == g_game_base + ML_RVA_NOTHING) return 0;
    uint64_t id = *(uint64_t *)(handle + 0x10);
    return id == 1657083827 || id == 1657083850 || id == 1657083873 || id == 1657083897 || id == 1657083908 || id == 1657083919 ? 1 : 2;
}
static int ml_body(uint8_t *part, int body) {    /* the body a part can be shown with */
    int m = ml_kind(*(uint8_t **)(part + 0x140)), f = ml_kind(*(uint8_t **)(part + 0x148));
    return body == 1 && f > m ? 2 : body == 2 && m > f ? 1 : body;
}
static int ml_mannequin(uint8_t *part) { return ml_kind(*(uint8_t **)(part + 0x140)) < 2 && ml_kind(*(uint8_t **)(part + 0x148)) < 2; }
typedef void (*pfn_PartLoad)(uint8_t *part, uint64_t prio, int body);
typedef void (*pfn_PartUnload)(uint8_t *part, int body);
typedef void *(*pfn_PartModel)(uint8_t *part, void *out, int body);
static pfn_PartLoad orig_PartLoad;
static pfn_PartUnload orig_PartUnload;
static pfn_PartModel orig_PartModel;
static void hook_PartLoad(uint8_t *part, uint64_t prio, int body) { orig_PartLoad(part, prio, ml_body(part, body)); }
static void hook_PartUnload(uint8_t *part, int body) { orig_PartUnload(part, ml_body(part, body)); }
static void *hook_PartModel(uint8_t *part, void *out, int body) { return orig_PartModel(part, out, ml_body(part, body)); }

static int ml_hero_of(uint32_t id) { for (int i = 0; i < ML_HEROES; i++) if (g_ml_heroes[i].id == id) return i; return -1; }
static int ml_hero_named(const char *n) { for (int i = 0; i < ML_HEROES; i++) if (!_stricmp(g_ml_heroes[i].name, n)) return i; return -1; }
static int ml_hero_of_loadout(uint8_t *lo) {
    uint8_t *vh = rd_ok(lo, 0x128) ? *(uint8_t **)(lo + 0x40) : NULL;
    return rd_ok(vh, 0x18) ? ml_hero_of((uint32_t)*(uint64_t *)(vh + 0x10)) : -1;
}
static void *ml_obj(uint8_t *h) {                /* handle -> loaded object or NULL (the game traps on bit 26: checked here) */
    if (!rd_ok(h, 0x18)) return NULL;
    uint32_t f = *(uint32_t *)(h + 0xC);
    return (f >> 26 & 1) || !(f >> 28 & 1) ? NULL : *(void **)h;
}
/* the part object of a look id, only when it is loaded and really is that piece. One reference per look is kept. */
static void *ml_part(uint64_t id, int piece) {
    static struct { uint64_t id; uint8_t *h; } cache[300];
    static int n;
    uint8_t *h = NULL;
    for (int i = 0; i < n && !h; i++) if (cache[i].id == id) h = cache[i].h;
    if (!h) {
        h = ((uint8_t *(*)(void *, uint64_t, uint64_t))(g_game_base + 0x0076C654))(g_game_base + 0x03E85C60, id, 0);
        if (n < 300) { cache[n].id = id; cache[n].h = h; n++; }
    }
    uint8_t *o = ml_obj(h);
    if (piece > 2) return rd_ok(o, 0x148) && *(uint8_t **)o == g_game_base + ML_RVA_WPART_VT && *(int *)(o + 0x28) == piece ? o : NULL;
    return rd_ok(o, 0x160) && *(uint8_t **)o == g_game_base + ML_RVA_PART_VT && *(int *)(o + 0x28) == 6 + piece ? o : NULL;
}
static int ml_owner(uint8_t *lo, uint64_t *id) { /* whose loadout it is (of all players this PC knows) */
    uint8_t *mgr = *(uint8_t **)(g_game_base + 0x046BC8B8);
    uint32_t np = rd_ok(mgr, 0x60) ? *(uint32_t *)(mgr + 0x40) & 0x3FFF : 0;
    uint8_t **pl = np ? *(uint8_t ***)(mgr + 0x38) : NULL;
    for (uint32_t i = 0; i < np && rd_ok(pl, 8 * np); i++) {
        uint32_t nl = rd_ok(pl[i], 0x18) ? *(uint32_t *)(pl[i] + 0x10) & 0x3FFF : 0;
        uint8_t **ls = nl ? *(uint8_t ***)(pl[i] + 8) : NULL;
        for (uint32_t k = 0; k < nl && rd_ok(ls, 8 * nl); k++) if (ls[k] == lo) { *id = *(uint64_t *)pl[i]; return 1; }
    }
    return 0;
}
static int ml_mine(uint8_t *lo) {                /* one of the local player's loadouts (not a menu's working copy, not a LAN player's) */
    uint8_t *mgr = *(uint8_t **)(g_game_base + 0x046BC8B8);
    if (!rd_ok(mgr, 0x60)) return 0;
    uint32_t np = *(uint32_t *)(mgr + 0x40) & 0x3FFF;
    uint8_t **pl = np ? *(uint8_t ***)(mgr + 0x38) : NULL;
    for (uint32_t i = 0; i < np && rd_ok(pl, 8 * np); i++) {
        if (!rd_ok(pl[i], 0x18) || *(uint64_t *)pl[i] != g_ml_player) continue;
        uint32_t nl = *(uint32_t *)(pl[i] + 0x10) & 0x3FFF;
        uint8_t **ls = nl ? *(uint8_t ***)(pl[i] + 8) : NULL;
        if (!rd_ok(ls, 8 * nl)) continue;
        for (uint32_t k = 0; k < nl; k++) if (ls[k] == lo) return 1;
    }
    return 0;
}
static void hook_ArmorLooks(uint8_t *arm, uint64_t *list) {      /* list: { entries, uint32 count in the low 14 bits } */
    orig_ArmorLooks(arm, list);
    if (!ml_on() && !apo_on()) return;
    int wp = *(uint8_t **)arm == g_game_base + ML_RVA_WEAPON_VT;
    if (!wp && *(uint8_t **)arm != g_game_base + ML_RVA_ARMOR_VT) return;
    uint8_t *lo = arm - (wp ? 0x128 : 0xD8);
    int k = ml_hero_of_loadout(lo), p0 = wp ? 3 : 0;
    int apo = !k && apo_on() && apo_lo(lo);
    if (k < 0 || (!apo && (!(g_ml_want[k][p0] | g_ml_want[k][p0 + 1] | g_ml_want[k][p0 + 2]) || !ml_mine(lo)))) return;
    uint32_t n = (uint32_t)list[1] & 0x3FFF;
    uint64_t *e = (uint64_t *)(uintptr_t)list[0];
    for (uint32_t i = 0; i < n && i < 8 && rd_ok(e, 16 * n); i++)
        for (int p = p0; p < p0 + 3; p++) {
            if (!ml_part(e[2 * i], p)) continue;                  /* which piece this entry is */
            uint64_t was = e[2 * i], w = apo ? apo_part(p) : ml_wanted(k, p);
            if (!w || w == was) break;
            static int told;
            if (ml_part(w, p)) {
                e[2 * i] = w;
                if (InterlockedIncrement(&g_ml_applied) <= 200) conlog("~ looks: %s wears %s %llu instead of %llu", g_ml_heroes[k].name, g_ml_pieces[p], (unsigned long long)w, (unsigned long long)was);
            } else if (told++ < 20) conlog("~ looks: %s %s: look %llu is not in this game, the normal piece stays", g_ml_heroes[k].name, g_ml_pieces[p], (unsigned long long)w);
            break;
        }
}
static int or_install(void);                     /* ornaments.c */
static void or_load(void);
static int ml_install(void) {                    /* mov [rsp+0x10],rbx / mov [rsp+0x18],rbp */
    or_install();
    static const uint8_t x[] = { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18 };
    static const uint8_t h[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10 };     /* mov [rsp+8],rbx / mov [rsp+0x10],rbp */
    if (!orig_PartHero) orig_PartHero = (pfn_PartHero)install_detour_to((void **)&orig_PartHero, g_game_base + ML_RVA_PARTHERO, h, sizeof(h), (void *)hook_PartHero, "ArmorPartHero");
    static const uint8_t l[] = { 0x48, 0x89, 0x5C, 0x24, 0x08 };            /* mov [rsp+8],rbx */
    static const uint8_t u[] = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x40 };      /* push rbx / sub rsp,0x40 */
    static const uint8_t m[] = { 0x41, 0xB9, 0x01, 0x00, 0x00, 0x00 };      /* mov r9d,1 */
    static int bodies;                           /* all three or none: load and unload must agree (same bytes checked first) */
    if (!bodies && !memcmp(g_game_base + ML_RVA_LOAD, l, sizeof(l)) && !memcmp(g_game_base + ML_RVA_UNLOAD, u, sizeof(u)) && !memcmp(g_game_base + ML_RVA_MODEL, m, sizeof(m))) {
        bodies = 1;
        orig_PartUnload = (pfn_PartUnload)install_detour_to((void **)&orig_PartUnload, g_game_base + ML_RVA_UNLOAD, u, sizeof(u), (void *)hook_PartUnload, "ArmorPartUnload");
        if (orig_PartUnload) orig_PartLoad = (pfn_PartLoad)install_detour_to((void **)&orig_PartLoad, g_game_base + ML_RVA_LOAD, l, sizeof(l), (void *)hook_PartLoad, "ArmorPartLoad");
        if (orig_PartLoad) orig_PartModel = (pfn_PartModel)install_detour_to((void **)&orig_PartModel, g_game_base + ML_RVA_MODEL, m, sizeof(m), (void *)hook_PartModel, "ArmorPartModel");
    }
    if (orig_PartHero && !orig_ArmorLooks) orig_ArmorLooks = (pfn_ArmorLooks)install_detour_to((void **)&orig_ArmorLooks, g_game_base + ML_RVA_LOOKS, x, sizeof(x), (void *)hook_ArmorLooks, "ArmorLooks");
    return orig_PartHero && orig_ArmorLooks;
}
static uint64_t ml_id(uint8_t *o) { return ((uint64_t (*)(void *))(g_game_base + 0x00769948))(o); }
typedef void (*ml_set_fn)(int hero, uint64_t id, uint8_t *set, int weapon);
/* every hidden set of a hero that has a name in looks_hidden.h */
static void ml_each_hidden(uint8_t *hero, int k, ml_set_fn fn) {
    uint32_t np = *(uint32_t *)(hero + 0x68) & 0x3FFF;
    uint8_t **pk = np ? *(uint8_t ***)(hero + 0x60) : NULL;
    for (uint32_t i = 0; i < np && rd_ok(pk, 8 * np); i++) {
        uint8_t *pack = ml_obj(pk[i]);
        if (!rd_ok(pack, 0x158)) continue;
        for (int w = 0; w < 2; w++) {            /* armour sets +0x48, weapon sets +0x30 */
            uint32_t n = *(uint32_t *)(pack + (w ? 0x38 : 0x50)) & 0x3FFF;
            uint8_t **st = n ? *(uint8_t ***)(pack + (w ? 0x30 : 0x48)) : NULL;
            for (uint32_t j = 0; j < n && rd_ok(st, 8 * n); j++) {
                uint8_t *set = ml_obj(st[j]);
                if (rd_ok(set, 0x198) && *(int *)(set + 0x90) == 1 && ml_hidden(*(uint64_t *)(st[j] + 0x10)) >= 0) fn(k, *(uint64_t *)(st[j] + 0x10), set, w);
            }
        }
    }
}
static void ml_hidden_whole(int hero, uint64_t id, uint8_t *set, int weapon) {
    int h = ml_hidden(id);
    (void)hero;
    if (weapon || g_ml_hidden[h].carrier > 2 || g_ml_whole2_n >= ML_HIDDEN) return;
    struct ml_whole_t t = { g_ml_hidden[h].carrier, { 0, 0, 0 } };
    for (int p = 0; p < 3; p++) {
        uint8_t *o = *(uint8_t **)(set + 0x60 + 8 * p);
        if (!rd_ok(o, 0x160) || *(uint8_t **)o != g_game_base + ML_RVA_PART_VT || *(int *)(o + 0x28) != 6 + p) return;
        t.part[p] = ml_id(o);
    }
    if (ml_whole(t.part[t.carrier], 0) < 0) g_ml_whole2[g_ml_whole2_n++] = t;
}
static int ml_hidden_init(void) {                /* once; 0 = the heroes are not loaded yet */
    static int done;
    if (done) return 1;
    uint8_t *hs = *(uint8_t **)(g_game_base + 0x0436A660);
    uint32_t n = rd_ok(hs, 0xE8) ? *(uint32_t *)(hs + 0xE0) & 0x3FFF : 0;
    uint8_t **hh = n ? *(uint8_t ***)(hs + 0xD8) : NULL;
    if (!n || !rd_ok(hh, 8 * n)) return 0;
    for (uint32_t i = 0; i < n; i++) {
        uint8_t *hero = ml_obj(hh[i]);
        int k = rd_ok(hero, 0x80) ? ml_hero_of((uint32_t)*(uint64_t *)(hh[i] + 0x10)) : -1;
        if (k >= 0) ml_each_hidden(hero, k, ml_hidden_whole);
    }
    done = 1;
    conlog("~ looks: %d hidden sets that are one model", g_ml_whole2_n);
    return 1;
}
static void ml_load(void) {                      /* save\mixed_looks.ini */
    or_load();
    char p[MAX_PATH], v[40];
    ml_hidden_init();
    mod_file(p, "save\\mixed_looks.ini");
    for (int i = 0; i < ML_HEROES; i++) {
        int fix = 0;
        for (int k = 0; k < ML_P; k++) {
            GetPrivateProfileStringA(g_ml_heroes[i].name, g_ml_pieces[k], "", v, sizeof(v), p);
            g_ml_want[i][k] = _strtoui64(v, NULL, 10);
        }
        for (int k = 0; k < 3; k++) {            /* a one-model skin's empty piece (an older version could choose it): normal; its carrier in another place (OfflineTool): the whole skin */
            int w = ml_whole(g_ml_want[i][k], 1);
            if (w < 0 || (ml_whole_at(w)->carrier == k && ml_whole(g_ml_want[i][k], 0) >= 0)) continue;
            if (ml_whole(g_ml_want[i][k], 0) >= 0) ml_set(i, k, g_ml_want[i][k]); else g_ml_want[i][k] = 0;
            fix = 1;
        }
        if (fix) ml_save(i);
    }
}
/* ---- looks_list.txt: every hero's looks with their names, for the in-game page and OfflineTool:
 * hero|piece|look id|name|picture id|second picture id (a hero skin's: the whole figure). First line = ML_LIST_HEAD, a file
 * without it is from an older version and is made again. The hero skins come first; one that is a single model is listed under all
 * three pieces with its carrier's id and "(whole hero skin)" in its name. Read from the game once, a few heroes a second, in the menus. */
static int g_ml_list = -1;                       /* next hero to write; -1 = not running */
static FILE *g_ml_f;
static int g_ml_lines;
static int g_ml_skins, g_ml_weapons, g_ml_story;
#include "looks_list.h"
#define ML_LIST_HEAD LOOKS_LIST_VERSION "hero|piece|look id|name|picture|picture of the whole skin"
static void ml_text(uint32_t id, char *out, size_t n) {
    uint8_t *s = NULL;
    out[0] = 0;
    if (!id) return;
    ((void (*)(uint8_t **, uint32_t))(g_game_base + 0x00FACEEC))(&s, id);
    if (rd_ok(s, 0x10) && *(uint32_t *)s > 0 && *(uint32_t *)s < 200 && rd_ok(s, 0xC + *(uint32_t *)s)) {
        size_t l = *(uint32_t *)s; if (l >= n) l = n - 1;
        memcpy(out, s + 0xC, l); out[l] = 0;
        for (char *c = out; *c; c++) if (*c == '|' || *c == '\n' || *c == '\r') *c = ' ';
    }
    if (s) ((void (*)(uint8_t **, uint8_t **, void *, void *))(g_game_base + 0x002FF2CC))(&s, &s, g_game_base + 0x042BBC76, g_game_base + 0x042BBC77);
}
static uint64_t ml_pic(uint8_t *ui) {            /* UIRewardDescriptorData: RewardTexture (Data, DataReference), then the second texture */
    static const int at[4] = { 8 + 0x10, 8 + 0x18, 0x30 + 0x10, 0x30 + 0x18 };
    uint64_t pic = 0;
    for (int t = 0; t < 4 && !pic; t++) { uint8_t *ph = *(uint8_t **)(ui + at[t]); if (rd_ok(ph, 0x18)) pic = *(uint64_t *)(ph + 0x10); }
    return pic;
}
static uint64_t ml_model(uint8_t *o, int at) { uint8_t *h = *(uint8_t **)(o + at); return h && h != g_game_base + ML_RVA_NOTHING && rd_ok(h, 0x18) ? *(uint64_t *)(h + 0x10) : 0; }
/* a weapon's lines: hero|weapon|id of part 1|name|picture|0|id of part 2|id of part 3 and one for each part. skin: its name, else NULL */
static void ml_list_weapon(int k, uint8_t **o, const char *skin) {
    uint64_t id[3], pic[3];
    char nm[3][120], sn[120] = "";
    int empty = 1;
    for (int q = 0; q < 3; q++) {
        if (!rd_ok(o[q], 0x148) || *(uint8_t **)o[q] != g_game_base + ML_RVA_WPART_VT || *(int *)(o[q] + 0x28) != 3 + q) return;
        id[q] = ((uint64_t (*)(void *))(g_game_base + 0x00769948))(o[q]);
        pic[q] = ml_pic(o[q] + 0x30);
        ml_text(*(uint32_t *)(o[q] + 0x30 + 0x88), nm[q], sizeof(nm[q]));
        empty &= ml_model(o[q], 0x128) == ML_NO_MODEL;
    }
    uint8_t *set = *(uint8_t **)(o[0] + 0x20);
    if (rd_ok(set, 0x1B0)) ml_text(*(uint32_t *)(set + 0x98 + 0x88), sn, sizeof(sn));
    if (empty) { snprintf(sn, sizeof(sn), "Empty hands"); for (int q = 0; q < 3; q++) { snprintf(nm[q], sizeof(nm[q]), "Nothing"); pic[q] = 0; } }
    const char *h = g_ml_heroes[k].name;
    fprintf(g_ml_f, "%s|weapon|%llu|%s|%llu|0|%llu|%llu\n", h, (unsigned long long)id[0], skin ? skin : sn[0] ? sn : nm[0], (unsigned long long)pic[0], (unsigned long long)id[1], (unsigned long long)id[2]);
    for (int q = 0; q < 3; q++) { fprintf(g_ml_f, "%s|%s|%llu|%s|%llu|0\n", h, g_ml_pieces[3 + q], (unsigned long long)id[q], skin ? skin : nm[q][0] ? nm[q] : sn, (unsigned long long)pic[q]); g_ml_lines++; }
    g_ml_weapons++;
}
/* a hero's weapons, and what the game calls the three parts (hero|slots|name|name|name) */
static void ml_list_weapons(uint8_t *hero, int k) {
    uint8_t *ws = *(uint8_t **)(hero + 0x78);
    char t[3][80] = { "", "", "" };
    for (int q = 0; q < 3 && rd_ok(ws, 0xC0); q++) { uint8_t *d = ml_obj(*(uint8_t **)(ws + 0x78 + 8 * q)); if (rd_ok(d, 0x140)) ml_text(*(uint32_t *)(d + 0xD8), t[q], sizeof(t[q])); }
    fprintf(g_ml_f, "%s|slots|%s|%s|%s|\n", g_ml_heroes[k].name, t[0], t[1], t[2]);
    uint32_t np = *(uint32_t *)(hero + 0x68) & 0x3FFF;
    uint8_t **pk = np ? *(uint8_t ***)(hero + 0x60) : NULL;
    for (uint32_t i = 0; i < np && rd_ok(pk, 8 * np); i++) {
        uint8_t *pack = ml_obj(pk[i]);
        if (!rd_ok(pack, 0x158)) continue;
        uint32_t n = *(uint32_t *)(pack + 0x38) & 0x3FFF;
        uint8_t **st = n ? *(uint8_t ***)(pack + 0x30) : NULL;
        for (uint32_t j = 0; j < n && rd_ok(st, 8 * n); j++) {
            uint8_t *set = ml_obj(st[j]);
            if (rd_ok(set, 0x1B0) && *(int *)(set + 0x90) != 1) ml_list_weapon(k, (uint8_t **)(set + 0x60), NULL);      /* 1: hidden (the skins' weapons, listed with them) */
        }
    }
}
/* the hero skins (GameplayActorCostumeDescriptor, 127): each brings its own loadout (+0x68) with three armour parts of the normal
 * kind. 29 have a name; the others are the April Fools outfits of 2022 (two a hero: defenders, then attackers) and 2024. */
#define ML_COSTUME_SIZE 0x8C8
static void ml_list_skins(uint8_t *hero, int k) {
    uint32_t np = *(uint32_t *)(hero + 0x68) & 0x3FFF;
    uint8_t **pk = np ? *(uint8_t ***)(hero + 0x60) : NULL;
    uint64_t fools22 = 0;                        /* the hero's first 2022 outfit: the lower id is the defenders' */
    for (int pass = 0; pass < 3; pass++)         /* 1 the skins with a name, 2 the April Fools outfits */
        for (uint32_t i = 0; i < np && rd_ok(pk, 8 * np); i++) {
            uint8_t *pack = ml_obj(pk[i]);
            if (!rd_ok(pack, 0x158)) continue;
            uint32_t n = *(uint32_t *)(pack + 0x128) & 0x3FFF;
            uint8_t **sk = n ? *(uint8_t ***)(pack + 0x120) : NULL;
            for (uint32_t j = 0; j < n && rd_ok(sk, 8 * n); j++) {
                uint8_t *c = ml_obj(sk[j]), *arm = c + 0x68 + 0xD8;
                if (!rd_ok(c, ML_COSTUME_SIZE) || *(uint8_t **)arm != g_game_base + ML_RVA_ARMOR_VT) continue;
                uint64_t id = *(uint64_t *)(sk[j] + 0x10), whole = ml_pic(c + 0x790);
                int f22 = id >> 24 == 0x295;
                if (!pass) { if (f22 && (!fools22 || id < fools22)) fools22 = id; continue; }
                char nm[120], t[160];
                ml_text(*(uint32_t *)(c + 0x790 + 0x88), nm, sizeof(nm));
                if ((pass == 1) != (nm[0] != 0)) continue;
                uint32_t m = *(uint32_t *)(arm + 0x28) & 0x3FFF;
                uint8_t **ph = m ? *(uint8_t ***)(arm + 0x20) : NULL;
                if (!rd_ok(ph, 8 * m)) continue;
                int whole_i = -1;
                for (uint32_t q = 0; q < m && q < 8; q++) if (rd_ok(ph[q], 0x18)) { int w = ml_whole(*(uint64_t *)(ph[q] + 0x10), 1); if (w >= 0) whole_i = w; }
                const char *kind = whole_i >= 0 ? "whole hero skin" : "hero skin";
                if (nm[0]) snprintf(t, sizeof(t), "%s (%s)", nm, kind);
                else if (f22) snprintf(t, sizeof(t), "April Fools 2022, %s (%s)", id == fools22 ? "defenders" : "attackers", kind);
                else if (id >> 24 == 0x2DD) snprintf(t, sizeof(t), "April Fools 2024 (%s)", kind);
                else snprintf(t, sizeof(t), "Hero skin %llu (%s)", (unsigned long long)id, kind);
                if (pass && (*(uint32_t *)(c + 0x60) & 2)) {       /* HasWeaponOverride: the skin's own weapon */
                    uint8_t *wa = c + 0x68 + 0x128, *wo[3] = { NULL };
                    uint32_t wn = *(uint32_t *)(wa + 0x28) & 0x3FFF;
                    uint8_t **wh = wn ? *(uint8_t ***)(wa + 0x20) : NULL;
                    for (uint32_t q = 0; q < wn && q < 8 && rd_ok(wh, 8 * wn); q++) {
                        uint8_t *o = ml_obj(wh[q]);
                        int ty = rd_ok(o, 0x148) && *(uint8_t **)o == g_game_base + ML_RVA_WPART_VT ? *(int *)(o + 0x28) : 0;
                        if (ty >= 3 && ty <= 5) wo[ty - 3] = o;
                    }
                    char wt[160];
                    snprintf(wt, sizeof(wt), "%s (hero skin)", nm[0] ? nm : "Hero skin");
                    ml_list_weapon(k, wo, wt);
                }
                for (uint32_t q = 0; q < m && q < 8; q++) {
                    uint8_t *o = ml_obj(ph[q]);
                    int p = rd_ok(o, 0x160) && *(uint8_t **)o == g_game_base + ML_RVA_PART_VT ? *(int *)(o + 0x28) - 6 : -1;
                    if (p < 0 || p > 2) continue;
                    fprintf(g_ml_f, "%s|%s|%llu|%s|%llu|%llu\n", g_ml_heroes[k].name, g_ml_pieces[p], (unsigned long long)(whole_i >= 0 ? ml_whole_at(whole_i)->part[ml_whole_at(whole_i)->carrier] : *(uint64_t *)(ph[q] + 0x10)), t,
                            (unsigned long long)(whole_i >= 0 ? 0 : ml_pic(o + 0x48)), (unsigned long long)whole);
                    g_ml_lines++; g_ml_skins++;
                }
            }
        }
}
static void ml_list_hidden(int k, uint64_t id, uint8_t *set, int weapon) {
    const char *nm = g_ml_hidden[ml_hidden(id)].name, *h = g_ml_heroes[k].name;
    if (weapon) { ml_list_weapon(k, (uint8_t **)(set + 0x60), nm); return; }
    uint8_t *o[3];
    int w = -1;
    for (int p = 0; p < 3; p++) {
        o[p] = *(uint8_t **)(set + 0x60 + 8 * p);
        if (!rd_ok(o[p], 0x160) || *(uint8_t **)o[p] != g_game_base + ML_RVA_PART_VT || *(int *)(o[p] + 0x28) != 6 + p) o[p] = NULL;      /* some have only a helmet */
        else if (w < 0) w = ml_whole(ml_id(o[p]), 1);
    }
    const struct ml_whole_t *t = w < 0 ? NULL : ml_whole_at(w);
    for (int p = 0; p < 3; p++) {
        if (!o[p]) continue;
        uint8_t *po = t && o[t->carrier] ? o[t->carrier] : o[p];
        fprintf(g_ml_f, "%s|%s|%llu|%s%s|%llu|0\n", h, g_ml_pieces[p], (unsigned long long)(t ? t->part[t->carrier] : ml_id(o[p])), nm, !t && ml_mannequin(o[p]) ? " - mannequin" : "", (unsigned long long)ml_pic(po + 0x48));
        g_ml_lines++;
    }
    g_ml_story++;
}
/* Apollyon (2026-12-18): her story item pack Hero_Knight_Apollyon_default is in no hero's list. It has five armour sets and two
 * swords (research/findings/other_characters.md). While mixed looks is on it is loaded (fh_loadset's loader, one reference kept), so
 * its parts work like any other look; the list shows them at the end of Warmonger's looks (the game's own
 * Apollyon-styled sets are Warmonger's) */
#define ML_APO_PACK 0x7AB7477BULL
#define ML_PIC_APOLLYON 0x16A1C762BULL   /* UI_Char_Adventure_FApollyon (her Arcade portrait) */
static const struct { uint64_t set; const char *name; } g_ml_apo[] = {
    { 0x7AB7477D, "Apollyon (story)" }, { 0xBA9C3F3F, "Apollyon, no cape (story)" }, { 0xD238452A, "Apollyon, faker set (story)" },
    { 0xD2384534, "Apollyon, gold bobblehead" }, { 0xD2384538, "Apollyon, black bobblehead" },
    { 0x7AB7477C, "Apollyon's sword (story)" }, { 0x9A96AA7D, "Apollyon's sword, beta (story)" },
};
static uint8_t *g_ml_apo_pack;
static int g_ml_apo_state;                       /* 0 not asked yet, 1 loading, 2 loaded, 3 failed */
static ULONGLONG g_ml_apo_at;
static void ml_apo_tick(void) {                  /* main thread */
    if (!g_ml_apo_at) g_ml_apo_at = GetTickCount64();
    if (g_ml_apo_state == 0) {
        if (dl_load(ML_APO_PACK)) g_ml_apo_state = 1;
        else if (GetTickCount64() - g_ml_apo_at > 90000) { g_ml_apo_state = 3; conlog("~ looks: Apollyon's pack could not be requested"); }
    } else if (g_ml_apo_state == 1) {
        for (int i = 0; i < g_dl_n; i++) {
            if (g_dl[i].id != ML_APO_PACK) continue;
            if (g_dl[i].state == 1 && rd_ok(g_dl[i].obj, 0x158)) { g_ml_apo_pack = g_dl[i].obj; g_ml_apo_state = 2; conlog("~ looks: Apollyon's pack loaded"); }
            else if (g_dl[i].state == 2) g_ml_apo_state = 3;
        }
        if (g_ml_apo_state == 1 && GetTickCount64() - g_ml_apo_at > 90000) g_ml_apo_state = 3;
        if (g_ml_apo_state == 3) conlog("~ looks: Apollyon's pack could not be loaded");
    }
}
static void ml_list_apo(int k) {
    uint8_t *pack = g_ml_apo_pack;
    if (!rd_ok(pack, 0x158)) return;
    for (int w = 0; w < 2; w++) {
        uint32_t n = *(uint32_t *)(pack + (w ? 0x38 : 0x50)) & 0x3FFF;
        uint8_t **st = n ? *(uint8_t ***)(pack + (w ? 0x30 : 0x48)) : NULL;
        for (uint32_t j = 0; j < n && rd_ok(st, 8 * n); j++) {
            uint8_t *set = ml_obj(st[j]);
            const char *nm = NULL;
            for (int a = 0; a < (int)(sizeof(g_ml_apo) / sizeof(g_ml_apo[0])); a++) if (g_ml_apo[a].set == *(uint64_t *)(st[j] + 0x10)) nm = g_ml_apo[a].name;
            if (!nm || !rd_ok(set, 0x198)) continue;
            if (w) { ml_list_weapon(k, (uint8_t **)(set + 0x60), nm); continue; }
            for (int p = 0; p < 3; p++) {
                uint8_t *o = *(uint8_t **)(set + 0x60 + 8 * p);
                if (!rd_ok(o, 0x160) || *(uint8_t **)o != g_game_base + ML_RVA_PART_VT || *(int *)(o + 0x28) != 6 + p) continue;
                uint64_t sid = *(uint64_t *)(st[j] + 0x10), pic = ml_pic(o + 0x48);
                if (!pic && (sid == 0x7AB7477D || sid == 0xBA9C3F3F)) pic = ML_PIC_APOLLYON;   /* her Arcade portrait (the story set and the one without cape) */
                fprintf(g_ml_f, "%s|%s|%llu|%s%s|%llu|0\n", g_ml_heroes[k].name, g_ml_pieces[p], (unsigned long long)ml_id(o), nm, ml_mannequin(o) ? " - mannequin" : "", (unsigned long long)pic);
                g_ml_lines++;
            }
            g_ml_story++;
        }
    }
}
/* Breach characters (2026-12-18: look like the guardian, a captain, the commander). They wear no armour parts:
 * each look is ONE whole-body model, an accessory (GameplayActorAccessoryDescriptor, item type 10, the model handle at +0x68) of
 * their item packs (Guardian_ / Captain_ / King_ / Sergeant_..., gamedatapc files, loaded here like Apollyon's pack). All use the
 * male hero body (medm); the soldiers (smlu, a smaller body) are left out. A look gets an armour part made for it: a copy of a
 * one-model hero skin's chest (the carrier) with this model for both bodies, registered under its own id (0x3F00000000 + the
 * accessory id, the same on every PC) with the game's handle function; the skin's empty helmet and arms go with it (a whole look). */
static const uint64_t g_ml_npc_packs[] = {
    0x76BACE15, 0x42BA48F4, 0x42C8D865, 0x44BFF285, 0xD23842DF, 0xD23842E0, 0xD23842E1,                 /* captains (+ WIP) */
    0x48337784, 0x48E09A0D, 0x48E09A13, 0x48E09A10,                                                     /* sergeants */
    0xD2FEEAF6, 0xD23843CF, 0xD2FEEAF7, 0xD2FEEAF8, 0xD2FEEAF9, 0xD2384326, 0xD23842D9, 0xD23842DA, 0xD23842DB, 0xD2384476, 0xD3958202, /* guardians */
    0xD2384184, 0xD2384189, 0xD238418C, 0xD238418D, 0xD23842E5, 0xD23842E6, 0xD23842E7, 0xD3388523, 0xD3388524, 0xD3388525, /* commanders */
};
/* soldiers (12-18; smlu = a smaller body than the heroes', shown as it comes): footmen, pikemen, archers of every
 * season, made by research/generators/looks_soldiers.py */
#include "looks_soldiers.h"
#define ML_NPC_PACKS (int)(sizeof(g_ml_npc_packs) / sizeof(g_ml_npc_packs[0]))
#define ML_SOLDIER_PACKS (int)(sizeof(g_ml_soldier_packs) / sizeof(g_ml_soldier_packs[0]))
static uint64_t ml_npc_pack(int k) { return k < ML_NPC_PACKS ? g_ml_npc_packs[k] : g_ml_soldier_packs[k - ML_NPC_PACKS]; }
#define ML_NPC_ALL (ML_NPC_PACKS + ML_SOLDIER_PACKS)
/* pic: the game's Arcade portrait of that character (UI_Char_Adventure_..., 560 x 820, checked in the preview 12-18); 0 = the game
 * has none (the general / wu lin / Ezio-event guardians, captains, sergeants: no picture) */
#define ML_PIC_GUARD_K 0x1B7D26882ULL
#define ML_PIC_KING_K  0x1B7D2688BULL
#define ML_PIC_GUARD_S 0x1B7D26894ULL
#define ML_PIC_KING_S  0x1B7D2689DULL
#define ML_PIC_GUARD_V 0x1B7D268A6ULL
#define ML_PIC_KING_V  0x1B7D268AFULL
#define ML_PIC_EZIO    0x1A92DA2BDULL
#define ML_PIC_CESARE  0x1A92DA2B4ULL
static const struct { uint32_t acc; const char *name; uint64_t pic; } g_ml_npc_names[] = {
    { 0xD2FEEAFA, "Guardian", 0 }, { 0xD2E7332A, "Guardian, knight", ML_PIC_GUARD_K }, { 0xD2FEEB02, "Guardian, viking", ML_PIC_GUARD_V },
    { 0xD2FEEAFF, "Guardian, samurai", ML_PIC_GUARD_S }, { 0xD23843D2, "Guardian, wu lin", 0 }, { 0xD2384477, "Guardian, wu lin (castle escape)", 0 },
    { 0xD2384327, "Guardian (Ezio event)", 0 }, { 0xD23842F1, "Guardian, knight (Ezio event)", 0 }, { 0xD23842F2, "Guardian, samurai (Ezio event)", 0 },
    { 0xD23842F3, "Guardian, viking (Ezio event)", 0 },
    { 0xD2384185, "Commander", 0 }, { 0xD238418A, "Commander, knight", ML_PIC_KING_K }, { 0xD238418E, "Commander, samurai", ML_PIC_KING_S },
    { 0xD238418F, "Commander, viking", ML_PIC_KING_V },
    { 0xD238431D, "Commander, knight (Ezio)", ML_PIC_EZIO }, { 0xD238431E, "Commander, samurai (Ezio)", ML_PIC_EZIO }, { 0xD238431F, "Commander, viking (Ezio)", ML_PIC_EZIO },
    { 0xD2FD2B66, "Commander, knight (Cesare)", ML_PIC_CESARE }, { 0xD2FD2B68, "Commander, samurai (Cesare)", ML_PIC_CESARE }, { 0xD2FD2B69, "Commander, viking (Cesare)", ML_PIC_CESARE },
    { 0x76BACE16, "Captain", 0 }, { 0x588FC4DE, "Captain, knight (Lancelot)", 0 }, { 0x588FC4E1, "Captain, samurai (Ranma)", 0 }, { 0x588FC4E4, "Captain, viking (Gorm)", 0 },
    { 0xD39580E0, "Captain, knight (Warmonger event)", 0 }, { 0xD39580E2, "Captain, samurai (Warmonger event)", 0 }, { 0xD39580E3, "Captain, viking (Warmonger event)", 0 },
    { 0x588FC4E8, "Sergeant, knight", 0 }, { 0x588FC4EC, "Sergeant, samurai (Ryoga)", 0 },
};
#define ML_NPC_MAX 600
#define ML_NPC_ID(acc) (0x3F00000000ULL + (acc))   /* (real ids are below 2^35) */
static struct { uint64_t id; char name[80]; uint8_t *part; int soldier; uint64_t pic; } g_ml_npc[ML_NPC_MAX];
static int g_ml_npc_n;
static int g_ml_npc_state;                       /* 0 not asked yet, 1 loading, 2 done (made what could be made) */
static int g_ml_npc_asked;
static ULONGLONG g_ml_npc_at;
static int ml_npc_of(uint64_t id) { for (int i = 0; i < g_ml_npc_n; i++) if (g_ml_npc[i].id == id) return i; return -1; }
/* the model of a look: a chest that is a one-model hero skin (the carrier), with its empty helmet and arms */
static const struct ml_whole_t *ml_npc_template(uint8_t **chest) {
    for (int i = 0; i < ML_WHOLE; i++) {
        const struct ml_whole_t *t = &g_ml_whole[i];
        uint8_t *c = t->carrier == 1 ? ml_part(t->part[1], 1) : NULL, *h = c ? ml_part(t->part[0], 0) : NULL, *a = h ? ml_part(t->part[2], 2) : NULL;
        if (a && ml_kind(*(uint8_t **)(h + 0x140)) == 0 && ml_kind(*(uint8_t **)(a + 0x140)) == 0) { *chest = c; return t; }
    }
    return NULL;
}
static void ml_npc_make(void) {                  /* main thread, once the packs are loaded */
    uint8_t *chest = NULL;
    const struct ml_whole_t *t = ml_npc_template(&chest);
    if (!t) { conlog("~ looks: Breach characters: no hero skin to make their pieces from"); return; }
    for (int k = 0; k < ML_NPC_ALL; k++) {
        uint8_t *pack = NULL;
        for (int i = 0; i < g_dl_n; i++) if (g_dl[i].id == ml_npc_pack(k) && g_dl[i].state == 1) pack = g_dl[i].obj;
        if (!rd_ok(pack, 0x158)) continue;
        uint32_t n = *(uint32_t *)(pack + 0xE0) & 0x3FFF;
        uint8_t **ac = n ? *(uint8_t ***)(pack + 0xD8) : NULL;
        for (uint32_t j = 0; j < n && rd_ok(ac, 8 * n) && g_ml_npc_n < ML_NPC_MAX; j++) {
            uint64_t aid = rd_ok(ac[j], 0x18) ? *(uint64_t *)(ac[j] + 0x10) : 0;
            uint8_t *a = ml_obj(ac[j]);
            const char *nm = NULL;
            int soldier = 0;
            uint64_t pic = 0;
            for (int q = 0; q < (int)(sizeof(g_ml_npc_names) / sizeof(g_ml_npc_names[0])); q++) if (g_ml_npc_names[q].acc == aid) { nm = g_ml_npc_names[q].name; pic = g_ml_npc_names[q].pic; }
            for (int q = 0; !nm && q < (int)(sizeof(g_ml_soldier_names) / sizeof(g_ml_soldier_names[0])); q++) if (g_ml_soldier_names[q].acc == aid) { nm = g_ml_soldier_names[q].name; soldier = 1; }
            if (!nm || !rd_ok(a, 0x80) || *(int *)(a + 0x60) != 10 || ml_npc_of(ML_NPC_ID(aid)) >= 0) continue;
            uint8_t *model = *(uint8_t **)(a + 0x68);
            if (!rd_ok(model, 0x18) || model == g_game_base + ML_RVA_NOTHING) continue;
            uint8_t *part = VirtualAlloc(NULL, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!part) return;
            memcpy(part, chest, 0x160);
            *(uint8_t **)(part + 0x140) = model; *(uint8_t **)(part + 0x148) = model;
            *(uint32_t *)(part + 0x10) &= 0x1E000000;   /* the copy's own handle index: none yet (FUN_14076c30c finds a handle by it; with the chest's it got the chest's) */
            uint64_t id = ML_NPC_ID(aid);
            /* the game finds a loaded object by id in its object registry (DAT_1442bb870, FUN_14076b1bc), then its handle by the
             * object's index: so the copy goes in there first (FUN_14076b5a4, what every object's constructor does; 0x79f4bf7a =
             * GameplayActorArmorPartDescriptor), then gets its handle. Without it a look was "not in this game" (12-18, seen with a Raider) */
            ((void (*)(void *, void *, uint64_t, uint32_t, char))(g_game_base + 0x0076B5A4))(*(void **)(g_game_base + 0x042BB870), part, id, 0x79F4BF7A, 0);
            uint8_t *h = ((uint8_t *(*)(void *, uint64_t, void *))(g_game_base + 0x0076C7DC))(g_game_base + 0x03E85C60, id, part);   /* find or make the handle (FUN_14076c3e8), +1: kept for good */
            if (!rd_ok(h, 0x18) || ml_obj(h) != part) {
                conlog("~ looks: Breach characters: %s could not be registered (handle %p: object %p, flags %08x, id %llx)", nm, (void *)h, rd_ok(h, 0x18) ? *(void **)h : NULL,
                       rd_ok(h, 0x18) ? *(uint32_t *)(h + 0xC) : 0, rd_ok(h, 0x18) ? (unsigned long long)*(uint64_t *)(h + 0x10) : 0ULL);
                continue;                            /* (the part is not freed: the handle may point to it) */
            }
            g_ml_npc[g_ml_npc_n].id = id; g_ml_npc[g_ml_npc_n].part = part; g_ml_npc[g_ml_npc_n].soldier = soldier; g_ml_npc[g_ml_npc_n].pic = pic;
            snprintf(g_ml_npc[g_ml_npc_n].name, sizeof(g_ml_npc[0].name), "%s", nm);
            g_ml_npc_n++;
            if (g_ml_whole2_n < (int)(sizeof(g_ml_whole2) / sizeof(g_ml_whole2[0]))) {
                struct ml_whole_t w = { 1, { t->part[0], id, t->part[2] } };
                g_ml_whole2[g_ml_whole2_n++] = w;
            }
        }
    }
    int ns = 0;
    for (int i = 0; i < g_ml_npc_n; i++) ns += g_ml_npc[i].soldier;
    conlog("~ looks: Breach characters: %d looks, soldiers: %d looks", g_ml_npc_n - ns, ns);
}
/* The soldiers' weapons (2027-01-01). They hold accessories, heroes hold weapons of three parts, each with a model for the right (+0x128) and for the left hand (+0x130). So each soldier's weapon gets
 * parts of its own: a copy of a hero's part with the soldier's models, under ids of its own like the looks above, one for each of the three places (any of them can be chosen alone). As a whole weapon it
 * is the first part, and the other two are empty. */
#include "looks_weapons.h"
#define ML_SW_N (int)(sizeof(g_ml_soldier_weapons) / sizeof(g_ml_soldier_weapons[0]))
#define ML_SW_ID(q, key) (0x5000000000ULL + ((uint64_t)(q) << 36) + (key))      /* q: the place, 0-2 */
#define ML_SW_IS(id) ((id) >> 36 >= 5 && (id) >> 36 <= 7)
static uint8_t g_ml_sw_here[sizeof(g_ml_soldier_weapons) / sizeof(g_ml_soldier_weapons[0])];
static uint64_t ml_sw_key(int i) { return g_ml_soldier_weapons[i].right ? g_ml_soldier_weapons[i].right : g_ml_soldier_weapons[i].left; }
/* the three parts of some hero's weapon, to copy */
static int ml_sw_templates(uint8_t **t) {
    uint8_t *hs = *(uint8_t **)(g_game_base + 0x0436A660);
    uint32_t n = rd_ok(hs, 0xE8) ? *(uint32_t *)(hs + 0xE0) & 0x3FFF : 0;
    uint8_t **hh = n ? *(uint8_t ***)(hs + 0xD8) : NULL;
    for (uint32_t i = 0; i < n && rd_ok(hh, 8 * n); i++) {
        uint8_t *hero = ml_obj(hh[i]);
        uint32_t np = rd_ok(hero, 0x80) ? *(uint32_t *)(hero + 0x68) & 0x3FFF : 0;
        uint8_t **pk = np ? *(uint8_t ***)(hero + 0x60) : NULL;
        for (uint32_t j = 0; j < np && rd_ok(pk, 8 * np); j++) {
            uint8_t *pack = ml_obj(pk[j]);
            uint32_t ns = rd_ok(pack, 0x158) ? *(uint32_t *)(pack + 0x38) & 0x3FFF : 0;
            uint8_t **st = ns ? *(uint8_t ***)(pack + 0x30) : NULL;
            for (uint32_t k = 0; k < ns && rd_ok(st, 8 * ns); k++) {
                uint8_t *set = ml_obj(st[k]); int ok = rd_ok(set, 0x1B0);
                for (int q = 0; q < 3 && ok; q++) { t[q] = *(uint8_t **)(set + 0x60 + 8 * q); ok = rd_ok(t[q], 0x148) && *(uint8_t **)t[q] == g_game_base + ML_RVA_WPART_VT && *(int *)(t[q] + 0x28) == 3 + q; }
                if (ok) return 1;
            }
        }
    }
    return 0;
}
static uint8_t *ml_sw_part(uint8_t *like, uint64_t id, uint8_t *right, uint8_t *left) {
    uint8_t *part = VirtualAlloc(NULL, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!part) return NULL;
    memcpy(part, like, 0x148);
    *(uint8_t **)(part + 0x128) = right; *(uint8_t **)(part + 0x130) = left;
    *(uint32_t *)(part + 0x10) &= 0x1E000000;      /* (as in ml_npc_make) */
    ((void (*)(void *, void *, uint64_t, uint32_t, char))(g_game_base + 0x0076B5A4))(*(void **)(g_game_base + 0x042BB870), part, id, 0xBC22C76F, 0);      /* GameplayActorWeaponPartDescriptor */
    uint8_t *h = ((uint8_t *(*)(void *, uint64_t, void *))(g_game_base + 0x0076C7DC))(g_game_base + 0x03E85C60, id, part);
    return rd_ok(h, 0x18) && ml_obj(h) == part ? part : NULL;
}
static uint8_t *ml_sw_model(uint64_t acc) {        /* the model (handle) of a soldier's weapon; NULL = not in this game */
    uint8_t *a = acc ? ml_obj(((uint8_t *(*)(void *, uint64_t, uint64_t))(g_game_base + 0x0076C654))(g_game_base + 0x03E85C60, acc, 0)) : NULL, *m = rd_ok(a, 0x80) ? *(uint8_t **)(a + 0x68) : NULL;
    return rd_ok(m, 0x18) && m != g_game_base + ML_RVA_NOTHING ? m : NULL;
}
static void ml_sw_make(void) {                     /* main thread, once the packs are loaded */
    uint8_t *t[3], *none = ((uint8_t *(*)(void *, uint64_t, uint64_t))(g_game_base + 0x0076C654))(g_game_base + 0x03E85C60, ML_NO_MODEL, 0);
    int n = 0;
    if (!ml_sw_templates(t) || !rd_ok(none, 0x18)) { conlog("~ looks: soldiers' weapons: no hero's weapon to make them from"); return; }
    if (!ml_sw_part(t[1], ML_SW_ID(1, ML_NO_MODEL), none, none) || !ml_sw_part(t[2], ML_SW_ID(2, ML_NO_MODEL), none, none)) { conlog("! looks: soldiers' weapons: the parts could not be registered"); return; }
    for (int i = 0; i < ML_SW_N; i++) {
        uint8_t *r = ml_sw_model(g_ml_soldier_weapons[i].right), *l = ml_sw_model(g_ml_soldier_weapons[i].left);
        int ok = r || l;
        for (int q = 0; q < 3 && ok; q++) ok = ml_sw_part(t[q], ML_SW_ID(q, ml_sw_key(i)), r ? r : none, l ? l : none) != NULL;
        g_ml_sw_here[i] = (uint8_t)ok; n += ok;
    }
    conlog("~ looks: soldiers' weapons: %d of %d", n, ML_SW_N);
}
static void ml_list_sw(void) {
    for (int i = 0; i < ML_SW_N; i++) {
        if (!g_ml_sw_here[i]) continue;
        uint64_t k = ml_sw_key(i);
        fprintf(g_ml_f, "Soldiers|weapon|%llu|%s|0|0|%llu|%llu\n", (unsigned long long)ML_SW_ID(0, k), g_ml_soldier_weapons[i].name, (unsigned long long)ML_SW_ID(1, ML_NO_MODEL), (unsigned long long)ML_SW_ID(2, ML_NO_MODEL));
        for (int q = 0; q < 3; q++) fprintf(g_ml_f, "Soldiers|%s|%llu|%s|0|0\n", g_ml_pieces[3 + q], (unsigned long long)ML_SW_ID(q, k), g_ml_soldier_weapons[i].name);
        g_ml_lines += 3; g_ml_weapons++;
    }
}
static void ml_npc_tick(void) {                  /* main thread */
    if (g_ml_npc_state == 2) return;
    if (!g_ml_npc_at) g_ml_npc_at = GetTickCount64();
    while (g_ml_npc_asked < ML_NPC_ALL && dl_load(ml_npc_pack(g_ml_npc_asked))) g_ml_npc_asked++;
    int waiting = g_ml_npc_asked < ML_NPC_ALL;
    for (int k = 0; k < g_ml_npc_asked && !waiting; k++)
        for (int i = 0; i < g_dl_n; i++) if (g_dl[i].id == ml_npc_pack(k) && g_dl[i].state == 0) waiting = 1;
    if (waiting && GetTickCount64() - g_ml_npc_at < 90000) return;
    g_ml_npc_state = 2;
    ml_npc_make();
    ml_sw_make();
}
static void ml_list_npc(void) {
    for (int i = 0; i < g_ml_npc_n; i++) {
        for (int p = 0; p < 3; p++) fprintf(g_ml_f, "%s|%s|%llu|%s (whole hero skin)|%llu|0\n", g_ml_npc[i].soldier ? "Soldiers" : "Breach characters", g_ml_pieces[p], (unsigned long long)g_ml_npc[i].id, g_ml_npc[i].name, (unsigned long long)g_ml_npc[i].pic);
        g_ml_lines += 3; g_ml_skins++;
    }
}
static void ml_list_hero(uint8_t *hh) {
    uint8_t *hero = ml_obj(hh);
    int k = hero ? ml_hero_of((uint32_t)*(uint64_t *)(hh + 0x10)) : -1;
    if (k < 0) return;
    ml_list_skins(hero, k);
    ml_each_hidden(hero, k, ml_list_hidden);
    ml_list_weapons(hero, k);
    uint64_t list[4] = { 0 };
    ((void (*)(void *, int))(g_game_base + 0x01136DCC))(list, 0);
    ((void (*)(void *, void *, int))(g_game_base + 0x0122BA14))(hero, list, 0);
    uint32_t cnt = (uint32_t)list[1] & 0x3FFF;
    uint8_t **ents = (uint8_t **)(uintptr_t)list[0];
    for (uint32_t i = 0; i < cnt && rd_ok(ents, 8 * cnt); i++) {
        uint8_t *set = ents[i];
        if (!rd_ok(set, 0x198) || *(int *)(set + 0x90) == 1) continue;      /* 1: the game's own list skips it too */
        char sn[120], pn[120];
        ml_text(*(uint32_t *)(set + 0x98 + 0x88), sn, sizeof(sn));
        for (int p = 0; p < 3; p++) {
            uint8_t *o = *(uint8_t **)(set + 0x60 + 8 * p);
            if (!rd_ok(o, 0x160) || *(uint8_t **)o != g_game_base + ML_RVA_PART_VT || *(int *)(o + 0x28) != 6 + p) continue;
            uint64_t id = ((uint64_t (*)(void *))(g_game_base + 0x00769948))(o), pic = ml_pic(o + 0x48);
            ml_text(*(uint32_t *)(o + 0x48 + 0x88), pn, sizeof(pn));
            fprintf(g_ml_f, "%s|%s|%llu|%s|%llu\n", g_ml_heroes[k].name, g_ml_pieces[p], (unsigned long long)id, pn[0] ? pn : sn, (unsigned long long)pic);
            g_ml_lines++;
        }
    }
    ((void (*)(void *))(g_game_base + 0x002F6FA4))(list);
}
static void ml_list_start(void) {
    char p[MAX_PATH];
    if (g_ml_list >= 0) return;
    mod_file(p, "looks_list.tmp");
    g_ml_f = fopen(p, "wb");
    if (!g_ml_f) { conlog("~ looks: looks_list.tmp cannot be written"); return; }
    g_ml_list = 0; g_ml_lines = g_ml_skins = g_ml_weapons = g_ml_story = 0;
    fprintf(g_ml_f, "%s\n", ML_LIST_HEAD);
}
static void ml_list_tick(void) {
    uint8_t *hs = *(uint8_t **)(g_game_base + 0x0436A660);
    uint32_t n = rd_ok(hs, 0xE8) ? *(uint32_t *)(hs + 0xE0) & 0x3FFF : 0;
    uint8_t **hh = n ? *(uint8_t ***)(hs + 0xD8) : NULL;
    if (!n || !rd_ok(hh, 8 * n) || !ml_hidden_init()) return;               /* not loaded yet: later */
    for (int i = 0; i < 8 && g_ml_list < (int)n; i++) {
        int k = rd_ok(hh[g_ml_list], 0x18) ? ml_hero_of((uint32_t)*(uint64_t *)(hh[g_ml_list] + 0x10)) : -1;
        int apo = k >= 0 && !strcmp(g_ml_heroes[k].name, "KnightH027Warmonger");
        if (apo && g_ml_apo_state < 2) return;   /* Apollyon's pack: still loading (it fails after 90 s at most) */
        ml_list_hero(hh[g_ml_list++]);
        if (apo) ml_list_apo(k);                 /* at the end of Warmonger's looks */
    }
    if (g_ml_list < (int)n) return;
    if (g_ml_npc_state < 2) return;             /* the Breach characters: still loading (90 s at most) */
    ml_list_npc();
    ml_list_sw();
    char a[MAX_PATH], b[MAX_PATH];
    fclose(g_ml_f); g_ml_f = NULL; g_ml_list = -1;
    mod_file(a, "looks_list.tmp"); mod_file(b, "looks_list.txt");
    if (g_ml_lines > 1000) MoveFileExA(a, b, MOVEFILE_REPLACE_EXISTING); else DeleteFileA(a);
    conlog("~ looks: looks_list.txt: %d looks of %u heroes (%d of hero skins, %d hidden armour sets, %d weapons)", g_ml_lines, n, g_ml_skins, g_ml_story, g_ml_weapons);
}

static void looks_tick(uint64_t player) {        /* main thread, once a second (cheats_tick) */
    static int init;
    g_ml_player = player;
    if (!init) {
        char p[MAX_PATH];
        init = 1;
        offline_ini_path(p);
        if (GetPrivateProfileIntA("looks", "mixed_armor", 0, p) && ml_install()) { ml_load(); g_ml_on = 1; }
        mod_file(p, "looks_list.txt");
        if (g_ml_on) {                           /* none yet, or from an older version */
            char head[80] = "";
            FILE *f = fopen(p, "rb");
            if (f) { fgets(head, sizeof(head), f); fclose(f); }
            if (strncmp(head, ML_LIST_HEAD, strchr(ML_LIST_HEAD, ' ') - ML_LIST_HEAD + 1)) ml_list_start();   /* "#10 ": the whole number and the space */
        }
        conlog("~ looks: mixed looks %s", g_ml_on ? "on" : "off");
    }
    if (g_link_role != 2) InterlockedExchange(&g_ml_host, -1);
    else if (g_ml_host == 1) {                   /* the host has it on and this PC may never have used it: hooks and own choices */
        static int joined;
        if (!orig_ArmorLooks || !joined) { joined = 1; int ok = ml_install(); if (!g_ml_on) ml_load(); conlog("~ looks: the host's switch is on: %s", ok ? "ready" : "not possible with this game version"); }
    }
    if (ml_on() && ml_hidden_init()) { ml_apo_tick(); ml_npc_tick(); }   /* once the heroes are loaded: Apollyon's pack, the Breach characters */
    if (g_ml_list >= 0 && !mods_in_match()) ml_list_tick();
}
/* fh_looks check <hero>: for each of the hero's loadouts the equipped gear's looks and what a fighter made from it gets (the
 * game's own function, with the hook); tests */
static void ml_check(void *console, int hero) {
    uint8_t *mgr = *(uint8_t **)(g_game_base + 0x046BC8B8);
    uint32_t np = rd_ok(mgr, 0x60) ? *(uint32_t *)(mgr + 0x40) & 0x3FFF : 0;
    uint8_t **pl = np ? *(uint8_t ***)(mgr + 0x38) : NULL;
    char m[400];
    int n = 0;
    for (uint32_t i = 0; i < np && rd_ok(pl, 8 * np); i++) {
        if (!rd_ok(pl[i], 0x18) || *(uint64_t *)pl[i] != g_ml_player) continue;
        uint32_t nl = *(uint32_t *)(pl[i] + 0x10) & 0x3FFF;
        uint8_t **ls = nl ? *(uint8_t ***)(pl[i] + 8) : NULL;
        for (uint32_t k = 0; k < nl && rd_ok(ls, 8 * nl); k++) {
            if (ml_hero_of_loadout(ls[k]) != hero) continue;
            uint32_t g = *(uint32_t *)(ls[k] + 0x118) & 0x3FFF;
            uint8_t **gear = g ? *(uint8_t ***)(ls[k] + 0x110) : NULL;
            uint64_t list[4] = { 0 };
            ((void *(*)(void *, void *))(g_game_base + 0x00BC8888))(list, NULL);
            ((pfn_ArmorLooks)(g_game_base + ML_RVA_LOOKS))(ls[k] + 0xD8, list);
            uint32_t c = (uint32_t)list[1] & 0x3FFF;
            uint64_t *e = (uint64_t *)(uintptr_t)list[0];
            int l = snprintf(m, sizeof(m), "  loadout %u wears", (unsigned)*(uint32_t *)(ls[k] + 0x38));
            for (uint32_t q = 0; q < c && q < 8 && rd_ok(e, 16 * c); q++) l += snprintf(m + l, sizeof(m) - l, " %llu", (unsigned long long)e[2 * q]);
            ((void (*)(void *))(g_game_base + 0x002F6FA4))(list);
            l += snprintf(m + l, sizeof(m) - l, "; gear");
            for (uint32_t q = 0; q < g && q < 8 && rd_ok(gear, 8 * g); q++) {
                uint8_t *h = rd_ok(gear[q], 0x30) ? *(uint8_t **)(gear[q] + 0x28) : NULL;
                if (rd_ok(h, 0x18)) l += snprintf(m + l, sizeof(m) - l, " %llu", (unsigned long long)*(uint64_t *)(h + 0x10));
            }
            console_print(console, m); n++;
        }
    }
    if (!n) console_print(console, "  no loadout of that hero yet");
}
static void looks_command(void *console, const char *a) {
    char w[4][48] = { "" }, m[300], p[MAX_PATH];
    sscanf(a ? a : "", "%47s %47s %47s", w[0], w[1], w[2]);
    int h = -1, k = -1;
    if (fh_is_on(w[0]) || fh_is_off(w[0])) {
        int on = fh_is_on(w[0]);
        if (on && !ml_install()) { console_print(console, "fh_looks: not possible with this game version"); return; }
        offline_ini_path(p);
        WritePrivateProfileStringA("looks", "mixed_armor", on ? "1" : "0", p);
        if (on) ml_load();
        g_ml_on = on;
        console_print(console, on ? "fh_looks 1: Mixed looks is on (saved). Pieces: fh_overlay looks" : "fh_looks 0: Mixed looks is off (saved)");
        if (g_link_role == 2) console_print(console, g_ml_host == 1 ? "  The host decides here: on" : "  The host decides here: off");
    } else if (!_stricmp(w[0], "list")) {
        ml_list_start();
        console_print(console, "fh_looks: writing looks_list.txt, takes a few seconds");
    } else if (!_stricmp(w[0], "reload")) {
        offline_ini_path(p);
        int on = GetPrivateProfileIntA("looks", "mixed_armor", 0, p) != 0;
        if (on && !ml_install()) on = 0;
        ml_load(); g_ml_on = on;
        console_print(console, on ? "fh_looks: mixed looks is on, choices read again" : "fh_looks: mixed looks is off");
    } else if (!_stricmp(w[0], "check") && (h = ml_hero_named(w[1])) >= 0) {
        ml_check(console, h);
    } else if (w[0][0] && (h = ml_hero_named(w[0])) >= 0) {
        for (int i = 0; i < ML_P; i++) if (!_stricmp(w[1], g_ml_pieces[i])) k = i;
        uint64_t id = _strtoui64(w[2], NULL, 10);
        if (!_stricmp(w[1], "weapon")) {         /* a whole weapon: the three parts of the set this part is from */
            uint8_t *o = NULL, *set;
            for (int p = 3; p < ML_P && id && !o; p++) o = ml_part(id, p);
            if (!id && !fh_is_off(w[2])) goto usage;
            if (o && ML_SW_IS(id)) {                 /* a soldier's: the first part, the others are empty */
                g_ml_want[h][3] = (id & 0xFFFFFFFFFULL) + ML_SW_ID(0, 0); g_ml_want[h][4] = ML_SW_ID(1, ML_NO_MODEL); g_ml_want[h][5] = ML_SW_ID(2, ML_NO_MODEL);
                ml_save(h);
                snprintf(m, sizeof(m), "fh_looks: %s weapon: %s%s", g_ml_heroes[h].name, w[2], ml_on() || g_link_role == 2 ? "" : " (mixed looks is off: fh_looks 1)");
                console_print(console, m);
                return;
            }
            set = o ? *(uint8_t **)(o + 0x20) : NULL;
            if (id && !rd_ok(set, 0x1B0)) { console_print(console, "fh_looks: that is not a weapon part, or not in this game"); return; }
            for (int q = 0; q < 3; q++) {
                uint8_t *po = id ? *(uint8_t **)(set + 0x60 + 8 * q) : NULL;
                g_ml_want[h][3 + q] = rd_ok(po, 0x148) && *(int *)(po + 0x28) == 3 + q ? ((uint64_t (*)(void *))(g_game_base + 0x00769948))(po) : 0;
            }
            ml_save(h);
            snprintf(m, sizeof(m), "fh_looks: %s weapon: %s%s", g_ml_heroes[h].name, id ? w[2] : "normal", ml_on() || g_link_role == 2 ? "" : " (mixed looks is off: fh_looks 1)");
            console_print(console, m);
            return;
        }
        if (k < 0 && !fh_is_off(w[1])) goto usage;
        if (k >= 0 && !id && !fh_is_off(w[2])) goto usage;
        int wh = k > 2 ? -1 : ml_whole(id, 1);
        if (id && wh < 0 && !ml_part(id, k)) { console_print(console, "fh_looks: that look is not this piece, or not in this game"); return; }
        if (k < 0) memset(g_ml_want[h], 0, sizeof(g_ml_want[h])); else ml_set(h, k, id);
        ml_save(h);
        snprintf(m, sizeof(m), "fh_looks: %s %s: %s%s", g_ml_heroes[h].name, k < 0 ? "all pieces" : wh >= 0 ? "the whole hero skin" : g_ml_pieces[k], id ? w[2] : "normal",
                 !ml_on() && g_link_role != 2 ? " (mixed looks is off: fh_looks 1)" : mods_in_match() ? " (from the next match)" : "");
        console_print(console, m);
    } else if (w[0][0]) goto usage;
    else {
        int n = 0;
        for (int i = 0; i < ML_HEROES; i++) for (int j = 0; j < ML_P; j++) if (g_ml_want[i][j]) {
            conlog("~ looks: %s %s %llu", g_ml_heroes[i].name, g_ml_pieces[j], (unsigned long long)g_ml_want[i][j]);
            n++;
        }
        snprintf(m, sizeof(m), "fh_looks %s%s, %d piece(s) chosen (fh_overlay looks)", g_ml_on ? "1: Mixed looks is on" : "0: Mixed looks is off",
                 g_link_role != 2 ? "" : g_ml_host == 1 ? " (here: on, the host's choice)" : " (here: off, the host's choice)", n);
        console_print(console, m);
    }
    return;
usage:
    console_print(console, "Usage: fh_looks 1 | 0   (choose them in fh_overlay looks)");
}
static int looks_host_state(void) { return g_link_role != 2 ? 0 : g_ml_host == 1 ? 2 : 1; }
