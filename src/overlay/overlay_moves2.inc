// overlay_moves2.inc (included by overlay_tool.inc, 2027-01): the move editor's newer parts in the game, like OfflineTool's
// MovesMore.cs: private copies of whole moves (values of their own), moves on a button, whole movesets, undo after saving, the
// list of every change, profiles. The lines are explained there and in src/moves/movecopy.c, movelink.c.

// ---------------------------------------------------------------- history and profiles: every movesets file in one text
// (the same files as OfflineTool: movesets\history\<n>.txt + at.txt, movesets\profiles\<name>.txt)
static std::string mset_norm(std::string t) {
    std::string r;
    for (char c : t) if (c != '\r') r += c;
    while (!r.empty() && r.back() == '\n') r.pop_back();
    return r;
}
static std::string file_text(const std::string &path) {
    std::string s; char b[8192]; size_t n;
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return s;
    while ((n = fread(b, 1, sizeof(b), f)) > 0) s.append(b, n);
    fclose(f);
    if (!s.compare(0, 3, "\xEF\xBB\xBF")) s.erase(0, 3);
    return s;
}
static bool file_put(const std::string &path, const std::string &text) {
    std::string tmp = path + ".tmp";
    FILE *f = fopen(tmp.c_str(), "wb");
    if (!f) return false;
    bool ok = fwrite(text.data(), 1, text.size(), f) == text.size();
    fclose(f);
    return ok && MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}
