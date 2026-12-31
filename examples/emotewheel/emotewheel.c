/* emotewheel: any emote of your hero in the middle of a match (API version 8, 2026-12-19).
 * The wheel's key (F5; fh_emotewheel key <a key> changes it) opens a wheel of 8 favourites: the mouse or the arrow keys pick one,
 * a click or Enter plays it. Controller: both sticks pressed (L3 + R3; fh_emotewheel pad changes it), a stick points at an emote, A plays it. Key 1 shows every emote of the hero, key 2 there puts one on the wheel or takes it off.
 * Favourites are kept per emote name (the same emotes exist for most heroes) in mods\emotewheel.ini, next to the DLL.
 * Paired emotes: your hero waits until somebody next to him answers.
 * Shows emote_list, load_emote, play_emote_id, fighting, text_button and a key of a mod's own. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "fhu_api.h"

#define MAXE 400
#define FAVS 8
static const fhu_api *A;
static fhu_emote_info g_e[MAXE];                 /* filled on the main thread before the screen opens */
static volatile int g_n;
static char g_fav[FAVS][64];                     /* names, "" = empty place */
static int g_all;                                /* 1 = the page with every emote */
static volatile LONG64 g_play;                   /* picked on the render thread, played on the main thread */
static volatile LONG64 g_want;                   /* looked at on the render thread: loaded on the main thread */
static volatile LONG g_save;
static int g_key = VK_F5;
static unsigned g_pad = FHU_PAD_L3 | FHU_PAD_R3;  /* held together = open / close, 0 = off */
static volatile LONG g_point = -1;               /* the wheel place a stick points at (main thread), -1 = none */
static char g_ini[MAX_PATH], g_msg[120];

static void save(void) {
    char k[8], v[16];
    for (int i = 0; i < FAVS; i++) { snprintf(k, sizeof(k), "%d", i + 1); WritePrivateProfileStringA("favourites", k, g_fav[i], g_ini); }
    snprintf(v, sizeof(v), "%d", g_key);
    WritePrivateProfileStringA("wheel", "key", v, g_ini);
    snprintf(v, sizeof(v), "%u", g_pad);
    WritePrivateProfileStringA("wheel", "pad", v, g_ini);
}
static void load(void) {
    char k[8];
    for (int i = 0; i < FAVS; i++) { snprintf(k, sizeof(k), "%d", i + 1); GetPrivateProfileStringA("favourites", k, "", g_fav[i], sizeof(g_fav[i]), g_ini); }
    g_key = GetPrivateProfileIntA("wheel", "key", VK_F5, g_ini);
    g_pad = GetPrivateProfileIntA("wheel", "pad", FHU_PAD_L3 | FHU_PAD_R3, g_ini);
}
static int find(const char *name) { for (int i = 0; *name && i < g_n; i++) if (!_stricmp(g_e[i].name, name)) return i; return -1; }
static int fav_at(const char *name) { for (int i = 0; *name && i < FAVS; i++) if (!_stricmp(g_fav[i], name)) return i; return -1; }
static void fav_flip(const char *name) {
    int at = fav_at(name);
    if (at >= 0) g_fav[at][0] = 0;
    else { for (int i = 0; i < FAVS; i++) if (!g_fav[i][0]) { snprintf(g_fav[i], sizeof(g_fav[i]), "%s", name); break; } }
    InterlockedExchange(&g_save, 1);
}

