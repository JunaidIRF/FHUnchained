# Old (launch-era) movesets in the game files

Built: fh_oldmoves 1 (src/features/oldmoves.c); how it works is the last entry. The rest is how it was found, in order.
Old pre-rework data: _Rework names, RootSet_Alternate, b5f* root sets. Tool:
research/game_files/rootset_compare.py (the movedb walk on every hero root set; full report: rootsets_compare.txt).

## What is there
All 12 launch heroes have a SECOND root set (ids 0xb5f1....-0xb5f8...., in gameobjectpc_00/01) next to the live
one. Each reaches a complete, separate moveset: 121-198 decision graphs and 425-676 moves, NONE shared with the
live moveset (other node ids). The move names are launch-era mechanics that today's heroes don't have:

| Hero | old root set (object id / forge entry) | old moves | not in today's names | examples |
|---|---|---|---|---|
| Warden | Broadsword_RootSet_Alternate b5f4500c / gameobjectpc_00 c24cf22450c35829 | 465 | 137 | Attack_E3_LH_Interrupted (E3 demo) |
| Peacekeeper | b5f1b34a / gameobjectpc_00 f7e474a9c6e717ce | 481 | 130 | Attack_Dagger_Cancel_Left/Right_Strike |
| Lawbringer | b5f503e9 / gameobjectpc_01 d3fee9bb36656a1c | 593 | 272 | Attack_Chains_Finishers_*H_Feint, Attack_LH_Back_Strike |
| Conqueror | b5f8815a / gameobjectpc_01 db0e97217768d686 | 522 | 263 | Attack_LH_Charged_Strike, Attack_LH_Lvl1_Strike |
| Orochi | b5f369cb / gameobjectpc_01 8d14f8d19ca84ddc | 568 | 231 | Attack_H_BackDodge_L/R_* (back-dodge heavy) |
| Kensei | b5f54428 / gameobjectpc_00 9337017d81f734af | 580 | 221 | old minion (OOL) attacks |
| Nobushi | Naginata_RootSet_Alternate b5f7a1ea / gameobjectpc_01 ed81f8015d952dbf | 537 | 157 | ArrowStrike |
| Shugoki | b5f7cd79 / gameobjectpc_01 fa9cbad275e4b1ae | 425 | 139 | old minion attacks |
| Berserker | b5f59431 / gameobjectpc_01 b76651128b98f4bf | 532 | 167 | Attack_H_Kill_OOL_* |
| Raider | b5f66ba4 / gameobjectpc_00 b663b50decafdd52 | 676 | 360 | Attack_Chains_Finishers_Charged_Unblockable_* |
| Valkyrie | b5f26c21 / gameobjectpc_00 bdb422956379974e | 542 | 195 | Attack_LH/RH_Charge_Min/Max, *_Strike_Max |
| Warlord | b5f2db36 / gameobjectpc_00 a0af1fedc0f698e0 | 461 | 121 | Attack_*_Strike_OOLM_* |

