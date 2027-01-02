// Ornaments of a hero (included by overlay_looks.inc, part of Mixed looks): the one he wears moved, turned and resized, and up to four more, also other heroes'.
// Pages (g_lk_level): 4 the five places, 5 one of them, 6 the pictures to choose from. The list: ornaments_list.txt (fh_ornament list writes it), the choices: save\ornaments.ini (fh_ornament).
struct OKind { int no; std::string name; uint64_t pic, heroes; };
static std::vector<OKind> g_ok;
static bool g_ok_asked, g_ok_all;
static ULONGLONG g_ok_try;
static int g_or_no;
struct OVal { uint64_t id; int v[7]; };
static const char *const k_ofield[7] = { "x", "y", "z", "size", "turn", "tilt", "roll" };
static bool orn_load(void) {
    if (!g_ok.empty()) return true;
    if (!g_ok_asked) { g_ok_asked = true; fhx_cmd("fh_ornament list"); g_ok_try = GetTickCount64(); return false; }      // once in a session: the names are in the game's language
    if (GetTickCount64() - g_ok_try < 700) return false;
    g_ok_try = GetTickCount64();
    char p[MAX_PATH];
    fhx_mod_file(p, "ornaments_list.txt");
    for (auto &l : tool_read_lines(p)) {                     // number|name|picture|heroes, bits|kind
        size_t a = l.find('|'), b = a == std::string::npos ? a : l.find('|', a + 1), c = b == std::string::npos ? b : l.find('|', b + 1), d = c == std::string::npos ? c : l.find('|', c + 1);
        if (d == std::string::npos) continue;
        g_ok.push_back({ atoi(l.c_str()), l.substr(a + 1, b - a - 1), strtoull(l.c_str() + b + 1, nullptr, 10), strtoull(l.c_str() + c + 1, nullptr, 16) });
    }
    return !g_ok.empty();
}
static const OVal &orn_val(const std::string &hero, int no) {
    static OVal v[6]; static std::string of; static ULONGLONG at;
    if (of != hero || GetTickCount64() - at > 100) {
        char p[MAX_PATH], t[120], k[4];
        of = hero; at = GetTickCount64(); fhx_mod_file(p, "save\\ornaments.ini");
        for (int i = 0; i < 6; i++) {
            OVal o = { 0, { 0, 0, 0, 100, 0, 0, 0 } }; unsigned long long id;
            snprintf(k, sizeof(k), "%d", i);
            GetPrivateProfileStringA(hero.c_str(), k, "", t, sizeof(t), p);
            if (sscanf(t, "%llu,%d,%d,%d,%d,%d,%d,%d", &id, &o.v[0], &o.v[1], &o.v[2], &o.v[3], &o.v[4], &o.v[5], &o.v[6]) == 8) o.id = id;
            v[i] = o;
        }
    }
    return v[no];
}
static const OKind *orn_kind(uint64_t id) { int k = fhx_ornament_kind(id); for (auto &o : g_ok) if (o.no == k) return &o; return nullptr; }
static void orn_cmd(const LHero &h, int no, const std::string &rest) { fhx_cmd(("fh_ornament " + h.internal + " " + std::to_string(no) + " " + rest).c_str()); }
static std::string orn_state(const OVal &v, int no) {
    bool moved = v.v[3] != 100; for (int i = 0; i < 7; i++) if (i != 3 && v.v[i]) moved = true;
    no %= 5;                                                // 0 the equipped one, 5 the helmet: only moved
    const OKind *k = no ? orn_kind(v.id) : nullptr;
    return std::string(!no ? (moved ? "changed" : "as it is") : !v.id ? "none" : k ? k->name.c_str() : "chosen") + (no && v.id && moved ? "  (changed)" : "");
}
static void draw_tool_ornaments(const LHero &h) {
    const int lvl = g_lk_level;
    const float w = 800;                                    // narrower than the other pages: the hero stays visible next to it
    begin_screen("##fhu_tool", lvl == 6 ? 0.78f : 0.3f);
    ImDrawList *dl = ImGui::GetWindowDrawList();
    const char *desc = nullptr;
    static std::string dbuf;
    const bool ready = orn_load();
    focus_begin(g_lk_focus[lvl], false);
    if (lvl == 4) {
        page_title(dl, ("Ornaments: " + h.name).c_str());
        for (int i = 0; i < 6; i++) {
            bool f; float y = OY + ORH * i;
            std::string label = i == 5 ? std::string("Helmet") : !i ? std::string("Equipped ornament") : "Extra ornament " + std::to_string(i);
            w_option(dl, OX, y, w, label.c_str(), orn_state(orn_val(h.internal, i), i).c_str(), false, 330.0f / 800.0f, &f);
            bool click = ImGui::IsMouseClicked(0) && ImGui::IsMouseHoveringRect(P(OX, y), P(OX + w, y + 48));
            if (f) desc = i == 5 ? "The helmet of this hero: move it, turn it, make it bigger or smaller. Chest and arms cannot be moved, they bend with the body." : !i ? "The ornament chosen in the game's own menu: move it, turn it, make it bigger or smaller." : "One more at the same time, from any hero. Shows on the hero in the Heroes screen at once, otherwise in the next match.";
            if (f && (g_enter || click)) { g_or_no = i; g_lk_level = i % 5 && !orn_val(h.internal, i).id ? 6 : 5; g_lk_focus[5].cur = 0; g_lk_focus[6].cur = 0; g_lk_scroll[3].off = 0; fhx_ui_sound(1); }
        }
        focus_end();
        if (tool_footer(dl, desc)) g_lk_level = 1;
        ImGui::End();
        return;
    }
    const OVal v = orn_val(h.internal, g_or_no);
    if (lvl == 5) {
        page_title(dl, (h.name + ": " + (g_or_no == 5 ? std::string("helmet") : !g_or_no ? std::string("equipped ornament") : "extra ornament " + std::to_string(g_or_no))).c_str());
        struct R { const char *label; int f, step, lo, hi; const char *help; };
        static const R rows[] = {
            { "Up", 2, 5, -500, 500, "In millimetres, also below 0. Hold Shift for big steps." }, { "Sideways", 0, 5, -500, 500, "In millimetres, also below 0. Hold Shift for big steps." },
            { "Forward", 1, 5, -500, 500, "In millimetres, also below 0. Hold Shift for big steps." }, { "Size", 3, 5, 10, 300, "In percent of its normal size." },
            { "Turn", 4, 5, -180, 180, "In degrees." }, { "Tilt", 5, 5, -180, 180, "In degrees." }, { "Roll", 6, 5, -180, 180, "In degrees." } };
        float y = OY - 45; bool f;
        if (g_or_no % 5) {
            const OKind *k = orn_kind(v.id);
            w_option(dl, OX, y, w, "Ornament", k ? k->name.c_str() : v.id ? "chosen" : "none", false, 330.0f / 800.0f, &f);
            bool click = ImGui::IsMouseClicked(0) && ImGui::IsMouseHoveringRect(P(OX, y), P(OX + w, y + 48));
            if (f) desc = "Enter: choose another one.";
            if (f && (g_enter || click)) { g_lk_level = 6; g_lk_scroll[3].off = 0; g_lk_focus[6].cur = 0; fhx_ui_sound(1); }
            y += ORH;
        }
        for (const R &r : rows) {
            int x = v.v[r.f], d = w_slider(dl, OX, y, w, r.label, std::to_string(x).c_str(), (float)(x - r.lo) / (r.hi - r.lo), &f);
            if (f) desc = r.help;
            if (d) { x += d * r.step * (ImGui::GetIO().KeyShift ? 10 : 1); x = x < r.lo ? r.lo : x > r.hi ? r.hi : x; orn_cmd(h, g_or_no, std::string(k_ofield[r.f]) + " " + std::to_string(x)); }
            y += ORH;
        }
        if (w_list_item(dl, OX, y + 8, 390, "As it was made")) orn_cmd(h, g_or_no, "reset");
        if (g_f->cur == g_f->n - 1) desc = "Place, size and turns back to normal.";
        if (g_or_no % 5) {
            if (w_list_item(dl, OX + 410, y + 8, 390, "Take it off")) { orn_cmd(h, g_or_no, "off"); g_lk_level = 4; }
            if (g_f->cur == g_f->n - 1) desc = "This ornament is gone.";
        }
        focus_end();
        if (tool_footer(dl, desc)) g_lk_level = 4;
        ImGui::End();
        return;
    }
    // the pictures, 6 a row: this hero's or everybody's
    page_title(dl, (h.name + ": extra ornament " + std::to_string(g_or_no)).c_str());
    const int me = fhx_looks_hero(h.internal.c_str());
    std::vector<const OKind *> L;
    for (auto &o : g_ok) if (g_ok_all || (me >= 0 && (o.heroes >> me & 1))) L.push_back(&o);
    const int COLS = 6, n = (int)L.size(), worn = v.id ? fhx_ornament_kind(v.id) : -1;
    const float cw = 206, ch = 206;
    ScrollView sv = scroll_begin(dl, g_lk_scroll[3], OX, 250, cw * COLS, ch * 3 + 50, ch, (n + COLS - 1) / COLS, g_f->cur / COLS);
    int pick = -1;
    for (int i = 0; i < n; i++) {
        int row = i / COLS;
        if (row < sv.first || row > sv.last) { g_f->n++; continue; }
        float x = OX + cw * (i % COLS), y = scroll_row_y(sv, row);
        ImVec2 a = P(x + 4, y + 4), b = P(x + cw - 4, y + ch - 4);
        char bid[24]; snprintf(bid, sizeof(bid), "##orn%d", i);
        bool hov, clicked = hit_area(bid, a, b, &hov), sel = focus_take(hov, clicked);
        LLook l; l.id = l.whole = 0; l.pic = L[i]->pic; l.name = L[i]->name;
        dl->AddRectFilled(a, b, col(0, 5, 10, 0.45f));
        if (!look_image(dl, l, 0, a, b)) text_centered(dl, F_DESC, (a.x + b.x) * 0.5f, a.y + 70 * g_s, 180 * g_s, txt(0.7f), l.name.c_str());
        if (L[i]->no == worn) dl->AddRect(a, b, IM_COL32(203, 187, 142, 255), 0, 0, 3 * g_s);
        if (sel) focus(dl, a, b, pulse(0, i));
        if (clicked || (sel && g_enter)) pick = i;
    }
    scroll_end(sv);
    if (n) {
        Focus &f = *g_f;
        int c = f.cur, o = c;
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, true) && c > 0) c--;
        if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, true) && c < n - 1) c++;
        if (ImGui::IsKeyPressed(ImGuiKey_UpArrow, true) && c >= COLS) c -= COLS;
        if (ImGui::IsKeyPressed(ImGuiKey_DownArrow, true) && c / COLS < (n - 1) / COLS) c = (std::min)(c + COLS, n - 1);
        if (c >= n) c = n - 1;
        f.cur = c;
        if (c != o) fhx_ui_sound(0);
        LLook l; const OKind *k = L[o < n ? o : n - 1]; l.id = l.whole = 0; l.pic = k->pic; l.name = k->name;
        dl->AddRectFilled(P(1359, 250), P(1822.5f, 713.5f), col(0, 5, 10, 0.6f));
        if (!look_image(dl, l, 0, P(1359, 250), P(1822.5f, 713.5f))) text_centered(dl, F_DESC, P(1590, 0).x, P(0, 470).y, 400 * g_s, txt(0.5f), "No picture");
        text_centered(dl, F_LIST, P(1590, 0).x, P(0, 730).y, 450 * g_s, txt(), k->name.c_str(), 2);
        dbuf = std::to_string(o + 1) + " of " + std::to_string(n) + (me >= 0 && !(k->heroes >> me & 1) ? ".  Made for other heroes: move it until it fits.  Enter = wear it." : ".  Enter = wear it.");
        desc = dbuf.c_str();
    } else desc = ready ? "No ornaments." : "Reading the ornaments from the game...";
    focus_end();
    g_tf_apply = g_ok_all ? "This hero's" : "All ornaments";       // key 1
    if (tool_footer(dl, desc)) g_lk_level = v.id ? 5 : 4;
    else if (g_tf_hit == 3) { g_ok_all = !g_ok_all; g_lk_focus[6].cur = 0; g_lk_scroll[3].off = 0; }
    else if (pick >= 0) {
        orn_cmd(h, g_or_no, "id " + std::to_string(L[pick]->no));
        fhx_ui_sound(1);
        g_lk_level = 5; g_lk_focus[5].cur = 1;
        if (ini_get("looks", "mixed_armor", "0") != "1") tool_note("Chosen, but Mixed looks is off: switch it on on the first page of Mixed looks.");
    }
    ImGui::End();
}
