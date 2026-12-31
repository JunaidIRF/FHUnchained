/* modview.c (included by fhu_core.inc.c, 2026-12-26): which modifiers a fighter really has, whoever gave them (fh_mods, a quest, cards, a mod, the game), for the in-game window and
 * "fh_mods on"; and their pictures over the fighters.
 *
 * A fighter's modifiers: the list at fighter +0x9e0 (+0x9f0 its data), its +0x28 the handles of the places; FUN_1412cc49c gives the places that are taken, FUN_140bfd33c the modifier in one (+0x2c its
 * level per effect, +0x58 valid, FUN_1417e968c; +0x90 its descriptor, an object of the data).
 *
 * The pictures over a fighter: FUN_14150d02c(state, list, &n) puts those of his modifiers (state +0x50, the same list) that have one (FUN_1414cff54) into the 4 places of the UI's record of him (each: +8
 * the picture's handle, +0x10 used), the first 4 it finds. FUN_141c007b4 gives them to the scene of his health bar, which has 4 pictures (FUN_141c0185c), no more. So with [hud] all_modifiers=1 (off by
 * default) the 4 places take turns: the first 4 modifiers, the next 4 .., 2.5 s each. Only this PC's picture. */
#define MW_MAX 160
struct mw_bits { uint8_t *p; uint64_t n, x; uint8_t in[0x20]; };                      /* the game's array on the stack, as FUN_14150d02c makes it */
static void mw_begin(struct mw_bits *b) {
    memset(b, 0, sizeof(*b));
    ((void *(*)(void *, uint64_t))(g_game_base + 0x0030D550))(b, 0);
    ((void (*)(void *, void *, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t))(g_game_base + 0x002F7024))(b, b->in, 0, 0x18, 0, 1, 1, 1);
}
static void mw_end(struct mw_bits *b) { ((void (*)(void *))(g_game_base + 0x002F6FA4))(b); }

/* the arcade's modifiers on him (id and level 1-3), main thread */
static int mw_of(uint8_t *f, uint64_t *id, int *level, int max) {
    uint8_t **list = (uint8_t **)(f + 0x9e0);
    int n = 0, all = overlay_modifier_count();
    if (!rd_ok(f + 0x9e0, 0x20) || !rd_ok(*list, 0x30)) return 0;
    struct mw_bits b;
    mw_begin(&b);
    ((void (*)(void *, void *))(g_game_base + 0x012CC49C))(list, &b);
    uint32_t cnt = (uint32_t)b.n & 0x3FFF;
    uint8_t *p = b.n & 0xFFFC000 ? b.p : NULL;
    for (uint32_t i = 0; p && i < cnt && i < MW_MAX && n < max; i++) {
        uint8_t *m = ((uint8_t *(*)(void *, void *, uint32_t))(g_game_base + 0x00BFD33C))(*list, *(void **)(f + 0x9e8), (*(uint32_t **)(*list + 0x28))[p[i]]);
        if (!rd_ok(m, 0xB0) || !((char (*)(void *))(g_game_base + 0x017E968C))(m + 0x58)) continue;
        uint8_t *desc = *(uint8_t **)(m + 0x90);
        for (int k = 0; desc && k < all; k++) {
            fhu_modifier d;
            if (!overlay_modifier_get(k, &d) || handle_obj(((void *(*)(void *, uint64_t, uint64_t))(g_game_base + 0x0076C654))(g_game_base + 0x03E85C60, d.id, 0)) != desc) continue;
            int lv = 0;
            for (int e = 0; e < m[0x54] && e < 10; e++) if (((int *)(m + 0x2C))[e] + 1 > lv) lv = ((int *)(m + 0x2C))[e] + 1;
            id[n] = d.id; level[n] = lv < 1 ? 1 : lv > 3 ? 3 : lv; n++;
            break;
        }
    }
    mw_end(&b);
    return n;
}

static void mw_text(char *t, int n, uint64_t id, int level) {
    fhu_modifier d = { 0 };
    api_modifier_find(id, &d);
    snprintf(t, n, "%s %s", d.title ? d.title : "?", level == 1 ? "I" : level == 2 ? "II" : "III");
}

