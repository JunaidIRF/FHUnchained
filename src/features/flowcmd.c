/* ---- fh_flow (developer command, 2026-12-10) ------------------------------------------------------------------
 * Posts one of the game's flow messages by name, like the menus do (FlowPost FUN_140d11c30, main thread), to drive
 * the menu flow without input (e.g. into the training arena for tests).
 * A flow message is a global object { +0 u32 crc32(name) (the standard CRC-32, like the engine's class ids), +8 char
 * *name }, set by static initializers (e.g. 0x1400ddb58 for PlayMenuSingleplayer at 0x1446C9790: the compiler folded
 * the first character into the seed 0x46964186 it passes to FUN_14030ca7c for the rest). Every name has several
 * copies (one per source file) with the same hash, so any copy works; the command uses a real game object: the
 * first one in .data whose name and hash match. named_globals.tsv lists them (research/ghidra/named_globals.py).
 * Checked live 2026-12-10: PlayMenuSingleplayer 0x0a648190, GoToTraining 0x8661a519 = zlib.crc32(name).
 *   fh_flow <Name>        post it (prints whether a state took it)
 *   fh_flow OpenGameMenu InGameScoreboardPage_Pnx   (in a match) a page of the game over the match
 *   fh_flow order <file id> <order id> [difficulty 0-3]   start a story mission: its OrderDescriptor goes to what the mission's card calls (FUN_1418d1a00 -> FUN_141104a34)
 *   fh_flow list [text]   the message objects in memory (names containing text) */

static int flow_section(const char *name, uint8_t **start, size_t *size, size_t *image) {
    uint8_t *b = g_game_base;
    IMAGE_NT_HEADERS64 *nt = (IMAGE_NT_HEADERS64 *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
    IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
    if (image) *image = nt->OptionalHeader.SizeOfImage;
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++, s++)
        if (!strncmp((const char *)s->Name, name, 8)) { *start = b + s->VirtualAddress; *size = s->Misc.VirtualSize; return 1; }
    return 0;
}
static uint32_t flow_hash(const char *s) {            /* standard CRC-32 (zlib) */
    uint32_t c = 0xFFFFFFFFu;
    for (; *s; s++) { c ^= (uint8_t)*s; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1))); }
    return ~c;
}

/* calls fn(obj, name) for every flow message object in .data; stops when fn returns nonzero */
static uint8_t *flow_each(int (*fn)(uint8_t *obj, const char *name, void *u), void *u) {
    uint8_t *d, *r; size_t dn, rn, img;
    if (!flow_section(".data", &d, &dn, &img) || !flow_section(".rdata", &r, &rn, NULL)) return NULL;
    for (uint8_t *p = d; p + 16 <= d + dn; p += 8) {
        const char *n = *(const char *const *)(p + 8);
        if ((const uint8_t *)n < r || (const uint8_t *)n >= r + rn - 1) continue;
        size_t k = 0;
        while (k < 80 && n[k] > 32 && n[k] < 127) k++;
        if (k < 3 || n[k] != 0) continue;
        if (*(uint32_t *)p != flow_hash(n)) continue;
        if (fn(p, n, u)) return p;
    }
    return NULL;
}
static int flow_has(const char *s, const char *t) {      /* t in s, case ignored */
    size_t n = strlen(t);
    for (; *s; s++) if (!_strnicmp(s, t, n)) return 1;
    return !n;
}
struct flow_q { const char *want; void *console; int shown, total; char seen[512][48]; int nseen; };
static int flow_match(uint8_t *obj, const char *name, void *u) { (void)obj; return !strcmp(name, ((struct flow_q *)u)->want); }
static int flow_list(uint8_t *obj, const char *name, void *u) {
    struct flow_q *q = u;
    if (q->want && !flow_has(name, q->want)) return 0;
    for (int i = 0; i < q->nseen; i++) if (!strcmp(q->seen[i], name)) return 0;   /* one line per name */
    if (q->nseen < 512) snprintf(q->seen[q->nseen++], 48, "%s", name);
    q->total++;
    if (q->shown < 120) {
        char m[128];
        snprintf(m, sizeof(m), "  %-44s 0x%llX", name, (unsigned long long)(obj - g_game_base) + 0x140000000ULL);
        console_print(q->console, m);
        q->shown++;
    }
    return 0;
}

