// The Modifiers page (included by overlay_tool.inc): every modifier of the game with its own icon, its strength in boxes, for whom; and the row for one modifier that the quest editor's lists use too.
extern "C" {
int fhx_mods_get(int i, unsigned long long *id, int *level, int *who, char *target, int n);     // the i-th of the list (fh_mods); level 1-3, who: 0 everyone 1 players 2 bots 3 team 1 4 team 2 5 a player 6 team 3 7 team 4
int fhx_presets(char *buf, int n);                                                              // the presets' names, one a line
int fhx_mods_have(int i, unsigned long long *id, int *level);                                    // the i-th the player has on in this match
}

static const float MOD_RH = 60;
// one modifier: icon, name, its kind in small letters, and a box for each state (the first is "off"). Left / Right or a click on a box: the new state; Enter or a click on the rest: on (the state before the
// last "off", else the second) or off. Returns the new state, -1 = as it was
static int w_mod_row(ImDrawList *dl, float x, float y, float w, uint64_t id, const char *title, const char *kind, const char *const *states, int n, int cur, bool *focused) {
    ImVec2 a = P(x, y), b = P(x + w, y + MOD_RH - 6);
    char bid[24];
    snprintf(bid, sizeof(bid), "##mr%d", g_f->n);
    bool hov, clicked = hit_area(bid, a, b, &hov), sel = focus_take(hov, clicked);
    if (focused) *focused = sel;
    opt_row_base(dl, a, b, sel);
    bool on = cur > 0, bad = !_stricmp(kind, "Drawback");
    draw_icon(dl, id, x + 10, y + 1, 52, on || sel ? 1.0f : 0.55f, on ? cur - (n - 4) : 1);
    text(dl, F_LABEL, P(x + 78, y + 7), col(255, 255, 255, on ? 1.0f : sel ? 0.9f : 0.6f), fit_text(F_LABEL, title, 420).c_str());
    std::string k = upper(kind);
    text(dl, F_CAT, P(x + 520, y + 17), bad ? C_DRAWBACK : C_BUFF, k.c_str());
    const float bw = 88, gap = 6, bx0 = x + w - 16 - n * bw - (n - 1) * gap;
    int pick = -1;
    for (int i = 0; i < n; i++) {
        float bx = bx0 + i * (bw + gap);
        ImVec2 p0 = P(bx, y + 11), p1 = P(bx + bw, y + 43);
        bool over = hov && ImGui::IsMouseHoveringRect(p0, p1, false), set = i == cur;
        if (set) dl->AddRectFilled(p0, p1, i ? col(255, 255, 255, 0.95f) : col(255, 255, 255, 0.22f));
        else { dl->AddRectFilled(p0, p1, col(0, 5, 10, 0.45f)); dl->AddRect(p0, p1, col(255, 255, 255, over ? 0.9f : 0.22f), 0, 0, 1.5f * g_s); }
        ImVec2 m = measure(F_CAT, states[i]);
        text(dl, F_CAT, ImVec2((p0.x + p1.x - m.x) * 0.5f, (p0.y + p1.y - m.y) * 0.5f), set && i ? IM_COL32(10, 16, 22, 255) : col(255, 255, 255, set || over ? 1.0f : 0.55f), states[i]);
        if (over && clicked) pick = i;
    }
    if (pick >= 0) { if (pick == cur) return -1; fhx_ui_sound(1); return pick; }
    if (clicked || (sel && g_enter)) { fhx_ui_sound(1); return on ? 0 : 1; }
    if (sel && ImGui::IsKeyPressed(ImGuiKey_LeftArrow, true) && cur > 0) { fhx_ui_sound(0); return cur - 1; }
    if (sel && ImGui::IsKeyPressed(ImGuiKey_RightArrow, true) && cur + 1 < n) { fhx_ui_sound(0); return cur + 1; }
    return -1;
}
// the box on the right, instead of the TIPS: the modifier big, with what it does; and in a match what the player has on now
static void mod_box(ImDrawList *dl, uint64_t id, int level, const char *title, const char *kind, const char *desc, bool on_you = true) {
    const float x0 = 1359, x1 = 1822.5f, cx = (x0 + x1) * 0.5f;
    dl->AddRectFilledMultiColor(P(x0, 292.5f), P(x1, 897), col(0, 0, 0, 1.0f), col(0, 0, 0, 1.0f), col(0, 0, 0, 0.45f), col(0, 0, 0, 0.45f));
    if (title && title[0]) {
        draw_icon(dl, id, cx - 64, 306, 128, 1.0f, level);
        float y = (text_centered(dl, F_CARD, P(cx, 0).x, P(0, 444).y, 430 * g_s, IM_COL32_WHITE, upper(title).c_str(), 2) - g_oy) / g_s;
        y = (text_centered(dl, F_CAT, P(cx, 0).x, P(0, y + 4).y, 430 * g_s, !_stricmp(kind, "Drawback") ? C_DRAWBACK : C_BUFF, upper(kind).c_str(), 1) - g_oy) / g_s;
        dl->AddRectFilled(P(cx - 40, y + 10), P(cx + 40, y + 12), col(178, 181, 178, 0.7f));
        text_lines(dl, F_VALUE, x0 + 20, y + 26, x1 - x0 - 40, 29, col(255, 255, 255, 0.7f), desc);
    }
    if (!on_you || !fhx_in_match()) return;
    text(dl, F_CARD, P(x0 + 20, 690), IM_COL32(255, 255, 233, 255), "ON YOU NOW");
    int n = 0, lv;
    unsigned long long mid;
    for (; n < 24 && fhx_mods_have(n, &mid, &lv); n++) {
        float ix = x0 + 18 + (n % 8) * 54, iy = 722 + (n / 8) * 58;
        draw_icon(dl, mid, ix, iy, 50, 1.0f, lv);
    }
    if (!n) text(dl, F_VALUE, P(x0 + 20, 724), col(255, 255, 255, 0.5f), "None");
}

