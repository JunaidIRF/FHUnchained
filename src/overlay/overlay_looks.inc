// The Mixed looks page (included by overlay_tool.inc): any hero's armour, weapon and hero skin on any hero.
// hero -> piece -> whose looks -> a grid of their pictures. The looks come from looks_list.txt (mixlooks.c reads them from
// the game once), the pictures from the game's archives (ga_look). Choices: save\mixed_looks.ini through fh_looks.
#include "../features/looks_list.h"
struct LLook { uint64_t id, pic, whole, id2 = 0, id3 = 0; std::string name; };     // whole = the hero skin's picture of the whole figure
// pieces: 0-2 armour, 3 a whole weapon (its three parts at once: id, id2, id3), 4-6 the single weapon parts
static const int LP = 7;
struct LHero { std::string internal, name, slot[3]; std::vector<LLook> looks[LP]; };
static std::vector<LHero> g_lh;                  // by name; only heroes that have looks
static bool g_lh_asked;
static ULONGLONG g_lh_try;
static const char *const k_lpieces[LP] = { "helm", "chest", "arms", "weapon", "weapon1", "weapon2", "weapon3" };
static const char *const k_lnames[LP] = { "Helmet", "Chest", "Arms", "Weapon", "Weapon part 1", "Weapon part 2", "Weapon part 3" };
// "Weapon: Blade", with the game's own name of that part for this hero
static std::string look_piece_name(const LHero &h, int p) { return p < 4 || h.slot[p - 4].empty() ? std::string(k_lnames[p]) : "Weapon: " + h.slot[p - 4]; }
static int g_lk_level, g_lk_hero, g_lk_piece, g_lk_src;      // levels: 0 heroes, 1 a hero's pieces, 2 whose looks, 3 the looks
static Focus g_lk_focus[7];                      // 4-6: overlay_ornaments.inc
static Scroll g_lk_scroll[4];

