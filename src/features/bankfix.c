/* bankfix.c (included by version_proxy.c, 2026-12-24; only with offline.ini [sound] bigmatch_audio=1): sounds whose bank nobody in the match brings along.
 * Some sounds of a hero are only in the sound bank of another hero's weapon or body, and that comes with him (research/findings/big_lobby_audio.md): without a newer hero in the
 * match no attack start was heard, without a Lawbringer Gryphon's weapon hit nothing. When such a sound is asked for in vain, the object its bank belongs to is loaded, once
 * until the game closes; from the next time on it is heard. The table: all sounds that were missing in the logs, found with research/game_files/bank_events.py. */
static const struct { uint32_t event; uint64_t object; } BF_SOUNDS[] = {
    { 4111597195u, 0x27997b9ea }, { 2693156654u, 0x27997b9ea },                                    /* every attack: the newer heroes' weapons (Gazelle's mace) */
    { 4031716724u, 0x4a89939a }, { 2418972792u, 0x4a89939a },                                      /* Gryphon's weapon: Lawbringer's poleaxe */
    { 879409399u, 0x27997b6ae },                                                                  /* the newer heroes' bodies */
    { 2067409061u, 0x45ff1760 }, { 1479549634u, 0x45ff1760 },                                      /* Orochi's katana */
    { 1498933114u, 0x248aedeb0 },                                                                 /* Pirate's cutlass */
    { 3822335511u, 0x1197f053d }, { 1322330481u, 0x1197f053d }, { 2631508068u, 0x1197f053d },      /* Jiang Jun's body */
    { 982477912u, 0x4a4a3e93 },                                                                   /* Shugoki's body */
};
#define BF_N ((int)(sizeof(BF_SOUNDS) / sizeof(BF_SOUNDS[0])))
static volatile LONG g_bf_want;                    /* bit = index */
static void bankfix_missing(uint32_t ev) {         /* any thread: this sound is in no loaded bank */
    for (int i = 0; i < BF_N; i++) if (BF_SOUNDS[i].event == ev) { InterlockedOr(&g_bf_want, 1L << i); return; }
}
static void bankfix_tick(void) {                   /* main thread */
    static LONG done;
    LONG w = g_bf_want & ~done;
    if (!w || !mods_in_match()) return;
    for (int i = 0; i < BF_N; i++) if (w >> i & 1) {
        done |= 1L << i;
        if (dl_load(BF_SOUNDS[i].object) == 1) conlog("~ sound: %u is in no loaded bank, loading the one it is in (%llx)", BF_SOUNDS[i].event, (unsigned long long)BF_SOUNDS[i].object);
    }
}