static int dl_load_inner(uint64_t head, uint64_t id);      /* dataload.c */
static void flow_command(void *console, const char *a) {
    char w[64] = "", x[64] = "";
    int n = sscanf(a, "%63s %63s", w, x);
    if (!orig_FlowPost) { console_print(console, "fh_flow: not available (FlowPost not hooked)"); return; }
    if (n < 1) { console_print(console, "Usage: fh_flow <MessageName> | list [text]   (developer)"); return; }
    unsigned long long file = 0, order = 0;
    int hard = 0;
    if (!_stricmp(w, "order") && sscanf(a, "%*s %llx %llx %d", &file, &order, &hard) >= 2) {
        char t[120];
        uint8_t *o = handle_obj(((void *(*)(void *, uint64_t, uint64_t))(g_game_base + 0x0076C654))(g_game_base + 0x03E85C60, order, 0));
        if (!rd_ok(o, 0x350)) snprintf(t, sizeof(t), "fh_flow order: not in memory, %s", dl_load_inner(file, order) ? "loading it: say it again" : "can't be loaded");
        else snprintf(t, sizeof(t), "fh_flow order: %d (0 = started)", ((int (*)(uint32_t, void *, uint32_t, uint32_t))(g_game_base + 0x01104A34))(0, o, 0, (uint32_t)hard));
        console_print(console, t);
        return;
    }
    static struct flow_q q;
    memset(&q, 0, sizeof(q));
    q.console = console;
    if (!_stricmp(w, "list")) {
        q.want = n >= 2 ? x : NULL;
        flow_each(flow_list, &q);
        char m[96];
        snprintf(m, sizeof(m), "fh_flow: %d message name(s)%s", q.total, q.total > q.shown ? " (first 120 shown)" : "");
        console_print(console, m);
        return;
    }
    q.want = w;
    uint8_t *obj = flow_each(flow_match, &q);
    char m[160];
    if (!obj) { snprintf(m, sizeof(m), "fh_flow: no message %s (fh_flow list <text>)", w); console_print(console, m); return; }
    struct { void *vt; void *page; uint32_t player; uint8_t on; } menu = { g_game_base + 0x033C22C8, NULL, 0, 1 };      /* what OpenGameMenu takes along: the page (FUN_14174e2c8) */
    int page = n >= 2 && !strcmp(w, "OpenGameMenu");
    if (page) ((void (*)(void *, const char *))(g_game_base + 0x0030033C))(&menu.page, x);
    char taken = orig_FlowPost(obj, page ? (void *)&menu : NULL);
    snprintf(m, sizeof(m), "fh_flow: %s (0x%llX) posted, taken=%d", w, (unsigned long long)(obj - g_game_base) + 0x140000000ULL, taken);
    console_print(console, m);
    conlog("~ %s", m);
}

/* ---- fh_autostart (developer, 2026-12-10): leave the "press start" screen without input.
 * The boot sequencer FUN_140d1886c (state +0x34; step 3 = the press start screen) asks FUN_140d17a6c(any) which
 * controller pressed Start (-1 = none yet) and then goes on exactly as after a key press (posts the next flow
 * message, sign-in page, first-time flow, main menu). With the flag set, the next "none yet" answer becomes
 * controller 0, once. Used by the unattended tests (tests/live/fhlive.py). */
#define PRESSSTART_PAD_RVA 0x00D17A6C
typedef short (*pfn_pressstart_pad)(char any);
static pfn_pressstart_pad orig_PressStartPad;
static volatile LONG g_autostart;
static short hook_PressStartPad(char any) {
    short r = orig_PressStartPad(any);
    if (r == -1 && InterlockedExchange(&g_autostart, 0)) {
        conlog("~ fh_autostart: press start taken as controller 0");
        return 0;
    }
    return r;
}
static void flowcmd_install(uint8_t *base) {
    static const uint8_t e[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18 };
    orig_PressStartPad = (pfn_pressstart_pad)install_detour_to((void **)&orig_PressStartPad, base + PRESSSTART_PAD_RVA, e, sizeof(e), (void *)hook_PressStartPad, "PressStartPad");
}
static void autostart_command(void *console) {
    if (!orig_PressStartPad) { console_print(console, "fh_autostart: not available (hook not installed)"); return; }
    InterlockedExchange(&g_autostart, 1);
    console_print(console, "fh_autostart: the press start screen goes on by itself (once)");
}