static bool looks_load(void) {                   // true = the list is there
    if (!g_lh.empty()) return true;
    if (g_lh_try && GetTickCount64() - g_lh_try < 1000) return false;
    g_lh_try = GetTickCount64();
    char p[MAX_PATH];
    fhx_mod_file(p, "looks_list.txt");
    auto lines = tool_read_lines(p);
    if (lines.empty() || lines[0].compare(0, 4, LOOKS_LIST_VERSION)) {          // none yet, or from an older version
        if (!g_lh_asked) { g_lh_asked = true; fhx_cmd("fh_looks list"); }
        return false;
    }
    gear_load_list();
    for (auto &h : g_gh) if (h.name != "all") { LHero x; x.internal = h.internal; x.name = h.name; g_lh.push_back(x); }
    for (auto &l : lines) {                                  // hero|piece|look id|name|picture id
        size_t c[4], at = 0;
        bool ok = true;
        for (int i = 0; i < 4 && ok; i++) { c[i] = l.find('|', at); ok = c[i] != std::string::npos; at = c[i] + 1; }
        if (!ok) continue;
        std::string in = l.substr(0, c[0]), pc = l.substr(c[0] + 1, c[1] - c[0] - 1);
        int k = -1;
        for (int i = 0; i < LP; i++) if (pc == k_lpieces[i]) k = i;
        if (k < 0 && pc != "slots") continue;
        LHero *h = nullptr;
        for (auto &x : g_lh) if (x.internal == in) h = &x;
        if (!h) { g_lh.push_back(LHero()); h = &g_lh.back(); h->internal = h->name = in; }   // a hero gear_heroes.txt has no name for
        if (k < 0) {                                         // hero|slots|name|name|name|
            size_t e = l.find('|', c[3] + 1);
            h->slot[0] = l.substr(c[1] + 1, c[2] - c[1] - 1); h->slot[1] = l.substr(c[2] + 1, c[3] - c[2] - 1); h->slot[2] = l.substr(c[3] + 1, e == std::string::npos ? e : e - c[3] - 1);
            continue;
        }
        LLook k2;
        k2.id = strtoull(l.c_str() + c[1] + 1, nullptr, 10);
        k2.name = l.substr(c[2] + 1, c[3] - c[2] - 1);
        k2.pic = strtoull(l.c_str() + c[3] + 1, nullptr, 10);
        size_t w = l.find('|', c[3] + 1);
        k2.whole = w == std::string::npos ? 0 : strtoull(l.c_str() + w + 1, nullptr, 10);
        if (k == 3 && w != std::string::npos) {              // ...|picture|0|part 2|part 3
            size_t x = l.find('|', w + 1), y = x == std::string::npos ? x : l.find('|', x + 1);
            if (y == std::string::npos) continue;
            k2.id2 = strtoull(l.c_str() + x + 1, nullptr, 10); k2.id3 = strtoull(l.c_str() + y + 1, nullptr, 10);
        }
        bool have = false;
        for (auto &y : h->looks[k]) if (y.id == k2.id) have = true;
        if (!have) h->looks[k].push_back(k2);
    }
    g_lh.erase(std::remove_if(g_lh.begin(), g_lh.end(), [](const LHero &h) { return h.looks[0].empty() && h.looks[1].empty() && h.looks[2].empty() && h.looks[3].empty(); }), g_lh.end());
    std::sort(g_lh.begin(), g_lh.end(), [](const LHero &a, const LHero &b) { return _stricmp(a.name.c_str(), b.name.c_str()) < 0; });
    return !g_lh.empty();
}
// the chosen look ids, read from the file again every 0.3 s (OfflineTool and the console change it too)
static uint64_t looks_want(const std::string &hero, int piece) {
    static std::unordered_map<std::string, uint64_t> c;
    static ULONGLONG at;
    if (GetTickCount64() - at > 300) { c.clear(); at = GetTickCount64(); }
    std::string k = hero + "|" + k_lpieces[piece];
    auto it = c.find(k);
    if (it != c.end()) return it->second;
    char p[MAX_PATH], v[40];
    fhx_mod_file(p, "save\\mixed_looks.ini");
    GetPrivateProfileStringA(hero.c_str(), k_lpieces[piece], "", v, sizeof(v), p);
    return c[k] = strtoull(v, nullptr, 10);
}
static const LLook *look_find(uint64_t id, int piece, const LHero **of, int *idx = nullptr) {
    for (auto &h : g_lh) for (size_t i = 0; i < h.looks[piece].size(); i++) if (h.looks[piece][i].id == id) { *of = &h; if (idx) *idx = (int)i; return &h.looks[piece][i]; }
    return nullptr;
}
static std::string look_label(uint64_t id, int piece) {
    const LHero *of = nullptr;
    int i = 0;
    const LLook *l = look_find(id, piece, &of, &i);
    if (!l) return "look " + std::to_string(id);
    return of->name + ": " + (l->name.empty() ? "look " + std::to_string(i + 1) : l->name);
}
// the look a piece has now, also when it comes with a whole hero skin (one model, kept as the choice of one piece only; listed
// under all three); 0 = normal
static uint64_t looks_worn(const std::string &hero, int piece, bool *whole) {
    *whole = false;
    const LHero *of;
    if (piece == 3) {                             // the whole weapon whose three parts are chosen; 0 = normal or mixed (then *whole = true)
        uint64_t a = looks_want(hero, 4), b = looks_want(hero, 5), c = looks_want(hero, 6);
        const LLook *l = a ? look_find(a, 3, &of) : nullptr;
        if (l && l->id2 == b && l->id3 == c) return a;
        *whole = a || b || c;
        return 0;
    }
    uint64_t id = looks_want(hero, piece);
    if (piece > 3) return id;
    for (int q = 0; q < 3; q++) {
        uint64_t o = looks_want(hero, q);
        const LLook *l = o && (q == piece || !id) ? look_find(o, q, &of) : nullptr;
        if (l && l->name.find("(whole hero skin)") != std::string::npos) { *whole = true; return o; }
    }
    return id;
}
static void looks_set(const std::string &hero, int piece, uint64_t id) {
    std::string c = "fh_looks " + hero + " " + k_lpieces[piece] + " " + (id ? std::to_string(id) : std::string("off"));
    fhx_cmd(c.c_str());
}
// a look's picture in the box a..b; false = it has none. Some hero skins have no picture of the single piece (a 16 x 16 empty
// one): then the piece's part of the skin's whole figure (200 x 608).
static bool look_figure(ImDrawList *dl, ID3D11ShaderResourceView *s, int w, int h, int piece, ImVec2 a, ImVec2 b) {      // a square of the figure
    float cut = h > w ? (float)w / h : 1.0f, top = h > w ? (piece == 0 ? 0.02f : piece == 1 ? 0.2f : 0.25f) : 0.0f;
    dl->AddImage((ImTextureID)(uintptr_t)s, a, b, ImVec2(0, 1 - top), ImVec2(1, 1 - top - cut));
    return true;
}
static bool look_image(ImDrawList *dl, const LLook &l, int piece, ImVec2 a, ImVec2 b) {
    bool none = false;
    int w = 0, h = 0;
    ID3D11ShaderResourceView *s;
    if (!piece && l.whole) {                      // a skin's helmet: some of the game's pictures show the body without a head
        s = ga_look(l.whole, g_dev, &w, &h, &none);
        if (!s && !none) return true;
        if (s && w > 16) return look_figure(dl, s, w, h, piece, a, b);
    }
    s = ga_look(l.pic, g_dev, &w, &h, &none);
    if (s && w > 16) { dl->AddImage((ImTextureID)(uintptr_t)s, a, b, ImVec2(0, 1), ImVec2(1, 0)); return true; }      // stored bottom row first
    if (!s && !none) return true;                 // still being read
    if (!l.whole) return false;
    s = ga_look(l.whole, g_dev, &w, &h, &none);
    if (!s) return !none;
    if (w <= 16) return false;
    return look_figure(dl, s, w, h, piece, a, b);
}

