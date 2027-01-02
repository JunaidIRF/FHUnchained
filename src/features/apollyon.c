/* apollyon.c (included from version_proxy.c, 2026-12-24): fh_apollyon 1 | 0: the Warden is Apollyon, the boss of the story (research/findings/apollyon.md).
 *
 * She is a hero of her own in the game's data, never in a menu: GameplayActorDescriptor 7ab74757 (always in memory), with her own body, sword, armour and voice; the story's and
 * the events' bots are made from it. Her moves are those of the story (12-26): every fighter of the story has the moves the game came out with, the Warden's are the root set b5f4500c (oldmoves.c),
 * and on top of them lies her layer, ActorGraphOverrideContext "Boss_Fight_3_Apollyon": the taunt button starts the impale charge, the combat emote the spinning blade and the chain of five
 * attacks. Her bot in the story (its decision tree DT_PvE_Boss_Apollyon, file c2093164c5c8301a) also uses light, light, heavy and the guard break of that set.
 *   - A player's fighter is made from a loadout by FUN_141720f38; its 7th argument is a hero descriptor to take instead of the loadout's: hers, for the local player's Wardens.
 *     In a LAN match every PC makes the same fighter: the host says who plays her (apo_lan_tick).
 *   - Her armour and her sword come the way of the mixed looks (mixlooks.c, ml_wanted).
 *   - The set and the layer are put into the fighter's state (apo_keep). */
#define APO_DESC    0x7AB74757ULL
#define APO_LAYER   0xB5F45A93ULL                  /* for the story's Warden moves (6c2c2650 is the same for today's) */
#define APO_CONTENT 0x27FD7F7D9ULL                 /* the layer's animations */
#define APO_WARDEN  0x477A6FE6U
/* g_apo_on: mixlooks.c; g_apo_f (version_proxy.c): the fighter that shall get the layer in his next step */
static uint8_t *g_apo_done;                        /* the one that has it */
/* LAN (12-25). All PCs run the same fight, so all have to make her from the same hero and give her the moves in the same step:
 *   1. a PC that joined says every second whether its player wants to be her ("FHU1|APOWANT|<0/1>|<name>"); the host tells everybody who is ("FHU1|APOLIST|<name>|.."), nobody as long as one of the
 *      PCs has never said anything (an older version). Both only between matches: the list of a match stays.
 *   2. a player's fighter is made from the hero of the loadout, or hers when his name is on the list (hook_PlayerMade, on every PC with the same name)
 *   3. a PC with her moves loaded says so ("FHU1|APOOK|1"). When all have, the host sends the game's match event "kill" with the value 10 for her (props.c, hook_MatchEvent): the game brings it to
 *      every PC in the same step, and there she gets the layer and her attacks on the buttons.
 * Point 2 happens only on the player's own PC (checked with two games, 12-27): the others get the finished choice from him. So he tells them that his fighter is her, with his id, every second
 * ("FHU1|APOID|<id>|<name>"): the host needs it for the event of point 3, everybody for her armour. */
#define APO_PLAYERS 8
#define APO_EVENT 10.0f
static char g_apo_name[APO_PLAYERS][48]; static volatile LONG g_apo_names; static uint8_t g_apo_plays[APO_PLAYERS];      /* plays: his fighter of this match was made as her (he may play another hero) */
static uint64_t g_apo_own_id;                      /* LAN: this PC's player is her */
static uint64_t g_apo_id[APO_PLAYERS]; static int g_apo_ids;      /* the players of these names, for their loadouts */
static struct { uint8_t *volatile f; uint32_t num; } g_apo_has[APO_PLAYERS];      /* the fighters with her moves; num: fighter +0x10 */
static struct { volatile LONG want, ok; volatile ULONGLONG at, ok_at; char name[48]; } g_apo_peer[LINK_PEERS];
static int g_apo_alone;                            /* developer (fh_apollyon lan): the same way without another PC */
static int apo_lan(void) { return g_apo_alone || mv_lan_active(); }
static int apo_on(void) { return apo_lan() ? g_apo_names > 0 : g_apo_on; }
static int apo_named(const char *n) { for (LONG i = 0; n && i < g_apo_names; i++) if (!_stricmp(g_apo_name[i], n)) return 1; return 0; }
static int apo_is(const uint8_t *f) { for (int i = 0; i < APO_PLAYERS; i++) if (g_apo_has[i].f == f && g_apo_has[i].num == *(const uint32_t *)(f + 0x10)) return 1; return 0; }
static void apo_add(uint8_t *f) {
    int k = 0;
    if (apo_is(f)) return;
    for (int i = 0; i < APO_PLAYERS; i++) if (!g_apo_has[i].f || g_apo_has[i].num == *(uint32_t *)(f + 0x10)) { k = i; break; }      /* his old fighter's place */
    g_apo_has[k].f = NULL; g_apo_has[k].num = *(uint32_t *)(f + 0x10); MemoryBarrier(); g_apo_has[k].f = f;
}
static int apo_lo(uint8_t *lo) {                   /* a loadout of somebody who is her */
    if (!apo_lan()) return g_apo_on && ml_mine(lo);
    uint64_t id = (uint64_t)-1;
    if (!g_apo_ids || !ml_owner(lo, &id)) return 0;
    for (int i = 0; i < g_apo_ids; i++) if (g_apo_id[i] == id) return 1;
    return 0;
}
static uint8_t *apo_obj(uint64_t id) { return ml_obj(((uint8_t *(*)(void *, uint64_t, uint64_t))(g_game_base + 0x0076C654))(g_game_base + 0x03E85C60, id, 0)); }
/* her hero belongs to no hero of the menus (+0x208, GameplayActorVariationDescriptor: nothing), and the session refuses a player without that ("Unable to get variation descriptor of actor
 * Hero_Knight_Apollyon", error 6-133). In memory only, it gets the Warden's */
