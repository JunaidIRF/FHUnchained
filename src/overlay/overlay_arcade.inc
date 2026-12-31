// In-game arcade quest editor: a port of OfflineTool's Arcade tab (tools/offlinetool/OfflineTool.cs ArcadePage, itself a port of
// an older browser page). The same quest model, the same rules (Candidates, MaxEnemies, Choose, RandomChapter), the same
// file (BuildItem: custom_arcade\<name>.json with the "builder" block version 3, strings escaped like .NET's
// JavaScriptSerializer) and the same loading (the builder block, or a quest written by hand = ImportRaw), so a quest
// made here opens in OfflineTool and the other way round (tests/unit/test_tool_arcade.ps1).
// Included by overlay_tool.inc (needs json_obj_end, the widgets and fhx_*).

// ---------------------------------------------------------------- a small JSON reader
struct JV {
    enum T { NUL, BOOL, NUM, STR, ARR, OBJ } t = NUL;
    bool b = false;
    std::string s;                               // STR: the text; NUM: the number as written
    std::vector<JV> a;                           // ARR items, OBJ values
    std::vector<std::string> k;                  // OBJ keys
    const JV *get(const char *key) const {
        if (t != OBJ) return nullptr;
        for (size_t i = 0; i < k.size(); i++) if (k[i] == key) return &a[i];
        return nullptr;
    }
    std::string str(const char *key) const { const JV *v = get(key); return v && (v->t == STR || v->t == NUM) ? v->s : std::string(); }
    long long num(const char *key, long long def = 0) const {
        const JV *v = get(key);
        return v && (v->t == NUM || v->t == STR) && !v->s.empty() ? _atoi64(v->s.c_str()) : def;
    }
};
static void j_ws(const char *&p) { while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++; }
static unsigned j_hex4(const char *p) {
    unsigned v = 0;
    for (int i = 0; i < 4; i++) {
        char c = p[i];
        v = v * 16 + (c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 0);
        if (!c) return v;
    }
    return v;
}
static void j_utf8(std::string &o, unsigned c) {
    if (c < 0x80) o += (char)c;
    else if (c < 0x800) { o += (char)(0xC0 | (c >> 6)); o += (char)(0x80 | (c & 0x3F)); }
    else if (c < 0x10000) { o += (char)(0xE0 | (c >> 12)); o += (char)(0x80 | ((c >> 6) & 0x3F)); o += (char)(0x80 | (c & 0x3F)); }
    else { o += (char)(0xF0 | (c >> 18)); o += (char)(0x80 | ((c >> 12) & 0x3F)); o += (char)(0x80 | ((c >> 6) & 0x3F)); o += (char)(0x80 | (c & 0x3F)); }
}
static bool j_str(const char *&p, std::string &o) {
    if (*p != '"') return false;
    p++;
    while (*p && *p != '"') {
        if (*p != '\\') { o += *p++; continue; }
        p++;
        switch (*p) {
        case 'n': o += '\n'; break;
        case 't': o += '\t'; break;
        case 'r': o += '\r'; break;
        case 'b': o += '\b'; break;
        case 'f': o += '\f'; break;
        case 'u': {
            unsigned c = j_hex4(p + 1);
            if (strlen(p + 1) < 4) return false;
            p += 4;
            if (c >= 0xD800 && c < 0xDC00 && p[1] == '\\' && p[2] == 'u' && strlen(p + 3) >= 4) {
                unsigned d = j_hex4(p + 3);
                if (d >= 0xDC00 && d < 0xE000) { c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00); p += 6; }
            }
            j_utf8(o, c);
            break;
        }
        case 0: return false;
        default: o += *p; break;                 // \" \\ \/
        }
        p++;
    }
    if (*p != '"') return false;
    p++;
    return true;
}
static bool j_val(const char *&p, JV &v, int depth) {
    if (depth > 64) return false;
    j_ws(p);
    if (*p == '{' || *p == '[') {
        bool obj = *p == '{';
        char close = obj ? '}' : ']';
        v.t = obj ? JV::OBJ : JV::ARR;
        p++;
        j_ws(p);
        if (*p == close) { p++; return true; }
        for (;;) {
            j_ws(p);
            if (obj) {
                std::string key;
                if (!j_str(p, key)) return false;
                j_ws(p);
                if (*p != ':') return false;
                p++;
                v.k.push_back(key);
            }
            v.a.emplace_back();
            if (!j_val(p, v.a.back(), depth + 1)) return false;
            j_ws(p);
            if (*p == ',') { p++; continue; }
            if (*p == close) { p++; return true; }
            return false;
        }
    }
    if (*p == '"') { v.t = JV::STR; return j_str(p, v.s); }
    if (!strncmp(p, "true", 4)) { v.t = JV::BOOL; v.b = true; p += 4; return true; }
    if (!strncmp(p, "false", 5)) { v.t = JV::BOOL; p += 5; return true; }
    if (!strncmp(p, "null", 4)) { v.t = JV::NUL; p += 4; return true; }
    const char *s = p;
    if (*p == '-') p++;
    while ((*p >= '0' && *p <= '9') || *p == '.' || *p == 'e' || *p == 'E' || *p == '+' || *p == '-') p++;
    if (p == s) return false;
    v.t = JV::NUM;
    v.s.assign(s, p);
    return true;
}
static bool j_parse(const std::string &s, JV &v) { const char *p = s.c_str(); return j_val(p, v, 0); }
static bool j_read_file(const std::string &path, std::string *out) {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return false;
    char buf[65536];
    size_t n;
    out->clear();
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) out->append(buf, n);
    fclose(f);
    if (out->size() >= 3 && (unsigned char)(*out)[0] == 0xEF && (unsigned char)(*out)[1] == 0xBB && (unsigned char)(*out)[2] == 0xBF) out->erase(0, 3);
    return true;
}
// a JSON string the way .NET's JavaScriptSerializer writes it (OfflineTool's files)
static std::string j_esc(const std::string &s) {
    std::string r = "\"";
    for (size_t i = 0; i < s.size(); i++) {
        unsigned char c = (unsigned char)s[i];
        char b[8];
        if (c == '"') r += "\\\"";
        else if (c == '\\') r += "\\\\";
        else if (c == '\b') r += "\\b";
        else if (c == '\f') r += "\\f";
        else if (c == '\n') r += "\\n";
        else if (c == '\r') r += "\\r";
        else if (c == '\t') r += "\\t";
        else if (c < 0x20 || c == '<' || c == '>' || c == '\'' || c == '&') { snprintf(b, sizeof(b), "\\u%04x", c); r += b; }
        else if (c == 0xC2 && i + 1 < s.size() && (unsigned char)s[i + 1] == 0x85) { r += "\\u0085"; i++; }
        else if (c == 0xE2 && i + 2 < s.size() && (unsigned char)s[i + 1] == 0x80 && ((unsigned char)s[i + 2] == 0xA8 || (unsigned char)s[i + 2] == 0xA9)) {
            r += (unsigned char)s[i + 2] == 0xA8 ? "\\u2028" : "\\u2029";
            i += 2;
        } else r += (char)c;
    }
    return r + "\"";
}

// ---------------------------------------------------------------- the data (tools\arcade_builder_data.js)
struct AEnc { long long id; std::string group, diff, label; int bots; std::vector<int> fighters; int all; };      // fighters: how many come for each enemy, all: in all
struct AMap { std::string name, world, division, context, location; int layout; };
struct ABot { std::string id, hero; int rank; };
struct AMod { std::string id, name, title, category, desc; bool internal; };
struct ABase { std::string item, name; };
static std::vector<AEnc> g_aenc;
static std::vector<AMap> g_amap;
static std::vector<ABot> g_abot;
static std::vector<AMod> g_amod;
static std::vector<ABase> g_abases;
static std::vector<std::string> g_a_styles, g_a_weeklies, g_a_heroes, g_a_mapnames, g_a_buffs, g_a_debuffs;
static bool g_adata_done;
static const char *const k_style_order[] = { "2v1", "3v1", "Minions", "RespawningMinions", "FriendlyMinions", "RespawningSupport", "AllRespawn",
                                             "Ambush", "FiringSquad", "AOEStorm", "Traps", "Fire", "OnFire", "EnvKill", "Unkillable", "Boost", "Experimental" };
