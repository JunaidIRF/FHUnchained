# The game's own HUD, the camera, and how teams look (2026-12-25; src/features/hud.c, ffa.c, camera.c)

## The parts of the HUD
Each part is a scene with a "marshaller" that fills it, class `UI...Marshaller`, all from `UIHeadsUpDisplaySceneMarshaller` (0x4b8 bytes). Slots that matter:
- 35 = may it be seen now: the same function for all, `FUN_141aa8aac` (menus, settings), then the class's own slot 42. 0 = it fades out.
- 27 = fill it, each frame. 49 = made, 26 = gone.

| Part | Class | vtable |
|---|---|---|
| the bar at the top | UITeamVersusMarshaller, ..Beta | 34420c0, 34422b8 |
| the same for free for all (nobody uses it today) | UITeamVersusFreeForAllMarshaller | 3441d60 |
| map in the corner | UIRadarMarshaller | 343fdb0 |
| feats, renown | UIFeatMarshaller | 343eb08 |
| Quick Chat | UIQuickChatMarshaller | 343fc30 |
| "Kill: +18 Renown" | UIKillScoreMarshaller | 343f4d8 |
| health bars, names, marks | UIActorStatusMarshaller, ..Beta | 3452f90, 3453280 |
| guard and attack marks | UIFightMainCharacterMarshaller, UIFightOpponentMarshaller | 3453fe0, 34541c0 |
| the dot in the middle | UIReticleMarshaller | 3441130 |

## One record for each fighter
`UIActorData` (0xda0 bytes): all of them at `*(DAT_14436a488) + 0x350`, how many +0x358 (low 14 bits). +0x20 name, +0x28 team, +0x90 id, +0xb8 health, +0x120 bounty .., +0x908 emblem, +0x968 attitude for each
view, +0x988 kills, +0x98c deaths, +0xa4a alive, +0xa4d a player, +0xa50 a bot. `FUN_141510ea4(handler, all)` fills it: handler +8 the actor component (+0x1cc its team), +0xb0 the record.
The scoreboard is on the screen while the byte `*(DAT_14436a488) + 0xb20` is 1 (UIScoreboardInGameWidget, slots 23 and 25).

## The bar at the top (FUN_141b4a9fc, slot 27)
this +0x4d8 the mode's `UIGameModeConfig`, +0x8f0 the model of the scene, +0x930 / +0x948 the fighters of team 1 / of the others, +0x4ec bit 3 = make these two lists again (`FUN_141b4c2c8`).
In the model: +0xb48 the middle: `FUN_1422c2f24(m, wide string)` the timer, `FUN_141b56438(m, text id, "RoundNumber", ..)` the line above; +0xd88 the player's side, +0xb80 the other one:
`FUN_1422c1ab8` score, `22c1a74` crest, `22c1be8` colour, `22c1c74`, `22c1af8` flags. A localized text (0x28 bytes) with id 0 and a string at +0x10 shows that string.
There is room for four portraits on each side.

## Names in the messages, takedowns (12-25 afternoon)
- "You killed ..", ".. has been killed", Quick Chat: `FUN_14174fe68(player, viewer, flag)` gives the name in the colour of his team (player +0x50; `FUN_1417e6134(viewer, team)`), `FUN_1408d5810` puts it into the text.
- The scoreboard's takedowns (UIPlayerData StatTakeDowns, filled by `FUN_1417e7918` from the match's statistics) come from `FUN_14131a62c(it, killer, victim, ..)`: only when the two are in different teams
  (131a843: `cmp eax, ebx; je`). The fight's own score (Kills, renown) counts a kill whenever the two are hostile (`FUN_1412e9c90`).

## Why a teammate is blue, and how he gets orange (free_for_all)
The attitude (`FUN_14171c104`, feats_boosts_teams.md) decides the fight, not the colours. Those come from the team number, in three places:
- the HUD: `UIActorData` +0x28;
- armour and effects: `FUN_14049d110(actor)` = the team as the player sees it (1 his own, 2 the other), used by `FUN_14049cd40(actor, 1)`, which sets the colours;
- which effects are for whom: `FeedbackReplication` in the FX tables (+5 himself, +7 friends, +8 enemies, +0xc .. teams), `FUN_1410cdc34(it, viewer, whose, team, team)`. The blue outline is
  `FX_TEAMID_POST_PlayerOutline` (21fd18153) in the FX table 1_Targeting_TeamID_ACT (225e0eaef), started when a fighter comes (EntryID_FirstUpdate).

## Watching others after your fall (12-25)
`ActorDeathCamHandler` (vtable 33e2548; +8 its fighter, +0x30 who is watched, +0x38 the mode, 0xe = another fighter, +0x80 the list, count +0x88). `FUN_14155e11c` makes the list. Whom it takes: LimboSettings
(`FUN_14155c4c0`) +0x4C: 0 nobody, 1 the own team, 2 all, 3 / 4 its players only. `ffa.c` lets it read 2 with free_for_all or fh_spectate 1. Q and E: `FUN_14155d7b4` asks the actions +0x720 / +0x728 of the input and calls
`FUN_14155d998(handler, 0, back)`; `FUN_14155e458` leaves out the fallen. Nothing there asks for the team.

## The camera
`DAT_1442fe900` CameraManager (camera.c). In a match it is a `HeroNodeDrivenCamera`; slot 29 (`FUN_1415cd498`) works out +0x20 place, +0x30 rotation, +0x68 FOV in each frame, and the picture is
made from these. Slot 17 (`FUN_140b36150`) looks like the place to change it, but nobody calls it for this camera.
The fight's rays (`FUN_140bf3a38`, props.md) say what a line through the picture hits.

## The modifiers' icons over a fighter (2026-12-26, `src/features/modview.c`)
- `FUN_14150d02c(state, list, &n)` puts the pictures (`FUN_1414cff54`: UIModifierData of the descriptor, +0x100) of the first modifiers it finds into the UI's record of the fighter: a list of 4 places, each +8 the
  picture's handle, +0x10 used. `FUN_141c007b4` (UIActorStatusMarshaller slot 52) hands them to the scene, `FUN_141c0185c(view, i, picture)`: the health bar's scene has 4 pictures, set by four functions of their own.
- So there can't be a fifth without another scene file. `fh_mods icons 1` lets the 4 places take turns instead. The game asks for every fighter in every picture (`fh_mods icons time` measures it). 64 fighters with 7 modifiers each: the game's own 5 to 7 ms
  of every second; going through all of them each time 52 ms, 5 % of the time; with a fighter's pictures kept for a quarter of a second 3 to 4 ms.
- A fighter's modifiers: +0x9E0 a list like the others of the fight (`FUN_1412cc49c` = the places taken, `FUN_140bfd33c` = one of them): +0x2C the level of each effect, +0x54 how many, +0x58 valid
  (`FUN_1417e968c`), +0x90 the descriptor, +0xA0 since when, +0xA8 where from (0x12 = the game mode).
- The greatest health is part 0x38 +0x1C (+0x14 the same), +0x10 the health, x 100. In the step in which the greatest is raised the health still can't go over the old one: `max_health` fills it up three steps later.