/* ---- fh_match <mode> [map number] (developer, 2026-12-22) ------------------------------------------------------------
 * A match in any of the game's modes without the CREATE MATCH page, for unattended tests. The menu's Hero Tactics (fh_flow HeroTactics) starts a
 * match by itself: FUN_1416a4980 -> FUN_1416a4bd8(match settings, player) takes the mode from FUN_141ad2380 (the current Hero Tactics' mode
 * object), picks a random map that has it (FUN_140bd54e0(map, mode id)) and goes to SessionStart, like CREATE MATCH does. While fh_match
 * is on, that one gets another mode, and only the map with that number.
 * The modes: the maps (DAT_14436a388 +0xF0, count +0xF8) and for each FUN_14070a858(map, list) = its modes {name, mode id, id}, the names the
 * page shows as World Game Mode. */
struct fm_arr { void *p; uint32_t n, pad; uint64_t more; };
static struct { char name[64]; uint64_t id; int maps; } g_fm_modes[200];
static int g_fm_nmodes, g_fm_mode = -1;          /* -1 = Hero Tactics as it is */
static char g_fm_map[48];
static int g_fm_in;                              /* inside FUN_1416a4bd8 (main thread) */
static const char *fm_text(void *s) { return rd_ok(s, 0x10) ? (const char *)s + 0xc : ""; }      /* a string of the engine */
static void fm_modes(void) {                     /* main thread */
    if (g_fm_nmodes) return;
    uint8_t *m = *(uint8_t **)(g_game_base + 0x0436A388);
    uint32_t n = rd_ok(m, 0x100) ? *(uint32_t *)(m + 0xF8) & 0x3fff : 0;
    uint8_t **maps = n ? *(uint8_t ***)(m + 0xF0) : NULL;
    if (!n || !rd_ok(maps, 8 * n)) return;
    for (uint32_t i = 0; i < n; i++) {
        if (!maps[i]) continue;
        struct fm_arr l = { 0 }, t = { 0 };
        ((void (*)(void *, int))(g_game_base + 0x002F9C80))(&l, 0);
        ((void (*)(void *, int))(g_game_base + 0x0030DCE8))(&t, 0);
        ((void (*)(void *, void *, void *))(g_game_base + 0x0070A858))(maps[i], &l, &t);
        for (uint32_t k = 0; k < (l.n & 0x3fff); k++) {
            uint8_t *e = (uint8_t *)l.p + 0x18 * k;
            const char *name = fm_text(*(void **)e);
            int at = 0;
            while (at < g_fm_nmodes && (g_fm_modes[at].id != *(uint64_t *)(e + 8) || strncmp(g_fm_modes[at].name, name, 63))) at++;
            if (at == g_fm_nmodes) {
                if (g_fm_nmodes >= 200) continue;
                snprintf(g_fm_modes[at].name, 64, "%s", name);
                g_fm_modes[at].id = *(uint64_t *)(e + 8);
                g_fm_nmodes++;
            }
            g_fm_modes[at].maps++;
        }
        ((void (*)(void *))(g_game_base + 0x00942CC4))(&l);
        ((void (*)(void *))(g_game_base + 0x0030DD58))(&t);
    }
}
typedef uint64_t (*pfn_FmPick)(void *settings, void *player);
typedef uint64_t (*pfn_FmHas)(uint8_t *map, uint64_t mode);
static pfn_FmPick orig_FmPick;
static pfn_FmHas orig_FmHas;
static uint64_t hook_FmPick(void *settings, void *player) {
    g_fm_in = g_fm_mode >= 0;
    uint64_t r = orig_FmPick(settings, player);
    if (g_fm_in) conlog((char)r ? "~ match: %s starts" : "! match: no map for %s (or nobody signed in)", g_fm_modes[g_fm_mode].name);
    g_fm_in = 0;
    return r;
}
/* fh_match on a LAN: Hero Tactics gives no match options, and SessionStart makes them itself (FUN_141141f40), but puts the mode's teams in only for some kinds of match, not for the kind others can join (1). So they are
 * made here in the same way as for a match on one PC (2), with the teams, where fh_teamsize comes in, as from CREATE MATCH. Without them the teams were not there for more bots (fh_bots add). 0 = none */
