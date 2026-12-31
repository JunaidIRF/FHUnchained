/* crashdemo.c: a mod for tests/live/live_modapi8.py (not shipped): tries the API's actions and fails on purpose (src/features/modguard.c).
 * Built twice: crashdemo.dll (command fh_apitest) and crashhud.dll (-DHUD: its HUD fails 20 s after the first match starts). */
#include <stdio.h>
#include <string.h>
#include "fhu_api.h"
static const fhu_api *A;
static int *volatile g_nul;
#ifdef HUD
static volatile int g_frames;
static void hud(const fhu_ui *ui, void *u) { (void)u; ui->text(10, 10, FHU_FONT_SMALL, "hud test", 0.5f, 0); if (A->in_match() && ++g_frames == 600) *g_nul = 2; }
__declspec(dllexport) int fhu_mod_init(const fhu_api *a) { A = a; a->add_hud("crashhud", hud, 0); return 0; }
#else
static void cmd(const char *a, void *u) {
    char w[16] = "", n[64] = "", b[200];
    float v = 0;
    int r = -1;
    (void)u;
    sscanf(a, "%15s %63s %f", w, n, &v);
    if (!strcmp(w, "crash")) *g_nul = 1;
    else if (!strcmp(w, "kill")) r = A->kill(n);
    else if (!strcmp(w, "health")) r = A->set_health(n, v);
    else if (!strcmp(w, "stamina")) r = A->set_stamina(n, v);
    else if (!strcmp(w, "add")) r = A->add_health(n, v);
    snprintf(b, sizeof(b), "fh_apitest %s %s %.0f -> %d", w, n, v, r);
    A->print(b);
}
static void kill_ev(const fhu_event *e, void *u) { const fhu_pair *p = e->data; (void)u; A->log("apitest: kill event: %s (%d) -> %s", p->who, p->who_kind, p->other); }
__declspec(dllexport) int fhu_mod_init(const fhu_api *a) { A = a; a->add_command("fh_apitest", "test", "", cmd, 0); a->on(FHU_EV_KILL, kill_ev, 0); return 0; }
#endif
