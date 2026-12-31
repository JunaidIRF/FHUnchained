# Silent fighters in big lobbies: the cause (2026-12-16)

Sound memory budget. The game gives its whole sound engine one budget of 300 MB:
- FUN_140dd85f8 (0x140DD8609): mov qword [mgr+0x2320], 0x12C00000; +0x2330 = 1 (enforced). Pools: at most 1024 (not reached).
- *DAT_14463b830 = the budget: +0 used, +8 limit, +0x18 enforced. FUN_140eeba10 (the sound engine's allocation hook) asks
  FUN_140eeb898; over the limit -> no memory.
- Each bank with sounds gets its own pool (FUN_1426a8bc0 LoadBank -> CreatePool FUN_14209f090(0, size, size, 9, 16)) from it.
  No memory -> LoadBank returns 52 (AK_InsufficientMemory), the bank's events don't exist, every sound of it is silent.

Measured 2026-12-16 (bots, 180 s, experimental_bigmatch_audio=1, hook on LoadBank):
| match | bank loads | refused (52) | sound requests | failed |
|---|---|---|---|---|
| 32v32 | 580 (480 banks) | 233 | 31244 | 2831, all "event in no loaded bank" |
| 4v4 | 182 (180 banks) | 4 | 3981 | 413, all "event in no loaded bank" |
First refusal: after 156 (32v32) / 146 (4v4) loads.

Our own part: experimental_bigmatch_audio=1 raised two general pools (20 -> 80, 8 -> 32 MB), 84 MB more out of the SAME 300 MB,
so fewer banks fitted.

FIX (src/version_proxy.c, with [sound] bigmatch_audio=1; off by default since 2026-12-16 16:50, then nothing is touched): sound_budget_early: the budget 300 -> 1536 MB (a ceiling); sound_pools_early: default pool
20 -> 80 MB, lower engine pool 8 -> 32 MB. BOTH are needed (2026-12-16 14:30-14:46, 32v32 bots, 180 s):
| build | refused loads | failed sounds | sound memory | sounds at once (peak) |
|---|---|---|---|---|
| budget only, game's limits | 203 of 604 (default pool full, 20.0/20.0 MB) | 9324 | 424 MB | 13 |
| budget + pools + big-match limits | 0 of 494 | 968, all the empty event | 589 MB | 269 |
The empty event (2166136261 = hash of "") is stored that way in the game's data and also fails in a 4v4: no sound is missing.
With more than 8 fighters also (offline.ini [sound] bigmatch_audio=1; replaces experimental_bigmatch_audio): voices 64 ->
16 per fighter (1024), copy limits raised, announcer ducking off. Normal matches keep the game's own.
Listened to in a 32v32 match: it sounds good.
Test: tests/live/live_audio_match.py <tag> 1 32 180 [gamelimits].

## Sounds that are missing in the game itself (2026-12-24)
Some events of a hero are only in another hero's sound bank, and a bank is loaded with the templates that name it (entry 0x6d of `gamedatapc_01.forge`: template, count, what it needs). Without
such a hero in the match the event "is in no loaded bank" and nothing is heard; it comes back as soon as one joins (a bot in a later wave, or a hero loaded for his moves):
- 4111597195, 2693156654: every fighter's attack start. Bank 1705610053, of the newer heroes' weapons (Ocelotl, Khatun, Varangian Guard, Sohei, Virtuosa, Gazelle ...).
- 4031716724, 2418972792: contacts of Gryphon's weapon. Bank 1509873522, of Lawbringer's poleaxe (also 564977956, a samurai body).
- 879409399 (bank 1646033304, bodies of the newer heroes), 2067409061 (3728157295, Orochi's katana).
It is the same with the game's own bots (Gryphon was one). `bank load` lines in the log say which are in. With `bigmatch_audio=1` the object such a bank belongs to is loaded the first time
the sound is asked for in vain (`src/features/bankfix.c`; which event is in which bank: `research/game_files/bank_events.py`): 2 missing sounds in a match instead of hundreds.

## The copy limits in small matches (2026-12-24)
A match of 5 fighters: 547 sounds cut, 213 of 379 of a Warden's armour (at most 2 at once). With `bigmatch_audio=1` the limits are raised in every match now, not only with more than 8
fighters. 21 parries against 3 and 4 enemies: none was cut, with the game's limits either (`fh_fxlog 1` writes an `L` line for each limit that is reached).

A parry (`fh_input parry 1`, `fh_fxlog 2`), 27 of them in three matches in a row, before and after borrowed feats, with "Knocks back": `FX_BLOCK_Parry_Heavy_defender`,
`FX_PostFX_Block_Interrupted` and the sound 487986887 every time, 389235493 and 1042499113 but for one.