/* For the in-game window (its own thread draws): every half second the main thread notes what the player has on. */
static struct { int n; uint64_t id[MW_MAX]; int level[MW_MAX]; } g_mw_me;
static SRWLOCK g_mw_lock = SRWLOCK_INIT;
static volatile LONG g_mw_asked;                   /* the window is open: GetTickCount */
static void mw_tick(DWORD now) {
    static DWORD at;
    if (now - at < 500 || now - (DWORD)g_mw_asked > 3000) return;
    at = now;
    uint8_t *f = mods_in_match() ? api_fighter(api_local_name()) : NULL;
    uint64_t id[MW_MAX]; int lv[MW_MAX], n = f ? mw_of(f, id, lv, MW_MAX) : 0;
    AcquireSRWLockExclusive(&g_mw_lock);
    g_mw_me.n = n; memcpy(g_mw_me.id, id, n * sizeof(id[0])); memcpy(g_mw_me.level, lv, n * sizeof(lv[0]));
    ReleaseSRWLockExclusive(&g_mw_lock);
}
/* render thread: the i-th modifier the player has on in this match (level 1-3); 0 = no more */
int fhx_mods_have(int i, unsigned long long *id, int *level) {
    InterlockedExchange(&g_mw_asked, (LONG)GetTickCount());
    int ok = 0;
    AcquireSRWLockShared(&g_mw_lock);
    if (i >= 0 && i < g_mw_me.n && mods_in_match()) { *id = g_mw_me.id[i]; *level = g_mw_me.level[i]; ok = 1; }
    ReleaseSRWLockShared(&g_mw_lock);
    return ok;
}

/* fh_mods on [who]: main thread */
static void mw_command(void *console, const char *who) {
    while (*who == ' ') who++;
    if (!mods_in_match()) { console_print(console, "fh_mods on: only in a match"); return; }
    fhu_player p[64];
    int n = api_players(p, 64), shown = 0;
    for (int i = 0; i < n && i < 64; i++) {
        if (*who ? _stricmp(p[i].name, who) && _strnicmp(p[i].name, who, strlen(who)) && !(!_stricmp(who, "me") && p[i].is_local) : 0) continue;
        uint8_t *f = api_fighter(p[i].name);
        uint64_t id[MW_MAX]; int lv[MW_MAX], c = f ? mw_of(f, id, lv, MW_MAX) : 0;
        char m[512], one[80];
        int k = snprintf(m, sizeof(m), "%s: %d", p[i].name, c);
        for (int j = 0; j < c; j++) { mw_text(one, sizeof(one), id[j], lv[j]); if (k < 400) k += snprintf(m + k, sizeof(m) - k, "%s%s", j ? ", " : "  ", one); }
        conlog("~ mods on: %s", m);
        if (strlen(m) > 108) strcpy(m + 104, " ...");
        if (shown++ < 12) console_print(console, m);
    }
    if (!shown) console_print(console, "fh_mods on: nobody with that name");
}

