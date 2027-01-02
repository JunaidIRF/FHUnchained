// Offline preview of the overlay: the real overlay.cpp drawing code, rendered with WARP into an
// offscreen texture and saved as a .bmp. Pictures and fonts come from this install
// (game_assets.cpp, test build), exactly as in the game.
//
// Usage: ov_preview <out.bmp> <width> <height> <panel|cards> <mouse x> <mouse y> [options]
//   options: hdr10  render into a 10-bit back buffer with the HDR10 colour space (checks the
//                   conversion runs; the picture then looks washed out in a normal viewer)
//            many   14 modifiers in the panel's list (scrolling)
#define OV_PREVIEW 1
#include "overlay.cpp"

static bool g_many;
extern "C" int fhx_to_screen(const float *at, float *out) {   // a made-up camera at 0 0 1.7 that looks along y
    float u = at[0] * 1.17f, v = -(at[2] - 1.7f) * 2.08f, f = at[1], m = fabsf(u) > fabsf(v) ? fabsf(u) : fabsf(v);
    int in = f > 0.05f && m <= f;
    out[0] = u / (in ? f : m); out[1] = v / (in ? f : m); return in;
}
extern "C" uint64_t fhx_feat_picture(uint64_t feat_id) {   // no game memory here: the pictures of a few real feats (fh_feat info)
    static const uint64_t pic[] = { 0x4f46195d, 0x4f461af5, 0x4f461861, 0, 0 };
    return feat_id >= 100 && feat_id < 105 ? pic[feat_id - 100] : 0;
}
static void pv_log(const char *f, ...) { va_list v; va_start(v, f); vprintf(f, v); va_end(v); printf("\n"); }   // a mod's log, to the console
extern "C" {
void fhx_log(const char *m) { printf("%s\n", m); }
static void pm_cmd(const char *c);
void fhx_cmd(const char *c) { printf("cmd: %s\n", c); pm_cmd(c); }
void fhx_mod_file(char *path, const char *name) {      // movedb.json and the arcade list from the repo's data\; everything else from the installed mod
    const char *ms = getenv("OV_MOVESETS");             // writetest: the tool's movesets folder elsewhere
    if (ms && !strcmp(name, "movesets")) { snprintf(path, MAX_PATH, "%s", ms); return; }
    const char *ca = getenv("OV_ARCADE");               // arcadetest: custom_arcade elsewhere
    if (ca && !strcmp(name, "custom_arcade")) { snprintf(path, MAX_PATH, "%s", ca); return; }
    const char *gi = getenv("OV_GEARINI");              // gear page tests: a copy of gear.ini
    if (gi && !strcmp(name, "save\\gear.ini")) { snprintf(path, MAX_PATH, "%s", gi); return; }
    if (getenv("OV_PAD")) { g_pad_shown = true; g_icon_style = atoi(getenv("OV_PAD")) == 2 ? 2 : 0; }   // controller pictures (2 = PlayStation)
    const char *ll = getenv("OV_LOOKS");                // mixed armor page: a folder with looks_list.txt and mixed_looks.ini
    if (ll && !strcmp(name, "ornaments_list.txt")) { snprintf(path, MAX_PATH, "%s\\ornaments_list.txt", ll); return; }
    if (ll && !strcmp(name, "save\\ornaments.ini")) { snprintf(path, MAX_PATH, "%s\\ornaments.ini", ll); return; }
    if (ll && !strcmp(name, "looks_list.txt")) { snprintf(path, MAX_PATH, "%s\\looks_list.txt", ll); return; }
    if (ll && !strcmp(name, "save\\mixed_looks.ini")) { snprintf(path, MAX_PATH, "%s\\mixed_looks.ini", ll); return; }
    char exe[MAX_PATH];
    GetModuleFileNameA(nullptr, exe, MAX_PATH);
    for (int up = 0; up < 3; up++) { char *sl = strrchr(exe, '\\'); if (sl) *sl = 0; }      // build\preview\x.exe -> the repo
    const char *base = strrchr(name, '\\');
    if (base && (!strcmp(base, "\\movedb.json") || !strcmp(base, "\\arcade_builder_data.js"))) { snprintf(path, MAX_PATH, "%s\\data%s", exe, base); return; }
    const char *game = getenv("FHU_GAME");
    if (game) snprintf(path, MAX_PATH, "%s\\FHUnchained\\%s", game, name);
    else snprintf(path, MAX_PATH, "%s\\..\\FHUnchained\\%s", exe, name);
}
const char *fhx_player_name(void) { return "Player One"; }
static struct { unsigned long long id; int level, who; } g_pm[40];      // the list, changed by fhx_cmd's "fh_mods add / remove"
static int g_pmn = -1;
static unsigned long long pm_id(int i);
int fhx_mods_get(int i, unsigned long long *id, int *level, int *who, char *target, int n) {
    if (g_pmn < 0) { g_pmn = 0; for (int k = 0; k < 4; k++) if (pm_id(k * 5)) { g_pm[g_pmn] = { pm_id(k * 5), 1 + k % 3, 0 }; g_pmn++; } }
    if (i < 0 || i >= g_pmn) return 0;
    *id = g_pm[i].id; *level = g_pm[i].level; *who = g_pm[i].who; snprintf(target, n, "%s", "");
    return 1;
}
int fhx_mods_have(int i, unsigned long long *id, int *level) { if (!getenv("OV_MATCH") || i >= (g_many ? 20 : 3) || !pm_id(i * 2)) return 0; *id = pm_id(i * 2); *level = 1 + i % 3; return 1; }
int fhx_presets(char *buf, int n) { return snprintf(buf, n, "Fire night\nBots are strong") > 0 ? 2 : 0; }
int fhx_can_change_mods(void) { return 1; }
int fhx_in_match(void) { return getenv("OV_MATCH") != nullptr; }
int fhx_ornament_kind(uint64_t id) { return id ? (int)(id % 447) : -1; }
int fhx_looks_hero(const char *) { return 0; }
int fhx_lan_fight(void) { return 0; }
int fhx_gamemode(int i, char *name, int nn, char *desc, int dn) {      // two made-up ones
    static const char *n[] = { "survival", "lastman" }, *d[] = { "Waves of enemies, challenges for points, a shop between waves", "Everyone against everyone, the last one standing wins the round" };
    if (i == -2 && name) snprintf(name, nn, "survival");
    if (i >= 0 && i < 2) { if (name) snprintf(name, nn, "%s", n[i]); if (desc) snprintf(desc, dn, "%s", d[i]); }
    return 2;
}
int fhx_get_setting(const char *k) {                    // demo values for the tool pages
    if (!strcmp(k, "maxplayers")) return 8;
    if (!strcmp(k, "humans")) return 16;
    if (!strcmp(k, "startdelay")) return 20;
    if (!strcmp(k, "storycoop")) return 1;
    return 0;
}
void fhx_ini_path(char *path) {                         // a throwaway copy, never the real offline.ini
    char tmp[MAX_PATH];
    GetTempPathA(MAX_PATH, tmp);
    snprintf(path, MAX_PATH, "%sov_preview_offline.ini", tmp);
}
const char *fhx_arcade_current(void) { return "Boss Rush"; }
int fhx_custom_quests(char *buf, int n) {               // with OV_ARCADE: the quests in that folder
    const char *ca = getenv("OV_ARCADE");
    if (!ca) return (snprintf(buf, n, "Boss Rush\nNight Raid\nThe Long Road"), 3);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA((std::string(ca) + "\\*.json").c_str(), &fd);
    int k = 0, c = 0;
    buf[0] = 0;
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        std::string nm = fd.cFileName;
        nm = nm.substr(0, nm.size() - 5);
        k += snprintf(buf + k, n - k, "%s%s", c ? "\n" : "", nm.c_str());
        c++;
    } while (k < n - 1 && FindNextFileA(h, &fd));
    FindClose(h);
    return c;
}
int fhx_mouse_exclusive(void) { return 0; }
int fhx_fighting(void) { return 0; }
int fhx_scoreboard(void) { return 0; }
int fhx_lan_notice(char *b, int n) { (void)b; (void)n; return 0; }
int fhx_screen_ray(float, float, float *, float *) { return 0; }
int fhx_console_open(void) { return 0; }
int fhx_guard_call(const void *, const char *, void (*call)(void *), void *arg) { call(arg); return 1; }
int fhx_icon_style(void) { return -1; }
int fhx_movelog(int, char *, int, char *, int, int *, int *) { return 0; }
int fhx_movelog_mode(void) { return 0; }   // no game: OV_PAD sets the style
int fhx_mouse_shared(void) { return 0; }
void fhx_ui_sound(int which) { printf("sound: %s\n", which >= 2 ? "back" : which ? "click" : "hover"); }
void fhx_pick_modifier(uint64_t id, const char *title) { printf("pick: %llu %s\n", (unsigned long long)id, title); }
int fhx_pick_result(int *seq, char *msg, int n) { *seq = 0; snprintf(msg, n, ""); return 0; }
}