static uint8_t *apo_desc(void) {
    uint8_t *d = apo_obj(APO_DESC);
    if (!rd_ok(d, 0x5A0)) return NULL;
    if (*(uint8_t **)(d + 0x208) == g_game_base + ML_RVA_NOTHING) {
        uint8_t *v = ((uint8_t *(*)(void *, uint64_t, uint64_t))(g_game_base + 0x0076C654))(g_game_base + 0x03E85C60, APO_WARDEN, 0);
        if (!ml_obj(v)) return NULL;
        InterlockedIncrement((volatile LONG *)(v + 8));        /* (one more holder; the lookup's own is kept too) */
        *(uint8_t **)(d + 0x208) = v;
    }
    return d;
}
static void apo_id_add(uint64_t id) {
    int k = 0;
    while (k < g_apo_ids && g_apo_id[k] != id) k++;
    if (k < APO_PLAYERS) { g_apo_id[k] = id; if (k == g_apo_ids) g_apo_ids++; }
}
typedef uint64_t (*pfn_PlayerMade)(uint64_t a, uint32_t agent, uint64_t c, uint8_t *loadout, uint64_t e, uint64_t f, uint8_t *desc, uint8_t h);
static pfn_PlayerMade orig_PlayerMade;
static int g_apo_made;                             /* this match's fighter is hers */
static void sh_making(int on, uint64_t player);    /* storyhero.c */
static uint64_t hook_PlayerMade(uint64_t a, uint32_t agent, uint64_t c, uint8_t *lo, uint64_t e, uint64_t f, uint8_t *desc, uint8_t h) {
    int lan = apo_lan(), mine = lo && ml_mine(lo), her;
    const uint8_t *nm = rd_ok((void *)(uintptr_t)c, 0x18) ? *(uint8_t **)(uintptr_t)c : NULL;       /* +0 the player's name (a string of the game), +0x10 his id */
    her = apo_on() && !desc && lo && ml_hero_of_loadout(lo) == ml_hero_of(APO_WARDEN) && (lan ? rd_ok(nm, 0x10) && apo_named((const char *)nm + 0xC) : mine);
    if (lan && !desc && lo && rd_ok(nm, 0x10)) for (LONG i = 0; i < g_apo_names; i++) if (!_stricmp(g_apo_name[i], (const char *)nm + 0xC)) g_apo_plays[i] = (uint8_t)her;
    if (lan && mine) g_apo_own_id = 0;
    if (lan && her) {
        uint64_t id = *(uint64_t *)(uintptr_t)(c + 0x10);
        apo_id_add(id);
        if (mine) g_apo_own_id = id;
        conlog("~ apollyon: LAN: %s is her", (const char *)nm + 0xC);
    }
    if (her) {
        desc = apo_desc();
        if (mine) g_apo_made = desc != NULL;
        conlog("~ apollyon: agent %x is made from %s", agent, desc ? "her hero" : "the Warden (hers is not in memory)");
    }
    else if (mine) g_apo_made = 0;
    sh_making(1, rd_ok((void *)(uintptr_t)c, 0x18) ? *(uint64_t *)(uintptr_t)(c + 0x10) : 0);
    uint64_t r = orig_PlayerMade(a, agent, c, lo, e, f, desc, h);
    sh_making(0, 0);
    return r;
}
static int apo_install(void) {                     /* mov rax,rsp / mov [rax+8],rbx / mov [rax+0x20],r9 */
    static const uint8_t x[] = { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x4C, 0x89, 0x48, 0x20 };
    if (!orig_PlayerMade) orig_PlayerMade = (pfn_PlayerMade)install_detour_to((void **)&orig_PlayerMade, g_game_base + 0x01720F38, x, sizeof(x), (void *)hook_PlayerMade, "PlayerMade");
    return orig_PlayerMade != NULL && ml_install();
}
/* her armour set and her sword: the parts of a set at +0x60 (ml_list_apo). Her pack has two swords. The one her hero names, 7ab7477c, looks like the Warden's; the other one, 9a96aa7d (mixed looks: "Apollyon's sword,
 * beta"), is a sword of her own and the normal choice. fh_apollyon sword story = the first one, only alone: on a LAN everybody sees the same */
