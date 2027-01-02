/* closelobby.c (included by version_proxy.c, 2027-01-01): fh_closelobby 1 (host): nobody else can come into this session, the ones who are in stay. It isn't found any
 * more either: the search for sessions of other PCs comes from the ports 63.. and gets no answer. Until the host leaves the session (back on the main menu), or 0.
 * FUN_140b7e894 (GameplaySessionOnlineHandler::HandleStormJoinRequest): may this PC join? 0 = refused, as when the session is full. */
static volatile LONG g_lobby_closed, g_lobby_refused;
static uint64_t (*orig_JoinRequest)(uint8_t *handler, int team);
static uint64_t hook_JoinRequest(uint8_t *handler, int team) {
    if (g_lobby_closed && g_link_role == 1) {
        if (InterlockedIncrement(&g_lobby_refused) <= 20) conlog("~ lobby: closed, somebody who wanted to join was refused");
        return 0;
    }
    return orig_JoinRequest(handler, team);
}
static int lobby_search(const struct sockaddr *from) {           /* a question of another PC's search that gets no answer */
    return g_lobby_closed && g_link_role == 1 && from && from->sa_family == AF_INET && ntohs(((const struct sockaddr_in *)from)->sin_port) / 100 == 63;
}
static void lobby_left(void) { if (InterlockedExchange(&g_lobby_closed, 0)) conlog("~ lobby: left, the next one is open"); InterlockedExchange(&g_lobby_refused, 0); g_lobby_host = 0; }
static void closelobby_command(void *console, const char *a) {
    int v = fh_bool_arg(a);
    if (v == -2) { console_print(console, "Usage: fh_closelobby <1 | 0>"); return; }
    if (v >= 0 && !orig_JoinRequest) { console_print(console, "fh_closelobby: not available with this game version"); return; }
    if (v >= 0 && !(g_link_role == 1 && g_lobby_host)) { console_print(console, g_link_role == 2 ? "fh_closelobby: only the host can do that" : "fh_closelobby: host a match first"); return; }
    if (v >= 0) InterlockedExchange(&g_lobby_closed, v);
    console_print(console, g_lobby_closed ? "fh_closelobby 1: nobody else can join, whoever is in stays (until you leave the lobby)" : "fh_closelobby 0: others can join");
}
static void closelobby_install(uint8_t *base) {
    static const uint8_t x[] = { 0x40, 0x55, 0x56, 0x57, 0x41, 0x56, 0x41, 0x57 };
    orig_JoinRequest = (uint64_t (*)(uint8_t *, int))install_detour_to((void **)&orig_JoinRequest, base + 0x00B7E894, x, sizeof(x), (void *)hook_JoinRequest, "JoinRequest");
}
