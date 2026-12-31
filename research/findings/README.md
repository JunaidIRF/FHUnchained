# What was found in the game (build 70.737)

Notes from working on the mod: how the game does something, and what the mod does with it. Addresses are those of `scimitar_memtagfinal_x64.exe`
(image base 0x140000000); `FUN_...` are Ghidra's names for functions without one.

| File | Topic | Where it ended up |
|---|---|---|
| [adding_links.md](adding_links.md) | how a move's links (chains, feints) are evaluated, and adding one | `src/moves/movelink.c` |
| [anim_copy_safety.md](anim_copy_safety.md) | animation copies when a match ends (the two counts of a handle) | `src/moves/moveanim.c` |
| [anim_without_hero.md](anim_without_hero.md) | another hero's animation without that hero in the match: the game's loader | `src/moves/moveapi.c`, `src/features/dataload.c` |
| [animgroups.md](animgroups.md) | each move's animation group from the data files | partial (65 % of the moves), not used |
| [big_lobby_audio.md](big_lobby_audio.md) | silent fighters in big matches: the sound memory budget | `src/version_proxy.c`, `[sound] bigmatch_audio` |
| [big_match_crash.md](big_match_crash.md) | crashes in big matches: the revenge list overflow | `src/features/bigfix.c` |
| [big_match_fps.md](big_match_fps.md) | low fps in crowds: the cloth grouping | `src/features/clothfix.c`, `[performance] fast_cloth` |
| [emotes.md](emotes.md) | any emote in a match, paired emotes, who may join | `src/features/emotes.c` |
| [fight_info.md](fight_info.md) | deaths, killers, feats, health, the game's own match events | `src/features/fightinfo.c` (mod API 8) |
| [leave_match.md](leave_match.md) | leaving a match from code | parked |
| [minion_kills.md](minion_kills.md), [minion_splice_table.txt](minion_splice_table.txt) | the old minion kill animations | `src/features/oldmoves.c` |
| [old_movesets.md](old_movesets.md), [rootsets_compare.txt](rootsets_compare.txt) | the 12 launch heroes' old movesets | `src/features/oldmoves.c` |
| [other_characters.md](other_characters.md) | bosses, captains, the guardian, soldiers | `src/features/mixlooks.c`, `oldmoves.c` |
| [replace_move.md](replace_move.md) | a fighter runs another hero's whole move | `src/moves/movereplace.c` |
| [feats_boosts_teams.md](feats_boosts_teams.md) | feats of other heroes, the map's boosts, who is an enemy, a match without the menus | `src/features/featgive.c`, `boosts.c`, `ffa.c`, `flowcmd.c` |
| [props.md](props.md) | objects of the maps in a running match, solid for the fight | `src/features/props.c`, `proplan.c`, `examples/mapedit` |
| [hud.md](hud.md) | the game's own HUD, why a teammate is blue, the camera | `src/features/hud.c`, `ffa.c`, `camera.c` |
| [fx_pool.md](fx_pool.md) | effects that vanish after some matches (parry sparks): the pool of spawned objects | `src/features/fxpool.c` |
| [arcade_missions.md](arcade_missions.md) | who comes in an arcade mission, and how many | `tools/make_arcade_data.py` |
| [disguise.md](disguise.md) | hiding a fighter, the game's outline, voice lines, rules for one fighter, areas of effect | `src/features/fighters.c` |
| [apollyon.md](apollyon.md) | the story's boss as a hero: her own hero entry, boss moves as a layer, voice | `src/features/apollyon.c` |
| [round_end.md](round_end.md) | how a round ends, and bots in a match without bots | `src/features/roundkeep.c`, `botspawn.c` |
| [speed_hitch.md](speed_hitch.md) | what has to be scaled to slow a move down (a short hitch remains) | `src/moves/moves.c` |
| [training_automation.md](training_automation.md) | starting a match without input | `src/features/flowcmd.c`, `tests/live/fhlive.py` |
| [undodgeable.md](undodgeable.md) | what makes an attack undodgeable, and the blue glow | `src/moves/movedodge.c` |

Mixed looks (where a fighter's armour looks come from) is described at the top of `src/features/mixlooks.c`.

## Fields of a move node (checked 2026-12-11)
+0x60 Branchings, +0x2D8 ClipEvents, +0x2F0 DurationFrame, +0x2F8 CosmeticTimings, +0x318 WelderGroup, +0x320 / +0x338 Animation / AdditivePhases,
+0x350 FeedbackTimings, +0x380 MovementPhases, +0x3E0 DefensePhases, +0x3F8 PhysicsParametersPhases, +0x410 AbilityDescriptor, +0x418
ClipTagContainers. A link (DecisionClipBranching): +0x20 BranchingEvents, +0x38 ConditionRoot, +0x48 TargetDecisionNode, +0x58 ParentNode, +0x60
EarlyOutConditions, +0x78 DisableConditions ("force" in fh_move link), +0x80 Timing.
