/* diffver.c (included by version_proxy.c, 2027-01-01): PCs with another version of FHUnchained don't get into the match (fh_allowdiffver 0, as it is from the start; 1 =
 * they do, saved as [lan] allow_diff_version). Every PC calculates the same fight, so another version ends the match for everybody sooner or later, and one that
 * comes in while it runs can do that at once. The game has such a check for itself: the question to be let in carries the game's build number, and the host refuses another
 * one. Here the low 32 bits of it also carry the checksum of the version.dll (lancheck.c), by xor:
 *   FUN_140e2c868(request, number)   makes it a part of the question (only called by FUN_140e34264, SessionStormJoinOperation)
 *   FUN_140e29adc(number, ..)        is it mine? The host's look at it is the call in FUN_140e391d8; the other caller looks at the matches that were found
 * An older version, or a game without the mod, asks with the plain number. Such a host refuses a number with a version in it; with fh_allowdiffver 1 here the plain one is
 * sent, and it works as before. The host tells the refused one why, too ("FHU1|DIFFVER|"). */
static volatile LONG g_diffver_ok = -1;            /* -1 = not read yet */
static volatile LONG g_diffver_tell;               /* a joined PC's question was refused: the link thread of the host tells it */
static volatile ULONGLONG g_diffver_asked;         /* this PC asked to be let in */
static void lc_notice(const char *t);
static uint32_t lc_version(void);                  /* lancheck.c: the checksum of our version.dll, 0 = not known */
static int diffver_allowed(void) {
    if (g_diffver_ok < 0) { char p[MAX_PATH]; offline_ini_path(p); g_diffver_ok = GetPrivateProfileIntA("lan", "allow_diff_version", 0, p) ? 1 : 0; }
    return (int)g_diffver_ok;
}
static int diffver_same(uint32_t his) {            /* host: may he come in */
    uint32_t mine = lc_version();
    if (!mine || his == mine || diffver_allowed()) return 1;
    conlog("~ lobby: somebody with %s was refused (fh_allowdiffver 1 = let them in)", his ? "another version of FHUnchained" : "an older version, or without FHUnchained,");
    InterlockedExchange(&g_diffver_tell, 3);
    static ULONGLONG shown;
    if (GetTickCount64() - shown > 60000) { shown = GetTickCount64(); lc_notice("A player with another version of FHUnchained was refused (fh_allowdiffver 1 lets them join)."); }
    return 0;
}
#define DIFFVER_BUILD (*(uint32_t *)(g_game_base + 0x043717A4))      /* the game's build number, its low 32 bits */
static uint64_t (*orig_VersionOk)(uint64_t number, int join);
static uint64_t hook_VersionOk(uint64_t number, int join) {
    const uint8_t *ra = __builtin_return_address(0);
    if (ra > g_game_base + 0x00E391D8 && ra < g_game_base + 0x00E39424) {
        uint32_t his = (uint32_t)number ^ DIFFVER_BUILD;
        if (!diffver_same(his)) return 0;
        if (his) number ^= his;
    }
    return orig_VersionOk(number, join);
}
static void diffver_send(void) { if (g_diffver_tell > 0) { InterlockedDecrement(&g_diffver_tell); link_send_all("FHU1|DIFFVER|", 13); } }      /* link thread */
static void diffver_recv(void) {
    if (g_link_role == 2 && mods_in_match()) return;
    if (!g_diffver_asked || GetTickCount64() - g_diffver_asked > 15000) return;      /* (it goes to everybody the host's game has met) */
    g_diffver_asked = 0;
    lc_notice("The host has another version of FHUnchained. You both need the same one.");
}
static void (*orig_ReqVersion)(uint8_t *req, uint64_t number);
static void hook_ReqVersion(uint8_t *req, uint64_t number) {
    g_diffver_asked = GetTickCount64();
    orig_ReqVersion(req, diffver_allowed() ? number : number ^ lc_version());
}
static void diffver_command(void *console, const char *a) {
    int v = fh_bool_arg(a);
    if (v == -2) { console_print(console, "Usage: fh_allowdiffver <1 | 0>"); return; }
    if (v >= 0) {
        char p[MAX_PATH]; offline_ini_path(p);
        InterlockedExchange(&g_diffver_ok, v);
        WritePrivateProfileStringA("lan", "allow_diff_version", v ? "1" : "0", p);
    }
    console_print(console, diffver_allowed() ? "fh_allowdiffver 1: players with another version of FHUnchained can join. The match can end for everybody then (saved)"
                                             : "fh_allowdiffver 0: only players with the same version of FHUnchained can join your matches (saved)");
}
static void diffver_install(uint8_t *base) {
    static const uint8_t x[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20 }, y[] = { 0x48, 0x8B, 0xD1, 0x48, 0xB8, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40 };
    orig_VersionOk = (uint64_t (*)(uint64_t, int))install_detour_to((void **)&orig_VersionOk, base + 0x00E29ADC, y, sizeof(y), (void *)hook_VersionOk, "VersionOk");
    if (orig_VersionOk) orig_ReqVersion = (void (*)(uint8_t *, uint64_t))install_detour_to((void **)&orig_ReqVersion, base + 0x00E2C868, x, sizeof(x), (void *)hook_ReqVersion, "ReqVersion");
}
