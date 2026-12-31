/* fightdemo: what happens in the fight (API version 8, 2026-12-19). Adds
 *   fh_killfeed 1 | 0           a small list top right: who killed whom, feats, assists, executions and parries, newest on top, and under
 *                               it your own health, stamina and place (a HUD of player_info)
 *   fh_healonkill <amount>      whoever kills a hero gets that much health (0 = off). Only the host's setting counts.
 * Shows FHU_EV_KILL, FHU_EV_FEAT, FHU_EV_SCORE, FHU_EV_HIT, player_info and add_health. Both are off until you type them. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fhu_api.h"

#define LINES 6
static const fhu_api *A;
static int g_on, g_heal;
static char g_line[LINES][160];                  /* 0 = newest */
static SRWLOCK g_lock = SRWLOCK_INIT;            /* events: main thread, the HUD: render thread */

static void add(const char *t) {
    AcquireSRWLockExclusive(&g_lock);
    memmove(g_line[1], g_line[0], sizeof(g_line[0]) * (LINES - 1));
    snprintf(g_line[0], sizeof(g_line[0]), "%s", t);
    ReleaseSRWLockExclusive(&g_lock);
    A->log("fightdemo: %s", t);
}
static const char *nm(const char *name, int kind) { return name[0] ? name : kind ? "A soldier" : "Nobody"; }

static void on_kill(const fhu_event *e, void *user) {
    (void)user;
    const fhu_pair *p = e->data;
    char b[160];
    if (p->who_kind) snprintf(b, sizeof(b), "%s killed %s", nm(p->who, p->who_kind), p->other);
    else snprintf(b, sizeof(b), "%s died", p->other);
    add(b);
    if (g_heal > 0 && A->is_host() && (p->who_kind == 1 || p->who_kind == 2)) A->add_health(p->who, (float)g_heal);
}
static void on_feat(const fhu_event *e, void *user) {
    (void)user;
    const fhu_feat *f = e->data;
    char b[160];
    snprintf(b, sizeof(b), "%s used %s%s%s", e->s, f->name[0] ? f->name : "a feat", f->target_kind ? " on " : "", f->target_kind ? nm(f->target, f->target_kind) : "");
    add(b);
}
static void on_score(const fhu_event *e, void *user) {
    (void)user;
    const fhu_pair *p = e->data;
    char b[160];
    if (e->c == FHU_SCORE_ASSIST) snprintf(b, sizeof(b), "%s helped against %s", p->who, p->other);
    else if (e->c == FHU_SCORE_EXECUTION) snprintf(b, sizeof(b), "%s executed %s", p->who, p->other);
    else return;
    add(b);
}
/* every contact; the list shows only the defender's successes, the others are in the log while the list is on */
static void on_hit(const fhu_event *e, void *user) {
    (void)user;
    const fhu_hit *h = e->data;
    const char *by = nm(h->who, h->who_kind), *on = nm(h->other, h->other_kind);
    char b[160];
    if (h->result == FHU_HIT_PARRY) snprintf(b, sizeof(b), "%s parried %s", on, by);
    else if (h->result == FHU_HIT_DEFLECT) snprintf(b, sizeof(b), "%s deflected %s", on, by);
    else {
        static const char *const what[] = { "missed", "hit", "was blocked by", "was blocked and stopped by", "", "", "was dodged by" };
        if (g_on && h->result >= 0 && h->result <= FHU_HIT_DODGE) A->log("fightdemo: %s %s %s, %.0f damage", by, what[h->result], on, h->damage);
        return;
    }
    add(b);
}
static void on_respawn(const fhu_event *e, void *user) { char b[160]; (void)user; snprintf(b, sizeof(b), "%s is back", e->s); add(b); }
static void on_match(const fhu_event *e, void *user) {
    (void)e; (void)user;
    AcquireSRWLockExclusive(&g_lock);
    memset(g_line, 0, sizeof(g_line));
    ReleaseSRWLockExclusive(&g_lock);
}

static void hud(const fhu_ui *ui, void *user) {
    (void)user;
    if (!g_on || !A->in_match()) return;
    float y = 170;
    AcquireSRWLockShared(&g_lock);
    for (int i = 0; i < LINES && g_line[i][0]; i++, y += 34) {
        float w = ui->text_width(FHU_FONT_DESC, g_line[i]);
        ui->rect(1860 - w - 24, y, w + 24, 32, 0x00000090u);
        ui->text(1860 - w - 12, y + 4, FHU_FONT_DESC, g_line[i], 1.0f, 0);
    }
    ReleaseSRWLockShared(&g_lock);
    fhu_player_info o = { sizeof(o) };
    if (A->player_info(A->local_name(), &o)) {
        char b[160];
        snprintf(b, sizeof(b), "Health %.0f / %.0f   Stamina %.0f / %.0f   %.1f %.1f %.1f   facing %.0f",
                 o.health, o.max_health, o.stamina, o.max_stamina, o.x, o.y, o.z, o.heading);
        float w = ui->text_width(FHU_FONT_SMALL, b);
        ui->text(1860 - w - 12, y + 8, FHU_FONT_SMALL, b, 1.0f, 0);
    }
}

static void killfeed(const char *args, void *user) {
    (void)user;
    if (!strcmp(args, "1") || !strcmp(args, "on")) g_on = 1;
    else if (!strcmp(args, "0") || !strcmp(args, "off")) g_on = 0;
    A->print(g_on ? "fh_killfeed 1: on" : "fh_killfeed 0: off");
}
static void healonkill(const char *args, void *user) {
    char b[120];
    (void)user;
    if (*args) g_heal = atoi(args);
    if (g_heal < 0 || g_heal > 1000) g_heal = 0;
    snprintf(b, sizeof(b), g_heal ? "fh_healonkill %d: health for a kill" : "fh_healonkill 0: off", g_heal);
    A->print(b);
}

__declspec(dllexport) int fhu_mod_init(const fhu_api *a) {
    A = a;
    if (a->version < 8) { a->log("fightdemo: needs Unchained mod API 8 or newer (this one is %u)", (unsigned)a->version); return 1; }
    a->add_command("fh_killfeed", "(example mod) kills, feats and your health on screen, top right", "1|0", killfeed, NULL);
    a->add_command("fh_healonkill", "(example mod) whoever kills a hero is healed by this much, 0 = off (host)", "0-1000", healonkill, NULL);
    a->on(FHU_EV_KILL, on_kill, NULL);
    a->on(FHU_EV_FEAT, on_feat, NULL);
    a->on(FHU_EV_SCORE, on_score, NULL);
    a->on(FHU_EV_RESPAWN, on_respawn, NULL);
    if (a->version >= 9) a->on(FHU_EV_HIT, on_hit, NULL);
    a->on(FHU_EV_MATCH_START, on_match, NULL);
    a->add_hud("fightdemo", hud, NULL);
    return 0;
}