#define APO_SWORD_BETA  0x9A96AA7DULL
#define APO_SWORD_STORY 0x7AB7477CULL
static int g_apo_sword_story;                      /* until the game closes */
static uint64_t apo_set_part(uint64_t id, int i) {
    uint8_t *set = apo_obj(id), *o = rd_ok(set, 0x198) ? *(uint8_t **)(set + 0x60 + 8 * i) : NULL;
    return rd_ok(o, 0x148) ? ml_id(o) : 0;
}
static uint64_t apo_part(int p) {
    if (p < 3) return apo_set_part(0x7AB7477DULL, p);
    if (!g_apo_sword_story || apo_lan())           /* whole or not at all: no parts of two swords */
        if (apo_set_part(APO_SWORD_BETA, 0) && apo_set_part(APO_SWORD_BETA, 1) && apo_set_part(APO_SWORD_BETA, 2)) return apo_set_part(APO_SWORD_BETA, p - 3);
    return apo_set_part(APO_SWORD_STORY, p - 3);
}
/* Her voice. Her hero's own package (18b9ae1e8, Hero_Knight_Apollyon_Y1: what a fighter of hers loads) has the sounds of the female Warden. The story used her own 51 (VoiceSoundSet 9be12c2a, always in
 * memory) from the sound bank Oasis_AI_Boss_Knight_Apollyon, and her words of the three phases of the fight from another one; all of it is still in the voice files. So her package, once
 * loaded (before the first fighter is made from it), gets her set and those banks. Sounds she has none of (climbing, jumping, out of breath) stay the Warden's.
 *   VoiceSoundDataContainer: +0x38 the handles of its sets, +0x50 SoundBankContainer: +8 SoundBank *[], +0x10 how many. SoundBank / SoundEvent: +8 the id (FNV-1 of the name), +0x10 the name.
 *   VoiceSoundSet: +0x40 DynamicSoundSetEntry *[] { definition, SoundEvent * }, both sets in the same order. */