static std::vector<unsigned char> file(const char *p) {
    std::vector<unsigned char> v;
    FILE *f = fopen(p, "rb");
    if (!f) return v;
    fseek(f, 0, SEEK_END); v.resize(ftell(f)); fseek(f, 0, SEEK_SET);
    if (fread(v.data(), 1, v.size(), f) != v.size()) v.clear();
    fclose(f);
    return v;
}

static void save_bmp(const char *path, const uint8_t *px, UINT pitch, int W, int H, bool ten_bit) {
    FILE *o = fopen(path, "wb");
    if (!o) return;
    int row = W * 3, pad = (4 - row % 4) % 4, size = 54 + (row + pad) * H;
    uint8_t h[54] = { 'B', 'M' };
    *(int *)(h + 2) = size; *(int *)(h + 10) = 54; *(int *)(h + 14) = 40;
    *(int *)(h + 18) = W; *(int *)(h + 22) = -H; *(short *)(h + 26) = 1; *(short *)(h + 28) = 24;
    fwrite(h, 1, 54, o);
    std::vector<uint8_t> line(row + pad, 0);
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            uint8_t r, g, b;
            if (ten_bit) {                         // R10G10B10A2: show the stored code values
                uint32_t v = *(const uint32_t *)(px + y * pitch + x * 4);
                r = (uint8_t)((v & 1023) >> 2); g = (uint8_t)(((v >> 10) & 1023) >> 2); b = (uint8_t)(((v >> 20) & 1023) >> 2);
            } else {
                const uint8_t *p = px + y * pitch + x * 4;
                r = p[0]; g = p[1]; b = p[2];
            }
            line[x * 3] = b; line[x * 3 + 1] = g; line[x * 3 + 2] = r;
        }
        fwrite(line.data(), 1, line.size(), o);
    }
    fclose(o);
}