static std::string base_name(const std::string &p) { size_t k = p.rfind('\\'); return k == std::string::npos ? p : p.substr(k + 1); }
static std::vector<std::string> mset_files(void) {
    auto r = tool_files();
    r.erase(std::remove_if(r.begin(), r.end(), [](const std::string &p) { return !_stricmp(base_name(p).c_str(), "movenames_extra.txt"); }), r.end());
    std::sort(r.begin(), r.end(), [](const std::string &a, const std::string &b) { return _stricmp(a.c_str(), b.c_str()) < 0; });
    return r;
}
static std::string mset_state(void) {
    std::string s = "# For Honor Unchained moveset\n";
    for (auto &p : mset_files()) { std::string t = mset_norm(file_text(p)); if (!t.empty()) s += "# file " + base_name(p) + "\n" + t + "\n"; }
    return s;
}
static void mset_put(const std::string &state) {
    std::map<std::string, std::string> want;
    std::string cur, s = mset_norm(state) + "\n";
    for (size_t a = 0; a < s.size();) {
        size_t e = s.find('\n', a); std::string l = s.substr(a, e - a); a = e + 1;
        if (!l.compare(0, 7, "# file ")) {
            cur = tool_safe_name(l.substr(7).substr(l.substr(7).find_last_of("\\/") == std::string::npos ? 0 : l.substr(7).find_last_of("\\/") + 1));
            while (!cur.empty() && cur.back() == ' ') cur.pop_back();
            if (cur.size() < 5 || _stricmp(cur.c_str() + cur.size() - 4, ".txt") || !_stricmp(cur.c_str(), "movenames_extra.txt")) cur = "shared.txt";
            continue;
        }
        if (cur.empty()) { if (!l.compare(0, 28, "# For Honor Unchained movese") || l.find_first_not_of(" \t") == std::string::npos) continue; cur = "shared.txt"; }
        want[cur] += l + "\n";
    }
    for (auto &p : mset_files()) { bool keep = false; for (auto &w : want) keep |= !_stricmp(w.first.c_str(), base_name(p).c_str()); if (!keep) DeleteFileA(p.c_str()); }
    for (auto &w : want) {
        std::string p = tool_movesets_dir() + "\\" + w.first, t = mset_norm(w.second), crlf;
        if (mset_norm(file_text(p)) == t) continue;
        for (char c : t) { if (c == '\n') crlf += '\r'; crlf += c; }
        file_put(p, crlf + "\r\n");
    }
}
static std::string hist_dir(void) { return tool_movesets_dir() + "\\history"; }
static std::string hist_file(int n) { char b[16]; snprintf(b, sizeof(b), "\\%04d.txt", n); return hist_dir() + b; }
static int hist_at(void) { return atoi(file_text(hist_dir() + "\\at.txt").c_str()); }
static void hist_set(int n) { file_put(hist_dir() + "\\at.txt", std::to_string(n)); }
static bool there(const std::string &p) { return GetFileAttributesA(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
// the state now, if it isn't the last one. what: the change just made; the same value changed again within 3 s is one step
static void hist_note(const std::string &what) {
    std::string s = mset_state();
    int n = hist_at();
    if (n && mset_norm(file_text(hist_file(n))) == mset_norm(s)) { if (what.empty()) g_hist_last.clear(); return; }
    CreateDirectoryA(hist_dir().c_str(), nullptr);
    bool again = !what.empty() && what == g_hist_last && GetTickCount64() - g_hist_time < 3000 && n > 1;
    g_hist_last = what; g_hist_time = GetTickCount64();
    if (again) { file_put(hist_file(n), s); return; }
    for (int i = n + 1; there(hist_file(i)); i++) DeleteFileA(hist_file(i).c_str());
    file_put(hist_file(n + 1), s);
    DeleteFileA(hist_file(n + 1 - 200).c_str());
    hist_set(n + 1);
}
static bool hist_can(int by) { int n = hist_at() + by; return n > 0 && there(hist_file(n)); }
static void hist_step(int by) {
    if (by < 0) hist_note();
    int n = hist_at() + by;
    if (n < 1 || !there(hist_file(n))) { tool_note(by < 0 ? "There is nothing to undo." : "There is nothing to redo."); return; }
    mset_put(file_text(hist_file(n)));
    hist_set(n);
    tool_load_edits(true);
    fhx_cmd("fh_move reload");
    tool_note(std::string(by < 0 ? "The last change is undone" : "The change is back") + " (" + std::to_string(g_tedit.size()) + " change(s) now).");
}

// ---------------------------------------------------------------- private copies
static bool tool_is_copy(const std::string &id) { return id.size() == 16 && (id[0] == 'c' || id[0] == 'a'); }
static unsigned long long tool_num(const std::string &id) { return strtoull(id.c_str(), nullptr, 16); }
static std::string tool_hex(unsigned long long v) { char b[20]; snprintf(b, sizeof(b), "%llx", v); return b; }
static std::string tool_copy_id(const std::string &move) { return tool_hex(0xC000000000000000ull | (tool_num(move) & 0x3FFFFFFFFull)); }
static std::string tool_sub_id(const std::string &copy, const std::string &rec) { return tool_hex(tool_num(copy) | ((tool_num(rec) & 0x3FFFFFFull) << 34)); }
static std::string tool_base_id(const std::string &id) { return tool_is_copy(id) ? tool_hex(tool_num(id) & 0x3FFFFFFFFull) : id; }
static std::string tool_edit(const std::string &key) { auto e = g_tedit.find(key); return e == g_tedit.end() ? std::string() : e->second; }
static const TMove *tool_move(const std::string &id) { auto t = g_tm.find(id); return t == g_tm.end() ? nullptr : &t->second; }
static const THero *tool_hero_of(const std::string &id) { for (auto &h : g_th) for (auto &o : h.own) if (o == id) return &h; return nullptr; }
static std::string tool_label(const std::string &id) { const THero *h = tool_hero_of(id); const TMove *m = tool_move(id); return (h ? h->name + " " : std::string()) + (m ? m->name : id); }
static const TMove *tool_copy_src(const std::string &copy) { auto w = tool_words(tool_edit("copy|" + copy)); return w.empty() ? nullptr : tool_move(w[0]); }
static bool tool_copy_has(const std::string &copy, const char *word) { for (auto &w : tool_words(tool_edit("copy|" + copy))) if (w == word) return true; return false; }
static std::unordered_map<std::string, std::string> g_virt;       // copy id -> the move its entry in g_tm was made from
static const TMove *tool_virtual(const std::string &id, const TMove &src, bool sub) {
    if (g_virt[id] != src.id) {
        TMove v = src; v.id = id; v.ab.clear();
        auto a = g_ta.find(src.ab);
        if (!sub && a != g_ta.end()) { TAb ab = a->second; v.ab = "a" + id.substr(1); g_ta[v.ab] = ab; }
        g_tm[id] = v; g_virt[id] = src.id;
    }
    return tool_move(id);
}
// A hero with another hero's whole moveset: the pages show that one's moves, and what is changed on them counts only for the hero (a
// private copy, made with the first change: "copy", "replace .. for"), like OfflineTool
static const THero *tool_set_hero(const THero &h) { std::string s = tool_edit("set|" + h.set); if (!s.empty()) for (auto &x : g_th) if (x.set == s && &x != &h) return &x; return nullptr; }
static const THero &tool_list(const THero &h) { const THero *s = tool_set_hero(h); return s ? *s : h; }
static std::string tool_row_key(const THero &h, const std::string &id) { return tool_set_hero(h) ? "rfor|" + id + "|" + h.set : "repl|" + id; }
static std::string tool_row_line(const THero &h, const std::string &id, const std::string &src) { return "replace " + id + " " + src + (tool_set_hero(h) ? " for " + h.set : ""); }
static std::string tool_free_copy(void) { for (unsigned long long n = 0x3F0000001ull;; n++) { std::string c = tool_copy_id(tool_hex(n)); if (!g_tedit.count("copy|" + c)) return c; } }
static std::string tool_row_copy(const THero &h, const std::string &id) {      // the id for a private copy on this row: the one there, else a new one
    std::string c = tool_edit(tool_row_key(h, id));
    return tool_is_copy(c) ? c : tool_set_hero(h) ? tool_free_copy() : tool_copy_id(id);
}
// what a hero's move is now: itself, or the private copy that plays instead of it
static const TMove &tool_act(const THero &h, const TMove &m) {
    std::string r = tool_edit(tool_row_key(h, m.id));
    if (!tool_is_copy(r)) r = tool_edit("repl|" + m.id);
    const TMove *s = tool_is_copy(r) ? tool_copy_src(r) : nullptr;
    return s ? *tool_virtual(r, *s, false) : m;
}
static const TMove *tool_rec_of(const TMove &m, const char *sfx) {  // of a copy: its own recovery
    const TMove *s = tool_copy_src(m.id); const THero *h = s ? tool_hero_of(s->id) : nullptr;
    const TMove *r = h ? tool_recovery(*h, *s, sfx) : nullptr;
    return r ? tool_virtual(tool_sub_id(m.id, r->id), *r, true) : nullptr;
}
static std::vector<std::string> tool_copy_keys(const std::string &copy) {      // its line and everything changed on it
    std::vector<std::string> r; std::string base = tool_base_id(copy);
    for (auto &kv : g_tedit) { size_t a = kv.first.find('|') + 1, b = kv.first.find('|', a); std::string id = kv.first.substr(a, b == std::string::npos ? b : b - a); if (tool_is_copy(id) && tool_base_id(id) == base) r.push_back(kv.first); }
    return r;
}

// several changes as one step: these lines in (key, line), these keys out
static void tool_batch(const std::vector<std::pair<std::string, std::string>> &put, std::vector<std::string> out, const std::string &hero) {
    hist_note();
    for (auto &p : put) out.push_back(p.first);
    std::sort(out.begin(), out.end());
    std::string path = tool_movesets_dir() + "\\" + tool_safe_name(hero) + ".txt";
    std::vector<std::string> files = tool_files();
    if (!put.empty() && std::find(files.begin(), files.end(), path) == files.end()) files.push_back(path);
    for (auto &f : files) {
        std::vector<std::string> lines = tool_read_lines(f), res;
        bool changed = false, ours = !lines.empty() && lines[0].find(" moves, saved by OfflineTool") != std::string::npos, any = false;
        if (lines.empty() && f == path) { lines.push_back("# " + hero + " moves, saved by OfflineTool. One change per line: ability|move <id> <field> <value>  (names after ;)"); ours = true; }
        for (auto &l : lines) { std::string k, v; bool is = tool_line_key(l, &k, &v); if (is && std::binary_search(out.begin(), out.end(), k)) { changed = true; continue; } any |= is; res.push_back(l); }
        if (f == path) for (auto &p : put) { res.push_back(p.second); changed = any = true; }
        if (!changed) continue;
        if (ours && !any) { DeleteFileA(f.c_str()); continue; }
        std::string t;
        for (auto &l : res) t += l + "\r\n";
        file_put(f, t);
    }
    hist_note();
    tool_load_edits(true);
    fhx_cmd("fh_move reload");
}
// the whole move src instead of dst, as a private copy (and the out-of-stamina version the same way)
static void tool_replace_own(const THero &h, const std::vector<std::pair<const TMove *, const TMove *>> &prs, const THero &sh, bool own_chain, bool react) {
    std::vector<std::pair<std::string, std::string>> put; std::vector<std::string> out;
    for (auto &p : prs) {
        std::string c = tool_row_copy(h, p.first->id);
        for (auto &pp : put) if (pp.first == "copy|" + c) c = tool_copy_id(tool_hex(tool_num(tool_base_id(c)) + 1));      // (the second of two new ones)
        if (!tool_set_hero(h)) for (auto &k : tool_replaced_keys(h, *p.first)) out.push_back(k);
        for (auto &k : tool_copy_keys(c)) out.push_back(k);
        put.push_back({ "copy|" + c, "copy " + c + " " + p.second->id + (own_chain ? " chain " + p.first->id : "") + (react ? " react" : "") + " ; " + h.name + ": a private copy of " + sh.name + " " + p.second->name
                        + (own_chain ? ", goes on with the follow-ups of " + p.first->name : "") + (react ? ", with what that hero does when hit" : "") });
        put.push_back({ tool_row_key(h, p.first->id), tool_row_line(h, p.first->id, c) + " ; " + h.name + ": " + p.first->name + " is the whole move " + sh.name + " " + p.second->name + ", a private copy" });
    }
    tool_batch(put, out, h.name);
}
// "After it" / "When hit in it" of a copy (and of its out-of-stamina twin's)
static void tool_copy_option(const THero &h, const TMove &m, bool own_chain, bool react) {
    std::vector<std::pair<std::string, std::string>> put;
    for (const TMove *d : { &m, tool_oos_twin(tool_list(h), m) }) {
        std::string c = d ? tool_edit(tool_row_key(h, d->id)) : ""; const TMove *s = tool_is_copy(c) ? tool_copy_src(c) : nullptr;
        if (!s) continue;
        put.push_back({ "copy|" + c, "copy " + c + " " + s->id + (own_chain ? " chain " + d->id : "") + (react ? " react" : "") + " ; " + h.name + ": a private copy of " + tool_label(s->id)
                        + (own_chain ? ", goes on with the follow-ups of " + d->name : "") + (react ? ", with what that hero does when hit" : "") });
    }
    if (!put.empty()) tool_batch(put, {}, h.name);
}
static const char *const k_voices[] = { "As the game has it", "The other hero shouts", "A shout of the own hero", "Silent" };
static const char *const k_voice_words[] = { "", "other", "shout", "off" };
static int tool_voice(const std::string &id) { std::string v = tool_edit("voice|" + id); for (int i = 1; i < 4; i++) if (v == k_voice_words[i]) return i; return 0; }

// the first change on a row of another hero's moveset: with its private copy as one step. false = nothing to do here
static bool tool_first_for(const std::string &key, const std::string &raw) {
    const THero *h = g_mv_hero >= 0 && g_mv_hero < (int)g_th.size() ? &g_th[g_mv_hero] : nullptr;
    const TMove *m = h && tool_set_hero(*h) ? tool_move(g_mv_move) : nullptr;
    if (!m || tool_is_copy(tool_edit(tool_row_key(*h, m->id)))) return false;
    size_t a = key.find('|') + 1, b = key.find('|', a);
    std::string kind = key.substr(0, a - 1), id = key.substr(a, b == std::string::npos ? b : b - a), c = tool_free_copy(), to;
    if (tool_is_copy(id)) return false;
    if (id == m->id) to = c; else if (!m->ab.empty() && id == m->ab) to = "a" + c.substr(1);
    else for (const char *sfx : k_rec_sfx) { const TMove *r = tool_recovery(tool_list(*h), *m, sfx); if (r && r->id == id) to = tool_sub_id(c, id); }
    if (to.empty()) return false;
    std::string line = raw; size_t at = line.find(id);
    if (at == std::string::npos) return false;
    line.replace(at, id.size(), to);
    tool_batch({ { "copy|" + c, "copy " + c + " " + m->id + " ; " + h->name + ": a private copy of " + tool_label(m->id) },
                 { tool_row_key(*h, m->id), tool_row_line(*h, m->id, c) + " ; " + h->name + ": " + m->name + " is " + tool_label(m->id) + ", only for " + h->name },
                 { kind + "|" + to + (b == std::string::npos ? "" : key.substr(b)), line } }, {}, h->name);
    return true;
}

// ---------------------------------------------------------------- a move on a button
static const char *const k_btn[] = { "light", "heavy", "guardbreak", "zone", "dodge", "feint", "light_l", "light_r", "light_t", "heavy_l", "heavy_r", "heavy_t", "block", "emote", "sprint", "none" };
static const char *const k_btn_name[] = { "Light attack", "Heavy attack", "Guardbreak", "Zone attack", "Dodge", "Feint", "Light attack, left", "Light attack, right", "Light attack, top", "Heavy attack, left",
                                          "Heavy attack, right", "Heavy attack, top", "All-block stance (held)", "An emote", "Sprint", "No button (by itself)" };
static const int k_btns = (int)(sizeof(k_btn) / sizeof(k_btn[0]));
static const char *tool_btn_name(const std::string &b) { for (int i = 0; i < k_btns; i++) if (b == k_btn[i]) return k_btn_name[i]; return b.c_str(); }
static const char *const k_when[] = { "Standing in guard", "In a dodge, any direction", "In a dodge to the front", "In a dodge to the right", "In a dodge to the left", "In a dodge to the back" };
static std::vector<const TMove *> tool_when(const THero &h, int w) {
    std::vector<const TMove *> r, d;
    for (auto &id : h.own) { const TMove *m = tool_move(id); if (!m) continue; if (h.npc() ? !_stricmp(m->group.c_str(), "Nav_Combat") && m->name.find("OutOfStamina") == std::string::npos : !_stricmp(m->group.c_str(), "Idles_Combat")) { if (!w) r.push_back(m); } else if (!_stricmp(m->group.c_str(), "Dodge_Duel")) d.push_back(m); }
    if (!w) return r;
    if (d.empty())
        for (auto &id : h.own) {
            const TMove *m = tool_move(id);
            if (m && m->ab.empty() && !m->name.compare(0, 6, "Dodge_") && m->name.find("Roll") == std::string::npos && m->name.find("OOL") == std::string::npos && m->name.find("Attack") == std::string::npos && m->name.find("Block_Success") == std::string::npos) d.push_back(m);
        }
    for (auto *m : d) if (w == 1 || (m->name.size() > 6 && !m->name.compare(0, 6, "Dodge_") && toupper((unsigned char)m->name[6]) == "FRLB"[w - 2])) r.push_back(m);
    return r;
}
static int g_mb_when = -1, g_mb_btn, g_mb_hero;            // the choice under way; when -1 = in the move g_mb_move
static std::string g_mb_move;
static bool tool_add_button(const THero &h, const TMove &target) {
    std::vector<const TMove *> in;
    if (g_mb_when >= 0) in = tool_when(tool_list(h), g_mb_when); else if (const TMove *m = tool_move(g_mb_move)) in.push_back(m);
    if (in.empty()) { tool_note(h.name + " has no such move."); return false; }
    std::string c, btn = k_btn[g_mb_btn];
    c = tool_free_copy();
    std::vector<std::pair<std::string, std::string>> put; std::vector<std::string> out;
    const THero *th = tool_hero_of(target.id);
    put.push_back({ "copy|" + c, "copy " + c + " " + target.id + " ; " + h.name + ": a private copy of " + (th ? th->name + " " : std::string()) + target.name });
    for (auto *m : in) {
        int len = m->len, a = 0, b = k_link_off;
        if (g_mb_when >= 1) { a = std::min(9, std::max(0, len - 1)); b = std::min(18, len > 0 ? len : 18); } else if (g_mb_when < 0 && len > 0) { a = std::min(3, len - 1); b = len; }
        std::string pre = "add|" + m->id + "|"; int have = 0;
        for (auto &kv : g_tedit) { if (!kv.first.compare(0, pre.size(), pre)) { if (ends_with(kv.first, ("." + btn).c_str())) out.push_back(kv.first); else have++; } else if (!kv.first.compare(0, 7 + m->id.size(), "xlink|" + m->id + "|")) have++; }
        if (have >= k_max_xper) { tool_note(m->name + " has " + std::to_string(k_max_xper) + " added links already."); return false; }
        put.push_back({ pre + c + "." + btn, "add " + m->id + " " + c + " " + btn + " " + std::to_string(a) + " " + std::to_string(b) + " ; " + h.name + ": in " + m->name + ", " + tool_btn_name(btn) + ": " + (th ? th->name + " " : std::string()) + target.name });
    }
    tool_batch(put, out, h.name);
    tool_note(std::string(tool_btn_name(btn)) + " now does " + tool_label(target.id) + (g_mb_when >= 0 ? std::string(" (") + k_when[g_mb_when] + ")." : "."));
    return true;
}

// ---------------------------------------------------------------- the pages: 7 when, 8 button, 9 hero, 10 move, 11 every change, 12 profiles, 13 whole moveset, 14 more
static std::string tool_describe(const std::string &key, const std::string &val, std::string *hero) {
    size_t a = key.find('|') + 1, b = key.find('|', a);
    std::string kind = key.substr(0, a - 1), id = key.substr(a, b == std::string::npos ? b : b - a), rest = b == std::string::npos ? "" : key.substr(b + 1), base = tool_base_id(id);
    auto set_name = [](const std::string &s) { for (auto &h : g_th) if (h.set == s) return h.name; return s; };
    auto who = [&](const std::string &i) -> std::string {
        if (!tool_is_copy(i)) { const TMove *m = tool_move(i); return m ? m->name : i; }
        std::string c = "c" + i.substr(1); if (c.size() == 16) c = tool_copy_id(tool_base_id(c));
        const TMove *s = tool_copy_src(c), *d = tool_move(tool_base_id(c)); return (s ? tool_label(s->id) : std::string("a private copy")) + (d ? " (as " + d->name + ")" : "");
    };
    const THero *h = nullptr;
    if (kind == "ability" && !tool_is_copy(id)) { for (auto &x : g_th) { for (auto &o : x.own) { const TMove *m = tool_move(o); if (m && m->ab == id) { h = &x; break; } } if (h) break; } }
    else if (kind != "set" && kind != "rfor") h = tool_hero_of(base);
    *hero = kind == "set" ? set_name(id) : kind == "rfor" ? set_name(rest) : h ? h->name : "";
    if (hero->empty() && tool_is_copy(id)) for (auto &kv : g_tedit) if (!kv.first.compare(0, 5, "rfor|") && tool_is_copy(kv.second) && tool_base_id(kv.second) == base) { *hero = set_name(kv.first.substr(kv.first.rfind('|') + 1)); break; }
    if (hero->empty() && tool_is_copy(id)) for (auto &kv : g_tedit) if (!kv.first.compare(0, 4, "add|") && kv.second.find(tool_copy_id(base)) == 0) { const THero *x = tool_hero_of(tool_base_id(kv.first.substr(4, kv.first.find('|', 4) - 4))); if (x) *hero = x->name; break; }
    if (kind == "set") return "the whole moveset of " + set_name(val);
    if (kind == "copy") return who(id) + ": a private copy" + (val.find(" chain ") != std::string::npos ? ", then the own follow-ups" : "");
    auto other = [&]() { const TMove *s = tool_is_copy(val) ? tool_copy_src(val) : nullptr; return (s ? tool_label(s->id) : tool_label(val)) + (s && tool_copy_has(val, "chain") ? ", then the own follow-ups" : ""); };
    if (kind == "repl") return who(id) + ": is " + other();
    if (kind == "rfor") return who(id) + ": is " + other() + " here";
    if (kind == "anim") return who(id) + ": animation of " + tool_label(val);
    if (kind == "voice") return who(id) + ": voice " + val;
    if (kind == "add") { auto w = tool_words(val); return who(id) + ": " + (w.size() > 1 ? tool_btn_name(w[1]) : "") + " = " + (w.empty() ? "" : tool_is_copy(w[0]) ? who(w[0]) : tool_label(w[0])); }
    if (kind == "xlink") return who(id) + ": " + (tool_is_feint_xlink(val) ? "a feint" : "an added link");
    if (kind == "ability" && !tool_is_copy(id)) { auto x = g_ta.find(id); return (x != g_ta.end() ? x->second.name : id) + ": " + rest + " " + val; }
    return who(id) + ": " + rest + " " + val;
}
static void draw_tool_moves2(ImDrawList *dl) {
    const char *desc = nullptr; static std::string dbuf;
    std::vector<std::string> items; std::vector<std::string> keys;
    const THero *h = g_mv_hero >= 0 && g_mv_hero < (int)g_th.size() ? &g_th[g_mv_hero] : nullptr;
    tool_load_edits(false);
    int lv = g_mv_level; const char *sub = "";
    bool search = lv == 10;
    std::vector<const TMove *> at;
    if (lv == 7) { sub = "A move on a button: when?"; for (auto *w : k_when) items.push_back(w); }
    else if (lv == 8) { sub = "Which button?"; for (auto *b : k_btn_name) items.push_back(b); }
    else if (lv == 9 || lv == 13) { sub = lv == 9 ? "Whose move?" : "Whose moveset?"; if (lv == 13) items.push_back(h ? h->name + "'s own" : "Its own"); for (auto &x : g_th) if (lv == 9 || !x.part()) items.push_back(x.name); }
    else if (lv == 10) {
        sub = "Which move?"; at = tool_attacks_of(g_th[g_mb_hero], g_mv_all_src); moves_search(dl, 268, 1, g_mv_all_src ? "all moves" : "all attacks"); moves_filter(at, g_mv_find[1]);
        for (auto *m : at) items.push_back(m->name);
    } else if (lv == 11) {
        sub = "Every change";
        std::vector<std::pair<std::string, std::string>> l;
        std::vector<std::string> used;                  // a private copy belongs to the line that uses it
        for (auto &kv : g_tedit) { auto w = tool_words(kv.second); if (!w.empty() && tool_is_copy(w[0])) used.push_back(w[0]); }
        for (auto &kv : g_tedit) { if (!kv.first.compare(0, 5, "copy|") && std::find(used.begin(), used.end(), kv.first.substr(5)) != used.end()) continue; std::string w, t = tool_describe(kv.first, kv.second, &w); l.push_back({ w + ": " + t, kv.first }); }
        std::sort(l.begin(), l.end());
        for (auto &x : l) { items.push_back(x.first); keys.push_back(x.second); }
    } else if (lv == 12) {
        sub = "Profiles"; items.push_back("Save the changes now as a new profile"); keys.push_back("");
        WIN32_FIND_DATAA fd; HANDLE f = FindFirstFileA((tool_movesets_dir() + "\\profiles\\*.txt").c_str(), &fd);
        if (f != INVALID_HANDLE_VALUE) { do { std::string n = fd.cFileName; keys.push_back(n); items.push_back(n.substr(0, n.size() - 4)); } while (FindNextFileA(f, &fd)); FindClose(f); }
    } else { sub = "More"; items = { "Undo the last change", "Redo it", "Every change (" + std::to_string(g_tedit.size()) + ")", "Profiles" }; }
    text(dl, F_LIST, P(117, 228), txt(0.85f), upper(sub).c_str());
    int n = (int)items.size(), first = search ? 1 : 0, rows = search ? 8 : 9, pick = -1;
    float top = search ? 328.f : (float)OY - 20, w = lv == 11 ? 1500.f : 900.f;
    if (lv == 9 && g_f->cur < (int)g_th.size()) hero_art(dl, g_th[g_f->cur].key, 1430, 690);
    if (lv == 13 && g_f->cur > 0 && g_f->cur <= (int)g_th.size()) hero_art(dl, g_th[g_f->cur - 1].key, 1430, 690);
    ScrollView sv = scroll_begin(dl, g_mv_scroll[lv], 86, top, w, 68.f * rows, 68, n, g_f->cur - first);
    for (int i = 0; i < n; i++) {
        if (i < sv.first || i > sv.last) { g_f->n++; continue; }
        if (w_list_item(dl, 86, scroll_row_y(sv, i), w, items[i].c_str())) pick = i;
    }
    scroll_end(sv);
    int cur = g_f->cur - first;
    if (!n) text(dl, F_LIST, P(111, 340), txt(0.7f), lv == 11 ? "There are no changes." : "Nothing found.");
    if (lv == 7) desc = "When the button counts. For one move only (after a blocked heavy, say): open that move in the list, \"On a button\".";
    else if (lv == 8) desc = "Pressed at that moment it starts the move you pick next. If the button does something there already, yours takes its place.";
    else if (lv == 9) desc = "The hero whose move it is. That hero need not be in the match: the moves are loaded.";
    else if (lv == 10 && cur >= 0 && cur < n) { dbuf = at[cur]->group + ". It gets values of its own: " + g_th[g_mb_hero].name + "'s stays as it is."; desc = dbuf.c_str(); }
    else if (lv == 11) desc = "Enter takes a change away (Undo brings it back). More: OfflineTool, Move changes.";
    else if (lv == 12) desc = cur <= 0 ? "Everything you changed now, under a name of its own." : "Enter: these changes instead of the ones now (Undo brings them back). OfflineTool can rename them, and save one as a file for a friend.";
    else if (lv == 13) desc = "Every attack, dodge, stance and chain of that hero. Look, weapon and voice stay. Counts for everybody who plays this hero, bots too.";
    else if (lv == 14) desc = cur == 0 ? "One step back, also after the game was closed." : cur == 1 ? "One step forward again." : cur == 2 ? "Everything that is changed, in one list." : "Sets of changes under a name, to switch between.";
    if (const char *note = tool_note_now()) desc = note;
    focus_end();
    if (lv == 10) g_tf_apply = g_mv_all_src ? "Attacks only" : "All moves";
    bool back = tool_footer(dl, desc);
    if (g_tf_hit == 3 && lv == 10) { g_mv_all_src = !g_mv_all_src; g_mv_focus[10].cur = 1; g_mv_scroll[10].off = 0; }
    auto go = [](int l, int c = 0) { g_mv_level = l; g_mv_focus[l].cur = c; g_mv_scroll[l].off = 0; };
    if (pick >= 0) {
        if (lv == 7) { g_mb_when = pick; go(8, 2); }
        else if (lv == 8) { g_mb_btn = pick; go(9, std::max(0, g_mb_hero)); }
        else if (lv == 9) { g_mb_hero = pick; g_mv_find[1][0] = 0; go(10, 1); }
        else if (lv == 10 && h) { if (tool_add_button(*h, *at[pick])) g_mv_level = g_mb_when >= 0 ? 1 : 2; }
        else if (lv == 11) {
            std::vector<std::string> ks = { keys[pick] }; std::string v = g_tedit[keys[pick]];
            if ((!keys[pick].compare(0, 5, "repl|") || !keys[pick].compare(0, 5, "rfor|")) && tool_is_copy(v)) for (auto &k : tool_copy_keys(v)) ks.push_back(k);
            if (!keys[pick].compare(0, 4, "add|")) {     // its own copy, if no other button goes to it
                auto w = tool_words(v); bool more = false;
                for (auto &kv : g_tedit) more |= kv.first != keys[pick] && !kv.first.compare(0, 4, "add|") && !kv.second.compare(0, w[0].size(), w[0]);
                if (!more && tool_is_copy(w[0])) for (auto &k : tool_copy_keys(w[0])) ks.push_back(k);
            }
            tool_remove_keys(ks); tool_note("Taken away.");
        } else if (lv == 12) {
            std::string dir = tool_movesets_dir() + "\\profiles"; CreateDirectoryA(dir.c_str(), nullptr);
            if (!pick) {
                std::string p; int i = 1;
                do p = dir + "\\Profile " + std::to_string(i++) + ".txt"; while (there(p));
                std::string s = mset_state(), crlf; for (char c : s) { if (c == '\n') crlf += '\r'; crlf += c; }
                tool_note(file_put(p, crlf) ? "Saved as \"" + base_name(p).substr(0, base_name(p).size() - 4) + "\"." : "Could not write it.");
            } else { hist_note(); mset_put(file_text(dir + "\\" + keys[pick])); hist_note(); tool_load_edits(true); fhx_cmd("fh_move reload"); tool_note("\"" + items[pick] + "\" is on (" + std::to_string(g_tedit.size()) + " change(s))."); }
        } else if (lv == 13 && h) {
            if (!pick) tool_batch({}, { "set|" + h->set }, h->name);
            else if (g_th[pick - 1].set == h->set) tool_note("That is the same hero.");
            else tool_batch({ { "set|" + h->set, "moveset " + h->set + " " + g_th[pick - 1].set + " ; " + h->name + ": " + h->name + " has the whole moveset of " + g_th[pick - 1].name } }, {}, h->name);
            if (!tool_note_now()) tool_note(h->name + (pick ? " has the moveset of " + g_th[pick - 1].name + "." : " has the own moveset again."));
            g_mv_level = 1;
        } else if (lv == 14) { if (pick == 0) hist_step(-1); else if (pick == 1) hist_step(1); else go(pick == 2 ? 11 : 12); }
    } else if (back) {
        if (lv == 8 && g_mb_when < 0) g_mv_level = 2;
        else g_mv_level = lv == 7 || lv == 13 ? 1 : lv == 14 ? 0 : lv == 11 || lv == 12 ? 14 : lv - 1;
    }
    ImGui::End();
}
