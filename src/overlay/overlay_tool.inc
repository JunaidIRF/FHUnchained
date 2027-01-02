// In-game OfflineTool (docs/INGAME_TOOL.md): OfflineTool's pages as game-style screens, built from the
// widgets above (w_list_item, w_option, scroll lists, footer). Included by overlay.cpp after the widgets.
// Opened from the Unchained panel's list; Esc goes back one level (OV_TOOL handles its own Esc).
// Writes the same files and sends the same fh_ commands as OfflineTool.exe, so both stay in step.
#include <unordered_map>
#include <algorithm>
#include <functional>
#include <random>

extern "C" {
int fhx_gamemode(int i, char *name, int nn, char *desc, int dn);   // the mods' game modes (fhu_core.inc.c)
int fhx_get_setting(const char *k);              // this session's value (maxplayers, humans, startdelay, ...)
void fhx_ini_path(char *path);                   // offline.ini
const char *fhx_arcade_current(void);            // the custom quest on the Weekly card ("" = the real weekly)
int fhx_custom_quests(char *buf, int n);         // custom quest names, one a line
}

static volatile LONG g_tool_page;
static Focus g_tool_focus[6];                    // one per page (TOOL_SETTINGS .. TOOL_MODS)
static Scroll g_tool_scroll[6];

static void tool_back(void) { overlay_set_mode(OV_PANEL); }

// The layout of the game's Options pages (matched to its Display page at 1280x720): option rows 1255 wide at
// x 76.5, 53 apart from y 295.5; the TIPS box on the right (x 1359-1822.5) explains the focused row.
static const float OX = 76.5f, OW = 1255, ORH = 53, OY = 295.5f;
// a page: dimmed game background, its title with the gold marker; returns the draw list
static ImDrawList *tool_begin(const char *title, int page) {
    begin_screen("##fhu_tool", 0.78f);
    ImDrawList *dl = ImGui::GetWindowDrawList();
    focus_begin(g_tool_focus[page], false);
    page_title(dl, title);
    return dl;
}
// a short note on the page (the description line shows it for 5 s): a refused change, a confirmation question
static std::string g_tool_note;
static ULONGLONG g_tool_note_at;
static void tool_note(const std::string &s) { g_tool_note = s; g_tool_note_at = GetTickCount64(); fhx_log(("~ tool: " + s).c_str()); }
static const char *tool_note_now(void) { return !g_tool_note.empty() && GetTickCount64() - g_tool_note_at < 5000 ? g_tool_note.c_str() : nullptr; }

// Extra footer legends, like the game's Options pages (right to left: ESC Back, F1 Reset to default, 1 Apply).
// Set before tool_footer, for that frame: g_tf_reset_what = what F1 resets (pages where a reset makes sense; F1
// asks once more first, a reset cannot be undone), g_tf_apply = the label of key 1 (pages whose changes wait,
// only while something waits). After tool_footer: g_tf_hit = 2 reset (confirmed), 3 apply, else 0.
static const char *g_tf_reset_what, *g_tf_apply, *g_tf_reset_label;
static int g_tf_hit;
static ULONGLONG g_tf_reset_at;
// the footer: description + legends (clickable); true = go back. tips: like the Options pages, the whole
// text in the TIPS box and its first sentence as the description below.
static bool tool_footer(ImDrawList *dl, const char *desc, bool tips = false) {
    if (const char *nt = tool_note_now()) desc = nt;    // a note wins (refusals, "press F1 again")
    std::string first;
    if (tips && desc) {
        tips_box(dl, desc);
        const char *e = strstr(desc, ". ");
        first = e ? std::string(desc, e + 1) : std::string(desc);
        desc = first.c_str();
    }
    Legend L[3];
    int n = 0, i_apply = -1, i_reset = -1;
    if (g_tf_apply) { i_apply = n; L[n++] = { GA_KEY_1, "1", g_tf_apply }; }
    if (g_tf_reset_what) { i_reset = n; L[n++] = { GA_KEY_F1, "F1", g_tf_reset_label ? g_tf_reset_label : "Reset to default" }; }
    int i_back = n;
    L[n++] = { GA_KEY_ESC, "ESC", "Back" };
    int c = footer(dl, desc, nullptr, 0, L, n);
    g_tf_hit = 0;
    if (g_edit_row < 0) {                                 // typing: the keys belong to the edit box
        if (i_apply >= 0 && (c == i_apply || ImGui::IsKeyPressed(ImGuiKey_1, false))) { g_tf_hit = 3; fhx_ui_sound(1); }
        if (i_reset >= 0 && (c == i_reset || ImGui::IsKeyPressed(ImGuiKey_F1, false))) {
            if (g_tf_reset_at && GetTickCount64() - g_tf_reset_at < 5000) { g_tf_hit = 2; g_tf_reset_at = 0; g_tool_note.clear(); fhx_ui_sound(1); }
            else { g_tf_reset_at = GetTickCount64(); tool_note(std::string("Press F1 again to reset ") + g_tf_reset_what + "."); fhx_ui_sound(0); }
        }
    }
    g_tf_apply = g_tf_reset_what = g_tf_reset_label = nullptr;
    bool b = c == i_back || ImGui::IsKeyPressed(ImGuiKey_Escape, false);
    if (b && g_edit_row < 0) fhx_ui_sound(2);           // the game's back sound (not when Esc only ends an edit)
    return b;
}

// the hero's picture from the game (its half body art, 360 x 512) beside a hero list: centred on cx, standing on y 925, h high
// (stage pixels); fades in when another hero gets the focus
#include "hero_pics.h"
static void hero_art(ImDrawList *dl, const std::string &hero, float cx, float h) {
    uint64_t id = 0;
    for (auto &p : g_hero_pics) if (hero == p.hero) id = p.half;
    static uint64_t last;
    static ULONGLONG since;
    if (id != last) { last = id; since = 0; }
    int w = 0, ph = 0;
    ID3D11ShaderResourceView *s = id ? ga_look(id, g_dev, &w, &ph, nullptr) : nullptr;
    if (!s || w <= 16 || ph <= 16) return;                        // still being read
    if (!since) since = GetTickCount64();
    float a = (std::min)(1.0f, (float)(GetTickCount64() - since) / 150.0f), hw = h * w / ph * 0.5f;
    dl->AddImage((ImTextureID)(uintptr_t)s, P(cx - hw, 925 - h), P(cx + hw, 925), ImVec2(0, 1), ImVec2(1, 0), col(255, 255, 255, a));
}

// ---------------------------------------------------------------- offline.ini
static std::string ini_get(const char *sec, const char *key, const char *def = "") {
    char path[MAX_PATH], v[256];
    fhx_ini_path(path);
    GetPrivateProfileStringA(sec, key, def, v, sizeof(v), path);
    return v;
}
static void ini_set(const char *sec, const char *key, const char *val) {
    char path[MAX_PATH], m[300];
    fhx_ini_path(path);
    WritePrivateProfileStringA(sec, key, val, path);
    snprintf(m, sizeof(m), "~ tool: offline.ini [%s] %s=%s", sec, key, val);
    fhx_log(m);
}

// a slider row for a number (the game's OptionSliderItem); *v changes within lo..hi by step; true = changed
static bool w_number_row(ImDrawList *dl, float x, float y, float w, const char *label, int *v, int lo, int hi,
                         int step, const char *zero_text = nullptr, bool *focused = nullptr) {
    char val[64];
    if (*v == 0 && zero_text) snprintf(val, sizeof(val), "%s", zero_text);
    else snprintf(val, sizeof(val), "%d", *v);
    int d = w_slider(dl, x, y, w, label, val, hi > lo ? (float)(*v - lo) / (float)(hi - lo) : 0.0f, focused);
    if (!d) return false;
    int nv = *v + d * step;
    if (nv < lo) nv = lo;
    if (nv > hi) nv = hi;
    if (nv == *v) return false;
    *v = nv;
    return true;
}
// an on/off row: the game's toggle box; true = changed
static bool w_onoff_row(ImDrawList *dl, float x, float y, float w, const char *label, bool *v, bool *focused = nullptr) {
    return w_toggle(dl, x, y, w, label, v, focused);
}

// ---------------------------------------------------------------- Settings
static std::string w_choice_row(ImDrawList *dl, float x, float y, float w, const char *label, const std::string &cur, bool from_all,
                                const std::vector<std::string> &opts, bool *focused);
static void draw_tool_settings(void) {
    bool was_editing = g_edit_row >= 0;                // Esc then ends the edit, not the page
    g_focus_frozen = was_editing;                      // typing: the arrow keys stay in the edit box
    ImDrawList *dl = tool_begin("Settings", TOOL_SETTINGS);
    const float x = OX, w = OW, rh = 50;               // the game's Options page layout (rows 53: 50 here, so 12 rows fit above the description)
    float y = OY;
    static Scroll scroll;
    std::string nv;
    int modes = fhx_gamemode(-1, nullptr, 0, nullptr, 0), rows = modes > 0 ? 17 : 16, row = 0;
    ScrollView sv = scroll_begin(dl, scroll, x, OY, w, rh * 12, rh, rows, g_f->cur);
    auto next = [&]() {                                // the next row: its place, or skipped (still counts for the keys)
        int i = row++;
        y = scroll_row_y(sv, i);
        if (i >= sv.first && i <= sv.last) return true;
        g_f->n++;
        return false;
    };
    const char *desc = nullptr;
    bool b, f, in_match = fhx_in_match() != 0;
    char cmd[64];

    int v;
    if (modes > 0 && next()) {                         // the mods' game modes (fh_gamemode)
        std::vector<std::string> names = { "Normal" }, descs = { "The game's own rules. Mods in FHUnchained\\mods can add game modes. This session only (until the game closes)." };
        for (int i = 0; i < modes; i++) {
            char n[48], d[160];
            fhx_gamemode(i, n, sizeof(n), d, sizeof(d));
            names.push_back(n);
            descs.push_back(std::string(d) + ". From the next match. This session only (until the game closes).");
        }
        char now[48];
        fhx_gamemode(-2, now, sizeof(now), nullptr, 0);
        int cur = 0;
        for (size_t i = 1; i < names.size(); i++) if (names[i] == now) cur = (int)i;
        std::string nc = w_choice_row(dl, x, y, w, "Game mode", names[cur], false, names, &f);
        if (!nc.empty() && nc != names[cur]) {
            if (in_match) fhx_ui_sound(0); else fhx_cmd(("fh_gamemode " + (nc == names[0] ? std::string("0") : nc)).c_str());
        }
        static std::string gd;
        if (f) { gd = in_match ? "Change it in the menu, not during a match." : descs[cur]; desc = gd.c_str(); }
    }
    if (next()) {
        v = fhx_get_setting("maxplayers");
        if (w_number_row(dl, x, y, w, "Players per team", &v, 0, 32, 1, nullptr, &f)) { snprintf(cmd, sizeof(cmd), "fh_maxplayers %d", v); fhx_cmd(cmd); }
        if (f) desc = "Players in each team from the next match (bots fill the free places); 0 = the game's own number. Past 24 a team, lower the human slots below. This session only (until the game closes).";
    }
    if (next()) {
        v = fhx_get_setting("humans");
        if (w_number_row(dl, x, y, w, "Human player slots", &v, 1, 32, 1, nullptr, &f)) {
            if (in_match) fhx_ui_sound(0); else { snprintf(cmd, sizeof(cmd), "fh_humans %d", v); fhx_cmd(cmd); }
    }
    if (f) desc = in_match ? "Change it in the menu, not during a match." :
                 "The game has 64 fighter places: 16 for humans and 48 for bots. Fewer human slots = more bots (1 = 32v32 against bots). This session only (until the game closes).";
    }
    if (next()) {
        v = fhx_get_setting("startdelay");
        if (w_number_row(dl, x, y, w, "Extra wait before the first round (s)", &v, 0, 300, 5, "Off", &f)) { snprintf(cmd, sizeof(cmd), "fh_startdelay %d", v); fhx_cmd(cmd); }
        if (f) desc = "Seconds added before the first round, so LAN players have time to join. This session only (until the game closes).";
    }
    if (next()) {
        b = fhx_get_setting("afkkick") != 0;
        if (w_onoff_row(dl, x, y, w, "Kick players who don't move", &b, &f)) fhx_cmd(b ? "fh_afkkick 1" : "fh_afkkick 0");
        if (f) desc = "The game's kick for inactivity (off by default in the offline mod). This session only (until the game closes).";
    }
    if (next()) {
        int host = fhx_get_setting("closelobby_host");
        b = fhx_get_setting("closelobby") != 0;
        if (w_onoff_row(dl, x, y, w, "Close the lobby", &b, &f)) { if (host) fhx_cmd(b ? "fh_closelobby 1" : "fh_closelobby 0"); else fhx_ui_sound(0); }
        if (f) desc = host ? "On: nobody else can join or find your match. Whoever is in stays. Until you leave the lobby." : "Only while you host a match.";
    }
    if (next()) {
        b = fhx_get_setting("allowdiffver") != 0;
        if (w_onoff_row(dl, x, y, w, "Let other versions of FHUnchained join", &b, &f)) fhx_cmd(b ? "fh_allowdiffver 1" : "fh_allowdiffver 0");
        if (f) desc = "Off: only players with the same version can join your matches. On: everybody, but the match can end for all of you when the versions differ.";
    }
    if (next()) {
        b = fhx_get_setting("arcadecoop") != 0;
        if (w_onoff_row(dl, x, y, w, "Arcade quests for LAN co-op", &b, &f)) fhx_cmd(b ? "fh_arcadecoop 1" : "fh_arcadecoop 0");
        if (f) desc = "Host arcade quests so a LAN player can join. This session only (until the game closes).";
    }
    if (next()) {
        b = fhx_get_setting("storycoop") != 0;
        if (w_onoff_row(dl, x, y, w, "Story missions for LAN co-op", &b, &f)) fhx_cmd(b ? "fh_storycoop 1" : "fh_storycoop 0");
        if (f) desc = "Host story missions so LAN players can join: a waiting room opens before the mission. Until the game closes.";
    }
    if (next()) {
        std::string name = ini_get("player", "name");
        if (w_text_row(dl, x, y, w, "Player name (next start)", name.c_str(), "Gamer0", &nv)) ini_set("player", "name", nv.substr(0, 15).c_str());
        if (g_f->cur == g_f->n - 1) desc = "Your name in matches (15 letters at most). Enter to change it.";
    }
    if (next()) {
        std::string ip = ini_get("lan", "ip");
        if (w_text_row(dl, x, y, w, "LAN address (next start)", ip.c_str(), "Automatic", &nv)) ini_set("lan", "ip", nv.c_str());
        if (g_f->cur == g_f->n - 1) desc = "This PC's address on the LAN, e.g. 192.168.1.20. Empty = found automatically.";
    }
    if (next()) {
        b = ini_get("lan", "nonetworkadapter", "0") == "1";
        if (w_onoff_row(dl, x, y, w, "Start without a network adapter (next start)", &b, &f)) ini_set("lan", "nonetworkadapter", b ? "1" : "0");
        if (f) desc = "Lets the game start when every network adapter is disabled or unplugged. Without it the game stops with the Ethernet cable error.";
    }
    if (next()) {
        b = ini_get("sound", "bigmatch_audio", "0") == "1";
        if (w_onoff_row(dl, x, y, w, "Big match sound (next start)", &b, &f)) ini_set("sound", "bigmatch_audio", b ? "1" : "0");
        if (f) desc = "For matches with more than 8 fighters: more sound memory (else many fighters stay silent), more sounds at once, and the announcer does not quieten the fight. Off = the game's own sound.";
    }
    if (next()) {
        {
            static const std::vector<std::string> mo = { "Off", "Your moves", "Everyone" };
            int cur = atoi(ini_get("hud", "movelog", "0").c_str());
            std::string nc = w_choice_row(dl, x, y, w, "Move names on screen", mo[cur >= 0 && cur <= 2 ? cur : 0], false, mo, &f);
            int ni = nc == mo[1] ? 1 : nc == mo[2] ? 2 : 0;
            if (ni != cur && !nc.empty()) fhx_cmd(ni == 0 ? "fh_movelog off" : ni == 1 ? "fh_movelog mine" : "fh_movelog all");
            if (f) desc = "Top left during a match: the name of each move as it starts (the names of the moveset editor), the newest on top. Your moves, or everyone's.";
            }
        if (next()) {
    }
    b = ini_get("performance", "fast_cloth", "0") == "1";
    if (w_onoff_row(dl, x, y, w, "Faster cloth in crowds (next start)", &b, &f)) ini_set("performance", "fast_cloth", b ? "1" : "0");
    if (f) desc = "More fps in big matches: the cloth physics (capes, skirts, hair) is worked out faster when many fighters are in view, with the same result. Off = the game's own.";
    }
    if (next()) {
        b = ini_get("mods", "nostory", "1") != "0";
        if (w_onoff_row(dl, x, y, w, "Your modifiers not in story / arcade", &b, &f)) fhx_cmd(b ? "fh_mods nostory 1" : "fh_mods nostory 0");
        if (f) desc = "On: the modifier list and presets (fh_mods) are for normal matches only; story missions and arcade quests keep their own modifiers. Off = used everywhere.";
    }
    if (next()) {
        b = ini_get("hud", "all_modifiers", "0") == "1";
        if (w_onoff_row(dl, x, y, w, "All modifier icons over the fighters", &b, &f)) fhx_cmd(b ? "fh_mods icons 1" : "fh_mods icons 0");
        if (f) desc = "The game shows 4 icons over a fighter. On: with more modifiers than that they take turns, the next 4 every 2.5 seconds. Off = as in the game.";
    }
    scroll_end(sv);

    focus_end();
    g_tf_reset_what = "this page (session options, LAN address, no network adapter, big match sound, faster cloth, modifier icons; your player name stays)";
    bool back = tool_footer(dl, desc, true);
    if (g_tf_hit == 2) {                               // the mod's defaults: the game's numbers, no extra wait, kick off, no co-op
        for (const char *c : { "fh_maxplayers 0", "fh_humans 16", "fh_startdelay 0", "fh_afkkick 0", "fh_arcadecoop 0", "fh_storycoop 0", "fh_gamemode 0", "fh_mods nostory 1", "fh_mods icons 0", "fh_allowdiffver 0" }) fhx_cmd(c);
        ini_set("lan", "ip", "");
        ini_set("lan", "nonetworkadapter", "0");
        ini_set("sound", "bigmatch_audio", "0");
        ini_set("performance", "fast_cloth", "0");
        tool_note("Settings back to their defaults (your player name stays).");
    }
    g_focus_frozen = false;
    if (back && !was_editing) tool_back();
    ImGui::End();
}

