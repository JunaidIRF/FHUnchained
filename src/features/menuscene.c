/* menuscene.c (included from fhu_core.inc.c): fh_menuscene <event number> | off | list (2026-12-18: choose the
 * main menu's background). The main menu world (WorldMap) has extra contents (WorldUnitContentEntityList WorldMap_Official_...
 * _DAC_Event_*) switched on by live-event conditions (CommunityEventDataActivationCondition: event number +0x20, "_NOT" flag +0x78).
 * Offline no event runs, so the menu shows only the map. The condition's evaluate method (vtable 0x33EEDD8 slot 14 = +0x70,
 * FUN_1416429d0) answers "running" for the chosen event, outside a match only (match content stays as it is). The hook goes in at
 * the game's start (apply_patches), before the menu world is loaded, so the world loads the event's contents the normal way; a new
 * choice shows at the next start. NOT the game's re-check + reload (FUN_1403365fc / FUN_140336328) from our tick: tried 12-18, it
 * broke the menu world (the menu went empty, the war map in its faction view, story mode then stuck). The developer override
 * (config +0x79a8) did nothing either (the menu does not check again by itself). Kept in offline.ini [menu] scene (a lasting
 * preference, off by default: the plain game). */
#include "fhswitch.h"
#include "menu_scenes.h"
#define MS_N (int)(sizeof(g_menu_scenes) / sizeof(g_menu_scenes[0]))
#define MS_RVA_VT      0x033EEDD8     /* CommunityEventDataActivationCondition */
static volatile int g_ms_event;                    /* the chosen event number, 0 = the game's own */
static uint8_t (*orig_EventCond)(uint8_t *self);
static volatile LONG g_ms_calls, g_ms_hits, g_ms_first_hit;   /* checks of any event condition / of the chosen event (diagnosis) */
static ULONGLONG g_ms_t0;
static uint8_t hook_EventCond(uint8_t *self) {
    int ev = g_ms_event;
    InterlockedIncrement(&g_ms_calls);
    if (ev > 0 && !mods_in_match() && *(int *)(self + 0x20) == ev) {
        if (InterlockedIncrement(&g_ms_hits) == 1) InterlockedExchange(&g_ms_first_hit, (LONG)(GetTickCount64() - g_ms_t0));
        return *(uint8_t *)(self + 0x78) == 0;   /* "_NOT": the opposite */
    }
    return orig_EventCond(self);
}
static int ms_install(void) {
    if (orig_EventCond) return 1;
    void **slot = (void **)(g_game_base + MS_RVA_VT + 0x70);
    if (*slot != (void *)(g_game_base + 0x016429D0)) { conlog("! menuscene: unexpected method in the event condition's vtable"); return 0; }
    DWORD o;
    if (!VirtualProtect(slot, 8, PAGE_READWRITE, &o)) return 0;
    orig_EventCond = (uint8_t (*)(uint8_t *))*slot;
    *slot = (void *)hook_EventCond;
    VirtualProtect(slot, 8, o, &o);
    return 1;
}
static const char *ms_name(int ev) { for (int i = 0; i < MS_N; i++) if (g_menu_scenes[i].event == ev) return g_menu_scenes[i].name; return NULL; }
static int ms_saved(void) { char p[MAX_PATH]; offline_ini_path(p); return GetPrivateProfileIntA("menu", "scene", 0, p); }
static void menuscene_early(void) {               /* apply_patches, at the game's start: the saved choice */
    char p[MAX_PATH];
    offline_ini_path(p);
    int ev = GetPrivateProfileIntA("menu", "scene", 0, p);
    g_ms_t0 = GetTickCount64();
    if (ev > 0 && ms_name(ev) && ms_install()) g_ms_event = ev;
}
static void menuscene_tick(void) {                 /* the log is open by now: what happened since the start (5 times, 10 s apart) */
    static ULONGLONG next;
    static int told;
    if (!g_ms_event || told >= 5 || GetTickCount64() < next) return;
    next = GetTickCount64() + 10000; told++;
    conlog("~ menuscene: %d %s; event conditions checked %ld times, the chosen one %ld times (first after %.1f s)", g_ms_event, ms_name(g_ms_event),
           (long)g_ms_calls, (long)g_ms_hits, g_ms_hits ? g_ms_first_hit / 1000.0 : 0.0);
}
static void menuscene_command(void *console, const char *a) {
    char w[16] = "", m[200], p[MAX_PATH];
    sscanf(a ? a : "", "%15s", w);
    if (!_stricmp(w, "list")) {
        int saved = ms_saved();
        for (int i = 0; i < MS_N; i++) { snprintf(m, sizeof(m), "  %3d  %s%s", g_menu_scenes[i].event, g_menu_scenes[i].name, g_menu_scenes[i].event == saved ? "   <- chosen" : g_menu_scenes[i].event == g_ms_event ? "   <- shown now" : ""); console_print(console, m); }
        return;
    }
    int ev = fh_is_off(w) ? 0 : atoi(w);
    if ((!w[0]) || (!ev && !fh_is_off(w)) || (ev && !ms_name(ev))) {
        console_print(console, "Usage: fh_menuscene <number> | 0 | list");
        return;
    }
    if (ev && !ms_install()) { console_print(console, "fh_menuscene: not possible with this game version"); return; }
    offline_ini_path(p);
    snprintf(m, sizeof(m), "%d", ev);
    WritePrivateProfileStringA("menu", "scene", ev ? m : NULL, p);
    snprintf(m, sizeof(m), ev ? "fh_menuscene: %d %s, from the next start (saved)" : "fh_menuscene: off (from the next start of the game)", ev, ev ? ms_name(ev) : "");
    console_print(console, m);
    conlog("~ %s", m);
}
