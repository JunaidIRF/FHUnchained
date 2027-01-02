// overlay.cpp: Dear ImGui overlay for For Honor: Unchained (Direct3D 11).
//
// Hook: IDXGISwapChain::Present (vtable slot 8). The vtable is read from a
// throwaway swap chain and its Present entry swapped (no code patching); the
// game's swap chain is the same DXGI class, so it goes through it too. Every
// frame while the overlay is shown: take the current back buffer, draw ImGui
// into it, release it again (nothing is kept, so the game's ResizeBuffers on
// a resolution or fullscreen change is not blocked).
// Input: the game window's WndProc is subclassed; while the overlay is shown
// ImGui gets the mouse/keyboard messages and the game doesn't (the DirectInput
// reads are blanked on the C side, see fhx_overlay_blocks_input).
// Pictures, icons and fonts (the game's own "ITC Conduit for Ubisoft" Medium, Black and ExtraLt)
// are read from the player's install at start (game_assets.cpp); nothing is shipped or copied out.
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <dxgi1_6.h>
#include <d3dcompiler.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>
#include <string>
#include <vector>
#include <map>
#include "imgui/imgui.h"
#include "imgui/backends/imgui_impl_win32.h"
#include "imgui/backends/imgui_impl_dx11.h"
#include "fhu_api.h"

#ifndef IM_PI
#define IM_PI 3.14159265358979323846f
#endif

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

extern "C" {
void fhx_log(const char *msg);
void fhx_cmd(const char *cmd);
void fhx_mod_file(char *path, const char *name);
const char *fhx_player_name(void);
int fhx_can_change_mods(void);
int fhx_in_match(void);
int fhx_ornament_kind(uint64_t id);                  // ornaments.c: the number of this ornament in the list, -1 = none
int fhx_looks_hero(const char *internal);           // mixlooks.c: the hero's number there
int fhx_lan_fight(void);
int fhx_mouse_shared(void);
int fhx_mouse_exclusive(void);     // the game holds the mouse to itself (a fight)
int fhx_fighting(void);            // the player plays: no menu of the game (or one opening), no console
int fhx_scoreboard(void);          // the scoreboard is shown (Tab, the end of a match)
int fhx_console_open(void);        // the game's console is open (the HUD stays off it)
int fhx_icon_style(void);          // Options > Control Icon Display now: 0 Auto, 1 Xbox360, 2 PS4; -1 = not found
int fhx_movelog(int k, char *who, int wn, char *move, int mn, int *age_ms, int *local);   // move names (fhu_core.inc.c)
int fhx_movelog_mode(void);        // 0 off, 1 own moves, 2 everyone's
void fhx_ui_sound(int which);      // 0 = the menus' hover sound, 1 = their click sound, 2 = their back sound
}

static void ovlog(const char *fmt, ...) {
    char b[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    fhx_log(b);
}

// ---------------------------------------------------------------- state
enum { OV_HIDDEN = 0, OV_PANEL = 1, OV_MOD = 3, OV_TOOL = 4 };   // OV_TOOL = a page of the in-game tool (overlay_tool.inc)
enum { TOOL_SETTINGS = 0, TOOL_ARCADE = 1, TOOL_MOVES = 2, TOOL_GEAR = 3, TOOL_LOOKS = 4, TOOL_MODS = 5 };     // the in-game tool's pages   // OV_MOD = a screen added by a mod (2 was the old built-in cards)
static volatile LONG g_mode;            // what to show (set from the game's console thread)
static bool g_imgui_ready, g_init_failed;
static HWND g_hwnd;
static WNDPROC g_old_wndproc;
static ID3D11Device *g_dev;
static ID3D11DeviceContext *g_ctx;
typedef HRESULT(STDMETHODCALLTYPE *pfn_Present)(IDXGISwapChain *, UINT, UINT);
static pfn_Present o_Present;
static volatile LONG g_present_calls;
// ImGui is not thread-safe: the window thread (hk_WndProc) and the render thread (hk_Present)
// both use it, so each holds this lock while it does. Never held across o_Present.
static CRITICAL_SECTION g_imgui_lock;
static volatile LONG g_open_pending;    // the overlay was (re)opened: clear old notes on the render thread
static volatile LONG g_fresh_open;      // opened from closed: drop ImGui's queued input on the render thread

// fonts from the game
static std::vector<unsigned char> g_font_med, g_font_black, g_font_light;
static volatile LONG g_fonts_found, g_fonts_built;

// ---------------------------------------------------------------- modifier data (arcade builder list)
struct ModInfo { std::string id, title, category, desc; };
static std::vector<ModInfo> g_allmods;

static std::string json_str(const std::string &obj, const char *key) {
    std::string pat = std::string("\"") + key + "\":";
    size_t p = obj.find(pat);
    if (p == std::string::npos) return "";
    p += pat.size();
    while (p < obj.size() && obj[p] == ' ') p++;
    if (p >= obj.size()) return "";
    if (obj[p] != '"') {                 // true/false/number
        size_t e = obj.find_first_of(",}", p);
        return obj.substr(p, e == std::string::npos ? std::string::npos : e - p);
    }
    std::string out;                     // JSON string escapes, \uXXXX as UTF-8 (ImGui draws UTF-8)
    for (p++; p < obj.size() && obj[p] != '"'; p++) {
        if (obj[p] != '\\' || p + 1 >= obj.size()) { out += obj[p]; continue; }
        char e = obj[++p];
        if (e == 'n') out += '\n';
        else if (e == 't') out += '\t';
        else if (e == 'r' || e == 'b' || e == 'f') {}
        else if (e == 'u' && p + 4 < obj.size()) {
            unsigned cp = (unsigned)strtoul(obj.substr(p + 1, 4).c_str(), nullptr, 16);
            p += 4;
            if (cp < 0x80) out += (char)cp;
            else if (cp < 0x800) { out += (char)(0xC0 | (cp >> 6)); out += (char)(0x80 | (cp & 0x3F)); }
            else { out += (char)(0xE0 | (cp >> 12)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
        } else out += e;                 // \" \\ \/
    }
    return out;
}

static SRWLOCK g_allmods_lock = SRWLOCK_INIT;     // load_mods runs on the render or the main thread
static volatile LONG g_allmods_done;
static void load_mods(void) {
    if (g_allmods_done) return;
    AcquireSRWLockExclusive(&g_allmods_lock);
    if (!g_allmods_done) {
    char path[MAX_PATH];
    fhx_mod_file(path, "tools\\arcade_builder_data.js");
    FILE *f = fopen(path, "rb");
    if (!f) { InterlockedExchange(&g_allmods_done, 1); ReleaseSRWLockExclusive(&g_allmods_lock); return; }
    std::string s;
    char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) s.append(buf, n);
    fclose(f);
    size_t p = 0;
    while ((p = s.find("{\"id\":\"", p)) != std::string::npos) {
        size_t e = s.find('}', p);
        if (e == std::string::npos) break;
        std::string obj = s.substr(p, e - p + 1);
        p = e;
        if (obj.find("\"internal\":") == std::string::npos) continue;   // modifiers only
        if (json_str(obj, "internal") == "true") continue;
        ModInfo m;
        m.id = json_str(obj, "id");
        m.title = json_str(obj, "title");
        m.category = json_str(obj, "category");
        m.desc = json_str(obj, "desc");
        if (!m.id.empty() && !m.title.empty()) g_allmods.push_back(m);
    }
    ovlog("~ overlay: %d modifiers for cards", (int)g_allmods.size());
    }
    MemoryBarrier();
    InterlockedExchange(&g_allmods_done, 1);
    ReleaseSRWLockExclusive(&g_allmods_lock);
}
// the modifier list for the modding API (strings stay valid: the list is never changed after loading)
extern "C" int overlay_modifier_count(void) { load_mods(); return (int)g_allmods.size(); }
extern "C" int overlay_modifier_get(int i, fhu_modifier *out) {
    load_mods();
    if (i < 0 || i >= (int)g_allmods.size() || !out) return 0;
    const ModInfo &m = g_allmods[i];
    out->id = _strtoui64(m.id.c_str(), nullptr, 10);
    out->title = m.title.c_str(); out->category = m.category.c_str(); out->desc = m.desc.c_str();
    return 1;
}

// ---------------------------------------------------------------- look (the game's own menu pieces)
// Layout and states are the game's GenericLists / InGameMenu movies (stage 1920x1080, read with the
// UEF tree of gameassetpc_00_aa 8fa8e60f129325c1 and 8ca8089f33a11998):
//   list item  GenericLists_Item 639x68: Normal label alpha 0.6; Selected white fill alpha 0.1 +
//              InnerGlow (9-slice 64) + Selection stroke (9-slice 16) + label alpha 1.
//              Label BlackSmall_Menu 36 px at (26.8, 13.4).
//   option row GenericLists_Bold_OptionSelectItem 1255x48: band ListItemBG (9-slice 104.5/16/150.5/48)
//              tinted (0, 0.02, 0.04) alpha 0.3; divider 2 px at x 720 (tint 0.7); label
//              MedSmall_Menu 36 px at (25, 4) alpha 0.7 (Selected 1); value MedSmall_Hud 26 px at 755;
//              Selected adds InnerGlow + stroke.
//   page       MenuTitle LightBig_Menu 60 px (ExtraLt), list at (86, 306), widgets at (975, 306),
//              description MedSmall_Menu 28 px #FFFFE9 at (94, 937).
// The pictures come from the install at run time (game_assets.cpp); without them plain shapes are drawn.
ID3D11ShaderResourceView *ga_tex(int id, ID3D11Device *dev, int *w, int *h);
ID3D11ShaderResourceView *ga_icon(uint64_t mod_id, int level, ID3D11Device *dev);
extern "C" uint64_t fhx_feat_picture(uint64_t feat_id);    // featgive.c: a feat's picture (0 = not a feat)
ID3D11ShaderResourceView *ga_look(uint64_t id, ID3D11Device *dev, int *w, int *h, bool *none);
void ga_look_trim(void);
void ga_start(void);
void ga_release(void);
const std::vector<unsigned char> *ga_font(int i);
bool ga_loaded(void);
bool ga_rgba(int id, std::vector<uint8_t> &out, int *w, int *h);
#include "game_assets_table.h"

static ImU32 col(int r, int g, int b, float a = 1.0f) { return IM_COL32(r, g, b, (int)(a * 255.0f + 0.5f)); }
// The movies author text as #FFFFE9 but the game sets its menu titles, descriptions and legends
// to white at run time (seen in the menus), so white it is.
static const int TXT_R = 255, TXT_G = 255, TXT_B = 255;
static ImU32 txt(float a = 1.0f) { return col(TXT_R, TXT_G, TXT_B, a); }
static const ImU32 C_BUFF = IM_COL32(93, 233, 247, 255), C_DRAWBACK = IM_COL32(239, 12, 107, 255);   // icon colours

static void apply_style(void) {
    ImGuiStyle &s = ImGui::GetStyle();
    s.WindowRounding = 0; s.FrameRounding = 0; s.ChildRounding = 0; s.PopupRounding = 0; s.GrabRounding = 0;
    s.WindowBorderSize = 0; s.FrameBorderSize = 0; s.WindowPadding = ImVec2(0, 0);
    s.Colors[ImGuiCol_WindowBg] = ImVec4(0, 0, 0, 0);
    s.Colors[ImGuiCol_Text] = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
}

// stage (1920x1080) -> screen: uniform scale, centred, like the game's 16:9 menus
static float g_s = 1.0f, g_ox, g_oy;
static void stage_update_size(float w, float h) {
    float sx = w / 1920.0f, sy = h / 1080.0f;
    g_s = sx < sy ? sx : sy;
    if (g_s < 0.05f) g_s = 0.05f;
    g_ox = (w - 1920.0f * g_s) * 0.5f;
    g_oy = (h - 1080.0f * g_s) * 0.5f;
}
static void stage_update(void) { ImGuiIO &io = ImGui::GetIO(); stage_update_size(io.DisplaySize.x, io.DisplaySize.y); }
static ImVec2 P(float x, float y) { return ImVec2(g_ox + x * g_s, g_oy + y * g_s); }

static ImTextureID tex(int id, int *w = nullptr, int *h = nullptr) {
    return (ImTextureID)(uintptr_t)ga_tex(id, g_dev, w, h);
}

// The game stores its textures bottom row first (it flips them when drawing), so every v here
// runs 1 -> 0.
// a picture stretched over a..b (half-texel inset so the edge texels don't wrap)
static bool image(ImDrawList *dl, int id, ImVec2 a, ImVec2 b, ImU32 c, bool flip_x = false) {
    int tw = 0, th = 0;
    ImTextureID t = tex(id, &tw, &th);
    if (!t || tw <= 0 || th <= 0) return false;
    float hu = 0.5f / tw, hv = 0.5f / th;
    ImVec2 u0(flip_x ? 1 - hu : hu, 1 - hv), u1(flip_x ? hu : 1 - hu, hv);
    dl->AddImage(t, a, b, u0, u1, c);
    return true;
}

// 9-slice like Flash DefineScalingGrid: insets l/t/r/b in texture pixels keep their stage size
// (times the stage scale); when the box is smaller than the insets they shrink together
static bool nine(ImDrawList *dl, int id, ImVec2 a, ImVec2 b, float l, float t, float r, float bm, ImU32 c) {
    int tw = 0, th = 0;
    ImTextureID tx = tex(id, &tw, &th);
    if (!tx || tw <= 0 || th <= 0) return false;
    float W = b.x - a.x, H = b.y - a.y;
    if (W <= 0.5f || H <= 0.5f) return true;
    float L = l * g_s, R = r * g_s, T = t * g_s, B = bm * g_s;
    if (L + R > W) { float f = W / (L + R); L *= f; R *= f; }
    if (T + B > H) { float f = H / (T + B); T *= f; B *= f; }
    float xs[4] = { a.x, a.x + L, b.x - R, b.x }, ys[4] = { a.y, a.y + T, b.y - B, b.y };
    float hu = 0.5f / tw, hv = 0.5f / th;
    float us[4] = { hu, l / tw, 1 - r / tw, 1 - hu }, vs[4] = { 1 - hv, 1 - t / th, bm / th, hv };
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++)
            if (xs[i + 1] - xs[i] > 0.01f && ys[j + 1] - ys[j] > 0.01f)
                dl->AddImage(tx, ImVec2(xs[i], ys[j]), ImVec2(xs[i + 1], ys[j + 1]), ImVec2(us[i], vs[j]), ImVec2(us[i + 1], vs[j + 1]), c);
    return true;
}

// The game's inner glow pulses while an item is selected: its wrapper sprite (32 in list items,
// 109 in option rows) is a 30-frame loop at 30 fps fading the glow 1 -> 0 (frames 0-14) and back
// (15-29), starting fully lit when the item gets selected. slot: one per independent selection.
static float pulse(int slot, int key) {
    static int last[4] = { -1, -1, -1, -1 };
    static double t0[4];
    double now = ImGui::GetTime();
    if (last[slot] != key) { last[slot] = key; t0[slot] = now; }
    int f = (int)((now - t0[slot]) * 30.0) % 30;
    return f <= 14 ? 1.0f - f / 14.0f : (f - 14) / 15.0f;
}

// the game's focus look: InnerGlow (pulsing, alpha glow) + white Selection stroke
static void focus(ImDrawList *dl, ImVec2 a, ImVec2 b, float glow = 1.0f) {
    nine(dl, GA_GLOW, a, b, 64, 64, 64, 64, col(255, 255, 255, glow));
    if (!nine(dl, GA_STROKE, a, b, 16, 16, 16, 16, IM_COL32_WHITE))
        dl->AddRect(a, b, IM_COL32_WHITE, 0, 0, 2.0f * g_s);
}

// ---------------------------------------------------------------- fonts
static float g_font_s;      // stage scale the fonts were built for
static ImFont *F_TITLE, *F_LIST, *F_LISTHL, *F_FOOT, *F_LABEL, *F_VALUE, *F_DESC, *F_CARD, *F_CAT, *F_CDESC, *F_HEAD, *F_HUDBIG;

// The game's text sizes are em sizes (Flash); ImGui sizes a font by its hhea ascent - descent
// (stb_truetype ScaleForPixelHeight), which for Conduit is about 1.4 em, so convert.
static float em_to_imgui(const std::vector<unsigned char> &f, float em) {
    const unsigned char *d = f.data();
    size_t n = f.size();
    if (n < 12) return em;
    unsigned nt = (d[4] << 8) | d[5];
    int upem = 0, asc = 0, desc = 0;
    for (unsigned t = 0; t < nt && 12 + 16 * (t + 1) <= n; t++) {
        const unsigned char *r = d + 12 + 16 * t;
        uint32_t off = (r[8] << 24) | (r[9] << 16) | (r[10] << 8) | r[11];
        if (!memcmp(r, "head", 4) && off + 20 <= n) upem = (d[off + 18] << 8) | d[off + 19];
        if (!memcmp(r, "hhea", 4) && off + 8 <= n) {
            asc = (int16_t)((d[off + 4] << 8) | d[off + 5]);
            desc = (int16_t)((d[off + 6] << 8) | d[off + 7]);
        }
    }
    if (upem < 16 || asc - desc <= 0) return em;
    float k = (float)(asc - desc) / (float)upem;
    if (k < 0.8f || k > 2.0f) return em;
    return em * k;
}

static void build_fonts(float s) {
    ImGuiIO &io = ImGui::GetIO();
    io.Fonts->Clear();
    if (s < 0.3f) s = 1.0f;
    if (s > 2.2f) s = 2.2f;
    g_font_s = s;
    ImFontConfig cfg;
    cfg.FontDataOwnedByAtlas = false;       // our copy stays alive
    if (!g_font_med.empty()) {
        auto add = [&](std::vector<unsigned char> &f, float px) {
            std::vector<unsigned char> &use = f.empty() ? g_font_med : f;
            return io.Fonts->AddFontFromMemoryTTF(use.data(), (int)use.size(), em_to_imgui(use, px) * s, &cfg);
        };
        F_TITLE = add(g_font_light, 60);
        F_LIST = add(g_font_med, 36);     // the game draws its list rows lighter than Conduit Black
        F_LISTHL = add(g_font_med, 36 * 1.16f);   // selected label: same text scaled 1.16 (sprite 129)
        F_FOOT = add(g_font_med, 24);             // footer description and legend labels (matched to the main menu)
        F_LABEL = add(g_font_med, 36);
        F_VALUE = add(g_font_med, 26);
        F_DESC = add(g_font_med, 28);
        F_CARD = add(g_font_med, 26);
        F_CAT = add(g_font_med, 20);
        F_CDESC = add(g_font_med, 21);
        F_HEAD = add(g_font_med, 48);              // GenericLists_Header (section headings)
        F_HUDBIG = add(g_font_light, 42);          // MissionObjectiveWidget's ObjectiveCategory (LightBig_Hud)
    } else {
        ImFontConfig d;
        d.SizePixels = 18.0f * s;
        F_TITLE = F_LIST = F_LISTHL = F_FOOT = F_LABEL = F_VALUE = F_DESC = F_CARD = F_CAT = F_CDESC = F_HEAD = F_HUDBIG = io.Fonts->AddFontDefault(&d);
    }
}

#ifdef OV_PREVIEW
static void wide_text(const char *where, const char *t, float have, float need) { if (getenv("OV_WIDE") && need > have + 0.5f) printf("WIDE %s: %.0f of %.0f: %s\n", where, need / g_s, have / g_s, t); }      // ov_preview: OV_WIDE=1 names what doesn't fit
#else
#define wide_text(where, t, have, need) ((void)0)
#endif
static void text(ImDrawList *dl, ImFont *f, ImVec2 p, ImU32 c, const char *t, float wrap = 0.0f) {
    wide_text("text", t, (dl->GetClipRectMax().x < P(1920, 0).x ? dl->GetClipRectMax().x : P(1920, 0).x) - p.x, f->CalcTextSizeA(f->FontSize, FLT_MAX, wrap, t).x);
    dl->AddText(f, f->FontSize, p, c, t, nullptr, wrap);
}
static ImVec2 measure(ImFont *f, const char *t, float wrap = 0.0f) {
    return f->CalcTextSizeA(f->FontSize, FLT_MAX, wrap, t);
}
// text cut to fit max_w stage pixels, with "..." when cut
static std::string fit_text(ImFont *f, const char *t, float max_w) {
    std::string s = t;
    if (measure(f, s.c_str()).x <= max_w * g_s) return s;
    while (!s.empty() && measure(f, (s + "...").c_str()).x > max_w * g_s) s.pop_back();
    while (!s.empty() && s.back() == ' ') s.pop_back();
    return s + "...";
}
// one line that stays within max_w stage pixels: smaller letters when it is longer (down to 0.7 of the size), then "..."
static void text_in(ImDrawList *dl, ImFont *f, float x, float y, float max_w, ImU32 c, const char *t) {
    float w = measure(f, t).x, r = w > max_w * g_s ? max_w * g_s / w : 1.0f;
    wide_text("row", t, max_w * g_s, w);
    if (r < 0.7f) r = 0.7f;
    std::string s = fit_text(f, t, max_w / r);
    dl->AddText(f, f->FontSize * r, ImVec2(P(x, y).x, P(x, y).y + f->FontSize * (1 - r) * 0.5f), c, s.c_str());
}
// centred lines (ImGui wraps left-aligned, so wrap by hand and centre each line)
static float text_centered(ImDrawList *dl, ImFont *f, float cx, float y, float wrap, ImU32 c, const char *t, int max_lines = 99) {
    const char *s = t, *end = t + strlen(t);
    int lines = 0;
    while (s < end && lines < max_lines) {
        const char *e = f->CalcWordWrapPositionA(1.0f, s, end, wrap);
        if (e == s) e = s + 1;
        std::string line(s, e);
        while (!line.empty() && line.back() == ' ') line.pop_back();
        ImVec2 sz = measure(f, line.c_str());
        dl->AddText(f, f->FontSize, ImVec2(cx - sz.x * 0.5f, y), c, line.c_str());
        y += f->FontSize * 1.08f;
        s = e;
        while (s < end && (*s == ' ' || *s == '\n')) s++;
        lines++;
    }
    return y;
}

// ---------------------------------------------------------------- basics
static HWND g_hwnd_any;      // the game window, for close_overlay's wake-up (set when ImGui starts)
// Closing from any thread: the window thread gives back the cursor count (ShowCursor) on its next
// message, so send it one now.
static void close_overlay(void) {
    InterlockedExchange(&g_mode, OV_HIDDEN);
    if (g_hwnd_any) PostMessageW(g_hwnd_any, WM_NULL, 0, 0);
}

static std::string upper(const char *s) {
    std::string u(s);
    for (auto &ch : u) ch = (char)toupper((unsigned char)ch);
    return u;
}

static bool hit(const char *id, ImVec2 a, ImVec2 b, bool *hovered) {
    ImGui::SetCursorScreenPos(a);
    float w = b.x - a.x, h = b.y - a.y;
    bool c = ImGui::InvisibleButton(id, ImVec2(w >= 1 ? w : 1, h >= 1 ? h : 1));
    *hovered = ImGui::IsItemHovered();
    return c;
}

// ---------------------------------------------------------------- widgets
// Screens are built from these, like the game's menus: one focus per screen, items take part in
// it in drawing order; arrow keys move it (up/down, or left/right for a row of cards), the mouse
// sets it by hovering, Enter or a click activates the focused item. Hover and click sounds are
// played here, so every screen sounds like the game.
struct Focus { int cur = 0, n = 0; bool horizontal = false; };
static Focus *g_f;                  // the screen's focus while it is drawn
static bool g_enter;                // Enter pressed this frame
static bool g_clip_on;              // inside a scroll area: only its visible part reacts to the mouse
static ImVec2 g_clip_a, g_clip_b;

static void focus_begin(Focus &f, bool horizontal) {
    g_f = &f;
    f.horizontal = horizontal;
    f.n = 0;
    g_enter = ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false);
}
// one focusable item; true = it has the focus. Like the game's menus the mouse takes the focus
// only when it moves (or clicks), so arrow keys work while the pointer rests on another item.
static bool focus_take(bool hovered, bool clicked = false) {
    int i = g_f->n++;
    ImVec2 md = ImGui::GetIO().MouseDelta;
    bool moved = md.x != 0.0f || md.y != 0.0f;
    if (((hovered && moved) || clicked) && g_f->cur != i) { g_f->cur = i; if (!clicked) fhx_ui_sound(0); }
    return g_f->cur == i;
}
static bool g_focus_frozen;         // a text box has the keys: arrows don't move the focus
static void focus_end(void) {
    Focus &f = *g_f;
    if (f.n <= 0) return;
    if (g_focus_frozen) { if (f.cur >= f.n) f.cur = f.n - 1; return; }
    if (f.cur >= f.n) f.cur = f.n - 1;
    ImGuiKey prev = f.horizontal ? ImGuiKey_LeftArrow : ImGuiKey_UpArrow, next = f.horizontal ? ImGuiKey_RightArrow : ImGuiKey_DownArrow;
    if (ImGui::IsKeyPressed(prev, true)) { f.cur = (f.cur + f.n - 1) % f.n; fhx_ui_sound(0); }
    if (ImGui::IsKeyPressed(next, true)) { f.cur = (f.cur + 1) % f.n; fhx_ui_sound(0); }
}