extern "C" {
static unsigned long long pm_id(int i) { return i < (int)g_allmods.size() ? strtoull(g_allmods[i].id.c_str(), nullptr, 10) : 0; }
static void pm_cmd(const char *c) {
    if (!strcmp(c, "fh_mods clear")) { g_pmn = 0; return; }
    bool add = !strncmp(c, "fh_mods add ", 12);
    if (!add && strncmp(c, "fh_mods remove ", 15)) return;
    const char *q = c + (add ? 12 : 15);
    const ModInfo *hit = nullptr;
    for (auto &m : g_allmods) if (!strncmp(q, m.title.c_str(), m.title.size()) && q[m.title.size()] == ' ' && (!hit || m.title.size() > hit->title.size())) hit = &m;
    if (!hit) return;
    unsigned long long id = strtoull(hit->id.c_str(), nullptr, 10);
    if (add) { g_pm[g_pmn] = { id, atoi(q + hit->title.size()), 0 }; g_pmn++; return; }
    for (int i = 0; i < g_pmn; i++) if (g_pm[i].id == id) { for (int j = i; j + 1 < g_pmn; j++) g_pm[j] = g_pm[j + 1]; g_pmn--; i--; }
}
}
int main(int argc, char **argv) {
    if (argc < 7) {
        printf("usage: ov_preview <out.bmp> <w> <h> <panel|settings|arcade|moves> <mouse x> <mouse y> [hdr10] [many] [f=<focused row>]\n");
        return 1;
    }
    int W = atoi(argv[2]), H = atoi(argv[3]);
    if (!strcmp(argv[4], "arcadetest")) {               // the Arcade page's random quest, into OV_ARCADE
        if (!getenv("OV_ARCADE")) { printf("set OV_ARCADE to an empty folder\n"); return 1; }
        std::string n1 = arcade_make_random(4, "Medium", 0), n2 = arcade_make_random(8, "Hard", 3);
        printf("made %s, then %s (the second replaces the first); encounters %d maps %d bots %d modifiers %d bases %d\n", n1.c_str(), n2.c_str(),
               (int)g_aenc.size(), (int)g_amap.size(), (int)g_abot.size(), (int)g_amod.size(), (int)g_abases.size());
        return n1.empty() ? 1 : 0;
    }
    if (!strcmp(argv[4], "writetest")) {                // the Moves page's file writes, in OV_MOVESETS (a temp folder)
        if (!getenv("OV_MOVESETS")) { printf("set OV_MOVESETS to an empty folder\n"); return 1; }
        tool_db_load(nullptr);
        int hi = -1;
        for (int h = 0; h < (int)g_th.size(); h++) if (g_th[h].name == "Warden") hi = h;
        const TMove *ll = nullptr, *tl = nullptr;
        for (auto &id : g_th[hi].own) { auto it = g_tm.find(id); if (it == g_tm.end()) continue;
            if (it->second.name == "Attack_LL_Strike") ll = &it->second;
            if (it->second.name == "Attack_TL_Crushing_Counterstrike_Strike") tl = &it->second; }
        const THero &h = g_th[hi];
        auto show = [&](const char *what) {
            printf("--- %s\n", what);
            for (auto &f : tool_files()) { printf("[%s]\n", f.c_str()); for (auto &l : tool_read_lines(f)) printf("  %s\n", l.c_str()); }
        };
        const TMove *tp = tool_feint_template(h, *ll), *tp2 = tool_feint_template(h, *tl);
        printf("LL template %s link %d; TL template %s link %d\n", tp->name.c_str(), tool_feint_link(*tp), tp2->name.c_str(), tool_feint_link(*tp2));
        int k = tool_feint_link(*tp);
        tool_write_edit("xlink|" + ll->id + "|" + tp->id + "." + std::to_string(k), tp->id + " " + std::to_string(k),
                        "link " + ll->id + " " + tp->id + " " + std::to_string(k) + " ; Warden: " + ll->name + " can be feinted (the feint of " + tp->name + ")", h.name);
        tool_write_edit("ability|" + ll->ab + "|damage", "12", "ability " + ll->ab + " damage 12 ; Warden: " + g_ta[ll->ab].name, h.name);
        tool_write_edit("move|" + ll->id + "|speed", "150", "move " + ll->id + " speed 150 ; Warden: " + ll->name + " (" + ll->group + ")", h.name);
        show("after 3 changes");
        tool_write_edit("move|" + ll->id + "|speed", "125", "move " + ll->id + " speed 125 ; Warden: " + ll->name + " (" + ll->group + ")", h.name);
        show("speed changed to 125 (one line, replaced)");
        printf("edits read back: %d\n", (int)g_tedit.size());
        for (auto &kv : g_tedit) printf("  %s = %s\n", kv.first.c_str(), kv.second.c_str());
        tool_write_edit("xlink|" + ll->id + "|" + tp->id + "." + std::to_string(k), "", "", h.name);
        tool_write_edit("ability|" + ll->ab + "|damage", "", "", h.name);
        tool_write_edit("move|" + ll->id + "|speed", "", "", h.name);
        show("all removed (the file should be gone)");
        // animation copy: Warden Attack_TH_Strike <- Shugoki Attack_TH_Strike
        int si = -1;
        for (int k2 = 0; k2 < (int)g_th.size(); k2++) if (g_th[k2].name == "Shugoki") si = k2;
        const TMove *wth = nullptr, *sth = nullptr;
        for (auto &id : g_th[hi].own) { auto it = g_tm.find(id); if (it != g_tm.end() && it->second.name == "Attack_TH_Strike") wth = &it->second; }
        for (auto &id : g_th[si].own) { auto it = g_tm.find(id); if (it != g_tm.end() && it->second.name == "Attack_TH_Strike") sth = &it->second; }
        auto pairs = tool_anim_pairs(h, *wth, g_th[si], *sth);
        for (auto &pr : pairs)
            tool_write_edit("anim|" + pr.first->id, pr.second->id, "anim " + pr.first->id + " " + pr.second->id + " ; Warden: " + pr.first->name + " with the animation of Shugoki " + pr.second->name, h.name);
        show("animation copy Warden TH <- Shugoki TH");
        for (auto &pr : pairs) tool_write_edit("anim|" + pr.first->id, "", "", h.name);
        show("animation copy removed (the file should be gone)");
        return 0;
    }
    int mode = OV_PANEL, page = -1;
    if (!strcmp(argv[4], "settings")) page = TOOL_SETTINGS;
    else if (!strcmp(argv[4], "arcade")) page = TOOL_ARCADE;
    else if (!strcmp(argv[4], "moves")) page = TOOL_MOVES;
    else if (!strcmp(argv[4], "gear")) page = TOOL_GEAR;
    else if (!strcmp(argv[4], "looks")) page = TOOL_LOOKS;
    else if (!strcmp(argv[4], "modifiers")) page = TOOL_MODS;
    if (!strcmp(argv[4], "mod")) {                      // mod dll=<path> screen=<name>: a mod's page, the real mod DLL
        const char *dll = nullptr, *scr = nullptr;
        for (int i = 7; i < argc; i++) { if (!strncmp(argv[i], "dll=", 4)) dll = argv[i] + 4; if (!strncmp(argv[i], "screen=", 7)) scr = argv[i] + 7; }
        static fhu_api api;                              // what the demo mods use; the rest stays null
        api.version = FHU_API_VERSION; api.size = sizeof(fhu_api);
        api.add_screen = [](const char *n, fhu_screen_fn d, void *u) { return overlay_add_screen(n, d, u); };
        api.open_screen = [](const char *n) { return overlay_open_screen(n); };
        api.in_match = []() { return 1; }; api.fighting = []() { return 1; }; api.screen = []() { return ""; };      // emotewheel
        api.pad = [](fhu_pad *p) { memset(p, 0, sizeof(*p)); return 0; };
        api.load_emote = [](uint64_t) { return 1; };
        static fhu_command_fn s_cmd; static void *s_cmdu;
        api.add_command = [](const char *, const char *, const char *, fhu_command_fn fn, void *u) { s_cmd = fn; s_cmdu = u; return 1; };
        api.on = [](int, fhu_event_fn, void *) { return 1; };
        api.print = [](const char *t) { printf("%s\n", t); };
        api.emote_list = [](const char *, fhu_emote_info *o, int max) {
            static const char *nm[] = { "Floor Smash", "Psyched", "Ball Dropped", "Knucklehead", "Walking the Dog", "Skip-It", "Boxing Drill", "(Paired) Head To Head",
                                        "(Paired) The Elaborate Salute Of The Chimera", "Warrior's Lament On A Bagpipe", "Coin Flip" };
            int n = 150;
            for (int i = 0; i < n && i < max; i++) {
                memset(&o[i], 0, sizeof(o[i])); o[i].id = 1000 + i;
                if (i < 11) snprintf(o[i].name, 64, "%s", nm[i]); else snprintf(o[i].name, 64, "%s %d", nm[i % 11], i);
                o[i].paired = nm[i % 11][0] == '('; o[i].combat = i > 143;
            }
            return n;
        };
        api.ui_sound = [](int w) { fhx_ui_sound(w); };
        api.image_load = [](const char *f) { return overlay_image_load(f); };
        api.image_size = [](int i, int *w, int *h) { return overlay_image_size(i, w, h); };
        api.add_hud = [](const char *n, fhu_screen_fn d, void *u) { return overlay_add_hud(n, d, u); };
        api.add_gamemode = [](const char *, const char *) { return 1; }; api.gamemode = []() { return ""; };
        api.log = pv_log;
        api.modifier_count = []() { return overlay_modifier_count(); };
        api.modifier_get = [](int i, fhu_modifier *o) { return overlay_modifier_get(i, o); };
        api.modifier_find = [](uint64_t id, fhu_modifier *o) { for (int i = 0; overlay_modifier_get(i, o); i++) if (o->id == id) return 1; return 0; };
        api.feat_text = [](uint64_t id, char *o, int n) {
            static const char *t[] = { "Throw a projectile creating a fire effect over an area", "Nearby enemies have less powerful defense",
                                       "Recover some of your Health", "", "" };
            snprintf(o, n, "%s", id >= 100 && id < 105 ? t[id - 100] : ""); return o[0] ? 1 : 0;
        };
        api.feat_get = [](int i, fhu_feat *o) {                // a few made-up feats (the real list needs the game)
            static const char *nm[] = { "Fire Flask", "Doom Banner", "Second Wind", "Catapult", "Smoke Bomb" };
            if (i >= 5) return 0;
            memset(o, 0, sizeof(*o)); o->id = 100 + i; snprintf(o->name, 64, "%s", nm[i]); o->slot = 1 + i % 4; o->cooldown = 60.0f + 30 * i;
            return 1;
        };
        api.feat_find = [](const char *n, fhu_feat *o) {       // the name as it is; the id only decides the picture
            memset(o, 0, sizeof(*o)); o->id = 100 + strlen(n) % 5; snprintf(o->name, 64, "%s", strrchr(n, '_') ? n + 14 : n); o->slot = 1; o->cooldown = 60; return 1;
        };
        api.player_feat = [](const char *, int, fhu_feat *) { return 0; };
        api.save_get = [](const char *, const char *, char *o, int) { o[0] = 0; return 0; }; api.save_set = [](const char *, const char *, const char *) { return 1; };
        api.players = [](fhu_player *o, int) { memset(o, 0, 3 * sizeof(*o)); for (int i = 0; i < 3; i++) { o[i].team = 2; snprintf(o[i].name, 48, "%d", i); } return 3; };
        api.player_info = [](const char *n, fhu_player_info *o) { static const float p[3][3] = { { 6, 22, 0 }, { -30, -8, 0 }, { 40, 12, 4 } }; int i = n[0] - '0'; o->alive = 1; o->x = o->y = o->z = 0; if (i >= 0 && i < 3) { o->x = p[i][0]; o->y = p[i][1]; o->z = p[i][2]; } return 1; };
        api.soldier_list = [](int, float *, int) { return 0; };
        api.is_host = []() { return 1; }; api.local_name = []() { return "Player One"; }; api.local_team = []() { return 1; };
        api.camera_get = [](fhu_camera *) { return 0; }; api.camera_set = [](const fhu_camera *) { return 1; };      // mapedit
        api.prop_name = [](int i) -> const char * { static const char *nm[] = { "GP_INT_N_Ladder05m", "GEN_PRO_N_WeaponSpikesSupport4M_01A", "A01_STR_N_CathedralSideFence_01A" }; return i >= 0 && i < 3 ? nm[i] : nullptr; }; api.props_usable = [](int) { return 0; };
        HMODULE m = dll ? LoadLibraryA(dll) : nullptr;
        auto init = m ? (int (*)(const fhu_api *))GetProcAddress(m, "fhu_mod_init") : nullptr;
        int r = init ? init(&api) : -1;
        printf("mod %s: init %d\n", dll ? dll : "?", r);
        const char *cmd_arg = "";
        for (int i = 7; i < argc; i++) if (!strncmp(argv[i], "cmd=", 4)) cmd_arg = argv[i] + 4;
        if (r == 0 && s_cmd) s_cmd(cmd_arg, s_cmdu);         // a mod that fills its screen in its command (cmd=<args>)
        if (scr && !strcmp(scr, "hud")) mode = OV_HIDDEN;                  // screen=hud: the mod's HUD on a dark grey game
        else if (r != 0 || !scr || !overlay_open_screen(scr)) { printf("no screen %s\n", scr ? scr : "?"); return 1; }
        else mode = OV_MOD;
    }
    if (page >= 0) mode = OV_TOOL;
    float mx = (float)atof(argv[5]), my = (float)atof(argv[6]);
    bool hdr10 = false;
    int focus_row = -1;
    for (int i = 7; i < argc; i++) {
        if (!strcmp(argv[i], "hdr10")) hdr10 = true;
        if (!strcmp(argv[i], "many")) g_many = true;
        if (!strncmp(argv[i], "f=", 2)) focus_row = atoi(argv[i] + 2);
    }
    {   // the throwaway offline.ini: a copy of the real one
        char real[MAX_PATH], tmp[MAX_PATH];
        fhx_mod_file(real, "offline.ini");
        fhx_ini_path(tmp);
        CopyFileA(real, tmp, FALSE);
    }
    D3D_FEATURE_LEVEL fl;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &g_dev, &fl, &g_ctx))) return 2;
    ga_start();
    for (int i = 0; i < 200 && !ga_tex(0, g_dev, nullptr, nullptr); i++) Sleep(50);
    load_game_cursor();
    // the game's own fonts from its files (like the overlay); a Windows font if they can't be read
    const std::vector<unsigned char> *fm = ga_font(GA_FONT_MEDIUM), *fb = ga_font(GA_FONT_BLACK), *fx = ga_font(GA_FONT_EXTRALT);
    g_font_med = fm ? *fm : file("C:\\Windows\\Fonts\\bahnschrift.ttf");
    g_font_black = fb ? *fb : g_font_med;
    g_font_light = fx ? *fx : g_font_med;
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2((float)W, (float)H);
    apply_style();
    stage_update_size((float)W, (float)H);
    build_fonts(g_s);
    ImGui_ImplDX11_Init(g_dev, g_ctx);
    D3D11_TEXTURE2D_DESC td = {};
    td.Width = W; td.Height = H; td.MipLevels = 1; td.ArraySize = 1;
    td.Format = hdr10 ? DXGI_FORMAT_R10G10B10A2_UNORM : DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_RENDER_TARGET;
    ID3D11Texture2D *rt; g_dev->CreateTexture2D(&td, nullptr, &rt);
    ID3D11RenderTargetView *rtv; g_dev->CreateRenderTargetView(rt, nullptr, &rtv);
    g_mode = mode;
    if (page >= 0) g_tool_page = page;
    if (page == TOOL_MOVES) {                           // the move list now (the overlay loads it on a thread)
        g_tdb_state = 1;
        tool_db_load(nullptr);
        for (int i = 7; i < argc; i++)                  // hero=<name> [move=<name>]: open that level
            if (!strncmp(argv[i], "hero=", 5))
                for (int h = 0; h < (int)g_th.size(); h++) if (g_th[h].name == argv[i] + 5) { g_mv_hero = h; g_mv_level = 1; }
        for (int i = 7; i < argc; i++)
            if (!strncmp(argv[i], "move=", 5) && g_mv_hero >= 0)
                for (auto &id : g_th[g_mv_hero].own) { auto it = g_tm.find(id); if (it != g_tm.end() && (it->second.name == argv[i] + 5 || id == argv[i] + 5)) { g_mv_move = id; g_mv_level = 2; } }
        for (int i = 7; i < argc; i++)                  // lvl=<n>: a deeper level of that attack (5 timings, 6 add a link)
            if (!strncmp(argv[i], "lvl=", 4) && !g_mv_move.empty()) g_mv_level = atoi(argv[i] + 4);
        for (int i = 7; i < argc; i++) {                // repl = the copy pages are for the whole move; src=<hero>:<move id> = that hero's list, focus on it
            if (!strcmp(argv[i], "repl")) g_mv_repl = true;
            if (!strncmp(argv[i], "src=", 4) && !g_mv_move.empty()) {
                std::string p = argv[i] + 4;
                size_t c = p.rfind(':');
                for (int h = 0; h < (int)g_th.size(); h++) if (g_th[h].name == p.substr(0, c)) g_mv_src_hero = h;
                if (g_mv_src_hero < 0) { printf("no hero %s\n", p.c_str()); return 1; }
                auto at = tool_attacks_of(g_th[g_mv_src_hero], g_mv_repl && g_mv_all_src);
                for (int j = 0; j < (int)at.size(); j++) if (at[j]->id == p.substr(c + 1)) focus_row = j + 1;      // (the search is row 0)
                g_mv_level = 4;
            }
        }
        for (int i = 7; i < argc; i++) {                // add a link page: whole = the whole move; pick=<move>:<k> = focus on that link
            if (!strcmp(argv[i], "whole")) g_mv_whole = true;
            if (!strncmp(argv[i], "pick=", 5) && g_mv_hero >= 0) {
                std::string p = argv[i] + 5;
                size_t c = p.rfind(':');
                const auto &ch = tool_link_choices(g_mv_hero);
                for (size_t j = 0; c != std::string::npos && j < ch.size(); j++)
                    if ((ch[j].first->name == p.substr(0, c) || ch[j].first->id == p.substr(0, c)) && ch[j].second == atoi(p.c_str() + c + 1)) { focus_row = (int)j + 1; break; }
            }
        }
    }
    if (page == TOOL_GEAR) {                            // ghero=<name>: that hero's settings
        gear_load_list();
        for (int i = 7; i < argc; i++)
            if (!strncmp(argv[i], "ghero=", 6))
                for (int h = 0; h < (int)g_gh.size(); h++) if (g_gh[h].name == argv[i] + 6) { g_gear_hero = h; g_gear_level = 1; }
        for (int i = 7; i < argc; i++) {                // glvl=<2-3> gpiece=<0-5> gno=<n>: its single pieces
            if (!strncmp(argv[i], "glvl=", 5)) g_gear_level = atoi(argv[i] + 5);
            if (!strncmp(argv[i], "gpiece=", 7)) g_gear_piece = atoi(argv[i] + 7);
            if (!strncmp(argv[i], "gno=", 4)) g_gear_no = atoi(argv[i] + 4);
        }
    }
    if (page == TOOL_LOOKS)                             // llvl=<1-3> lhero=<n> lpiece=<0-2> lsrc=<n>; waits for the pictures
        for (int i = 7; i < argc; i++) {
            if (!strncmp(argv[i], "llvl=", 5)) g_lk_level = atoi(argv[i] + 5);
            if (!strncmp(argv[i], "lhero=", 6)) g_lk_hero = atoi(argv[i] + 6);
            if (!strncmp(argv[i], "lpiece=", 7)) g_lk_piece = atoi(argv[i] + 7);
            if (!strncmp(argv[i], "lsrc=", 5)) g_lk_src = atoi(argv[i] + 5);
        }
    if (page == TOOL_ARCADE) {                          // the quest editor: aopen=<quest> alvl=<1-4> ach=<chapter>
        for (int i = 7; i < argc; i++) {
            if (!strncmp(argv[i], "aopen=", 6)) {
                AQuest q;
                bool ok = arcade_data_ok() && a_load(argv[i] + 6, q);
                printf("aopen %s: %s\n", argv[i] + 6, ok ? "ok" : "FAILED");
                if (ok) { g_aq = q; g_aq_ready = true; }
            }
            if (!strncmp(argv[i], "alvl=", 5)) g_ar_level = atoi(argv[i] + 5);
            if (!strncmp(argv[i], "ach=", 4)) g_ar_ch = atoi(argv[i] + 4);
        }
    }
    if (focus_row >= 0) {
        if (page == TOOL_ARCADE && g_ar_level > 0) g_ar_focus[g_ar_level].cur = focus_row;
        else if (page == TOOL_GEAR) g_gear_focus[g_gear_level].cur = focus_row;
        else if (page == TOOL_LOOKS) g_lk_focus[g_lk_level].cur = focus_row;
        else if (page == TOOL_MOVES) g_mv_focus[g_mv_level].cur = focus_row;
        else if (page >= 0) g_tool_focus[page].cur = focus_row;
        else g_panel_focus.cur = focus_row;
    }
    // keys=<LRUDEX...>: pressed one after another before the picture (Left Right Up Down Enter Esc), 3 frames each
    // (down, up, one more so the page acts on it); with OV_MOVESETS the page writes there (tests/unit/test_tool_timings.ps1)
    // '#' in keys= types the next text= string (text=a|b|c: one per '#') into an open edit box
    int dbg_tex = -1;
    for (int i = 7; i < argc; i++) if (!strncmp(argv[i], "tex=", 4)) dbg_tex = atoi(argv[i] + 4);
    std::string keys, typed;
    for (int i = 7; i < argc; i++) { if (!strncmp(argv[i], "keys=", 5)) keys = argv[i] + 5; if (!strncmp(argv[i], "text=", 5)) typed = argv[i] + 5; }
    std::vector<std::string> texts;
    for (size_t a = 0;;) { size_t b = typed.find('|', a); texts.push_back(typed.substr(a, b == std::string::npos ? std::string::npos : b - a)); if (b == std::string::npos) break; a = b + 1; }
    size_t next_text = 0;
    bool want_pics = false;
    for (int i = 7; i < argc; i++) if (!strncmp(argv[i], "pic=", 4)) want_pics = true;
    if (getenv("OV_ART") && mode == OV_MOD) want_pics = true;     // a mod screen with game pictures (feat cards): wait for them
    int frames = (want_pics ? 200 : 0) + 4 + 3 * (int)keys.size() + (page == TOOL_LOOKS || page == TOOL_MOVES || page == TOOL_GEAR ? (getenv("OV_ART") || page == TOOL_LOOKS ? 150 : 0) : 0);      // (the looks' and heroes' pictures come from a thread; OV_ART=1: wait for them)
    for (int f = 0; f < frames; f++) {
        io.DeltaTime = 1.0f / 60;
        io.AddMousePosEvent(mx, my);
        if (f / 3 < (int)keys.size() && keys[f / 3] == '#') {
            if (f % 3 == 0 && next_text < texts.size()) io.AddInputCharactersUTF8(texts[next_text++].c_str());
        }
        else if (f / 3 < (int)keys.size() && f % 3 < 2) {
            char kc = keys[f / 3];
            ImGuiKey k = kc == 'L' ? ImGuiKey_LeftArrow : kc == 'R' ? ImGuiKey_RightArrow : kc == 'U' ? ImGuiKey_UpArrow
                       : kc == 'D' ? ImGuiKey_DownArrow : kc == 'E' ? ImGuiKey_Enter : kc == 'F' ? ImGuiKey_F1 : kc == 'T' ? ImGuiKey_Tab
                       : kc >= '0' && kc <= '3' ? (ImGuiKey)(ImGuiKey_0 + (kc - '0')) : kc == '!' ? ImGuiKey_1 : ImGuiKey_Escape;       // ! = Shift and 1
            if (kc == '!') io.AddKeyEvent(ImGuiMod_Shift, f % 3 == 0);
            io.AddKeyEvent(k, f % 3 == 0);
        }
        if ((page == TOOL_LOOKS || getenv("OV_ART")) && f >= 3 * (int)keys.size()) Sleep(15);
        if (want_pics) Sleep(15);
        ImGui_ImplDX11_NewFrame();
        ImGui::NewFrame();
        if (mode == OV_PANEL) draw_panel(); else if (mode == OV_MOD) draw_mod_screen(); else if (mode == OV_HIDDEN) draw_hud(); else draw_tool();
        for (int i = 7, k = 0; i < argc; i++) if (!strncmp(argv[i], "pic=", 4)) {    // pic=<hex id>: a game picture by its id (ga_look), 2x
            int pw = 0, ph = 0;
            ID3D11ShaderResourceView *sv = ga_look(strtoull(argv[i] + 4, nullptr, 16), g_dev, &pw, &ph, nullptr);
            ImDrawList *fg = ImGui::GetForegroundDrawList();
            float x0 = 10 + 300.0f * k++;
            fg->AddRectFilled(ImVec2(x0, 10), ImVec2(x0 + 280, 290), IM_COL32(60, 60, 60, 255));
            if (sv) fg->AddImage((ImTextureID)(uintptr_t)sv, ImVec2(x0 + 12, 12), ImVec2(x0 + 268, 268), ImVec2(0, 1), ImVec2(1, 0));
            char t[64]; snprintf(t, sizeof(t), "%s %dx%d", argv[i] + 4, pw, ph); fg->AddText(ImVec2(x0 + 6, 272), IM_COL32_WHITE, t);
        }
        if (dbg_tex >= 0) {                            // tex=<GA_ id>: that picture 8x, on grey, top left
            int tw = 0, th = 0;
            ga_tex(dbg_tex, g_dev, &tw, &th);
            ImDrawList *fg = ImGui::GetForegroundDrawList();
            fg->AddRectFilled(ImVec2(0, 0), ImVec2(tw * 8.0f + 20, th * 8.0f + 20), IM_COL32(60, 60, 60, 255));
            image(fg, dbg_tex, ImVec2(10, 10), ImVec2(10 + tw * 8.0f, 10 + th * 8.0f), IM_COL32_WHITE);
            fg->AddRect(ImVec2(10, 10), ImVec2(10 + tw * 8.0f, 10 + th * 8.0f), IM_COL32(255, 0, 0, 255));
        }
        ImGui::Render();
        float bg[4] = { 0.36f, 0.33f, 0.30f, 1 };          // stand-in for the game picture behind
        g_ctx->ClearRenderTargetView(rtv, bg);
        D3D11_VIEWPORT vp = { 0, 0, (float)W, (float)H, 0, 1 };
        g_ctx->RSSetViewports(1, &vp);
        if (hdr10 && hdr_setup(W, H)) {                     // the same path render() takes for HDR10
            float clear[4] = { 0, 0, 0, 0 };
            g_ctx->ClearRenderTargetView(g_hdr_rtv, clear);
            g_ctx->OMSetRenderTargets(1, &g_hdr_rtv, nullptr);
            ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
            g_ctx->OMSetRenderTargets(1, &rtv, nullptr);
            hdr_composite(1, W, H);
        } else {
            g_ctx->OMSetRenderTargets(1, &rtv, nullptr);
            ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        }
    }
    td.BindFlags = 0; td.Usage = D3D11_USAGE_STAGING; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ID3D11Texture2D *st; g_dev->CreateTexture2D(&td, nullptr, &st);
    g_ctx->CopyResource(st, rt);
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(g_ctx->Map(st, 0, D3D11_MAP_READ, 0, &m))) return 3;
    save_bmp(argv[1], (const uint8_t *)m.pData, m.RowPitch, W, H, hdr10);
    printf("saved %s\n", argv[1]);
    fflush(stdout);
    _exit(0);                                          // no destructors: the threads that read the pictures still run
}
