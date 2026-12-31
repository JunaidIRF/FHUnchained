# Crashes in big matches: the revenge list overflow (a game bug, found and fixed 2026-12-16)

2026-12-16 15:12: a 32v32 crashed in the middle of the match. fh_console.log, 0.8 s before: the "broken handle" guard caught
0x7FF6_0002434C on one fighter (22 times). Low half 0x2434C = 148300 = the match clock (ms) of that tick. The same picture as
the 24v24 crashes of 2026-11-06 and 2026-12-06 (0x7FF7_000548DD = 346333 ms).

A fighter's simulation state is one block of components, registered with their sizes by FUN_1414ff154 (FUN_140bfd150: name, size ...):
component +0x54 = "RevengeEntries" (0x68 bytes reserved, 0x61 used), right after it component +0x50 (8 bytes, a handle).
RevengeEntries = 6 x { u64 attacker id, u32 time, u32 unused } + u8 count at +0x60.
FUN_1414fe590(list, hit, target, _, time, _) purges entries older than the time window, updates a known attacker, else writes a new
entry at count * 16 and count++, WITHOUT a limit. Entry 7: id over +0x60 (the count becomes the id's low byte, then +1), time over
+0x68 = the next component. A count of e.g. 200 then makes the purge loop move 16-byte blocks far outside.
4v4: at most 4 enemies, never happens. Needs 7 attackers on one fighter inside the window.

Fix: src/features/bigfix.c hook_RevengeAdd: a full list (6) drops its oldest attacker first; put back if the game does not count the hit.
tests/unit/test_bigfix.c: the game's logic alone breaks at hit 10, with the guard 200000 random hits by 32 attackers stay inside.
Also new: crash log of our own ("! crash:" lines in fh_console.log: address, registers, callers), because the game's
Exception_*.breport files are encrypted.

## Live tests 2026-12-16
- 15:22 32v32 bots (Hero Tactics), 10 minutes: no crash; a 7th attacker never came, so this says nothing about the fix.
- 15:39 the same with the revenge window stretched from 5 s to 10 minutes: still no 7th attacker in 4 minutes. With the fix off a
  crash after 127 s, but a DIFFERENT one (first catch of our crash log): 0x141812E89, the practice helper
  LogicalIngredientMoveFeedback (Hero Tactics only) reads state component +0x8C of a guardbroken PLAYER; only bots have it.
  Fixed: hook_MoveFeedback.
- The match that crashed was Dominion (fights on the zones: many attackers on one fighter). The revenge fix still has to be seen
  at work there: "~ revenge lists: ..." every 20 s shows how full the lists get, "guard: a fighter was hit by a 7th attacker".
  The evidence for the revenge list as the cause of the Dominion crash is the overwritten field itself (right place, right value).
- 15:57-16:01 32v32 Dominion, 4 minutes: no crash; about 1970 counted hits, attackers in the list after them: 1:1173 2:598 3:170
  4:23 5:9 6:0. So 7 is rare but not far: fits a crash only in some matches. The fix did not act in this match.
- 16:04-16:08 a second Dominion with fh_revengetest 600000 (attackers remembered 10 minutes): a 7th attacker 18 times, all handled,
  match running on, no "broken handle", no crash. PROVEN at work in the game.
