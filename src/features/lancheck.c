/* lancheck.c (included by fhu_core.inc.c, 2026-12-27): are the version of FHUnchained and the mods the same on all PCs of a LAN match? Every PC calculates the same fight, so another version.dll or another build
 * of a mod can end the match ("Recovering game state") long after the cause, and nobody knows why. So in a session every PC says what it has, every 2 seconds:
 *   FHU1|SAME|<crc of version.dll>|<mod>:<crc>,<mod>:<crc>...
 * and whoever hears something else shows it for a while when the fight begins (and says it in the console). It only tells, it changes nothing. */
#define LC_MODS 32
struct lc_list { uint32_t dll; int n; struct { char name[28]; uint32_t crc; } m[LC_MODS]; };
static struct lc_list g_lc_own;
static char g_lc_text[200];                        /* what differs, "" = nothing */
static volatile LONG g_lc_new, g_lc_shown;         /* a new text; the round's start already showed it */
static volatile ULONGLONG g_lc_until, g_lc_keep;     /* keep: shown until then without a session, too */
static uint32_t lc_crc(const uint8_t *p, size_t n, uint32_t c) {
    c = ~c;
    while (n--) { c ^= *p++; for (int k = 0; k < 8; k++) c = c >> 1 ^ (0xEDB88320u & (0u - (c & 1))); }
    return ~c;
}
static uint32_t lc_file(const char *path) {        /* 0 = can't be read */
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    static uint8_t b[65536];
    uint32_t c = 0;
    for (size_t n; (n = fread(b, 1, sizeof(b), f)) > 0; ) c = lc_crc(b, n, c);
    fclose(f);
    return c;
}
static void lc_mod(const char *path, const char *name) {          /* main thread, a mod was loaded */
    if (g_lc_own.n >= LC_MODS) return;
    snprintf(g_lc_own.m[g_lc_own.n].name, sizeof(g_lc_own.m[0].name), "%s", name);
    g_lc_own.m[g_lc_own.n].crc = lc_file(path);
    g_lc_own.n++;
}
static void lc_dll(const char *path) { g_lc_own.dll = lc_file(path); }      /* last: from now on it is said */
static int lc_say(char *m, int size) {
    int k = snprintf(m, size, "FHU1|SAME|%08x|", g_lc_own.dll);
    for (int i = 0; i < g_lc_own.n && k < size - 48; i++) k += snprintf(m + k, size - k, "%s%s:%08x", i ? "," : "", g_lc_own.m[i].name, g_lc_own.m[i].crc);
    return k;
}
static void lc_recv(const char *t) {               /* link thread */
    struct lc_list o = { 0 };
    char out[200] = "", part[64];
    int used = 0, k = 0;
    if (!g_lc_own.dll || sscanf(t, "%8x|%n", &o.dll, &used) != 1 || !used) return;
    for (const char *p = t + used; *p && o.n < LC_MODS; ) {
        int l = 0;
        if (sscanf(p, "%27[^:,]:%8x%n", o.m[o.n].name, &o.m[o.n].crc, &l) != 2 || !l) break;
        o.n++; p += l; if (*p != ',') break; p++;
    }
    if (o.dll != g_lc_own.dll) snprintf(out, sizeof(out), "LAN: the other PC has another version of FHUnchained. Put the same one on both.");
    else {
        for (int side = 0; side < 2; side++) {     /* what I have, then what only he has */
            const struct lc_list *a = side ? &o : &g_lc_own, *b = side ? &g_lc_own : &o;
            for (int i = 0; i < a->n; i++) {
                int j = 0;
                while (j < b->n && _stricmp(b->m[j].name, a->m[i].name)) j++;
                if (j < b->n && (side || b->m[j].crc == a->m[i].crc)) continue;
                snprintf(part, sizeof(part), "%s%s (%s)", k ? ", " : "", a->m[i].name, j < b->n ? "another version" : side ? "only there" : "only here");
                if (k + (int)strlen(part) < 120) k += snprintf(out + k, sizeof(out) - k, "%s", part);
            }
        }
        if (k) { char all[200]; snprintf(all, sizeof(all), "LAN: not the same mods on both PCs: %s", out); snprintf(out, sizeof(out), "%s", all); }
    }
    if (!strcmp(out, g_lc_text)) return;
    snprintf(g_lc_text, sizeof(g_lc_text), "%s", out);
    InterlockedExchange(&g_lc_shown, 0);
    if (out[0]) InterlockedExchange(&g_lc_new, 1);
}
static uint32_t lc_version(void) { return g_lc_own.dll; }
static void lc_notice(const char *t) {             /* any thread: shown for 15 s, also in the menu (diffver.c) */
    snprintf(g_lc_text, sizeof(g_lc_text), "%s", t);
    InterlockedExchange(&g_lc_shown, 1); InterlockedExchange(&g_lc_new, 1);
    g_lc_until = GetTickCount64() + 15000; g_lc_keep = g_lc_until;
}
static void lc_tick(void) {                        /* main thread */
    if (InterlockedExchange(&g_lc_new, 0)) { conlog("! %s", g_lc_text); if (g_console_obj) console_print(g_console_obj, g_lc_text); }
    if (!g_link_role) { if (GetTickCount64() >= g_lc_keep) { g_lc_text[0] = 0; g_lc_until = 0; } }
    else if (g_lc_text[0] && mods_in_match() && !InterlockedExchange(&g_lc_shown, 1)) g_lc_until = GetTickCount64() + 15000;
}
/* for the overlay: the text to show now (0 = none) */
int fhx_lan_notice(char *b, int n) { if (GetTickCount64() >= g_lc_until || !g_lc_text[0]) return 0; snprintf(b, n, "%s", g_lc_text); return 1; }
