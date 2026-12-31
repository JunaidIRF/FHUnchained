# Feats of other heroes, the map's boosts, who is an enemy (2026-12-22)

## Why a given feat did nothing
- A feat with a button is started by the hero's animation graph: a node with an `ActorFeatDecisionCondition` (one certain feat by its id, "is it pressed and
  possible") and an `ActorFeatClipEvent` (action 1 = `FUN_141625a94` "use it now"). Every hero has nodes only for his own active feats. Measured with a
  Conqueror in Hero Tactics, 70 feats given and pressed in turn: only Juggernaut and Uninterruptible started (moves "Conqueror FEAT00041" / 47). The story's
  feats (`Campaign_*`) have no node in any multiplayer hero.
- Passive ones (descriptor +0x439 = 0) need no node.
- `ft_use_tick` (`src/features/featgive.c`) makes the same call itself. All 43 active story feats and the multiplayer ones start that way. Checked by the target's
  health (280): Arrow Storm 180, Fire Arrows 230, Javelin 180, Kunai 255, Fire Flask 230 / 190, Longbow 200, Crossbow 166.
- `FUN_14161c768(slot, 0, 0)` says whether a feat can be used: 9 yes, 0 passive or its own condition isn't met (Second Wind: health is not full), 1 active, 2
  cooldown, 3 its conditions, 4 locked, 5 no charge left, 6 no target, 7 fight state, 8 fake alive.
- Aimed feats: the player's targeting sends 0x5348d9dd (a place) or 0xd370d340 (a throw) to the fighter, which sets bits 2 / 4 / 8 of the slot's +0x1D6; in guard
  mode the lock target is taken at once.
