/* optionsdemo.c: example mod for the Options page pieces of the For Honor: Unchained UI kit (API version 5,
 * sdk/fhu_api.h): a page like the game's Esc > Options pages, made of the same parts as the in-game tool.
 *
 *   fh_optionsdemo        opens the page (Esc closes it)
 *
 * Shows: page_title, choice (with the game's choice boxes), toggle, slider, edit, heading, tips, a scrolling
 * list (list_begin / list_row_y / list_end / skip), editing() for Esc, ui_sound(2) = the back sound.
 * Nothing here changes the game: the values only live in this page. */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "fhu_api.h"

static const fhu_api *A;
static int g_mode = 1, g_sounds = 1, g_hints = 0;
static float g_speed = 100, g_rounds = 3;
static char g_name[32] = "Champion";

static void draw(const fhu_ui *ui, void *user) {
    static const char *modes[] = { "Off", "Easy", "Normal", "Hard", "Brutal" };
    static const char *tips[] = {
        "How hard the fights get. Off = the game as it is. The boxes under the value are the choices: hover one to see it, click to pick it.",
        "Play the extra sounds. The game's toggle box: Enter, a click or left / right flips it.",
        "Show hints during fights.",
        "How fast everything runs (25 - 200 %). Left / right or the arrows change it.",
        "Rounds to win a match (1 - 5).",
        "The name shown on the scoreboard. Enter to type, Enter to keep it, Esc to cancel.",
    };
    (void)user;
    ui->begin(0.78f, 0);
    ui->page_title("Options demo");
    float x = FHU_OPT_X, y = FHU_OPT_Y, w = FHU_OPT_W, r = FHU_OPT_ROW;
    ui->choice(x, y, w, "Difficulty", modes, 5, &g_mode); y += r;
    ui->toggle(x, y, w, "Extra sounds", &g_sounds); y += r;
    ui->toggle(x, y, w, "Hints", &g_hints); y += r;
    ui->slider(x, y, w, "Speed (%)", &g_speed, 25, 200, 5, 0); y += r;
    ui->slider(x, y, w, "Rounds to win", &g_rounds, 1, 5, 1, 0); y += r;
    ui->edit(x, y, w, "Name", g_name, sizeof(g_name), "-"); y += r;
    /* a scrolling list below: 12 rows, 3 shown */
    ui->heading(x, y + 6, "Log"); y += 64;
    int first = 0, last = -1, f = ui->focused();
    ui->list_begin(0, x, y, w, 3 * r, r, 12, f >= 6 ? f - 6 : -1, &first, &last);
    for (int i = 0; i < 12; i++) {
        if (i < first || i > last) { ui->skip(1); continue; }
        char t[32];
        snprintf(t, sizeof(t), "Entry %d", i + 1);
        ui->option(x, ui->list_row_y(i), w, t, "nothing to change", 0);
    }
    ui->list_end();
    int fi = ui->focused();
    const char *tip = fi >= 0 && fi < 6 ? tips[fi] : "A scrolling list: the wheel scrolls it, the arrow keys reach every row.";
    ui->tips(tip);
    static const fhu_legend back[] = { { FHU_KEY_ESC, "Back" } };
    int go_back = ui->footer(tip, back, 1) == 0 || ui->key(FHU_KEY_ESC);
    if (go_back && !ui->editing()) { A->ui_sound(2); ui->close(); }   /* Esc while typing only ends the typing */
    ui->end();
}

static void cmd(const char *args, void *user) {
    (void)args; (void)user;
    A->open_screen("optionsdemo");
}

__declspec(dllexport) int fhu_mod_init(const fhu_api *api) {
    if (!api || api->version < 5) return 1;     /* needs the version 5 UI pieces */
    A = api;
    A->add_screen("optionsdemo", draw, NULL);
    A->add_command("fh_optionsdemo", "Open the example page made of the game's Options page pieces (mod API 5)", "", cmd, NULL);
    return 0;
}