// ---------------------------------------------------------------- Moves: data (movedb.json, like OfflineTool)
// Loaded once on a background thread the first time the page opens. Values shown = the change in the
// movesets files if any, else the game's own value from movedb.json.
struct TLink { std::string target; int type = 0, start = 0, end = 0; };
struct TMove { std::string id, name, group, ab, ha; float stam = -1, range = -1; int len = 0, undodge = -1; std::vector<TLink> links; };   // undodge: 0 can be dodged, 1 the game's own undodgeable attack, -1 none
struct TAb { std::string name; float damage = -1; std::unordered_map<std::string, float> f; };   // f: every field
struct THero { std::string name, key, set; std::vector<std::string> own; bool npc() const { return !key.compare(0, 3, "Npc"); } bool part() const { return key == "NpcApollyon"; } };      // set: the root set's id; npc: no hero (the guardian ...), part: only some moves of her own, no whole moveset
static std::vector<THero> g_th;
static std::unordered_map<std::string, TMove> g_tm;
static std::unordered_map<std::string, TAb> g_ta;
static std::unordered_map<std::string, std::string> g_ttn;     // "Link To <graph>" nodes: id -> name
static volatile LONG g_tdb_state;                // 0 not loaded, 1 loading, 2 ready, 3 failed

static std::vector<std::string> json_str_array(const std::string &obj, const char *key) {
    std::vector<std::string> r;
    std::string pat = std::string("\"") + key + "\":[";
    size_t p = obj.find(pat);
    if (p == std::string::npos) return r;
    p += pat.size();
    while (p < obj.size() && obj[p] != ']') {
        size_t a = obj.find('"', p);
        if (a == std::string::npos) break;
        size_t b = obj.find('"', a + 1);
        if (b == std::string::npos) break;
        size_t close = obj.find(']', p);
        if (close != std::string::npos && a > close) break;
        r.push_back(obj.substr(a + 1, b - a - 1));
        p = b + 1;
    }
    return r;
}
// the object starting at the '{' at p (no nested objects inside, arrays are fine); returns its end
static size_t json_obj_end(const std::string &s, size_t p) {
    int depth = 0;
    bool str = false;
    for (size_t i = p; i < s.size(); i++) {
        char c = s[i];
        if (str) { if (c == '\\') i++; else if (c == '"') str = false; continue; }
        if (c == '"') str = true;
        else if (c == '{') depth++;
        else if (c == '}') { if (--depth == 0) return i; }
    }
    return std::string::npos;
}
static DWORD WINAPI tool_db_load(LPVOID) {
    char path[MAX_PATH];
    fhx_mod_file(path, "movesets\\movedb.json");
    FILE *f = fopen(path, "rb");
    if (!f) { InterlockedExchange(&g_tdb_state, 3); return 0; }
    std::string s;
    char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) s.append(buf, n);
    fclose(f);
    // heroes
    size_t p = s.find("\"heroes\":[");
    size_t hend = p != std::string::npos ? s.find("]}", p) : std::string::npos;    // not exact: stop at "moves"
    size_t mpos = s.find("\"moves\":{");
    while (p != std::string::npos && (p = s.find("{\"name\":", p)) != std::string::npos && (mpos == std::string::npos || p < mpos)) {
        size_t e = json_obj_end(s, p);
        if (e == std::string::npos) break;
        std::string o = s.substr(p, e - p + 1);
        THero h;
        h.name = json_str(o, "name");
        h.key = json_str(o, "key");
        h.set = json_str(o, "rootset");
        h.own = json_str_array(o, "own");
        g_th.push_back(h);
        p = e;
    }
    (void)hend;
    // moves and abilities: "<id>":{...}
    auto section = [&](const char *name, bool moves) {
        size_t q = s.find(std::string("\"") + name + "\":{");
        if (q == std::string::npos) return;
        q = s.find('{', q) + 1;
        while (q < s.size()) {
            while (q < s.size() && (s[q] == ',' || s[q] == ' ' || s[q] == '\n' || s[q] == '\r')) q++;
            if (q >= s.size() || s[q] != '"') break;
            size_t ke = s.find('"', q + 1);
            std::string id = s.substr(q + 1, ke - q - 1);
            size_t ob = s.find('{', ke);
            size_t oe = json_obj_end(s, ob);
            if (ob == std::string::npos || oe == std::string::npos) break;
            std::string o = s.substr(ob, oe - ob + 1);
            if (moves) {
                TMove m;
                m.id = id; m.name = json_str(o, "n"); m.group = json_str(o, "g"); m.ab = json_str(o, "a"); m.ha = json_str(o, "hyper_armor");
                std::string v = json_str(o, "stamina_cost"); if (!v.empty()) m.stam = (float)atof(v.c_str());
                v = json_str(o, "range"); if (!v.empty()) m.range = (float)atof(v.c_str());
                v = json_str(o, "len"); if (!v.empty()) m.len = atoi(v.c_str());
                v = json_str(o, "undodgeable"); if (!v.empty()) m.undodge = atoi(v.c_str());
                size_t lp = o.find("\"l\":[");
                if (lp != std::string::npos) {
                    lp += 5;
                    while (lp < o.size() && o[lp] == '[') {
                        size_t le = o.find(']', lp);
                        if (le == std::string::npos) break;
                        std::string t = o.substr(lp + 1, le - lp - 1);         // "id",type,start,end
                        TLink L;
                        size_t c1 = t.find(','), c2 = t.find(',', c1 + 1), c3 = t.find(',', c2 + 1);
                        if (c1 != std::string::npos && c2 != std::string::npos && c3 != std::string::npos) {
                            L.target = t[0] == '"' && c1 >= 2 ? t.substr(1, c1 - 2) : std::string();   // null = no target
                            L.type = atoi(t.c_str() + c1 + 1); L.start = atoi(t.c_str() + c2 + 1); L.end = atoi(t.c_str() + c3 + 1);
                            m.links.push_back(L);
                        }
                        lp = le + 1;
                        if (lp < o.size() && o[lp] == ',') lp++;
                    }
                }
                g_tm[id] = m;
            } else {
                TAb a;
                a.name = json_str(o, "n");
                std::string v = json_str(o, "damage"); if (!v.empty()) a.damage = (float)atof(v.c_str());
                static const char *const fields[] = { "damage", "stamina_damage", "effect", "unblockable", "interruptible", "knockback",
                                                      "knockback_block", "chip_damage", "can_unbalance", "can_kill", "can_bleed",
                                                      "can_stun", "revenge_gain" };
                for (const char *fn : fields) { v = json_str(o, fn); if (!v.empty()) a.f[fn] = (float)atof(v.c_str()); }
                g_ta[id] = a;
            }
            q = oe + 1;
        }
    };
    section("moves", true);
    section("abilities", false);
    {   // "targets":{"<id>":"Link To <graph>",...}
        size_t q = s.find("\"targets\":{");
        size_t qe = q != std::string::npos ? s.find('}', q) : std::string::npos;
        if (q != std::string::npos) q = s.find('{', q) + 1;
        while (q != std::string::npos && q < qe) {
            size_t a = s.find('"', q); if (a == std::string::npos || a > qe) break;
            size_t b = s.find('"', a + 1);
            size_t c = s.find('"', b + 1);
            size_t d = c != std::string::npos ? s.find('"', c + 1) : c;
            if (d == std::string::npos || d > qe) break;
            g_ttn[s.substr(a + 1, b - a - 1)] = s.substr(c + 1, d - c - 1);
            q = d + 1;
        }
    }
    std::stable_sort(g_th.begin(), g_th.end(), [](const THero &a, const THero &b) { return a.npc() != b.npc() ? b.npc() : !a.npc() && _stricmp(a.name.c_str(), b.name.c_str()) < 0; });      // the characters that are no heroes at the end, as in the file (Apollyon last)
    char m[160];
    snprintf(m, sizeof(m), "~ tool: movedb: %d heroes, %d moves, %d abilities", (int)g_th.size(), (int)g_tm.size(), (int)g_ta.size());
    fhx_log(m);
    InterlockedExchange(&g_tdb_state, g_th.empty() || g_tm.empty() ? 3 : 2);
    return 0;
}

