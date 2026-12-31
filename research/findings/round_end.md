# How a round ends (2026-12-22)

Found for `keep_round` (`src/features/roundkeep.c`): Elimination should go on when every enemy is down.

- The match manager is `DAT_14436a5a0` +0x20 +0xB90. Its simulation state (layout +0x188, this tick's storage +0x198): +0x1C MatchPhase (0 none, 1 WarmUp,
  2 Combat, 3 Resolution, 4 EndOfMatch), +0x20 MatchResolutionReason (EndOfMatchReason: 3 timer, 7 max score, 12 forfeit ...), +0x24
  MatchResolutionTimeMS, +0x28 MatchResolutionWinnerTeamID, +0x30 PhaseResolutionReason.
- Every tick `FUN_1412f3bd4` runs `FUN_1412ed680`: `FUN_1412eda80` = the reason (0 = the rule isn't met), `FUN_1412edee8` = the winner, then
  `FUN_1412eea48(manager, time, reason, winner)`, the only code that writes a decision (forfeits come from `FUN_1412f3f40`). `FUN_1412ed058`
  turns a reason into the phase. The session only hears about it afterwards (`FUN_14171d368`, event 3).
- What outside code reads (manager +0x158 / +0x1A8) is a copy (`FUN_1412e9444`), so a watchpoint there only finds memcpy. `fh_matchwatch` logs the copy's
  stack; the state accessor `FUN_140bfd388(+0x188, +0x198, ...)` led to the setter.
- Tested in Elimination, one player against an empty team, bots off: with bots added during the round it still ended 0.04 s after the last one fell, so
  the rule looks at who is there now, not at who began the round.
- With `keep_round` on (Elimination, 1 against 1 plus added bots): every time the last enemy fell the game wanted to write reason 5 for team 1; not written, the
  round went on after both cleared waves, and the player's death ended it as always (winner team 2).

Bots in a match with "Enable Bots" off: the option is match settings +0x176; `FUN_1416f44a0` turns PlayerReplacement (+0x174) on only with it, and the
bot maker `FUN_141a71bc0` also wants the director's +0x3566. `botspawn.c` sets both for its own request only.

## Where a bot starts and comes back

- `FUN_1412e6ce0` brings the dead back: `FUN_1412e61dc` finds the row (SpawnPoint) and the place in it, `FUN_14170d010(row, number, matrix)` works
  out the position: 1.5 m per two numbers, left and right of the middle (SlotPattern 0).
- The number comes from `FUN_14170cf10`: the agent's index (agent +0xA4), minus 100 for the mode's own extra bots, then `FUN_14170d95c`. Round starts and
  the first spawn use `FUN_141905714` (the row) and `FUN_14170d95c` directly.
- Bots added by `botspawn.c` have index 200 and up, so they got place 100 = 75.75 m to the side. Measured in Hero Tactics: x 75.6 while the arena is around
  x 3; the bot fell off the map and died every 6 seconds, and each death counted as a kill. Both functions now get the number the bot came with.
- Bringing a fallen hero back at once: the respawn manager (`FUN_1412e5890`) takes messages (0xdb9a5ce6, type at +0x61): 1 = put on the list
  (`FUN_1412e5b40`), 8 = now (`FUN_1412e5e98` -> `FUN_1412e7090`, which needs him on the list). The game's scripts send the same
  (`ScriptedMonitorCommandContainer_Respawn`). `respawn` in the mod API sends both, from
  inside a simulation step: sent from the main thread between two steps they did nothing (tested).
- The mode's own bot is never sent away, so after wave 1 his body stayed in the list and took one of the four portraits: the "enemy who comes in dead".

## A certain character as a bot

- A bot is made from a BotSpawnRequest (0x128 bytes): `FUN_141a71bc0` fills a list of them, `FUN_141a6fb4c` checks it, `FUN_141a729d4` makes the agents. +0x78 is the
  handle of the BotSpawnDescriptor (hero, look, level, tactics, name), +0x80 / +0x84 which of its looks (1 = any, 2 = the one with that index: `FUN_1417063e0`),
  +0xA0 a BotActorConfig that wins over the descriptor's own (+0x230). The hook on the check puts another descriptor in.
- The request gives back an object count (handle +0xC) for +0x78 when it ends, not a handle count (+8). Without one more count the descriptor was freed under the fighter.
- Loading the descriptor alone isn't enough. Many links between objects (field type 0x1c) don't keep the other object: the loader frees them about 2 ms after its callback
  because nobody holds them (watched: the BotActorConfig's memory was reused 30 ms later, crash at 57cfef / 57d12a when the fighter was made 0.7 s later). In the arcade
  the map holds them. `dl_load_all` (dataload.c) walks the links in the callback and takes a count on each: about 3000 to 6000, limited to 2 s, on the loader's thread.
- `VirtualQuery` takes several ms per call on the game's big memory blocks (28 objects in 500 ms). A small `ReadProcessMemory` per page is about 50 times faster.
- Of the 523 descriptors in the archives a match can load 51: those with a file of their own (`Arcade_*` and the Dark Prince). The loader refuses the rest (they are inside
  the files of story maps and events).
- The walk goes on while other threads free memory: once in about 25 loads it read a page that was fine when it was first checked (crash in the walk). Its reads now go
  through one instruction with a fault handler (`fhu_rd8`, `dla_veh`). After that 69 loads of the 51 characters in two Elimination matches without a crash.
- In a LAN match the host names the characters he asked for ("FHU1|BOTKIND|<numbers>") and waits 5 s, so that the others load them too (checked with two games on a LAN, 12-27).
- Where an added bot stands goes by the size of the mode's own team (`bs_place`), and only the host's game sets the teams up (`FUN_140b68c94`): on a PC that joined the size was 0 and all added bots stood in the first
  place. The snapshots differed in the place of the second new enemy, and survival ended there. The sizes go to the others with "FHU1|HUMANS" since 12-27.
- In a LAN match the game fills empty places with bots only once the fight is on. `hook_AgentsReady` asks for them before the countdown there too, and waits until every PC has them.

## Soldiers and officers in any mode

- They are "sims", made by the battlefield manager (`FUN_141a70c28`) with the request bots get in the end: 0xF0 bytes, `FUN_1417494ec` makes it, `FUN_141747508` sends it,
  `FUN_141749954` ends it. +8 team, +0x20 start row, +0x28 the map's soldier post, +0x30 the SimSpawnDescriptor, +0x38 place, +0x3C the type of its NPCArchetype (+0x20 there).
  The look comes from the team's faction. `FUN_141721ff8` works out where he stands; its result is changed for ours.
- The session refuses local agents outside its own callback at the start of a match (game_internal.log: "Local agents can only be added while in the RequestLocalAgents()
  session handler callback"): session +0x154F, on for our call only. Local means that every PC makes its own, so with other PCs in a match ours would be on one PC only: not done there.
- A SimSpawnDescriptor is never the head of a file, so the loader refuses its id. `Default_Officier_Sergent`, `Default_Minion_Archer_FixedSize` and the pikeman are in the file that is
  always loaded; the captains are kept out of a map section's file (a WorldDivisionContextContent, loaded as data, nothing of the map appears).
- Tested in Elimination: all five kinds stand, fight who comes near, fall and are counted.