static void arcade_data_load(void) {
    if (g_adata_done) return;
    g_adata_done = true;
    char path[MAX_PATH];
    fhx_mod_file(path, "tools\\arcade_builder_data.js");
    std::string s;
    if (!j_read_file(path, &s)) return;
    size_t a = s.find('{'), b = s.rfind('}');
    if (a == std::string::npos || b == std::string::npos || b < a) return;
    JV j;
    if (!j_parse(s.substr(a, b - a + 1), j)) { fhx_log("~ tool: arcade: tools\\arcade_builder_data.js could not be read"); return; }
    auto arr = [&](const char *name) -> const std::vector<JV> & { static const std::vector<JV> none; const JV *v = j.get(name); return v && v->t == JV::ARR ? v->a : none; };
    for (auto &e : arr("encounters")) {
        const JV *bots = e.get("bots");
        const JV *many = e.get("fighters");
        AEnc x = { e.num("id"), e.str("group"), e.str("diff"), e.str("label"), bots && bots->t == JV::ARR ? (int)bots->a.size() : 0, {}, 0 };
        for (int i = 0; i < x.bots; i++) { x.fighters.push_back(many && many->t == JV::ARR && i < (int)many->a.size() ? atoi(many->a[i].s.c_str()) : 1); x.all += x.fighters[i]; }
        g_aenc.push_back(x);
    }
    for (auto &m : arr("maps"))
        g_amap.push_back({ m.str("name"), m.str("worldID"), m.str("divisionID"), m.str("contextID"), m.str("locationID"), (int)m.num("layout") });
    for (auto &x : arr("bots")) g_abot.push_back({ x.str("id"), x.str("hero"), (int)x.num("rank") });
    for (auto &x : arr("modifiers")) {
        const JV *in = x.get("internal");
        g_amod.push_back({ x.str("id"), x.str("name"), x.str("title"), x.str("category"), x.str("desc"), in && in->t == JV::BOOL && in->b });
    }
    for (auto &x : arr("bases")) g_abases.push_back({ x.str("itemId"), x.str("name") });
    // the lists OfflineTool builds from them
    for (const char *st : k_style_order) for (auto &e : g_aenc) if (e.group == st) { g_a_styles.push_back(st); break; }
    for (auto &e : g_aenc)
        if (!e.group.compare(0, 6, "Weekly") && std::find(g_a_weeklies.begin(), g_a_weeklies.end(), e.group) == g_a_weeklies.end()) g_a_weeklies.push_back(e.group);
    std::sort(g_a_weeklies.begin(), g_a_weeklies.end());
    for (auto &x : g_abot) if (std::find(g_a_heroes.begin(), g_a_heroes.end(), x.hero) == g_a_heroes.end()) g_a_heroes.push_back(x.hero);
    std::sort(g_a_heroes.begin(), g_a_heroes.end());
    for (auto &m : g_amap) if (std::find(g_a_mapnames.begin(), g_a_mapnames.end(), m.name) == g_a_mapnames.end()) g_a_mapnames.push_back(m.name);
    std::sort(g_a_mapnames.begin(), g_a_mapnames.end());
    for (auto &m : g_amod) {
        if (m.internal) continue;
        if (m.category == "Offensive" || m.category == "Defensive" || m.category == "Buff") g_a_buffs.push_back(m.id);
        else if (m.category == "Drawback") g_a_debuffs.push_back(m.id);
    }
    char msg[160];
    snprintf(msg, sizeof(msg), "~ tool: arcade data: %d missions, %d maps, %d bots, %d modifiers, %d weeklies",
             (int)g_aenc.size(), (int)g_amap.size(), (int)g_abot.size(), (int)g_amod.size(), (int)g_abases.size());
    fhx_log(msg);
}
static bool arcade_data_ok(void) { arcade_data_load(); return !g_aenc.empty() && !g_amap.empty() && !g_abot.empty() && !g_abases.empty() && !g_a_styles.empty(); }