#include "overlay_ornaments.inc"

static void draw_tool_looks(void) {
    if (g_lk_level > 3) { if (looks_load() && g_lk_hero < (int)g_lh.size()) { draw_tool_ornaments(g_lh[g_lk_hero]); return; } g_lk_level = 0; }
    begin_screen("##fhu_tool", 0.78f);
    ImDrawList *dl = ImGui::GetWindowDrawList();
    bool ready = looks_load();
    const char *desc = nullptr;
    static std::string dbuf;
    if (!ready) g_lk_level = 0;
    if (g_lk_hero >= (int)g_lh.size()) g_lk_level = g_lk_hero = 0;
    if (g_lk_src >= (int)g_lh.size()) g_lk_src = 0;
    int lvl = g_lk_level;
    focus_begin(g_lk_focus[lvl], false);
    if (lvl == 0) {
        page_title(dl, "Mixed looks");
        bool on = ini_get("looks", "mixed_armor", "0") == "1", f;
        int host = fhx_get_setting("looks_host");         // joined a LAN session: 1 the host has it off, 2 on
        if (w_toggle(dl, OX, 228, OW, host == 2 ? "Mixed looks (this session: on, the host decides)" : host == 1 ? "Mixed looks (this session: off, the host decides)" : "Mixed looks", &on, &f)) fhx_cmd(on ? "fh_looks on" : "fh_looks off");
        if (f && host) desc = host == 2 ? "You joined a session: the host has Mixed looks on, so it is on for everyone here, with the pieces each player chose. This switch counts when you host or play alone."
                                         : "You joined a session: the host has Mixed looks off, so everyone has their normal look here. This switch counts when you host or play alone.";
        else if (f) desc = "On = your heroes wear the pieces chosen here. Off = everyone has their normal look back; your choices are kept. Your gear, perks and saves are never changed. When you host a LAN session, your switch counts for every player.";
        if (!ready) {
            text(dl, F_LIST, P(111, 310), txt(0.7f), fhx_in_match() ? "Open this page once in the menus first: it reads the looks from the game there." : "Reading the looks from the game, a few seconds...");
        } else {
            int n = (int)g_lh.size(), base = g_f->n, fr = g_f->cur - base;
            if (fr >= 0 && fr < n) hero_art(dl, g_lh[fr].internal, 1083, 600);
            ScrollView sv = scroll_begin(dl, g_lk_scroll[0], 86, 300, 700, 68 * 9, 68, n, fr >= 0 ? fr : -1);
            for (int i = 0; i < n; i++) {
                if (i < sv.first || i > sv.last) { g_f->n++; continue; }
                int c = 0;
                for (int p = 0; p < LP; p++) c += p != 3 && looks_want(g_lh[i].internal, p) != 0;
                std::string label = g_lh[i].name + (c ? "  *" : "");
                if (w_list_item(dl, 86, scroll_row_y(sv, i), 700, label.c_str())) { g_lk_hero = i; g_lk_level = 1; g_lk_focus[1].cur = 0; }
            }
            scroll_end(sv);
            if (!desc) desc = "Pick the hero to dress (* = wears pieces of other looks).";
        }
        focus_end();
        if (tool_footer(dl, desc, true)) tool_back();
        ImGui::End();
        return;
    }
    const LHero &h = g_lh[g_lk_hero];
    if (lvl == 1) {
        page_title(dl, ("Mixed looks: " + h.name).c_str());
        bool any = false;
        static const int box[6] = { 0, 1, 2, 4, 5, 6 };                // the pictures below the rows: the six single pieces
        for (int p = 0; p < LP; p++) {
            bool whole;
            uint64_t id = looks_worn(h.internal, p, &whole);
            any |= id != 0 || (p == 3 && whole);
            bool f;
            float y = OY - 45 + ORH * p;
            std::string v = id ? look_label(id, p) : p == 3 && whole ? std::string("mixed from single parts") : std::string("normal");
            w_option(dl, OX, y, OW, look_piece_name(h, p).c_str(), v.c_str(), false, 720.0f / 1255.0f, &f);
            bool click = ImGui::IsMouseClicked(0) && ImGui::IsMouseHoveringRect(P(OX, y), P(OX + OW, y + 48));
            if (f && (g_enter || click)) { g_lk_piece = p; g_lk_level = 2; g_lk_focus[2].cur = 0; g_lk_scroll[2].off = 0; fhx_ui_sound(1); }
            if (f && p == 3) desc = "A whole weapon: all three parts of another hero's weapon at once. The moves stay this hero's own. A hand this hero holds nothing in stays empty, so a shield needs a hero with something in the left hand.";
            else if (f && p > 3) desc = "Only this part of the weapon. Parts of different heroes are not made to fit each other, so they can overlap or leave a gap.";
            else if (f && whole) desc = "This skin is one single model, so it dresses the whole hero. Choose another look for a piece to put it over the skin, or the normal piece to take the skin off.";
            else if (f) desc = "Enter to choose whose look this piece has. It shows in the Heroes screen and in your next match; gear stats and perks stay those of the equipped piece.";
        }
        for (int i = 0; i < 6; i++) {
            int p = box[i];
            bool whole;
            uint64_t id = looks_worn(h.internal, p, &whole);
            float bx = OX + 20 + 168 * i, by = OY - 45 + ORH * LP + 84;
            dl->AddRectFilled(P(bx, by), P(bx + 150, by + 150), col(0, 5, 10, 0.45f));
            const LHero *of = nullptr;
            const LLook *l = id ? look_find(id, p, &of) : nullptr;
            if (!l || !look_image(dl, *l, p, P(bx, by), P(bx + 150, by + 150))) text_centered(dl, F_DESC, P(bx + 75, 0).x, P(0, by + 58).y, 140 * g_s, txt(0.5f), l ? l->name.c_str() : "Normal", 2);
            text_centered(dl, F_DESC, P(bx + 75, 0).x, P(0, by + 154).y, 164 * g_s, txt(0.8f), (p < 4 || h.slot[p - 4].empty() ? std::string(p < 4 ? k_lnames[p] : "Part " + std::to_string(p - 3)) : h.slot[p - 4]).c_str(), 1);
        }
        if (w_list_item(dl, OX, OY - 45 + ORH * LP + 8, 480, "Everything normal") && any) fhx_cmd(("fh_looks " + h.internal + " off").c_str());
        if (g_f->cur == g_f->n - 1) desc = "This hero's own armor and weapon for every piece.";
        if (w_list_item(dl, OX + 500, OY - 45 + ORH * LP + 8, 480, "Ornaments")) { g_lk_level = 4; g_lk_focus[4].cur = 0; }
        if (g_f->cur == g_f->n - 1) desc = "Move, turn and resize the hero's ornament, and wear up to four more at the same time, also those of other heroes.";
        focus_end();
        if (tool_footer(dl, desc, true)) g_lk_level = 0;
        ImGui::End();
        return;
    }
    std::string t = h.name + ": " + look_piece_name(h, g_lk_piece);
    if (lvl == 2) {
        page_title(dl, t.c_str());
        bool whole;
        uint64_t id = looks_worn(h.internal, g_lk_piece, &whole);
        const LHero *of = nullptr;
        if (id) look_find(id, g_lk_piece, &of);
        int n = (int)g_lh.size() + 1;
        hero_art(dl, g_f->cur > 0 && g_f->cur < n ? g_lh[g_f->cur - 1].internal : h.internal, 1310, 690);
        ScrollView sv = scroll_begin(dl, g_lk_scroll[2], 86, 250, 700, 68 * 9, 68, n, g_f->cur);
        for (int i = 0; i < n; i++) {
            if (i < sv.first || i > sv.last) { g_f->n++; continue; }
            std::string label = !i ? std::string(g_lk_piece > 2 ? "Normal weapon" : "Normal piece") + (id || (whole && g_lk_piece == 3) ? "" : "  *") : g_lh[i - 1].name + (of == &g_lh[i - 1] ? "  *" : "");
            if (!w_list_item(dl, 86, scroll_row_y(sv, i), 700, label.c_str())) continue;
            if (!i) { if (id || whole) looks_set(h.internal, g_lk_piece, 0); g_lk_level = 1; }
            else {
                g_lk_src = i - 1; g_lk_level = 3; g_lk_focus[3].cur = 0; g_lk_scroll[3].off = 0;
                auto &v = g_lh[g_lk_src].looks[g_lk_piece];
                for (size_t k = 0; k < v.size(); k++) if (v[k].id == id) g_lk_focus[3].cur = (int)k;
            }
        }
        scroll_end(sv);
        focus_end();
        if (tool_footer(dl, g_lk_piece > 2 ? "Whose weapon it is (* = now). Normal weapon = the one from your gear." : "Whose look this piece gets (* = now). Normal piece = the one from your gear.")) g_lk_level = 1;
        ImGui::End();
        return;
    }
    // the looks of one hero for this piece, 6 a row; the arrows move in both directions
    const LHero &s = g_lh[g_lk_src];
    const auto &v = s.looks[g_lk_piece];
    page_title(dl, (g_lk_piece > 3 && !s.slot[g_lk_piece - 4].empty() ? t + " from " + s.name + " (" + s.slot[g_lk_piece - 4] + ")" : t + " of " + s.name).c_str());
    bool whole;
    uint64_t id = looks_worn(h.internal, g_lk_piece, &whole);
    const int COLS = 6, n = (int)v.size();
    const float cw = 206, ch = 206;
    ScrollView sv = scroll_begin(dl, g_lk_scroll[3], OX, 250, cw * COLS, ch * 3 + 50, ch, (n + COLS - 1) / COLS, g_f->cur / COLS);
    int pick = -1;
    for (int i = 0; i < n; i++) {
        int row = i / COLS;
        if (row < sv.first || row > sv.last) { g_f->n++; continue; }
        float x = OX + cw * (i % COLS), y = scroll_row_y(sv, row);
        ImVec2 a = P(x + 4, y + 4), b = P(x + cw - 4, y + ch - 4);
        char bid[24];
        snprintf(bid, sizeof(bid), "##look%d", i);
        bool hov, clicked = hit_area(bid, a, b, &hov), sel = focus_take(hov, clicked);
        dl->AddRectFilled(a, b, col(0, 5, 10, 0.45f));
        if (!look_image(dl, v[i], g_lk_piece, a, b)) {
            std::string nm = v[i].name.empty() ? "Look " + std::to_string(i + 1) : v[i].name;
            text_centered(dl, F_DESC, (a.x + b.x) * 0.5f, a.y + 70 * g_s, 180 * g_s, txt(0.7f), nm.c_str());
        }
        if (v[i].id == id) dl->AddRect(a, b, IM_COL32(203, 187, 142, 255), 0, 0, 3 * g_s);       // worn now: gold
        if (sel) focus(dl, a, b, pulse(0, i));
        if (clicked || (sel && g_enter)) pick = i;
    }
    scroll_end(sv);
    Focus &f = *g_f;
    if (n) {
        int c = f.cur, o = c;
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, true) && c > 0) c--;
        if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, true) && c < n - 1) c++;
        if (ImGui::IsKeyPressed(ImGuiKey_UpArrow, true) && c >= COLS) c -= COLS;
        if (ImGui::IsKeyPressed(ImGuiKey_DownArrow, true) && c / COLS < (n - 1) / COLS) c = (std::min)(c + COLS, n - 1);
        if (c >= n) c = n - 1;
        f.cur = c;
        if (c != o) fhx_ui_sound(0);
        const LLook &l = v[o < n ? o : n - 1];                   // the one drawn as focused this frame
        dl->AddRectFilled(P(1359, 250), P(1822.5f, 713.5f), col(0, 5, 10, 0.6f));
        if (!look_image(dl, l, g_lk_piece, P(1359, 250), P(1822.5f, 713.5f))) text_centered(dl, F_DESC, P(1590, 0).x, P(0, 470).y, 400 * g_s, txt(0.5f), "No picture");
        text_centered(dl, F_LIST, P(1590, 0).x, P(0, 730).y, 450 * g_s, txt(), l.name.empty() ? ("Look " + std::to_string(o + 1)).c_str() : l.name.c_str(), 2);
        dbuf = std::to_string(o + 1) + " of " + std::to_string(n) + (l.id == id ? ", worn now" : "") +
               (l.name.find("(whole hero skin)") != std::string::npos ? ".  One single model: Enter = wear the whole skin (all three pieces)." : ".  Enter = wear it.");
        desc = dbuf.c_str();
    } else desc = "This hero has no looks for this piece.";
    if (tool_footer(dl, desc)) g_lk_level = 2;
    else if (pick >= 0) {
        looks_set(h.internal, g_lk_piece, v[pick].id);
        fhx_ui_sound(1);
        g_lk_level = 1;
        if (ini_get("looks", "mixed_armor", "0") != "1") tool_note("Chosen, but Mixed looks is off: switch it on on this page's first screen.");
    }
    ImGui::End();
}