typedef void (*pfn_MakeOptions)(int player, void *lobby, uint8_t *o, int kind, void *mode, uint64_t f18, uint64_t world, uint64_t division, uint64_t context, uint64_t location, uint8_t f5c, uint8_t f5f, uint32_t *f5d,
                                uint32_t f44, uint8_t a3, uint8_t zero, uint8_t f60, uint32_t f58, uint8_t f5e);
static uint64_t fm_options(uint8_t *m, uint8_t *o, int player, int a3, uint32_t a5) {
    void *mode = g_fm_mode >= 0 && rd_ok(m, 0x70) ? handle_obj(*(void **)(m + 0x10)) : NULL;
    if (!mode) return 0;
    uint32_t f5d = m[0x5d] * 0x010101u;
    const uint64_t *q = (const uint64_t *)m;
    ((void (*)(void *))(g_game_base + 0x00B66C54))(o);
    *(uint32_t *)(o + 0x1A0) = a5;
    o[0x18C] = 1;
    ((pfn_MakeOptions)(g_game_base + 0x01141F40))(player, NULL, o, 2, mode, q[3], q[4], q[5], q[6], q[7], m[0x5c], m[0x5f], &f5d, *(uint32_t *)(m + 0x44), (uint8_t)a3, 0, m[0x60], *(uint32_t *)(m + 0x58), m[0x5e]);
    *(uint32_t *)(o + 0x1AC) = 1;
    return (uint64_t)(uintptr_t)o;
}
static void *hook_FmMode(void *mgr) {            /* the original's first instructions can't be moved, so it is never called */
    if (!g_fm_in) {
        uint8_t *p = ((uint8_t *(*)(void *))(g_game_base + 0x0183409C))(mgr);
        return p ? handle_obj(*(void **)(p + 0x2d8)) : NULL;
    }
    void *h = ((void *(*)(void *, uint64_t, uint64_t))(g_game_base + 0x0076C654))(g_game_base + 0x03E85C60, g_fm_modes[g_fm_mode].id, 0);
    void *o = handle_obj(h);                     /* (one reference kept each time) */
    if (!o) conlog("! match: the mode %s is not loaded", g_fm_modes[g_fm_mode].name);
    return o;
}
static uint64_t hook_FmHas(uint8_t *map, uint64_t mode) {
    uint64_t r = orig_FmHas(map, mode);
    if (!g_fm_in || !(char)r || !rd_ok(map, 0x38)) return r;
    uint64_t want = strtoull(g_fm_map, NULL, 10);       /* map: +0 the division, +8 the context, +0x10 the world, as the log's "session start" line has them */
    if ((*(uint32_t *)(map + 0x30) & 0x3fff) == 0 || (want && *(uint64_t *)map != want && *(uint64_t *)(map + 0x10) != want)) return 0;
    return r;
}
static void fm_install(uint8_t *base) {
    static const uint8_t pick_e[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10 }, has_e[] = { 0xF7, 0x41, 0x30, 0xFF, 0x3F, 0x00, 0x00 };
    static const uint8_t mode_e[] = { 0x48, 0x83, 0xEC, 0x28, 0xE8, 0x13, 0x1D, 0xD6, 0xFF };
    orig_FmPick = (pfn_FmPick)install_detour_to((void **)&orig_FmPick, base + 0x016A4BD8, pick_e, sizeof(pick_e), (void *)hook_FmPick, "MatchPick");
    install_detour(base + 0x01AD2380, mode_e, sizeof(mode_e), (void *)hook_FmMode, "MatchMode");
    orig_FmHas = (pfn_FmHas)install_detour_to((void **)&orig_FmHas, base + 0x00BD54E0, has_e, sizeof(has_e), (void *)hook_FmHas, "MapHasMode");
}
static int fh_is_off(const char *s);
static void match_command(void *console, const char *a) {
    char w[64] = "", x[48] = "", m[160];
    int n = sscanf(a ? a : "", "%63s %47s", w, x);
    fm_modes();
    if (n < 1 || !_stricmp(w, "list")) {
        int k = 0;
        for (int i = 0; i < g_fm_nmodes; i++) {
            if (x[0] && !flow_has(g_fm_modes[i].name, x)) continue;
            if (k + (int)strlen(g_fm_modes[i].name) > 96) { console_print(console, m); k = 0; }
            k += snprintf(m + k, sizeof(m) - k, "%s%s (%d)", k ? ", " : "  ", g_fm_modes[i].name, g_fm_modes[i].maps);
        }
        if (k) console_print(console, m);
        console_print(console, "Usage: fh_match <mode> [map number: world or division, from the log] in the main menu | fh_match 0 | fh_match list [text]   (number = maps)");
        return;
    }
    if (!_stricmp(w, "hero")) {                     /* developer: who is chosen first in the next lobby (the last one played), the number the log has after LastPlayedCharacter */
        uint8_t r[0x40] = { 0 };
        ((void *(*)(void *, uint64_t, uint64_t))(g_game_base + 0x01F3D42C))(r, 0, strtoull(x, NULL, 10));
        ((void (*)(void *))(g_game_base + 0x0065E974))(r);
        console_print(console, "fh_match hero: done"); return;
    }
    if (fh_is_off(w)) { g_fm_mode = -1; console_print(console, "fh_match 0: Hero Tactics is itself again"); return; }
    int at = -1;
    for (int i = 0; i < g_fm_nmodes && at < 0; i++) {        /* Ice_Brawlers = Ice Brawlers */
        const char *q = g_fm_modes[i].name; size_t k = 0;
        while (q[k] && (tolower((unsigned char)q[k]) == tolower((unsigned char)w[k]) || (q[k] == ' ' && w[k] == '_'))) k++;
        if (!q[k] && !w[k]) at = i;
    }
    if (at < 0) { snprintf(m, sizeof(m), "fh_match: no mode %s (fh_match list)", w); console_print(console, m); return; }
    g_fm_mode = at;
    snprintf(g_fm_map, sizeof(g_fm_map), "%s", x);
    snprintf(m, sizeof(m), "fh_match: the next Hero Tactics is %s%s%s (start it: fh_flow HeroTactics)", w, x[0] ? ", map " : "", x);
    console_print(console, m);
}

