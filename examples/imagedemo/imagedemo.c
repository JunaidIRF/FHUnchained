/* imagedemo.c: example mod with its own pictures (For Honor: Unchained mod API version 6, sdk/fhu_api.h).
 *
 *   fh_imagedemo          opens the page (Esc closes it)
 *
 * The mod has a folder of its own: mods\imagedemo\imagedemo.dll with logo.png next to it.
 * Shows: image_load in fhu_mod_init, image (a size, or 0 = from the picture's shape), image_part (a piece of the
 * picture, a colour, mirrored), image_button (the arrow keys, the mouse and Enter work like on the game's items). */
#include <windows.h>
#include <stdio.h>
#include "fhu_api.h"

static const fhu_api *A;
static int g_logo, g_missing, g_picked;

static void draw(const fhu_ui *ui, void *user) {
    (void)user;
    ui->begin(0.8f, 1);                                        /* 1: the arrow keys go left / right */
    ui->page_title("Image demo");
    ui->image(g_logo, 133, 290, 460, 0, 1.0f);                 /* 460 wide, as high as its shape says */
    ui->image(g_logo, 660, 290, 200, 0, 1.0f);                 /* the same picture small */
    ui->image(g_logo, 890, 290, 200, 0, 0.4f);                 /* and see-through */
    ui->image_part(g_logo, 1120, 290, 200, 200, 1, 0, 0, 1, 0xFFFFFFFF);        /* mirrored: from right to left */
    ui->image_part(g_logo, 1350, 290, 200, 200, 0, 0, 1, 1, 0xCBBB8EFF);        /* in a colour */
    ui->image_part(g_logo, 660, 570, 200, 100, 0, 0, 1, 0.5f, 0xFFFFFFFF);      /* a piece: the upper half */
    ui->image_part(g_logo, 890, 570, 200, 100, 0, 0.5f, 1, 1, 0xFFFFFFFF);      /* the lower half; a sheet of icons works the same way */
    for (int i = 0; i < 3; i++)                                /* a picture as a button */
        if (ui->image_button(g_logo, 1120 + i * 150.0f, 555, 130, 0)) { g_picked = i + 1; A->log("imagedemo: button %d", i + 1); }
    ui->image(g_missing, 0, 0, 100, 100, 1);                   /* a file that isn't there: nothing is drawn */
    char t[96];
    int w = 0, h = 0, st = A->image_size(g_logo, &w, &h);
    if (st == 1) snprintf(t, sizeof(t), g_picked ? "logo.png is %d x %d. Picked: %d" : "logo.png is %d x %d. Picked: nothing yet", w, h, g_picked);
    else snprintf(t, sizeof(t), st ? "logo.png could not be read, see fh_console.log" : "Reading logo.png...");
    static const fhu_legend back[] = { { FHU_KEY_ESC, "Back" } };
    if (ui->footer(t, back, 1) == 0 || ui->key(FHU_KEY_ESC)) { A->ui_sound(2); ui->close(); }
    ui->end();
}

static void cmd(const char *args, void *user) { (void)args; (void)user; A->open_screen("imagedemo"); }

__declspec(dllexport) int fhu_mod_init(const fhu_api *api) {
    if (!api || api->version < 6) return 1;                    /* pictures came with version 6 */
    A = api;
    g_logo = A->image_load("imagedemo/logo.png");
    g_missing = A->image_load("imagedemo/not_there.png");      /* named in fh_console.log */
    A->add_screen("imagedemo", draw, NULL);
    A->add_command("fh_imagedemo", "Open the example page with a mod's own pictures (mod API 6)", "", cmd, NULL);
    return 0;
}