- 0x5348d9dd is { entity, x y z at +8, slot at +0x14 } (0x18 bytes, constructor `FUN_1417b372c`); `FUN_141626520` keeps the place at the slot's +0x18c. `place_feat` sends it.
  Measured in Elimination with everyone standing still: Catapult -120 to -130, the story's Catapult -94 to -125, Arrow Storm -76 and -100, each time, 3 to 6 s after
  the call. A target that walks away isn't hit, which looks as if the feat did nothing. For bots the slot's +0x1D5 bit 4 (own condition met) is never set, so
  `FUN_14161c768` says 0; `ft_use_tick` sets it for a placed feat (a bot's Catapult: -140 on the hero).
- A feat the hero has himself (Catapult on the Warden) is started by the game after his button press; one placed by `place_feat` nobody pressed, so it never went off (12-25). `fa_direct` now
  starts it when the place comes without a press in the 20 s before.
- `AllowFeats` of a mode is the capability 0xd4395562 (`FUN_1414a9b84`): off in Duel, Brawl, Hero Tactics.

## Borrowed animations (2026-12-23, `src/features/featanim.c`)
- The condition is `FUN_1414893b0(condition, input, feat state, context)`: condition +0x18 whom it is about (0 = himself), +0x20 how the feat is named (0 = by the id at +0x28,
  else by slot). The event's virtual slot 20 is `FUN_1414d8798(event, fighter)`: +0x20 as above, +0x30 the slot, +0x34 the action, +0x38 the feat's descriptor.
- With the feats locked, a given feat that isn't one of the hero's own gets the closest one he has (throw, bow, aimed at a place, shout). When the game asks for that own feat
  and the answer is no, it is asked again with a copy of the condition that has the given feat's id, and the event gets the given feat's slot. Animation, moment, aiming and
  being hit out of it are the game's own.
- What the condition also asks (the registry's names): +0x34 WantedState (1 = pressed or confirmed), +0x38 ActiveState, +0x3C ActivationPossibility (1 = `FUN_14161c768` says 9), +0x40
  TargetingState (1 = the target or place is confirmed). A throw's condition has TargetingState 1, a shout's 0, so the copy always asks for 1: otherwise a shout would start
  while the player still aims.
- Not every animation is possible at every moment. 0.2 s after the target is confirmed any of the hero's feat animations will do, after 0.5 s the feat is used without one.
- `feat_anims.h` (from `data/movedb.json` by `research/generators/heroanim_feats.py`): the feat numbers each of the 39 heroes has moves for.
- It has to happen in the simulation step of every PC. So which hero has which moveset is noted in that step and not where the host calls `give_feat`.
- Checked with a Conqueror, 10 feats (flasks, javelin, kunai, bow, catapult, shouts): each had an animation and took effect on its frame.
- The real move of a hero who has the feat (Orochi's kunai, Aramusha's fire bow, Valkyrie's javelin, Lawbringer's Fiat Lux): one of the fighter's own feat moves is replaced by it
  for the match (`movereplace.c`), and the feat is done with that move's condition. Which move: `g_ft_source` in `feat_anims.h`. In a LAN match every PC
  has to change to it in the same simulation step, once all have it loaded: `featlan.c` (checked with three made-up PCs, `tests/unit/test_featlan.c`, not with real ones).
- The bow in his hand is an effect (`FX_FEA_PRJ_Sa301_LongBow`, 4d359279), and only the effect tables of heroes with a bow have it (`3_ACT_<hero>__FX`, class FXTable, in the file of the hero's body template). It is
  asked for in the first step of the move, so the effect has to be there before: with a table that came with the move there was no bow, except shortly after another feat of the same hero.
  - The tables of a fighter hang on his Entity (fighter's virtual slot 5, then `FUN_141067e70(entity, class)` = FeedbackComponent, +0x30 the tables). The fighter itself is not an Entity (that crashed at 1061c1a).
    `FUN_1410c8ad4` / `FUN_1410c8d2c` give and take tables, `FUN_1410c8824(component, 1)` after either.
  - All his tables of a type (+0x50) are asked, and each answers. With the whole table of an Orochi next to his own every parry had its sparks twice (measured: 6 for 3 parries).
  - A table has entries at +0x20: +8 the kind of event (0xAB, 0xAC, 0xAA ... block, parry, dodge, throws; 0xAF a custom one), +0x18 the selector (+8 the custom definition), +0x50 the effects (+0x10 handle).
    So only the entries for custom definitions that none of his own tables answers are put into his hero's own table for the match (`fa_fx_tick`): 6 of the Orochi's 21 for a Conqueror. 3 sparks for 3 parries, and the bow is there.
- Which of his moves is the one that is replaced (the "carrier"): never one that a feat in a slot is done with (a Raider's Hunter's Mark is his own FEAT00082: with the
  javelin's move in its place he threw instead of marking), best a shout that no feat of the story needs. When he gets the feat it belongs to, it is given back.
  Heroes without any shout (Zhanhu, Nuxia) get one from another hero for the buffs.
- Not every feat move can carry another one: attacks and teleports begin only at an enemy or not at all (Afeera's 137 and 139, Khatun's 163, Virtuosa's 168, Hitokiri's 107, Pirate's 129
  and 130, Shaolin's 85, Peacekeeper's 10, 24, 171, Warden's 7, Jormungandr's 32). Measured for all 242 pairs of hero and feat, locked on and not: `research/generators/feat_carriers.tsv`
  (`fh_feat carrier <n>` takes a certain one). Those are the second list of `feat_anims.h` and are never used.
- To try a moveset with `fh_npcmoves test`, the hero has to die and come back: until then his pose is the one before, and its links lead to the old hero's feats.
- A dead end: the descriptor's `GraphOverrideContext` (+0x430) is empty for all of these feats.
- Some animations have two events that use the feat (Kensei FEAT00038): only the first counts, or a pickup loses two charges. When another feat comes into a slot,
  the old one's "confirmed" bits (+0x1D6 & 0xE) are still set and would set the new one off at once: `fa_changed` clears them.
- Bots: the same animations for `place_feat`, with +0x1D5 bit 4 set for them. A bot who has relaxed (no enemy near) isn't asked about feats at all and does it without one.
  31 bots of all kinds of heroes: Raider, Valkyrie, Shaman, Kensei, Nobushi, Tiandi, Zhanhu, Peacekeeper, Orochi, Warmonger, Arakure ... with their own animations, every feat used exactly once.
- Both messages start with their target, `*(fighter + 0xD0)` (`FUN_140be5f2c`). A feat for one fighter (Harsh Judgment, Chilling Stare) does nothing without it (`FUN_14161c768` = 6).
- `fh_feat anim 2` logs every condition the graph asks once, `fh_feat slots` shows the answer of `FUN_14161c768`. `fh_npcmoves test <root set id>` gives the hero another hero's
  moveset, so one match is enough to try them all.
- 0xd370d340, the throw's message, is 0x38 bytes: target handle, where it starts +8, landing place +0x14, its direction (length 1) +0x20, flight time +0x2c, slot +0x30
  (constructor `FUN_1417b35d8`). With start and direction swapped every throw "worked" and none hit. The path (`FUN_1419ce858`): start + direction * speed * t, minus
  9.81 * gravity * t * t / 2; speed = ProjectileArchetype +0x4C, gravity +0x98, range +0x90.
- Pickups of the story (descriptor +0x43B) count down the slot's +0x1B4. At 0 the game takes the feat out of the slot, its descriptor pointer is NULL then (`feat_left`).

## The map's boosts
Class `Boost`, a map ingredient. `FUN_141951a6c` looks every tick for heroes in its zone, at the place of its entity: moving the entity (`FUN_141068f5c`, virtual slot
14) moves the boost.
The same map played again is not loaded again: a moved boost is still there in the next match. On a LAN that ended a match when one PC had left before the last move, so a moved boost goes back in the first step of the next match (boosts.c). Checked on an Elimination map (5 boosts: 2 attack, 2 shield, 1 health): put on a hero it was taken in 2 s.

## Who is an enemy
`FUN_14171c104(session, team a, team b, flag)`: the same team 2 (friendly), two teams 1 (hostile), 0 or 10 0 (neutral). `FUN_1414d3d90(fighter a, fighter b)` asks it for
two fighters (52 callers: locking on, hits, feats, bots). The engine has 8 player teams (TeamID_1 ... 8), 9 = the soldiers' side, 10 = spectators.

## A match without the menus
The lobby of Hero Tactics starts a session by itself (`FUN_1416a4980`): `FUN_1416a4bd8` takes the mode from `FUN_141ad2380` and a random map that has it. With another mode
object there, `fh_flow HeroTactics` starts any mode the CREATE MATCH page has (`fh_match`).

## The sounds of a feat that is handed out (12-25, src/features/featsound.c)
A feat's sounds are in a bank of its own (`MP_Feats_...`), named in its sound set (Feat...SoundSet); the bank's id is the FNV-1 of the name. When a feat comes into a slot, the game loads that bank (seen in the
log: `sound bank load`). Only two of the feats a mod can hand out are silent then: Campaign_FeatPickup_Kunai (its set CP_Kunai_Snd names no bank; the events are in 3013125044, which the game's list 0x6d of gamedatapc_01
gives to FEAT00043_Kunai) and the arrow of Campaign_FeatPickup_Exotic_Firebow (1015892978). `FUN_1420a1160(bank, callback, cookie, -1)` loads one. Whether an event is there: the table of the event manager
(`[470d568]` +0xC0: +0x28 buckets, +0x30 how many; node +8 next, +0x10 id). The banks of the common sounds and feats are not in the *_sound.forge archives but packed in SoundPackages\\*.pck, so a search in the archives says nothing about them.

## Places for modifiers on a fighter
`AgentModifierEntryListStateDefinition`, made by `FUN_1415b98d8(list, how many, 1)` in `FUN_1414ff154`: players and bots 20 + 10, others 6 or 20. Feats, boosts and revenge use them too. A modifier that finds none free
is refused silently. Above 32 the list uses a longer bit field (up to 160). `mod_places_install` (version_proxy.c) makes it 50 + 10.
Measured 12-26: with 37 places in use a modifier put in last (burning) still works; in all of them at once the Shield modifiers take its damage. What runs by itself (`ActorGESMEntryListStateDefinition`, 10 places, `FUN_1415b9758`) is a
second list; modifiers don't fill it (1 or 2 in use, also after ten deaths). Used places: layout = [fighter +0x998], its +0xE8 / +0xF0 (modifiers) and +0xF8 / +0x100 (the other): the list and its part, the bits are the part +0x40 (up to 32) or +0x44 of the list.

## Aiming, the click, the cooldown (2026-12-26)
A feat's descriptor has its aim data at +0xA8; +0x12F there: 1 = it may be let go without anybody marked (the kunai, the bow and the Lawbringer's bomb have it). While one aims, `FUN_1415641d0` runs each frame; it asks the
InputActions `FeatActivateFromTargetingHeavy` / `Light` (InputActionMap +0x550, +0x558; the map is the actor's +0x468) with `FUN_141116a88`, then `FUN_141564dd0` sends message d370d340. `fh_fighter click` makes that click for
tests. The cooldown is the descriptor's float at +0x74 (`feat_set`): a value of the loaded data, the same for everybody who has the feat, put back after the match.
