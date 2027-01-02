/* movevoice.c (included from fhu_core.inc.c after fighters.c, 2027-01-01): what is heard with a move. A line "voice <move id> <what>":
 *   other   the hero the move belongs to shouts one of his lines (what heroes shout at their special attacks, fighters.c voice_cries)
 *   shout   the fighter's own hero shouts one of his
 *   off     nothing from his mouth in that move
 * Without a line: as the game has it (the fighter's own voice, and no words with another hero's move). Kept in movecopy.c's list
 * (kind 3), so the host's are heard on every PC. Each PC picks the line itself: only heard, nothing of the fight depends on it. */
static const struct { const char *hero, *tok; } MVV_HEROES[] = {       /* his name in the names of his sounds, without the F / M at the end */
    { "Warden", "KWD" }, { "Conqueror", "KCQ" }, { "Peacekeeper", "KPKR" }, { "Lawbringer", "KLWB" }, { "Centurion", "CENT" }, { "Gladiator", "GLAD" }, { "Black Prior", "BLPR" },
    { "Warmonger", "WARM" }, { "Gryphon", "GRYP" }, { "Raider", "VRD" }, { "Warlord", "VWLD" }, { "Berserker", "VBK" }, { "Valkyrie", "VVLK" }, { "Highlander", "HIGN" }, { "Shaman", "SHAM" },
    { "Jormungandr", "JORM" }, { "Kensei", "SKS" }, { "Shugoki", "SSHG" }, { "Orochi", "SOR" }, { "Nobushi", "SNBS" }, { "Shinobi", "SHIN" }, { "Aramusha", "ARAM" }, { "Hitokiri", "HITO" },
    { "Tiandi", "TIA" }, { "Zhanhu", "BTRY" } };
