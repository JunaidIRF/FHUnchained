/* fxlog.c (included by version_proxy.c, 2026-12-23): fh_fxlog 1 | 2 | 0 (developer; 2 = also a picture of every parry, fh_parry_1.bmp ... in the game folder): every effect and every sound the game starts goes to fh_fx.txt in the
 * game folder, with the simulation time, so that two situations can be compared (is something missing in a parry after ...).
 *   F <ms> <sim> <action> <FX id> <command>     FXFeedbackCommand slot 12 = FUN_1410cf838(command, action 1 start 2 stop, ...); +0x10 = its reference to the FX (FUN_1405b6a2c)
 *   L <ms> <sim> <sound or group> <how many at once> <on whom, 0 = all> <1 = an older one was cut for it, else the new one is not heard>
 *   S <ms> <sim> <event id> <source> <playing id, 0 = failed> */
static FILE *g_fxl; static SRWLOCK g_fxl_lock = SRWLOCK_INIT; static volatile LONG g_fxl_on;
typedef void (*pfn_FxCmd)(uint8_t *cmd, int action, void *c, uint32_t d, void *e, uint32_t f);
static pfn_FxCmd orig_FxCmd;
static void fxl_put(const char *fmt, ...) {
    AcquireSRWLockExclusive(&g_fxl_lock);
    if (g_fxl) { va_list a; va_start(a, fmt); fprintf(g_fxl, "%llu %u ", GetTickCount64(), sim_seen()); vfprintf(g_fxl, fmt, a); va_end(a); }
    ReleaseSRWLockExclusive(&g_fxl_lock);
}
static void hook_FxCmd(uint8_t *cmd, int action, void *c, uint32_t d, void *e, uint32_t f) {
    if (g_fxl_on) {
        uint8_t *o = ((uint8_t *(*)(void *))(g_game_base + 0x005B6A2C))(cmd + 0x10);
        fxl_put("F %d %llx %p %p\n", action, o && rd_ok(o, 0x20) ? (unsigned long long)*(uint64_t *)(o + 0x18) : 0ull, (void *)cmd, c);
    }
    orig_FxCmd(cmd, action, c, d, e, f);
}
static void fxl_limit(uint32_t node, uint32_t max, void *go, int r) { if (g_fxl_on) fxl_put("L %u %u %p %d\n", node, max, go, r); }
static void fxl_sound(uint32_t ev, uint64_t go, uint32_t r) { if (g_fxl_on) fxl_put("S %u %llx %u\n", ev, (unsigned long long)go, r); }
void overlay_shot(const char *path);              /* overlay.cpp */
static volatile ULONGLONG g_fxl_shot;              /* when the next picture is due */
static void fxl_parry(void) { if (g_fxl_on == 2 && !g_fxl_shot) g_fxl_shot = GetTickCount64() + 60; }       /* any thread */
static void fxl_tick(void) {                       /* main thread, every frame */
    static int n;
    if (!g_fxl_shot || GetTickCount64() < g_fxl_shot) return;
    char p[40];
    g_fxl_shot = 0;
    snprintf(p, sizeof(p), "fh_parry_%d.bmp", ++n);
    overlay_shot(p);
    fxl_put("P %s\n", p);
}
static void fxpool_test(void *console, const char *a);         /* fxpool.c */
static void fxlog_command(void *console, const char *a) {
    if (a && !strncmp(a, "pool", 4)) { fxpool_test(console, a + 4); return; }
    int on = a ? atoi(a) : 0;
    if (on < 0 || on > 2) on = 1;
    if (on && !orig_FxCmd) {
        static const uint8_t x[] = { 0x4C, 0x8B, 0xDC, 0x49, 0x89, 0x5B, 0x08, 0x49, 0x89, 0x6B, 0x10 };
        orig_FxCmd = (pfn_FxCmd)install_detour_to((void **)&orig_FxCmd, g_game_base + 0x010CF838, x, sizeof(x), (void *)hook_FxCmd, "FXFeedbackCommand");
    }
    AcquireSRWLockExclusive(&g_fxl_lock);
    if (g_fxl) { fclose(g_fxl); g_fxl = NULL; }
    if (on) { char p[MAX_PATH]; game_dir_file(p, "fh_fx.txt"); g_fxl = fopen(p, "w"); }
    ReleaseSRWLockExclusive(&g_fxl_lock);
    InterlockedExchange(&g_fxl_on, g_fxl ? on : 0);
    console_print(console, !on ? "fh_fxlog 0: off" : !g_fxl ? "fh_fxlog: no file" : orig_FxCmd ? "fh_fxlog 1: effects and sounds go to fh_fx.txt" : "fh_fxlog 1: only sounds (hook failed)");
}