// mouse area for an item (respects the scroll area it is in)
static bool hit_area(const char *id, ImVec2 a, ImVec2 b, bool *hovered) {
    bool c = hit(id, a, b, hovered);
    if (g_clip_on && !ImGui::IsMouseHoveringRect(g_clip_a, g_clip_b, false)) { *hovered = false; c = false; }
    return c;
}

// GenericLists_Item (a main list row), x, y, w in stage pixels. Returns true when activated.
// GenericLists_Item is 639 wide in the movie; the game's menu pages set about 420 at run time.
static float list_width(const char *const *labels, int n) {
    float w = 420;
    for (int i = 0; i < n; i++) {
        std::string u = upper(labels[i]);
        float need = measure(F_LISTHL, u.c_str()).x / g_s + 2 * 26.8f + 10;
        if (need > w) w = need;
    }
    return w;
}
static bool w_list_item(ImDrawList *dl, float x, float y, float w, const char *label) {
    ImVec2 a = P(x, y), b = P(x + w, y + 68);
    char id[24];
    snprintf(id, sizeof(id), "##li%d", g_f->n);
    bool hov;
    bool clicked = hit_area(id, a, b, &hov);
    bool sel = focus_take(hov, clicked);
    if (sel) {
        dl->AddRectFilled(a, b, col(255, 255, 255, 0.1f));
        focus(dl, a, b, pulse(0, g_f->n));
    }
    // Normal: Title text at (26.8, 13.4) alpha 0.6; Selected: the highlight copy, 1.16x, at (26.8, 9.5)
    std::string u = upper(label);
    if (sel) text_in(dl, F_LISTHL, x + 26.8f, y + 9.5f, w - 2 * 26.8f, IM_COL32_WHITE, u.c_str());
    else text_in(dl, F_LIST, x + 26.8f, y + 13.4f, w - 2 * 26.8f, col(255, 255, 255, 0.6f), u.c_str());
    bool act = clicked || (sel && g_enter);
    if (act) fhx_ui_sound(1);
    return act;
}

// The option rows of the game's Options pages (GenericLists_Bold_Option*Item, 1255 x 48, matched to the
// Display page at 1280x720): band, divider 2 px at 720, label 36 px (the page sets it 39 in; the movie
// says 27), value 26 px at 755. The focused row's glow and frame stay lit (only a select row's current
// choice box blinks). Below a select row's value: one box per choice (the game's code adds them):
// from 763.5, 42 wide and 45.66 apart (closer when more would not fit in 456), 7.5 high, 36 below the row's top; the current one white, the
// others white at 0.3; on the focused row the current one blinks 0.3 <-> 1 (the glow's 1 s loop).
static const float OPT_LABEL_X = 39.0f;
static void opt_row_base(ImDrawList *dl, ImVec2 a, ImVec2 b, bool sel) {
    if (!nine(dl, GA_BAND, a, b, 104.5f, 16, 105.5f, 16, col(0, 5, 10, 0.3f)))
        dl->AddRectFilled(a, b, col(0, 5, 10, 0.3f));
    if (sel) focus(dl, a, b, 1.0f);
}
static void opt_label(ImDrawList *dl, float x, float y, float dx, const char *label, bool sel) {
    dl->AddRectFilled(P(dx, y + 9.8f), P(dx + 2, y + 39.9f), col(178, 181, 178));
    text_in(dl, F_LABEL, x + OPT_LABEL_X, y + 4, dx - 12 - x - OPT_LABEL_X, col(255, 255, 255, sel ? 1.0f : 0.7f), label);
}
// arrow clicks: the row's own button takes the mouse, so the arrows are tested by hand (their rects)
static int arrow_click(ImVec2 la, ImVec2 lb, ImVec2 ra, ImVec2 rb) {
    if (!ImGui::IsMouseClicked(0)) return 0;
    if (ImGui::IsMouseHoveringRect(la, lb, false)) return -1;
    if (ImGui::IsMouseHoveringRect(ra, rb, false)) return +1;
    return 0;
}
// a choice box clicked (index) in the last w_option, or -1; the return value is then the step to it
static int g_opt_pick = -1;
// GenericLists_Bold_OptionSelectItem, w stage pixels wide (1255 in the movie), divider at split.
// arrows: shows the game's value arrows when focused; returns -1 / +1 when one is clicked or the
// left / right key is pressed while focused, else 0. *focused (optional) = has the focus.
// seg_n >= 2: the choice boxes under the value (seg_i = the current one); the value then sits higher, like the
// game's. Like the game: the mouse over a box shows that choice's text (seg_labels) and blinks that box, a click
// picks it (the return value = the step from seg_i to it, g_opt_pick = its index).
static int w_option(ImDrawList *dl, float x, float y, float w, const char *label, const char *value, bool arrows,
                    float split = 720.0f / 1255.0f, bool *focused = nullptr, int seg_n = 0, int seg_i = -1,
                    const std::vector<std::string> *seg_labels = nullptr) {
    g_opt_pick = -1;
    ImVec2 a = P(x, y), b = P(x + w, y + 48);
    char id[24];
    snprintf(id, sizeof(id), "##op%d", g_f->n);
    bool hov;
    bool clicked = hit_area(id, a, b, &hov);
    bool sel = focus_take(hov, clicked);
    if (focused) *focused = sel;
    opt_row_base(dl, a, b, sel);
    float dx = x + w * split;
    opt_label(dl, x, y, dx, label, sel);
    float vx0 = dx + 41.5f, vx1 = x + w - (arrows ? 34 : 8);   // the glyphs start at 763.5 (dx + 43.5) like the game's
    int step = 0, hv = -1;
    if (seg_n >= 2) {
        // the game's boxes: 45.66 apart (42 wide, 3.5 gap), closer only when they would not fit in 456 (Display
        // Mode's 3 take 137, Aspect Ratio's 10 the whole 456, Resolution's 15 are 30.4 apart)
        float sx = dx + 43.5f, span = vx1 - 4 - sx < 456 ? vx1 - 4 - sx : 456, st = span / seg_n, gap = 3.5f;
        if (st > 45.66f) st = 45.66f;
        if (st - gap < 2) gap = st * 0.3f;
        for (int i = 0; i < seg_n; i++)            // the mouse over a box (its column, the lower half of the row)
            if (hov && ImGui::IsMouseHoveringRect(P(sx + i * st, y + 28), P(sx + (i + 1) * st, y + 48), false)) hv = i;
        float blink = 1.0f;                                         // one blink timer: only this row's box blinks
        if (hv >= 0 || sel) blink = 0.3f + 0.7f * pulse(1, (g_f->n << 8) | (hv + 1));
        for (int i = 0; i < seg_n; i++) {
            float bx = sx + i * st, al = i == seg_i ? 1.0f : 0.3f;
            if (i == hv) al = blink;                                    // the box under the mouse blinks
            else if (i == seg_i && sel && hv < 0) al = blink;          // else the current one, on the focused row
            dl->AddRectFilled(P(bx, y + 36), P(bx + st - gap, y + 43.5f), col(255, 255, 255, al));
        }
        if (hv >= 0 && clicked && hv != seg_i) { g_opt_pick = hv; step = seg_i >= 0 ? hv - seg_i : hv + 1; fhx_ui_sound(1); }
    }
    const char *shown = hv >= 0 && seg_labels && hv < (int)seg_labels->size() ? (*seg_labels)[hv].c_str() : value;
    if (shown && shown[0]) {
#ifdef OV_PREVIEW
        if (seg_labels) for (auto &s : *seg_labels) wide_text("choice", s.c_str(), (vx1 - vx0) * g_s, measure(F_VALUE, s.c_str()).x);
#endif
        text_in(dl, F_VALUE, vx0, y + (seg_n >= 2 ? 6.0f : (48 - 26) * 0.5f), vx1 - vx0, IM_COL32_WHITE, shown);   // values are white in the game
    }
    if (arrows && sel) {        // ValueArrowLeft/Right: (724.7,-6.6)-(755.4,54.8) and the mirror at the row's end
        ImVec2 la = P(dx + 4.7f, y - 6.6f), lb = P(dx + 35.4f, y + 54.8f), ra = P(x + w - 31.3f, y - 6.6f), rb = P(x + w - 0.6f, y + 54.8f);
        image(dl, GA_ARROW, la, lb, IM_COL32_WHITE);
        image(dl, GA_ARROW, ra, rb, IM_COL32_WHITE, true);
        if (!step) step = arrow_click(la, lb, ra, rb);
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, true)) step = -1;
        if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, true)) step = +1;
        if (step && g_opt_pick < 0) fhx_ui_sound(0);
    }
    return step;
}

// GenericLists_Bold_OptionToggleItem: the row with the game's toggle box as its value: ToggleOff =
// UI_Menu_WidgetList_Off (32x32) at 0.6, ToggleOn = the top 64x44 of UI_Menu_WidgetList_On (64x64). The movie
// puts them at (754, 9.1) / (738.1, 3.1); the Display page shows the box 763.5-796.5 at 9.6 below the row's top
// (off) and the box with its tick 36 x 36 at 6.9 (on). Both pictures have the same 33 px box: the on picture is
// drawn whole at 1:1 (its box 16.5-49.5 x 16.5-49 in it, the tick above) and the off picture over that same box,
// so the box keeps its size when it flips. Enter, a click or left / right flips it.
static bool w_toggle(ImDrawList *dl, float x, float y, float w, const char *label, bool *on, bool *focused = nullptr) {
    ImVec2 a = P(x, y), b = P(x + w, y + 48);
    char id[24];
    snprintf(id, sizeof(id), "##tg%d", g_f->n);
    bool hov;
    bool clicked = hit_area(id, a, b, &hov);
    bool sel = focus_take(hov, clicked);
    if (focused) *focused = sel;
    opt_row_base(dl, a, b, sel);
    float dx = x + w * (720.0f / 1255.0f);              // the divider (x + 720 on the game's 1255 row)
    opt_label(dl, x, y, dx, label, sel);
    if (*on) {
        if (!image(dl, GA_TOGGLE_ON, P(dx + 27.0f, y - 6.25f), P(dx + 91.0f, y + 57.75f), IM_COL32_WHITE))
            dl->AddRect(P(dx + 43.5f, y + 10.25f), P(dx + 76.5f, y + 43.25f), IM_COL32_WHITE, 0, 0, 4.5f * g_s);
    } else if (!image(dl, GA_TOGGLE_OFF, P(dx + 43.5f, y + 10.25f), P(dx + 76.5f, y + 43.25f), col(255, 255, 255, 0.6f)))
        dl->AddRect(P(dx + 43.5f, y + 10.25f), P(dx + 76.5f, y + 43.25f), col(255, 255, 255, 0.6f), 0, 0, 4.5f * g_s);
    bool flip = clicked || (sel && (g_enter || ImGui::IsKeyPressed(ImGuiKey_LeftArrow, true) || ImGui::IsKeyPressed(ImGuiKey_RightArrow, true)));
    if (flip) { *on = !*on; fhx_ui_sound(1); }
    return flip;
}
// GenericLists_Bold_OptionSliderItem: the value as a number (36 px at 757) and the bar: 380 x 24 at 13 below
// the top (SliderBarBackground (0, 0.02, 0.04) at 0.6, the white ProgressBar over it; the Display page puts
// it at 820, the movie says 835), arrows at 670 and the row's end when focused. frac 0-1. Returns -1 / +1.
static int w_slider(ImDrawList *dl, float x, float y, float w, const char *label, const char *value, float frac, bool *focused = nullptr) {
    ImVec2 a = P(x, y), b = P(x + w, y + 48);
    char id[24];
    snprintf(id, sizeof(id), "##sl%d", g_f->n);
    bool hov;
    bool clicked = hit_area(id, a, b, &hov);
    bool sel = focus_take(hov, clicked);
    if (focused) *focused = sel;
    opt_row_base(dl, a, b, sel);
    float dx = x + w * (720.0f / 1255.0f);              // the divider (x + 720 on the game's 1255 row)
    opt_label(dl, x, y, dx, label, sel);
    text_in(dl, F_LABEL, dx + 37, y + 3, 60, IM_COL32_WHITE, value);       // a number fits before the bar; white, like the game's
    if (frac < 0) frac = 0;
    if (frac > 1) frac = 1;
    float bx = dx + 100, bw = x + w - 55 - bx < 380 ? x + w - 55 - bx : 380;   // 380 on the game's row
    dl->AddRectFilled(P(bx, y + 13), P(bx + bw, y + 37), col(0, 5, 10, 0.6f));
    if (frac > 0) dl->AddRectFilled(P(bx, y + 13), P(bx + bw * frac, y + 37), IM_COL32_WHITE);
    int step = 0;
    if (sel) {                // NavigationArrow at (670, 5.7) and (1249.1, 5.7) mirrored, like the select row's
        ImVec2 la = P(dx - 55.3f, y - 5.0f), lb = P(dx - 24.6f, y + 56.4f), ra = P(x + w - 31.3f, y - 5.0f), rb = P(x + w - 0.6f, y + 56.4f);
        image(dl, GA_ARROW, la, lb, IM_COL32_WHITE);
        image(dl, GA_ARROW, ra, rb, IM_COL32_WHITE, true);
        step = arrow_click(la, lb, ra, rb);
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, true)) step = -1;
        if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, true)) step = +1;
        if (step) fhx_ui_sound(0);
    }
    return step;
}
// The Options pages' title: the gold marker (#CBBB8E): a 3 px line x 94.5-97.5 from y 154.5 to 208.5, fading out to
// both ends, with a small triangle pointing right from its middle (to x 103, y 173.5-189.5); the title at 133.
static void page_title(ImDrawList *dl, const char *t) {
    ImU32 g1 = IM_COL32(203, 187, 142, 255), g0 = IM_COL32(203, 187, 142, 0);
    dl->AddRectFilledMultiColor(P(94.5f, 154.5f), P(97.5f, 181.5f), g0, g0, g1, g1);
    dl->AddRectFilledMultiColor(P(94.5f, 181.5f), P(97.5f, 208.5f), g1, g1, g0, g0);
    dl->AddTriangleFilled(P(97.5f, 173.5f), P(103.0f, 181.5f), P(97.5f, 189.5f), g1);
    std::string u = upper(t);
    text(dl, F_TITLE, P(133, 150), txt(), u.c_str());
}
// lines wrapped to wrap stage pixels, pitch apart (stage pixels); returns the y after the last
static float text_lines(ImDrawList *dl, ImFont *f, float x, float y, float wrap, float pitch, ImU32 c, const char *t) {
    const char *s = t, *end = t + strlen(t);
    while (s < end) {
        const char *nl = strchr(s, '\n');
        const char *pe = nl ? nl : end;
        const char *e = f->CalcWordWrapPositionA(1.0f, s, pe, wrap * g_s);
        if (e == s) e = s + 1;
        std::string line(s, e);
        while (!line.empty() && line.back() == ' ') line.pop_back();
        dl->AddText(f, f->FontSize, P(x, y), c, line.c_str());
        y += pitch;
        s = e;
        while (s < pe && *s == ' ') s++;
        if (s == pe && nl) { s = pe + 1; y += pitch * 0.5f; }
    }
    return y;
}
// The Options pages' TIPS box (right of the list, x 1359-1822.5, y 292.5-817.5): black fading from 1 to 0.45
// down the box, a circled i and TIPS (36 px, #FFFFE9), the text below (28 px, white at 0.6, 31 apart).
static void tips_box(ImDrawList *dl, const char *body) {
    dl->AddRectFilledMultiColor(P(1359, 292.5f), P(1822.5f, 817.5f), col(0, 0, 0, 1.0f), col(0, 0, 0, 1.0f), col(0, 0, 0, 0.45f), col(0, 0, 0, 0.45f));
    ImU32 ti = IM_COL32(255, 255, 233, 255);
    dl->AddCircle(P(1384.5f, 320), 10.5f * g_s, ti, 20, 2.0f * g_s);
    dl->AddRectFilled(P(1383.5f, 317.5f), P(1386, 326), ti);
    dl->AddRectFilled(P(1383.5f, 313), P(1386, 315.5f), ti);
    text(dl, F_LABEL, P(1403.5f, 302.5f), ti, "TIPS");
    float e = body && body[0] ? text_lines(dl, F_DESC, 1376.5f, 345.5f, 428, 30.75f, col(255, 255, 255, 0.6f), body) : 0;
    wide_text("tips (height)", body, 817.5f * g_s, e * g_s); (void)e;
}