#define APO_VOICE     0x18B9AE1E8ULL
#define APO_VOICE_SET 0x9BE12C2AULL
#define APO_BANK      1689694320u
#define APO_BANK_SAYS 2229645269u                  /* (its name is not known) */
static uint32_t g_apo_ev[64]; static int g_apo_evn;
static volatile uint64_t g_apo_go;                 /* the sound object she speaks from */
static void apo_heard(uint32_t ev, uint64_t go) {  /* any thread: a sound was started */
    for (int i = 0; i < g_apo_evn; i++) if (g_apo_ev[i] == ev) { g_apo_go = go; return; }
}
static int apo_voice(void) {                       /* main thread; 1 = ready */
    static int done;
    if (done) return 1;
    if (!dl_load(APO_VOICE)) return 0;
    uint8_t *c = NULL;
    for (int i = 0; i < g_dl_n; i++) if (g_dl[i].id == APO_VOICE) { if (!g_dl[i].state) return 0; c = g_dl[i].state == 1 ? g_dl[i].obj : NULL; }
    done = 1;                                      /* (tried once) */
    uint8_t *seth = ((uint8_t *(*)(void *, uint64_t, uint64_t))(g_game_base + 0x0076C654))(g_game_base + 0x03E85C60, APO_VOICE_SET, 0), *set = ml_obj(seth);
    uint8_t **sets = rd_ok(c, 0x78) && (*(uint32_t *)(c + 0x40) & 0x3fff) == 1 ? *(uint8_t ***)(c + 0x38) : NULL, *was = rd_ok(sets, 8) ? ml_obj(sets[0]) : NULL;
    uint8_t *bc = rd_ok(c, 0x78) ? *(uint8_t **)(c + 0x50) : NULL, **banks = rd_ok(bc, 0x18) && (*(uint32_t *)(bc + 0x10) & 0x3fff) == 2 ? *(uint8_t ***)(bc + 8) : NULL;
    if (!rd_ok(set, 0x60) || !rd_ok(was, 0x60) || !rd_ok(banks, 16) || !rd_ok(banks[1], 0x28)) { conlog("! apollyon: her voice could not be set up, she speaks like the Warden"); return 1; }
    uint32_t n = *(uint32_t *)(set + 0x48) & 0x3fff;
    uint8_t **a = *(uint8_t ***)(set + 0x40), **b = *(uint8_t ***)(was + 0x40);
    int own = 0, warden = 0;
    if (n == (*(uint32_t *)(was + 0x48) & 0x3fff) && rd_ok(a, 8 * n) && rd_ok(b, 8 * n))
        for (uint32_t i = 0; i < n; i++) {
            if (!rd_ok(a[i], 0x10) || !rd_ok(b[i], 0x10)) continue;
            uint8_t *s = *(uint8_t **)(a[i] + 8), *w = *(uint8_t **)(b[i] + 8);
            if (rd_ok(s, 0x18) && *(uint32_t *)(s + 8)) { own++; if (g_apo_evn < 64) g_apo_ev[g_apo_evn++] = *(uint32_t *)(s + 8); }
            else if (rd_ok(w, 0x18) && *(uint32_t *)(w + 8)) { *(uint8_t **)(a[i] + 8) = w; warden++; }
        }
    static uint8_t says[0x28];                     /* a third bank */
    static uint8_t *three[3];
    memcpy(says, banks[1], sizeof(says));
    *(uint32_t *)(says + 8) = APO_BANK_SAYS; *(const char **)(says + 0x10) = "Oasis_Apollyon_Says";
    *(uint32_t *)(banks[1] + 8) = APO_BANK; *(const char **)(banks[1] + 0x10) = "Oasis_AI_Boss_Knight_Apollyon";
    three[0] = banks[0]; three[1] = banks[1]; three[2] = says;
    *(uint8_t ***)(bc + 8) = three; *(uint32_t *)(bc + 0x10) = (*(uint32_t *)(bc + 0x10) & ~0x3fffu) | 3;
    InterlockedIncrement((volatile LONG *)(seth + 0xC));   /* (one more holder; the old set stays loaded too) */
    sets[0] = seth;
    conlog("~ apollyon: her voice is ready: %d sounds of her own, %d of the Warden", own, warden);
    return 1;
}
/* what she says in the fight, from the story: when it begins, and when she is down to two thirds and to one third of her health */
static void apo_says(void) {                       /* main thread, in a match */
    static const uint32_t say[3] = { 2951250985u, 4013283168u, 733560563u };      /* Play_AI_MIOV_SM_M18_MO_S07C08_621 / _651 / _681_BO_APOL_RND */
    static int phase; static uint8_t *f0; static ULONGLONG next;
    ULONGLONG now = GetTickCount64();
    uint8_t *f = g_apo_done;
    if (f != f0) { f0 = f; phase = 0; next = now + 2000; }
    fhu_player_info o = { sizeof(o) };
    if (now < next || !g_apo_go || !api_player_info(api_local_name(), &o) || o.max_health <= 0) return;
    next = now + 200;
    if (!o.alive) { phase = 0; return; }
    int want = o.health * 3 <= o.max_health ? 3 : o.health * 3 <= o.max_health * 2 ? 2 : 1;
    if (want <= phase) return;
    phase = want; next = now + 6000;
    uint32_t r = orig_AkPostEvent ? orig_AkPostEvent(say[want - 1], g_apo_go, 0, NULL, NULL, NULL, 0) : 0;
    conlog("~ apollyon: says her line of phase %d%s", want, r ? "" : " (not heard: not loaded)");
}
/* Her attacks on the normal buttons (12-25). In the story they only follow from her two emotes: that is how her bot starts them. The Warden's move tree has one node (DecisionSubRootNode) for each group of
 * attacks: its condition is the button, then it goes on in a graph. The game can put another graph there: FUN_140d0b74c(graph, root set) says whether, ActorDecisionContext slot 23 (FUN_14142eb18) which.
 * For her fighter (context +0x50 = his state, fighter +0x990):
 *     Attack_TH           b5f4243a  heavy from the top   -> ExtendedWardenChain_Attack_1  b5f45095  (the chain of five goes on with its own links: top, left, right, right)
 *     AOE_Special_Strike  b5f4241b  zone attack          -> SpinningBlade                 b5f450a9, with the guard on the left b5f450ad (from the other side)
 *     Push_Front          b5f4209c  dodge, guard break   -> Impale_Attack                 b5f45a99
 *     the other heavies, after an attack, out of a sprint: see the list
 * What comes in is a copy of the graph's head (0x330 bytes, the moves stay the game's) with one entry (+0xB0 DecisionRootBranching *[], +0xB8 how many) that has no condition of its own (+0x38): the
 * button was asked before. So nothing changes for the enemies that have her layer. */