static int g_mp_who, g_mp_show;
static std::string g_mp_preset;
static void draw_tool_mods(void) {
    static const char *const who_word[] = { "all", "players", "bots", "team1", "team2" };
    static const int who_num[] = { 0, 1, 2, 3, 4 };
    static const char *const states[] = { "OFF", "I", "II", "III" };
    load_mods();
    bool was_editing = g_edit_row >= 0;
    g_focus_frozen = was_editing;
    ImDrawList *dl = tool_begin("Modifiers", TOOL_MODS);
    const char *desc = nullptr;
    const int may = fhx_can_change_mods();             // 2 = joined and the host allows it: only your own
    bool f, can = may != 0;
    if (may == 2) g_mp_who = 5;
    std::string me = fhx_player_name() && fhx_player_name()[0] ? fhx_player_name() : "Gamer0", nv, cmd;
    // whose modifiers these are, which ones are shown, the presets
    const std::vector<std::string> whos = { "Everyone", "All players", "All bots", "Team 1", "Team 2", "Only you" };
    std::string c = w_choice_row(dl, OX, OY, OW, "For", whos[g_mp_who], false, whos, &f);
    for (size_t i = 0; i < whos.size(); i++) if (c == whos[i]) g_mp_who = (int)i;
    if (f) desc = "Whose modifiers the list below shows and changes. Everyone, the bots and you can each have others.";
    const std::vector<std::string> kinds = { "All", "Only what is on", "Offensive", "Defensive", "Buff", "Special", "Drawback" };
    c = w_choice_row(dl, OX, OY + 53, OW, "Show", kinds[g_mp_show], false, kinds, &f);
    for (size_t i = 0; i < kinds.size(); i++) if (c == kinds[i]) g_mp_show = (int)i;
    if (f) desc = "Which modifiers the list shows.";
    std::vector<std::string> presets;
    {
        static char pb[4096];
        static ULONGLONG at;
        if (GetTickCount64() - at > 1500) { at = GetTickCount64(); fhx_presets(pb, sizeof(pb)); }
        for (const char *p = pb; *p;) { const char *e = strchr(p, '\n'); size_t k = e ? (size_t)(e - p) : strlen(p); if (k) presets.push_back(std::string(p, k)); p = e ? e + 1 : p + k; }
    }
    if (presets.empty()) { w_option(dl, OX, OY + 106, OW, "Load a preset", "There are none yet", false, 720.0f / 1255.0f, &f); }
    else {
        c = w_choice_row(dl, OX, OY + 106, OW, "Load a preset", g_mp_preset, false, presets, &f);
        if (!c.empty()) { if (may == 1) { g_mp_preset = c; fhx_cmd(("fh_mods load " + c).c_str()); } else fhx_ui_sound(0); }
    }
    if (f) desc = "Puts one of your saved lists in place of this one (FHUnchained\\mod_presets, the same as in OfflineTool).";
    if (w_text_row(dl, OX, OY + 159, OW, "Save as a preset", "", "Enter a name", &nv) && !nv.empty()) { fhx_cmd(("fh_mods save " + nv).c_str()); g_mp_preset = nv; tool_note("Saved as " + nv + "."); }
    if (g_f->cur == g_f->n - 1) desc = "Saves the whole list, for everyone it is for. Enter, a name, Enter.";
    // what is on for them
    auto level_of = [&](uint64_t id) {
        unsigned long long i; int lv, w, r = 0; char t[48];
        if (may == 2) { for (int k = 0; fhx_mods_have(k, &i, &lv); k++) if (i == id) return lv; return 0; }
        for (int k = 0; fhx_mods_get(k, &i, &lv, &w, t, sizeof(t)); k++) if (i == id && (g_mp_who < 5 ? w == who_num[g_mp_who] : w == 5 && !_stricmp(t, me.c_str()))) r = lv;
        return r;
    };
    auto put = [&](const ModInfo &m, int lv, int was) {
        std::string who = g_mp_who < 5 ? who_word[g_mp_who] : "for " + me;
        if (was) fhx_cmd(("fh_mods remove " + m.title + " " + who).c_str());
        if (lv) fhx_cmd(("fh_mods add " + m.title + " " + std::to_string(lv) + " " + who).c_str());
    };
    static const char *const order[] = { "Offensive", "Defensive", "Buff", "Special", "Drawback" };
    std::vector<std::pair<const ModInfo *, int>> rows;
    for (const char *k : order)
        for (auto &m : g_allmods) {
            if (_stricmp(m.category.c_str(), k)) continue;
            int lv = level_of(strtoull(m.id.c_str(), nullptr, 10));
            if (g_mp_show == 0 || (g_mp_show == 1 && lv) || (g_mp_show > 1 && !_stricmp(kinds[g_mp_show].c_str(), k))) rows.push_back({ &m, lv });
        }
    const float ly = OY + 224, lh = MOD_RH * 6.3f;
    int base = g_f->n, n = (int)rows.size(), cur = g_f->cur - base;
    ScrollView sv = scroll_begin(dl, g_tool_scroll[TOOL_MODS], OX, ly, OW, lh, MOD_RH, n, cur >= 0 && cur < n ? cur : -1);
    const ModInfo *shown = nullptr;
    int shown_lv = 1;
    for (int i = 0; i < n; i++) {
        if (i < sv.first || i > sv.last) { g_f->n++; continue; }
        const ModInfo &m = *rows[i].first;
        int lv = rows[i].second, ns = w_mod_row(dl, OX, scroll_row_y(sv, i), OW, strtoull(m.id.c_str(), nullptr, 10), m.title.c_str(), m.category.c_str(), states, 4, lv, &f);
        bool every = false;
        if (f) {
            shown = &m; shown_lv = lv;
            if (!g_focus_frozen)
                for (int k = 0; k < 4; k++)
                    if (ImGui::IsKeyPressed((ImGuiKey)(ImGuiKey_0 + k), false) || ImGui::IsKeyPressed((ImGuiKey)(ImGuiKey_Keypad0 + k), false)) { ns = k; every = ImGui::GetIO().KeyShift; }
            desc = "Left / Right or a click: its strength. Keys 1 2 3 and 0, with Shift for all that are on.";
        }
        if (ns < 0 || (ns == lv && !every)) continue;
        if (!can) { fhx_ui_sound(0); tool_note("Only the host can change modifiers in this match."); continue; }
        g_mp_preset.clear();
        if (every) { for (auto &r : rows) if (r.second && r.second != ns) put(*r.first, ns, r.second); }
        else put(m, ns, lv);
    }
    scroll_end(sv);
    if (!n) text(dl, F_LIST, P(OX + 39, ly + 14), txt(0.6f), g_mp_show == 1 ? "Nothing is on for them." : "The list of modifiers is missing (FHUnchained\\tools).");
    mod_box(dl, shown ? strtoull(shown->id.c_str(), nullptr, 10) : 0, shown_lv, shown ? shown->title.c_str() : "", shown ? shown->category.c_str() : "", shown ? shown->desc.c_str() : "");
    focus_end();
    g_tf_reset_what = "(every modifier off, for everyone)";
    bool back = tool_footer(dl, desc);
    if (g_tf_hit == 2) { if (may == 1) { fhx_cmd("fh_mods clear"); g_mp_preset.clear(); tool_note("Every modifier is off."); } }
    g_focus_frozen = false;
    if (back && !was_editing) tool_back();
    ImGui::End();
}
