# The fight: deaths, killers, feats, health, place (2026-12-19, for mod API 8; code src/features/fightinfo.c)

From the decompiled code; live check: see the end.

## The old "FighterDeath" hook was the respawn
FUN_1415299f0 (fighter vtable 33e18a0 slot 57) runs when a dead hero comes BACK: it calls FUN_141536d94, which refills health and
stamina (FUN_1414edc1c) and places him. Log proof 12-18: the bot's "Death Idle" move at 156900, our "died" at 158900 = his respawn.
param_4 = respawn info (+0x6d, +0x75 = the spawn point used, not the killer). So FHU_EV_DEATH came 2-3 s late; "this life" modifiers were
removed at the respawn, which has the same result.

## The real death: FUN_1412e9c90
(scoring manager, time, damage, killer object, victim fighter, attack info, hit info, by environment, flag). Called from the attack code
(FUN_141528c04), falls and damage over time (14152c0e4, 14152c848, 14152dda8) and status effects (141802168). With no killer given it takes
the last one who hit or pushed (FUN_1412ec894). Soldiers and captains go through it too (fighter +0x52c8: 1 hero, 2 soldier, 3 captain).

## Scoring events: FUN_1412c2428(event, manager, sender)
The one function every scoring event goes through (44 callers). Event 0x221c bytes: +0x2215 ScoringType_*, +0x21cd handle of the fighter it is
about, +0x21c5 handle of the other one (handle: +8 object when +0x10 & 0x100000). ActorDeath (1): about = the dead, other = the killer.
ActorKill 5, KillAssist 6, ProximityToKill 7, Execution 8, PointDefend 9, PointCapture 10, AddCurrency 0x1a, ActorDamage 0x1f; the full
list: grep ScoringType_ registry_named.txt.

## Every contact: FUN_141527030(whom it reached, attack info, result, ..)
Called for each fighter an attack, feat or projectile reaches, also when it was blocked, parried or dodged (FHU_EV_HIT). Attack info +0x98 = the attacker's handle. Result: the health
change is (+0x1F98) - (+0x1F94) - (+0x1F9C), +0x1FC8 AgentAbilityResultCategory (0 none, 1 hit, 2 block, 3 miss), +0x1FCC ActorDefenseCategory (0 none, 1 regular, 2 deflect,
3 super, 4 parry, 5 hyper, 6 evade, 7 bad block; measured: a hit 0, a block 1, a parry 4). AbilityResultOption looks alike, but isn't what is in there.

A parry comes from the input: byte +0x1D bit 5 (IsParrying) of the tick's input record while the attack's parry window (tag 8 of its move) is open and the guard is on its side. An enemy's
attack from his right needs the guard left (2), from his left right (3), from the top 4. `fh_input parry 1` does it by itself; `fh_fxlog 1` writes down every effect and sound meanwhile.

## Feats
FUN_141625820(list, time, fighter, FeatDescriptor, FeatAction_*) is the notification (1 anim started, 2 activated, 3 active, 4 deactivated,
10 cooldown over, 11-19 failed for a reason). Fighter +0x4ca0 = feat controller (FUN_141625a94 applies one). FeatDescriptor +0x74 cooldown,
+0x250 UIData: +0x88 DisplayName (text id at +0x2d8 of the descriptor), +0xb8 Description.

Whether a feat is unlocked: `FUN_141501c88(context, the feat's tier)`. The mode's FeatsUnlock (match settings +0x164) says how: 0 BountyLevel (kills),
1 AlwaysUnlocked, 2 ExternalEvent, 3 ManualUnlock = bit 8 of the slot's +0x1D5, set by the equip event 0x48e3ebba with flag 1. The result is written back
into that bit every tick; the HUD's lock shows it. Tier = descriptor +0x438. The story's feats (Campaign_*) are loaded in every match, nearly all with tier 1.

## Fighter state
Layout *(f+0x998), this tick's storage *(f+0xa28) (last tick's 0xa20). FUN_140bfd388(layout, storage, *(layout+N)):
- N 0x24 the main state, 0x34 the 4 feats (0x1e0 each, descriptor +0x1a0), 0x38 health, 0x3c stamina, 0x6c score.
- Energy (health, stamina; names from FUN_1414ed98c): +0 BufferTempEndTimeMS, +4 BufferValueInfinite, +8 BufferValueTemp (shield),
  +0xC CoolDownStartTimeMS, +0x10 CurrentValue, +0x14 MaxValue, +0x18 MinValue, +0x1C ModifiedMaxValue; all x100.
  FUN_1414edfb8(energy, change, past the shield) = the game's change. Setting health to 0 outside the damage code does not kill
  (the per-tick check skips a fighter that is already at 0), so add_health leaves 1.
- Score (names from FUN_1414fd038): Deaths[4] +0, HostilePlayerKills +0x10, KillAssists[4] +0x44, Kills[4] +0x54, LastKiller +0x64,
  Bounty +0x6c, Currency +0x7c, KillStreak +0x80, KillStreakLevel +0x84.
- f+0x40 position x y z, f+0x50 rotation quaternion.

## The game's own match events (its gp_teleport_player and Dev Cheats)
Message 0x373d577b to the scoring manager (session DAT_14436a5a0 +0x20 +0xB90), sent with FUN_140bf3034(DAT_144632538, manager, 0x373d577b, data): the game
sends it to every PC and runs it at the next 100 ms step; only the host's PC may (FUN_14171c780 = a match is running). Data from FUN_1417a80c0: +0 x y z,
+0xC fighter number (fighter +0x10), +0x10 MatchCheatType_* (list: grep in registry_named.txt), +0x14 value (float), +0x18 points, +0x20 team. Handler
FUN_1412f2a98. 7 teleport (players only: FUN_14157f820 looks in the human numbers; then FUN_14152aab4(fighter, pos, direction, fighter, 1, 0)), 10 / 0x19 set
health / stamina in % (bots too), 11 kill (10000 damage from nobody), 0x16 timer (s), 0 kill a team, 1 / 2 points, 3 capture a point, 8 bounty, 9 kill streak.
