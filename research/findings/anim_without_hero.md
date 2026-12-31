# Another hero's animation without that hero in the match (research of 2026-12-10)

Solved later: the mod loads `<Hero>_MainAnimation_Content` with the loader below (src/moves/moveapi.c mva_load_heroes, src/moves/heroanim_table.h).
The notes are from before that.

## The game's loader (works)
- FUN_14079c190(loader DAT_143E862F0, id, &delegate, 0, 1, 0): async "load object <id>, then call delegate";
  delegate = { fn, unused, this, invoker 0x14034D8AC } (invoker: rcx = this, jmp fn); callback(this, result):
  result+0 status (3 = failed), result+8 handle. Only ids in the file index are accepted (FUN_140777ff4(
  DAT_143E86050, id)): the ids of forge ENTRIES (files). forge_entries.tsv = all 1,149,411 entry ids.
- Used by the game's test framework (ActorManagerGameData FUN_141589318 / callback FUN_141589728) to load
  ActorDecisionRootSets; the callback keeps the object with FUN_14076c7dc (object reference).
- Dev command fh_loadset <id> | list | release (src/features/dataload.c) does the same.

## Results (Hero Tactics match, Warden vs Warlord bot)
- fh_loadset 4b65b32f (Shugoki's root set, a gamedatapc_01 entry): loaded at once; Shugoki's move nodes exist
  afterwards (e.g. Attack_TH_Strike d374942f) BUT their animation group handles have no object: the root set does
  not bring the animations.
- A move's +0x318 group is broad and shared (Warden's TH group 430f2b33 is referenced by ~444 objects: many move
  nodes + WelderAnimDescs). Group ids are not file ids (loader refuses them); the groups live in the asset
  archives (not in the 4 data archives: groups.pkl has neither 430f2b33 nor Shugoki's 19ea37d3a).
- Files referencing Shugoki's root set: gamedatapc_01 3ae00ba7b (5.5 KB, loads fine, no groups), 6d / 46 (big
  global tables), gameobjectpc_01 aa9787780d356b98 / a4521f5ff55bd2c6 (181 KB) / efbf7827b8b32748 (553 KB):
  LOADING aa9787780d356b98 CRASHED THE GAME (no dump; the game restarted itself). fh_loadset now warns.
- WelderComponent +0x170 (context handle) is 0 on both fighters; the ActionKit (37a214d9) is shared, not a file.

## Asset archive scan (2026-12-10 21:10-23:30)
research/game_files/asset_groups_scan.py over the 141 gameassetpc_* archives (no _sound/_high), every entry
decompressed (27 min), log logs/asset_groups_scan.log:
- 0 WelderGroup objects found (the class crc never appears in the asset archives in readable form).
- Warden's TH group id 430f2b33 appears exactly once: entry fd7ceb3fe69c7751 (gameassetpc_00_ay and the same
  entry in gameassetpc_01_ap, 1.4 MB). That entry is a flat table of 16-byte records (8-byte id + 8 bytes of
  flags), about 87,000 ids: a global id table (streaming/dependency list), not the group itself.
- Shugoki's group id 19ea37d3a appears nowhere (not in that table either). Neither id is a forge entry id.
Conclusion: hero animation groups are not stored as plain objects in any archive we can read; they are most likely
inside an inner packed layer of the asset entries, which our reader does not unpack. Loading them on demand
would need that format plus the engine's per-participant asset request.

## Next (not needed any more)
Find the asset file (gameassetpc_*) that holds a hero's WelderGroups: scan the asset archives for the class crc
of WelderGroup with Shugoki's group id 19ea37d3a (big scan, hours), or find how a match requests a participant's
animation data (the per-hero asset request at match load: what does the session load for each agent?).