// ---------------------------------------------------------------- Moves: the movesets files (OfflineTool's format)
// key = move|<id>|<field>, ability|<id>|<field>, anim|<id>, xlink|<move>|<template>.<k>; one place per key
// (the last file wins when reading, writing removes the key from every file first, like OfflineTool's Save).
static std::unordered_map<std::string, std::string> g_tedit;   // key -> value
static ULONGLONG g_tedit_at;
static std::string tool_movesets_dir(void) { char p[MAX_PATH]; fhx_mod_file(p, "movesets"); return p; }
static bool tool_line_key(const std::string &line, std::string *key, std::string *val) {
    std::string t = line.substr(0, line.find(';'));
    std::vector<std::string> w;
    size_t i = 0;
    while (i < t.size()) {
        while (i < t.size() && (t[i] == ' ' || t[i] == '\t' || t[i] == '\r')) i++;
        size_t j = i;
        while (j < t.size() && t[j] != ' ' && t[j] != '\t' && t[j] != '\r') j++;
        if (j > i) w.push_back(t.substr(i, j - i));
        i = j;
    }
    if (w.empty() || w[0][0] == '#') return false;
    if ((w[0] == "move" || w[0] == "ability") && w.size() >= 4) { *key = w[0] + "|" + w[1] + "|" + w[2]; *val = w[3]; return true; }
    if (w[0] == "copy" && w.size() >= 3) { *key = "copy|" + w[1]; *val = w[2]; for (size_t k = 3; k < w.size(); k++) *val += " " + w[k]; return true; }
    if (w[0] == "add" && (w.size() == 4 || w.size() == 6)) { *key = "add|" + w[1] + "|" + w[2] + "." + w[3]; *val = w[2]; for (size_t k = 3; k < w.size(); k++) *val += " " + w[k]; return true; }
    if (w[0] == "moveset" && w.size() >= 3) { *key = "set|" + w[1]; *val = w[2]; return true; }
    if (w[0] == "voice" && w.size() >= 3) { *key = "voice|" + w[1]; *val = w[2]; return true; }
    if (w[0] == "replace" && w.size() >= 5 && w[3] == "for") { *key = "rfor|" + w[1] + "|" + w[4]; *val = w[2]; return true; }
    if (w[0] == "anim" && w.size() >= 3) { *key = "anim|" + w[1]; *val = w[2]; return true; }
    if (w[0] == "replace" && w.size() >= 3) { *key = "repl|" + w[1]; *val = w[2]; return true; }
    if (w[0] == "link" && w.size() >= 4) {
        *key = "xlink|" + w[1] + "|" + w[2] + "." + w[3];
        *val = w[2];
        for (size_t k = 3; k < w.size(); k++) *val += " " + w[k];
        return true;
    }
    return false;
}
static std::vector<std::string> tool_files(void) {
    std::vector<std::string> r;
    std::string dir = tool_movesets_dir();
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA((dir + "\\*.txt").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return r;
    do r.push_back(dir + "\\" + fd.cFileName); while (FindNextFileA(h, &fd));
    FindClose(h);
    std::sort(r.begin(), r.end());
    return r;
}
static std::vector<std::string> tool_read_lines(const std::string &path) {
    std::vector<std::string> r;
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return r;
    std::string s;
    char buf[8192];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) s.append(buf, n);
    fclose(f);
    if (s.size() >= 3 && (unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF) s.erase(0, 3);
    size_t p = 0;
    while (p < s.size()) {
        size_t e = s.find('\n', p);
        std::string l = s.substr(p, e == std::string::npos ? std::string::npos : e - p);
        if (!l.empty() && l.back() == '\r') l.pop_back();
        r.push_back(l);
        if (e == std::string::npos) break;
        p = e + 1;
    }
    while (!r.empty() && r.back().empty()) r.pop_back();
    return r;
}
static void tool_load_edits(bool force) {
    if (!force && GetTickCount64() - g_tedit_at < 2000) return;
    g_tedit_at = GetTickCount64();
    g_tedit.clear();
    for (auto &f : tool_files())
        for (auto &l : tool_read_lines(f)) {
            std::string k, v;
            if (tool_line_key(l, &k, &v)) g_tedit[k] = v;
        }
}
static std::string tool_safe_name(const std::string &n) {
    std::string r = n;
    for (auto &c : r) if (strchr("<>:\"/\\|?*", c)) c = '_';
    return r;
}
// the game's limits (src/moves/moves.c / movelink.c; OfflineTool checks the same): changes, animation copies, added links
// (all, and per move). A note for the page when a new change would go over one.
static const int k_max_edits = 2048, k_max_anims = 48, k_max_repls = 128, k_max_xlinks = 256, k_max_xper = 12;
static bool tool_room_for(const std::string &key, int adding = 1) {
    if (g_tedit.count(key)) return true;                 // replaces a line, no new one
    int edits = 0, anims = 0, repls = 0, xl = 0, xper = 0;
    std::string xpre;
    bool is_x = !key.compare(0, 6, "xlink|"), is_a = !key.compare(0, 5, "anim|"), is_r = !key.compare(0, 5, "repl|");
    if (is_x) xpre = key.substr(0, key.find('|', 6) + 1);
    for (auto &kv : g_tedit) {
        if (!kv.first.compare(0, 6, "xlink|")) { xl++; if (is_x && !kv.first.compare(0, xpre.size(), xpre)) xper++; }
        else if (!kv.first.compare(0, 5, "anim|")) anims++;
        else if (!kv.first.compare(0, 5, "repl|")) repls++;
        else edits++;
    }
    if (is_x && xper + adding > k_max_xper) { tool_note("A move can have up to " + std::to_string(k_max_xper) + " added links."); return false; }
    if (is_x && xl + adding > k_max_xlinks) { tool_note("The game takes up to " + std::to_string(k_max_xlinks) + " added links (feints included)."); return false; }
    if (is_a && anims + adding > k_max_anims) { tool_note("The game takes up to " + std::to_string(k_max_anims) + " animation copies."); return false; }
    if (is_r && repls + adding > k_max_repls) { tool_note("The game takes up to " + std::to_string(k_max_repls) + " whole-move copies."); return false; }
    if (!is_x && !is_a && !is_r && edits + adding > k_max_edits) { tool_note("The game takes up to " + std::to_string(k_max_edits) + " changes."); return false; }
    return true;
}
static std::string g_hist_last; static ULONGLONG g_hist_time;          // overlay_moves2.inc: for Undo
static void hist_note(const std::string &what = "");
static bool tool_first_for(const std::string &key, const std::string &raw);      // a hero with another hero's moveset
static bool hist_same(const std::string &key) { return key == g_hist_last && GetTickCount64() - g_hist_time < 3000; }      // (a value turned step by step is one change)
// set (val non-empty) or remove (val empty) one change, then reload the game's list
static void tool_write_edit(const std::string &key, const std::string &val, const std::string &raw_line, const std::string &hero) {
    if (!val.empty() && !tool_room_for(key)) return;
    if (!val.empty() && tool_first_for(key, raw_line)) return;
    if (!hist_same(key)) hist_note();
    static const char *header = " moves, saved by OfflineTool. One change per line: ability|move <id> <field> <value>  (names after ;)";
    std::string hero_path = tool_movesets_dir() + "\\" + tool_safe_name(hero) + ".txt";
    bool hero_done = val.empty();
    std::vector<std::string> files = tool_files();
    if (!hero_done && std::find(files.begin(), files.end(), hero_path) == files.end()) files.push_back(hero_path);
    for (auto &path : files) {
        std::vector<std::string> lines = tool_read_lines(path), out;
        bool changed = false, tool_file = !lines.empty() && lines[0].find(" moves, saved by OfflineTool") != std::string::npos;
        if (lines.empty() && path == hero_path) { lines.push_back("# " + hero + header); tool_file = true; changed = true; }
        for (auto &l : lines) {
            std::string k, v;
            if (tool_line_key(l, &k, &v) && k == key) { changed = true; continue; }
            out.push_back(l);
        }
        if (!hero_done && path == hero_path) { out.push_back(raw_line); hero_done = true; changed = true; }
        if (!changed) continue;
        bool any = false;
        for (auto &l : out) { std::string k, v; if (tool_line_key(l, &k, &v)) { any = true; break; } }
        if (tool_file && !any) { DeleteFileA(path.c_str()); continue; }
        std::string tmp = path + ".tmp";
        FILE *f = fopen(tmp.c_str(), "wb");
        if (!f) continue;
        for (auto &l : out) { fputs(l.c_str(), f); fputs("\r\n", f); }
        fclose(f);
        MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
    }
    char m[300];
    snprintf(m, sizeof(m), "~ tool: moves: %s %s", key.c_str(), val.empty() ? "removed" : val.c_str());
    fhx_log(m);
    hist_note(key);
    tool_load_edits(true);
    fhx_cmd("fh_move reload");
}
// removes these changes from every movesets file at once (one write per file, one reload): the resets
static void tool_remove_keys(std::vector<std::string> keys) {
    if (keys.empty()) return;
    hist_note();
    std::sort(keys.begin(), keys.end());
    for (auto &path : tool_files()) {
        std::vector<std::string> lines = tool_read_lines(path), out;
        bool changed = false, tool_file = !lines.empty() && lines[0].find(" moves, saved by OfflineTool") != std::string::npos, any = false;
        for (auto &l : lines) {
            std::string k, v;
            bool is = tool_line_key(l, &k, &v);
            if (is && std::binary_search(keys.begin(), keys.end(), k)) { changed = true; continue; }
            if (is) any = true;
            out.push_back(l);
        }
        if (!changed) continue;
        if (tool_file && !any) { DeleteFileA(path.c_str()); continue; }
        std::string tmp = path + ".tmp";
        FILE *f = fopen(tmp.c_str(), "wb");
        if (!f) continue;
        for (auto &l : out) { fputs(l.c_str(), f); fputs("\r\n", f); }
        fclose(f);
        MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
    }
    char m[120];
    snprintf(m, sizeof(m), "~ tool: moves: %d change(s) removed", (int)keys.size());
    fhx_log(m);
    hist_note();
    tool_load_edits(true);
    fhx_cmd("fh_move reload");
}

// OfflineTool's feint rule (MovesPage.cs FeintTemplateOf): an attack without a feint of its own gets the
// feint link of the hero's heavy on the same side, else the top, else any move with a feint.
static int tool_feint_link(const TMove &m) {
    for (size_t i = 0; i < m.links.size(); i++) {
        auto it = g_tm.find(m.links[i].target);
        const std::string &tn = it != g_tm.end() ? it->second.name : std::string();
        if (m.links[i].type != 0 && tn.size() > 6 && tn.compare(tn.size() - 6, 6, "_Feint") == 0) return (int)i;
    }
    return -1;
}
static bool icontains(const std::string &s, const char *t) {
    std::string a = s, b = t;
    for (auto &c : a) c = (char)tolower((unsigned char)c);
    for (auto &c : b) c = (char)tolower((unsigned char)c);
    return a.find(b) != std::string::npos;
}
static const TMove *tool_feint_template(const THero &h, const TMove &m) {
    if (m.ab.empty() || !m.len || tool_feint_link(m) >= 0 || (m.name.size() > 6 && m.name.compare(m.name.size() - 6, 6, "_Feint") == 0)
        || icontains(m.name, "guardbreak") || icontains(m.name, "throw") || icontains(m.name, "grab")) return nullptr;
    std::vector<const TMove *> with;
    for (auto &id : h.own) {
        auto it = g_tm.find(id);
        if (it != g_tm.end() && it->second.id != m.id && tool_feint_link(it->second) >= 0) with.push_back(&it->second);
    }
    auto late = [](const std::string &n) { return icontains(n, "chain") || icontains(n, "finisher") || icontains(n, "dodge") || icontains(n, "zone"); };
    auto rank = [&](const TMove *t) { return (late(t->name) ? 1000 : 0) + (int)t->name.size(); };
    auto better = [&](const TMove *a, const TMove *b) { int ra = rank(a), rb = rank(b); return ra != rb ? ra < rb : a->name < b->name; };
    char side = 'T';
    for (size_t i = 0; i + 3 < m.name.size(); i++)
        if (m.name[i] == '_' && strchr("LRT", m.name[i + 1]) && (m.name[i + 2] == 'L' || m.name[i + 2] == 'H') && m.name[i + 3] == '_') { side = m.name[i + 1]; break; }
    for (char sd : { side, 'T' }) {
        std::string exact = std::string("Attack_") + sd + "H_Strike", part = std::string("_") + sd + "H_";
        const TMove *best = nullptr;
        for (auto *t : with) if (t->name == exact) return t;
        for (auto *t : with) if (t->name.find(part) != std::string::npos && (!best || better(t, best))) best = t;
        if (best) return best;
    }
    const TMove *best = nullptr;
    for (auto *t : with) if (!best || better(t, best)) best = t;
    return best;
}

// ---------------------------------------------------------------- Moves: the page (hero -> attacks -> one attack)
static int g_mv_level;                           // 0 heroes, 1 the hero's attacks, 2 one attack, 3/4 animation: hero, move,
static bool g_mv_repl;
static int g_mv_hero = -1, g_mv_src_hero = -1;   // 3 / 4 copy from a hero (g_mv_repl: the whole move, else the animation), 5 timings and added links, 6 add a link
static std::string g_mv_move;
static Focus g_mv_focus[15];
static Scroll g_mv_scroll[15];
static bool g_mv_whole;                          // add a link: the whole move as its window
static std::string fmtf(float v) { char b[32]; snprintf(b, sizeof(b), "%g", v); return b; }
static bool ends_with(const std::string &n, const char *sfx) { size_t k = strlen(sfx); return n.size() >= k && n.compare(n.size() - k, k, sfx) == 0; }
// the attack's recovery move with this suffix (_Miss, _Hit, _BadBlocked, _GoodBlocked): a direct link to it, else the
// hero's move in a linked "Link To <graph>" graph (like OfflineTool's recoveries); nullptr = none
static const TMove *tool_recovery(const THero &h, const TMove &m, const char *suffix) {
    for (auto &l : m.links) { auto t = g_tm.find(l.target); if (t != g_tm.end() && ends_with(t->second.name, suffix)) return &t->second; }
    // "Link To <move> (<graph>)" = that move in that graph; "Link To <graph>" = the graph (its move with the suffix)
    for (int pass = 0; pass < 2; pass++)
        for (auto &l : m.links) {
            auto t = g_ttn.find(l.target);
            if (t == g_ttn.end()) continue;
            std::string nm = t->second;
            if (!nm.compare(0, 8, "Link To ")) nm = nm.substr(8);
            size_t sp = nm.find(" (");
            std::string mv, gr;
            if (sp != std::string::npos && nm.back() == ')') { mv = nm.substr(0, sp); gr = nm.substr(sp + 2, nm.size() - sp - 3); }
            else gr = nm;
            if ((pass == 0) != !mv.empty()) continue;           // the named move first, then graphs
            for (auto &id : h.own) {
                auto mm = g_tm.find(id);
                if (mm == g_tm.end() || mm->second.group != gr || !ends_with(mm->second.name, suffix)) continue;
                if (!mv.empty() && mm->second.name != mv) continue;
                return &mm->second;
            }
        }
    return nullptr;
}
// the out-of-stamina twin (OOS_<name> in the same graph) among the hero's moves
static const TMove *tool_oos_twin(const THero &h, const TMove &m) {
    if (!m.name.compare(0, 4, "OOS_")) return nullptr;
    for (auto &id : h.own) { auto t = g_tm.find(id); if (t != g_tm.end() && t->second.name == "OOS_" + m.name && t->second.group == m.group) return &t->second; }
    return nullptr;
}
static const char *const k_rec_sfx[] = { "_Miss", "_Hit", "_BadBlocked", "_GoodBlocked" };
// the moves an animation copy covers (like OfflineTool's "Animation only" with out-of-stamina): pairs dst <- src
static std::vector<std::pair<const TMove *, const TMove *>> tool_anim_pairs(const THero &dh, const TMove &d, const THero &sh, const TMove &s) {
    std::vector<std::pair<const TMove *, const TMove *>> r;
    auto put = [&](const TMove *a, const TMove *b) {     // once per move (the twin shares its recoveries)
        for (auto &p : r) if (p.first == a) return;
        r.push_back({ a, b });
    };
    auto add = [&](const TMove &dm, const TMove &sm) {
        put(&dm, &sm);
        for (const char *sfx : k_rec_sfx) {
            const TMove *a = tool_recovery(dh, dm, sfx), *b = tool_recovery(sh, sm, sfx);
            if (a && b) put(a, b);
        }
    };
    add(d, s);
    const TMove *d2 = tool_oos_twin(dh, d), *s2 = tool_oos_twin(sh, s);
    if (d2 && s2) add(*d2, *s2);
    return r;
}
// the attack's copy now (kind "anim" or "repl" = the whole move): "" = its own, else "<Hero> <move>"
static std::string tool_copy_of(const TMove &m, const char *kind) {
    auto e = g_tedit.find(std::string(kind) + "|" + m.id);
    if (e == g_tedit.end()) return "";
    auto s = g_tm.find(e->second);
    std::string who;
    for (auto &h : g_th) for (auto &id : h.own) if (id == e->second) { who = h.name; break; }
    return (who.empty() ? std::string() : who + " ") + (s != g_tm.end() ? s->second.name : e->second);
}

// a hero's own attacks by name (the copy pages' list); all = every move: stances, dodges, blocks, counters, recoveries too
static bool g_mv_all, g_mv_all_src = true;       // the lists show every move: the hero's own page, the whole moves of another hero
static std::vector<const TMove *> tool_attacks_of(const THero &x, bool all = false) {
    std::vector<const TMove *> at;
    for (auto &id : x.own) { auto t = g_tm.find(id); if (t != g_tm.end() && (all || !t->second.ab.empty())) at.push_back(&t->second); }
    std::sort(at.begin(), at.end(), [](const TMove *a, const TMove *b) { return a->name != b->name ? a->name < b->name : a->id < b->id; });
    return at;
}
// every change that does nothing once the attack is replaced by a whole other move (OfflineTool PlanReplace): its own,
// its recoveries', its ability's when no other attack uses it
static std::vector<std::string> tool_replaced_keys(const THero &h, const TMove &m) {
    std::vector<std::string> ids = { m.id }, keys;
    for (const char *sfx : k_rec_sfx) { const TMove *r = tool_recovery(h, m, sfx); if (r) ids.push_back(r->id); }
    int users = 0;
    for (auto &kv : g_tm) if (!m.ab.empty() && kv.second.ab == m.ab) users++;
    for (auto &kv : g_tedit) {
        size_t a = kv.first.find('|'), b = kv.first.find('|', a + 1);
        std::string kind = kv.first.substr(0, a), id = kv.first.substr(a + 1, b == std::string::npos ? b : b - a - 1);
        if (kind == "ability" ? users == 1 && id == m.ab : std::find(ids.begin(), ids.end(), id) != ids.end()) keys.push_back(kv.first);
    }
    return keys;
}

// ---------------------------------------------------------------- Moves: timings and added links (OfflineTool's Timings)
static const int k_link_off = 9999;              // a window moved past any move's end = the link is off
static int tool_f2ms(int frames) { return (int)lround(frames * 1000.0 / 30.0); }
static std::string tool_ms_text(int frames) { return frames >= k_link_off ? "off" : std::to_string(tool_f2ms(frames)); }
static std::string tool_target_name(const std::string &id) {
    if (id.empty()) return "(none)";
    auto t = g_tm.find(id);
    if (t != g_tm.end()) return t->second.name;
    auto n = g_ttn.find(id);
    return n != g_ttn.end() ? n->second : "(" + id + ")";
}
// the same for a row: "Link To AutoEntry to <move> (<graph>)" is only <move>; the tips have the whole name
static std::string tool_target_short(const std::string &id) {
    std::string n = tool_target_name(id);
    for (const char *p : { "Link To ", "AutoEntry to " }) if (!n.compare(0, strlen(p), p)) n = n.substr(strlen(p));
    size_t g = n.rfind(" (");
    return g != std::string::npos && g > 0 ? n.substr(0, g) : n;
}
static std::vector<std::string> tool_words(const std::string &s) {
    std::vector<std::string> w;
    size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && s[i] == ' ') i++;
        size_t j = i;
        while (j < s.size() && s[j] != ' ') j++;
        if (j > i) w.push_back(s.substr(i, j - i));
        i = j;
    }
    return w;
}
// an added link's value "<template> <k> [force|keep] [start end]": its template move and link index
static const TMove *tool_xlink_template(const std::string &val, int *k) {
    *k = -1;
    auto w = tool_words(val);
    if (w.size() < 2) return nullptr;
    std::string id = w[0];
    for (auto &c : id) c = (char)tolower((unsigned char)c);
    if (!id.compare(0, 2, "0x")) id = id.substr(2);
    while (id.size() > 1 && id[0] == '0') id.erase(0, 1);
    char *e;
    long kk = strtol(w[1].c_str(), &e, 10);
    if (*e) return nullptr;
    auto t = g_tm.find(id);
    if (t == g_tm.end()) return nullptr;
    *k = (int)kk;
    return &t->second;
}
static bool tool_is_flag(const std::string &s) { return !_stricmp(s.c_str(), "force") || !_stricmp(s.c_str(), "keep"); }
// the window of an added link on m in frames, like the game and OfflineTool (MovesPage.cs XLinkWindow): the line's own
// "start end", else with force the whole move, else the template link's window cut at m's end and where m's own
// recovery link opens; -1 = none. true = the line has its own window.
static bool tool_xlink_window(const TMove &m, const std::string &val, int *st, int *en) {
    *st = *en = -1;
    int k;
    const TMove *t = tool_xlink_template(val, &k);
    auto w = tool_words(val);
    size_t i = 2;
    bool force = false;
    if (w.size() > i && tool_is_flag(w[i])) { force = !_stricmp(w[i].c_str(), "force"); i++; }
    int len = m.len;
    char *e1, *e2;
    if (w.size() >= i + 2) {
        long a = strtol(w[i].c_str(), &e1, 10), b = strtol(w[i + 1].c_str(), &e2, 10);
        if (!*e1 && !*e2) {
            *st = (int)a; *en = (int)b;
            if (len > 0 && *en > len && *st < k_link_off) *en = len;
            return true;
        }
    }
    if (force) { *st = 0; *en = len > 0 ? len : 1; return false; }
    if (!t || k < 0 || k >= (int)t->links.size() || t->links[k].type != 2) return false;
    *st = t->links[k].start;
    *en = len > 0 && t->links[k].end > len && *st < k_link_off ? len : t->links[k].end;
    if (*st < k_link_off)
        for (auto &l : m.links) {
            if (l.type != 2 || l.start <= *st || l.start >= *en) continue;
            std::string tn = tool_target_name(l.target);
            if (!tn.compare(0, 8, "Link To ") && ends_with(tn, "_Recoveries")) *en = l.start;
        }
    return false;
}
// the value with its own window (frames)
static std::string tool_xlink_with_window(const std::string &val, int st, int en) {
    auto w = tool_words(val);
    size_t i = 2;
    if (w.size() > i && tool_is_flag(w[i])) i++;
    std::string r;
    for (size_t j = 0; j < i && j < w.size(); j++) r += (j ? " " : "") + w[j];
    return r + " " + std::to_string(st) + " " + std::to_string(en);
}
static bool tool_is_feint_xlink(const std::string &val) {
    int k;
    const TMove *t = tool_xlink_template(val, &k);
    return t && k >= 0 && k < (int)t->links.size() && ends_with(tool_target_name(t->links[k].target), "_Feint");
}
// the comment OfflineTool writes after an added link line
static std::string tool_xlink_comment(const std::string &hero, const TMove &m, const std::string &val) {
    int k;
    const TMove *t = tool_xlink_template(val, &k);
    std::string s;
    if (tool_is_feint_xlink(val)) s = m.name + " can be feinted (the feint of " + t->name + ")";
    else s = m.name + " gets a link to " + (t && k >= 0 && k < (int)t->links.size() ? tool_target_name(t->links[k].target) : "?")
           + " (copied from " + (t ? t->name : "?") + " link " + std::to_string(k) + ")";
    s = hero + ": " + s;
    s.erase(std::remove(s.begin(), s.end(), '#'), s.end());
    s.erase(std::remove(s.begin(), s.end(), ';'), s.end());
    return s;
}