#define MVV_N (int)(sizeof(MVV_HEROES) / sizeof(MVV_HEROES[0]))
static volatile LONG g_mvv_off;                 /* there are "off" lines */
static int mvv_mode(uint64_t move) {            /* of a copy's recovery: the copy's */
    if (!move) return 0;
    if (MVC_IS(move)) move = MV_COPY_TAG | MVC_MOVE(move);
    for (int i = 0; i < g_mvc_cur_n && i < MV_COPIES; i++) if (g_mvc_cur[i].kind == MVC_KIND_VOICE && g_mvc_cur[i].id == move) return (int)g_mvc_cur[i].src;
    return 0;
}
static int mvv_female(uint8_t *f) {             /* from the names of his own sounds ("..._KWDF_...") */
    uint8_t *v = fl_voice(f, 0, 0);
    fhu_voice o;
    if (!v) return 0;
    voice_fill(&o, v);
    for (int i = 0; i < MVV_N; i++) { const char *p = strstr(o.name, MVV_HEROES[i].tok); if (p) return p[strlen(MVV_HEROES[i].tok)] == 'F'; }
    return 0;
}
static uint32_t mvv_line(const char *hero, int female) {       /* a line of that hero, in the fighter's own kind of voice if there is one; 0 = he has none */
    static unsigned turn;
    const char *tok = NULL;
    for (int i = 0; i < MVV_N; i++) if (!strcmp(MVV_HEROES[i].hero, hero)) tok = MVV_HEROES[i].tok;
    if (!tok) return 0;
    for (int pass = 0; pass < 2; pass++) {
        int at[64], n = 0;
        for (int i = 0; i < VC_N && n < 64; i++) {
            const char *p = strstr(g_vc_lines[i].name, tok);
            if (p && (pass || (p[strlen(tok)] == 'F') == female)) at[n++] = i;
        }
        if (n) return g_vc_lines[at[(GetTickCount64() / 50 + turn++) % (unsigned)n]].event;
    }
    return 0;
}
static const char *mvv_hero(uint8_t *f) {       /* the display name of the hero he is, from his root set */
    uint8_t *h = fhu_handler_of(f), *s = h ? *(uint8_t **)(h + 0x58) : NULL;
    uint64_t id = fhu_is_rootset(s) ? *(uint64_t *)(s + 0x18) : 0;
    if (!id || !mvdb_ready()) return "";
    for (size_t i = 0; i < sizeof(g_mva_heroanim) / sizeof(g_mva_heroanim[0]); i++)
        if (g_mva_heroanim[i].rootset == id && strncmp(g_mva_heroanim[i].key, "Npc", 3)) for (int k = 0; k < g_mvdb.nhero; k++) if (!strcmp(g_mvdb.pool + g_mvdb.hero[k].key, g_mva_heroanim[i].key)) return g_mvdb.pool + g_mvdb.hero[k].name;
    return "";
}
static int mvc_fighters(uint64_t *out, int max) {       /* movecopy.c: main thread, no lock held: the root sets of everybody in the match */
    int n = 0;
    AcquireSRWLockShared(&g_fhu_pl_lock);
    for (int i = 0; i < g_fhu_pln && n + 1 < max; i++) {
        uint8_t *h = g_fhu_pl[i].fighter ? fhu_handler_of(g_fhu_pl[i].fighter) : NULL, *s = h ? *(uint8_t **)(h + 0x58) : NULL;
        if (!fhu_is_rootset(s)) continue;
        out[n++] = *(uint64_t *)(s + 0x18); out[n++] = *(uint64_t *)(mvc_set_for(s) + 0x18);
    }
    ReleaseSRWLockShared(&g_fhu_pl_lock);
    return n;
}
/* main thread, every frame, after the fighters' moves were read: a move with a line began */
static void mvv_tick(void) {
    static struct { uint8_t *f; uint64_t move; } last[FHU_PL_MAX];
    int off = 0, any = 0;
    for (int i = 0; i < g_mvc_cur_n && i < MV_COPIES; i++) if (g_mvc_cur[i].kind == MVC_KIND_VOICE) { any = 1; off |= g_mvc_cur[i].src == 3; }
    g_mvv_off = off;
    if (!any || !mods_in_match()) return;
    struct { uint8_t *f; uint64_t move; char name[48]; } now[FHU_PL_MAX];
    int n = 0;
    AcquireSRWLockShared(&g_fhu_pl_lock);
    for (int i = 0; i < g_fhu_pln && n < FHU_PL_MAX; i++) if (g_fhu_pl[i].fighter) { now[n].f = g_fhu_pl[i].fighter; now[n].move = g_fhu_pl[i].move; snprintf(now[n].name, 48, "%s", g_fhu_pl[i].name); n++; }
    ReleaseSRWLockShared(&g_fhu_pl_lock);
    for (int i = 0; i < n; i++) {
        int began = last[i].f == now[i].f && last[i].move != now[i].move;
        last[i].f = now[i].f; last[i].move = now[i].move;
        int mode = began && !(MVC_IS(now[i].move) && MVC_SUB(now[i].move)) ? mvv_mode(now[i].move) : 0;
        if (mode != 1 && mode != 2) continue;
        uint32_t id = mvv_line(mode == 1 ? mvdb_hero_of(now[i].move) : mvv_hero(now[i].f), mvv_female(now[i].f));
        if (id) voice_say(now[i].name, now[i].f, id);
    }
}
/* any thread, for every sound that starts (hook_SoundPost): 1 = it is a voice, and its fighter is in a move with "off" */
static int mvv_silent(uint8_t *sound, uint8_t *emitter) {
    if (!g_mvv_off || !rd_ok(sound, 0x18) || !rd_ok(emitter, 0x30)) return 0;
    const char *nm = *(const char **)(sound + 0x10);
    if (!rd_ok(nm, 8) || strncmp(nm, "Play_AI_", 8)) return 0;
    uint8_t **h = *(uint8_t ***)(emitter + 0x28), *e = rd_ok(h, 8) ? *h : NULL, *f = NULL;
    AcquireSRWLockShared(&g_fhu_pl_lock);
    for (int i = 0; i < g_fhu_pln && e && !f; i++) if (g_fhu_pl[i].fighter && fl_entity(g_fhu_pl[i].fighter) == e) f = g_fhu_pl[i].fighter;
    ReleaseSRWLockShared(&g_fhu_pl_lock);
    uint8_t *d = f ? fhu_handler_of(f) : NULL, *clip = d ? *(uint8_t **)(d + 0x60) : NULL;       /* his move now (his main decision's current clip) */
    return mv_ptr_ok(clip) && rd_ok(clip, 0x20) && mvv_mode(*(uint64_t *)(clip + 0x18)) == 3;
}