// ---------------------------------------------------------------- text entry in an option row
// The row shows its value; Enter or a click turns the value into an edit box (game font, no frame),
// Enter saves, Esc cancels. Only one row edits at a time.
static int g_edit_row = -1;          // focus index of the row being edited
static char g_edit_buf[512];
static bool g_edit_started;
// returns true when a new value was entered (in *out)
static bool w_text_row(ImDrawList *dl, float x, float y, float w, const char *label, const char *value,
                       const char *empty_text, std::string *out, float split = 720.0f / 1255.0f) {
    int idx = g_f->n;
    bool editing = g_edit_row == idx;
    bool focused;
    const char *shown = editing ? "" : (value && value[0] ? value : empty_text);
    w_option(dl, x, y, w, label, shown, false, split, &focused);
    bool done = false;
    if (!editing && focused && (g_enter || (ImGui::IsMouseClicked(0) && ImGui::IsMouseHoveringRect(P(x, y), P(x + w, y + 48))))) {
        g_edit_row = idx;
        snprintf(g_edit_buf, sizeof(g_edit_buf), "%s", value ? value : "");
        g_edit_started = true;
        fhx_ui_sound(1);
        char m[160];
        snprintf(m, sizeof(m), "~ tool: edit box: %s (row %d)", label, idx);
        fhx_log(m);
        return false;
    }
    if (editing) {
        float vx = x + w * split + 35;
        ImGui::SetCursorScreenPos(P(vx, y + 9));
        ImGui::PushFont(F_VALUE);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32_WHITE);
        ImGui::SetNextItemWidth((x + w - 20 - vx) * g_s);
        if (g_edit_started) { ImGui::SetKeyboardFocusHere(); g_edit_started = false; }
        bool enter = ImGui::InputText("##edit", g_edit_buf, sizeof(g_edit_buf), ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::PopStyleColor(2);
        ImGui::PopFont();
        dl->AddRectFilled(P(vx, y + 40), P(x + w - 20, y + 42), col(255, 255, 255, 0.7f));   // the edit line
        if (enter) { *out = g_edit_buf; done = true; g_edit_row = -1; fhx_ui_sound(1); fhx_log("~ tool: edit box: entered"); }
        else if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) { g_edit_row = -1; fhx_log("~ tool: edit box: cancelled"); }
    }
    return done;
}

// a section heading above a group of rows: the game's GenericLists_Header (48 px, white, 17 in)
static void tool_heading(ImDrawList *dl, float x, float y, const char *t) {
    text(dl, F_HEAD, P(x + 17, y), txt(), t);
}

// A scrolling list of equal rows inside (x, y, w, h). Call scroll_begin, draw rows at the y it
// gives for each index (only first..last are visible), then scroll_end. The mouse wheel scrolls,
// the focused row (if in this list) is kept in view, a thin bar shows the position.
struct Scroll { float off = 0; };
struct ScrollView { float x, y, w, h, rh; int count, first, last; Scroll *s; ImDrawList *dl; };
static ScrollView scroll_begin(ImDrawList *dl, Scroll &s, float x, float y, float w, float h, float rh, int count, int focus_row) {
    ScrollView v = { x, y, w, h, rh, count, 0, -1, &s, dl };
    float total = count * rh, maxoff = total > h ? total - h : 0;
    ImVec2 a = P(x, y), b = P(x + w, y + h);
    if (ImGui::IsMouseHoveringRect(a, b, false) && ImGui::GetIO().MouseWheel != 0)
        s.off -= ImGui::GetIO().MouseWheel * rh;
    if (focus_row >= 0 && focus_row < count) {
        if (focus_row * rh < s.off) s.off = focus_row * rh;
        if ((focus_row + 1) * rh > s.off + h) s.off = (focus_row + 1) * rh - h;
    }
    if (s.off > maxoff) s.off = maxoff;
    if (s.off < 0) s.off = 0;
    v.first = (int)(s.off / rh);
    v.last = (int)((s.off + h) / rh);
    if (v.last >= count) v.last = count - 1;
    dl->PushClipRect(a, P(x + w + 2, y + h), true);
    g_clip_on = true; g_clip_a = a; g_clip_b = b;
    return v;
}
static float scroll_row_y(const ScrollView &v, int i) { return v.y + i * v.rh - v.s->off; }
static void scroll_end(const ScrollView &v) {
    v.dl->PopClipRect();
    g_clip_on = false;
    float total = v.count * v.rh;
    if (total > v.h) {          // the game's GenericLists_GenericScrollBar: 14 wide, track grey 0.1 at 0.8, thumb grey 0.7
        float bx = v.x + v.w + 6, th = v.h * v.h / total, ty = v.y + (v.h - th) * (v.s->off / (total - v.h));
        v.dl->AddRectFilled(P(bx, v.y), P(bx + 14, v.y + v.h), col(26, 26, 26, 0.8f));
        v.dl->AddRectFilled(P(bx, ty), P(bx + 14, ty + th), col(179, 179, 179));
    }
}

// The page footer like the game's menus (LegendWidget / MainMenu_Legend_Item movies, matched to the
// main menu and DEV CHEATS pages at 1280x720): the description above, and each group of legend
// items on its own strip (ui_menu_legend_bg: black with a thin white line top and bottom, fading
// out away from the screen edge; ScalableBG alpha 0.8), 60 high from y 970.25, covering just its
// group (see footer()). Items: the key picture (MainMenu_Legend_Item ButtonImage, 48) and its label
// (24 px, matched to the main menu's legend) 3 apart, items 30 apart; left group from the screen's left edge
// (81), right group ending at its right edge (37).
struct Legend { int key; const char *fallback; const char *label; };
// The legend strip as the game shows it: the 60-row texture is drawn about 40 pixels high at
// 1280x720 and the game's filtering averages rows, so its 1-row white lines come out thin and
// faint (measured: about a third as bright as the texture). ImGui samples without mip levels, so we
// shrink the texture ourselves to the exact pixel height (area average of premultiplied colour,
// cached per height) and draw it 1:1 on whole pixels.
static ID3D11ShaderResourceView *g_strip_srv;
static int g_strip_h = -1;
static void strip_release(void) { if (g_strip_srv) g_strip_srv->Release(); g_strip_srv = nullptr; g_strip_h = -1; }
static ID3D11ShaderResourceView *strip_tex(int hpx) {
    if (hpx < 2 || !g_dev) return nullptr;
    if (g_strip_h == hpx) return g_strip_srv;
    if (g_strip_srv) { g_strip_srv->Release(); g_strip_srv = nullptr; }
    std::vector<uint8_t> src;
    int w = 0, h = 0;
    if (!ga_rgba(GA_LEGEND_BG, src, &w, &h)) return nullptr;     // not loaded yet: tried again next frame
    g_strip_h = hpx;                                            // made for this height (or failed): don't redo
    std::vector<uint8_t> dst((size_t)w * hpx * 4);
    float scale = (float)h / (float)hpx;
    for (int r = 0; r < hpx; r++) {
        float s0 = r * scale, s1 = (r + 1) * scale;
        for (int x = 0; x < w; x++) {
            float acc[4] = { 0, 0, 0, 0 }, wt = 0;
            for (int sy = (int)s0; sy < h && sy < s1; sy++) {
                float a = (sy + 1 < s1 ? sy + 1 : s1) - (sy > s0 ? sy : s0);   // overlap of source row sy
                if (a <= 0) continue;
                const uint8_t *p = &src[((size_t)sy * w + x) * 4];
                float al = p[3] / 255.0f;
                acc[0] += p[0] * al * a; acc[1] += p[1] * al * a; acc[2] += p[2] * al * a; acc[3] += al * a;
                wt += a;
            }
            uint8_t *o = &dst[((size_t)r * w + x) * 4];
            float al = wt > 0 ? acc[3] / wt : 0;
            for (int k = 0; k < 3; k++) o[k] = (uint8_t)(acc[3] > 0 ? (acc[k] / acc[3] + 0.5f) : 0);
            o[3] = (uint8_t)(al * 255.0f + 0.5f);
        }
    }
    D3D11_TEXTURE2D_DESC td = {};
    td.Width = w; td.Height = hpx; td.MipLevels = 1; td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM; td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_IMMUTABLE; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA sd = { dst.data(), (UINT)(w * 4), 0 };
    ID3D11Texture2D *t = nullptr;
    if (SUCCEEDED(g_dev->CreateTexture2D(&td, &sd, &t)) && t) {
        g_dev->CreateShaderResourceView(t, nullptr, &g_strip_srv);
        t->Release();
    }
    return g_strip_srv;
}
// the strip from x0 to x1 (screen px), its top at stage y 970.25 snapped to a whole pixel, 60 high;
// mirrored for a left group (solid end on the left)
static bool legend_strip(ImDrawList *dl, float x0, float x1, float y_top, int hpx, ImU32 c, bool mirror) {
    ID3D11ShaderResourceView *s = strip_tex(hpx);
    if (!s) return false;
    float hu = 0.5f / 188.0f;
    dl->AddImage((ImTextureID)(uintptr_t)s, ImVec2(x0, y_top), ImVec2(x1, y_top + hpx),
                 ImVec2(mirror ? 1 - hu : hu, 0), ImVec2(mirror ? hu : 1 - hu, 1), c);
    return true;
}
// Legend item brightness: at rest full white (the movie's Normal frame says 0.75, but the game shows
// its legend at 255 white, measured); hovered it plays the MainMenu_Legend_Item
// "Selected" frames 10-32 at 30 fps (0.6 up to 1.0, a dip to 0.9, back to 1.0, down to 0.8), then
// keeps breathing over frames 26-32 (1.0 <-> 0.8; where the game loops is in its menu script, which
// isn't in the movie).
static float legend_bright(double t) {
    static const float sel[23] = { 0.6f, 0.64f, 0.68f, 0.72f, 0.76f, 0.8f, 0.84f, 0.87f, 0.91f, 0.95f, 0.99f, 0.98f,
                                   0.94f, 0.9f, 0.94f, 0.97f, 1.0f, 0.97f, 0.94f, 0.9f, 0.87f, 0.84f, 0.8f };
    float f = (float)(t * 30.0);                    // frames since frame 10
    if (f > 22.0f) {                                // ping-pong over frames 26..32 (indices 16..22)
        float k = fmodf(f - 22.0f, 12.0f);
        f = k < 6.0f ? 22.0f - k : 16.0f + (k - 6.0f);
    }
    int a = (int)f;
    float u = f - a;
    if (a >= 22) return sel[22];
    return sel[a] + (sel[a + 1] - sel[a]) * u;
}
static int pad_glyph(int key, const char **fallback);     // a controller's button for a key (menu input below)
static float legend_item(ImDrawList *dl, float x, float yc, const Legend &l, bool measure_only, float bright = 1.0f) {   // x in screen px
    const float g = 48 * g_s, gap = 3 * g_s;
    std::string L = upper(l.label);
    float lw = measure(F_FOOT, L.c_str()).x;
    if (!measure_only) {
        int v = (int)(bright * 255.0f + 0.5f);
        ImU32 c = IM_COL32(v, v, v, 255);
        ImVec2 a(x, yc - g * 0.5f), b(x + g, yc + g * 0.5f);
        const char *fb = l.fallback;
        int key = pad_glyph(l.key, &fb);                // a controller in use: its button
        if (!image(dl, key, a, b, c)) {
            dl->AddRect(ImVec2(a.x + 4 * g_s, a.y + 4 * g_s), ImVec2(b.x - 4 * g_s, b.y - 4 * g_s), c, 3 * g_s, 0, 1.4f * g_s);
            ImVec2 ks = measure(F_CAT, fb);
            float k = ks.x > g - 14 * g_s ? (g - 14 * g_s) / ks.x : 1.0f;      // TAB, SHIFT: smaller
            dl->AddText(F_CAT, F_CAT->FontSize * k, ImVec2(x + (g - ks.x * k) * 0.5f, yc - ks.y * k * 0.5f), c, fb);
        }
        text(dl, F_FOOT, ImVec2(x + g + gap, yc - F_FOOT->FontSize * 0.55f), c, L.c_str());
    }
    return g + gap + lw;
}
// one legend item drawn and clickable: hover plays the Selected brightness, a click plays the click
// sound (no hover sound, and no part of the arrow-key focus); true = clicked
static bool legend_live(ImDrawList *dl, float x, float y0, float y1, const Legend &l, int idx, float *wout) {
    static double hover_t0[16];
    static bool hover_on[16];
    float yc = (y0 + y1) * 0.5f, w = legend_item(dl, 0, yc, l, true);
    char id[16];
    snprintf(id, sizeof(id), "##lg%d", idx);
    bool hov;
    bool clicked = hit(id, ImVec2(x, y0), ImVec2(x + w, y1), &hov);
    int k = idx & 15;
    if (hov && !hover_on[k]) hover_t0[k] = ImGui::GetTime();
    hover_on[k] = hov;
    legend_item(dl, x, yc, l, false, hov ? legend_bright(ImGui::GetTime() - hover_t0[k]) : 1.0f);
    if (clicked) fhx_ui_sound(1);
    *wout = w;
    return clicked;
}
// a line of text at x (screen px) around yc; {W}, {SHIFT}, {RMB} ... in it are the game's pictures of these keys
static int key_by_name(const char *s, size_t n) {
    static const struct { const char *s; int id; } t[] = { { "SHIFT", GA_KEY_SHIFT }, { "CTRL", GA_KEY_CTRL }, { "SPACE", GA_KEY_SPACE }, { "DEL", GA_KEY_DELETE },
        { "TAB", GA_KEY_TAB }, { "ENTER", GA_KEY_ENTER }, { "ESC", GA_KEY_ESC }, { "LMB", GA_KEY_MOUSE }, { "RMB", GA_KEY_RMB }, { "WHEEL", GA_KEY_WHEEL } };
    if (n == 1 && *s >= 'A' && *s <= 'Z') return GA_KEY_A + (*s - 'A');
    if (n == 1 && *s >= '1' && *s <= '5') return GA_KEY_1 + (*s - '1');
    for (const auto &k : t) if (strlen(k.s) == n && !strncmp(k.s, s, n)) return k.id;
    return -1;
}
static void text_keys(ImDrawList *dl, ImFont *f, float x, float yc, ImU32 c, const char *t) {
    const float g = 44 * g_s, edge = 6 * g_s;          // the pictures have an empty edge
    while (*t) {
        const char *e = *t == '{' ? strchr(t, '}') : nullptr;
        int id = e ? key_by_name(t + 1, e - t - 1) : -1;
        if (id >= 0 && image(dl, id, ImVec2(x - edge, yc - g * 0.5f), ImVec2(x - edge + g, yc + g * 0.5f), IM_COL32_WHITE)) { x += g - 2 * edge + 3 * g_s; t = e + 1; continue; }
        const char *n = id >= 0 ? e + 1 : strchr(t + 1, '{');
        std::string s = id >= 0 ? std::string(t + 1, e) : n ? std::string(t, n) : std::string(t);
        text(dl, f, ImVec2(x, yc - f->FontSize * 0.55f), c, s.c_str());
        x += measure(f, s.c_str()).x;
        t = n ? n : t + strlen(t);
    }
}
// returns the clicked legend item: 0..nl-1 left, nl..nl+nr-1 right, -1 none
static int footer(ImDrawList *dl, const char *desc, const Legend *left, int nl, const Legend *right, int nr) {
    ImGuiIO &io = ImGui::GetIO();
    if (desc && strchr(desc, '{')) text_keys(dl, F_FOOT, P(111, 0).x, P(0, 935).y, txt(), desc);
    else if (desc && desc[0]) {
        wide_text("footer", desc, (1920 - 111 * 2) * g_s, measure(F_FOOT, desc).x);
        text(dl, F_FOOT, ImVec2(P(111, 0).x, P(0, 935).y - F_FOOT->FontSize * 0.55f), txt(), desc, (1920 - 111 * 2) * g_s);
    }
    // the strip at the texture's own 60 high, top at 970.25 snapped to a pixel: its two lines then
    // fall where the game's do (stage 972.2 and 1027.2, measured at 1280x720)
    int hpx = (int)(60.0f * g_s + 0.5f);
    float y0 = floorf(P(0, 970.25f).y + 0.5f), y1 = y0 + hpx, W = io.DisplaySize.x;
    // Each group's strip covers just that group (measured in the main menu: a lone ESC BACK's strip
    // starts at the key's visible edge, 8 inside its box; DEV CHEATS' left strip ends 10 past the
    // last label), so it fits any number of items.
    float yc = (y0 + y1) * 0.5f, spacing = 30 * g_s, key_pad = 8 * g_s, tail = 10 * g_s;
    ImU32 strip = col(255, 255, 255, 0.8f);
    int clicked = -1;
    float w;
    if (nl > 0) {                               // left group: strip mirrored (solid at the left edge)
        float total = 73 * g_s;
        for (int i = 0; i < nl; i++) total += legend_item(dl, 0, yc, left[i], true) + (i ? spacing : 0);
        if (!legend_strip(dl, 0, total + tail, y0, hpx, strip, true))
            dl->AddRectFilledMultiColor(ImVec2(0, y0), ImVec2(total + tail, y1), col(0, 0, 0, 0.6f), col(0, 0, 0, 0), col(0, 0, 0, 0), col(0, 0, 0, 0.6f));
        float x = 73 * g_s;
        for (int i = 0; i < nl; i++) {
            if (legend_live(dl, x, y0, y1, left[i], i, &w)) clicked = i;
            x += w + spacing;
        }
    }
    if (nr > 0) {                               // right group: strip solid at the right edge
        float total = 0;
        for (int i = 0; i < nr; i++) total += legend_item(dl, 0, yc, right[i], true) + (i ? spacing : 0);
        float x = W - 30 * g_s - total;
        if (!legend_strip(dl, x + key_pad, W, y0, hpx, strip, false))
            dl->AddRectFilledMultiColor(ImVec2(x + key_pad, y0), ImVec2(W, y1), col(0, 0, 0, 0), col(0, 0, 0, 0.6f), col(0, 0, 0, 0.6f), col(0, 0, 0, 0));
        for (int i = 0; i < nr; i++) {
            if (legend_live(dl, x, y0, y1, right[i], nl + i, &w)) clicked = nl + i;
            x += w + spacing;
        }
    }
    return clicked;
}