/* ---- fh_lan (developer, 2026-12-26): a LAN match without input, for tests with two games on one PC
 * (tests/live/fhtwo.py). Joining: what the dev menu's JOIN MATCH page does (UIMenuItemSourceCustomMatches): a
 * search object (made by FUN_140bd961c; FUN_140bd96c8 = time to ask again, FUN_140bd9714 asks, +0x28 = answered,
 * the matches at +0x10: count +0x18, 0xe0 bytes each) and FUN_140bdb908(sessions, match, player) for the click.
 * Hosting: fh_storycoop makes any match the menu starts one that can be joined. */
static uint64_t g_ljoin[0x20];
static ULONGLONG g_ljoin_until;
static void lan_join_tick(void) {                /* main thread, every frame */
    if (!g_ljoin_until) return;
    uint8_t *s = (uint8_t *)g_ljoin;
    if (GetTickCount64() > g_ljoin_until) { g_ljoin_until = 0; conlog("! fh_lan join: no match found"); return; }
    if (s[0x28]) {
        uint32_t n = *(uint32_t *)(s + 0x18) & 0x3fff;
        uint8_t *e = *(uint8_t **)(s + 0x10);
        uint32_t k = 0;                          /* kind 12 = a custom match, as the page takes them (the host's party is in the list too) */
        while (k < n && rd_ok(e + 0xe0 * k, 0xe0) && ((uint32_t (*)(void *))(g_game_base + 0x0035B060))(e + 0xe0 * k) != 12) k++;
        if (k < n && rd_ok(e += 0xe0 * k, 0xe0)) {
            int me = ((int (*)(void))(g_game_base + 0x01101784))();
            char ok = ((char (*)(void *, void *, int))(g_game_base + 0x00BDB908))(*(void **)(g_game_base + 0x042BBA58), e, me);
            conlog("~ fh_lan join: %u match(es) found, joining number %u: %s", n, k + 1, ok ? "yes" : "refused");
            if (ok) { g_ljoin_until = 0; return; }
        }
        ((void (*)(void *))(g_game_base + 0x00BD96B8))(s);
    }
    if ((char)((uint64_t (*)(void *, uint32_t, uint32_t))(g_game_base + 0x00BD96C8))(s, 3000, 5000))
        ((void (*)(void *))(g_game_base + 0x00BD9714))(s);
}
/* fh_lan report 1: when a step was not the same on two PCs (FUN_140b8b4e8 calls FUN_140bfc0e8(snapshots, time, ..)), what this PC had goes to
 * <game>\\fh_snap_<time>.bin (the bytes that are compared) and .xml (the game's own list of them with names). tools: tests/live/fhtwo_diff.py */