// "Add a link" choices: every link (not type 0) of the hero's moves, by move name; cached per hero
static const std::vector<std::pair<const TMove *, int>> &tool_link_choices(int hero) {
    static int c_hero = -1;
    static std::vector<std::pair<const TMove *, int>> c_links;
    if (c_hero != hero && hero >= 0 && hero < (int)g_th.size()) {
        c_hero = hero;
        c_links.clear();
        std::vector<const TMove *> ms;
        for (auto &id : g_th[hero].own) { auto t = g_tm.find(id); if (t != g_tm.end()) ms.push_back(&t->second); }
        std::sort(ms.begin(), ms.end(), [](const TMove *a, const TMove *b) { return a->name != b->name ? a->name < b->name : a->id < b->id; });
        for (auto *s : ms) for (size_t k = 0; k < s->links.size(); k++) if (s->links[k].type != 0) c_links.push_back({ s, (int)k });
    }
    return c_links;
}
// level 5: the attack's links (opens / closes, one frame a step, past its end = off) and its added links (window,
// remove); level 6: add a link = a copy of one link of the hero's moves (OfflineTool's "Add a link..."). Called inside
// draw_tool_moves (screen, title and focus begun); ends the screen.
static void moves_search(ImDrawList *dl, float y, int which, const char *hint);
static void moves_filter(std::vector<const TMove *> &at, const char *find);
static char g_mv_find[2][64];                    // the hero's own page, the page to copy from
#include "overlay_moves2.inc"
static void draw_tool_timings(ImDrawList *dl) {
    const char *desc = nullptr;
    static std::string dbuf;
    const THero &h = g_th[g_mv_hero];
    auto it = g_tm.find(g_mv_move);
    if (it == g_tm.end()) { g_mv_level = 1; focus_end(); ImGui::End(); return; }
    tool_load_edits(false);
    const TMove &m = tool_act(h, it->second);
    std::string mc = h.name + ": " + m.name + " (" + m.group + ")";
    auto timings_reset = [&]() {                       // "Game timings for this attack" and F1
        std::vector<std::string> keys;
        std::string lp = "move|" + m.id + "|link", xp = "xlink|" + m.id + "|";
        for (auto &kv : g_tedit) if (!kv.first.compare(0, lp.size(), lp) || !kv.first.compare(0, xp.size(), xp)) keys.push_back(kv.first);
        tool_remove_keys(keys);
    };
    const float x = OX, w = OW, rh = ORH;              // the game's Options page layout
    if (g_mv_level == 5) {
        std::string sub = "Timings of " + m.name;
        auto spd = g_tedit.find("move|" + m.id + "|speed");
        if (spd != g_tedit.end()) sub += "   (speed " + spd->second + " %: shown before the game scales them)";
        text(dl, F_LIST, P(117, 228), txt(0.85f), upper(sub.c_str()).c_str());
        enum { T_OPEN, T_CLOSE, T_X, T_XOPEN, T_XCLOSE };
        struct TR { int kind, li; std::string key; };
        std::vector<TR> rows;
        for (size_t li = 0; li < m.links.size(); li++) {
            if (m.links[li].type == 0) continue;
            std::string kp = "move|" + m.id + "|link" + std::to_string(li);
            rows.push_back({ T_OPEN, (int)li, kp + "_start" });
            rows.push_back({ T_CLOSE, (int)li, kp + "_end" });
        }
        std::vector<std::string> xk;
        std::string xpre = "xlink|" + m.id + "|";
        for (auto &kv : g_tedit) if (!kv.first.compare(0, xpre.size(), xpre)) xk.push_back(kv.first);
        std::sort(xk.begin(), xk.end());
        for (auto &k : xk) { rows.push_back({ T_X, -1, k }); rows.push_back({ T_XOPEN, -1, k }); rows.push_back({ T_XCLOSE, -1, k }); }
        int n = (int)rows.size();
        ScrollView sv = scroll_begin(dl, g_mv_scroll[5], x, OY, w, rh * 9, rh, n, g_f->cur < n ? g_f->cur : -1);
        bool changed_any = false;                        // after a change the rows are stale: stop, the rest only counted
        int i = 0;
        for (; i < n && !changed_any; i++) {
            if (i < sv.first || i > sv.last) { g_f->n++; continue; }
            TR &r = rows[i];
            float y = scroll_row_y(sv, i);
            bool f = false;
            int d = 0;
            std::string label, shown;
            if (r.kind == T_OPEN || r.kind == T_CLOSE) {
                const TLink &L = m.links[r.li];
                std::string tn = tool_target_name(L.target);
                int def = r.kind == T_OPEN ? L.start : L.end;
                auto e = g_tedit.find(r.key);
                bool has = e != g_tedit.end();
                int v = has ? atoi(e->second.c_str()) : def;
                label = "Link " + std::to_string(r.li) + (L.type == 1 ? " (at the end)" : "") + ": " + tool_target_short(L.target);
                shown = std::string(r.kind == T_OPEN ? "opens " : "closes ") + tool_ms_text(v) + (v < k_link_off ? " ms" : "")
                      + (has ? "   (game: " + tool_ms_text(def) + ")" : "");
                d = w_option(dl, x, y, w, label.c_str(), shown.c_str(), true, 720.0f / 1255.0f, &f);
                if (d) {
                    int hi = std::max(m.len, def < k_link_off ? def : 0);
                    if (hi < 1) hi = 1;
                    int nv = v >= k_link_off ? (d < 0 ? hi : v) : v + d;     // from off, Left = back to the end
                    if (nv < 0) nv = 0;
                    if (nv > hi && nv < k_link_off) nv = k_link_off;
                    if (nv != v) {
                        std::string c = mc + ", link to " + tn;
                        c.erase(std::remove(c.begin(), c.end(), '#'), c.end());
                        c.erase(std::remove(c.begin(), c.end(), ';'), c.end());
                        tool_write_edit(r.key, nv == def ? "" : std::to_string(nv), "move " + m.id + " link" + std::to_string(r.li)
                                        + (r.kind == T_OPEN ? "_start " : "_end ") + std::to_string(nv) + " ; " + c, h.name);
                        changed_any = true;
                    }
                }
                if (f) {
                    dbuf = "Goes to " + tn + ". The game's window: " + tool_ms_text(L.start) + " - " + tool_ms_text(L.end) + " ms (frames "
                         + std::to_string(L.start) + "-" + std::to_string(L.end) + ")" + (L.type == 1 ? ", taken at the end of the move" : "")
                         + ". One step = 1 frame (33 ms); past the move's end = off (never).";
                    desc = dbuf.c_str();
                }
            } else {
                auto e = g_tedit.find(r.key);
                if (e == g_tedit.end()) { g_f->n++; continue; }
                std::string val = e->second;
                int k;
                const TMove *t = tool_xlink_template(val, &k);
                std::string tn = t && k >= 0 && k < (int)t->links.size() ? tool_target_name(t->links[k].target) : val;
                label = std::string(tool_is_feint_xlink(val) ? "Added feint" : "Added link") + ": " + (t && k >= 0 && k < (int)t->links.size() ? tool_target_short(t->links[k].target) : val);
                int st, en;
                bool own = tool_xlink_window(m, val, &st, &en);
                if (r.kind == T_X) {
                    shown = "on, from " + (t ? t->name : std::string("?")) + " link " + std::to_string(k);
                    d = w_option(dl, x, y, w, label.c_str(), shown.c_str(), true, 720.0f / 1255.0f, &f);
                    if (d) { tool_write_edit(r.key, "", "", h.name); changed_any = true; }
                    if (f) { dbuf = "Goes to " + tn + ". Added to this attack (a copy of " + (t ? t->name : std::string("?")) + "'s link " + std::to_string(k) + "). Left or Right removes it."; desc = dbuf.c_str(); }
                } else {
                    bool op = r.kind == T_XOPEN;
                    int v = op ? st : en;
                    shown = std::string(op ? "opens " : "closes ") + (v < 0 ? std::string("-") : tool_ms_text(v) + (v < k_link_off ? " ms" : "")) + (own ? "   (own window)" : "");
                    d = w_option(dl, x, y, w, "", shown.c_str(), true, 720.0f / 1255.0f, &f);
                    if (d) {                                 // like OfflineTool's XLinkWindowChanged: closes before opens = refused
                        int len = m.len > 0 ? m.len : 1;
                        if (st < 0) { st = 0; en = len; }
                        int ost = st, oen = en;
                        if (op) st = st >= k_link_off ? (d < 0 ? std::min(en, len) : st) : std::max(0, st + d);
                        else en = en >= k_link_off ? (d < 0 ? len : en) : std::min(len, en + d);    // the game cuts at the end
                        if (en < st) tool_note("Closes has to be after Opens.");
                        else if (st != ost || en != oen) {
                            std::string nvv = tool_xlink_with_window(val, st, en);
                            tool_write_edit(r.key, nvv, "link " + m.id + " " + nvv + " ; " + tool_xlink_comment(h.name, m, nvv), h.name);
                            changed_any = true;
                        }
                    }
                    if (f) { desc = "The added link's window (one step = 1 frame). Not changed: the copied link's window, cut at this attack's end and where its own recovery opens."; }
                }
            }
        }
        for (; i < n; i++) g_f->n++;                     // rows after a change: counted, drawn next frame
        scroll_end(sv);
        float by = OY + rh * 9 + 8;
        if (w_list_item(dl, x, by, 520, "Add a link")) {
            if (m.len <= 0) tool_note(m.name + " has no length: links can't be added to it.");
            else { g_mv_level = 6; g_mv_focus[6].cur = 1; g_mv_scroll[6].off = 0; }
        }
        if (g_f->cur == g_f->n - 1) desc = "Copy a link of one of the hero's moves onto this attack (chains, feints, cancels: same target and button).";
        if (w_list_item(dl, x + 540, by, 720, "Game timings for this attack")) timings_reset();
        if (g_f->cur == g_f->n - 1) desc = "Remove this attack's link window changes and its added links (an added feint too).";
        if (!n) text(dl, F_LIST, P(111, 300), txt(0.7f), "This attack has no links in the move list.");
    } else {
        // level 6: add a link (row 0 the window, then the hero's links)
        const auto &c_links = tool_link_choices(g_mv_hero);
        std::string sub = "Add a link to " + m.name;
        text(dl, F_LIST, P(117, 228), txt(0.85f), upper(sub.c_str()).c_str());
        int n = (int)c_links.size() + 1;
        ScrollView sv = scroll_begin(dl, g_mv_scroll[6], x, OY, w, rh * 9, rh, n, g_f->cur);
        for (int i = 0; i < n; i++) {
            if (i < sv.first || i > sv.last) { g_f->n++; continue; }
            float y = scroll_row_y(sv, i);
            bool f = false;
            if (i == 0) {
                int d = w_option(dl, x, y, w, "Window", g_mv_whole ? "The whole move" : "The same as the copied link (cut at this attack's end)", true, 720.0f / 1255.0f, &f);
                if (d) g_mv_whole = !g_mv_whole;
                if (f) desc = "The window the added link gets on this attack (both can be changed afterwards on the timings page).";
                continue;
            }
            const TMove *s = c_links[i - 1].first;
            int k = c_links[i - 1].second;
            const TLink &L = s->links[k];
            std::string label = s->name + "  (link " + std::to_string(k) + ")";
            std::string shown = (L.type == 1 ? std::string("At the end") : tool_ms_text(L.start) + " - " + tool_ms_text(L.end) + " ms") + "   " + tool_target_short(L.target);
            w_option(dl, x, y, w, label.c_str(), shown.c_str(), false, 720.0f / 1255.0f, &f);
            bool click = ImGui::IsMouseClicked(0) && ImGui::IsMouseHoveringRect(P(x, y), P(x + w, y + 48));
            if (f && (g_enter || click)) {
                fhx_ui_sound(1);
                std::string key = "xlink|" + m.id + "|" + s->id + "." + std::to_string(k);
                std::string val = s->id + " " + std::to_string(k) + (g_mv_whole ? " keep 0 " + std::to_string(m.len > 0 ? m.len : 1) : "");
                if (tool_room_for(key)) {
                    tool_write_edit(key, val, "link " + m.id + " " + val + " ; " + tool_xlink_comment(h.name, m, val), h.name);
                    g_mv_level = 5;
                }
            }
            if (f) { dbuf = m.name + " gets a copy of this link: Enter to add. It goes to " + tool_target_name(L.target) + " (" + s->group + ")."; desc = dbuf.c_str(); }
        }
        scroll_end(sv);
    }
    if (const char *note = tool_note_now()) desc = note;
    focus_end();
    if (g_mv_level == 5) g_tf_reset_what = "this attack's timings and added links";
    bool back = tool_footer(dl, desc, true);
    if (g_tf_hit == 2 && g_mv_level == 5) timings_reset();
    if (back) g_mv_level = g_mv_level == 6 ? 5 : 2;
    ImGui::End();
}

// the search row above a list of moves: what is typed counts at once, Enter or Esc closes the box
static void moves_search(ImDrawList *dl, float y, int which, const char *hint) {
    int row = g_f->n;
    std::string nv;
    if (w_text_row(dl, 86, y, 900, "Search", g_mv_find[which], hint, &nv, 0.3f)) snprintf(g_mv_find[which], sizeof(g_mv_find[which]), "%s", nv.c_str());
    else if (g_edit_row == row) snprintf(g_mv_find[which], sizeof(g_mv_find[which]), "%s", g_edit_buf);
}
static void moves_filter(std::vector<const TMove *> &at, const char *find) {      // every word of it in the name, the group or the id
    std::string f = upper(find);
    at.erase(std::remove_if(at.begin(), at.end(), [&](const TMove *m) {
        std::string s = upper((m->name + " " + m->group + " " + m->id).c_str());
        for (size_t a = 0; a < f.size();) { size_t b = f.find(' ', a); if (b == std::string::npos) b = f.size(); if (b > a && s.find(f.substr(a, b - a)) == std::string::npos) return true; a = b + 1; }
        return false;
    }), at.end());
}
// every change of every hero is taken out of the files; they are kept as they were in movesets\before_reset
static void moves_reset_all(void) {
    tool_load_edits(true);
    std::vector<std::string> keys;
    for (auto &kv : g_tedit) keys.push_back(kv.first);
    if (keys.empty()) { tool_note("There are no changes."); return; }
    std::string dir = tool_movesets_dir() + "\\before_reset";
    CreateDirectoryA(dir.c_str(), nullptr);
    for (auto &p : tool_files()) if (_stricmp(p.substr(p.rfind('\\') + 1).c_str(), "movenames_extra.txt")) CopyFileA(p.c_str(), (dir + p.substr(p.rfind('\\'))).c_str(), FALSE);
    size_t n = keys.size();
    tool_remove_keys(keys);
    tool_note("All moves are the game's own again (" + std::to_string(n) + " change(s) removed, a copy is in movesets\\before_reset).");
}