static void begin_screen(const char *id, float dim) {
    ImGuiIO &io = ImGui::GetIO();
    stage_update();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin(id, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove |
                                  ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(0, 0), io.DisplaySize, col(0, 0, 0, dim));
}

// ---------------------------------------------------------------- screens
static Focus g_panel_focus;

static int mod_screen_index(const char *name);          // screens added by mods (below)
extern "C" void overlay_open_tool(int page);            // the in-game tool's pages (overlay_tool.inc)
extern "C" int overlay_open_screen(const char *name);
static void draw_panel(void) {
    begin_screen("##fhu_panel", 0.72f);
    ImDrawList *dl = ImGui::GetWindowDrawList();
    focus_begin(g_panel_focus, false);
    std::string t = upper("For Honor: Unchained");
    text(dl, F_TITLE, P(86, 196), txt(), t.c_str());
    // the in-game tool's pages (overlay_tool.inc), Close
    enum { IT_SETTINGS, IT_MOVES, IT_GEAR, IT_LOOKS, IT_ARCADE, IT_MODS, IT_CLOSE };
    static const char *const names[] = { "Settings", "Moves", "Gear", "Mixed looks", "Arcade", "Modifiers", "Close" };
    static const char *const descs[] = { "Match options for this session, your name, LAN address and sound.",
                                         "Change the heroes' attacks: damage, stamina, speed, range, feints (like OfflineTool's Moves tab).",
                                         "Gear, perks and progression of each hero (like OfflineTool's Gear tab).",
                                         "Any hero's armor, weapon and hero skin on any hero, with its own switch.",
                                         "Put a custom quest (or the real one) on the Weekly card.",
                                         "Modifiers for everyone, the bots or only you, in any match, with presets.", "Close the Unchained window." };
    int ids[7], ni = 0;
    ids[ni++] = IT_SETTINGS; ids[ni++] = IT_MOVES; ids[ni++] = IT_GEAR; ids[ni++] = IT_MODS; ids[ni++] = IT_LOOKS; ids[ni++] = IT_ARCADE;
    ids[ni++] = IT_CLOSE;
    const char *it[7];
    for (int i = 0; i < ni; i++) it[i] = names[ids[i]];
    float lw = list_width(it, ni);
    const char *desc = nullptr;
    for (int i = 0; i < ni; i++) {
        bool act = w_list_item(dl, 86, 306 + 72 * i, lw, it[i]);
        if (g_panel_focus.cur == i) desc = descs[ids[i]];
        if (!act) continue;
        if (ids[i] == IT_CLOSE) close_overlay();
        else overlay_open_tool(ids[i] == IT_SETTINGS ? TOOL_SETTINGS : ids[i] == IT_MOVES ? TOOL_MOVES : ids[i] == IT_GEAR ? TOOL_GEAR : ids[i] == IT_LOOKS ? TOOL_LOOKS : ids[i] == IT_MODS ? TOOL_MODS : TOOL_ARCADE);
    }
    focus_end();
    static const Legend back[] = { { GA_KEY_ESC, "ESC", "Back" } };
    // Esc: the window hook closes on the key itself, but an Esc that came in while a tool page was still showing (two
    // quick presses before a frame) reaches the panel only through ImGui's queue (cleared when the overlay opens)
    if (footer(dl, desc, nullptr, 0, back, 1) == 0 || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) { fhx_ui_sound(2); close_overlay(); }
    ImGui::End();
}

// a modifier's icon (64x64) or a feat's own picture (version 9: its white sign on the modifiers' dark disc); false = no picture (yet)
static bool draw_icon(ImDrawList *dl, uint64_t id, float x, float y, float sz, float alpha, int level = 1) {
    ID3D11ShaderResourceView *ic = id ? ga_icon(id, level < 1 ? 1 : level, g_dev) : nullptr;
    ImU32 tint = col(255, 255, 255, alpha);
    if (ic) { dl->AddImage((ImTextureID)(uintptr_t)ic, P(x, y), P(x + sz, y + sz), ImVec2(0, 1), ImVec2(1, 0), tint); return true; }
    uint64_t fpic = id ? fhx_feat_picture(id) : 0;
    int fw = 0, fh = 0;
    ID3D11ShaderResourceView *fs = fpic ? ga_look(fpic, g_dev, &fw, &fh, nullptr) : nullptr;
    dl->AddCircleFilled(P(x + sz * 0.5f, y + sz * 0.5f), sz * 0.42f * g_s, col(0, 0, 0, 0.9f * alpha), 48);
    if (!fs) return false;
    float f = sz * 0.62f, o = (sz - f) * 0.5f;
    dl->AddImage((ImTextureID)(uintptr_t)fs, P(x + o, y + o), P(x + o + f, y + o + f), ImVec2(0, 1), ImVec2(1, 0), tint);
    return true;
}

// one modifier card; returns true when activated. number 1-5 shows that key under it (0 = none).
static bool w_card(ImDrawList *dl, float x, float y0, float cw, float ch, uint64_t mod_id, const char *title_s,
                   const char *sub_s, const char *desc_s, bool drawback, int number, int i) {
    ImVec2 a = P(x, y0), b = P(x + cw, y0 + ch);
    char id[16];
    snprintf(id, sizeof(id), "##card%d", i);
    bool hov;
    bool clicked = hit_area(id, a, b, &hov);
    bool sel = focus_take(hov, clicked);
    // card body: the option row's dark band, the list item's focus look when selected
    if (!nine(dl, GA_BAND, a, b, 104.5f, 16, 105.5f, 16, col(0, 5, 10, 0.55f)))
        dl->AddRectFilled(a, b, col(0, 5, 10, 0.55f));
    dl->AddRectFilled(a, b, col(0, 5, 10, 0.35f));
    if (sel) {
        dl->AddRectFilled(a, b, col(255, 255, 255, 0.1f));
        focus(dl, a, b, pulse(2, i));
    }
    ImU32 cc = drawback ? C_DRAWBACK : C_BUFF;
    // the modifier's own icon (64x64, shown at 2x)
    float cx = x + cw * 0.5f, isz = 128, iy = y0 + 34;
    draw_icon(dl, mod_id, cx - isz * 0.5f, iy, isz, 1.0f);
    float ty = iy + isz + 22, wrap = (cw - 36) * g_s;
    std::string title = upper(title_s ? title_s : "");
    ty = (text_centered(dl, F_CARD, P(cx, 0).x, P(0, ty).y, wrap, col(255, 255, 255, sel ? 1.0f : 0.85f), title.c_str(), 2) - g_oy) / g_s;
    std::string cat = upper(sub_s ? sub_s : "");
    ty = (text_centered(dl, F_CAT, P(cx, 0).x, P(0, ty + 6).y, wrap, cc, cat.c_str(), 1) - g_oy) / g_s;
    dl->AddRectFilled(P(cx - 40, ty + 10), P(cx + 40, ty + 12), col(178, 181, 178, 0.7f));
    float bottom = number > 0 ? 74 : 16;
    float line_h = F_CDESC->FontSize * 1.08f / g_s, room = (y0 + ch - bottom) - (ty + 24);
    int lines = room > 0 ? (int)(room / line_h) : 0;      // whole lines only
    if (lines > 0 && desc_s) text_centered(dl, F_CDESC, P(cx, 0).x, P(0, ty + 24).y, wrap, txt(sel ? 0.9f : 0.6f), desc_s, lines);
    // its number key, as the game draws keys
    if (number >= 1 && number <= 5) {
        float g = 52, gy = y0 + ch - g - 14;
        if (!image(dl, GA_KEY_1 + number - 1, P(cx - g * 0.5f, gy), P(cx + g * 0.5f, gy + g), IM_COL32_WHITE)) {
            char num[4];
            snprintf(num, sizeof(num), "%d", number);
            ImVec2 ns = measure(F_CAT, num);
            dl->AddRect(P(cx - 18, gy + 8), P(cx + 18, gy + 44), txt(), 3 * g_s, 0, 1.6f * g_s);
            text(dl, F_CAT, ImVec2(P(cx, 0).x - ns.x * 0.5f, P(0, gy + 26).y - ns.y * 0.5f), txt(), num);
        }
    }
    return clicked || (sel && g_enter);
}

// ---------------------------------------------------------------- screens added by mods (fhu_api.h)
// A mod registers a draw function (main thread, at load); open_screen shows it (OV_MOD). The draw
// function runs here on the render thread with the fhu_ui table, which wraps the widgets above, so
// mod screens look and sound like the game's menus. Esc is the screen's own key on mod screens
// (ui->key(FHU_KEY_ESC)); nothing closes them by itself.
struct ModScreen { char name[48]; fhu_screen_fn draw; void *user; Focus focus; };
static ModScreen g_scr[32];
static volatile LONG g_scr_n;
static volatile LONG g_scr_cur = -1;
static ImDrawList *g_ui_dl;
static bool g_ui_begun;
static bool g_hud_drawing;                        // the HUD's draw functions run (no window, no input)

static ImFont *ui_font(int f) {
    switch (f) {
    case FHU_FONT_TITLE: return F_TITLE;
    case FHU_FONT_LIST: return F_LIST;
    case FHU_FONT_LABEL: return F_LABEL;
    case FHU_FONT_VALUE: return F_VALUE;
    case FHU_FONT_DESC: return F_FOOT;
    default: return F_CAT;
    }
}
static int ui_key_id(int k) {
    switch (k) {
    case FHU_KEY_ENTER: return GA_KEY_ENTER;
    case FHU_KEY_ESC: return GA_KEY_ESC;
    case FHU_KEY_MOUSE: return GA_KEY_MOUSE;
    }
    if (k >= FHU_KEY_1 && k <= FHU_KEY_5) return GA_KEY_1 + (k - FHU_KEY_1);
    if (k >= 'A' && k <= 'Z') return GA_KEY_A + (k - 'A');
    if (k >= FHU_KEY_SHIFT && k <= FHU_KEY_TAB) return GA_KEY_SHIFT + (k - FHU_KEY_SHIFT);     // SHIFT, CTRL, SPACE, DELETE, TAB in both
    return GA_KEY_ENTER;
}
static const char *ui_key_text(int k) {
    static const char *t[] = { "ENTER", "ESC", "1", "2", "3", "4", "5", "MOUSE" };
    static const char *u[] = { "SHIFT", "CTRL", "SPACE", "DEL", "TAB" };
    static char abc[26][2];
    if (k >= 'A' && k <= 'Z') { abc[k - 'A'][0] = (char)k; return abc[k - 'A']; }
    if (k >= FHU_KEY_SHIFT && k <= FHU_KEY_TAB) return u[k - FHU_KEY_SHIFT];
    return (k >= 0 && k < 8) ? t[k] : "?";
}
static int mod_screen_index(const char *name) {
    for (LONG i = 0; name && i < g_scr_n; i++) if (!_stricmp(g_scr[i].name, name)) return (int)i;
    return -1;
}
static int g_ui_key2;                             // the footer names key 2: the controller's X is it then (frames left)
static void ui_begin(float dim, int horizontal) {
    LONG c = g_scr_cur;
    if (g_ui_begun || c < 0 || c >= g_scr_n) return;
    g_focus_frozen = g_edit_row >= 0;              // an edit box has the keys: the arrows stay in it
    begin_screen("##fhu_mod", dim < 0 ? 0 : dim > 1 ? 1 : dim);
    g_ui_dl = ImGui::GetWindowDrawList();
    focus_begin(g_scr[c].focus, horizontal != 0);
    if (g_ui_key2 > 0) g_ui_key2--;
    g_ui_begun = true;
}
static bool g_ui_list_on;
static ScrollView g_ui_sv;
static void ui_list_end(void);
static void ui_end(void) {
    if (!g_ui_begun) return;
    if (g_ui_list_on) ui_list_end();               // the mod forgot list_end()
    focus_end();
    g_focus_frozen = false;
    ImGui::End();
    g_ui_begun = false;
    g_ui_dl = nullptr;
}
static void ui_title(const char *t, int centred) {
    if (!g_ui_begun || !t) return;
    std::string u = upper(t);
    if (centred) text(g_ui_dl, F_TITLE, P((1920 - measure(F_TITLE, u.c_str()).x / g_s) * 0.5f, 170), txt(), u.c_str());
    else text(g_ui_dl, F_TITLE, P(86, 196), txt(), u.c_str());
}
static void ui_rect(float x, float y, float w, float h, uint32_t rgba) {
    if ((!g_ui_begun && !g_hud_drawing) || w <= 0 || h <= 0) return;
    g_ui_dl->AddRectFilled(P(x, y), P(x + w, y + h), IM_COL32(rgba >> 24, (rgba >> 16) & 255, (rgba >> 8) & 255, rgba & 255));
}
static void ui_text(float x, float y, int font, const char *t, float alpha, float wrap_w) {
    if ((!g_ui_begun && !g_hud_drawing) || !t) return;
    text(g_ui_dl, ui_font(font), P(x, y), txt(alpha), t, wrap_w > 0 ? wrap_w * g_s : 0.0f);
}
static float ui_text_width(int font, const char *t) {
    return t ? measure(ui_font(font), t).x / g_s : 0.0f;
}
static int ui_list_item(float x, float y, float w, const char *label) {
    return g_ui_begun && w_list_item(g_ui_dl, x, y, w, label ? label : "") ? 1 : 0;
}
static int ui_option(float x, float y, float w, const char *label, const char *value, int arrows) {
    return g_ui_begun ? w_option(g_ui_dl, x, y, w, label ? label : "", value, arrows != 0) : 0;
}
static int ui_card(float x, float y, float w, float h, uint64_t id, const char *title, const char *sub, const char *desc,
                   int drawback, int number) {
    if (!g_ui_begun) return 0;
    bool act = w_card(g_ui_dl, x, y, w, h, id, title, sub, desc, drawback != 0, number, g_f->n);
    if (act) fhx_ui_sound(1);                    // like a list item: the menus' click
    return act ? 1 : 0;
}
static int ui_footer(const char *desc, const fhu_legend *right, int n) {
    if (!g_ui_begun) return -1;
    Legend L[8];
    if (n > 8) n = 8;
    for (int i = 0; i < n; i++) if (right[i].key == FHU_KEY_2) g_ui_key2 = 3;
    for (int i = 0; i < n; i++) { L[i].key = ui_key_id(right[i].key); L[i].fallback = ui_key_text(right[i].key); L[i].label = right[i].label ? right[i].label : ""; }
    return footer(g_ui_dl, desc, nullptr, 0, L, n < 0 ? 0 : n);
}
static int ui_focused(void) { return g_ui_begun && g_f ? g_f->cur : -1; }
static int ui_editing(void);
static int ui_key(int k) {
    if (k >= 'A' && k <= 'Z') return !ui_editing() && ImGui::IsKeyPressed((ImGuiKey)(ImGuiKey_A + (k - 'A')), false);
    switch (k) {
    case FHU_KEY_SHIFT: return ImGui::IsKeyPressed(ImGuiKey_LeftShift, false);
    case FHU_KEY_CTRL: return ImGui::IsKeyPressed(ImGuiKey_LeftCtrl, false);
    case FHU_KEY_SPACE: return ImGui::IsKeyPressed(ImGuiKey_Space, false);
    case FHU_KEY_DELETE: return ImGui::IsKeyPressed(ImGuiKey_Delete, false);
    case FHU_KEY_TAB: return ImGui::IsKeyPressed(ImGuiKey_Tab, false);
    case FHU_KEY_ENTER: return ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false);
    case FHU_KEY_ESC: return ImGui::IsKeyPressed(ImGuiKey_Escape, false);
    case FHU_KEY_MOUSE: return ImGui::IsMouseClicked(0);
    case FHU_KEY_UP: return ImGui::IsKeyPressed(ImGuiKey_UpArrow, true);
    case FHU_KEY_DOWN: return ImGui::IsKeyPressed(ImGuiKey_DownArrow, true);
    case FHU_KEY_LEFT: return ImGui::IsKeyPressed(ImGuiKey_LeftArrow, true);
    case FHU_KEY_RIGHT: return ImGui::IsKeyPressed(ImGuiKey_RightArrow, true);
    case FHU_KEY_2: if (g_ui_key2 > 0 && ImGui::IsKeyPressed(ImGuiKey_F1, false)) return 1; return ImGui::IsKeyPressed(ImGuiKey_2, false);
    default: return (k >= FHU_KEY_1 && k <= FHU_KEY_5) ? ImGui::IsKeyPressed((ImGuiKey)(ImGuiKey_1 + (k - FHU_KEY_1)), false) : 0;
    }
}
static int ui_editing(void);
// W A S D count as the arrows in the menus (feed_menu_input): here a held W is only a W
static bool g_nv_arrow[4];       /* up, down, left, right */ static ImGuiKey g_devkey;            // feed_menu_input: the arrow keys and the controller only; fh_uikey's key
static int arrow_down(ImGuiKey arrow, int d) { return (g_nv_arrow[d] && ImGui::IsKeyDown(arrow)) || g_devkey == arrow; }
static int ui_key_down(int k) {
    if (g_ui_begun && ui_editing()) return 0;
    if (k >= 'A' && k <= 'Z') return ImGui::IsKeyDown((ImGuiKey)(ImGuiKey_A + (k - 'A')));
    switch (k) {
    case FHU_KEY_SHIFT: return ImGui::IsKeyDown(ImGuiKey_LeftShift) || ImGui::IsKeyDown(ImGuiKey_RightShift);
    case FHU_KEY_CTRL: return ImGui::IsKeyDown(ImGuiKey_LeftCtrl) || ImGui::IsKeyDown(ImGuiKey_RightCtrl);
    case FHU_KEY_SPACE: return ImGui::IsKeyDown(ImGuiKey_Space);
    case FHU_KEY_DELETE: return ImGui::IsKeyDown(ImGuiKey_Delete);
    case FHU_KEY_TAB: return ImGui::IsKeyDown(ImGuiKey_Tab);
    case FHU_KEY_ENTER: return ImGui::IsKeyDown(ImGuiKey_Enter);
    case FHU_KEY_ESC: return ImGui::IsKeyDown(ImGuiKey_Escape);
    case FHU_KEY_MOUSE: return ImGui::IsMouseDown(0);
    case FHU_KEY_UP: return arrow_down(ImGuiKey_UpArrow, 0);
    case FHU_KEY_DOWN: return arrow_down(ImGuiKey_DownArrow, 1);
    case FHU_KEY_LEFT: return arrow_down(ImGuiKey_LeftArrow, 2);
    case FHU_KEY_RIGHT: return arrow_down(ImGuiKey_RightArrow, 3);
    default: return k >= FHU_KEY_1 && k <= FHU_KEY_5 ? ImGui::IsKeyDown((ImGuiKey)(ImGuiKey_1 + (k - FHU_KEY_1))) : 0;
    }
}
static void ui_close(void) { close_overlay(); }
static void ui_set_focus(int i) { if (g_ui_begun && g_f && i >= 0 && g_f->cur != i) { g_f->cur = i; fhx_ui_sound(0); } }