static volatile LONG g_snap_report;
typedef void (*pfn_SnapReport)(uint8_t *mgr, uint32_t time, char a, char b);
static pfn_SnapReport orig_SnapReport;
static void hook_SnapReport(uint8_t *mgr, uint32_t time, char a, char b) {
    static int files;
    uint8_t *s = g_snap_report && files < 12 ? ((uint8_t *(*)(uint8_t *, uint32_t))(g_game_base + 0x00BFB53C))(mgr, time) : NULL;
    if (g_snap_report && !s) conlog("! fh_lan report: no snapshot of %u", time);
    if (rd_ok(s, 0xC0)) {
        char p[MAX_PATH];
        uint32_t n = *(uint32_t *)(s + 0xB0);
        files++;
        char q[32];
        snprintf(q, sizeof(q), "fh_snap_%u.bin", time); game_dir_file(p, q);
        FILE *f = fopen(p, "wb");
        if (f) { if (rd_ok(*(void **)(s + 0xA8), n)) fwrite(*(void **)(s + 0xA8), 1, n, f); fclose(f); }
        uint8_t *c = ((uint8_t *(*)(uint8_t *))(g_game_base + 0x00BF9128))(s);
        char ok = c && ((char (*)(uint8_t *))(g_game_base + 0x00BF9694))(c);
        snprintf(q, sizeof(q), "fh_snap_%u.xml", time); game_dir_file(p, q);
        if (ok) ((void (*)(uint8_t *, const char *))(g_game_base + 0x00BFA108))(c, p);
        conlog("~ fh_lan report: %u has %u bytes, sums %08x %08x, read back: %s", time, n, *(uint32_t *)(s + 4), *(uint32_t *)(s + 8), ok ? "yes" : "NO");
        if (c) ((void (*)(uint8_t *, uint8_t *))(g_game_base + 0x00BFB660))(mgr, c);
    }
    orig_SnapReport(mgr, time, a, b);
}
/* ... and every event of the fight that comes for a moment this PC has already closed: the game ends the match then (error 6-162, FUN_140bb16d8). FUN_140b9ee80 takes
 * all events; a moment is closed when every fighter's owner has sent so far (+0x188 of a fighter), at the latest after 4.8 s (FUN_140b8a070). */
typedef void (*pfn_SimEvent)(uint8_t *ses, uint32_t time, uint16_t n, uint32_t type, void *data, uint32_t p6, uint32_t p7, uint32_t peer);
static pfn_SimEvent orig_SimEvent;
static void hook_SimEvent(uint8_t *ses, uint32_t time, uint16_t n, uint32_t type, void *data, uint32_t p6, uint32_t p7, uint32_t peer) {
    if (g_snap_report && rd_ok(ses, 0x8A0) && rd_ok(*(void **)(ses + 0x898), 0x18)) {
        uint32_t closed = *(uint32_t *)(*(uint8_t **)(ses + 0x898) + 0x14);
        if (closed != 0xFFFFFFFF && time < closed) {
            uint8_t *m = *(uint8_t **)(ses + 0x880), **l = rd_ok(m, 0x820) ? *(uint8_t ***)(m + 0x810) : NULL;
            uint32_t c = l ? *(uint32_t *)(m + 0x818) & 0x3fff : 0;
            conlog("! late event: type %08x at %u from peer %u, closed up to %u, now %u, %u fighters", type, time, peer, closed, sim_seen(), c);
            for (uint32_t i = 0; i < c && i < 40 && rd_ok(l, 8 * c); i++)
                if (rd_ok(l[i], 0x198)) conlog("!  fighter %u: kind %u, state %u, since %u, sent up to %u", i, *(uint32_t *)(l[i] + 0x5C), *(uint32_t *)(l[i] + 0x190), *(uint32_t *)(l[i] + 0x180), *(uint32_t *)(l[i] + 0x188));
        }
    }
    orig_SimEvent(ses, time, n, type, data, p6, p7, peer);
}
/* fh_lan report 1 also looks at the game's cache of its files (143e85eb0, filecache.cpp): the list of its 64 KB pages (first one +0x98, each 0x30 bytes: file, page, size, sum, .., +0x20 the one before,
 * +0x28 the next, in up to four blocks of 1 MB at +0x150). Seen overwritten once (2027-01-02, crash at 65a8f3). Says after which part of the frame it is broken. */