static void draw_tool_moves(void) {
    bool was_editing = g_edit_row >= 0;          // Esc then ends the typing, not the page
    struct Thaw { ~Thaw() { g_focus_frozen = false; } } thaw;
    g_focus_frozen = was_editing;
    if (g_tdb_state == 0 && InterlockedCompareExchange(&g_tdb_state, 1, 0) == 0) {
        HANDLE t = CreateThread(nullptr, 0, tool_db_load, nullptr, 0, nullptr);
        if (t) CloseHandle(t); else InterlockedExchange(&g_tdb_state, 3);
    }
    const char *title = "Moves";
    std::string tbuf;
    if (g_mv_level >= 1 && g_mv_hero >= 0 && g_mv_hero < (int)g_th.size()) { tbuf = "Moves: " + g_th[g_mv_hero].name; title = tbuf.c_str(); }
    begin_screen("##fhu_tool", 0.78f);
    ImDrawList *dl = ImGui::GetWindowDrawList();
    focus_begin(g_mv_focus[g_mv_level], false);
    std::string tu = upper(title);
    page_title(dl, title);
    const char *desc = nullptr;
    static std::string dbuf;
    bool back = false;

    if (g_tdb_state != 2) {
        text(dl, F_LIST, P(111, 300), txt(0.7f), g_tdb_state == 3 ? "The move list (movesets\\movedb.json) could not be read." : "Loading the move list...");
        focus_end();
        back = tool_footer(dl, nullptr);
    } else if (g_mv_level == 0) {
        // the heroes
        int n = (int)g_th.size();
        if (g_f->cur >= 1 && g_f->cur <= n) hero_art(dl, g_th[g_f->cur - 1].key, 1310, 690);
        bool on = ini_get("moves", "edits", "1") != "0", f;
        if (w_toggle(dl, 86, 228, 700, "Edited moves", &on, &f)) { fhx_cmd(on ? "fh_move 1" : "fh_move 0"); ini_set("moves", "edits", on ? "1" : "0"); }
        ScrollView sv = scroll_begin(dl, g_mv_scroll[0], 86, 290, 700, 68 * 8, 68, n, g_f->cur - 1);
        for (int i = 0; i < n; i++) {
            if (i < sv.first || i > sv.last) { g_f->n++; continue; }
            if (w_list_item(dl, 86, scroll_row_y(sv, i), 700, g_th[i].name.c_str())) {
                g_mv_hero = i; g_mv_level = 1; g_mv_focus[1].cur = 1; g_mv_scroll[1].off = 0; g_mv_find[0][0] = 0; tool_load_edits(true);
            }
        }
        scroll_end(sv);
        desc = f ? "On = the moves you changed are used. Off = every move is the game's own; your changes are kept. In a LAN session the host's moves count."
                 : "Pick a hero to change their attacks (saved like OfflineTool's Moves tab, the game reloads them at once).";
        focus_end();
        g_tf_reset_what = "ALL moves of ALL heroes to the game's own"; g_tf_reset_label = "Reset all moves"; g_tf_apply = "Undo, changes, profiles";
        back = tool_footer(dl, desc);
        if (g_tf_hit == 3) { g_mv_level = 14; g_mv_focus[14].cur = 0; tool_load_edits(true); }
        if (g_tf_hit == 2) moves_reset_all();
        if (back) { tool_back(); ImGui::End(); return; }
        ImGui::End();
        return;
    } else if (g_mv_level == 1) {
        // the hero's attacks
        const THero &h = g_th[g_mv_hero];
        tool_load_edits(false);
        auto at = tool_attacks_of(tool_list(h), g_mv_all);
        hero_art(dl, h.key, 1430, 690);
        moves_search(dl, 228, 0, g_mv_all ? "all moves" : "all attacks");
        moves_filter(at, g_mv_find[0]);
        int ex = g_mv_find[0][0] ? 0 : 2, n = (int)at.size() + ex;
        ScrollView sv = scroll_begin(dl, g_mv_scroll[1], 86, 290, 900, 68 * 8, 68, n, g_f->cur - 1);
        for (int j = 0; j < n; j++) {
            if (j < sv.first || j > sv.last) { g_f->n++; continue; }
            if (j < ex) {
                std::string now = tool_edit("set|" + h.set), lab = j ? "A move on a button" : "Whole moveset: its own";
                if (!j && !now.empty()) for (auto &x : g_th) if (x.set == now) lab = "Whole moveset: " + x.name + "  *";
                if (w_list_item(dl, 86, scroll_row_y(sv, j), 900, lab.c_str())) { int l = j ? 7 : 13; g_mb_when = 0; g_mv_level = l; g_mv_focus[l].cur = 0; g_mv_scroll[l].off = 0; }
                if (g_f->cur == j + 1) desc = j ? "Another hero's move (or one of its own) on a button: in a dodge, standing ..." : "Fight with every move of another hero.";
                continue;
            }
            int i = j - ex;
            bool changed = false;
            std::string pre = "move|" + at[i]->id + "|", xpre = "xlink|" + at[i]->id + "|", ab = "ability|" + at[i]->ab + "|", an = "anim|" + at[i]->id, rp = tool_row_key(h, at[i]->id), bt = "add|" + at[i]->id + "|";
            for (auto &kv : g_tedit) if (!kv.first.compare(0, bt.size(), bt) || !kv.first.compare(0, pre.size(), pre) || !kv.first.compare(0, xpre.size(), xpre) || !kv.first.compare(0, ab.size(), ab) || kv.first == an || kv.first == rp) { changed = true; break; }
            std::string label = at[i]->name + (changed ? "  *" : "");
            if (w_list_item(dl, 86, scroll_row_y(sv, j), 900, label.c_str())) { g_mv_move = at[i]->id; g_mv_level = 2; g_mv_focus[2].cur = 0; }
            if (g_f->cur == j + 1) {
                dbuf = at[i]->group + (changed ? "  (changed: *)" : "") + (tool_set_hero(h) ? ".  " + tool_list(h).name + "'s move: a change counts only for " + h.name + "." : "");
                desc = dbuf.c_str();
            }
        }
        scroll_end(sv);
        if (at.empty()) text(dl, F_LIST, P(111, ex ? 446.f : 310.f), txt(0.7f), g_mv_find[0][0] ? "No move has that name." : "No attacks for this hero in the move list.");
        focus_end();
        g_tf_reset_what = "every change of this hero (values, feints, links, copies)";
        g_tf_apply = g_mv_all ? "Attacks only" : "All moves";
        back = tool_footer(dl, desc);
        if (g_tf_hit == 3) { g_mv_all = !g_mv_all; g_mv_focus[1].cur = 1; g_mv_scroll[1].off = 0; }
        if (g_tf_hit == 2) {                           // the hero's moves and their abilities, out of every file
            std::vector<std::string> keys;
            for (auto &id : h.own) {
                auto it = g_tm.find(id);
                std::string pre = "move|" + id + "|", xp = "xlink|" + id + "|", ap = it != g_tm.end() && !it->second.ab.empty() ? "ability|" + it->second.ab + "|" : "";
                for (auto &kv : g_tedit)
                    if (!kv.first.compare(0, pre.size(), pre) || !kv.first.compare(0, xp.size(), xp) || kv.first == "anim|" + id || kv.first == "repl|" + id ||
                        (!ap.empty() && !kv.first.compare(0, ap.size(), ap))) keys.push_back(kv.first);
                std::string bt = "add|" + id + "|", c = tool_edit("repl|" + id);
                if (tool_is_copy(c)) for (auto &k : tool_copy_keys(c)) keys.push_back(k);
                for (auto &kv : g_tedit) if (!kv.first.compare(0, bt.size(), bt) || kv.first == "voice|" + id) {
                    keys.push_back(kv.first);
                    auto w = tool_words(kv.second);
                    if (!w.empty() && tool_is_copy(w[0])) for (auto &k : tool_copy_keys(w[0])) keys.push_back(k);
                }
            }
            if (g_tedit.count("set|" + h.set)) keys.push_back("set|" + h.set);
            for (auto &kv : g_tedit) if (!kv.first.compare(0, 5, "rfor|") && ends_with(kv.first, ("|" + h.set).c_str())) { keys.push_back(kv.first); if (tool_is_copy(kv.second)) for (auto &k : tool_copy_keys(kv.second)) keys.push_back(k); }
            std::sort(keys.begin(), keys.end());
            keys.erase(std::unique(keys.begin(), keys.end()), keys.end());
            tool_remove_keys(keys);
            tool_note(h.name + ": " + std::to_string(keys.size()) + " change(s) removed.");
        }
        if (back && !was_editing) { g_mv_level = 0; ImGui::End(); return; }
        ImGui::End();
        return;
    } else if (g_mv_level >= 7) {
        draw_tool_moves2(dl);
        return;
    } else if (g_mv_level >= 5) {
        draw_tool_timings(dl);
        return;
    } else if (g_mv_level == 3 || g_mv_level == 4) {
        // the attack's animation from another hero: 3 = pick the hero (or its own), 4 = pick that hero's attack
        const THero &h = g_th[g_mv_hero];
        auto it = g_tm.find(g_mv_move);
        if (it == g_tm.end() || (g_mv_level == 4 && (g_mv_src_hero < 0 || g_mv_src_hero >= (int)g_th.size()))) { g_mv_level = 2; focus_end(); ImGui::End(); return; }
        const TMove &m = it->second;
        tool_load_edits(false);
        std::string sub = (g_mv_repl ? "Whole move for " : "Animation for ") + m.name;
        text(dl, F_LIST, P(117, 228), txt(0.85f), upper(sub.c_str()).c_str());
        if (g_mv_level == 3) {
            int n = (int)g_th.size() + 1;
            hero_art(dl, g_f->cur > 0 && g_f->cur < n ? g_th[g_f->cur - 1].key : h.key, 1310, 690);
            ScrollView sv = scroll_begin(dl, g_mv_scroll[3], 86, OY - 20, 700, 68 * 8, 68, n, g_f->cur);
            for (int i = 0; i < n; i++) {
                if (i < sv.first || i > sv.last) { g_f->n++; continue; }
                const char *label = i == 0 ? (g_mv_repl ? "Its own move" : "Its own animation") : g_th[i - 1].name.c_str();
                if (!w_list_item(dl, 86, scroll_row_y(sv, i), 700, label)) continue;
                if (i == 0 && g_mv_repl) {
                    const TMove *t2 = tool_oos_twin(tool_list(h), m);
                    std::vector<std::string> ks = { tool_row_key(h, m.id) };
                    if (t2) ks.push_back(tool_row_key(h, t2->id));
                    for (const TMove *d : { &m, t2 }) if (d) { std::string c = tool_edit(tool_row_key(h, d->id)); if (tool_is_copy(c)) for (auto &k : tool_copy_keys(c)) ks.push_back(k); }
                    tool_remove_keys(ks);
                    g_mv_level = 2;
                } else if (i == 0) {              // remove the copies: the move, its recoveries, its out-of-stamina twin
                    std::vector<const TMove *> ds = { &m };
                    const TMove *t2 = tool_oos_twin(h, m);
                    if (t2) ds.push_back(t2);
                    size_t base = ds.size();
                    for (size_t j = 0; j < base; j++)
                        for (const char *sfx : k_rec_sfx) { const TMove *r = tool_recovery(h, *ds[j], sfx); if (r) ds.push_back(r); }
                    for (auto *d : ds) if (g_tedit.count("anim|" + d->id)) tool_write_edit("anim|" + d->id, "", "", h.name);
                    g_mv_level = 2;
                } else {
                    g_mv_src_hero = i - 1;
                    auto at = tool_attacks_of(g_th[g_mv_src_hero], g_mv_repl && g_mv_all_src);
                    int same = 0;
                    for (int k = 0; k < (int)at.size(); k++) if (at[k]->name == m.name) same = k;
                    g_mv_find[1][0] = 0;
                    g_mv_focus[4].cur = same + 1;
                    g_mv_scroll[4].off = 0;
                    g_mv_level = 4;
                }
            }
            scroll_end(sv);
            if (g_mv_repl) desc = g_f->cur == 0 ? "Back to this attack's own move (and its out-of-stamina version)."
                                                 : "Pick the hero whose move it becomes (that hero need not be in the match: their moves are loaded for it).";
            else if (g_f->cur == 0) desc = "Back to this attack's own animation (removes the copy from it, its recoveries and its out-of-stamina version).";
            else desc = "Pick the hero whose animation it plays (that hero need not be in the match: their animations are loaded for it).";
        } else {
            const THero &sh = g_th[g_mv_src_hero];
            auto at = tool_attacks_of(sh, g_mv_repl && g_mv_all_src);
            hero_art(dl, sh.key, 1430, 690);
            moves_search(dl, 268, 1, g_mv_repl && g_mv_all_src ? "all moves" : "all attacks");
            moves_filter(at, g_mv_find[1]);
            int n = (int)at.size();
            ScrollView sv = scroll_begin(dl, g_mv_scroll[4], 86, 328, 900, 68 * 8, 68, n, g_f->cur - 1);
            for (int i = 0; i < n; i++) {
                if (i < sv.first || i > sv.last) { g_f->n++; continue; }
                std::string label = sh.name + ": " + at[i]->name;
                bool pick = w_list_item(dl, 86, scroll_row_y(sv, i), 900, label.c_str());
                if (pick && g_mv_repl) {
                    const TMove *d2 = tool_oos_twin(tool_list(h), m), *s2 = tool_oos_twin(sh, *at[i]);
                    std::vector<std::pair<const TMove *, const TMove *>> prs;
                    if (m.id != at[i]->id) prs.push_back({ &m, at[i] });
                    if (d2 && s2 && d2->id != s2->id) prs.push_back({ d2, s2 });
                    int fresh = 0;
                    for (auto &pr : prs) fresh += !g_tedit.count("repl|" + pr.first->id);
                    if (!fresh || tool_room_for("repl|" + std::string("new"), fresh)) {
                        tool_replace_own(h, prs, sh, false, false);
                        for (auto &kv : g_tedit)
                            if (!m.ab.empty() && !kv.first.compare(0, m.ab.size() + 9, "ability|" + m.ab + "|")) {
                                tool_note("Values you changed earlier (damage...) also belong to other moves, e.g. without lock-on: they stay.");
                                break;
                            }
                        g_mv_level = 2;
                    }
                } else if (pick) {
                    auto prs = tool_anim_pairs(h, m, sh, *at[i]);
                    int fresh = 0;
                    std::string fk;
                    for (auto &pr : prs) if (!g_tedit.count("anim|" + pr.first->id)) { fresh++; if (fk.empty()) fk = "anim|" + pr.first->id; }
                    if (fresh && !tool_room_for(fk, fresh)) prs.clear();     // all or none (the note says why)
                    else g_mv_level = 2;
                    for (auto &pr : prs)
                        tool_write_edit("anim|" + pr.first->id, pr.second->id,
                                        "anim " + pr.first->id + " " + pr.second->id + " ; " + h.name + ": " + pr.first->name + " with the animation of " + sh.name + " " + pr.second->name, h.name);
                }
                if (g_f->cur == i + 1 && g_mv_repl) {
                    dbuf = "The attack becomes " + sh.name + "'s real move: movement, hit, what it does to the target and recoveries, with values of its own. " + at[i]->group;
                    desc = dbuf.c_str();
                } else if (g_f->cur == i + 1) {
                    int np = (int)tool_anim_pairs(h, m, sh, *at[i]).size();
                    dbuf = std::to_string(np) + " move(s) get " + sh.name + "'s animation (this attack, its recoveries, out of stamina). " + at[i]->group;
                    desc = dbuf.c_str();
                }
            }
            scroll_end(sv);
        }
        if (const char *note = tool_note_now()) desc = note;
        focus_end();
        if (g_mv_level == 4 && g_mv_repl) g_tf_apply = g_mv_all_src ? "Attacks only" : "All moves";
        back = tool_footer(dl, desc);
        if (g_tf_hit == 3) { g_mv_all_src = !g_mv_all_src; g_mv_focus[4].cur = 1; g_mv_scroll[4].off = 0; }
        if (back && !was_editing) g_mv_level = g_mv_level == 4 ? 3 : 2;
        ImGui::End();
        return;
    } else {
        // one attack: OfflineTool's columns as rows (scrolling), then "game values"
        const THero &h = g_th[g_mv_hero];
        auto it = g_tm.find(g_mv_move);
        if (it == g_tm.end()) { g_mv_level = 1; focus_end(); ImGui::End(); return; }
        const TMove &m0 = it->second;                     // the hero's move; m = what it is now (a private copy of another one: its values)
        tool_load_edits(false);
        const TMove &m = tool_act(h, m0);
        const THero &hl = tool_list(h);                   // whose moves these are (a whole moveset of another hero)
        bool copy = &m != &m0;
        text(dl, F_LIST, P(117, 228), txt(0.85f), upper(copy ? (m0.name + " = " + tool_label(tool_copy_src(m.id)->id)).c_str() : m.name.c_str()).c_str());
        std::string mc = h.name + ": " + m.name + " (" + m.group + ")";
        auto ab = g_ta.find(m.ab);
        // the rows
        struct Row { int kind; std::string label, help, key, line_pre, comment; float def, step, lo, hi; const TMove *rec; const TMove *tp; int tk; };
        enum { R_NUM, R_BOOL, R_MS, R_HA, R_FEINT_OWN, R_FEINT, R_REPL, R_ANIM, R_TIMINGS, R_AFTER, R_HIT, R_VOICE, R_BUTTON, R_EFFECT };
        std::vector<Row> rows;
        rows.push_back({ R_REPL, "Whole move", "Make this attack another hero's real move: its movement, hit, what it does to the target, timing and follow-ups "
                         "(it gets values of its own). Enter to pick.", tool_row_key(h, m0.id), "", "", 0, 0, 0, 0, nullptr, nullptr, 0 });
        if (copy) {
            rows.push_back({ R_AFTER, "After it", "What it goes on with: the follow-ups of the hero it comes from, or your hero's own ones (as after the move it replaces).", "", "", "", 0, 0, 0, 0, nullptr, nullptr, 0 });
            rows.push_back({ R_HIT, "When hit in it", "Your hero's reactions, or also what only the other hero does when hit in that move (a counter, say).", "", "", "", 0, 0, 0, 0, nullptr, nullptr, 0 });
        }
        if (ab != g_ta.end()) {
            const TAb &A = ab->second;
            std::string ac = h.name + ": " + A.name, apre = "ability " + m.ab + " ";
            struct AF { const char *f, *label, *help; int kind; float step, hi; };
            static const AF afs[] = {
                { "damage", "Damage", "Health damage of its attack ability (moves that use the same ability change too).", R_NUM, 1, 999 },
                { "stamina_damage", "Stamina damage", "Stamina the target loses when hit.", R_NUM, 1, 999 },
                { "effect", "A hit leaves", "Bleed or fire on the one who is hit, as the game has it for these heroes. Left and right change it.", R_EFFECT, 1, 5 },
                { "unblockable", "Unblockable", "Cannot be blocked.", R_BOOL, 1, 1 },
                { "interruptible", "Interruptible", "Can be interrupted by a hit.", R_BOOL, 1, 1 },
                { "chip_damage", "Chip damage", "Deals chip damage when blocked.", R_BOOL, 1, 1 },
                { "can_unbalance", "Can unbalance", "Can unbalance the target.", R_BOOL, 1, 1 },
                { "can_kill", "Can kill", "Can kill.", R_BOOL, 1, 1 },
                { "revenge_gain", "Gives revenge", "Gives the target revenge.", R_BOOL, 1, 1 },
            };
            for (auto &x : afs) {
                auto fv = A.f.find(x.f);
                if (fv == A.f.end()) continue;
                rows.push_back({ x.kind, x.label, x.help, "ability|" + m.ab + "|" + x.f, apre + x.f + " ", ac, fv->second, x.step, 0, x.hi, nullptr, nullptr, 0 });
            }
        }
        std::string mpre = "move " + m.id + " ";
        if (m.undodge >= 0) {
            size_t at = rows.size();                       // below Unblockable
            for (size_t i = 0; i < rows.size(); i++) if (rows[i].label == "Unblockable") at = i + 1;
            if (m.undodge) rows.insert(rows.begin() + at, { R_FEINT_OWN, "Undodgeable", "The game's own: this attack can't be dodged.", "", "", "", 0, 0, 0, 0, nullptr, nullptr, 0 });
            else rows.insert(rows.begin() + at, { R_BOOL, "Undodgeable", "A dodge doesn't help against it: the attack keeps following. With the game's blue glow.",
                                                  "move|" + m.id + "|undodgeable", mpre + "undodgeable ", mc, 0, 1, 0, 1, nullptr, nullptr, 0 });
        }
        if (m.stam >= 0) rows.push_back({ R_NUM, "Stamina cost", "Stamina the attack costs.", "move|" + m.id + "|stamina_cost", mpre + "stamina_cost ", mc, m.stam, 1, 0, 200, nullptr, nullptr, 0 });
        if (m.range >= 0) rows.push_back({ R_NUM, "Range", "How far the attack reaches (game units).", "move|" + m.id + "|range", mpre + "range ", mc, m.range, 0.1f, 0.5f, 10, nullptr, nullptr, 0 });
        rows.push_back({ R_NUM, "Speed (%)", "100 = the game's speed; 200 = twice as fast (sounds and timings follow). Below 100 is experimental.",
                         "move|" + m.id + "|speed", mpre + "speed ", mc, 100, 5, 25, 400, nullptr, nullptr, 0 });
        if (m.len > 0) rows.push_back({ R_MS, "Length (ms)", "How long the attack lasts (1 frame = 33 ms).", "move|" + m.id + "|length", mpre + "length ", mc, (float)m.len, 1, 1, 300, &m, nullptr, 0 });
        struct RecDef { const char *suffix, *label, *help; };
        static const RecDef recs[] = { { "_Miss", "Whiff recovery (ms)", "The move after this attack hits nothing (its _Miss move): its length." },
                                       { "_Hit", "Hit recovery (ms)", "The move after this attack hits (its _Hit move): its length." },
                                       { "_BadBlocked", "Block recovery (ms)", "The move after this attack is blocked (its _BadBlocked move): its length." } };
        auto ends = [](const std::string &n, const char *sfx) { size_t k = strlen(sfx); return n.size() >= k && n.compare(n.size() - k, k, sfx) == 0; };
        for (auto &rd : recs) {
            const TMove *r = copy ? tool_rec_of(m, rd.suffix) : nullptr;
            if (!copy) for (auto &l : m.links) { auto t = g_tm.find(l.target); if (t != g_tm.end() && ends(t->second.name, rd.suffix)) { r = &t->second; break; } }
            for (size_t li = 0; !copy && !r && li < m.links.size(); li++) {          // "Link To <graph>": the hero's move in that graph
                auto t = g_ttn.find(m.links[li].target);
                if (t == g_ttn.end()) continue;
                std::string gname = t->second;
                if (!gname.compare(0, 8, "Link To ")) gname = gname.substr(8);
                size_t sp = gname.find(" (");
                if (sp != std::string::npos) gname = gname.substr(0, sp);
                for (auto &id : hl.own) { auto mm = g_tm.find(id); if (mm != g_tm.end() && mm->second.group == gname && ends(mm->second.name, rd.suffix)) { r = &mm->second; break; } }
            }
            if (r && r->len > 0)
                rows.push_back({ R_MS, rd.label, rd.help, "move|" + r->id + "|length", "move " + r->id + " length ", h.name + ": " + r->name + " (" + r->group + ")",
                                 (float)r->len, 1, 1, 300, r, nullptr, 0 });
        }
        if (!m.ha.empty()) rows.push_back({ R_HA, "Hyper armor", "Hyper armor in all the move's defense phases. partly = the game's own, only in some phases.",
                                           "move|" + m.id + "|hyper_armor", mpre + "hyper_armor ", mc, m.ha == "yes" ? 1.0f : m.ha == "no" ? 0.0f : 0.5f, 1, 0, 1, nullptr, nullptr, 0 });
        int own = tool_feint_link(m);
        const TMove *tp = own < 0 ? tool_feint_template(hl, m) : nullptr;
        if (own >= 0) rows.push_back({ R_FEINT_OWN, "Feint", "This attack has a feint of its own (its window: OfflineTool's Timings).", "", "", "", 0, 0, 0, 0, nullptr, nullptr, 0 });
        else if (tp) {
            int k = tool_feint_link(*tp);
            rows.push_back({ R_FEINT, "Feint", "Give this attack a feint: the feint of " + tp->name + " (its window, its button).",
                             "xlink|" + m.id + "|" + tp->id + "." + std::to_string(k), "", "", 0, 0, 0, 0, nullptr, tp, k });
        }
        rows.push_back({ R_BUTTON, "On a button", "Start another move out of this one with a button (any move of any hero, with values of its own). Enter to pick.", "", "", "", 0, 0, 0, 0, nullptr, nullptr, 0 });
        rows.push_back({ R_TIMINGS, "Timings and links", "When each of its links can be taken (chains, feints, cancels, recoveries), and links added from "
                         "the hero's other moves. Enter to open.", "", "", "", 0, 0, 0, 0, nullptr, nullptr, 0 });
        rows.push_back({ R_VOICE, "Voice", "What is heard with this move. Not every hero has shouts of his own.", "voice|" + m.id, "", "", 0, 0, 0, 0, nullptr, nullptr, 0 });
        rows.push_back({ R_ANIM, "Animation", "Play another hero's animation for this attack (its recoveries and out-of-stamina version too). Enter to pick.",
                         "anim|" + m.id, "", "", 0, 0, 0, 0, nullptr, nullptr, 0 });
        // draw them
        const float x = OX, w = OW, rh = ORH;          // the game's Options page layout
        int n = (int)rows.size();
        ScrollView sv = scroll_begin(dl, g_mv_scroll[2], x, OY, w, rh * 9, rh, n, g_f->cur < n ? g_f->cur : -1);
        for (int i = 0; i < n; i++) {
            if (i < sv.first || i > sv.last) { g_f->n++; continue; }
            Row &r = rows[i];
            float y = scroll_row_y(sv, i);
            bool f = false, has = g_tedit.count(r.key) != 0;
            auto e = g_tedit.find(r.key);
            float v = has ? (float)atof(e->second.c_str()) : r.def;
            std::string shown;
            int d = 0;
            switch (r.kind) {
            case R_NUM:
                shown = fmtf(v) + (has ? "   (game: " + fmtf(r.def) + ")" : "");
                d = w_option(dl, x, y, w, r.label.c_str(), shown.c_str(), true, 720.0f / 1255.0f, &f);
                if (d) {
                    float nv = roundf((v + d * r.step) * 100) / 100;
                    if (nv < r.lo) nv = r.lo;
                    if (nv > r.hi) nv = r.hi;
                    bool def = fabsf(nv - r.def) < 0.001f;
                    tool_write_edit(r.key, def ? "" : fmtf(nv), r.line_pre + fmtf(nv) + " ; " + r.comment, h.name);
                }
                break;
            case R_EFFECT:
            {
                // the value is the place in this list (src/moves/moveeffect.c); the same names as in OfflineTool. The last one can't be picked (a second bleed of Peacekeeper's)
                static const char *const names[] = { "Nothing", "Bleed (Nobushi)", "Bleed (Peacekeeper)", "Bleed (Shaman)", "Bleed (Valkyrie)", "Fire", "Bleed (Peacekeeper's stab)" };
                int now = v >= 0 && v <= 6 ? (int)v : 0, own = r.def >= 0 && r.def <= 6 ? (int)r.def : 0;
                shown = std::string(names[now]) + (has ? std::string("   (game: ") + names[own] + ")" : "");
                d = w_option(dl, x, y, w, r.label.c_str(), shown.c_str(), true, 720.0f / 1255.0f, &f);
                if (d) {
                    int nv = now == 6 ? (d > 0 ? 0 : 5) : (now + d + 6) % 6;
                    tool_write_edit(r.key, nv == own ? "" : std::to_string(nv), r.line_pre + std::to_string(nv) + " ; " + r.comment, h.name);
                }
                break;
            }
            case R_BOOL:
            {
                bool onv = v != 0;                         // the game's toggle box ("*" in the label: changed)
                std::string lab = r.label + (has ? "  *" : "");
                if (w_toggle(dl, x, y, w, lab.c_str(), &onv, &f)) {
                    int nv = onv ? 1 : 0;
                    bool def = (float)nv == r.def;
                    tool_write_edit(r.key, def ? "" : std::to_string(nv), r.line_pre + std::to_string(nv) + " ; " + r.comment, h.name);
                }
                break;
            }
            case R_MS: {
                char b[64];
                snprintf(b, sizeof(b), "%d", (int)lroundf(v * 1000.0f / 30.0f));
                shown = std::string(b) + (has ? "   (game: " + std::to_string((int)lroundf(r.def * 1000.0f / 30.0f)) + ")" : "");
                d = w_option(dl, x, y, w, r.label.c_str(), shown.c_str(), true, 720.0f / 1255.0f, &f);
                if (d) {
                    int nv = (int)v + d;                     // one frame a step
                    if (nv < (int)r.lo) nv = (int)r.lo;
                    if (nv > (int)r.hi) nv = (int)r.hi;
                    bool def = nv == (int)r.def;
                    tool_write_edit(r.key, def ? "" : std::to_string(nv), r.line_pre + std::to_string(nv) + " ; " + r.comment, h.name);
                }
                break;
            }
            case R_HA: {
                const char *gv = r.def == 1 ? "yes" : r.def == 0 ? "no" : "partly";
                shown = has ? std::string(v != 0 ? "Yes" : "No") + "   (game: " + gv + ")" : std::string(gv);
                d = w_option(dl, x, y, w, r.label.c_str(), shown.c_str(), true, 720.0f / 1255.0f, &f);
                if (d) {
                    int nv = has ? (v != 0 ? 0 : 1) : (r.def == 1 ? 0 : 1);
                    bool def = (float)nv == r.def;
                    tool_write_edit(r.key, def ? "" : std::to_string(nv), r.line_pre + std::to_string(nv) + " ; " + r.comment, h.name);
                }
                break;
            }
            case R_FEINT_OWN:
                w_option(dl, x, y, w, r.label.c_str(), "Yes (its own)", false, 720.0f / 1255.0f, &f);
                break;
            case R_TIMINGS: {
                int nl = 0, nx = 0, nc = 0;
                for (auto &l : m.links) nl += l.type != 0;
                std::string xp = "xlink|" + m.id + "|", lp = "move|" + m.id + "|link";
                for (auto &kv : g_tedit) { nx += !kv.first.compare(0, xp.size(), xp); nc += !kv.first.compare(0, lp.size(), lp); }
                shown = std::to_string(nl) + " links" + (nx ? ", " + std::to_string(nx) + " added" : "") + (nc ? ", " + std::to_string(nc) + " changed" : "");
                w_option(dl, x, y, w, "Timings and links", shown.c_str(), false, 720.0f / 1255.0f, &f);
                bool click = ImGui::IsMouseClicked(0) && ImGui::IsMouseHoveringRect(P(x, y), P(x + w, y + 48));
                if (f && (g_enter || click)) { g_mv_level = 5; g_mv_focus[5].cur = 0; g_mv_scroll[5].off = 0; fhx_ui_sound(1); }
                break;
            }
            case R_AFTER: case R_HIT: {
                bool chain = tool_copy_has(m.id, "chain"), react = tool_copy_has(m.id, "react"), after = r.kind == R_AFTER;
                const THero *sh = tool_hero_of(tool_copy_src(m.id)->id); std::string sn = sh ? sh->name : "The other hero";
                shown = after ? (chain ? h.name + "'s own follow-ups" : sn + "'s follow-ups") : react ? "Also " + sn + "'s reactions" : h.name + "'s reactions";
                if (w_option(dl, x, y, w, r.label.c_str(), shown.c_str(), true, 720.0f / 1255.0f, &f)) tool_copy_option(h, m0, after ? !chain : chain, after ? react : !react);
                break;
            }
            case R_VOICE: {
                int v = tool_voice(m.id);
                d = w_option(dl, x, y, w, r.label.c_str(), k_voices[v], true, 720.0f / 1255.0f, &f);
                if (d) { v = (v + d + 4) % 4; tool_write_edit(r.key, k_voice_words[v], "voice " + m.id + " " + k_voice_words[v] + " ; " + h.name + ": " + m0.name, h.name); }
                break;
            }
            case R_BUTTON: {
                int nb = 0; std::string bp = "add|" + m.id + "|", first;
                for (auto &kv : g_tedit) if (!kv.first.compare(0, bp.size(), bp)) { nb++; auto wd = tool_words(kv.second); if (wd.size() > 1) first = tool_btn_name(wd[1]); }
                shown = nb == 0 ? "None" : nb == 1 ? first : std::to_string(nb) + " buttons";
                w_option(dl, x, y, w, r.label.c_str(), shown.c_str(), false, 720.0f / 1255.0f, &f);
                bool click = ImGui::IsMouseClicked(0) && ImGui::IsMouseHoveringRect(P(x, y), P(x + w, y + 48));
                if (f && (g_enter || click)) { g_mb_when = -1; g_mb_move = m.id; g_mv_level = 8; g_mv_focus[8].cur = 0; g_mv_scroll[8].off = 0; fhx_ui_sound(1); }
                break;
            }
            case R_REPL:
            case R_ANIM: {
                bool whole = r.kind == R_REPL;
                std::string a = whole && copy ? tool_label(tool_copy_src(m.id)->id) : tool_copy_of(whole ? m0 : m, whole ? "repl" : "anim");
                shown = a.empty() ? "Its own" : a;
                w_option(dl, x, y, w, r.label.c_str(), shown.c_str(), false, 720.0f / 1255.0f, &f);
                bool click = ImGui::IsMouseClicked(0) && ImGui::IsMouseHoveringRect(P(x, y), P(x + w, y + 48));
                if (f && (g_enter || click)) { g_mv_level = 3; g_mv_repl = whole; g_mv_focus[3].cur = 0; g_mv_scroll[3].off = 0; fhx_ui_sound(1); }
                break;
            }
            case R_FEINT: {
                bool on = has;
                if (w_toggle(dl, x, y, w, on ? "Feint (added)" : "Feint", &on, &f)) tool_write_edit(r.key, !on ? "" : r.tp->id + " " + std::to_string(r.tk),
                                       "link " + m.id + " " + r.tp->id + " " + std::to_string(r.tk) + " ; " + h.name + ": " + m.name + " can be feinted (the feint of " + r.tp->name + ")", h.name);
                break;
            }
            }
            if (f) { dbuf = r.help; desc = dbuf.c_str(); }
        }
        scroll_end(sv);
        // back to the game's values: this attack's changes, its ability's and its recoveries' lengths (the list item, F1)
        auto attack_reset = [&]() {
            std::vector<std::string> keys;
            std::string pre = "move|" + m.id + "|", xpre = "xlink|" + m.id + "|", apre = "ability|" + m.ab + "|";
            std::vector<std::string> anims = { "anim|" + m.id, tool_row_key(h, m0.id), "voice|" + m.id };   // its copies: it, its twin, recoveries
            const TMove *t2 = tool_oos_twin(hl, m0);
            for (const TMove *d : { &m0, t2 }) if (d) { std::string c = tool_edit(tool_row_key(h, d->id)); if (tool_is_copy(c)) for (auto &k : tool_copy_keys(c)) keys.push_back(k); }
            if (t2) { anims.push_back("anim|" + t2->id); anims.push_back(tool_row_key(h, t2->id)); }
            for (const TMove *b : { &m, t2 }) if (b) for (const char *sfx : k_rec_sfx) { const TMove *rr = tool_recovery(hl, *b, sfx); if (rr) anims.push_back("anim|" + rr->id); }
            for (auto &kv : g_tedit) {
                bool mine = !kv.first.compare(0, pre.size(), pre) || !kv.first.compare(0, xpre.size(), xpre) || (!m.ab.empty() && !kv.first.compare(0, apre.size(), apre));
                for (auto &ak : anims) if (kv.first == ak) mine = true;
                for (auto &r : rows) if (r.kind == R_MS && r.rec != &m && kv.first == r.key) mine = true;
                if (mine) keys.push_back(kv.first);
            }
            tool_remove_keys(keys);
        };
        if (w_list_item(dl, x, OY + rh * 9 + 8, 700, "Game values for this attack")) attack_reset();
        if (g_f->cur == g_f->n - 1) desc = "Remove every change of this attack (its values, its ability's, its recoveries' lengths, an added feint, a copy from another hero).";
        if (const char *note = tool_note_now()) desc = note;
        focus_end();
        g_tf_reset_what = "this attack to the game's values";
        back = tool_footer(dl, desc, true);
        if (g_tf_hit == 2) attack_reset();
        if (back) { g_mv_level = 1; ImGui::End(); return; }
        ImGui::End();
        return;
    }
    if (back) tool_back();
    ImGui::End();
}