// ---- version 5: the pieces of the game's Options pages (the in-game tool is built from the same ones)
static int ui_choice(float x, float y, float w, const char *label, const char *const *choices, int n, int *cur) {
    if (!g_ui_begun || !cur || !choices || n <= 0) return 0;
    std::vector<std::string> v;
    for (int k = 0; k < n; k++) v.push_back(choices[k] ? choices[k] : "");
    int i = *cur >= 0 && *cur < n ? *cur : -1;
    int d = w_option(g_ui_dl, x, y, w, label ? label : "", i >= 0 ? v[i].c_str() : "-", true, 720.0f / 1255.0f, nullptr,
                     n >= 2 && n <= 20 ? n : 0, i, &v);
    if (!d) return 0;
    int ni = g_opt_pick >= 0 ? g_opt_pick : i < 0 ? (d > 0 ? 0 : n - 1) : ((i + d) % n + n) % n;
    if (ni == *cur) return 0;
    *cur = ni;
    return 1;
}
static int ui_toggle(float x, float y, float w, const char *label, int *on) {
    if (!g_ui_begun || !on) return 0;
    bool b = *on != 0;
    if (!w_toggle(g_ui_dl, x, y, w, label ? label : "", &b)) return 0;
    *on = b ? 1 : 0;
    return 1;
}
static int ui_slider(float x, float y, float w, const char *label, float *v, float lo, float hi, float step, int decimals) {
    if (!g_ui_begun || !v) return 0;
    char t[32];
    snprintf(t, sizeof(t), "%.*f", decimals < 0 ? 0 : decimals > 4 ? 4 : decimals, *v);
    int d = w_slider(g_ui_dl, x, y, w, label ? label : "", t, hi > lo ? (*v - lo) / (hi - lo) : 0.0f);
    if (!d) return 0;
    float nv = *v + d * step;
    if (nv < lo) nv = lo;
    if (nv > hi) nv = hi;
    if (nv == *v) return 0;
    *v = nv;
    return 1;
}
static int ui_edit(float x, float y, float w, const char *label, char *buf, int buf_len, const char *empty_text) {
    if (!g_ui_begun || !buf || buf_len <= 0) return 0;
    std::string out;
    if (!w_text_row(g_ui_dl, x, y, w, label ? label : "", buf, empty_text ? empty_text : "-", &out)) return 0;
    snprintf(buf, buf_len, "%s", out.c_str());
    return 1;
}
static int ui_editing(void) { return g_edit_row >= 0; }
static void ui_heading(float x, float y, const char *t) { if (g_ui_begun && t) tool_heading(g_ui_dl, x, y, t); }
static void ui_page_title(const char *t) { if (g_ui_begun && t) page_title(g_ui_dl, t); }
static void ui_tips(const char *t) { if (g_ui_begun && t) tips_box(g_ui_dl, t); }
static Scroll g_ui_scroll[16];
static int ui_list_begin(int id, float x, float y, float w, float h, float row_h, int count, int focus_row, int *first, int *last) {
    if (!g_ui_begun || g_ui_list_on || row_h <= 0) { if (first) *first = 0; if (last) *last = -1; return 0; }
    g_ui_sv = scroll_begin(g_ui_dl, g_ui_scroll[(unsigned)id % 16], x, y, w, h, row_h, count, focus_row);
    g_ui_list_on = true;
    if (first) *first = g_ui_sv.first;
    if (last) *last = g_ui_sv.last;
    return 1;
}
static float ui_list_row_y(int i) { return g_ui_list_on ? scroll_row_y(g_ui_sv, i) : 0.0f; }
static void ui_list_end(void) { if (g_ui_list_on) { scroll_end(g_ui_sv); g_ui_list_on = false; } }
static void ui_skip(int n) { if (g_ui_begun && g_f && n > 0) g_f->n += n; }

#include "overlay_images.inc"                    // version 6: the mods' own pictures

// version 9: objectives like the game's MissionObjectiveWidget (story, arcade; HUD movie de55..., layout from uef_dump): a row = a band of
// 30 % black fading to the right, the game's check mark (UI_Common_CheckMark_ToDo / _Complete_Objectives, 32 px at 0.7) and the text
// (MedSmall_Hud 28 px, #FFFFE9); the heading = ObjectiveCategory (LightBig_Hud, ExtraLt 42 px, white). On a HUD or a screen.
static float ui_objective(float x, float y, float w, const char *t, int state) {
    if ((!g_ui_begun && !g_hud_drawing) || !t) return 0.0f;
    ImDrawList *dl = g_ui_dl;
    const float h = 40.0f;
    if (w < 60.0f) w = 60.0f;
    dl->AddRectFilledMultiColor(P(x, y), P(x + w, y + h), col(0, 0, 0, 0.5f), col(0, 0, 0, 0.0f), col(0, 0, 0, 0.0f), col(0, 0, 0, 0.5f));
    ImVec2 a = P(x + 8, y + 8.8f), b = P(x + 30.4f, y + 31.2f);
    if (state == 2) {                                // failed: the game has no mark for it, so its diamond (same size and place) filled in red, a small cross in it
        const float cx = x + 18.75f, cy = y + 20.0f, d = 10.2f, k = 3.3f;
        dl->AddQuadFilled(P(cx, cy - d), P(cx + d, cy), P(cx, cy + d), P(cx - d, cy), IM_COL32(168, 44, 34, 255));
        const float lx = cx - 0.5f, ly = cy - 0.5f;             // (AddLine draws half a pixel further)
        dl->AddLine(P(lx - k, ly - k), P(lx + k, ly + k), IM_COL32(255, 255, 233, 255), 1.7f * g_s);
        dl->AddLine(P(lx - k, ly + k), P(lx + k, ly - k), IM_COL32(255, 255, 233, 255), 1.7f * g_s);
    } else if (!image(dl, state == 1 ? GA_CHECK_DONE : GA_CHECK_TODO, a, b, IM_COL32_WHITE)) dl->AddRect(a, b, IM_COL32_WHITE, 0, 0, 2.0f * g_s);
    ImU32 tc = state == 1 ? col(255, 255, 233, 0.55f) : state == 2 ? col(255, 255, 233, 0.42f) : IM_COL32(255, 255, 233, 255);
    float ty = y + 20 - F_DESC->FontSize * 0.5f / g_s;                  // the capitals' middle at the mark's middle
    if (const ImFontGlyph *g = F_DESC->FindGlyph('H')) ty = y + 20 - (g->Y0 + g->Y1) * 0.5f / g_s;
    text(dl, F_DESC, P(x + 40, ty), tc, t);
    return h;
}
static void ui_objective_title(float x, float y, const char *t) {
    if ((!g_ui_begun && !g_hud_drawing) || !t) return;
    std::string u = upper(t);
    text(g_ui_dl, F_HUDBIG, P(x, y), IM_COL32_WHITE, u.c_str());
}

static int ui_tile(float x, float y, float w, float h) {
    if (!g_ui_begun) return 0;
    ImVec2 a = P(x, y), b = P(x + w, y + h);
    char id[24];
    int n = g_f->n;
    snprintf(id, sizeof(id), "##tile%d", n);
    bool hov, clicked = hit_area(id, a, b, &hov), sel = focus_take(hov, clicked);
    g_ui_dl->AddRectFilled(a, b, col(0, 5, 10, sel ? 0.75f : 0.5f));
    if (sel) { g_ui_dl->AddRectFilled(a, b, col(255, 255, 255, 0.08f)); focus(g_ui_dl, a, b, pulse(2, n)); }
    if (!clicked && !(sel && g_enter)) return 0;
    fhx_ui_sound(1);
    return 1;
}
static int ui_icon(uint64_t id, float x, float y, float size, float alpha) {
    return (g_ui_begun || g_hud_drawing) && size > 0 && draw_icon(g_ui_dl, id, x, y, size, alpha) ? 1 : 0;
}

// a place of the map in the picture (camera.c); outside: the point on the edge of the stage's middle, 70 px in
extern "C" int fhx_to_screen(const float *at, float *out);
extern "C" int fhx_screen_ray(float sx, float sy, float *from, float *dir);
static int ui_to_screen(float x, float y, float z, float *sx, float *sy) {
    float at[3] = { x, y, z }, o[2] = { 0, 0 };
    int r = fhx_to_screen(at, o);
    ImVec2 sz = ImGui::GetIO().DisplaySize;
    float px = 960 + o[0] * (r == 1 ? sz.x * 0.5f / g_s : 890), py = 540 + o[1] * (r == 1 ? sz.y * 0.5f / g_s : 470);
    if (sx) *sx = px;
    if (sy) *sy = py;
    return r;
}
static int ui_marker(float x, float y, float z, const char *t, uint32_t rgba) {
    float sx, sy;
    int r = ui_to_screen(x, y, z, &sx, &sy);
    if (r < 0 || (!g_ui_begun && !g_hud_drawing)) return r;
    ImU32 c = IM_COL32(rgba >> 24, (rgba >> 16) & 255, (rgba >> 8) & 255, rgba & 255), dark = IM_COL32(0, 5, 10, (rgba & 255) * 3 / 5);
    if (r == 1) {
        const float d = 9, e = 12;
        g_ui_dl->AddQuadFilled(P(sx, sy - e), P(sx + e, sy), P(sx, sy + e), P(sx - e, sy), dark);
        g_ui_dl->AddQuadFilled(P(sx, sy - d), P(sx + d, sy), P(sx, sy + d), P(sx - d, sy), c);
    } else {                                                  // an arrow that points the way, on a ring around the middle: off the game's HUD and the objectives
        float dx = sx - 960, dy = sy - 540, l = sqrtf(dx * dx + dy * dy);
        dx /= l; dy /= l;
        sx = 960 + dx * 400; sy = 540 + dy * 330;
        for (int k = 0; k < 2; k++) {
            const float a = k ? 13.0f : 18.0f, b = k ? 9.0f : 13.0f;
            g_ui_dl->AddTriangleFilled(P(sx + dx * a, sy + dy * a), P(sx - dx * b * 0.6f - dy * b, sy - dy * b * 0.6f + dx * b), P(sx - dx * b * 0.6f + dy * b, sy - dy * b * 0.6f - dx * b), k ? c : dark);
        }
    }
    if (t && t[0]) {
        float w = measure(ui_font(FHU_FONT_SMALL), t).x / g_s, tx = sx - w * 0.5f, ty = sy + 14;
        text(g_ui_dl, ui_font(FHU_FONT_SMALL), P(tx + 1, ty + 1), dark, t);
        text(g_ui_dl, ui_font(FHU_FONT_SMALL), P(tx, ty), c, t);
    }
    return r;
}

static ImVec2 g_vpos;
// version 10
static bool g_look;                              // the mouse turns something in this picture (mouse_look)
static float g_look_dx, g_look_dy;               // how far it moved, in pixels
static void ui_mouse(fhu_mouse *o) {
    if (!o) return;
    memset(o, 0, sizeof(*o));
    if (!g_ui_begun) return;
    ImGuiIO &io = ImGui::GetIO();
    o->x = (io.MousePos.x - g_ox) / g_s; o->y = (io.MousePos.y - g_oy) / g_s;
    o->dx = g_look_dx / g_s; o->dy = g_look_dy / g_s;
    o->wheel = io.MouseWheel;
    for (int b = 0; b < 3; b++) { if (io.MouseDown[b]) o->down |= 1 << b; if (ImGui::IsMouseClicked(b)) o->pressed |= 1 << b; }
}
static void ui_mouse_look(void) { if (g_ui_begun) g_look = true; }
static int ui_ray(float x, float y, float *from, float *dir) {
    ImVec2 sz = ImGui::GetIO().DisplaySize, p = P(x, y);
    if (!(fabsf(p.x) < 1e5f) || !(fabsf(p.y) < 1e5f)) return 0;      // the window isn't in front: the mouse is nowhere
    return from && dir && fhx_screen_ray(p.x / sz.x * 2 - 1, p.y / sz.y * 2 - 1, from, dir);
}
static int ui_line(const float *a, const float *b, float thick, uint32_t rgba) {
    if ((!g_ui_begun && !g_hud_drawing) || !a || !b) return 0;
    ImVec2 sz = ImGui::GetIO().DisplaySize, p[2];
    float at[2][3], from[3], dir[3];
    memcpy(at[0], a, 12); memcpy(at[1], b, 12);
    if (!fhx_screen_ray(0, 0, from, dir)) return 0;
    float d[2];                                  // the part behind the camera is cut off
    for (int i = 0; i < 2; i++) d[i] = (at[i][0] - from[0]) * dir[0] + (at[i][1] - from[1]) * dir[1] + (at[i][2] - from[2]) * dir[2] - 0.1f;
    if (d[0] < 0 && d[1] < 0) return 0;
    for (int i = 0; i < 2; i++) if (d[i] < 0) { float t = d[i] / (d[i] - d[!i]); for (int k = 0; k < 3; k++) at[i][k] += (at[!i][k] - at[i][k]) * t; }
    for (int i = 0; i < 2; i++) {                // to_screen gives a place outside the picture only as a direction: worked out here
        float up[3], f2[3], r2[3], v[3] = { at[i][0] - from[0], at[i][1] - from[1], at[i][2] - from[2] };
        if (!fhx_screen_ray(1, 0, f2, r2) || !fhx_screen_ray(0, -1, f2, up)) return 0;
        float cr = r2[0] * dir[0] + r2[1] * dir[1] + r2[2] * dir[2], cu = up[0] * dir[0] + up[1] * dir[1] + up[2] * dir[2], z = v[0] * dir[0] + v[1] * dir[1] + v[2] * dir[2], sx = 0, sy = 0, lr = 0, lu = 0;
        for (int k = 0; k < 3; k++) { float rk = r2[k] / cr - dir[k], uk = up[k] / cu - dir[k]; sx += v[k] * rk; sy += v[k] * uk; lr += rk * rk; lu += uk * uk; }
        if (z < 0.01f) z = 0.01f;
        p[i] = ImVec2((sx / lr / z + 1) * 0.5f * sz.x, (1 - sy / lu / z) * 0.5f * sz.y);
    }
    g_ui_dl->AddLine(p[0], p[1], IM_COL32(rgba >> 24, (rgba >> 16) & 255, (rgba >> 8) & 255, rgba & 255), thick * g_s);
    return 1;
}
// before NewFrame: how far the mouse went; while it turns something, Windows' cursor is put back each time
static bool g_dev_at; static ImVec2 g_dev_pos, g_dev_turn;       // fh_uikey at:, turn:
static void look_frame(ImGuiIO &io, bool own, int di_dx, int di_dy) {
    static POINT hold; static bool was; static ImVec2 last;
    bool look = g_look;
    g_look = false;
    POINT c;
    if (GetForegroundWindow() != g_hwnd || (!own && !GetCursorPos(&c))) { was = false; g_look_dx = g_look_dy = 0; }
    else if (own) {                              // the cursor is ours (DirectInput)
        g_look_dx = (float)di_dx; g_look_dy = (float)di_dy;
        if (look && was) { g_vpos = last; io.AddMousePosEvent(last.x, last.y); } else last = g_vpos;
        was = look;
    } else {
        if (look && !was) hold = c;
        static POINT prev;
        POINT from = was ? hold : prev;
        g_look_dx = (float)(c.x - from.x); g_look_dy = (float)(c.y - from.y);
        if (look && was) { SetCursorPos(hold.x, hold.y); c = hold; POINT q = hold; ScreenToClient(g_hwnd, &q); io.AddMousePosEvent((float)q.x, (float)q.y); }
        prev = c; was = look;
    }
    if (g_dev_at) { io.AddMousePosEvent(g_dev_pos.x * g_s + g_ox, g_dev_pos.y * g_s + g_oy); g_look_dx = g_look_dy = 0; }
    if (g_dev_turn.x || g_dev_turn.y) { g_look_dx = g_dev_turn.x * g_s; g_look_dy = g_dev_turn.y * g_s; g_dev_turn = ImVec2(0, 0); }
}

static const fhu_ui g_ui = { ui_begin, ui_end, ui_title, ui_text, ui_text_width, ui_list_item, ui_option, ui_card,
                             ui_footer, ui_focused, ui_key, ui_close,
                             ui_choice, ui_toggle, ui_slider, ui_edit, ui_editing, ui_heading, ui_page_title, ui_tips,
                             ui_list_begin, ui_list_row_y, ui_list_end, ui_skip,
                             ui_image, ui_image_part, ui_image_button, ui_rect, ui_text_button, ui_set_focus,
                             ui_objective, ui_objective_title, ui_tile, ui_icon, ui_to_screen, ui_marker, ui_key_down,
                             ui_mouse, ui_mouse_look, ui_ray, ui_line };