static struct { uint64_t from, to; uint8_t *src, *graph; uint8_t *list[1]; _Alignas(16) uint8_t head[0x330], entry[0x98]; } g_apo_way[] = {
    { 0xB5F4243A, 0xB5F45095 }, { 0xB5F4241B, 0xB5F450A9 }, { 0xB5F4209C, 0xB5F45A99 }, { 0xB5F4241B, 0xB5F450AD },
    /* all heavies are hers (12-25): her chain is top, top, left, right, right, and each strike goes on to the next. A heavy from the left begins it with the third, from the right with the fourth (each strike has a graph of its own) */
    { 0xB5F4243E, 0xB5F4509D },        /* Attack_LH */
    { 0xB5F4243C, 0xB5F450A1 },        /* Attack_RH */
    { 0xB5F42ECF, 0xB5F45099 },        /* after another attack (Attacks_Chains_Finishers_Heavy_Top / Left / Right): the second, third, fourth */
    { 0xB5F42ED9, 0xB5F4509D },
    { 0xB5F42ED4, 0xB5F450A1 },
    { 0xB5F42376, 0xB5F450A9 } };               /* Attack_Sprint: the spinning blade */
#define APO_WAYS (int)(sizeof(g_apo_way) / sizeof(g_apo_way[0]))
typedef uint64_t (*pfn_GraphSwap)(uint8_t *graph, uint64_t set);
typedef uint8_t *(*pfn_GraphFor)(uint8_t *ctx, uint8_t *graph);
static pfn_GraphSwap orig_GraphSwap;
static pfn_GraphFor orig_GraphFor;
static int g_apo_ready;                            /* this match: her moves are loaded, the ways made */
static int apo_way(const uint8_t *graph) { for (int i = 0; graph && i < APO_WAYS; i++) if (g_apo_way[i].src == graph && g_apo_way[i].graph) return i; return -1; }
static uint64_t hook_GraphSwap(uint8_t *graph, uint64_t set) {
    uint64_t r = orig_GraphSwap(graph, set);
    return !(uint8_t)r && g_apo_ready && apo_way(graph) >= 0 ? 1 : r;
}
static uint8_t *hook_GraphFor(uint8_t *ctx, uint8_t *graph) {
    int i = g_apo_ready ? apo_way(graph) : -1;
    if (i >= 0) {
        uint8_t *st = *(uint8_t **)(ctx + 0x50);
        static int told;
        if (told < 40) { told++; conlog("~ apollyon: way %d, fighter %p (hers %p)", i, (void *)(st - 0x990), (void *)g_apo_done); }
        if (apo_is(st - 0x990)) {
            if (i == 1 && g_apo_way[3].graph) {    /* which side his guard is on: his state +0x6B0, 2 = left */
                uint8_t *a = *(uint8_t **)(st + 8), *s = ((uint8_t *(*)(void *, uint64_t, uint32_t))(g_game_base + 0x00BFD33C))(a, *(uint64_t *)(st + 0x90), *(uint32_t *)(a + 0x24));
                if (s && *(uint32_t *)(s + 0x6B0) == 2) i = 3;
            }
            return g_apo_way[i].graph;
        }
    }
    return orig_GraphFor(ctx, graph);
}
static void apo_ways(void) {                       /* main thread, in a match, the layer's moves are loaded */
    static const uint8_t a[] = { 0x45, 0x33, 0xC0, 0x48, 0x85, 0xD2 }, b[] = { 0x48, 0x8B, 0x49, 0x30, 0x48, 0x85, 0xC9 };
    int n = 0;
    for (int i = 0; i < APO_WAYS; i++) {
        uint8_t *s = apo_obj(g_apo_way[i].from), *t = apo_obj(g_apo_way[i].to), **e = rd_ok(t, 0x330) && (*(uint32_t *)(t + 0xB8) & 0x3fff) ? *(uint8_t ***)(t + 0xB0) : NULL;
        g_apo_way[i].graph = NULL;
        if (!rd_ok(s, 0x100) || !rd_ok(e, 8) || !rd_ok(e[0], 0x98)) { conlog("! apollyon: way %d not possible (%p, %p)", i, (void *)s, (void *)t); continue; }
        memcpy(g_apo_way[i].head, t, 0x330); memcpy(g_apo_way[i].entry, e[0], 0x98);
        *(uint64_t *)(g_apo_way[i].entry + 0x38) = 0;
        g_apo_way[i].list[0] = g_apo_way[i].entry;
        *(uint8_t ***)(g_apo_way[i].head + 0xB0) = g_apo_way[i].list;
        *(uint32_t *)(g_apo_way[i].head + 0xB8) = (*(uint32_t *)(t + 0xB8) & ~0x3fffu) | 1;
        g_apo_way[i].src = s;
        MemoryBarrier();
        g_apo_way[i].graph = g_apo_way[i].head;
        n++;
    }
    if (!orig_GraphFor) orig_GraphFor = (pfn_GraphFor)install_detour_to((void **)&orig_GraphFor, g_game_base + 0x0142EB18, b, sizeof(b), (void *)hook_GraphFor, "GraphFor");
    if (orig_GraphFor && !orig_GraphSwap) orig_GraphSwap = (pfn_GraphSwap)install_detour_to((void **)&orig_GraphSwap, g_game_base + 0x00D0B74C, a, sizeof(a), (void *)hook_GraphSwap, "GraphSwap");
    conlog("~ apollyon: %d of her attacks are on the normal buttons", orig_GraphSwap ? n : 0);
}
/* Her picture: a fighter's record, UIActorData, has the hero's at +0xAA8 and for a player also one at +0xAB0 that the game makes while the match is loaded, from his loadout: a Warden. The bar at the
 * top shows that. The story has UI_Portrait_Apollyon. Both are references that count at the handle's +0xC (FUN_141513370) */