// ---------------------------------------------------------------- Arcade: the quest editor and its rules
#include "overlay_mods.inc"
#include "overlay_arcade.inc"
// a random quest (OfflineTool's Random quest: RandomChapter x n) saved as custom_arcade\random_quest.json; its name, "" = no data
static std::string arcade_make_random(int chapters, const char *diff, int bot_level) {
    if (!arcade_data_ok()) return "";
    AQuest q;
    q.name = "random_quest";
    q.botlevel = bot_level;
    for (int i = 0; i < chapters; i++) q.chapters.push_back(a_random_chapter(diff));
    std::string nm = a_save(q);
    char m[200];
    snprintf(m, sizeof(m), "~ tool: arcade: %s made (%d chapters, %s, bot level %d)", nm.c_str(), chapters, diff, bot_level);
    if (!nm.empty()) fhx_log(m);
    return nm;
}

// ---------------------------------------------------------------- Arcade
static void draw_tool_arcade(void) {
    if (g_ar_level > 0) { draw_arcade_editor(); return; }
    ImDrawList *dl = tool_begin("Arcade", TOOL_ARCADE);
    static char buf[8192];
    static ULONGLONG last;
    static int nq;
    if (GetTickCount64() - last > 2000) { nq = fhx_custom_quests(buf, sizeof(buf)); last = GetTickCount64(); }
    std::vector<std::string> names;
    names.push_back("");                            // the real weekly quest
    for (char *p = buf; nq && *p;) {
        char *e = strchr(p, '\n');
        names.push_back(e ? std::string(p, e - p) : std::string(p));
        if (!e) break;
        p = e + 1;
    }
    const char *cur = fhx_arcade_current();
    const float x = 86, w = 820, rh = 72;
    tool_heading(dl, x, 222, "On the Weekly card");
    const char *desc = nullptr;
    int n = (int)names.size();
    int frow = g_tool_focus[TOOL_ARCADE].cur;
    ScrollView sv = scroll_begin(dl, g_tool_scroll[TOOL_ARCADE], x, 290, w, rh * 8, rh, n, frow < n ? frow : -1);
    for (int i = 0; i < n; i++) {
        if (i < sv.first || i > sv.last) { g_f->n++; continue; }
        bool on = names[i] == cur;
        std::string label = (i == 0 ? std::string("Real weekly quest") : names[i]) + (on ? "   (on)" : "");
        if (w_list_item(dl, x, scroll_row_y(sv, i), w, label.c_str())) {
            std::string c = "fh_arcade " + (i == 0 ? std::string("off") : names[i]);
            fhx_cmd(c.c_str());
        }
        if (g_f->cur == i) desc = i == 0 ? "Put the real weekly quest back on the Weekly card." :
                                           "Put this custom quest on the Weekly card (Arcade > Weekly). Make quests with the Quest editor on the right, or in OfflineTool.exe.";
    }
    scroll_end(sv);
    if (n == 1) text(dl, F_FOOT, P(x + 25, 290 + rh + 10), txt(0.6f), "No custom quests yet: make one on the right, or in OfflineTool.exe (Arcade tab).");
    // a random quest (OfflineTool's "Random quest"), on the right
    int &chapters = g_ar_gen_n, &diff = g_ar_gen_diff, &botlevel = g_ar_gen_level;    // shared with the editor's "Random chapters"
    const char *const *diffs = k_adiffs, *const *levels = k_alevels;
    static std::string made;
    const float rx = 1000, rw = 820, ry = 290, rrh = 54;
    tool_heading(dl, rx, 222, "Make a random quest");
    bool f;
    if (w_number_row(dl, rx, ry, rw, "Chapters", &chapters, 1, 8, 1, nullptr, &f) || f) desc = "How many chapters (fights) the quest has.";
    static const std::vector<std::string> dl3(diffs, diffs + 3), lv5(levels, levels + 5);
    int d = w_option(dl, rx, ry + rrh, rw, "Difficulty", diffs[diff], true, 720.0f / 1255.0f, &f, 3, diff, &dl3);
    if (d) diff = (diff + d + 3) % 3;
    if (f) desc = "Easy: 1 enemy, rank 1. Medium: 1-2 enemies, rank 2, a buff each. Hard: 1-3 enemies, rank 3, 2 buffs each.";
    d = w_option(dl, rx, ry + rrh * 2, rw, "Bot level", levels[botlevel], true, 720.0f / 1255.0f, &f, 5, botlevel, &lv5);
    if (d) botlevel = (botlevel + d + 5) % 5;
    if (f) desc = "The enemies' skill. Auto = matches your gear (the game's way).";
    if (w_list_item(dl, rx, ry + rrh * 3 + 24, rw, "Make it and put it on the Weekly card")) {
        made = arcade_make_random(chapters, diffs[diff], botlevel);
        if (!made.empty()) { std::string c = "fh_arcade " + made; fhx_cmd(c.c_str()); last = 0; }
        else made = "-";
    }
    if (g_f->cur == g_f->n - 1)
        desc = made == "-" ? "Could not make it: tools\\arcade_builder_data.js is missing." :
               "Random mission types, maps, enemies and modifiers; saved as custom_arcade\\random_quest.json (opens in OfflineTool too), the next one replaces it.";
    if (!made.empty() && made != "-") text(dl, F_FOOT, P(rx + 25, ry + rrh * 3 + 24 + 80), txt(0.7f), "random_quest is on the Weekly card (Arcade > Weekly).");
    // the quest editor (OfflineTool's Arcade tab)
    tool_heading(dl, rx, 610, "Make your own");
    if (w_list_item(dl, rx, 680, rw, "Quest editor")) ar_go(1);
    if (g_f->cur == g_f->n - 1) desc = "Chapters, mission types, maps, enemies, modifiers and the card's text, like OfflineTool's Arcade tab.";
    focus_end();
    if (tool_footer(dl, desc)) tool_back();
    ImGui::End();
}

