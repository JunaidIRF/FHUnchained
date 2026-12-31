# The old minion kill animations (2026-12-11)

Built: fh_oldmoves 1 (src/features/oldmoves.c, way 1 below).

## What exists in the game data (object catalogue objects_all.tsv, scan of movedb_scan.py)
- Only the launch-era movesets (the b5f* root sets, all 12 launch heroes, research/findings/old_movesets.md) have them.
  Structure (old Warden b5f4500c): Attacks -> Attacks_OOL (container b5f4236c) -> **Attack_OOL_Minion** (container
  b5f4237a) -> graphs Attack_Strike_OOL_Minion (b5f4241e, picks the attack), Attack_LH_Recoveries_OOL_Minion_1/_2.
  Kensei (b5f54428), Valkyrie (b5f26c21) and Peacekeeper (b5f1b34a) also have Attack_OOL_Minion_1/_2 and
  **Attack_OOL_Minion_Finishers** (_Light/_Heavy, PK: _A/_B/_C). Today's movesets have none of these (they use
  Attack_*_HitAoE_Minions_OOL instead).
- The moves: out-of-lock attacks on 1, 2 or 3 soldiers in set directions (F, 135L, 135R; "_To_" = from one to the
  next), as Strike / Kill / Miss moves, with **_Slave** moves = the soldier's side of a paired kill. Count of old
  moves with "Minion" in the name: Warden 37, Peacekeeper 50, Lawbringer 45, Conqueror 36, Orochi 52, Kensei 118,
  Nobushi 46, Shugoki 28, Berserker 38, Raider 90, Valkyrie 18, Warlord 1 (only a block reaction).
  Each has its own AbilityDescriptor (e.g. Ability_Attack_LH_Strike_OOL_2_Minions_135L_To_135R) and
  AttackTrajectory (KNI_LSW_LH_Minion_135L_to_135R).
- **Animations are still in the data**: 356 WelderGroups named like the moves (Attack_Heavy_A_Kill_OOL_Minion_135L,
  ..._Slave), in each hero's **<Hero>_AlternateAnimation_Content** (Warden: Hero_Knight_Champion_Broadsword_
  RootSet_Alternate_Content 28645c0b1 + the M/F AlternateAnimation_Content). Loadable like the main content
  (fh_loadset <id>). The first old-moveset survey loaded only the MAIN content: its "poor" results for the
  assassins may only mean the alternate content was missing.

## How links between graphs resolve
- DecisionRootLinkNode (size 0x68): +0x58 DecisionRoot and +0x60 TargetDecisionNode, both handles to fixed objects
  (by id), not names. So the old minion moves' "Link To ..." nodes lead into the OLD root set's graphs.

## Ways to get them into Dominion
1. Whole launch-era moveset: fh_rootset <old set> (+ fh_loadset of the old set, main and alternate content) in a
   Dominion match: the old OOL minion attacks come with it (and everything else from launch).
2. Splice only the minion branch: today's Attacks_OOL container (+0x60 Nodes array) gets the old Attack_OOL_Minion
   container added (the old set + its alternate content loaded), and the old recoveries' final root links are
   pointed at today's graphs (else the fighter continues in the old moveset after a minion kill). Needs live tests
   in Dominion (custom match with bots; unattended start not built: research/findings/training_automation.md lead 4).

## Splice data per hero (research/findings/minion_splice_table.txt, 2026-12-11 19:20)
- Each hero's own Attacks_OOL in today's set found (Warden 4793aa6c: AOE_Special, Attack_OOL_EXPANSION; the old one
  had AOE_Special, Attack_OOL_Minion, Attack_OOL -> insert before the attack container). The ids 1f0db82de /
  21f53647f are shared by all heroes (not the hero's own).
- External root links of each old minion branch with a same-name link in today's set: Warden 21/22, PK 10/16,
  Lawbringer 14/29, Conqueror 11/43, Orochi 47/55, Kensei 12/29, Nobushi 15/21, Shugoki 8/13, Berserker 18/43,
  Raider 22/39, Valkyrie 14/18, Warlord 8/10. The missing ones are old-only follow-ups ("AutoEntry to <old chain
  attack>"); they need a fallback target (e.g. today's Attack_Strike_OOL / StanceChange_Normal).
- Build risks: the container's Nodes array (+0x60) is the game's (allocated by it, freed by it at unload): a new
  array must be restored before the container is destroyed (needs a dtor hook for graph containers, like the move
  node dtor hook), or written in place when there is spare capacity. Root link handles (+0x58/+0x60) copied from
  today's same-name links need their refcounts (+8) raised and lowered on restore.

## Survey (2026-12-11 19:20, live)
With each hero's old set + main + alternate content loaded in a match: the old minion moves have their animation
for every hero (Warden 37/37, PK 50/50, Lawbringer 43/45, Conqueror 36/36, Orochi 52/52, Kensei 118/118, Nobushi
46/46, Shugoki 28/28, Berserker 38/38, Raider 90/90, Valkyrie 18/18, Warlord 1/1). Only Lawbringer's two
Attack_RL_Miss_OOL_3_Minion_135L/R lack one.
