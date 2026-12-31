/* matchno.c (included by fhu_core.inc.c, 2026-12-27). The host's lists (rules of single fighters, feats' cooldowns, objects ...) belong to one match. A PC that joined forgets them when its next match loads, up to half a second before the host does, and in that time the
 * host still sent the old ones: they stayed, on that PC only, and the match after a prop hunt ended with "Recovering game state" (found 12-27 with two games). So the host numbers his matches ("FHU1|NEWM|<n>", before
 * everything else, every 150 ms), and as long as the number is still that of the match before, a PC that joined doesn't listen to the lists. */
static volatile LONG g_match_no;                 /* host: this match; joined: what the host said last, 0 = nothing (an older version) */
static LONG g_match_used;                        /* joined: the host's number our match goes with */
static ULONGLONG g_match_at;                     /* joined: when our match began to load */
static volatile ULONGLONG g_match_wait;          /* joined: until then the lists are those of the match before */
static void fl_flush(void);                      /* fighters.c */
static void ftune_flush(void);                   /* featgive.c */
static void pl_flush(void);                      /* proplan.c */
static void sold_flush(void);                    /* botspawn.c */
/* The lists, and what came and waits to be looked at: a PC that leaves first still gets the host's for some seconds, looks at them only in its next match, and there the host's player was a crate again (12-27) */
static void match_forget(void) { fl_flush(); pl_flush(); sold_flush(); ftune_flush(); ftune_back(); fl_forget(); InterlockedExchange(&g_rk_win, 0); InterlockedExchange(&g_in_block, 0); }
static void match_new(void) {                    /* this PC's match loads */
    if (g_link_role != 2) { InterlockedExchange(&g_match_no, (LONG)(GetTickCount() | 1)); return; }
    g_match_at = GetTickCount64();
    if (!g_match_no) return;
    if (g_match_no == g_match_used) g_match_wait = g_match_at + 30000;      /* the host isn't there yet */
    else { g_match_used = g_match_no; g_match_wait = 0; }                   /* he was first (or it is our first match with him: then his number may still change) */
}
static void match_host_says(LONG n) {            /* link thread */
    if (!n || n == g_match_no) return;
    int first = !g_match_no;
    InterlockedExchange(&g_match_no, n);
    if (first || !g_match_at || GetTickCount64() - g_match_at > 20000) return;      /* he is first: ours comes */
    g_match_used = n; g_match_wait = 0;
    match_forget();
    conlog("~ LAN: the host's match has begun to load, too");
}
static int match_old(void) { return g_link_role == 2 && g_match_wait && GetTickCount64() < g_match_wait; }
static void match_joined(void) { InterlockedExchange(&g_match_no, 0); g_match_used = 0; g_match_wait = 0; g_match_at = 0; }      /* another session */
