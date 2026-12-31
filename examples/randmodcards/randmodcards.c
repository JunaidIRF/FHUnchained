/* randmodcards.c: fh_randmodcards for For Honor: Unchained, the smallest example mod (sdk/fhu_api.h).
 * 5 random modifier cards; the one you pick is given to you.
 *
 * Shows: a command, a screen drawn with the UI kit, dealing cards on the render thread, handing the
 * pick to the main thread, give_modifier and its answer (a refusal is shown on the screen). */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "fhu_api.h"

static const fhu_api *A;

struct card { uint64_t id; char title[64], cat[32], desc[400]; int drawback; };
static struct card g_cards[5];
static int g_ncards;
static volatile LONG g_dealt;               /* 0 = deal new cards at the next draw */
static volatile LONG g_chosen = -1;         /* render thread -> main thread */
static char g_note[200];                    /* main thread -> screen: why a pick was refused */
static unsigned g_seed;

static void deal(void) {                    /* render thread (only the API's modifier list) */
    int n = A->modifier_count(), idx[256];
    if (n > 256) n = 256;
    for (int i = 0; i < n; i++) idx[i] = i;
    g_seed = g_seed * 1103515245u + 12345u + (unsigned)GetTickCount64();
    g_ncards = 0;
    for (int i = 0; i < n && g_ncards < 5; i++) {
        g_seed = g_seed * 1103515245u + 12345u;
        int j = i + (int)((g_seed >> 8) % (unsigned)(n - i));
        int t = idx[i]; idx[i] = idx[j]; idx[j] = t;
        fhu_modifier m;
        if (!A->modifier_get(idx[i], &m)) continue;
        struct card *c = &g_cards[g_ncards++];
        c->id = m.id;
        c->drawback = m.category && !_stricmp(m.category, "Drawback");
        snprintf(c->title, sizeof(c->title), "%s", m.title);
        snprintf(c->cat, sizeof(c->cat), "%s", m.category);
        snprintf(c->desc, sizeof(c->desc), "%s", m.desc ? m.desc : "");
    }
    g_note[0] = 0;
}

static void draw(const fhu_ui *ui, void *user) {
    (void)user;
    if (!InterlockedExchange(&g_dealt, 1)) deal();
    ui->begin(0.78f, 1);
    ui->title("Choose a modifier", 1);
    const float cw = 300, ch = 470, gap = 24;
    int n = g_ncards, picked = -1;
    float total = n * cw + (n > 0 ? n - 1 : 0) * gap, x0 = (1920 - total) * 0.5f;
    for (int i = 0; i < n; i++)
        if (ui->card(x0 + i * (cw + gap), 300, cw, ch, g_cards[i].id, g_cards[i].title, g_cards[i].cat, g_cards[i].desc,
                     g_cards[i].drawback, i + 1)) picked = i;
    for (int i = 0; i < n; i++) if (ui->key(FHU_KEY_1 + i)) { picked = i; A->ui_sound(1); }
    static const fhu_legend keys[] = { { FHU_KEY_ENTER, "Choose" }, { FHU_KEY_ESC, "Skip" } };
    int lg = ui->footer(g_note[0] ? g_note : "The modifier you pick is applied to you.", keys, 2);
    if (lg == 0 && n > 0) picked = ui->focused();
    int skip = lg == 1 || ui->key(FHU_KEY_ESC);
    ui->end();
    if (picked >= 0) InterlockedExchange(&g_chosen, picked);
    else if (skip) { InterlockedExchange(&g_dealt, 0); ui->close(); }
}

static void on_frame(const fhu_event *e, void *u) {
    (void)e; (void)u;
    LONG c = InterlockedExchange(&g_chosen, -1);
    if (c >= 0 && c < g_ncards) {
        const char *me = A->local_name();
        char msg[200];
        int ok = A->give_modifier(me[0] ? me : "players", g_cards[c].id, 1, msg, sizeof(msg));
        A->print(msg);
        A->log("randmodcards: %s", msg);
        if (ok) { InterlockedExchange(&g_dealt, 0); A->close_screen(); }
        else snprintf(g_note, sizeof(g_note), "%s", msg);     /* stays open: pick another or skip */
    }
    if (g_dealt && !A->screen()[0]) InterlockedExchange(&g_dealt, 0);   /* closed: new cards next time */
}

static void cmd(const char *args, void *u) {
    (void)args; (void)u;
    InterlockedExchange(&g_dealt, 0);
    A->open_screen("randmodcards");
    A->print("Pick one of the 5 modifier cards (1-5 or click, Esc to skip).");
}

__declspec(dllexport) int fhu_mod_init(const fhu_api *api) {
    if (!api || api->version < 1) return 1;
    A = api;
    g_seed = (unsigned)GetTickCount64();
    A->add_screen("randmodcards", draw, NULL);
    A->add_command("fh_randmodcards", "Show 5 random modifier cards; the one you pick is applied to you", NULL, cmd, NULL);
    A->on(FHU_EV_FRAME, on_frame, NULL);
    return 0;
}