static int kind(const fhu_emote_info *e) { return e->combat ? 2 : e->paired ? 1 : 0; }
static int by_name(const void *a, const void *b) { return _stricmp(((const fhu_emote_info *)a)->name, ((const fhu_emote_info *)b)->name); }
static void refresh(void) {                      /* main thread */
    static fhu_emote_info t[MAXE];
    int n = A->emote_list(NULL, t, MAXE), m = 0, any = 0;
    if (n > MAXE) n = MAXE;
    g_n = 0;
    for (int pass = 0; pass < 3; pass++)         /* free roam first, then for two, then combat; one line per name */
        for (int i = 0; i < n; i++) {
            if (kind(&t[i]) != pass || !t[i].name[0]) continue;
            int dup = 0;
            for (int j = 0; j < m && !dup; j++) dup = !_stricmp(g_e[j].name, t[i].name);
            if (!dup) g_e[m++] = t[i];
        }
    for (int from = 0; from < m; ) {             /* A-Z within each kind */
        int to = from;
        while (to < m && kind(&g_e[to]) == kind(&g_e[from])) to++;
        qsort(g_e + from, (size_t)(to - from), sizeof(g_e[0]), by_name);
        from = to;
    }
    g_n = m;
    for (int i = 0; i < FAVS; i++) any |= g_fav[i][0] != 0;
    if (!any) for (int i = 0; i < FAVS && i < m; i++) snprintf(g_fav[i], sizeof(g_fav[i]), "%s", g_e[i].name);
    for (int i = 0; i < FAVS; i++) { int k = find(g_fav[i]); if (k >= 0) A->load_emote(g_e[k].id); }      /* ready when picked */
}
static void open_wheel(void) {
    refresh();
    if (!g_n) { A->print("fh_emotewheel: only in a match"); return; }
    g_all = 0;
    A->open_screen("emotewheel");
}

static void pick(const fhu_ui *ui, int i) { InterlockedExchange64(&g_play, (LONG64)g_e[i].id); ui->close(); }
static void centred(const fhu_ui *ui, float x, float y, int font, const char *s, float a) { ui->text(x - ui->text_width(font, s) / 2, y, font, s, a, 0); }

static const char *note(const fhu_emote_info *e) {
    return e->paired ? "For two: somebody next to you answers" : e->combat ? "Combat emote: in guard mode" : "Free roam emote";
}
static void hover(int i) { static int last = -1; if (i != last) { last = i; if (i >= 0) InterlockedExchange64(&g_want, (LONG64)g_e[i].id); } }   /* load it already */
static void draw_wheel(const fhu_ui *ui) {
    static const fhu_legend lg[] = { { FHU_KEY_ENTER, "Play" }, { FHU_KEY_1, "All emotes" }, { FHU_KEY_ESC, "Close" } };
    const float cx = 960, cy = 500, rx = 470, ry = 300, w = 300, h = 84;
    int map[FAVS], n = 0, foc, point = g_point;
    ui->begin(0.45f, 1);
    for (int k = 0, at = 0; k < FAVS && point >= 0; k++) if (find(g_fav[k]) >= 0) { if (k == point) ui->set_focus(at); at++; }
    for (int k = 0; k < FAVS; k++) {             /* clockwise from the top */
        int i = find(g_fav[k]);
        float an = (float)(k * 6.2831853 / FAVS), x = cx + rx * sinf(an) - w / 2, y = cy - ry * cosf(an) - h / 2;
        if (i < 0) { ui->rect(x, y, w, h, 0x00000050u); continue; }
        map[n++] = i;
        if (ui->text_button(x, y, w, h, g_e[i].name)) pick(ui, i);
    }
    foc = ui->focused();
    if (foc >= 0 && foc < n) {
        hover(map[foc]);
        centred(ui, cx, cy - 24, FHU_FONT_LIST, g_e[map[foc]].name, 1.0f);
        centred(ui, cx, cy + 24, FHU_FONT_DESC, note(&g_e[map[foc]]), 0.7f);
    } else if (!n) centred(ui, cx, cy - 12, FHU_FONT_DESC, "Nothing on the wheel yet: press 1", 1.0f);
    int c = ui->footer("Your favourite emotes. Any emote of this hero can be put here.", lg, 3);
    if (c == 1 || ui->key(FHU_KEY_1)) g_all = 1;
    else if (c == 2 || ui->key(FHU_KEY_ESC)) { A->ui_sound(2); ui->close(); }
    ui->end();
}
static void draw_all(const fhu_ui *ui) {
    static const fhu_legend lg[] = { { FHU_KEY_ENTER, "Play" }, { FHU_KEY_2, "On the wheel / off" }, { FHU_KEY_1, "Wheel" }, { FHU_KEY_ESC, "Close" } };
    const float x0 = 90, y0 = 270, w = 334, h = 76, gap = 10, rh = h + gap;
    const int cols = 5;
    int rows = (g_n + cols - 1) / cols, first = 0, last = -1, foc;
    ui->begin(0.78f, 1);
    ui->title("Emotes", 0);
    foc = ui->focused();                         /* up and down: a row */
    if (ui->key(FHU_KEY_UP) && foc >= cols) ui->set_focus(foc - cols);
    else if (ui->key(FHU_KEY_DOWN) && foc >= 0 && foc + cols < g_n) ui->set_focus(foc + cols);
    foc = ui->focused();
    ui->list_begin(0, x0, y0, cols * (w + gap) + 10, rh * 7, rh, rows, foc >= 0 ? foc / cols : -1, &first, &last);
    for (int r = 0; r < rows; r++) {
        int from = r * cols, to = from + cols < g_n ? from + cols : g_n;
        if (r < first || r > last) { ui->skip(to - from); continue; }
        float y = ui->list_row_y(r);
        for (int i = from; i < to; i++) {
            float x = x0 + (i - from) * (w + gap);
            if (ui->text_button(x, y, w, h, g_e[i].name)) pick(ui, i);
            if (fav_at(g_e[i].name) >= 0) ui->rect(x, y, 6, h, 0xFFFFFFE0u);      /* on the wheel */
        }
    }
    ui->list_end();
    foc = ui->focused();
    char t[200] = "";
    if (foc >= 0 && foc < g_n) {
        hover(foc);
        snprintf(t, sizeof(t), "%s%s. The white mark = on your wheel (8 places).", note(&g_e[foc]), fav_at(g_e[foc].name) >= 0 ? ", on the wheel" : "");
    }
    int c = ui->footer(t, lg, 4);
    if ((c == 1 || ui->key(FHU_KEY_2)) && foc >= 0 && foc < g_n) { fav_flip(g_e[foc].name); A->ui_sound(1); }
    else if (c == 2 || ui->key(FHU_KEY_1)) g_all = 0;
    else if (c == 3 || ui->key(FHU_KEY_ESC)) { A->ui_sound(2); ui->close(); }
    ui->end();
}
static void draw(const fhu_ui *ui, void *user) { (void)user; if (g_all) draw_all(ui); else draw_wheel(ui); }

