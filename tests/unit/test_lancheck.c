/* test_lancheck.c: src/features/lancheck.c: what is said about another PC's version and mods, from the message one PC sends to the text the other one shows. */
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
static volatile LONG g_link_role = 1;
static void *g_console_obj;
static void conlog(const char *f, ...) { (void)f; }
static void console_print(void *c, const char *m) { (void)c; (void)m; }
static int mods_in_match(void) { return 1; }
#include "../../src/features/lancheck.c"
static int fails;
static void has(int nr, const char *dll, const char *mods) {        /* PC nr: its list, as lc_say sends it */
    memset(&g_lc_own, 0, sizeof(g_lc_own));
    sscanf(dll, "%x", &g_lc_own.dll);
    for (const char *p = mods; *p; g_lc_own.n++) { int l; sscanf(p, "%27[^:]:%x%n", g_lc_own.m[g_lc_own.n].name, &g_lc_own.m[g_lc_own.n].crc, &l); p += l; if (*p == ',') p++; }
}
static void check(const char *what, const char *dll_a, const char *a, const char *dll_b, const char *b, const char *want) {
    char m[1400], t[200];
    has(1, dll_b, b); int len = lc_say(m, sizeof(m));
    has(0, dll_a, a); g_lc_text[0] = 0; g_lc_until = 0; g_lc_shown = 1;
    lc_recv(m + 10); lc_tick();
    int shown = fhx_lan_notice(t, sizeof(t));
    if (len > 1390 || shown != (want[0] != 0) || (shown && strcmp(t, want))) { fails++; printf("FAILED: %s: '%s' instead of '%s' (%d bytes)\n", what, shown ? t : "", want, len); }
}
int main(void) {
    static char many[2000]; int k = 0;
    for (int i = 0; i < LC_MODS; i++) k += sprintf(many + k, "%sa_mod_with_a_long_name_%02d:%x", i ? "," : "", i, 0xabcdef00 + i);
    check("the same", "12", "survival:1,lastman:2", "12", "lastman:2,survival:1", "");
    check("no mods", "12", "", "12", "", "");
    check("another version", "12", "survival:1", "13", "survival:1", "LAN: the other PC has another version of FHUnchained. Put the same one on both.");
    check("another build of a mod, one only here, one only there", "12", "survival:1,lastman:2,mine:3", "12", "survival:9,lastman:2,his:4",
          "LAN: not the same mods on both PCs: survival (another version), mine (only here), his (only there)");
    check("many", "12", many, "12", many, "");
    check("many and none: cut off", "12", many, "12", "", "LAN: not the same mods on both PCs: a_mod_with_a_long_name_00 (only here), a_mod_with_a_long_name_01 (only here), a_mod_with_a_long_name_02 (only here)");
    if (!lc_file("test_lancheck.c") || lc_file("test_lancheck.c") != lc_file("test_lancheck.c") || lc_file("not there")) { fails++; printf("FAILED: the sum of a file\n"); }
    if (lc_crc((const uint8_t *)"123456789", 9, 0) != 0xCBF43926) { fails++; printf("FAILED: crc32\n"); }
    if (!fails) printf("OK: version and mods of the other PC (a message of up to 1390 bytes)\n");
    return fails;
}
