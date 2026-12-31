/* mymod: start here. Double-click build.bat in this folder: it makes mymod.dll and puts it into FHUnchained\mods (start the game again to
 * load it). Then type fh_hello in the console, or kill somebody. Rename the folder and this file to your mod's name: the DLL gets the
 * name of the folder. Everything a mod can do: ..\MODDING.md, all functions: ..\fhu_api.h, bigger examples: ..\examples. */
#include "fhu_api.h"
#include <stdio.h>
#include <string.h>

static const fhu_api *A;
static int g_kills;

/* fh_hello in the console */
static void hello(const char *args, void *user) {
    char b[200];
    fhu_player_info me = { sizeof(me) };
    (void)args; (void)user;
    if (A->player_info(A->local_name(), &me)) snprintf(b, sizeof(b), "Hello %s! You have %.0f health and stand at %.1f %.1f %.1f.", A->local_name(), me.health, me.x, me.y, me.z);
    else snprintf(b, sizeof(b), "Hello %s! Start a match and type this again.", A->local_name());
    A->print(b);
}

/* a hero was killed */
static void on_kill(const fhu_event *e, void *user) {
    const fhu_pair *p = e->data;
    (void)user;
    if (!strcmp(p->who, A->local_name())) g_kills++;
    A->log("%s killed %s", p->who[0] ? p->who : "somebody", p->other);
}
static void on_match(const fhu_event *e, void *user) { (void)e; (void)user; g_kills = 0; }

/* drawn on the game all the time (render thread: only drawing here) */
static void hud(const fhu_ui *ui, void *user) {
    char b[40];
    (void)user;
    if (!A->fighting()) return;
    snprintf(b, sizeof(b), "Kills: %d", g_kills);
    ui->text(40, 1020, FHU_FONT_DESC, b, 1.0f, 0);
}

__declspec(dllexport) int fhu_mod_init(const fhu_api *api) {
    A = api;
    if (api->version < 8) return 1;              /* this mod uses functions of version 8 */
    A->add_command("fh_hello", "says hello (mymod)", NULL, hello, NULL);
    A->on(FHU_EV_KILL, on_kill, NULL);
    A->on(FHU_EV_MATCH_START, on_match, NULL);
    A->add_hud("mymod", hud, NULL);
    return 0;
}