static int cache_bad(const uint8_t *e) {
    uint8_t **b = (uint8_t **)(g_game_base + 0x3E85EB0 + 0x150);
    for (int i = 0; i < 4; i++) if (b[i] && e >= b[i] && e < b[i] + 0x5555 * 0x30) return (e - b[i]) % 0x30 != 0;
    return 1;
}
static void cache_check(const char *where) {
    static int told;
    if (!g_snap_report || told) return;
    CRITICAL_SECTION *cs = (CRITICAL_SECTION *)(g_game_base + 0x3E85EB0 + 0xB8);
    if (!TryEnterCriticalSection(cs)) return;
    uint8_t *e = *(uint8_t **)(g_game_base + 0x3E85EB0 + 0x98), *was = NULL; int n = 0;
    while (e && n < 200000 && !cache_bad(e)) { was = e; e = *(uint8_t **)(e + 0x28); n++; }
    if (!e) for (e = *(uint8_t **)(g_game_base + 0x3E85EB0 + 0xA0), n = 0; e && n < 200000 && !cache_bad(e); n++) { was = e; e = *(uint8_t **)(e + 0x20); }
    if (e) {
        told = 1;
        conlog("! file cache: broken after %s: entry %d %p goes to %p", where, n, (void *)was, (void *)e);
        for (int k = -6; was && k < 9; k++) { const uint64_t *q = (const uint64_t *)(was + k * 0x20); if (rd_ok((void *)q, 0x20)) conlog("!  %p: %016llx %016llx %016llx %016llx", (void *)q, (unsigned long long)q[0], (unsigned long long)q[1], (unsigned long long)q[2], (unsigned long long)q[3]); }
    }
    LeaveCriticalSection(cs);
}
/* fh_pad <x> <y> [buttons, hex as in XINPUT_GAMEPAD] [ms] [left trigger 0-255] [right] [right stick x y]: sticks -100..100 */
static void pad_command(void *console, const char *a) {
    int x = 0, y = 0, ms = 1000, lt = 0, rt = 0, rx = 0, ry = 0;
    unsigned b = 0;
    if (sscanf(a ? a : "", "%d %d %x %d %d %d %d %d", &x, &y, &b, &ms, &lt, &rt, &rx, &ry) < 1) { console_print(console, "Usage: fh_pad <x> <y> [buttons] [ms] [lt] [rt] [rx ry]   (developer)"); return; }
    g_vpad.until = 0;
    *(WORD *)g_vpad.pad = (WORD)b; g_vpad.pad[2] = (uint8_t)lt; g_vpad.pad[3] = (uint8_t)rt;
    int v[4] = { x, y, rx, ry };
    for (int i = 0; i < 4; i++) ((short *)(g_vpad.pad + 4))[i] = (short)(v[i] * 327);
    InterlockedExchange(&g_vpad.on, 1);
    g_vpad.until = GetTickCount64() + ms;
    char m[96];
    snprintf(m, sizeof(m), "fh_pad: pressed (read %ld times since the last one, %ld with something pressed)", InterlockedExchange(&g_vpad.asked, 0), InterlockedExchange(&g_vpad.held, 0));
    console_print(console, m);
}
static void runs_write(void); static volatile LONG g_runs_on;
static volatile LONG g_bk_slow;                   /* botspawn.c */
static volatile LONG g_keep_off;                   /* fh_lan keep 0 (developer): without keep.c, to see what it is for */
static void lan_command(void *console, const char *a) {
    char w[32] = "";
    int v = 0, v2 = 0;
    sscanf(a ? a : "", "%31s %d %d", w, &v, &v2);
    if (!_stricmp(w, "join")) {
        static int made;
        if (!made) { made = 1; ((void *(*)(void *))(g_game_base + 0x00BD961C))(g_ljoin); }
        else { ((void (*)(void *))(g_game_base + 0x00BD96B8))(g_ljoin); g_ljoin[6] = 0x7fffffffffffffffull; }      /* what the last search found is old: ask now */
        g_ljoin_until = GetTickCount64() + (v > 0 ? v : 120) * 1000ULL;
        console_print(console, "fh_lan join: looking for a match on the LAN");
    } else if (!_stricmp(w, "trace")) {
        InterlockedExchange(&g_lan_search, v != 0);
        console_print(console, v ? "fh_lan trace 1: the search's packets go to the log" : "fh_lan trace 0");
    } else if (!_stricmp(w, "lag")) {
        lag_set(v, v2);
        console_print(console, v > 0 ? "fh_lan lag: what this PC sends leaves later" : "fh_lan lag: off");
    } else if (!_stricmp(w, "slow")) {
        InterlockedExchange(&g_bk_slow, v);
        console_print(console, "fh_lan slow: set");
    } else if (!_stricmp(w, "runs")) {
        if (!v) runs_write();
        InterlockedExchange(&g_runs_on, v != 0);
        console_print(console, v ? "fh_lan runs 1" : "fh_lan runs 0: written to fh_runs.txt");
    } else if (!_stricmp(w, "keep")) {
        InterlockedExchange(&g_keep_off, !v);
        console_print(console, v ? "fh_lan keep 1" : "fh_lan keep 0: feats and jumps forget when the fight goes back");
    } else if (!_stricmp(w, "leave")) {          /* out of the match (or the lobby), back to the menu: FUN_140bdcd18(sessions, ..) */
        ((void (*)(void *, int))(g_game_base + 0x00BDCD18))(*(void **)(g_game_base + 0x042BBA58), 0);
        console_print(console, "fh_lan leave: done");
    } else if (!_stricmp(w, "pick")) {           /* this player into team v, as a click on the team page: FUN_14173d18c(his record, team) */
        uint8_t *u = *(uint8_t **)(g_game_base + 0x0436A5A0);
        if (rd_ok(u, 0x2240) && v > 0) ((void (*)(void *, int))(g_game_base + 0x0173D18C))(u + 0x2080, v);
        console_print(console, v > 0 ? "fh_lan pick: asked" : "fh_lan pick <team>");
    } else if (!_stricmp(w, "team")) {           /* the team page's own choice for whoever has no team yet, FUN_14173d1b4 */
        uint32_t r[4] = { 0 };
        ((void (*)(uint32_t *))(g_game_base + 0x0173D1B4))(r);
        uint8_t **g = *(uint8_t ***)(g_game_base + 0x0436A388), *s = rd_ok(g, 8) && rd_ok(*g, 0x10) ? *(uint8_t **)(*g + 8) : NULL;
        if (v && rd_ok(s, 0x260)) *(int *)(s + 0x258) = 0;      /* fh_lan team 1, on the host: the time to choose is over (FUN_140ba27c4) */
        console_print(console, "fh_lan team: chosen");
    } else if (!_stricmp(w, "report")) {         /* the game writes GameplaySimulationSnapshot*.xml when two PCs differ (FUN_140bfc0e8) */
        static const uint8_t e[] = { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x68, 0x10, 0x48, 0x89, 0x70, 0x18 };
        if (!orig_SnapReport) orig_SnapReport = (pfn_SnapReport)install_detour_to((void **)&orig_SnapReport, g_game_base + 0x00BFC0E8, e, sizeof(e), (void *)hook_SnapReport, "SnapReport");
        static const uint8_t v2e[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18 };
        if (!orig_SimEvent) orig_SimEvent = (pfn_SimEvent)install_detour_to((void **)&orig_SimEvent, g_game_base + 0x00B9EE80, v2e, sizeof(v2e), (void *)hook_SimEvent, "SimEvent");
        InterlockedExchange(&g_snap_report, v != 0);
        *(uint8_t *)(g_game_base + 0x046324BC) = v != 0;
        console_print(console, v ? "fh_lan report: the game writes its reports" : "fh_lan report: off");
    } else console_print(console, "Usage: fh_lan join [seconds] | fh_lan team | fh_lan pick <team> | fh_lan leave | fh_lan report 1 | 0 | fh_lan lag <ms> [more]   (developer)");
}
