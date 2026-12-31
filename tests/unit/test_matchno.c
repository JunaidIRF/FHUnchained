/* test_matchno.c: src/features/matchno.c: the host's lists of the match before must not come into the next one, whoever of the two PCs is first, and
 * must be taken as soon as the host is there. A list is only looked at while this PC plays; what comes in the menu waits. In a third of the cases this PC leaves
 * match 1 five seconds before the host and joins him again. The host sends his number and a list (which says of which match it is) every 150 ms, 40 ms on the way;
 * half of the time his match 2 has no list at all, as a plain match after prop hunt: then nothing covers an old one. */
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
static ULONGLONG g_now = 1000000;
static ULONGLONG ticks64(void) { return g_now; } static DWORD ticks(void) { return (DWORD)g_now; }
#define GetTickCount64 ticks64
#define GetTickCount ticks
static volatile LONG g_link_role = 2, g_rk_win, g_in_block;
static int have, waits;                        /* the match whose list this PC has, 0 = none */
static void ftune_flush(void) { } static void ftune_back(void) { have = 0; } static void fl_forget(void) { have = 0; }
static void pl_flush(void) { } static void sold_flush(void) { } static void fl_flush(void);
static void conlog(const char *f, ...) { (void)f; }
#include "../../src/features/matchno.c"
static void fl_flush(void) { waits = 0; }
static void match_new_loads(void) { match_forget(); match_new(); }      /* fhu_match_start */
int main(void) {
    int fails = 0, runs = 0;
    for (int empty = 0; empty < 2; empty++) for (int joined_before = 0; joined_before < 3; joined_before++) for (int ahead = -900; ahead <= 900; ahead += 50, runs++) {
        /* host: match 1 until t = 60000 + (ahead: he is later), then match 2. This PC: match 2 loads at 60000 */
        struct { ULONGLONG at; LONG no; int list; } way[8] = { { 0 } };
        int w = 0, bad = 0, late = 0; LONG no = 1111;
        have = waits = 0; match_joined();
        ULONGLONG t0 = g_now;
        if (joined_before) { match_host_says(no); match_new(); }
        for (int t = 0; t < 90000; t += 10) {
            g_now = t0 + t;
            int host = t >= 60000 + ahead ? 2 : 1;
            if (joined_before == 2 && host == 1 && t >= 45000) host = 0;      /* he left too: in the menu he has no list */
            no = host == 2 ? 2221 : 1111;
            if (t % 150 == 0) { way[w % 8].at = g_now + 40; way[w % 8].no = no; way[w % 8].list = host == 2 && empty ? 0 : host; if (host) w++; else way[w % 8].at = 0; }
            for (int i = 0; i < 8; i++) if (way[i].at && way[i].at <= g_now) { way[i].at = 0; match_host_says(way[i].no); if (!match_old() && way[i].list) waits = way[i].list; }
            int plays = t >= 62000 || (joined_before && t < (joined_before == 2 ? 40000 : 58000));
            if (plays && waits) { have = waits; waits = 0; }
            if (joined_before == 2 && t == 40000) have = 0;            /* he left */
            if (joined_before == 2 && t == 52000) match_joined();      /* and joins again */
            if (t == 60000) match_new_loads();
            int both = 60000 + (ahead > 0 ? ahead : 0) + 250;          /* both load, and a message had time to come */
            if (t >= both && t >= 62200) { bad += have == 1; late += have != (empty ? 0 : 2); }
        }
        if (bad || late) { fails++; printf("FAILED: joined %s, the host %d ms later: %d x the old list, %d x not the new one\n", joined_before == 2 ? "before, left first and came back" : joined_before ? "before the first match" : "for this match", ahead, bad, late); }
        g_now += 100000;
    }
    if (!fails) printf("OK: the host's lists and the match they belong to (%d orders)\n", runs);
    return fails;
}
