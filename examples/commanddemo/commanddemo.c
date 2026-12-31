/* commanddemo: running console commands from a mod (API version 7, 2026-12-18).
 * Adds fh_bossmode 1 | 0: your hero fights with the Breach guardian's moves (fh_npcmoves) and Mixed looks is switched on
 * (fh_looks), so a guardian look chosen there shows. At every match start it says in the console whether boss mode is on.
 * Everything goes through api->command(), which runs a line as if it had been typed. While it is on, a small HUD (api->add_hud)
 * shows BOSS MODE top right during play. */
#include <stdio.h>
#include <string.h>
#include "fhu_api.h"

static const fhu_api *api;
static int g_on;

static void bossmode(const char *args, void *user) {
    char w[16] = "";
    (void)user;
    sscanf(args ? args : "", "%15s", w);
    if (!strcmp(w, "1") || !strcmp(w, "on")) {
        g_on = 1;
        api->command("fh_npcmoves guardian");
        api->command("fh_looks 1");
        api->print("fh_bossmode 1: on. The guardian's moves work in a match; pick a guardian look in Mixed looks (fh_overlay looks)");
    } else if (!strcmp(w, "0") || !strcmp(w, "off")) {
        g_on = 0;
        api->command("fh_npcmoves 0");
        api->print("fh_bossmode 0: off (Mixed looks stays as it was)");
    } else {
        api->print(g_on ? "fh_bossmode 1: on" : "fh_bossmode 0: off");
    }
}

static void hud(const fhu_ui *ui, void *user) {   /* render thread: only drawing (text, pictures, rect) */
    (void)user;
    if (!g_on) return;
    float w = ui->text_width(FHU_FONT_LIST, "BOSS MODE") + 40;
    ui->rect(1860 - w, 40, w, 44, 0x000000A0u);
    ui->text(1880 - w, 46, FHU_FONT_LIST, "BOSS MODE", 1.0f, 0);
}

static void on_match(const fhu_event *e, void *user) {
    (void)e; (void)user;
    if (g_on) api->print("fh_bossmode: on in this match (guardian moves)");
}

__declspec(dllexport) int fhu_mod_init(const fhu_api *a) {
    api = a;
    if (api->version < 7) {                       /* command() came with version 7 */
        api->log("commanddemo: needs Unchained mod API 7 or newer (this one is %u)", (unsigned)api->version);
        return 1;
    }
    api->add_command("fh_bossmode", "(example mod) your hero fights with the Breach guardian's moves and Mixed looks is on", "1|0", bossmode, NULL);
    api->on(FHU_EV_MATCH_START, on_match, NULL);
    api->add_hud("commanddemo", hud, NULL);
    return 0;
}
