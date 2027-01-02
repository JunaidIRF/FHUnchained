/* storywait.c (included by version_proxy.c, 2027-01-02): the waiting room of a story mission for more than one (fh_storycoop 1).
 * Others can only come in before the fight is set up, and a mission goes straight on: whoever wanted to join had to do it in the middle of the loading. A session goes through the state "Team Selection"
 * (FUN_140bb81a8 looks every frame whether it is over); a mission has no teams to choose and is through it in 4 s, but it is the state others join in. So here the host stays in it until he starts, and a screen shows
 * who is there. The others stay in the same state by themselves until the host's time for the next one comes (+0x440), and see who is there too ("FHU1|SWAIT|<1 waiting, 0 over>|<name>|..", every second). */
static volatile LONG g_sw_go, g_sw_leave;          /* the host has started it; back to the menu */
static volatile ULONGLONG g_sw_held;               /* host: when the session was held last */
static volatile ULONGLONG g_sw_heard;              /* joined: when the host said last that he waits */
#define SW_NAMES 24                                 /* (many play the story with 6 or more) */
static char g_sw_names[SW_NAMES][48]; static volatile LONG g_sw_n;      /* joined: who is there */
typedef void (*pfn_TeamState)(uint8_t *session);
static pfn_TeamState orig_TeamState;
static int sw_waiting(void) { ULONGLONG t = g_link_role == 2 ? g_sw_heard : g_sw_held; return t && GetTickCount64() - t < 3000; }
static void hook_TeamState(uint8_t *s) {
    if (g_story_match == 1 && g_link_role == 1 && !g_sw_go && rd_ok(s, 0x280)) {
        if (!g_sw_held) conlog("~ story co-op: waiting for the others until the host starts");
        g_sw_held = GetTickCount64();
        return;
    }
    if (g_story_match == 1 && g_link_role == 1 && g_sw_go && rd_ok(s, 0x280)) *(int *)(s + 0x258) = 0;      /* no time for choosing teams on top (FUN_140ba27c4) */
    orig_TeamState(s);
}
static void sw_new(void) { InterlockedExchange(&g_sw_go, 0); InterlockedExchange(&g_sw_leave, 0); g_sw_held = 0; g_sw_heard = 0; }      /* a mission's session begins (hook_SessLobby) */
static void sw_start(void) { if (g_link_role == 1 && sw_waiting()) { InterlockedExchange(&g_sw_go, 1); g_sw_held = 0; conlog("~ story co-op: the host starts with %ld player(s)", (long)g_sess_player_n); } }
static void sw_recv(const char *t) {               /* link thread: after "FHU1|SWAIT|" */
    LONG n = 0;
    if (g_link_role != 2) return;
    if (t[0] != '1') { g_sw_heard = 0; return; }
    for (const char *p = strchr(t, '|'); p && n < SW_NAMES; p = strchr(p + 1, '|')) { int k = (int)strcspn(p + 1, "|"); if (k > 0 && k < 48) snprintf(g_sw_names[n++], 48, "%.*s", k, p + 1); }
    InterlockedExchange(&g_sw_n, n);
    g_sw_heard = GetTickCount64();
}
static int sw_says(char *b, size_t n) {            /* for the console: who is in the waiting room */
    if (!sw_waiting()) return 0;
    LONG c = g_link_role == 1 ? g_sess_player_n : g_sw_n; int k = snprintf(b, n, "Waiting room:");
    for (LONG i = 0; i < c && i < SW_NAMES && k < (int)n - 52; i++) k += snprintf(b + k, n - k, "%s %s", i ? "," : "", g_link_role == 1 ? g_sess_players[i] : g_sw_names[i]);
    return 1;
}
/* the screen, render thread */
static void sw_draw(const fhu_ui *ui, void *u) {
    (void)u;
    const int host = g_link_role == 1;
    LONG n = host ? g_sess_player_n : g_sw_n;
    char t[64];
    if (!sw_waiting()) { ui->close(); return; }
    ui->begin(0.88f, 0);
    ui->page_title("Story together");
    /* the buttons first: they stay where they are when somebody comes in */
    float y = FHU_OPT_Y;
    if (host) {
        ui->tips("Friends join now with CUSTOM MATCH > JOIN MATCH. Start when everybody is here: nobody can join after that.");
        if (ui->list_item(FHU_OPT_X, y, 520, "Start the mission")) sw_start();
        y += FHU_OPT_ROW;
    } else ui->tips("The host starts the mission.");
    if (ui->list_item(FHU_OPT_X, y, 520, host ? "Back to the menu" : "Leave")) InterlockedExchange(&g_sw_leave, 1);
    y += FHU_OPT_ROW * 1.4f;
    snprintf(t, sizeof(t), "Players: %ld", (long)n);
    ui->heading(FHU_OPT_X, y, t); y += FHU_OPT_ROW;
    for (LONG i = 0; i < n && i < SW_NAMES; i++) ui->text(FHU_OPT_X + 24 + 410 * (i / 8), y + FHU_OPT_ROW * 0.8f * (i % 8), FHU_FONT_LIST, host ? g_sess_players[i] : g_sw_names[i], 1, 0);
    static const fhu_legend l[] = { { FHU_KEY_ENTER, "Select" } };
    ui->footer("", l, 1);
    ui->end();
}
int overlay_open_screen(const char *name);
int overlay_add_screen(const char *name, fhu_screen_fn draw, void *user);
void overlay_close_screen(void);
const char *overlay_screen(void);
int fhx_console_open(void);
static void sw_tick(void) {                        /* main thread, every frame */
    static int added, was; static ULONGLONG next, sent;
    ULONGLONG now = GetTickCount64();
    const int w = sw_waiting();
    if (g_link_role == 1 && g_story_match == 1 && now - sent > 1000 && (w || g_sw_go) && g_sess_player_n > 1) {      /* (after the start too, for a while: a message can get lost) */
        char m[1300]; int k = snprintf(m, sizeof(m), "FHU1|SWAIT|%d", w);
        for (LONG i = 0; i < g_sess_player_n && i < SW_NAMES && k < (int)sizeof(m) - 52; i++) k += snprintf(m + k, sizeof(m) - k, "|%s", g_sess_players[i]);
        link_send_all(m, k); sent = now;
    }
    if (w && InterlockedExchange(&g_sw_leave, 0)) { g_sw_held = 0; g_sw_heard = 0; overlay_close_screen(); ((void (*)(void *, int))(g_game_base + 0x00BDCD18))(*(void **)(g_game_base + 0x042BBA58), 0); return; }
    if (w && now > next) {
        next = now + 300;
        if (!added) added = overlay_add_screen("storywait", sw_draw, NULL);
        if (!overlay_mode() && !fhx_console_open()) overlay_open_screen("storywait");
    }
    if (!w && was && !strcmp(overlay_screen(), "storywait")) overlay_close_screen();
    was = w;
}
static void storywait_install(uint8_t *base) {     /* mov rax,rsp / mov [rax+8],rbx / mov [rax+0x10],rsi / mov [rax+0x18],rdi */
    static const uint8_t x[] = { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x70, 0x10, 0x48, 0x89, 0x78, 0x18 };
    orig_TeamState = (pfn_TeamState)install_detour_to((void **)&orig_TeamState, base + 0x00BB81A8, x, sizeof(x), (void *)hook_TeamState, "TeamState");
}