// ---- the HUD (2026-12-18): drawn on the game while no menu of the overlay is open, no input: the move names (fh_movelog) and the
extern "C" int fhx_lan_notice(char *b, int n);        // lancheck.c
// mods' HUDs (api->add_hud). Only the drawing pieces of the UI kit work there (text, pictures, rect).
static struct { char name[48]; fhu_screen_fn draw; void *user; } g_hud[16];
static volatile LONG g_hud_n;
extern "C" int overlay_add_hud(const char *name, fhu_screen_fn draw, void *user) {
    if (!name || !name[0]) return 0;
    for (LONG i = 0; i < g_hud_n; i++)
        if (!_stricmp(g_hud[i].name, name)) { g_hud[i].user = user; g_hud[i].draw = draw; return 1; }
    if (!draw || g_hud_n >= 16) return 0;
    LONG n = g_hud_n;
    snprintf(g_hud[n].name, sizeof(g_hud[n].name), "%s", name);
    g_hud[n].user = user; g_hud[n].draw = draw;
    MemoryBarrier();
    InterlockedExchange(&g_hud_n, n + 1);
    return 1;
}
// only while fighting: gone in the moment a game menu (Esc) starts to open, like the game's own HUD
static bool movelog_now(void) { return fhx_in_match() && fhx_fighting() && !fhx_scoreboard(); }
static bool movelog_showing(void) {                // something of the move names is still on screen
    char w[48], m[96]; int age = 0, loc = 0;
    return fhx_movelog_mode() && movelog_now() && fhx_movelog(0, w, sizeof(w), m, sizeof(m), &age, &loc);
}
// the mods' HUDs: not over the scoreboard and the console, and in a match not over the game's menus (Esc) either, like the move names
static bool mod_huds_now(void) { return fhx_in_match() ? fhx_fighting() && !fhx_scoreboard() : !fhx_console_open(); }
static bool hud_wanted(void) {
    if (!mod_huds_now()) return false;                 // movelog_showing() needs the same
    char n[8];
    if (fhx_lan_notice(n, sizeof(n))) return true;
    for (LONG i = 0; i < g_hud_n; i++) if (g_hud[i].draw) return true;
    return movelog_showing();
}
// the move names: top left, the last 8 (the newest on top, they stay, no fading), during a match only, in the
// game's plain black / white style
static void draw_movelog(ImDrawList *dl) {
    int mode = fhx_movelog_mode();
    if (!mode || !movelog_now()) return;
    const float x = 60, w = 560, rh = 40;
    float y = 170;
    for (int k = 0; k < 8; k++) {
        char who[48], mv[96];
        int age = 0, local = 0;
        if (!fhx_movelog(k, who, sizeof(who), mv, sizeof(mv), &age, &local)) break;
        float a = k == 0 ? 1.0f : 0.85f;
        dl->AddRectFilled(P(x, y), P(x + w, y + rh - 4), IM_COL32(0, 0, 0, (int)(150 * a)));
        if (k == 0) dl->AddRectFilled(P(x, y), P(x + 4, y + rh - 4), IM_COL32(255, 255, 255, (int)(230 * a)));
        char line[160];
        if (mode == 2 && who[0]) snprintf(line, sizeof(line), "%s:  %s", who, mv); else snprintf(line, sizeof(line), "%s", mv);
        ImVec2 tp = P(x + 16, y + (rh - 4) * 0.5f);
        tp.y -= F_FOOT->FontSize * 0.55f;
        text(dl, F_FOOT, tp, IM_COL32(255, 255, 255, local || mode == 1 ? (int)(255 * a) : (int)(200 * a)), line, (w - 24) * g_s);
        y += rh;
    }
}
// a mod's drawing, guarded (modguard.c): false = the mod is off or failed now
extern "C" int fhx_guard_call(const void *fn, const char *what, void (*call)(void *), void *arg);
struct DrawCall { fhu_screen_fn fn; void *user; };
static void draw_call_run(void *p) { DrawCall *c = (DrawCall *)p; c->fn(&g_ui, c->user); }
static bool call_draw(fhu_screen_fn fn, void *user, const char *what) {
    DrawCall c = { fn, user };
    return fhx_guard_call((const void *)fn, what, draw_call_run, &c) != 0;
}
static void draw_hud(void) {
    ImDrawList *dl = ImGui::GetForegroundDrawList();
    draw_movelog(dl);
    if (!mod_huds_now()) return;
    char note[200];
    if (fhx_lan_notice(note, sizeof(note))) {          // another version or other mods on the other PC (lancheck.c): at the bottom, for 15 seconds
        ImVec2 sz = F_FOOT->CalcTextSizeA(F_FOOT->FontSize, 4000, 0, note), at = P(960, 960);
        at.x -= sz.x * 0.5f;
        dl->AddRectFilled(ImVec2(at.x - 14, at.y - 6), ImVec2(at.x + sz.x + 14, at.y + sz.y + 6), IM_COL32(0, 0, 0, 170));
        text(dl, F_FOOT, at, IM_COL32(255, 255, 255, 255), note, sz.x + 40);
    }
    g_ui_dl = dl;
    g_hud_drawing = true;
    for (LONG i = 0; i < g_hud_n; i++) if (g_hud[i].draw) call_draw(g_hud[i].draw, g_hud[i].user, "its HUD");
    g_hud_drawing = false;
}
static void draw_mod_screen(void) {
    LONG c = g_scr_cur;
    if (c < 0 || c >= g_scr_n || !g_scr[c].draw) { close_overlay(); return; }
    g_ui_begun = false;
    bool done = call_draw(g_scr[c].draw, g_scr[c].user, "its screen");
    ui_list_end();
    if (g_ui_begun) ui_end();                    // the mod forgot end()
    if (!done) close_overlay();                  // it failed: switched off (modguard.c)
}

extern "C" int overlay_present_count(void) { return (int)g_present_calls; }
extern "C" int overlay_add_screen(const char *name, fhu_screen_fn draw, void *user) {
    if (!name || !name[0] || !draw) return 0;
    for (LONG i = 0; i < g_scr_n; i++)
        if (!_stricmp(g_scr[i].name, name)) { g_scr[i].user = user; g_scr[i].draw = draw; return 1; }
    LONG n = g_scr_n;
    if (n >= 32) return 0;
    snprintf(g_scr[n].name, sizeof(g_scr[n].name), "%s", name);
    g_scr[n].user = user;
    g_scr[n].draw = draw;
    MemoryBarrier();
    InterlockedExchange(&g_scr_n, n + 1);
    return 1;
}
extern "C" void overlay_set_mode(int mode);
extern "C" int overlay_open_screen(const char *name) {
    for (LONG i = 0; name && i < g_scr_n; i++)
        if (!_stricmp(g_scr[i].name, name)) {
            if (g_scr_cur != i) g_scr[i].focus.cur = 0;
            InterlockedExchange(&g_scr_cur, i);
            overlay_set_mode(OV_MOD);
            return 1;
        }
    return 0;
}
extern "C" void overlay_close_screen(void) { if (g_mode == OV_MOD) close_overlay(); }
#include "overlay_tool.inc"                      // the in-game tool's pages (OV_TOOL)
extern "C" const char *overlay_screen(void) {
    LONG c = g_scr_cur;
    return (g_mode == OV_MOD && c >= 0 && c < g_scr_n) ? g_scr[c].name : "";
}

// ---------------------------------------------------------------- the game's cursor
// The game's menu cursor is cursor resource 108 of the game's own exe (it calls
// LoadCursorA(module, 108) at 0x1402fdb24; the other two calls load IDC_ARROW). We load the same
// one at start: in a fight it is shown as the real Windows cursor, and its pixels (GetIconInfo /
// GetDIBits) are kept for a drawn copy if the real cursor can't be shown.
static std::vector<uint8_t> g_cur_px;           // BGRA, top row first
static int g_cur_w, g_cur_h, g_cur_hx, g_cur_hy;
static volatile LONG g_cur_ready;               // g_cur_px final
static ID3D11ShaderResourceView *g_cur_srv;
// Preferred: the copy as a real Windows cursor (moves with the mouse, not with the frame rate).
// Set on WM_SETCURSOR; if the game hid the cursor (ShowCursor count < 0) we raise the count and
// give it back when the overlay closes. The drawn copy is used only when that didn't work.
static HCURSOR g_cur_handle;
static int g_show_added;                        // ShowCursor(TRUE) calls to undo (window thread)
static volatile LONG g_hw_cursor;               // 1 = the real cursor is showing the game's picture

static void load_game_cursor(void) {
    if (g_cur_ready) return;
    HCURSOR hc = LoadCursorA(GetModuleHandleA(nullptr), MAKEINTRESOURCEA(108));
    if (!hc) { ovlog("! overlay: the game's cursor (resource 108) not found, using ImGui's"); return; }
    ICONINFO ii;
    if (!GetIconInfo(hc, &ii)) return;
    BITMAP bm = {};
    HBITMAP src = ii.hbmColor ? ii.hbmColor : ii.hbmMask;
    bool ok = false;
    if (src && GetObject(src, sizeof(bm), &bm) && bm.bmWidth > 0 && bm.bmWidth <= 256 && bm.bmHeight > 0 && bm.bmHeight <= 512) {
        int w = bm.bmWidth, h = ii.hbmColor ? bm.bmHeight : bm.bmHeight / 2;     // mono: AND mask over XOR mask
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = w;
        bi.bmiHeader.biHeight = -(ii.hbmColor ? h : h * 2);
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        HDC dc = GetDC(nullptr);
        std::vector<uint8_t> px((size_t)w * h * 4), mask((size_t)w * (ii.hbmColor ? h : h * 2) * 4);
        bool got = ii.hbmColor ? GetDIBits(dc, ii.hbmColor, 0, h, px.data(), &bi, DIB_RGB_COLORS) == h : true;
        bool gotm = ii.hbmMask && GetDIBits(dc, ii.hbmMask, 0, ii.hbmColor ? h : h * 2, mask.data(), &bi, DIB_RGB_COLORS) > 0;
        ReleaseDC(nullptr, dc);
        if (got && (ii.hbmColor || gotm)) {
            bool has_alpha = false;
            if (ii.hbmColor) for (size_t i = 3; i < px.size(); i += 4) if (px[i]) { has_alpha = true; break; }
            for (int i = 0; i < w * h; i++) {
                uint8_t *o = &px[(size_t)i * 4];
                bool transparent = gotm && mask[(size_t)i * 4] != 0;        // AND mask: white = keep screen
                if (!ii.hbmColor) {                                          // mono: XOR half gives the colour
                    uint8_t x = mask[((size_t)w * h + i) * 4];
                    o[0] = o[1] = o[2] = x;
                    o[3] = transparent && !x ? 0 : 255;
                } else if (!has_alpha) o[3] = transparent ? 0 : 255;
            }
            g_cur_px.swap(px);
            g_cur_w = w; g_cur_h = h; g_cur_hx = (int)ii.xHotspot; g_cur_hy = (int)ii.yHotspot;
            ok = true;
        }
    }
    if (ii.hbmColor) DeleteObject(ii.hbmColor);
    if (ii.hbmMask) DeleteObject(ii.hbmMask);
    g_cur_handle = hc;                  // shared resource cursor: never destroyed
    if (ok) {
        InterlockedExchange(&g_cur_ready, 1);
        ovlog("~ overlay: game cursor loaded (%dx%d, hotspot %d,%d)", g_cur_w, g_cur_h, g_cur_hx, g_cur_hy);
    }
}

static ID3D11ShaderResourceView *cursor_srv(void) {
    if (g_cur_srv || !g_cur_ready || !g_dev) return g_cur_srv;
    D3D11_TEXTURE2D_DESC td = {};
    td.Width = g_cur_w; td.Height = g_cur_h; td.MipLevels = 1; td.ArraySize = 1;
    td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_IMMUTABLE; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA sd = { g_cur_px.data(), (UINT)(g_cur_w * 4), 0 };
    ID3D11Texture2D *t = nullptr;
    if (SUCCEEDED(g_dev->CreateTexture2D(&td, &sd, &t)) && t) {
        g_dev->CreateShaderResourceView(t, nullptr, &g_cur_srv);
        t->Release();
    }
    return g_cur_srv;
}

static void draw_game_cursor(void) {
    ImGuiIO &io = ImGui::GetIO();
    ID3D11ShaderResourceView *s = cursor_srv();
    if (!s || !ImGui::IsMousePosValid()) return;
    ImVec2 p(floorf(io.MousePos.x) - g_cur_hx, floorf(io.MousePos.y) - g_cur_hy);
    ImGui::GetForegroundDrawList()->AddImage((ImTextureID)(uintptr_t)s, p, ImVec2(p.x + g_cur_w, p.y + g_cur_h));
}

// ---------------------------------------------------------------- input
// In a match the game owns the mouse exclusively through DirectInput: Windows sends no mouse
// messages and the cursor stands still. The C side then hands us the mouse's DirectInput readings
// (overlay_mouse_move / overlay_mouse_button, from the game's input thread) and we move our own
// cursor with them. In menus the normal Windows mouse messages are used.
static SRWLOCK g_mi_lock = SRWLOCK_INIT;
static int g_mi_dx, g_mi_dy, g_mi_wheel, g_mi_state[3], g_mi_nev;
static struct { int b, down; } g_mi_ev[64];
static bool g_vpos_reset = true;

extern "C" void overlay_mouse_move(int dx, int dy, int wheel) {
    AcquireSRWLockExclusive(&g_mi_lock);
    g_mi_dx += dx; g_mi_dy += dy; g_mi_wheel += wheel;
    ReleaseSRWLockExclusive(&g_mi_lock);
}

extern "C" void overlay_mouse_button(int b, int down) {
    if (b < 0 || b > 2) return;
    down = down ? 1 : 0;
    AcquireSRWLockExclusive(&g_mi_lock);
    if (g_mi_state[b] != down && g_mi_nev < 64) {
        g_mi_state[b] = down;
        g_mi_ev[g_mi_nev].b = b;
        g_mi_ev[g_mi_nev].down = down;
        g_mi_nev++;
    }
    ReleaseSRWLockExclusive(&g_mi_lock);
}

// ---------------------------------------------------------------- menu input like the game's menus (2026-12-18)
// The game's menus move with fixed keys: the arrows and W / A / S / D (not the movement bindings: a second movement key you set
// did not move them), and with a controller. Here every source drives ImGui's arrow / Enter / Escape keys, so all pages (ours and
// the mods') work the same way:
//   keyboard: arrows + W A S D; Enter (also on the number pad) or Space = confirm; Esc = back
//   controller (XInput, as the game reads it; also a virtual pad): d-pad or left stick, A = confirm, B = back
// While a text box is being typed in only the real arrow / Enter / Esc keys count. A key held when the overlay opens counts only
// after it was let go. The window hook (hk_WndProc) gives those six keys to ImGui no more: they come only from here.
enum { NV_UP, NV_DOWN, NV_LEFT, NV_RIGHT, NV_OK, NV_BACK, NV_X, NV_LT, NV_N };    // like the game's Options pages: X = reset (F1), LT = apply (1)
static const ImGuiKey k_nv_key[NV_N] = { ImGuiKey_UpArrow, ImGuiKey_DownArrow, ImGuiKey_LeftArrow, ImGuiKey_RightArrow, ImGuiKey_Enter, ImGuiKey_Escape, ImGuiKey_F1, ImGuiKey_1 };
// Button pictures like the game's legends: a controller button shown while the controller is used, the keyboard key again as
// soon as a key is pressed or the mouse moves. Xbox pictures for Control Icon Display Auto / Xbox360, PlayStation for PS4
// (the game's own setting in memory, fhx_icon_style; options.ini [UI Global] IconOverride if that is not found: the game writes
// the file only later).
static bool g_pad_shown;
static int g_icon_style;                          // 0 Auto, 1 Xbox360, 2 PS4
static void nv_read_icon_style() {
    int live = fhx_icon_style();
    if (live >= 0) { g_icon_style = live; return; }
    static ULONGLONG at;
    if (at && GetTickCount64() - at < 2000) return;
    at = GetTickCount64();
    char doc[MAX_PATH] = "", p[MAX_PATH + 64];
    if (!GetEnvironmentVariableA("USERPROFILE", doc, MAX_PATH)) return;
    snprintf(p, sizeof(p), "%s\\Documents\\My Games\\For Honor\\options.ini", doc);
    g_icon_style = (int)GetPrivateProfileIntA("UI Global", "IconOverride", 0, p);
}
// the picture (and its text if the picture is missing) to show for a key
static int pad_glyph(int key, const char **fallback) {
    if (!g_pad_shown) return key;
    bool ps = g_icon_style == 2;
    switch (key) {
    case GA_KEY_ESC: *fallback = ps ? "O" : "B"; return ps ? GA_PS_CIRCLE : GA_PAD_B;
    case GA_KEY_ENTER: case GA_KEY_MOUSE: *fallback = ps ? "X" : "A"; return ps ? GA_PS_CROSS : GA_PAD_A;
    case GA_KEY_1: *fallback = ps ? "L2" : "LT"; return ps ? GA_PS_L2 : GA_PAD_LT;          // apply changes
    case GA_KEY_F1: case GA_KEY_2: *fallback = ps ? "[]" : "X"; return ps ? GA_PS_SQUARE : GA_PAD_X;       // reset to default; a mod's second key
    default: return key;
    }
}
static bool g_nv_down[NV_N], g_nv_wait[NV_N];     // what ImGui has now; held since the overlay opened (ignored until let go)
typedef DWORD(WINAPI *pfn_xinput_state)(DWORD, void *);
static pfn_xinput_state xinput_get(void) {         // the real function: the game's import is hooked
    static pfn_xinput_state get;
    static int tried;
    if (!tried) {
        HMODULE x = LoadLibraryA("xinput9_1_0.dll");
        if (!x) x = LoadLibraryA("xinput1_4.dll");
        if (x) get = (pfn_xinput_state)GetProcAddress(x, "XInputGetState");
        tried = 1;
    }
    return get;
}
// api->pad (main thread): the first controller that is there, also while the overlay is open (the game gets an idle one then)
extern "C" int overlay_pad(fhu_pad *o) {
    pfn_xinput_state get = xinput_get();
    static ULONGLONG empty_until[4];
    memset(o, 0, sizeof(*o));
    for (DWORD i = 0; get && i < 4; i++) {
        if (GetTickCount64() < empty_until[i]) continue;
        struct { DWORD packet; WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; } st = {};
        if (get(i, &st) != 0) { empty_until[i] = GetTickCount64() + 2000; continue; }
        o->buttons = st.buttons | (st.lt > 128 ? FHU_PAD_LT : 0) | (st.rt > 128 ? FHU_PAD_RT : 0);
        o->lx = st.lx / 32768.0f; o->ly = st.ly / 32768.0f; o->rx = st.rx / 32768.0f; o->ry = st.ry / 32768.0f;
        return 1;
    }
    return 0;
}
static void nv_pad(bool out[NV_N]) {              // XInput controllers 0-3
    pfn_xinput_state get = xinput_get();
    if (!get) return;
    static ULONGLONG empty_until[4];
    for (DWORD i = 0; i < 4; i++) {
        if (GetTickCount64() < empty_until[i]) continue;                   // no pad there: ask again in 2 s (the call is slow then)
        struct { DWORD packet; WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; } st = {};
        if (get(i, &st) != 0) { empty_until[i] = GetTickCount64() + 2000; continue; }
        out[NV_UP] |= (st.buttons & 0x0001) || st.ly > 16000;
        out[NV_DOWN] |= (st.buttons & 0x0002) || st.ly < -16000;
        out[NV_LEFT] |= (st.buttons & 0x0004) || st.lx < -16000;
        out[NV_RIGHT] |= (st.buttons & 0x0008) || st.lx > 16000;
        out[NV_OK] |= (st.buttons & 0x1000) != 0;                           // A
        out[NV_BACK] |= (st.buttons & 0x2000) != 0;                         // B
        out[NV_X] |= (st.buttons & 0x4000) != 0;
        out[NV_LT] |= st.lt > 128;
        static WORD last_b[4];
        static bool last_move[4];
        bool move = st.lx > 16000 || st.lx < -16000 || st.ly > 16000 || st.ly < -16000 || st.rx > 16000 || st.rx < -16000 ||
                    st.ry > 16000 || st.ry < -16000 || st.lt > 64 || st.rt > 64;
        if ((st.buttons & ~last_b[i]) || (move && !last_move[i])) g_pad_shown = true;      // a controller button or stick: its pictures
        last_b[i] = st.buttons; last_move[i] = move;
    }
}
// fh_uikey (developer): a key for the overlay only, held for a while, so that its screens can be tried without anybody at the PC
static int g_devbtn = -1; static ULONGLONG g_devkey_until, g_devbtn_until; static char g_devkey_name[24]; static volatile LONG g_devkey_ms;
extern "C" void overlay_devkey(const char *name, int ms) { snprintf(g_devkey_name, sizeof(g_devkey_name), "%s", name); InterlockedExchange(&g_devkey_ms, ms); }
static void devkey_frame(ImGuiIO &io) {
    LONG ms = InterlockedExchange(&g_devkey_ms, 0);
    if (g_devbtn >= 0 && GetTickCount64() >= g_devbtn_until) { io.AddMouseButtonEvent(g_devbtn, false); g_devbtn = -1; }
    if (ms > 0 && (!g_devkey || !strncmp(g_devkey_name, "wheel", 5))) {      // (the wheel while a key is held: Ctrl + wheel)
        const char *n = g_devkey_name;
        float ax, ay;
        if (!strncmp(n, "at:", 3)) { g_dev_at = sscanf(n + 3, "%f,%f", &ax, &ay) == 2; if (g_dev_at) g_dev_pos = ImVec2(ax, ay); return; }      // the mouse there until "at:off"
        if (sscanf(n, "turn:%f,%f", &ax, &ay) == 2) { g_dev_turn = ImVec2(ax, ay); return; }
        if (!strncmp(n, "wheel", 5)) { io.AddMouseWheelEvent(0, n[5] == '-' ? -1.0f : 1.0f); return; }
        int b = !_stricmp(n, "lmb") ? 0 : !_stricmp(n, "rmb") ? 1 : !_stricmp(n, "mmb") ? 2 : -1;
        if (b >= 0 && g_devbtn < 0) { g_devbtn = b; io.AddMouseButtonEvent(b, true); g_devbtn_until = GetTickCount64() + ms; }      // (it can be held while keys are pressed)
        if (b >= 0) return;
        g_devkey = !_stricmp(n, "shift") ? ImGuiKey_LeftShift : !_stricmp(n, "ctrl") ? ImGuiKey_LeftCtrl : !_stricmp(n, "space") ? ImGuiKey_Space : !_stricmp(n, "del") ? ImGuiKey_Delete : !_stricmp(n, "tab") ? ImGuiKey_Tab : !_stricmp(n, "f1") ? ImGuiKey_F1 : !_stricmp(n, "enter") ? ImGuiKey_Enter : !_stricmp(n, "esc") ? ImGuiKey_Escape : !_stricmp(n, "up") ? ImGuiKey_UpArrow : !_stricmp(n, "down") ? ImGuiKey_DownArrow : !_stricmp(n, "left") ? ImGuiKey_LeftArrow
            : !_stricmp(n, "right") ? ImGuiKey_RightArrow : n[0] >= '0' && n[0] <= '9' && !n[1] ? (ImGuiKey)(ImGuiKey_0 + (n[0] - '0')) : isalpha((unsigned char)n[0]) && !n[1] ? (ImGuiKey)(ImGuiKey_A + (toupper(n[0]) - 'A')) : ImGuiKey_None;
        if (io.WantTextInput && ((n[0] && !n[1]) || g_devkey == ImGuiKey_Space)) io.AddInputCharacter(n[1] ? ' ' : (unsigned char)n[0]);      // an open edit box
        if (g_devkey) { io.AddKeyEvent(g_devkey, true); g_devkey_until = GetTickCount64() + ms; }
    } else if (g_devkey && GetTickCount64() >= g_devkey_until) { io.AddKeyEvent(g_devkey, false); g_devkey = ImGuiKey_None; }
}
static void feed_menu_input(bool fresh) {          // after ImGui_ImplWin32_NewFrame, before NewFrame
    ImGuiIO &io = ImGui::GetIO();
    bool want[NV_N] = {}, fg = GetForegroundWindow() == g_hwnd, typing = io.WantTextInput;
    auto held = [](int vk) { return vk && (GetAsyncKeyState(vk) & 0x8000) != 0; };
    memset(g_nv_arrow, 0, sizeof(g_nv_arrow));
    if (fg) {
        static const int arrows[4] = { VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT }, wasd[4] = { 'W', 'S', 'A', 'D' };
        for (int d = 0; d < 4; d++) want[d] = held(arrows[d]) || (!typing && held(wasd[d]));
        want[NV_OK] = held(VK_RETURN) || (!typing && held(VK_SPACE));
        want[NV_BACK] = held(VK_ESCAPE);
        bool kb[NV_N];
        memcpy(kb, want, sizeof(kb));
        static ImVec2 last_mouse(-1, -1);
        ImVec2 m = io.MousePos;
        bool mouse = last_mouse.x >= 0 && (fabsf(m.x - last_mouse.x) > 3 || fabsf(m.y - last_mouse.y) > 3);
        last_mouse = m;
        bool any_kb = false;
        for (int i = 0; i < NV_N; i++) any_kb |= kb[i] && !g_nv_down[i];
        if (mouse || any_kb || io.MouseClicked[0] || io.MouseClicked[1] || !io.InputQueueCharacters.empty()) g_pad_shown = false;
        nv_read_icon_style();
        nv_pad(want);
        for (int d = 0; d < 4; d++) g_nv_arrow[d] = held(arrows[d]) || (want[d] && !kb[d]);
        static int told;
        static const char *const nm[NV_N] = { "up", "down", "left", "right", "confirm", "back", "x (reset)", "lt (apply)" };
        for (int i = 0; i < NV_N && told < 300; i++)
            if (want[i] && !g_nv_down[i] && !g_nv_wait[i]) { told++; ovlog("~ overlay: menu input %s (%s)", nm[i], kb[i] ? "keyboard" : "controller"); }
    }
    for (int i = 0; i < NV_N; i++) {
        if (fresh) g_nv_wait[i] = want[i];
        if (!want[i]) g_nv_wait[i] = false;
        bool d = want[i] && !g_nv_wait[i];
        if (d != g_nv_down[i]) { g_nv_down[i] = d; io.AddKeyEvent(k_nv_key[i], d); if (i == NV_OK) io.AddKeyEvent(ImGuiKey_KeypadEnter, false); }
    }
}
static bool nv_own_key(UINT msg, WPARAM wp) {      // the window messages feed_menu_input takes care of
    if (msg != WM_KEYDOWN && msg != WM_KEYUP && msg != WM_SYSKEYDOWN && msg != WM_SYSKEYUP) return false;
    return wp == VK_UP || wp == VK_DOWN || wp == VK_LEFT || wp == VK_RIGHT || wp == VK_RETURN || wp == VK_ESCAPE;
}