#define APO_PICTURE 0x131210463ULL
static void apo_portrait(uint8_t *actor, uint8_t *ui) {      /* main thread, after the record was filled (hook_ActorUI) */
    int her = 0;
    for (int i = 0; i < APO_PLAYERS && !her; i++) { uint8_t *f = g_apo_has[i].f; her = f && fi_is_fighter(f) && *(uint8_t **)(actor + 0x20) == ((uint8_t *(*)(void *))(*(void ***)f)[5])(f); }
    if (!her || !dl_load(APO_PICTURE)) return;
    uint8_t *pic = NULL;
    for (int i = 0; i < g_dl_n && !pic; i++) if (g_dl[i].id == APO_PICTURE && !g_dl[i].inner && g_dl[i].state == 1) pic = g_dl[i].h;
    for (int o = 0xAA8; pic && o <= 0xAB0; o += 8) {
        uint8_t **slot = (uint8_t **)(ui + o), *was = *slot;
        if (was == pic || !rd_ok(was, 0x18)) continue;
        InterlockedIncrement((volatile LONG *)(pic + 0xC));
        *slot = pic;
        dl_unref(was);
        static int told;
        if (!told) { told = 1; conlog("~ apollyon: her picture is up"); }
    }
}
static uint8_t *volatile g_apo_layer;             /* her layer, and g_apo_set (version_proxy.c) the story's moves: while she is ready */
/* She has her moves: in every step of the fight it is looked whether his state still has them, +0x558 the root set all his decisions are made from, +0x20 the layers { root, graph type }, count +0xC8. The game makes
 * the state new when he comes back or a round begins, and then both are the hero's own again. A layer is only taken for the set it was made for (FUN_1414f7d08), so the set comes first.
 * FUN_1414f76f4(state, layer, 0, 0, 1 = instead of the emotes there now, 0) is what the message of the game's missions (0xd7329c0e, FUN_14158ac58) ends in. */