// ---------------------------------------------------------------- Gear (fh_gear: save\gear.ini, applied live)
// Hero list (gear_heroes.txt) -> the hero's settings. Values from save\gear.ini (the hero's section, by name or
// internal name; [all] when it has none); every change is the fh_gear command OfflineTool's Live mode sends.
struct GHero { std::string name, internal, label; };     // name "all" = the [all] section (every hero's defaults)
static std::vector<GHero> g_gh;
static int g_gear_level, g_gear_hero = -1, g_gear_piece, g_gear_no = 1;   // levels: 0 heroes, 1 a hero, 2 its pieces, 3 one piece (no: which one of that part)
static Focus g_gear_focus[4];
static Scroll g_gear_scroll;
static void gear_load_list(void) {
    if (!g_gh.empty()) return;
    char p[MAX_PATH];
    fhx_mod_file(p, "gear_heroes.txt");
    for (auto &l : tool_read_lines(p)) {                  // index|internal|name|guid|...
        size_t a = l.find('|'), b = a != std::string::npos ? l.find('|', a + 1) : a, c = b != std::string::npos ? l.find('|', b + 1) : b;
        if (c == std::string::npos) continue;
        GHero h;
        h.internal = l.substr(a + 1, b - a - 1);
        h.name = l.substr(b + 1, c - b - 1);
        h.label = h.name;
        if (!h.name.empty()) g_gh.push_back(h);
    }
    std::sort(g_gh.begin(), g_gh.end(), [](const GHero &x, const GHero &y) { return _stricmp(x.name.c_str(), y.name.c_str()) < 0; });
    if (!g_gh.empty()) g_gh.insert(g_gh.begin(), GHero{ "all", "all", "All heroes (defaults)" });
}
// the hero's value of key in gear.ini, from_all = it came from [all]; "" = not set
static std::string gear_get(const GHero &h, const char *key, bool *from_all) {
    char p[MAX_PATH], v[128];
    fhx_mod_file(p, "save\\gear.ini");
    *from_all = false;
    GetPrivateProfileStringA(h.name.c_str(), key, "", v, sizeof(v), p);
    if (!v[0]) GetPrivateProfileStringA(h.internal.c_str(), key, "", v, sizeof(v), p);
    if (!v[0]) { GetPrivateProfileStringA("all", key, "", v, sizeof(v), p); *from_all = v[0] != 0; }
    std::string s = v;
    while (!s.empty() && s.back() == ' ') s.pop_back();
    while (!s.empty() && s[0] == ' ') s.erase(0, 1);
    return s;
}
static void gear_cmd(const GHero &h, const std::string &rest) {
    std::string c = "fh_gear " + h.name + " " + rest;
    fhx_cmd(c.c_str());
}
// a row that steps through a list of values; returns the new value or "" when unchanged
static std::string w_choice_row(ImDrawList *dl, float x, float y, float w, const char *label, const std::string &cur, bool from_all,
                                const std::vector<std::string> &opts, bool *focused) {
    int i = -1;
    for (size_t k = 0; k < opts.size(); k++) if (!_stricmp(opts[k].c_str(), cur.c_str())) i = (int)k;
    std::string shown = cur.empty() ? "-" : cur;
    int n2 = (int)opts.size();
    std::string lab = label;
    if (from_all) (n2 > 20 ? lab : shown) += n2 > 20 ? " (all heroes)" : "   (all heroes)";        // (a slider has only room for the number)
    int d = n2 > 20 ? w_slider(dl, x, y, w, lab.c_str(), shown.c_str(), i >= 0 ? (float)i / (n2 - 1) : 0.0f, focused)     // long ranges: a slider
                    : w_option(dl, x, y, w, label, shown.c_str(), true, 720.0f / 1255.0f, focused, n2 >= 2 ? n2 : 0, i, &opts);   // short lists: choice boxes
    if (!d) return "";
    int n = (int)opts.size();
    if (n2 <= 20 && g_opt_pick >= 0) i = g_opt_pick;           // a box clicked
    else i = i < 0 ? (d > 0 ? 0 : n - 1) : (i + d + n) % n;
    return opts[i];
}
static std::vector<std::string> num_opts(int lo, int hi, bool with_max) {
    std::vector<std::string> v;
    for (int i = lo; i <= hi; i++) v.push_back(std::to_string(i));
    if (with_max) v.push_back("max");
    return v;
}
static void draw_tool_gear(void) {
    gear_load_list();
    bool was_editing = g_edit_row >= 0;                // Esc then ends the edit, not the page
    g_focus_frozen = was_editing;
    begin_screen("##fhu_tool", 0.78f);
    ImDrawList *dl = ImGui::GetWindowDrawList();
    focus_begin(g_gear_focus[g_gear_level], false);
    const char *desc = nullptr;
    static std::string dbuf;
    if (g_gear_level == 0 || g_gear_hero < 0 || g_gear_hero >= (int)g_gh.size()) {
        g_gear_level = 0;
        page_title(dl, "Gear");
        int n = (int)g_gh.size();
        if (g_f->cur < n) hero_art(dl, g_gh[g_f->cur].internal, 1310, 690);
        ScrollView sv = scroll_begin(dl, g_gear_scroll, 86, 250, 700, 68 * 9, 68, n, g_f->cur);
        for (int i = 0; i < n; i++) {
            if (i < sv.first || i > sv.last) { g_f->n++; continue; }
            bool on = false, fa;
            std::string en = gear_get(g_gh[i], "enabled", &fa);
            on = en == "1";
            std::string label = g_gh[i].label + (on ? "  *" : "");
            if (w_list_item(dl, 86, scroll_row_y(sv, i), 700, label.c_str())) { g_gear_hero = i; g_gear_level = 1; g_gear_focus[1].cur = 0; }
        }
        scroll_end(sv);
        if (!n) text(dl, F_LIST, P(111, 300), txt(0.7f), "gear_heroes.txt is missing (OfflineTool makes it).");
        desc = "Pick a hero for their gear and progression (* = switched on). Saved in save\\gear.ini, used at once.";
        focus_end();
        g_focus_frozen = false;
        if (tool_footer(dl, desc)) tool_back();
        ImGui::End();
        return;
    }
    const GHero &h = g_gh[g_gear_hero];
    std::string t = upper(("Gear: " + h.label).c_str());
    page_title(dl, t.c_str());
    if (g_gear_level >= 2) {
        // single pieces (OfflineTool's "Single pieces" grid): <piece>.<key> in the hero's section; "-" = as above
        static const char *const pieces[] = { "helm", "chest", "arms", "weapon1", "weapon2", "weapon3" };
        static const char *const pnames[] = { "Helm", "Chest", "Arms", "Weapon part 1", "Weapon part 2", "Weapon part 3" };
        char gp[MAX_PATH];
        fhx_mod_file(gp, "save\\gear.ini");
        auto own = [&](const std::string &key) {               // the hero's own value only (no [all] fallback, like OfflineTool)
            char v[128];
            GetPrivateProfileStringA(h.name.c_str(), key.c_str(), "", v, sizeof(v), gp);
            if (!v[0] && h.internal != h.name) GetPrivateProfileStringA(h.internal.c_str(), key.c_str(), "", v, sizeof(v), gp);
            std::string s = v;
            while (!s.empty() && s.back() == ' ') s.pop_back();
            while (!s.empty() && s[0] == ' ') s.erase(0, 1);
            return s;
        };
        auto set = [&](const std::string &piece, const char *key, const std::string &val) {
            if (!val.empty() && val != "-") {
                std::string c = piece;                          // helm.2 in gear.ini is "helm 2" for the command
                std::replace(c.begin(), c.end(), '.', ' ');
                gear_cmd(h, c + " " + key + " " + val);
                return;
            }
            std::string k = piece + "." + key;                  // back to the hero's settings: the key goes, then a rebuild
            WritePrivateProfileStringA(h.name.c_str(), k.c_str(), nullptr, gp);
            if (h.internal != h.name) WritePrivateProfileStringA(h.internal.c_str(), k.c_str(), nullptr, gp);
            gear_cmd(h, "apply");
        };
        auto report = [&](const char *piece) {                 // gear_report.txt: what the last rebuild made
            char rp[MAX_PATH];
            fhx_mod_file(rp, "gear_report.txt");
            bool in = false;
            for (auto &l : tool_read_lines(rp)) {
                if (l.size() > 2 && l[0] == ' ' && l[1] == ' ' && l[2] != ' ') { std::string w = l.substr(2, l.find(' ', 2) - 2); in = w == h.internal; continue; }
                if (l.empty() || l[0] != ' ') { in = false; continue; }
                size_t a = l.find_first_not_of(' ');
                if (in && a != std::string::npos && !l.compare(a, strlen(piece), piece) && l.size() > a + strlen(piece) && l[a + strlen(piece)] == ' ')
                    return l.substr(l.find_first_not_of(' ', a + strlen(piece)));
            }
            return std::string();
        };
        const float x = OX, w = OW, rh = ORH;              // the game's Options page layout
        static const char *const keys[] = { "rarity", "level", "gearlevel", "overcraft", "look", "perks" };
        auto count = [&](const char *part) {                   // how many of a part the hero gets (1-30)
            bool fa2;
            std::string v = gear_get(h, (std::string(part) + ".pieces").c_str(), &fa2);
            if (v.empty()) v = gear_get(h, "pieces", &fa2);
            int c = !_stricmp(v.c_str(), "max") ? 30 : atoi(v.c_str());
            return c < 1 ? 1 : c > 30 ? 30 : c;
        };
        if (g_gear_level == 2) {
            text(dl, F_LIST, P(117, 228), txt(0.85f), "SINGLE PIECES");
            for (int i = 0; i < 6; i++) {
                std::string sum;
                for (const char *k : keys) { std::string v2 = own(std::string(pieces[i]) + "." + k); if (!v2.empty()) sum += (sum.empty() ? "" : ",  ") + std::string(k) + " " + v2; }
                bool f2 = false;
                w_option(dl, x, OY + rh * i, w, pnames[i], sum.empty() ? "as the hero's settings" : sum.c_str(), false, 720.0f / 1255.0f, &f2);
                bool click = ImGui::IsMouseClicked(0) && ImGui::IsMouseHoveringRect(P(x, OY + rh * i), P(x + w, OY + rh * i + 48));
                if (f2 && (g_enter || click)) { g_gear_piece = i; g_gear_no = 1; g_gear_level = 3; g_gear_focus[3].cur = 0; fhx_ui_sound(1); }
                if (f2) {
                    std::string r = report(pieces[i]);
                    dbuf = "Only what should differ from the hero's settings. Enter to change.   Now: " + (r.empty() ? std::string("no generated gear yet") : r);
                    desc = dbuf.c_str();
                }
            }
            bool f2, fa2;
            std::string v2 = gear_get(h, "pieces", &fa2);
            std::string nv2 = w_choice_row(dl, x, OY + rh * 6, w, "Pieces of each part", v2.empty() ? "1" : v2, fa2, num_opts(1, 30, false), &f2);
            if (!nv2.empty()) gear_cmd(h, "pieces " + nv2);
            if (f2) desc = "More than one helm, chest ... to choose from on the gear screen, each with its own look and perks. Fewer from the next start.";
        } else {
            const int many = count(pieces[g_gear_piece]);
            if (g_gear_no > many) g_gear_no = many;
            const std::string pcs = std::string(pieces[g_gear_piece]) + (g_gear_no > 1 ? "." + std::to_string(g_gear_no) : "");
            const char *pc = pcs.c_str();
            std::string sub = std::string(pnames[g_gear_piece]) + (g_gear_no > 1 ? " no. " + std::to_string(g_gear_no) : "") + " (empty = the hero's settings)";
            text(dl, F_LIST, P(117, 228), txt(0.85f), upper(sub.c_str()).c_str());
            struct PR { const char *key, *label, *help; std::vector<std::string> opts; };
            std::vector<PR> prs = {
                { "rarity", "Rarity", "This piece's rarity.", { "-", "Legendary", "Epic", "Heroic", "Advanced", "Basic" } },
                { "level", "Level (0-5)", "This piece's crafting level.", { "-" } },
                { "gearlevel", "Gear level", "Legendary: the number on this piece (25-30).", { "-" } },
                { "overcraft", "Overcraft", "This piece's overcraft steps (0-4).", { "-" } },
            };
            for (auto &o : num_opts(0, 5, true)) prs[1].opts.push_back(o);
            for (auto &o : num_opts(25, 30, false)) prs[2].opts.push_back(o);
            for (auto &o : num_opts(0, 4, true)) prs[3].opts.push_back(o);
            float y = OY;
            bool f2;
            {
                std::string v2 = own(std::string(pieces[g_gear_piece]) + ".pieces");
                std::vector<std::string> o = num_opts(1, 30, false);
                o.insert(o.begin(), "-");
                std::string nv2 = w_choice_row(dl, x, y, w, "How many", v2.empty() ? "-" : v2, false, o, &f2);
                if (!nv2.empty()) set(pieces[g_gear_piece], "pieces", nv2);
                if (f2) { dbuf = "How many of this part you can choose from on the gear screen (now " + std::to_string(many) + "). - = the hero's setting. Fewer from the next start."; desc = dbuf.c_str(); }
                y += rh;
                if (many > 1) {                                // the rows below are for this one
                    nv2 = w_choice_row(dl, x, y, w, "Change number", std::to_string(g_gear_no), false, num_opts(1, many, false), &f2);
                    if (!nv2.empty()) g_gear_no = atoi(nv2.c_str());
                    if (f2) desc = "Which one of them the rows below are for.";
                    y += rh;
                }
            }
            for (auto &r : prs) {
                std::string v2 = own(std::string(pc) + "." + r.key);
                std::string nv2 = w_choice_row(dl, x, y, w, r.label, v2.empty() ? "-" : v2, false, r.opts, &f2);
                if (!nv2.empty()) set(pcs, r.key, nv2);
                if (f2) desc = r.help;
                y += rh;
            }
            std::string nv2;
            std::string lv = own(std::string(pc) + ".look");
            if (w_text_row(dl, x, y, w, "Look", lv.c_str(), "-", &nv2)) set(pc, "look", a_trim(nv2));
            if (g_f->cur == g_f->n - 1) desc = "Look number (1 = the first) or a look id; max = the last. Empty = the hero's setting. Enter to change.";
            y += rh;
            std::string pk = own(std::string(pc) + ".perks");
            if (w_text_row(dl, x, y, w, "Perks", pk.c_str(), "-", &nv2)) set(pc, "perks", a_trim(nv2));
            if (g_f->cur == g_f->n - 1) desc = "This piece's two perk rows, e.g. 1,4 (the first gets the bigger value). Empty = the hero's setting.";
            if (!desc) { std::string r = report(pc); dbuf = "Now: " + (r.empty() ? std::string("no generated gear yet") : r); desc = dbuf.c_str(); }
        }
        focus_end();
        g_tf_reset_what = g_gear_level == 3 ? "this piece to the hero's settings" : "every piece to the hero's settings";
        bool back = tool_footer(dl, desc, true);
        if (g_tf_hit == 2) {                           // the piece keys out of the hero's section, then one rebuild
            for (int pi = 0; pi < 6; pi++) {
                if (g_gear_level == 3 && pi != g_gear_piece) continue;
                for (int no = g_gear_level == 3 ? g_gear_no : 1; no <= (g_gear_level == 3 ? g_gear_no : 30); no++) for (int ki = 0; ki < (no > 1 ? 6 : 7); ki++) {
                    const char *k = ki < 6 ? keys[ki] : "pieces";
                    std::string kk = std::string(pieces[pi]) + (no > 1 ? "." + std::to_string(no) : "") + "." + k;
                    if (own(kk).empty()) continue;
                    WritePrivateProfileStringA(h.name.c_str(), kk.c_str(), nullptr, gp);
                    if (h.internal != h.name) WritePrivateProfileStringA(h.internal.c_str(), kk.c_str(), nullptr, gp);
                }
            }
            gear_cmd(h, "apply");
        }
        g_focus_frozen = false;
        if (back && !was_editing) g_gear_level--;
        ImGui::End();
        return;
    }
    const bool all = h.name == "all";                // two more rows: a bit tighter so it stays above the footer
    const float x = OX, w = OW, rh = all ? 50.0f : ORH, gap = all ? 8.0f : 16.0f;   // the game's layout; [all] a bit tighter
    float y = all ? 250.0f : OY;
    bool f, fa;
    std::string v;
    std::string en = gear_get(h, "enabled", &fa);
    bool on = en == "1";
    if (w_onoff_row(dl, x, y, w, "Switched on", &on, &f)) gear_cmd(h, on ? "on" : "off");
    if (f) desc = "On = this hero gets the gear and progression below. Off = fresh (the settings are kept).";
    y += rh;
    struct Row { const char *key, *cmd, *label, *help; std::vector<std::string> opts; };
    std::vector<Row> rows = {
        { "rarity", "rarity", "Rarity", "Gear rarity of every piece.", { "Basic", "Advanced", "Heroic", "Epic", "Legendary" } },
        { "level", "level", "Gear level", "Crafting level 0-5 (Legendary shows 25 + level; max = 30).", num_opts(0, 5, true) },
        { "overcraft", "overcraft", "Overcraft", "Extra steps on top (Legendary only, the diamonds).", num_opts(0, 4, true) },
        { "gearlevel", "gearlevel", "Level shown on each piece", "Legendary: the number on each piece (25-30).", num_opts(25, 30, false) },
        { "gearscore", "gearscore", "Gear score shown", "Legendary: the total under the hero's name (150-180).", num_opts(150, 180, false) },
        { "reputation", "rep", "Reputation", "Hero reputation (0-99).", num_opts(0, 99, true) },
        { "hero_level", "herolevel", "Hero level", "Level within that reputation (1-20).", num_opts(1, 20, true) },
    };
    for (auto &r : rows) {
        v = gear_get(h, r.key, &fa);
        std::string nv = w_choice_row(dl, x, y, w, r.label, v, fa, r.opts, &f);
        if (!nv.empty()) gear_cmd(h, std::string(r.cmd) + " " + nv);
        if (f) desc = r.help;
        y += rh;
    }
    v = gear_get(h, "perks", &fa);
    std::string nv;
    std::string pv = v + (fa && !v.empty() ? "   (all heroes)" : "");
    if (w_text_row(dl, x, y, w, "Perks", pv.c_str(), "-", &nv)) gear_cmd(h, "perks " + (nv.empty() ? std::string("auto") : nv));
    if (g_f->cur == g_f->n - 1) desc = "Perk rows to activate (1-7, top to bottom on the gear screen), e.g. 1,4,6 or 1:700,4:600. auto = the game's. Enter to change.";
    y += rh + gap;
    if (all) {                            // [all] only: currency and the dev pieces (gear.ini, next start)
        char gp[MAX_PATH];
        fhx_mod_file(gp, "save\\gear.ini");
        static const std::vector<std::string> cur_opts = { "0", "1000", "10000", "100000", "999999" };
        v = gear_get(h, "currency", &fa);
        std::string nc = w_choice_row(dl, x, y, w, "Currency (next start)", v.empty() ? "999999" : v, false, cur_opts, &f);   // unset = 999999 (GearGen)
        if (!nc.empty()) WritePrivateProfileStringA("all", "currency", nc.c_str(), gp);
        if (f) desc = "Steel, salvage and the other currencies you have (0 = off). Takes effect at the next start.";
        y += rh;
        bool dg = gear_get(h, "dev_gear", &fa) != "0";  // unset = on, like the DLL and OfflineTool
        if (w_onoff_row(dl, x, y, w, "Dev gear pieces (next start)", &dg, &f)) WritePrivateProfileStringA("all", "dev_gear", dg ? "1" : "0", gp);
        if (f) desc = "Also the dev 'Generate All Gear Locally' pieces: every look as a level 1 piece, all heroes. Next start.";
        y += rh + gap;
    }
    if (w_list_item(dl, x, y, 400, "Single pieces")) { g_gear_level = 2; g_gear_focus[2].cur = 0; }   // the actions side by side (left of the TIPS box)
    if (g_f->cur == g_f->n - 1) desc = "Helm, chest, arms and the weapon parts one by one: rarity, level, overcraft, look, perks.";
    if (w_list_item(dl, x + 410, y, 400, "Everything max")) gear_cmd(h, "max");
    if (g_f->cur == g_f->n - 1) desc = "Legendary, level and overcraft max, reputation and hero level max.";
    if (w_list_item(dl, x + 820, y, 435, "Back to fresh")) gear_cmd(h, "reset");
    if (g_f->cur == g_f->n - 1)                        // fh_gear all reset only switches [all] off, its values stay
        desc = all ? "Heroes without their own settings back to fresh (switched off). The values here are kept for later."
                   : "The hero back to a fresh start and their section removed from gear.ini.";
    focus_end();
    g_tf_reset_what = all ? "the all heroes defaults (switched off, the values kept)" : "this hero to a fresh start (its section removed)";
    bool back = tool_footer(dl, desc, true);
    if (g_tf_hit == 2) gear_cmd(h, "reset");          // the same as "Back to fresh"
    g_focus_frozen = false;
    if (back && !was_editing) g_gear_level = 0;
    ImGui::End();
}