Also: HorseRider root sets (Knight / Viking champion on a horse, campaign: 40 graphs, ~200 moves; plus an old
b5f6a4a3 Knight one with 644 moves) and the Ezio Peacekeeper (200 graphs, all shared with today's Peacekeeper).

## What it would take to play them ("classic moveset", an experiment)
1. Load the old root set's file into a match: `fh_loadset <forge entry id>` (src/features/dataload.c). CAUTION: these are
   gameobjectpc entries, and loading one gameobjectpc entry (aa9787780d356b98) crashed the game on 12-10.
2. Make a fighter use it: find where the fighter's ActorDecisionHandler (Actor +0x368) keeps its root set and
   whether the handler can be pointed to another set (and re-initialised) without a respawn. Not researched yet.
3. Animations: the old moves point to their own animation groups. Whether those still ship can't be read from the
   archives we can open (the asset archives' groups are packed: anim_without_hero.md). A missing group handle is
   flagged invalid (bit 26) and the game traps (int3) when it uses one: a crash risk to check in a test match.

## Leads for step 2 (static, 2026-12-11 00:32)
- The game's test framework can run a root set on a player: dtestscriptactordecisionrootsetautoplay
  (FUN_14164af2c, "trigger and monitor actor decisionrootset auto play using (rootsetname:string)"):
  FUN_141589494(ActorManagerGameData DAT_1446c1ba0, &handle, name) finds the root set by NAME (the test framework's
  root set list, ActorManagerGameData, the same one fh_loadset's loader serves) -> FUN_14164b7d8: the first player
  (FUN_14171730c list +0x20/+0x28, entry +0x38), request = { handle of that actor +0x348, root set handle, flags }
  (FUN_1414477a8 / FUN_141447bb8) -> FUN_141a41150(DAT_14436a438, request): a manager queue (+8), the request's
  vtable +0x30 checks it. "AutoPlay" probably plays the set's moves automatically (coverage test), so it may or
  may not swap the moveset: the request class (vtable of the object at step +0x20) is the next thing to read.
- A data-driven override exists: "ActorDecisionOverride_ActorDecisionRootsetOverride" (enum name, no code user
  found) and IOActorDescisionRootSetOverride (interactive objects, FUN_141919244 / FUN_141943320): the game can
  give an actor another root set for an interaction; worth reading for a clean swap.
- (00:34) The engine swaps root sets / graphs on an actor by design: InteractiveObject::ActorDecisionOverride enum =
  None / ActorDecisionRootsetOverride / GraphOverrideContext (an interactive object, e.g. a ballista, gives the
  actor another root set while used); IOActorDescisionRootSetOverride = a 0x10 record of two handles (FUN_141943320
  copies it). DecisionRootSet has fields m_DecisionRootOverrides and m_AllowedRootSetLink (registered in
  FUN_14120c500). Next: find who applies an ActorDecisionRootsetOverride to the actor's decision handler (that call,
  given the old root set, would be the clean "classic moveset" switch).

## LIVE (06:43, Hero Tactics, Warden vs Warden bot; PC unlocked)
- STEP 1 WORKS: `fh_loadset b5f4500c` (the old Warden root set id is also an 8-byte gamedatapc entry, like the live
  ones) loaded at once in the match, no crash: loaded moves 7125 -> 7590 = exactly its 465 moves.
- ANIMATIONS: 372 of the 465 old moves have their animation group loaded, 93 not
  (old minion attacks, deaths, feats), none invalid. Old attacks: 27 use the SAME group as today's move of that
  name (lights, heavies, chains, OOS, revenge, sprint, pushes), 2 have their own (Chains_Finishers_LH/RH_Strike),
  26 have no move of that name today (mostly minion attacks, not loaded; Attack_TL_Back_Strike and
  Attack_OOL_Combo_LL_Strike loaded). So a classic Warden would mostly animate; it differs in timings, links,
  properties and its old-only moves.
- WHERE A FIGHTER KEEPS ITS SET: root set objects (vtable 0x33D31A0) have their id at +0x18;
  the two fighters' ActorDecisionHandler (vtable 0x33E26F0) point to Warden's live set at handler +0x58 (a plain
  object pointer).
- SWAP TEST (+0x58 -> the old set for 15 s, then back): no crash, but both fighters were
  idle (Hero Tactics bots don't attack) so nothing re-read it: no effect seen. Next (in play): swap
  the player's handler, then do moves; watch fh_movewatch for old-set ids (and whether a respawn resets it).
- 2026-12-11 07:52: dev command `fh_rootset <id> | reset` (src/fhu_core.inc.c) does the switch for the local player
  (after `fh_loadset <id>`): switch + reset verified live (handler +0x58 old set, then back), no crash. The effect on
  play: none (see the end).
- 08:50 (type registry, q.py layout): ActorDecisionHandler +0x48 / +0x88 / +0xC8 = MainDecision / ParallelDecision /
  CosmeticDecision (AgentDecisionEntry, 0x40 each). AgentDecisionEntry: +0x00 OwnerAgent, +0x0C Layer, +0x10
  DecisionRootSet (in use: handler +0x58 = MainDecision's, what fh_rootset swaps), +0x18 CurrentClip, +0x28 a
  second DecisionRootSet next to +0x30 RequestedClip: likely the REQUESTED root set the game applies itself at the
  next transition (the clean switch). Next: find the code that moves +0x28 -> +0x10 (typed decompile).
- 08:55 the entry's clip switch = FUN_1414ee428 (callers FUN_141562064 / 194 / 210: the handler's 3 entries, and
  FUN_14192a598): if RequestedClip (+0x30) != CurrentClip (+0x18): RootSet (+0x10) = RequestedRootSet (+0x28),
  CurrentClip = RequestedClip, then the request is cleared. So every clip request carries its root set; fh_rootset's
  swap of +0x10 lasts only if the next requests are made from it (e.g. when a move ends and the decision starts
  again from the root set). A cleaner switch may need writing the requested pair.
- 09:05-09:25 SURVEY (old set + the hero's current animation content
  loaded in a live match; old attacks "_Strike" without minion moves whose animation group is loaded):
  Warden 24/24, Kensei 35/35, Nobushi 44/44, Valkyrie 34/36, Warlord 24/25, Raider 42/48 (good);
  Lawbringer 40/54, Conqueror 26/36, Shugoki 14/21 (partly); Peacekeeper 6/33, Orochi 2/36, Berserker 0/44 (the
  assassins: their old animations are not in today's content). No crash, no invalid handles in all 12 loads.
- 2026-12-11 19:20 SURVEY WITH THE ALTERNATE CONTENT:
  old set + main content + <Hero>_AlternateAnimation_Content (M and F): old attacks animated: Warden 24/24, PK
  34/34, Lawbringer 54/54, Conqueror 36/36, Orochi 36/36, Kensei 36/36, Nobushi 44/44, Shugoki 21/21, Berserker
  42/44, Raider 47/48, Valkyrie 36/36, Warlord 25/25. The first survey's "poor for the assassins" was the missing
  alternate content. All 12 launch-era movesets are playable as far as animations go.
- 2026-12-16 SOLVED: the set a fighter really uses is state +0x558 -> FUN_14142ccec(root set, fighter +0x2C10, state, flag); +0x58 / fh_rootset has no effect on play. src/features/oldmoves.c swaps the argument there (fh_oldmoves on|off), Warden tested live. FUN_1414f7dd8(state, root set, ctx) is the game's own setter of +0x558.