// after ImGui_ImplWin32_NewFrame, so our position is the last event of the frame
static int g_di_dx, g_di_dy;
static void feed_di_mouse(bool use) {
    int dx, dy, wh, n;
    struct { int b, down; } ev[64];
    AcquireSRWLockExclusive(&g_mi_lock);
    dx = g_mi_dx; dy = g_mi_dy; wh = g_mi_wheel; n = g_mi_nev;
    memcpy(ev, g_mi_ev, sizeof(ev[0]) * n);
    g_mi_dx = g_mi_dy = g_mi_wheel = g_mi_nev = 0;
    ReleaseSRWLockExclusive(&g_mi_lock);
    g_di_dx = dx; g_di_dy = dy;
    if (!use) return;
    static bool logged;
    if (!logged && (dx || dy || n)) { logged = true; ovlog("~ overlay: mouse from DirectInput (match)"); }
    ImGuiIO &io = ImGui::GetIO();
    if (g_vpos_reset) { g_vpos = ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f); g_vpos_reset = false; }
    // fallback only (normally the mouse is shared with Windows): the Windows pointer speed setting
    static const float speed[21] = { 1, 1 / 32.f, 1 / 16.f, 1 / 8.f, 2 / 8.f, 3 / 8.f, 4 / 8.f, 5 / 8.f, 6 / 8.f, 7 / 8.f, 1,
                                     1.25f, 1.5f, 1.75f, 2, 2.25f, 2.5f, 2.75f, 3, 3.25f, 3.5f };
    int sp = 10;
    SystemParametersInfoW(SPI_GETMOUSESPEED, 0, &sp, 0);
    float k = speed[sp >= 1 && sp <= 20 ? sp : 10];
    g_vpos.x += dx * k;
    g_vpos.y += dy * k;
    if (g_vpos.x < 0) g_vpos.x = 0;
    if (g_vpos.y < 0) g_vpos.y = 0;
    if (g_vpos.x > io.DisplaySize.x - 1) g_vpos.x = io.DisplaySize.x - 1;
    if (g_vpos.y > io.DisplaySize.y - 1) g_vpos.y = io.DisplaySize.y - 1;
    io.AddMousePosEvent(g_vpos.x, g_vpos.y);
    for (int i = 0; i < n; i++) io.AddMouseButtonEvent(ev[i].b, ev[i].down != 0);
    if (wh) io.AddMouseWheelEvent(0, wh / 120.0f);
}

static LRESULT CALLBACK hk_WndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (g_show_added > 0 && (g_mode == OV_HIDDEN || !fhx_mouse_exclusive())) {    // overlay closed: give the count back
        while (g_show_added > 0) { ShowCursor(FALSE); g_show_added--; }
        InterlockedExchange(&g_hw_cursor, 0);
    }
    if (g_mode == OV_HIDDEN && g_hw_cursor) InterlockedExchange(&g_hw_cursor, 0);
    bool ours = false;
    // a key pressed while the overlay had the keys: its release is ours too, also when the overlay closed in between (else the game
    // takes the release of the Esc that closed a screen as its own Esc and opens its pause menu)
    static unsigned char eaten[256];
    if ((msg == WM_KEYUP || msg == WM_SYSKEYUP) && wp < 256 && eaten[wp]) { eaten[wp] = 0; if (g_mode == OV_HIDDEN) return 0; }
    if ((msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) && wp < 256 && g_mode != OV_HIDDEN) eaten[wp] = 1;
    if (g_mode != OV_HIDDEN) {
        EnterCriticalSection(&g_imgui_lock);
        if (g_imgui_ready) { if (!nv_own_key(msg, wp)) ImGui_ImplWin32_WndProcHandler(h, msg, wp, lp); ours = true; }
        LeaveCriticalSection(&g_imgui_lock);
    }
    if (ours) {
        if (msg == WM_KEYDOWN && wp == VK_ESCAPE && g_mode != OV_MOD && g_mode != OV_TOOL) { fhx_ui_sound(2); close_overlay(); return 0; }   // mod screens and tool pages handle Esc
        bool input = (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) || (msg >= WM_KEYFIRST && msg <= WM_KEYLAST);
        if (input) return 0;
        if (msg == WM_SETCURSOR) {
            if (fhx_mouse_exclusive()) {
                if (g_cur_handle && LOWORD(lp) == HTCLIENT) {
                    SetCursor(g_cur_handle);
                    CURSORINFO ci = { sizeof(ci) };
                    for (int i = 0; i < 8 && GetCursorInfo(&ci) && !(ci.flags & CURSOR_SHOWING); i++) {
                        ShowCursor(TRUE);
                        g_show_added++;
                        ci.cbSize = sizeof(ci);
                    }
                    InterlockedExchange(&g_hw_cursor, GetCursorInfo(&ci) && (ci.flags & CURSOR_SHOWING) ? 1 : 0);
                } else if (!g_cur_handle) SetCursor(nullptr);   // we draw a cursor ourselves
                return TRUE;
            }
            // menus: answer it like the game does (its cursor over the game area), so coming back
            // from outside the window shows the game's cursor again; borders etc. as normal
            if (LOWORD(lp) == HTCLIENT) {
                if (g_cur_handle) SetCursor(g_cur_handle);
                return TRUE;
            }
        }
    }
    return CallWindowProcW(g_old_wndproc, h, msg, wp, lp);
}

// ---------------------------------------------------------------- HDR
// The game has an HDR10 mode (R10G10B10A2 back buffer, colour space ST.2084 via
// IDXGISwapChain3::SetColorSpace1); a float16 back buffer would be scRGB. ImGui draws plain sRGB
// values, so in those modes the overlay is drawn into an ordinary RGBA8 texture first and copied
// onto the back buffer with a shader that converts it (sRGB -> linear -> Rec.2020 + PQ for HDR10,
// linear with 1.0 = 80 nits for scRGB), the UI at 200 nits. The copy saves and restores every
// state it touches.
typedef HRESULT(STDMETHODCALLTYPE *pfn_SetColorSpace1)(IDXGISwapChain3 *, DXGI_COLOR_SPACE_TYPE);
static pfn_SetColorSpace1 o_SetColorSpace1;
static volatile LONG g_colorspace = -1;         // last colour space the game set (-1 = none seen)
static HRESULT STDMETHODCALLTYPE hk_SetColorSpace1(IDXGISwapChain3 *sc, DXGI_COLOR_SPACE_TYPE cs) {
    HRESULT hr = o_SetColorSpace1(sc, cs);
    if (SUCCEEDED(hr) && g_colorspace != (LONG)cs) {
        InterlockedExchange(&g_colorspace, (LONG)cs);
        ovlog("~ overlay: game colour space %d", (int)cs);
    }
    return hr;
}

static const float HDR_UI_NITS = 200.0f;
static ID3D11Texture2D *g_hdr_tex;
static ID3D11RenderTargetView *g_hdr_rtv;
static ID3D11ShaderResourceView *g_hdr_srv;
static UINT g_hdr_w, g_hdr_h;
static ID3D11VertexShader *g_hdr_vs;
static ID3D11PixelShader *g_hdr_ps;
static ID3D11Buffer *g_hdr_cb;
static ID3D11BlendState *g_hdr_bs;
static ID3D11RasterizerState *g_hdr_rs;
static ID3D11DepthStencilState *g_hdr_ds;
static bool g_hdr_failed;

static void hdr_release(void) {
    ID3D11DeviceChild *all[] = { g_hdr_tex, g_hdr_rtv, g_hdr_srv, g_hdr_vs, g_hdr_ps, g_hdr_cb, g_hdr_bs, g_hdr_rs, g_hdr_ds };
    for (auto *o : all) if (o) o->Release();
    g_hdr_tex = nullptr; g_hdr_rtv = nullptr; g_hdr_srv = nullptr; g_hdr_vs = nullptr; g_hdr_ps = nullptr;
    g_hdr_cb = nullptr; g_hdr_bs = nullptr; g_hdr_rs = nullptr; g_hdr_ds = nullptr;
    g_hdr_w = g_hdr_h = 0;
    g_hdr_failed = false;
}

static bool hdr_setup(UINT w, UINT h) {
    if (g_hdr_failed) return false;
    if (!g_hdr_vs) {
        static const char src[] =
            "cbuffer C : register(b0) { float mode; float nits; float2 pad; };\n"
            "Texture2D T : register(t0);\n"
            "float4 vs(uint id : SV_VertexID) : SV_Position {\n"
            "  float2 uv = float2((id << 1) & 2, id & 2); return float4(uv * float2(2, -2) + float2(-1, 1), 0, 1); }\n"
            "float3 lin(float3 c) { return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4); }\n"
            "float3 pq(float3 L) { float3 Lm = pow(max(L, 0), 0.1593017578125);\n"
            "  return pow((0.8359375 + 18.8515625 * Lm) / (1 + 18.6875 * Lm), 78.84375); }\n"
            "float4 ps(float4 p : SV_Position) : SV_Target {\n"
            "  float4 c = T.Load(int3(p.xy, 0));\n"
            "  if (c.a <= 0.0) discard;\n"
            "  float3 l = lin(saturate(c.rgb / c.a));\n"
            "  if (mode > 1.5) return float4(l * (nits / 80.0), c.a);\n"
            "  const float3x3 M = { 0.6274, 0.3293, 0.0433, 0.0691, 0.9195, 0.0114, 0.0164, 0.0880, 0.8956 };\n"
            "  return float4(pq(mul(M, l) * (nits / 10000.0)), c.a); }\n";
        ID3DBlob *vb = nullptr, *pb = nullptr, *err = nullptr;
        bool ok = SUCCEEDED(D3DCompile(src, sizeof(src) - 1, "fhu_hdr", nullptr, nullptr, "vs", "vs_4_0", 0, 0, &vb, &err));
        if (err) { err->Release(); err = nullptr; }
        ok = ok && SUCCEEDED(D3DCompile(src, sizeof(src) - 1, "fhu_hdr", nullptr, nullptr, "ps", "ps_4_0", 0, 0, &pb, &err));
        if (err) err->Release();
        ok = ok && SUCCEEDED(g_dev->CreateVertexShader(vb->GetBufferPointer(), vb->GetBufferSize(), nullptr, &g_hdr_vs));
        ok = ok && SUCCEEDED(g_dev->CreatePixelShader(pb->GetBufferPointer(), pb->GetBufferSize(), nullptr, &g_hdr_ps));
        if (vb) vb->Release();
        if (pb) pb->Release();
        D3D11_BUFFER_DESC bd = { 16, D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0 };
        ok = ok && SUCCEEDED(g_dev->CreateBuffer(&bd, nullptr, &g_hdr_cb));
        D3D11_BLEND_DESC bl = {};
        bl.RenderTarget[0].BlendEnable = TRUE;
        bl.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
        bl.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        bl.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        bl.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO;
        bl.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
        bl.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        bl.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        ok = ok && SUCCEEDED(g_dev->CreateBlendState(&bl, &g_hdr_bs));
        D3D11_RASTERIZER_DESC rs = {};
        rs.FillMode = D3D11_FILL_SOLID;
        rs.CullMode = D3D11_CULL_NONE;
        rs.DepthClipEnable = TRUE;
        ok = ok && SUCCEEDED(g_dev->CreateRasterizerState(&rs, &g_hdr_rs));
        D3D11_DEPTH_STENCIL_DESC ds = {};
        ds.DepthFunc = D3D11_COMPARISON_ALWAYS;
        ok = ok && SUCCEEDED(g_dev->CreateDepthStencilState(&ds, &g_hdr_ds));
        if (!ok) { ovlog("! overlay: HDR conversion could not be set up, drawing without it"); hdr_release(); g_hdr_failed = true; return false; }
    }
    if (g_hdr_w != w || g_hdr_h != h || !g_hdr_tex) {
        if (g_hdr_tex) { g_hdr_tex->Release(); g_hdr_tex = nullptr; }
        if (g_hdr_rtv) { g_hdr_rtv->Release(); g_hdr_rtv = nullptr; }
        if (g_hdr_srv) { g_hdr_srv->Release(); g_hdr_srv = nullptr; }
        D3D11_TEXTURE2D_DESC td = {};
        td.Width = w; td.Height = h; td.MipLevels = 1; td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM; td.SampleDesc.Count = 1;
        td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(g_dev->CreateTexture2D(&td, nullptr, &g_hdr_tex)) ||
            FAILED(g_dev->CreateRenderTargetView(g_hdr_tex, nullptr, &g_hdr_rtv)) ||
            FAILED(g_dev->CreateShaderResourceView(g_hdr_tex, nullptr, &g_hdr_srv))) {
            ovlog("! overlay: HDR texture could not be made, drawing without it");
            hdr_release();
            g_hdr_failed = true;
            return false;
        }
        g_hdr_w = w; g_hdr_h = h;
    }
    return true;
}