#include "overlay_looks.inc"

static volatile LONG g_tool_top;                 // fh_overlay <page>: start at the page's top (applied while drawing)
static void draw_tool(void) {
    if (InterlockedExchange(&g_tool_top, 0)) {       // the page's first level, first row (the quest editor keeps its quest)
        g_tool_focus[g_tool_page].cur = 0;
        g_tool_scroll[g_tool_page].off = 0;
        g_edit_row = -1;
        if (g_tool_page == TOOL_MOVES) { g_mv_level = 0; g_mv_focus[0].cur = 0; g_mv_scroll[0].off = 0; }
        if (g_tool_page == TOOL_GEAR) { g_gear_level = 0; g_gear_focus[0].cur = 0; g_gear_scroll.off = 0; }
        if (g_tool_page == TOOL_ARCADE) g_ar_level = 0;
        if (g_tool_page == TOOL_LOOKS) { g_lk_level = 0; g_lk_focus[0].cur = 0; g_lk_scroll[0].off = 0; }
    }
    {   // a log line whenever the page or a page's level changes (where the keys took it)
        static int last[6] = { -1, -1, -1, -1, -1, -1 };
        int now[6] = { (int)g_tool_page, g_mv_level, g_gear_level, g_ar_level, g_edit_row, g_lk_level };
        if (memcmp(now, last, sizeof(now))) {
            char m[160];
            snprintf(m, sizeof(m), "~ tool: page %d, levels moves %d gear %d arcade %d looks %d, edit row %d", now[0], now[1], now[2], now[3], now[5], now[4]);
            fhx_log(m);
            memcpy(last, now, sizeof(now));
        }
    }
    switch (g_tool_page) {
    case TOOL_ARCADE: draw_tool_arcade(); break;
    case TOOL_MOVES: draw_tool_moves(); break;
    case TOOL_GEAR: draw_tool_gear(); break;
    case TOOL_LOOKS: draw_tool_looks(); break;
    case TOOL_MODS: draw_tool_mods(); break;
    default: draw_tool_settings(); break;
    }
}
// from the panel's list: the page as it was left (a new page starts at its top)
extern "C" void overlay_open_tool(int page) {
    if (page < 0 || page > TOOL_MODS) page = 0;
    if (g_tool_page != page) g_tool_focus[page].cur = 0;
    InterlockedExchange(&g_tool_page, page);
    overlay_set_mode(OV_TOOL);
}
// fh_overlay <page> (console, another thread): the page from its top
extern "C" void overlay_open_tool_top(int page) {
    if (page < 0 || page > TOOL_MODS) page = 0;
    InterlockedExchange(&g_tool_page, page);
    InterlockedExchange(&g_tool_top, 1);
    overlay_set_mode(OV_TOOL);
}