static void on_frame(const fhu_event *e, void *user) {
    static int was;
    (void)e; (void)user;
    if (InterlockedExchange(&g_save, 0)) save();
    static int ready;                            /* the wheel's emotes are loaded when the fight starts */
    if (!A->in_match()) ready = 0;
    else if (!ready && A->fighting()) { ready = 1; refresh(); }
    LONG64 want = InterlockedExchange64(&g_want, 0), id = InterlockedExchange64(&g_play, 0);
    if (want) A->load_emote((uint64_t)want);
    fhu_pad pad;                                 /* the wheel on a controller */
    static ULONGLONG wait;
    static uint64_t next;
    static int padwas;
    int has = A->pad(&pad), combo = has && g_pad && (pad.buttons & g_pad) == g_pad;
    float px = fabsf(pad.rx) + fabsf(pad.ry) > fabsf(pad.lx) + fabsf(pad.ly) ? pad.rx : pad.lx, py = px == pad.rx ? pad.ry : pad.ly;
    g_point = has && !strcmp(A->screen(), "emotewheel") && px * px + py * py > 0.3f ? ((int)floorf(atan2f(px, py) / 6.2831853f * FAVS + 0.5f) + FAVS) % FAVS : -1;
    if (id) { next = (uint64_t)id; wait = GetTickCount64(); }
    /* a stick still pushed would walk him out of the emote at once: wait for it, at most a second */
    if (next && (pad.lx * pad.lx + pad.ly * pad.ly < 0.1f || GetTickCount64() - wait > 1000)) {
        if (!A->play_emote_id(next)) A->log("emotewheel: the emote can't be played now");
        next = 0;
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    int down = pid == GetCurrentProcessId() && (GetAsyncKeyState(g_key) & 0x8000) != 0;
    if (down && !was) {
        if (!strcmp(A->screen(), "emotewheel")) A->close_screen();
        else if (!A->screen()[0] && A->fighting()) open_wheel();
    }
    was = down;
    if (combo && !padwas) {
        if (!strcmp(A->screen(), "emotewheel")) A->close_screen();
        else if (!A->screen()[0] && A->fighting()) open_wheel();
    }
    padwas = combo;
}
static const struct { const char *name; unsigned b; } k_pad[] = { { "up", FHU_PAD_UP }, { "down", FHU_PAD_DOWN }, { "left", FHU_PAD_LEFT }, { "right", FHU_PAD_RIGHT },
    { "start", FHU_PAD_START }, { "back", FHU_PAD_BACK }, { "l3", FHU_PAD_L3 }, { "r3", FHU_PAD_R3 }, { "lb", FHU_PAD_LB }, { "rb", FHU_PAD_RB }, { "lt", FHU_PAD_LT },
    { "rt", FHU_PAD_RT }, { "a", FHU_PAD_A }, { "b", FHU_PAD_B }, { "x", FHU_PAD_X }, { "y", FHU_PAD_Y } };
static void pad_command(const char *t) {         /* pad l3+r3 | 0 */
    unsigned b = 0;
    char w[8];
    while (*t == ' ') t++;
    for (const char *p = t; *p; ) {
        int n = 0, hit = 0;
        while (p[n] && p[n] != '+' && p[n] != ' ') n++;
        if (n > 0 && n < (int)sizeof(w)) {
            memcpy(w, p, (size_t)n); w[n] = 0;
            for (size_t i = 0; i < sizeof(k_pad) / sizeof(k_pad[0]); i++) if (!_stricmp(k_pad[i].name, w)) { b |= k_pad[i].b; hit = 1; }
        }
        if (!hit) { b = 0; break; }
        p += n;
        while (*p == '+' || *p == ' ') p++;
    }
    if (!b && strcmp(t, "0") && _stricmp(t, "off")) { A->print("Usage: fh_emotewheel pad l3+r3 | back+y | ... | 0"); return; }
    g_pad = b;
    save();
    snprintf(g_msg, sizeof(g_msg), "fh_emotewheel: controller %s", b ? t : "off");
    A->print(g_msg);
}
static void command(const char *args, void *user) {
    char k[16] = "", m[120];
    (void)user;
    if (sscanf(args, "key %15s", k) == 1) {
        int v = 0;
        if ((k[0] == 'f' || k[0] == 'F') && k[1]) { int f = atoi(k + 1); if (f >= 1 && f <= 12) v = VK_F1 + f - 1; }
        else if (!_stricmp(k, "mouse4")) v = VK_XBUTTON1;
        else if (!_stricmp(k, "mouse5")) v = VK_XBUTTON2;
        else if (k[0] && !k[1]) v = VkKeyScanA(k[0]) & 0xFF;
        if (!v || v == 0xFF) { A->print("fh_emotewheel key <f1-f12, a letter, mouse4 or mouse5>"); return; }
        g_key = v;
        save();
        snprintf(m, sizeof(m), "fh_emotewheel: the key is %s now", k);
        A->print(m);
        return;
    }
    if (!strncmp(args, "pad", 3)) { pad_command(args + 3); return; }
    open_wheel();
}

__declspec(dllexport) int fhu_mod_init(const fhu_api *a) {
    A = a;
    if (a->version < 8) { a->log("emotewheel: needs Unchained mod API 8 or newer (this one is %u)", (unsigned)a->version); return 1; }
    snprintf(g_ini, sizeof(g_ini), "%s\\mods\\emotewheel.ini", a->mod_dir);
    load();
    a->add_command("fh_emotewheel", "Any emote of your hero on a wheel (F5, controller L3+R3); key <f5, mouse4> or pad <l3+r3> changes it", "key f5|pad l3+r3", command, NULL);
    a->on(FHU_EV_FRAME, on_frame, NULL);
    a->add_screen("emotewheel", draw, NULL);
    return 0;
}