// copy g_hdr_tex onto the render target that is bound now (the back buffer), converted
static void hdr_composite(int mode, UINT w, UINT h) {
    ID3D11DeviceContext *c = g_ctx;
    // save
    UINT nvp = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    D3D11_VIEWPORT vp[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE];
    c->RSGetViewports(&nvp, vp);
    ID3D11RasterizerState *rs = nullptr; c->RSGetState(&rs);
    ID3D11BlendState *bs = nullptr; float bf[4]; UINT sm = 0; c->OMGetBlendState(&bs, bf, &sm);
    ID3D11DepthStencilState *dss = nullptr; UINT sref = 0; c->OMGetDepthStencilState(&dss, &sref);
    ID3D11ShaderResourceView *srv = nullptr; c->PSGetShaderResources(0, 1, &srv);
    ID3D11Buffer *cb = nullptr; c->PSGetConstantBuffers(0, 1, &cb);
    ID3D11ClassInstance *psi[256], *vsi[256], *gsi[256];
    UINT psn = 256, vsn = 256, gsn = 256;
    ID3D11PixelShader *ps = nullptr; c->PSGetShader(&ps, psi, &psn);
    ID3D11VertexShader *vs = nullptr; c->VSGetShader(&vs, vsi, &vsn);
    ID3D11GeometryShader *gs = nullptr; c->GSGetShader(&gs, gsi, &gsn);
    D3D11_PRIMITIVE_TOPOLOGY topo; c->IAGetPrimitiveTopology(&topo);
    ID3D11InputLayout *il = nullptr; c->IAGetInputLayout(&il);
    // draw
    D3D11_MAPPED_SUBRESOURCE m;
    if (SUCCEEDED(c->Map(g_hdr_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
        float k[4] = { (float)mode, HDR_UI_NITS, 0, 0 };
        memcpy(m.pData, k, sizeof(k));
        c->Unmap(g_hdr_cb, 0);
    }
    D3D11_VIEWPORT v = { 0, 0, (float)w, (float)h, 0, 1 };
    c->RSSetViewports(1, &v);
    c->RSSetState(g_hdr_rs);
    float zero[4] = { 0, 0, 0, 0 };
    c->OMSetBlendState(g_hdr_bs, zero, 0xffffffff);
    c->OMSetDepthStencilState(g_hdr_ds, 0);
    c->IASetInputLayout(nullptr);
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    c->VSSetShader(g_hdr_vs, nullptr, 0);
    c->GSSetShader(nullptr, nullptr, 0);
    c->PSSetShader(g_hdr_ps, nullptr, 0);
    c->PSSetShaderResources(0, 1, &g_hdr_srv);
    c->PSSetConstantBuffers(0, 1, &g_hdr_cb);
    c->Draw(3, 0);
    // restore
    ID3D11ShaderResourceView *none = nullptr;
    c->PSSetShaderResources(0, 1, srv ? &srv : &none);
    c->PSSetConstantBuffers(0, 1, &cb);
    c->PSSetShader(ps, psi, psn);
    c->VSSetShader(vs, vsi, vsn);
    c->GSSetShader(gs, gsi, gsn);
    c->IASetPrimitiveTopology(topo);
    c->IASetInputLayout(il);
    c->RSSetViewports(nvp, vp);
    c->RSSetState(rs);
    c->OMSetBlendState(bs, bf, sm);
    c->OMSetDepthStencilState(dss, sref);
    ID3D11DeviceChild *rel[] = { rs, bs, dss, srv, cb, ps, vs, gs, il };
    for (auto *o : rel) if (o) o->Release();
    for (UINT i = 0; i < psn; i++) if (psi[i]) psi[i]->Release();
    for (UINT i = 0; i < vsn; i++) if (vsi[i]) vsi[i]->Release();
    for (UINT i = 0; i < gsn; i++) if (gsi[i]) gsi[i]->Release();
}

// is the 10-bit back buffer HDR10? The game's SetColorSpace1 call if we saw one, else whether the
// monitor the window is on runs in HDR (the game may have set it before our hook was in place)
static bool hdr10_active(IDXGISwapChain *sc) {
    LONG cs = g_colorspace;
    if (cs >= 0) return cs == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020;
    static ULONGLONG checked_at;
    static bool last;
    ULONGLONG now = GetTickCount64();
    if (now - checked_at < 2000 && checked_at) return last;
    checked_at = now;
    last = false;
    IDXGIOutput *out = nullptr;
    if (SUCCEEDED(sc->GetContainingOutput(&out)) && out) {
        IDXGIOutput6 *o6 = nullptr;
        if (SUCCEEDED(out->QueryInterface(__uuidof(IDXGIOutput6), (void **)&o6)) && o6) {
            DXGI_OUTPUT_DESC1 d1;
            if (SUCCEEDED(o6->GetDesc1(&d1))) last = d1.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020;
            o6->Release();
        }
        out->Release();
    }
    return last;
}

// ---------------------------------------------------------------- Present
static bool init_imgui(IDXGISwapChain *sc) {
    DXGI_SWAP_CHAIN_DESC sd;
    if (FAILED(sc->GetDesc(&sd)) || !sd.OutputWindow) return false;
    if (FAILED(sc->GetDevice(__uuidof(ID3D11Device), (void **)&g_dev)) || !g_dev) return false;
    g_dev->GetImmediateContext(&g_ctx);
    g_hwnd = sd.OutputWindow;
    g_hwnd_any = g_hwnd;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    apply_style();
    stage_update_size((float)sd.BufferDesc.Width, (float)sd.BufferDesc.Height);
    build_fonts(g_s);
    if (!ImGui_ImplWin32_Init(g_hwnd) || !ImGui_ImplDX11_Init(g_dev, g_ctx)) return false;
    WNDPROC prev = (WNDPROC)SetWindowLongPtrW(g_hwnd, GWLP_WNDPROC, (LONG_PTR)hk_WndProc);
    if (prev && prev != hk_WndProc) g_old_wndproc = prev;
    ovlog("~ overlay: ready (window %p, %ux%u, format %d)", (void *)g_hwnd, sd.BufferDesc.Width, sd.BufferDesc.Height, (int)sd.BufferDesc.Format);
    return true;
}

static void render(IDXGISwapChain *sc) {
    ImGuiIO &io = ImGui::GetIO();
    RECT rc;
    if (GetClientRect(g_hwnd, &rc) && rc.right > rc.left && rc.bottom > rc.top)
        stage_update_size((float)(rc.right - rc.left), (float)(rc.bottom - rc.top));
    bool resized = g_font_s > 0 && (g_s > g_font_s * 1.15f || g_s < g_font_s * 0.87f);
    if (!g_fonts_found && ga_loaded()) {             // the game's fonts, read from its files at start
        const std::vector<unsigned char> *m = ga_font(GA_FONT_MEDIUM), *b = ga_font(GA_FONT_BLACK), *l = ga_font(GA_FONT_EXTRALT);
        if (m) g_font_med = *m;
        if (b) g_font_black = *b;
        if (l) g_font_light = *l;
        if (!m) ovlog("! overlay: the game's font couldn't be read, using the default font");
        InterlockedExchange(&g_fonts_found, 1);
    }
    if ((g_fonts_found && !g_fonts_built) || resized) {   // game font came in, or the resolution changed
        if (g_fonts_found) g_fonts_built = 1;
        build_fonts(g_s);
        ImGui_ImplDX11_InvalidateDeviceObjects();
    }
    LONG mode0 = g_mode;
    bool hud = mode0 == OV_HIDDEN;                     // only the HUD (move names, mods' HUDs): no cursor, no input
    bool match = fhx_mouse_exclusive() != 0;
    CURSORINFO ci = { sizeof(ci) };                    // Windows' own cursor is there: never a second one
    bool real = g_hw_cursor || (fhx_mouse_shared() && GetCursorInfo(&ci) && (ci.flags & CURSOR_SHOWING) && ci.hCursor);
    bool own_cursor = !hud && match && !real && cursor_srv() != nullptr;
    io.MouseDrawCursor = !hud && match && !real && !own_cursor;  // ImGui's arrow only if the game's wasn't copied
    InterlockedExchange(&g_open_pending, 0);
    ga_look_trim();
    bool fresh = InterlockedExchange(&g_fresh_open, 0) != 0;
    if (fresh) { io.ClearEventsQueue(); io.ClearInputKeys(); for (bool &d : g_nv_down) d = false; }   // keys from before it opened
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    if (!hud) {
        feed_di_mouse(match && !fhx_mouse_shared());   // shared mouse: Windows moves the cursor
        look_frame(io, match && !fhx_mouse_shared(), g_di_dx, g_di_dy);
        feed_menu_input(fresh);                        // arrows / movement keys / controller -> ImGui's arrows, Enter, Esc
    }
    devkey_frame(ImGui::GetIO());
    ImGui::NewFrame();
    LONG mode = g_mode;
    bool usable = io.DisplaySize.x >= 320 && io.DisplaySize.y >= 240 && !IsIconic(g_hwnd);
    if (usable && mode == OV_PANEL) draw_panel();
    else if (usable && mode == OV_MOD) draw_mod_screen();
    else if (usable && mode == OV_TOOL) draw_tool();
    else if (usable && mode == OV_HIDDEN) draw_hud();
    if (usable && own_cursor) draw_game_cursor();
    ImGui::Render();
    if (!usable) return;

    ID3D11Texture2D *bb = nullptr;
    if (FAILED(sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void **)&bb)) || !bb) return;
    D3D11_TEXTURE2D_DESC td;
    bb->GetDesc(&td);
    D3D11_RENDER_TARGET_VIEW_DESC rd = {};
    D3D11_RENDER_TARGET_VIEW_DESC *prd = nullptr;
    if (td.Format == DXGI_FORMAT_R8G8B8A8_TYPELESS || td.Format == DXGI_FORMAT_B8G8R8A8_TYPELESS ||
        td.Format == DXGI_FORMAT_R10G10B10A2_TYPELESS || td.Format == DXGI_FORMAT_R16G16B16A16_TYPELESS) {
        rd.Format = td.Format == DXGI_FORMAT_R8G8B8A8_TYPELESS ? DXGI_FORMAT_R8G8B8A8_UNORM
                  : td.Format == DXGI_FORMAT_B8G8R8A8_TYPELESS ? DXGI_FORMAT_B8G8R8A8_UNORM
                  : td.Format == DXGI_FORMAT_R10G10B10A2_TYPELESS ? DXGI_FORMAT_R10G10B10A2_UNORM : DXGI_FORMAT_R16G16B16A16_FLOAT;
        rd.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
        prd = &rd;
    }
    int hdr = 0;                                    // 1 = HDR10 (PQ), 2 = scRGB (float16)
    if (td.Format == DXGI_FORMAT_R16G16B16A16_TYPELESS || td.Format == DXGI_FORMAT_R16G16B16A16_FLOAT) hdr = 2;
    else if ((td.Format == DXGI_FORMAT_R10G10B10A2_TYPELESS || td.Format == DXGI_FORMAT_R10G10B10A2_UNORM) && hdr10_active(sc)) hdr = 1;
    static int last_hdr = -1;
    if (hdr != last_hdr) { last_hdr = hdr; ovlog("~ overlay: drawing for %s", hdr == 1 ? "HDR10" : hdr == 2 ? "scRGB (float16)" : "SDR"); }
    ID3D11RenderTargetView *rtv = nullptr;
    HRESULT hr = g_dev->CreateRenderTargetView(bb, prd, &rtv);
    bb->Release();
    if (FAILED(hr) || !rtv) return;
    ID3D11RenderTargetView *old_rtv[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {};
    ID3D11DepthStencilView *old_dsv = nullptr;
    g_ctx->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, old_rtv, &old_dsv);
    if (hdr && hdr_setup(td.Width, td.Height)) {
        float clear[4] = { 0, 0, 0, 0 };
        g_ctx->ClearRenderTargetView(g_hdr_rtv, clear);
        g_ctx->OMSetRenderTargets(1, &g_hdr_rtv, nullptr);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_ctx->OMSetRenderTargets(1, &rtv, nullptr);
        hdr_composite(hdr, td.Width, td.Height);
    } else {
        g_ctx->OMSetRenderTargets(1, &rtv, nullptr);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    }
    g_ctx->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, old_rtv, old_dsv);
    for (auto *r : old_rtv) if (r) r->Release();
    if (old_dsv) old_dsv->Release();
    rtv->Release();
}

// fh_shot (developer): the next frame, with the overlay on it, into a .bmp: works behind other windows and without the focus. Half the size.
static char g_shot[MAX_PATH];
static volatile LONG g_shot_want;
extern "C" void overlay_shot(const char *path) { snprintf(g_shot, sizeof(g_shot), "%s", path); InterlockedExchange(&g_shot_want, 1); }
static void take_shot(IDXGISwapChain *sc) {
    ID3D11Texture2D *bb = nullptr, *st = nullptr;
    ID3D11Device *dev = nullptr;
    ID3D11DeviceContext *ctx = nullptr;
    if (FAILED(sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void **)&bb)) || !bb) return;
    D3D11_TEXTURE2D_DESC td;
    bb->GetDesc(&td);
    bb->GetDevice(&dev);
    dev->GetImmediateContext(&ctx);
    int fmt = td.Format == DXGI_FORMAT_R8G8B8A8_UNORM || td.Format == DXGI_FORMAT_R8G8B8A8_TYPELESS || td.Format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB ? 1
            : td.Format == DXGI_FORMAT_B8G8R8A8_UNORM || td.Format == DXGI_FORMAT_B8G8R8A8_TYPELESS || td.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB ? 2
            : td.Format == DXGI_FORMAT_R10G10B10A2_UNORM || td.Format == DXGI_FORMAT_R10G10B10A2_TYPELESS ? 3 : 0;
    D3D11_MAPPED_SUBRESOURCE m;
    td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ; td.MiscFlags = 0;
    if (fmt && td.SampleDesc.Count == 1 && SUCCEEDED(dev->CreateTexture2D(&td, nullptr, &st))) {
        ctx->CopyResource(st, bb);
        if (SUCCEEDED(ctx->Map(st, 0, D3D11_MAP_READ, 0, &m))) {
            int w = (int)td.Width / 2, h = (int)td.Height / 2, row = (w * 3 + 3) & ~3;
            std::vector<unsigned char> o((size_t)row * h);
            for (int y = 0; y < h; y++) {
                const unsigned *in = (const unsigned *)((const char *)m.pData + (size_t)m.RowPitch * (h - 1 - y) * 2);
                for (int x = 0; x < w; x++) {
                    unsigned v = in[x * 2];
                    unsigned char *p = &o[(size_t)row * y + x * 3], r, g, b;
                    if (fmt == 3) { r = (v >> 2) & 255; g = (v >> 12) & 255; b = (v >> 22) & 255; }
                    else { r = v & 255; g = (v >> 8) & 255; b = (v >> 16) & 255; if (fmt == 2) { unsigned char t = r; r = b; b = t; } }
                    p[0] = b; p[1] = g; p[2] = r;
                }
            }
            ctx->Unmap(st, 0);
            BITMAPFILEHEADER fh = { 0x4D42, (DWORD)(54 + o.size()), 0, 0, 54 };
            BITMAPINFOHEADER ih = { 40, w, h, 1, 24, 0, (DWORD)o.size(), 0, 0, 0, 0 };
            if (FILE *f = fopen(g_shot, "wb")) { fwrite(&fh, 14, 1, f); fwrite(&ih, 40, 1, f); fwrite(o.data(), 1, o.size(), f); fclose(f); ovlog("~ overlay: picture saved (%dx%d, format %d)", w, h, (int)td.Format); }
        }
    } else ovlog("! overlay: no picture (format %d)", (int)td.Format);
    if (st) st->Release();
    ctx->Release(); dev->Release(); bb->Release();
}
static HRESULT STDMETHODCALLTYPE hk_Present(IDXGISwapChain *sc, UINT sync, UINT flags) {
    LONG pc = InterlockedIncrement(&g_present_calls);
    if (pc == 1) ovlog("~ overlay: Present hook active");
    if ((g_mode != OV_HIDDEN || hud_wanted()) && !g_init_failed) {
        EnterCriticalSection(&g_imgui_lock);
        if (g_imgui_ready) {              // the game made a new device: start over on it
            ID3D11Device *d = nullptr;
            if (SUCCEEDED(sc->GetDevice(__uuidof(ID3D11Device), (void **)&d)) && d) {
                if (d != g_dev) {
                    ovlog("~ overlay: new graphics device, restarting the overlay");
                    ga_release();
                    if (g_cur_srv) { g_cur_srv->Release(); g_cur_srv = nullptr; }
                    hdr_release();
                    strip_release();
                    img_release();
                    ImGui_ImplDX11_Shutdown();
                    ImGui_ImplWin32_Shutdown();
                    if (g_old_wndproc) SetWindowLongPtrW(g_hwnd, GWLP_WNDPROC, (LONG_PTR)g_old_wndproc);
                    ImGui::DestroyContext();
                    if (g_ctx) g_ctx->Release();
                    if (g_dev) g_dev->Release();
                    g_ctx = nullptr; g_dev = nullptr; g_imgui_ready = false; g_fonts_built = 0;   // g_old_wndproc kept: a message may still be on its way through hk_WndProc
                }
                d->Release();
            }
        }
        if (!g_imgui_ready) {
            g_imgui_ready = init_imgui(sc);
            if (!g_imgui_ready) { g_init_failed = true; ovlog("! overlay: could not start ImGui"); }
        }
        if (g_imgui_ready) render(sc);
        LeaveCriticalSection(&g_imgui_lock);
    }
    if (InterlockedExchange(&g_shot_want, 0)) take_shot(sc);
    // Another window in front: Windows lets a game that can't be seen wait 100 ms in Present. In a LAN match it fell behind the other PCs then and was put out of it
    // ("Simulation frame span too long", 2027-01-01). So there, in the background, a picture that would have to wait is left out.
    static HWND win;
    if (!fhx_lan_fight()) return o_Present(sc, sync, flags);
    if (!win) { DXGI_SWAP_CHAIN_DESC d; if (SUCCEEDED(sc->GetDesc(&d))) win = d.OutputWindow; }
    if (GetForegroundWindow() == win || (flags & DXGI_PRESENT_TEST)) return o_Present(sc, sync, flags);
    HRESULT r = o_Present(sc, 0, flags | DXGI_PRESENT_DO_NOT_WAIT);
    return r == DXGI_ERROR_WAS_STILL_DRAWING || r == DXGI_STATUS_OCCLUDED ? S_OK : r;
}

// ---------------------------------------------------------------- C interface
extern "C" int overlay_install(void) {
    static bool done;
    if (done) return o_Present != nullptr;
    done = true;
    WNDCLASSEXW wc = { sizeof(wc), CS_CLASSDC, DefWindowProcW, 0, 0, GetModuleHandleW(nullptr), nullptr, nullptr, nullptr, nullptr, L"FHUOverlayProbe", nullptr };
    RegisterClassExW(&wc);
    HWND w = CreateWindowW(L"FHUOverlayProbe", L"", WS_OVERLAPPEDWINDOW, 0, 0, 64, 64, nullptr, nullptr, wc.hInstance, nullptr);
    DXGI_SWAP_CHAIN_DESC sd = {};
    sd.BufferCount = 1;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = w;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    IDXGISwapChain *sc = nullptr;
    ID3D11Device *dev = nullptr;
    ID3D11DeviceContext *ctx = nullptr;
    D3D_FEATURE_LEVEL fl;
    HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &sd, &sc, &dev, &fl, &ctx);
    if (FAILED(hr) || !sc) {
        ovlog("! overlay: probe swap chain failed (0x%08lX)", (unsigned long)hr);
        if (w) DestroyWindow(w);
        UnregisterClassW(L"FHUOverlayProbe", wc.hInstance);
        return 0;
    }
    void **vt = *(void ***)sc;
    DWORD op;
    if (VirtualProtect(&vt[8], sizeof(void *), PAGE_READWRITE, &op)) {
        o_Present = (pfn_Present)vt[8];
        vt[8] = (void *)hk_Present;
        VirtualProtect(&vt[8], sizeof(void *), op, &op);
    }
    IDXGISwapChain3 *sc3 = nullptr;              // HDR: IDXGISwapChain3::SetColorSpace1 = slot 38
    if (SUCCEEDED(sc->QueryInterface(__uuidof(IDXGISwapChain3), (void **)&sc3)) && sc3) {
        void **vt3 = *(void ***)sc3;
        if (VirtualProtect(&vt3[38], sizeof(void *), PAGE_READWRITE, &op)) {
            o_SetColorSpace1 = (pfn_SetColorSpace1)vt3[38];
            vt3[38] = (void *)hk_SetColorSpace1;
            VirtualProtect(&vt3[38], sizeof(void *), op, &op);
        }
        sc3->Release();
    }
    sc->Release();
    ctx->Release();
    dev->Release();
    DestroyWindow(w);
    UnregisterClassW(L"FHUOverlayProbe", wc.hInstance);
    InitializeCriticalSection(&g_imgui_lock);
    load_game_cursor();
    ga_start();
    ovlog("~ overlay: installed (Present at %p)", (void *)o_Present);
    return o_Present != nullptr;
}

extern "C" void overlay_set_mode(int mode) {
    if (mode != OV_HIDDEN && g_mode == OV_HIDDEN) {      // opening: cursor to the centre, no stale input
        g_vpos_reset = true;
        InterlockedExchange(&g_fresh_open, 1);
        AcquireSRWLockExclusive(&g_mi_lock);
        g_mi_dx = g_mi_dy = g_mi_wheel = g_mi_nev = 0;
        g_mi_state[0] = g_mi_state[1] = g_mi_state[2] = 0;
        ReleaseSRWLockExclusive(&g_mi_lock);
    }
    if (mode != OV_HIDDEN) InterlockedExchange(&g_open_pending, 1);   // fresh screen state, on the render thread
    InterlockedExchange(&g_mode, mode);
}

extern "C" int overlay_mode(void) { return (int)g_mode; }