static void apo_keep(uint8_t *f) {
    uint8_t *st = fi_part(f, 0x24), *rs = g_apo_set, *la = g_apo_layer;
    if (!rs || !la || !rd_ok(st, 0x560)) return;
    uint32_t n = *(uint32_t *)(la + 0x58) & 0x3fff, k = st[0xC8];
    uint8_t ***l = *(uint8_t ****)(la + 0x50);
    int has = 0;
    for (uint32_t i = 0; i < k && i < 14; i++) for (uint32_t j = 0; j < n; j++) has |= *(uint8_t **)(st + 0x20 + 12 * i) == *l[j];
    if (*(uint8_t **)(st + 0x558) == rs && has) return;
    if (!fhu_is_rootset(*(uint8_t **)(st + 0x558))) return;
    *(uint8_t **)(st + 0x558) = rs;
    ((void (*)(void *, void *, int, char, char, char))(g_game_base + 0x014F76F4))(st, la, 0, 0, 1, 0);
    static volatile LONG told;
    if (InterlockedIncrement(&told) <= 60) conlog("~ apollyon: her moves are put in (%p, %u)", (void *)f, sim_seen());
}
static void apo_event(uint8_t *f) {                /* simulation: she gets her moves */
    if (!g_apo_set || !g_apo_layer) { conlog("! apollyon: her moves are not there"); return; }
    apo_add(f);
    conlog("~ apollyon: her boss moves are on (%p)", (void *)f);
}
static void apo_step(uint8_t *f) {                 /* simulation, the fighter's own step (hook_ModUpd) */
    if (f == g_apo_f && InterlockedCompareExchangePointer((void *volatile *)&g_apo_f, NULL, f)) apo_event(f);
    if (g_apo_set && apo_is(f)) apo_keep(f);
}
static int event_hook(void);                       /* props.c */
static void apo_link(const char *t, uint32_t ip) { /* link thread: after "FHU1|APO" */
    if (!strncmp(t, "ID|", 3)) {                   /* another PC's player is her */
        const char *n = strchr(t + 3, '|');
        uint64_t id = strtoull(t + 3, NULL, 16);
        if (!n || !id || !apo_named(n + 1)) return;
        for (LONG i = 0; i < g_apo_names; i++) if (!_stricmp(g_apo_name[i], n + 1) && !g_apo_plays[i]) { g_apo_plays[i] = 1; conlog("~ apollyon: LAN: %s is her", n + 1); }
        apo_id_add(id);
        return;
    }
    if (!strncmp(t, "LIST", 4) && g_link_role == 2) {
        if (mods_in_match()) return;
        LONG n = 0;
        for (const char *p = strchr(t, '|'); p && n < APO_PLAYERS; p = strchr(p + 1, '|')) { int k = (int)strcspn(p + 1, "|"); if (k > 0 && k < 48) { snprintf(g_apo_name[n], 48, "%.*s", k, p + 1); n++; } }
        InterlockedExchange(&g_apo_names, n);
        return;
    }
    int p = 0;
    while (p < LINK_PEERS && (uint32_t)g_peers[p].ip != ip) p++;
    if (p == LINK_PEERS || g_link_role != 1) return;
    if (!strncmp(t, "WANT|", 5) && t[5] && t[6] == '|') { snprintf(g_apo_peer[p].name, 48, "%s", t + 7); g_apo_peer[p].want = t[5] == '1'; g_apo_peer[p].at = GetTickCount64(); }
    if (!strncmp(t, "OK|", 3)) { g_apo_peer[p].ok = t[3] == '1'; g_apo_peer[p].ok_at = GetTickCount64(); }
}
static void apo_lan_tick(void) {                   /* main thread, on a LAN */
    static ULONGLONG next, since;
    ULONGLONG t = GetTickCount64();
    int in = mods_in_match();
    if (!in) since = 0; else if (!since) since = t;
    if (t < next) return;
    next = t + 1000;
    char m[APO_PLAYERS * 50 + 20];
    if (g_apo_own_id && !g_apo_alone) link_send_all(m, snprintf(m, sizeof(m), "FHU1|APOID|%llx|%s", (unsigned long long)g_apo_own_id, api_local_name()));
    if (g_link_role == 2) {
        if (!in && api_local_name()[0]) link_send_all(m, snprintf(m, sizeof(m), "FHU1|APOWANT|%d|%s", (int)(g_apo_on != 0), api_local_name()));
        if (in && g_apo_names) link_send_all(m, snprintf(m, sizeof(m), "FHU1|APOOK|%d", g_apo_ready));
        return;
    }
    if (!in) {
        int all = 1; LONG n = 0;
        for (int p = 0; p < LINK_PEERS; p++) if (g_peers[p].ip && t - g_peers[p].seen < 15000 && (!g_apo_peer[p].at || t - g_apo_peer[p].at > 120000)) all = 0;
        if (all && g_apo_on && api_local_name()[0]) snprintf(g_apo_name[n++], 48, "%s", api_local_name());
        for (int p = 0; all && p < LINK_PEERS && n < APO_PLAYERS; p++) if (g_peers[p].ip && t - g_peers[p].seen < 15000 && g_apo_peer[p].want && g_apo_peer[p].name[0]) snprintf(g_apo_name[n++], 48, "%s", g_apo_peer[p].name);
        InterlockedExchange(&g_apo_names, n);
        static int told = -1;
        if (told != all * 100 + n) { told = all * 100 + n; conlog("~ apollyon: LAN: %ld player(s) are her%s", (long)n, all ? "" : " (a PC has no version that knows her)"); }
        int k = snprintf(m, sizeof(m), "FHU1|APOLIST");
        for (LONG i = 0; i < n; i++) k += snprintf(m + k, sizeof(m) - k, "|%s", g_apo_name[i]);
        link_send_all(m, k);
        return;
    }
    if (!g_apo_ready || t - since < 3000) return;
    for (int p = 0; p < LINK_PEERS; p++) if (g_peers[p].ip && t - g_peers[p].seen < 15000 && (!g_apo_peer[p].ok || g_apo_peer[p].ok_at < since + 2000)) return;       /* one is still loading */
    static uint8_t *asked[APO_PLAYERS]; static ULONGLONG at[APO_PLAYERS];
    for (LONG i = 0; i < g_apo_names; i++) {
        uint8_t *f = api_fighter(g_apo_name[i]);
        if (!f || !g_apo_plays[i] || apo_is(f) || (asked[i] == f && t - at[i] < 3000)) continue;
        asked[i] = f; at[i] = t;
        fi_match_event(f, FI_EV_KILL, APO_EVENT, NULL);
    }
}
static uint8_t *apo_set_of(uint8_t *f) { uint8_t *rs = g_apo_set; return rs && apo_is(f) ? rs : NULL; }
static int apo_moves(void) {                       /* main thread: 1 = the story's moves and her layer's are loaded */
    static int told;
    if (!dl_load(APO_CONTENT)) return 0;
    int st = om_step(0);
    if (st == 4 && !told) { told = 1; conlog("! apollyon: the story's moves could not be loaded, she keeps the Warden's"); }
    if (st != 3 || om_loaded(APO_CONTENT) != 1) return 0;
    uint8_t *la = apo_obj(APO_LAYER), ***l = rd_ok(la, 0xA0) ? *(uint8_t ****)(la + 0x50) : NULL;
    uint32_t n = l ? *(uint32_t *)(la + 0x58) & 0x3fff : 0;
    for (uint32_t i = 0; i < n; i++) if (!rd_ok(l, 8 * n) || !rd_ok(l[i], 8) || !*l[i]) n = 0;
    if (!n) { if (!told) { told = 1; conlog("! apollyon: her layer isn't there"); } return 0; }
    apo_ways();
    g_apo_layer = la;
    g_apo_set = g_om_set[0];
    g_apo_ready = 1;
    return 1;
}
static void apo_tick(void) {                       /* main thread, every frame */
    int lan = apo_lan();
    if (lan) apo_lan_tick();
    if (!apo_on()) return;
    if (lan && (!apo_install() || !event_hook())) return;
    ml_apo_tick();
    apo_voice();
    static int was_in;
    if (!mods_in_match()) {
        if (was_in || !lan) { was_in = 0; g_apo_ids = 0; g_apo_own_id = 0; memset(g_apo_plays, 0, sizeof(g_apo_plays)); }      /* (her fighter is chosen before the fight's first step) */
        g_apo_done = NULL; g_apo_go = 0; g_apo_ready = 0; g_apo_set = NULL; memset((void *)g_apo_has, 0, sizeof(g_apo_has)); return;
    }
    was_in = 1;
    if (lan) {                                     /* every PC: the moves; the host's event does the rest */
        if (!g_apo_ready && !apo_moves()) return;
        uint8_t *me = api_fighter(api_local_name());
        g_apo_done = me && apo_is(me) ? me : NULL;
        if (g_apo_done) apo_says();
        return;
    }
    if (g_apo_done) apo_says();
    uint8_t *f = api_fighter(api_local_name());
    if (!f || f == g_apo_done || !g_apo_made) return;
    if (!g_apo_ready && !apo_moves()) return;
    g_apo_done = f; g_apo_f = f;
}
static void apollyon_command(void *console, const char *a) {
    char w[16] = "", v[16] = "";
    sscanf(a ? a : "", "%15s %15s", w, v);
    if (!strcmp(w, "sword")) {
        if (!strcmp(v, "beta") || !strcmp(v, "story")) g_apo_sword_story = v[0] == 's';
        else if (v[0]) { console_print(console, "Usage: fh_apollyon sword beta | story"); return; }
        console_print(console, g_apo_sword_story ? "fh_apollyon sword story: the one like the Warden's, from the next match on (on a LAN always beta)" : "fh_apollyon sword beta: her own sword, from the next match on (the normal choice)");
        return;
    }
    if (!strcmp(w, "lan")) { g_apo_alone = 1; strcpy(w, "1"); }
    if (fh_is_on(w)) {
        if (!apo_install()) { console_print(console, "fh_apollyon: not possible with this game version"); return; }
        g_apo_on = 1;
    } else if (fh_is_off(w)) g_apo_on = 0;
    console_print(console, g_apo_on ? "fh_apollyon 1: your Warden is Apollyon from the next match on, until you close the game" : "fh_apollyon 0: the Warden is the Warden");
    if (g_apo_on) {
        console_print(console, "  Heavies: her chain (top, top, left, right, right; from the left or right it begins there). Zone, sprint attack: spinning blade");
        console_print(console, "  Dodge, then guard break: impale. Everything else as she has it in the story. On a LAN all PCs need this version");
    }
}