/* ---- the pictures over the fighters */
static volatile LONG g_mw_icons;                   /* [hud] all_modifiers */
struct mw_icon { uint64_t x; uint8_t *handle; uint8_t used, pad[7]; };
struct mw_icons { struct mw_icon **at; uint32_t n; };
typedef void (*pfn_ModIcons)(void *state, struct mw_icons *list, uint32_t *n);
static pfn_ModIcons orig_ModIcons;
/* The game asks for every fighter in every picture. Going through all his modifiers each time cost 5 % of the time with 64 fighters who had 7 each, so his pictures are kept for a quarter of a second */
#define MWI_N 128
static struct mwi { SRWLOCK lock; void *state; ULONGLONG at; uint32_t c; struct mw_icon icon[32], *place[32]; } g_mwi[MWI_N];
static void mwi_drop(uint8_t *h) { if (!InterlockedDecrement((volatile LONG *)(h + 8)) && !(*(volatile uint32_t *)(h + 0xC) & 0xC0FFFFFF)) ((void (*)(void *, void *))(g_game_base + 0x0076C870))(g_game_base + 0x03E85C60, h); }
static struct mwi *mwi_of(void *state) {            /* his, or the one that was not asked for the longest time */
    unsigned h = (unsigned)(((uintptr_t)state >> 4) * 2654435761u >> 8) % MWI_N;
    struct mwi *old = &g_mwi[h];
    for (int k = 0; k < 8; k++) { struct mwi *m = &g_mwi[(h + k) % MWI_N]; if (m->state == state) return m; if (m->at < old->at) old = m; }
    return old;
}
static void mod_icons(void *state, struct mw_icons *list, uint32_t *n) {
    uint32_t places = list->n & 0x3FFF;
    struct mwi *m = g_mw_icons && !*n && places && places <= 16 ? mwi_of(state) : NULL;
    if (!m || !TryAcquireSRWLockExclusive(&m->lock)) { orig_ModIcons(state, list, n); return; }
    ULONGLONG now = GetTickCount64();
    if (!m->place[0]) for (int i = 0; i < 32; i++) {
        m->icon[i].handle = ((uint8_t *(*)(void *, uint64_t, uint64_t))(g_game_base + 0x0076C654))(g_game_base + 0x03E85C60, 0, 0);      /* "nothing", counted as one that holds it */
        m->place[i] = &m->icon[i];
    }
    if (m->state != state || now - m->at > 250) {
        struct mw_icons all = { m->place, 32 };
        m->c = 0; m->state = state; m->at = now;
        orig_ModIcons(state, &all, &m->c);
    }
    uint32_t pages = m->c ? (m->c + places - 1) / places : 1, from = places * ((uint32_t)(now / 2500) % pages);
    for (uint32_t i = 0; i < places; i++) {
        struct mw_icon *r = list->at[i];
        if (!r) continue;
        r->used = from + i < m->c;
        if (!r->used) continue;
        uint8_t *h = m->icon[from + i].handle, *was = r->handle;
        ++*n;
        if (h == was) continue;
        InterlockedIncrement((volatile LONG *)(h + 8));
        r->handle = h;
        mwi_drop(was);
    }
    ReleaseSRWLockExclusive(&m->lock);
}
/* fh_mods icons time: what the icons cost, measured for 5 seconds */
static volatile LONG g_mwt_on, g_mwt_calls;
static volatile LONG64 g_mwt_ticks;
static DWORD g_mwt_at;
static void hook_ModIcons(void *state, struct mw_icons *list, uint32_t *n) {
    if (!g_mwt_on) { mod_icons(state, list, n); return; }
    LARGE_INTEGER a, b;
    QueryPerformanceCounter(&a);
    mod_icons(state, list, n);
    QueryPerformanceCounter(&b);
    InterlockedIncrement(&g_mwt_calls);
    InterlockedExchangeAdd64(&g_mwt_ticks, b.QuadPart - a.QuadPart);
}
static void mw_time_start(void) { g_mwt_calls = 0; g_mwt_ticks = 0; g_mwt_at = GetTickCount(); InterlockedExchange(&g_mwt_on, 1); }
static void mw_time_tick(DWORD now) {
    if (!g_mwt_on || now - g_mwt_at < 5000) return;
    InterlockedExchange(&g_mwt_on, 0);
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    double us = g_mwt_ticks * 1e6 / f.QuadPart, s = (now - g_mwt_at) / 1000.0;
    conlog("~ mod icons (%s): %ld calls a second, %.2f us each, %.4f ms of every second", g_mw_icons ? "all" : "the game's own", (long)(g_mwt_calls / s), g_mwt_calls ? us / g_mwt_calls : 0.0, us / s / 1000);
}
static void mw_icons_set(int on) {
    char ini[MAX_PATH]; offline_ini_path(ini);
    InterlockedExchange(&g_mw_icons, on != 0);
    WritePrivateProfileStringA("hud", "all_modifiers", on ? "1" : "0", ini);
}
static void mw_install(uint8_t *base, const char *ini) {
    static const uint8_t c[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57 };
    g_mw_icons = GetPrivateProfileIntA("hud", "all_modifiers", 0, ini) != 0;
    orig_ModIcons = (pfn_ModIcons)install_detour_to((void **)&orig_ModIcons, base + 0x0150D02C, c, sizeof(c), (void *)hook_ModIcons, "ModIcons");
}