// ---------------------------------------------------------------- the quest (OfflineTool's Chapter / Enemy and the page's fields)
struct AEnemy { std::string hero; int rank = 2; std::vector<std::string> mods; };
struct AChapter {
    std::string style = "2v1", diff = "Medium", map, name, text;
    long long enc = 0;
    bool exact = false;
    int layout = 0;
    std::vector<std::string> player;
    std::vector<AEnemy> enemies;
};
struct AQuest { std::string name = "myquest"; int botlevel = 0; std::string title, story, story2; int base = 0; std::vector<AChapter> chapters; };
static AQuest g_aq;
static bool g_aq_ready, g_aq_dirty;
static const int k_text_chapters = 4, k_max_amods = 40, k_game_amods = 4;       // the game's record has 4 for one fighter, the others go into "more" (src/features/arcmods.c)
static std::mt19937 &a_rng(void) { static std::mt19937 r((unsigned)GetTickCount64()); return r; }
static int a_pick(int n) { return n > 0 ? (int)(a_rng()() % (unsigned)n) : 0; }
template <class T> static std::vector<T> a_shuffled(std::vector<T> v) { std::shuffle(v.begin(), v.end(), a_rng()); return v; }
static int a_rank(const std::string &diff) { return diff == "Easy" ? 1 : diff == "Hard" ? 3 : 2; }
static bool a_rank_known(const std::string &diff) { return diff == "Easy" || diff == "Medium" || diff == "Hard"; }
static std::string a_pretty(const std::string &in) {
    std::string s = in, r;
    for (auto &c : s) if (c == '_') c = ' ';
    for (size_t i = 0; i < s.size(); i++) {
        if (i > 0 && isupper((unsigned char)s[i]) && islower((unsigned char)s[i - 1])) r += ' ';
        r += s[i];
    }
    size_t p;
    while ((p = r.find("DMG")) != std::string::npos) r.replace(p, 3, "Damage");
    return r;
}
static std::string a_style_name(const std::string &s) {
    if (s.empty()) return "Any type";
    if (!s.compare(0, 6, "Weekly")) {
        std::string t = s;
        size_t p = t.find("Weekly: ");
        if (p != std::string::npos) t.erase(p, 8);
        return "Weekly mission: " + a_pretty(t);
    }
    static const char *const names[][2] = { { "2v1", "2 vs 1" }, { "3v1", "3 vs 1" }, { "AOEStorm", "Storm zones" }, { "EnvKill", "Environment kills" }, { "OnFire", "Burning arena" } };
    for (auto &n : names) if (s == n[0]) return n[1];
    return a_pretty(s);
}
static const char *a_style_info(const std::string &s) {
    static const char *const info[][2] = {
        { "2v1", "Fight two enemy heroes at once." }, { "3v1", "Up to three enemy heroes at once." },
        { "Minions", "Enemy heroes fight alongside soldiers." }, { "RespawningMinions", "Enemy soldiers keep coming back." },
        { "FriendlyMinions", "You get soldiers on your side." }, { "RespawningSupport", "Enemy helpers respawn while you fight." },
        { "AllRespawn", "Everyone respawns; keep killing to win." }, { "Ambush", "More enemies show up during the fight." },
        { "FiringSquad", "Archers shoot at you while you duel." }, { "AOEStorm", "Damaging zones keep appearing on the ground." },
        { "Traps", "Spike and fire traps (only on map layouts that have them)." }, { "Fire", "Fire hazards on the battlefield." },
        { "OnFire", "Fire everywhere." }, { "EnvKill", "Use ledges, spikes and hazards to kill enemies." },
        { "Unkillable", "An enemy who won't die until something is done first." }, { "Boost", "Boost pickups on the map." },
        { "Experimental", "Developer test missions; may not work properly." } };
    for (auto &i : info) if (s == i[0]) return i[1];
    return s.empty() ? "Any mission type, picked at random." : "A mission from a real weekly quest.";
}
static const AEnc *a_enc(long long id) { for (auto &e : g_aenc) if (e.id == id) return &e; return nullptr; }
static std::string a_mission_note(const AEnc *e, int chosen) {       // like OfflineTool's MissionNote
    if (!e || (e->all == chosen && e->bots == chosen)) return "";
    std::string s = "This mission has " + std::to_string(e->all) + (e->all == 1 ? " enemy" : " enemies"), more;
    for (int i = 0; i < e->bots; i++) if (e->fighters[i] > 1) more += std::string(more.empty() ? "" : ", ") + "enemy " + std::to_string(i + 1) + " comes " + (e->fighters[i] == 2 ? std::string("twice") : std::to_string(e->fighters[i]) + " times");
    if (e->bots > chosen) more += std::string(more.empty() ? "" : ", ") + "the ones you haven't chosen are like enemy 1";
    return s + (more.empty() ? "." : ": " + more + ".");
}
static const AMod *a_mod(const std::string &id) { for (auto &m : g_amod) if (m.id == id) return &m; return nullptr; }
static std::vector<const AEnc *> a_candidates(const std::string &style, int n, const std::string &diff) {
    std::vector<const AEnc *> pool, by_n, by_d;
    for (auto &e : g_aenc)
        if (!style.empty() ? e.group == style : (e.group.compare(0, 6, "Weekly") != 0 && e.group != "Experimental")) pool.push_back(&e);
    for (auto *e : pool) if (e->bots == n) by_n.push_back(e);
    if (!by_n.empty()) pool = by_n;
    by_n.clear();
    for (auto *e : pool) if (e->bots == n && e->all == n) by_n.push_back(e);     // none of them twice
    if (!by_n.empty()) pool = by_n;
    for (auto *e : pool) if (e->diff == diff) by_d.push_back(e);
    return by_d.empty() ? pool : by_d;
}
static int a_max_enemies(const std::string &style) {
    int mx = 0;
    bool any = false;
    for (auto &e : g_aenc) if (style.empty() || e.group == style) { any = true; mx = std::max(mx, e.bots); }
    return std::max(1, any ? mx : 1);
}
static void a_choose(AChapter &ch, bool reshuffle) {
    const AEnc *cur = a_enc(ch.enc);
    if (ch.exact && cur && !reshuffle) return;
    auto c = a_candidates(ch.style, (int)ch.enemies.size(), ch.diff);
    if (c.empty()) return;
    if (!reshuffle && cur && std::find(c.begin(), c.end(), cur) != c.end()) return;
    std::vector<const AEnc *> other;
    for (auto *e : c) if (e->id != ch.enc) other.push_back(e);
    const auto &from = other.empty() ? c : other;
    ch.enc = from[a_pick((int)from.size())]->id;
    ch.exact = false;
}
static AChapter a_new_chapter(const std::string &diff) {
    AChapter ch;
    ch.diff = diff;
    AEnemy e;
    e.rank = a_rank(diff);
    ch.enemies.push_back(e);
    a_choose(ch, false);
    return ch;
}
static AChapter a_random_chapter(const std::string &diff) {
    AChapter ch = a_new_chapter(diff);
    std::vector<std::string> st;
    for (auto &s : g_a_styles) if (s != "Experimental") st.push_back(s);
    if (!st.empty()) ch.style = st[a_pick((int)st.size())];
    static const int hard[] = { 1, 2, 2, 3 }, med[] = { 1, 1, 2 };
    int want = diff == "Hard" ? hard[a_pick(4)] : diff == "Medium" ? med[a_pick(3)] : 1;
    int n = std::min(a_max_enemies(ch.style), want), per = a_rank(diff) - 1;
    ch.enemies.clear();
    for (int i = 0; i < n; i++) {
        AEnemy e;
        e.rank = a_rank(diff);
        auto b = a_shuffled(g_a_buffs);
        if ((int)b.size() > per) b.resize(per);
        e.mods = b;
        ch.enemies.push_back(e);
    }
    ch.player.clear();
    if (!g_a_buffs.empty()) ch.player.push_back(g_a_buffs[a_pick((int)g_a_buffs.size())]);
    auto d = a_shuffled(g_a_debuffs);
    for (int i = 0; i < a_rank(diff) - 1 && i < (int)d.size(); i++) ch.player.push_back(d[i]);
    a_choose(ch, true);
    return ch;
}
static void a_new_quest(void) {
    g_aq = AQuest();
    g_aq.chapters.push_back(a_new_chapter("Medium"));
    g_aq_ready = true;
    g_aq_dirty = false;
}
static std::string a_chapter_text(int i) {
    const AChapter &c = g_aq.chapters[i];
    int n = (int)c.enemies.size();
    return std::to_string(i + 1) + ".  " + a_style_name(c.style) + "  -  " + c.diff + ", " + std::to_string(n) + (n == 1 ? " enemy" : " enemies");
}
static std::string a_mod_name(const std::string &entry) {
    size_t at = entry.find('@');
    std::string id = entry.substr(0, at);
    int lv = at != std::string::npos ? atoi(entry.c_str() + at + 1) : 0;
    const AMod *m = a_mod(id);
    std::string n = !m ? id : m->internal || m->title.empty() ? a_pretty(m->name) : m->title;
    static const char *const roman[] = { "", "I", "II", "III" };
    return n + " " + (lv >= 1 && lv <= 3 ? roman[lv] : "(Auto)");
}
static std::string a_mods_text(const std::vector<std::string> &v) {
    if (v.empty()) return "none";
    std::string r;
    for (size_t i = 0; i < v.size(); i++) r += (i ? ", " : "") + a_mod_name(v[i]);
    return r;
}
static std::string a_clean_name(const std::string &n) {
    std::string r;
    size_t a = n.find_first_not_of(" \t"), b = n.find_last_not_of(" \t");
    std::string t = a == std::string::npos ? "" : n.substr(a, b - a + 1);
    for (unsigned char c : t) r += (isalnum(c) && c < 0x80) || c == '_' || c == '-' ? (char)c : '_';
    return r.empty() ? "myquest" : r;
}
static std::string a_trim(const std::string &s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
// a modifier entry "<id>[@<level>]" as the quest value: the level in the top byte
static std::string a_mod_val(const std::string &entry) {
    size_t at = entry.find('@');
    int lv = at != std::string::npos ? atoi(entry.c_str() + at + 1) : 0;
    if (lv <= 0) return entry.substr(0, at);
    unsigned long long v = _strtoui64(entry.substr(0, at).c_str(), nullptr, 10) + ((unsigned long long)lv << 56);
    char b[32];
    snprintf(b, sizeof(b), "%llu", v);
    return b;
}

// ---------------------------------------------------------------- the file (OfflineTool's BuildItem / Save)
static std::string a_build_item(const AQuest &q) {
    auto val = [](const std::string &v) { return "{\"value\":" + j_esc(v) + "}"; };
    auto prop = [](const std::string &name, const std::string &values) { return "{\"nameId\":" + j_esc(name) + ",\"values\":[" + values + "]}"; };
    std::string enc;
    for (size_t c = 0; c < q.chapters.size(); c++) {
        const AChapter &ch = q.chapters[c];
        std::vector<const AMap *> maps;
        for (auto &m : g_amap) if ((ch.map.empty() || m.name == ch.map) && (ch.layout == 0 || m.layout == ch.layout)) maps.push_back(&m);
        if (maps.empty()) for (auto &m : g_amap) maps.push_back(&m);
        const AMap &m0 = *maps[a_pick((int)maps.size())];
        std::string props = prop("mapChoices", "{\"properties\":[" + prop("worldID", val(m0.world)) + "," + prop("divisionID", val(m0.division)) + "," +
                                                prop("contextID", val(m0.context)) + "," + prop("locationID", val(m0.location)) + "]}");
        const AEnc *enc_now = a_enc(ch.enc);
        int there = enc_now ? enc_now->bots : 0;       // more than were chosen: the others are like the first one, his modifiers too
        for (int b = 0; b < 4; b++) {
            const AEnemy &en = b < (int)ch.enemies.size() ? ch.enemies[b] : ch.enemies[0];
            std::vector<const ABot *> mine, r;
            for (auto &x : g_abot) if (en.hero.empty() || x.hero == en.hero) mine.push_back(&x);
            if (mine.empty()) for (auto &x : g_abot) mine.push_back(&x);
            for (auto *x : mine) if (x->rank == en.rank) r.push_back(x);
            const auto &from = r.empty() ? mine : r;
            props += "," + prop("bot_" + std::to_string(b) + "_bsdChoices", val(from[a_pick((int)from.size())]->id));
            if (b < std::max((int)ch.enemies.size(), there))
                for (int k = 0; k < k_game_amods && k < (int)en.mods.size(); k++)
                    props += "," + prop("bot_" + std::to_string(b) + "_modifierSlot_" + std::to_string(k) + "_choices", val(a_mod_val(en.mods[k])));
        }
        for (int k = 0; k < k_game_amods && k < (int)ch.player.size(); k++)
            props += "," + prop("playerModifierSlot_" + std::to_string(k) + "_choices", val(a_mod_val(ch.player[k])));
        enc += std::string(c ? "," : "") + "{\"definitionId\":" + std::to_string(ch.enc) + ",\"properties\":[" + props + "]}";
    }
    std::string title = a_trim(q.title);
    std::string custom = "{\"botLevel\":" + std::to_string(q.botlevel);
    if (!title.empty()) custom += ",\"title\":" + j_esc(title) + ",\"story\":" + j_esc(a_trim(q.story)) + ",\"story2\":" + j_esc(a_trim(q.story2));
    bool chapter_text = false;
    for (int i = 0; i < k_text_chapters && i < (int)q.chapters.size(); i++) {
        std::string n = a_trim(q.chapters[i].name), x = a_trim(q.chapters[i].text);
        if (!n.empty()) { custom += ",\"ch" + std::to_string(i + 1) + "\":" + j_esc(n); chapter_text = true; }
        if (!x.empty()) { custom += ",\"ch" + std::to_string(i + 1) + "text\":" + j_esc(x); chapter_text = true; }
    }
    std::string more;
    auto add_more = [&](size_t c, int who, const std::vector<std::string> &l) {
        for (size_t k = k_game_amods; k < l.size(); k++) { size_t at = l[k].find('@'); more += std::string(more.empty() ? "" : " ") + std::to_string(c) + ":" + std::to_string(who) + ":" + (at == std::string::npos ? "0" : l[k].substr(at + 1)) + ":" + l[k].substr(0, at); }
    };
    for (size_t c = 0; c < q.chapters.size(); c++) {
        const AEnc *e0 = a_enc(q.chapters[c].enc);
        int have = (int)q.chapters[c].enemies.size(), there = e0 ? e0->bots : 0, who = 0;
        for (int b = 0; b < std::max(have, there); b++)                             // by fighter: an enemy who comes twice is two of them
            for (int k = 0; k < (b < there ? e0->fighters[b] : 1) && who < 4; k++) add_more(c, who++, q.chapters[c].enemies[b < have ? b : 0].mods);
        add_more(c, 4, q.chapters[c].player);
    }
    if (!more.empty()) custom += ",\"more\":" + j_esc(more);
    custom += "}";
    const ABase *text_base = &g_abases[0];
    for (auto &b : g_abases) if (b.name.find("Infiltration") != std::string::npos) { text_base = &b; break; }
    const std::string &base_id = g_abases[std::max(0, std::min(q.base, (int)g_abases.size() - 1))].item;
    auto strs = [](const std::vector<std::string> &v) { std::string r; for (size_t i = 0; i < v.size(); i++) r += (i ? "," : "") + j_esc(v[i]); return r; };
    std::string chj;
    for (size_t c = 0; c < q.chapters.size(); c++) {
        const AChapter &ch = q.chapters[c];
        std::string ens;
        for (size_t i = 0; i < ch.enemies.size(); i++)
            ens += std::string(i ? "," : "") + "{\"hero\":" + j_esc(ch.enemies[i].hero) + ",\"rank\":" + std::to_string(ch.enemies[i].rank) + ",\"mods\":[" + strs(ch.enemies[i].mods) + "]}";
        chj += std::string(c ? "," : "") + "{\"style\":" + j_esc(ch.style) + ",\"diff\":" + j_esc(ch.diff) + ",\"map\":" + j_esc(ch.map) + ",\"name\":" + j_esc(ch.name) +
               ",\"text\":" + j_esc(ch.text) + ",\"enc\":" + std::to_string(ch.enc) + ",\"exact\":" + (ch.exact ? "true" : "false") + ",\"layout\":" + std::to_string(ch.layout) +
               ",\"player\":[" + strs(ch.player) + "],\"enemies\":[" + ens + "]}";
    }
    return "{\"id\":\"weekly\",\"itemId\":" + j_esc(!title.empty() || chapter_text ? text_base->item : base_id) + ",\"quantity\":1,\"creationDate\":\"\"," +
           "\"obj\":{\"data\":{\"encounters\":[" + enc + "]}},\"custom\":" + custom + ",\"builder\":{\"version\":3,\"name\":" + j_esc(q.name) +
           ",\"base\":" + j_esc(base_id) + ",\"custom\":" + custom + ",\"chapters\":[" + chj + "]}}";
}
// saves custom_arcade\<clean name>.json; returns the name ("" = failed)
static std::string a_save(AQuest &q) {
    q.name = a_clean_name(q.name);
    char dir[MAX_PATH];
    fhx_mod_file(dir, "custom_arcade");
    CreateDirectoryA(dir, nullptr);
    std::string path = std::string(dir) + "\\" + q.name + ".json", tmp = path + ".tmp";
    std::string json = a_build_item(q);
    FILE *o = fopen(tmp.c_str(), "wb");
    if (!o) return "";
    bool ok = fwrite(json.data(), 1, json.size(), o) == json.size();
    ok = fclose(o) == 0 && ok;
    if (!ok || !MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) { DeleteFileA(tmp.c_str()); return ""; }
    char m[300];
    snprintf(m, sizeof(m), "~ tool: arcade: saved custom_arcade\\%s.json (%d chapters)", q.name.c_str(), (int)q.chapters.size());
    fhx_log(m);
    return q.name;
}

// ---------------------------------------------------------------- loading (OfflineTool's LoadFile / ImportRaw)
static bool a_import_raw(const JV &j, const std::string &name, AQuest &q) {
    q = AQuest();
    const JV *obj = j.get("obj"), *data = obj ? obj->get("data") : nullptr, *encs = data ? data->get("encounters") : nullptr;
    if (encs && encs->t == JV::ARR)
        for (auto &enc : encs->a) {
            long long id = enc.num("definitionId");
            const AEnc *e = a_enc(id);
            if (!e) continue;
            AChapter ch;
            ch.enc = id; ch.exact = true; ch.style = e->group; ch.diff = e->diff.empty() ? "Medium" : e->diff;
            int n = std::max(1, e->bots);
            for (int b = 0; b < n; b++) { AEnemy en; en.rank = a_rank_known(ch.diff) ? a_rank(ch.diff) : 2; ch.enemies.push_back(en); }
            const JV *props = enc.get("properties");
            if (props && props->t == JV::ARR)
                for (auto &pr : props->a) {
                    std::string pn = pr.str("nameId");
                    const JV *vals = pr.get("values");
                    if (!vals || vals->t != JV::ARR) continue;
                    if (pn == "mapChoices" && !vals->a.empty() && vals->a[0].t == JV::OBJ) {
                        std::string loc;
                        const JV *mp = vals->a[0].get("properties");
                        if (mp && mp->t == JV::ARR)
                            for (auto &qq : mp->a) {
                                const JV *qv = qq.get("values");
                                if (qq.str("nameId") == "locationID" && qv && qv->t == JV::ARR && !qv->a.empty()) loc = qv->a[0].str("value");
                            }
                        for (auto &m : g_amap) if (m.location == loc) { ch.map = m.name; ch.layout = m.layout; break; }
                        continue;
                    }
                    if (vals->a.empty() || vals->a[0].t != JV::OBJ || !vals->a[0].get("value")) continue;
                    std::string v = vals->a[0].str("value");
                    std::string mod;
                    char *end = nullptr;
                    unsigned long long u = v.empty() ? 0 : _strtoui64(v.c_str(), &end, 10);
                    if (!v.empty() && end && !*end) {
                        unsigned long long lv = u >> 56;
                        char b[48];
                        snprintf(b, sizeof(b), "%llu", u & 0x00FFFFFFFFFFFFFFULL);
                        mod = std::string(b) + (lv > 0 ? "@" + std::to_string(lv) : "");
                    }
                    if (!pn.compare(0, 19, "playerModifierSlot_") && !mod.empty()) ch.player.push_back(mod);
                    else if (!pn.compare(0, 4, "bot_")) {
                        int b = atoi(pn.c_str() + 4);
                        if (pn.size() < 5 || !isdigit((unsigned char)pn[4]) || b >= n) continue;
                        if (pn.find("modifierSlot") != std::string::npos && !mod.empty()) ch.enemies[b].mods.push_back(mod);
                        else if (ends_with(pn, "bsdChoices"))
                            for (auto &x : g_abot) if (x.id == v) { ch.enemies[b].hero = x.hero; ch.enemies[b].rank = x.rank; break; }
                    }
                }
            q.chapters.push_back(ch);
        }
    if (q.chapters.empty()) q.chapters.push_back(a_new_chapter("Medium"));
    q.name = name;
    const JV *cu = j.get("custom");
    if (cu && cu->t == JV::OBJ) {
        if (cu->get("botLevel")) q.botlevel = (int)std::min(4LL, std::max(0LL, cu->num("botLevel")));
        q.title = cu->str("title"); q.story = cu->str("story"); q.story2 = cu->str("story2");
    }
    for (size_t i = 0; i < g_abases.size(); i++) if (g_abases[i].item == j.str("itemId")) q.base = (int)i;
    return true;
}
static bool a_load(const std::string &name, AQuest &q) {
    char dir[MAX_PATH];
    fhx_mod_file(dir, "custom_arcade");
    std::string s;
    JV j;
    if (!j_read_file(std::string(dir) + "\\" + name + ".json", &s) || !j_parse(s, j) || j.t != JV::OBJ) return false;
    const JV *b = j.get("builder");
    if (!b || b->t != JV::OBJ) return a_import_raw(j, name, q);
    q = AQuest();
    q.name = b->get("name") ? b->str("name") : name;
    q.base = 0;
    for (size_t i = 0; i < g_abases.size(); i++) if (g_abases[i].item == b->str("base")) { q.base = (int)i; break; }
    const JV *cu = b->get("custom");
    if (cu && cu->t == JV::OBJ) {
        q.botlevel = (int)cu->num("botLevel");
        q.title = cu->str("title"); q.story = cu->str("story"); q.story2 = cu->str("story2");
    }
    const JV *chs = b->get("chapters");
    if (chs && chs->t == JV::ARR)
        for (auto &c : chs->a) {
            long long enc = c.num("enc");
            const AEnc *e = a_enc(enc);
            if (!e) continue;
            AChapter ch;
            ch.enc = enc;
            const JV *st = c.get("style");
            ch.style = st ? (st->t == JV::STR ? st->s : std::string()) : e->group;
            const JV *df = c.get("diff");
            ch.diff = df && df->t == JV::STR ? df->s : (e->diff.empty() ? "Medium" : e->diff);
            const JV *ex = c.get("exact");
            ch.exact = !ex || (ex->t == JV::BOOL && ex->b);
            std::string mp = c.str("map");
            ch.map = std::find(g_a_mapnames.begin(), g_a_mapnames.end(), mp) != g_a_mapnames.end() ? mp : "";
            ch.layout = (int)c.num("layout");
            ch.name = c.str("name"); ch.text = c.str("text");
            const JV *pl = c.get("player");
            if (pl && pl->t == JV::ARR) for (auto &p : pl->a) if (p.t == JV::STR || p.t == JV::NUM) ch.player.push_back(p.s);
            const JV *ens = c.get("enemies");
            if (ens && ens->t == JV::ARR)
                for (auto &x : ens->a) {
                    AEnemy en;
                    en.hero = x.str("hero");
                    en.rank = x.get("rank") ? (int)x.num("rank") : 2;
                    if (std::find(g_a_heroes.begin(), g_a_heroes.end(), en.hero) == g_a_heroes.end()) en.hero = "";
                    const JV *ms = x.get("mods");
                    if (ms && ms->t == JV::ARR) for (auto &mm : ms->a) if (mm.t == JV::STR || mm.t == JV::NUM) en.mods.push_back(mm.s);
                    ch.enemies.push_back(en);
                }
            if (ch.enemies.empty()) { AEnemy en; en.rank = a_rank_known(ch.diff) ? a_rank(ch.diff) : 2; ch.enemies.push_back(en); }
            a_choose(ch, false);                       // an old quest: a mission with the right number of enemies (one you picked yourself stays)
            q.chapters.push_back(ch);
        }
    if (q.chapters.empty()) q.chapters.push_back(a_new_chapter("Medium"));
    return true;
}

// ---------------------------------------------------------------- the editor pages
// Arcade levels: 0 the main page (draw_tool_arcade), 1 the quest, 2 one chapter, 3 a modifier list, 4 open a quest
static int g_ar_level, g_ar_ch, g_ar_modt;        // the chapter; the modifier list: -1 = the player's, k = enemy k
static Focus g_ar_focus[5];
static Scroll g_ar_scroll[5];
static int g_ar_gen_n = 4, g_ar_gen_diff = 1, g_ar_gen_level = 0;    // the main page's random quest settings
static const char *const k_adiffs[] = { "Easy", "Medium", "Hard" };
static const char *const k_alevels[] = { "Auto (matches your gear)", "1", "2", "3", "4" };
static void ar_go(int level, int focus = 0) { g_ar_level = level; g_ar_focus[level].cur = focus; g_ar_scroll[level].off = 0; }
// an option row that steps through labels (wraps); true = *i changed
static bool a_cycle(ImDrawList *dl, float x, float y, float w, const char *label, int *i, const std::vector<std::string> &labels, bool *f) {
    int n = (int)labels.size();
    int d = w_option(dl, x, y, w, label, *i >= 0 && *i < n ? labels[*i].c_str() : "-", true, 720.0f / 1255.0f, f,
                     n >= 2 && n <= 20 ? n : 0, *i, &labels);    // short lists: the game's choice boxes
    if (!d || n == 0) return false;
    *i = ((*i < 0 ? 0 : *i) + d + n) % n;
    return true;
}
// a row that does something on Enter or a click
static bool a_action(ImDrawList *dl, float x, float y, float w, const char *label, const char *value, bool *f) {
    w_option(dl, x, y, w, label, value, false, 720.0f / 1255.0f, f);
    bool click = ImGui::IsMouseClicked(0) && ImGui::IsMouseHoveringRect(P(x, y), P(x + w, y + 48));
    if (*f && (g_enter || click)) { fhx_ui_sound(1); return true; }
    return false;
}
static std::vector<std::string> *ar_modlist(void) {
    if (g_ar_ch < 0 || g_ar_ch >= (int)g_aq.chapters.size()) return nullptr;
    AChapter &c = g_aq.chapters[g_ar_ch];
    if (g_ar_modt < 0) return &c.player;
    return g_ar_modt < (int)c.enemies.size() ? &c.enemies[g_ar_modt].mods : nullptr;
}
static void ar_quest_list(std::vector<std::string> *names) {
    static char buf[8192];
    int n = fhx_custom_quests(buf, sizeof(buf));
    names->clear();
    for (char *p = buf; n && *p;) {
        char *e = strchr(p, '\n');
        names->push_back(e ? std::string(p, e - p) : std::string(p));
        if (!e) break;
        p = e + 1;
    }
}

static void draw_arcade_editor(void) {
    bool was_editing = g_edit_row >= 0;                // Esc then ends the edit, not the page
    g_focus_frozen = was_editing;
    begin_screen("##fhu_tool", 0.78f);
    ImDrawList *dl = ImGui::GetWindowDrawList();
    focus_begin(g_ar_focus[g_ar_level], false);
    page_title(dl, "Arcade: quest editor");
    const char *desc = nullptr;
    static std::string dbuf;
    const float x = OX, w = OW, rh = ORH;              // the game's Options page layout
    bool f = false;
    if (!arcade_data_ok()) {
        text(dl, F_LIST, P(111, 300), txt(0.7f), "tools\\arcade_builder_data.js is missing or could not be read.");
        focus_end();
        g_focus_frozen = false;
        if (tool_footer(dl, nullptr)) g_ar_level = 0;
        ImGui::End();
        return;
    }
    if (!g_aq_ready) a_new_quest();
    if (g_ar_ch >= (int)g_aq.chapters.size()) g_ar_ch = (int)g_aq.chapters.size() - 1;
    int back_to = 0;
    if (g_ar_level == 1) {
        // ---- the quest
        std::string sub = g_aq.name + (g_aq_dirty ? "   (not saved)" : "");
        text(dl, F_LIST, P(117, 228), txt(0.85f), upper(sub.c_str()).c_str());
        enum { Q_OPEN, Q_NEW, Q_NAME, Q_LEVEL, Q_TITLE, Q_STORY, Q_STORY2, Q_BASE, Q_CH, Q_ADD, Q_RANDOM, Q_SAVE, Q_PLAY };
        std::vector<std::pair<int, int>> rows = { { Q_OPEN, 0 }, { Q_NEW, 0 }, { Q_NAME, 0 }, { Q_LEVEL, 0 }, { Q_TITLE, 0 }, { Q_STORY, 0 }, { Q_STORY2, 0 }, { Q_BASE, 0 } };
        for (int i = 0; i < (int)g_aq.chapters.size(); i++) rows.push_back({ Q_CH, i });
        for (int k : { Q_ADD, Q_RANDOM, Q_SAVE, Q_PLAY }) rows.push_back({ k, 0 });
        int n = (int)rows.size();
        ScrollView sv = scroll_begin(dl, g_ar_scroll[1], x, OY, w, rh * 10, rh, n, g_f->cur < n ? g_f->cur : -1);
        bool stop = false;                               // the rows changed (chapters added / replaced): the rest next frame
        int i = 0;
        for (; i < n && !stop; i++) {
            if (i < sv.first || i > sv.last) { g_f->n++; continue; }
            float y = scroll_row_y(sv, i);
            int kind = rows[i].first, ci = rows[i].second;
            std::string nv;
            f = false;
            switch (kind) {
            case Q_OPEN:
                if (a_action(dl, x, y, w, "Open a quest", "custom_arcade", &f)) ar_go(4);
                if (f) desc = "Open one of the custom quests to change it (made here or in OfflineTool.exe; quests written by hand too).";
                break;
            case Q_NEW:
                if (a_action(dl, x, y, w, "New quest", "", &f)) { a_new_quest(); stop = true; }
                if (f) desc = "Start again: one chapter, nothing saved yet.";
                break;
            case Q_NAME:
                if (w_text_row(dl, x, y, w, "Quest name", g_aq.name.c_str(), "-", &nv)) { g_aq.name = nv; g_aq_dirty = true; }
                if (g_f->cur == g_f->n - 1) desc = "The file name in custom_arcade (letters, digits, _ and -). Enter to change.";
                break;
            case Q_LEVEL: {
                std::vector<std::string> l(std::begin(k_alevels), std::end(k_alevels));
                if (a_cycle(dl, x, y, w, "Enemy level", &g_aq.botlevel, l, &f)) g_aq_dirty = true;
                if (f) desc = "The enemies' skill. Auto = matches your gear (the game's way).";
                break;
            }
            case Q_TITLE:
                if (w_text_row(dl, x, y, w, "Card title", g_aq.title.c_str(), "(the real weekly's text)", &nv)) { g_aq.title = nv; g_aq_dirty = true; }
                if (g_f->cur == g_f->n - 1) desc = "Your own title on the Weekly card. Empty = the text of the real weekly below.";
                break;
            case Q_STORY:
                if (w_text_row(dl, x, y, w, "Story line 1", g_aq.story.c_str(), "-", &nv)) { g_aq.story = nv; g_aq_dirty = true; }
                if (g_f->cur == g_f->n - 1) desc = "The card's story text (used with your own title).";
                break;
            case Q_STORY2:
                if (w_text_row(dl, x, y, w, "Story line 2", g_aq.story2.c_str(), "-", &nv)) { g_aq.story2 = nv; g_aq_dirty = true; }
                if (g_f->cur == g_f->n - 1) desc = "The card's second story line (used with your own title).";
                break;
            case Q_BASE: {
                std::vector<std::string> l;
                for (auto &b : g_abases) l.push_back(a_pretty(b.name));
                if (a_cycle(dl, x, y, w, "Real weekly text", &g_aq.base, l, &f)) g_aq_dirty = true;
                if (f) {
                    bool cht = false;
                    for (int k = 0; k < k_text_chapters && k < (int)g_aq.chapters.size(); k++) cht |= !a_trim(g_aq.chapters[k].name).empty() || !a_trim(g_aq.chapters[k].text).empty();
                    desc = !a_trim(g_aq.title).empty() ? "Not used now: the card has your own title." :
                           cht ? "Not used now: chapters have their own text (the Infiltration weekly's card; give it a title too)." :
                                 "Whose text the Weekly card shows when there is no title of your own.";
                }
                break;
            }
            case Q_CH: {
                std::string label = "Chapter " + std::to_string(ci + 1), v = a_chapter_text(ci);
                if (a_action(dl, x, y, w, label.c_str(), v.c_str(), &f)) { g_ar_ch = ci; ar_go(2); }
                if (f) desc = "Enter to change this chapter: mission type, difficulty, map, enemies, modifiers.";
                break;
            }
            case Q_ADD:
                if (a_action(dl, x, y, w, "Add a chapter", k_adiffs[g_ar_gen_diff], &f)) { g_aq.chapters.push_back(a_new_chapter(k_adiffs[g_ar_gen_diff])); g_aq_dirty = true; stop = true; }
                if (f) desc = "A new chapter at the end (the difficulty of the random quest settings on the first page).";
                break;
            case Q_RANDOM: {
                std::string v = std::to_string(g_ar_gen_n) + " chapters, " + k_adiffs[g_ar_gen_diff];
                if (a_action(dl, x, y, w, "Random chapters", v.c_str(), &f)) {
                    g_aq.chapters.clear();
                    for (int k = 0; k < g_ar_gen_n; k++) g_aq.chapters.push_back(a_random_chapter(k_adiffs[g_ar_gen_diff]));
                    g_aq_dirty = true;
                    stop = true;
                }
                if (f) desc = "Replace all chapters with random ones (count and difficulty: the random quest settings on the first page).";
                break;
            }
            case Q_SAVE:
            case Q_PLAY: {
                const char *lab = kind == Q_SAVE ? "Save" : "Save and put it on the Weekly card";
                std::string v = "custom_arcade\\" + a_clean_name(g_aq.name) + ".json";
                if (a_action(dl, x, y, w, lab, v.c_str(), &f)) {
                    std::string nm = a_save(g_aq);
                    if (nm.empty()) tool_note("Could not save custom_arcade\\" + a_clean_name(g_aq.name) + ".json.");
                    else {
                        g_aq_dirty = false;
                        if (kind == Q_PLAY) { fhx_cmd(("fh_arcade " + nm).c_str()); tool_note(nm + " is saved and on the Weekly card (Arcade > Weekly)."); }
                        else tool_note("Saved custom_arcade\\" + nm + ".json (opens in OfflineTool too).");
                    }
                }
                if (f) desc = kind == Q_SAVE ? "Save the quest (a file of the same name is replaced)." : "Save it, then the Weekly card plays it (fh_arcade).";
                break;
            }
            }
        }
        for (; i < n; i++) g_f->n++;
        scroll_end(sv);
        back_to = 0;
    } else if (g_ar_level == 2) {
        // ---- one chapter
        AChapter &c = g_aq.chapters[g_ar_ch];
        a_choose(c, false);
        std::string sub = "Chapter " + std::to_string(g_ar_ch + 1) + " of " + std::to_string(g_aq.chapters.size()) + "   " + g_aq.name + (g_aq_dirty ? "   (not saved)" : "");
        text(dl, F_LIST, P(117, 228), txt(0.85f), upper(sub.c_str()).c_str());
        enum { C_TYPE, C_DIFF, C_MAP, C_LAYOUT, C_NAME, C_TEXT, C_PLAYER, C_COUNT, C_EHERO, C_ERANK, C_EMODS, C_MISSION, C_ANOTHER, C_UP, C_DOWN, C_COPY, C_REMOVE };
        std::vector<std::pair<int, int>> rows = { { C_TYPE, 0 }, { C_DIFF, 0 }, { C_MAP, 0 } };
        if (!c.map.empty()) rows.push_back({ C_LAYOUT, 0 });
        rows.push_back({ C_NAME, 0 }); rows.push_back({ C_TEXT, 0 }); rows.push_back({ C_PLAYER, 0 }); rows.push_back({ C_COUNT, 0 });
        for (int k = 0; k < (int)c.enemies.size(); k++) { rows.push_back({ C_EHERO, k }); rows.push_back({ C_ERANK, k }); rows.push_back({ C_EMODS, k }); }
        for (int k : { C_MISSION, C_ANOTHER, C_UP, C_DOWN, C_COPY, C_REMOVE }) rows.push_back({ k, 0 });
        int n = (int)rows.size();
        ScrollView sv = scroll_begin(dl, g_ar_scroll[2], x, OY, w, rh * 10, rh, n, g_f->cur < n ? g_f->cur : -1);
        bool stop = false, own_text = g_ar_ch < k_text_chapters;
        int i = 0;
        for (; i < n && !stop; i++) {
            if (i < sv.first || i > sv.last) { g_f->n++; continue; }
            float y = scroll_row_y(sv, i);
            int kind = rows[i].first, k = rows[i].second;
            std::string nv;
            f = false;
            switch (kind) {
            case C_TYPE: {
                std::vector<std::string> keys = { "" }, labels;
                for (auto &s : g_a_styles) keys.push_back(s);
                for (auto &s : g_a_weeklies) keys.push_back(s);
                for (auto &s : keys) labels.push_back(a_style_name(s));
                int si = 0;
                for (int j = 0; j < (int)keys.size(); j++) if (keys[j] == c.style) si = j;
                if (a_cycle(dl, x, y, w, "Mission type", &si, labels, &f)) {
                    c.style = keys[si];
                    int mx = a_max_enemies(c.style);
                    if ((int)c.enemies.size() > mx) c.enemies.resize(mx);
                    c.exact = false;
                    a_choose(c, true);
                    g_aq_dirty = true;
                    stop = true;
                }
                if (f) desc = a_style_info(c.style);
                break;
            }
            case C_DIFF: {
                int di = c.diff == "Easy" ? 0 : c.diff == "Hard" ? 2 : 1;
                std::vector<std::string> l(std::begin(k_adiffs), std::end(k_adiffs));
                if (a_cycle(dl, x, y, w, "Difficulty", &di, l, &f)) { c.diff = k_adiffs[di]; c.exact = false; a_choose(c, true); g_aq_dirty = true; }
                if (f) desc = "Which of the type's missions it picks (enemy ranks are set per enemy below).";
                break;
            }
            case C_MAP: {
                std::vector<std::string> l = { "Random map" };
                for (auto &m : g_a_mapnames) l.push_back(m);
                int mi = 0;
                for (int j = 1; j < (int)l.size(); j++) if (l[j] == c.map) mi = j;
                if (a_cycle(dl, x, y, w, "Map", &mi, l, &f)) { c.map = mi == 0 ? "" : l[mi]; c.layout = 0; g_aq_dirty = true; stop = true; }
                if (f) desc = "Where it is fought. Random map = a new pick every time the quest is saved.";
                break;
            }
            case C_LAYOUT: {
                std::vector<std::string> l = { "Any layout" };
                std::vector<int> lay = { 0 };
                for (auto &m : g_amap) if (m.name == c.map) { l.push_back("Layout " + std::to_string(m.layout)); lay.push_back(m.layout); }
                int li = 0;
                for (int j = 1; j < (int)lay.size(); j++) if (lay[j] == c.layout) li = j;
                if (a_cycle(dl, x, y, w, "Map layout", &li, l, &f)) { c.layout = lay[li]; g_aq_dirty = true; }
                if (f) desc = "The map's layouts (the mode it is set up for).";
                break;
            }
            case C_NAME:
            case C_TEXT:
                if (!own_text) {
                    w_option(dl, x, y, w, kind == C_NAME ? "Chapter name" : "Chapter text", "(chapters 1-4 only)", false, 720.0f / 1255.0f, &f);
                    if (f) desc = "Only chapters 1-4 can have their own name and text.";
                } else {
                    std::string &t = kind == C_NAME ? c.name : c.text;
                    if (w_text_row(dl, x, y, w, kind == C_NAME ? "Chapter name" : "Chapter text", t.c_str(), "(the game's)", &nv)) { t = nv; g_aq_dirty = true; }
                    if (g_f->cur == g_f->n - 1) desc = "Empty = the game's text for this chapter. Own text uses the Infiltration weekly's card (give the quest a title too).";
                }
                break;
            case C_PLAYER: {
                std::string v = a_mods_text(c.player);
                if (a_action(dl, x, y, w, "Your modifiers", v.c_str(), &f)) { g_ar_modt = -1; ar_go(3); }
                if (f) desc = "Modifiers on you in this chapter. Enter to change.";
                break;
            }
            case C_COUNT: {
                int ne = (int)c.enemies.size(), mx = a_max_enemies(c.style);
                std::vector<std::string> nums;
                for (int k2 = 1; k2 <= mx; k2++) nums.push_back(std::to_string(k2));
                int d = w_option(dl, x, y, w, "Enemies", std::to_string(ne).c_str(), true, 720.0f / 1255.0f, &f, mx >= 2 ? mx : 0, ne - 1, &nums);
                int want = std::min(mx, std::max(1, ne + d));                                              // a box clicked: more than one step
                while ((int)c.enemies.size() < want) { AEnemy e; e.rank = a_rank(c.diff); c.enemies.push_back(e); }   // OfflineTool's Add enemy
                while ((int)c.enemies.size() > want) c.enemies.pop_back();                                 // its Remove enemy (the last)
                if ((int)c.enemies.size() != ne) { a_choose(c, true); g_aq_dirty = true; stop = true; }
                else if (d > 0) tool_note("This mission type has at most " + std::to_string(mx) + " enemies.");
                if (f) { dbuf = "How many enemy heroes (this mission type has at most " + std::to_string(mx) + "). Fewer removes the last one."; desc = dbuf.c_str(); }
                break;
            }
            case C_EHERO: {
                std::vector<std::string> l = { "Random" };
                for (auto &h : g_a_heroes) l.push_back(h);
                int hi = 0;
                for (int j = 1; j < (int)l.size(); j++) if (l[j] == c.enemies[k].hero) hi = j;
                std::string lab = "Enemy " + std::to_string(k + 1);
                if (a_cycle(dl, x, y, w, lab.c_str(), &hi, l, &f)) { c.enemies[k].hero = hi == 0 ? "" : l[hi]; g_aq_dirty = true; }
                if (f) desc = "The enemy hero (Random = any hero of that rank).";
                break;
            }
            case C_ERANK: {
                int r = std::min(std::max(c.enemies[k].rank, 1), 3) - 1;
                std::vector<std::string> l = { "1", "2", "3" };
                std::string lab = "Enemy " + std::to_string(k + 1) + " rank";
                if (a_cycle(dl, x, y, w, lab.c_str(), &r, l, &f)) { c.enemies[k].rank = r + 1; g_aq_dirty = true; }
                if (f) desc = "1 easy, 2 medium, 3 hard.";
                break;
            }
            case C_EMODS: {
                std::string v = a_mods_text(c.enemies[k].mods), lab = "Enemy " + std::to_string(k + 1) + " modifiers";
                if (a_action(dl, x, y, w, lab.c_str(), v.c_str(), &f)) { g_ar_modt = k; ar_go(3); }
                if (f) desc = "Modifiers on this enemy. Enter to change.";
                break;
            }
            case C_MISSION: {
                auto cands = a_candidates(c.style, (int)c.enemies.size(), c.diff);
                const AEnc *cur = a_enc(c.enc);
                if (cur && std::find(cands.begin(), cands.end(), cur) == cands.end()) cands.push_back(cur);
                std::vector<std::string> l;
                int mi = 0;
                for (int j = 0; j < (int)cands.size(); j++) { l.push_back(a_style_name(cands[j]->group) + "  -  " + cands[j]->label); if (cands[j] == cur) mi = j; }
                if (!c.exact && mi < (int)l.size()) l[mi] += "   (picked at random)";
                if (a_cycle(dl, x, y, w, "Mission", &mi, l, &f)) { c.enc = cands[mi]->id; c.exact = true; g_aq_dirty = true; }
                if (f) {
                    dbuf = "The exact mission (Left / Right to pick one yourself).";
                    std::string note = a_mission_note(cur, (int)c.enemies.size());
                    if (!note.empty()) dbuf += "  " + note;
                    desc = dbuf.c_str();
                }
                break;
            }
            case C_ANOTHER:
                if (a_action(dl, x, y, w, "Another random mission", "", &f)) { a_choose(c, true); g_aq_dirty = true; }
                if (f) desc = "Pick another mission of this type and difficulty at random.";
                break;
            case C_UP:
            case C_DOWN: {
                int j = g_ar_ch + (kind == C_UP ? -1 : 1);
                if (a_action(dl, x, y, w, kind == C_UP ? "Move up" : "Move down", "", &f) && j >= 0 && j < (int)g_aq.chapters.size()) {
                    std::swap(g_aq.chapters[g_ar_ch], g_aq.chapters[j]);
                    g_ar_ch = j;
                    g_aq_dirty = true;
                    stop = true;
                }
                if (f) desc = kind == C_UP ? "Swap this chapter with the one before it." : "Swap this chapter with the one after it.";
                break;
            }
            case C_COPY:
                if (a_action(dl, x, y, w, "Copy", "", &f)) {
                    AChapter cp = c;
                    g_aq.chapters.insert(g_aq.chapters.begin() + g_ar_ch + 1, cp);
                    g_ar_ch++;
                    g_aq_dirty = true;
                    stop = true;
                }
                if (f) desc = "A copy of this chapter right after it (then shown).";
                break;
            case C_REMOVE:
                if (a_action(dl, x, y, w, "Remove", "", &f)) {
                    if (g_aq.chapters.size() > 1) {
                        int at = g_ar_ch;
                        g_aq.chapters.erase(g_aq.chapters.begin() + at);
                        g_ar_ch = std::max(0, at - 1);
                        g_aq_dirty = true;
                        ar_go(1, 8 + g_ar_ch);
                    } else tool_note("A quest needs at least one chapter.");
                    stop = true;
                }
                if (f) desc = "Remove this chapter from the quest.";
                break;
            }
        }
        for (; i < n; i++) g_f->n++;
        scroll_end(sv);
        back_to = 1;
    } else if (g_ar_level == 3) {
        // ---- a modifier list (OfflineTool's EditMods: up to 40, each Auto / I / II / III)
        std::vector<std::string> *lst = ar_modlist();
        if (!lst) { ar_go(2); focus_end(); g_focus_frozen = false; ImGui::End(); return; }
        std::string sub = (g_ar_modt < 0 ? std::string("Your modifiers") : "Enemy " + std::to_string(g_ar_modt + 1) + " modifiers") +
                          ", chapter " + std::to_string(g_ar_ch + 1) + "   (" + std::to_string(lst->size()) + " on)";
        text(dl, F_LIST, P(117, 228), txt(0.85f), upper(sub.c_str()).c_str());
        static const char *const order[] = { "Offensive", "Defensive", "Buff", "Special", "Drawback" };
        auto rank_of = [&](const AMod &m) { if (m.internal) return 9; for (int j = 0; j < 5; j++) if (m.category == order[j]) return j; return -1; };
        std::vector<const AMod *> mods;
        for (auto &m : g_amod) {
            bool in = false;
            for (auto &e : *lst) if (e.substr(0, e.find('@')) == m.id) in = true;
            if (!m.internal || in) mods.push_back(&m);
        }
        std::stable_sort(mods.begin(), mods.end(), [&](const AMod *a, const AMod *b) {
            int ra = rank_of(*a), rb = rank_of(*b);
            if (ra != rb) return ra < rb;
            return _stricmp((a->internal ? a->name : a->title).c_str(), (b->internal ? b->name : b->title).c_str()) < 0;
        });
        int n = (int)mods.size();
        const AMod *shown = nullptr;
        int shown_lv = 1;
        ScrollView sv = scroll_begin(dl, g_ar_scroll[3], x, OY, w, MOD_RH * 9.5f, MOD_RH, n, g_f->cur < n ? g_f->cur : -1);
        int i = 0;
        bool stop = false;
        for (; i < n && !stop; i++) {
            if (i < sv.first || i > sv.last) { g_f->n++; continue; }
            const AMod &m = *mods[i];
            float y = scroll_row_y(sv, i);
            int st = 0;                               // 0 off, 1 Auto, 2..4 = I..III
            for (auto &e : *lst) if (e.substr(0, e.find('@')) == m.id) { size_t at = e.find('@'); st = 1 + (at != std::string::npos ? std::min(3, std::max(0, atoi(e.c_str() + at + 1))) : 0); }
            f = false;
            static const char *const boxes[] = { "OFF", "AUTO", "I", "II", "III" };
            int ns = w_mod_row(dl, x, y, w, strtoull(m.id.c_str(), nullptr, 10), (m.internal ? a_pretty(m.name) : m.title).c_str(), m.internal ? "Internal" : m.category.c_str(), boxes, 5, st, &f);
            bool d = ns >= 0;
            if (!d) ns = st;
            if (f) { shown = &m; shown_lv = ns - 1; }
            bool every = false;                       // 1 2 3 = that strength at once, 0 = Auto; with Shift for all that are on
            if (f && !g_focus_frozen)
                for (int k = 0; k < 4; k++)
                    if (ImGui::IsKeyPressed((ImGuiKey)(ImGuiKey_0 + k), false) || ImGui::IsKeyPressed((ImGuiKey)(ImGuiKey_Keypad0 + k), false)) { ns = k + 1; every = ImGui::GetIO().KeyShift; }
            if (d || ns != st || every) {
                if (st == 0 && ns != 0 && !every && (int)lst->size() >= k_max_amods) tool_note("At most 40: switch one off first.");
                else {
                    // the list again in this order (like OfflineTool's OK): every row that is on
                    std::vector<std::string> out;
                    for (auto *mm : mods) {
                        int s2 = 0;
                        if (mm == &m && !every) s2 = ns;
                        else for (auto &e : *lst) if (e.substr(0, e.find('@')) == mm->id) { size_t at = e.find('@'); s2 = every ? ns : 1 + (at != std::string::npos ? std::min(3, std::max(0, atoi(e.c_str() + at + 1))) : 0); }
                        if (s2 > 0) out.push_back(mm->id + (s2 > 1 ? "@" + std::to_string(s2 - 1) : ""));
                    }
                    if ((int)out.size() > k_max_amods) out.resize(k_max_amods);
                    *lst = out;
                    g_aq_dirty = true;
                    stop = true;
                }
            }
            if (f) desc = "Left / Right or a click: Off, Auto, I, II, III. Keys 1 2 3: that strength, 0: Auto, with Shift for all that are on.";
        }
        for (; i < n; i++) g_f->n++;
        scroll_end(sv);
        if (shown) mod_box(dl, strtoull(shown->id.c_str(), nullptr, 10), shown_lv, (shown->internal ? a_pretty(shown->name) : shown->title).c_str(), shown->internal ? "Internal" : shown->category.c_str(),
                           shown->internal ? "Internal part of another modifier (advanced)." : shown->desc.c_str(), false);
        back_to = 2;
    } else {
        // ---- open a quest
        static std::vector<std::string> names;
        static ULONGLONG at;
        if (GetTickCount64() - at > 2000) { ar_quest_list(&names); at = GetTickCount64(); }
        text(dl, F_LIST, P(117, 228), txt(0.85f), "OPEN A QUEST");
        int n = (int)names.size();
        ScrollView sv = scroll_begin(dl, g_ar_scroll[4], 86, OY - 20, 900, 68 * 8, 68, n, g_f->cur);
        for (int i = 0; i < n; i++) {
            if (i < sv.first || i > sv.last) { g_f->n++; continue; }
            if (w_list_item(dl, 86, scroll_row_y(sv, i), 900, names[i].c_str())) {
                AQuest q;
                if (a_load(names[i], q)) { g_aq = q; g_aq_ready = true; g_aq_dirty = false; ar_go(1); tool_note("Opened " + names[i] + ".json."); }
                else tool_note("Could not read custom_arcade\\" + names[i] + ".json.");
            }
            if (g_f->cur == i) desc = "Open this quest (the one in the editor now is replaced; save it first if needed).";
        }
        scroll_end(sv);
        if (!n) text(dl, F_LIST, P(111, 300), txt(0.7f), "No custom quests yet.");
        back_to = 1;
    }
    if (const char *note = tool_note_now()) desc = note;
    focus_end();
    if (g_aq_dirty && g_ar_level >= 1 && g_ar_level <= 3) g_tf_apply = "Save quest";    // only while there is something to save
    bool back = tool_footer(dl, desc, g_ar_level < 3);
    if (g_tf_hit == 3) {
        std::string nm = a_save(g_aq);
        if (nm.empty()) tool_note("Could not save custom_arcade\\" + a_clean_name(g_aq.name) + ".json.");
        else { g_aq_dirty = false; tool_note("Saved custom_arcade\\" + nm + ".json (opens in OfflineTool too)."); }
    }
    g_focus_frozen = false;
    if (back && !was_editing && g_ar_level > 0) {
        int from = g_ar_level;
        g_ar_level = back_to;
        if (from == 2 && back_to == 1) g_ar_focus[1].cur = 8 + g_ar_ch;          // back on that chapter's row
        if (from == 3) { /* the focus of level 2 is kept */ }
    }
    ImGui::End();
}
