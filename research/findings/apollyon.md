# Apollyon, the boss of the story, as a hero (2026-12-24, src/features/apollyon.c, fh_apollyon)

## What the game has of her
- **A hero of her own**: `GameplayActorDescriptor` 7ab74757 "Hero_Knight_Apollyon", in memory in every match: her animations (+0xE8 26658c2a8, +0xF0 266574f65), sword 7ab7477c (+0x218; it looks like the Warden's. fh_apollyon takes the second one of her pack, 9a96aa7d), armour
  7ab7477d (+0x250), voice (+0x520). The story's and the events' bots are made from it. No menu offers her, and it belongs to no hero of the menus (+0x208, the variation, is empty).
- **Her moves in the story** (12-26): the fighters of the campaign do not have today's moves but those of the game's launch, "RootSet_Alternate" (b5f...; it stands in the heroes' campaign fight data next to
  `Campaign_DefenseGrid_Regular_CurrentStance`). The Warden's is b5f4500c, animations 28645c0b1, 26657530e, 266574714. On top lies her layer, `ActorGraphOverrideContext` b5f45a93 "Boss_Fight_3_Apollyon", animations
  27fd7f7d9. Seen in the first story mission (`fh_flow order fa871a73b0f89eba 4c5143a0`, 12-25): the Warden there walks with Walk b5f444e7 of that set. (6c2c2650 with 6c2c2642 is the same layer for today's moves 430e193f; the events use that one, and fh_apollyon did until 12-26.)
- **She has no walk, run or light attack of her own**: her AnimSet 21ea7ddf8 only has the podium and the face-off, her two animation contents (266574f65, 26658c2a8) are empty. What she does is in the decision tree of
  her bot, `DT_PvE_Boss_Apollyon` 648ff3de (file c2093164c5c8301a of gameobjectpc_01; an object header 0x0e in another file = "it is in the file with this id"): Heavy_Heavy, Light_Light_Heavy,
  Fast_Light_Light_Heavy, Light_Heavy_FromParry, SprintAttack, ZoneAttack, guard break and throws, dodges, and her own in three phases: spinning blade, impale, the extended Warden chain, the claw chain.
- **Her voice**: VoiceSoundSet 9be12c2a (51 slots, 18 of them filled) with the sound bank 1689694320 = FNV-1 of "Oasis_AI_Boss_Knight_Apollyon", and her words of the fight's three phases, events
  "Play_AI_MIOV_SM_M18_MO_S07C08_621 / 651 / 681_BO_APOL_RND" in bank 2229645269. All in the voice packages of build 70.737.
- Bots of the events: `BSD_GMES25_W1_Apollyon_Knight_Champion` and others in GameModeModificationRecipePack (gameobjectpc_00 f9a01d432f0c421f), which is always in memory: "Apollyon the Deceased".
- Not usable: the feats Campaign_Boss_Apollyon_FireBlades / FireBreath (no name, no picture, refused; the breath is a prototype with a cannon ball). Her four executions are the Warden's.
Found with `research/game_files/objrefs.py` (what an object of the files links to).

## Making the player her
`FUN_141720f38(.., agent, .., loadout, .., .., descriptor, ..)` makes a player's fighter from his loadout; with a 7th argument the hero is that one. Hers was refused at first ("Unable to get variation
descriptor of actor Hero_Knight_Apollyon", error 6-133): her +0x208 gets the Warden's variation, in memory. Armour and sword go the way of the mixed looks.

## The layer
The missions' message 0xd7329c0e (`FUN_14158ac58({ context, 1 = on / 2 = off, flags }, fighter, fighter)`) ends in `FUN_1414f76f4(state, context, 0, flag 2, flag 1, 0)` and `FUN_1414f782c`: an entry of the same kind
(combat taunt, combat emote ...) stays unless flag 1 is set, and a player has his emotes there. The state is the fighter's part 0x24: +0x558 the root set his decisions are made from, +0x20 the layers { root, graph type },
+0xC8 how many. `FUN_1414f7d08(root set, context)` refuses a layer made for another set (context +0x68). The game makes the state new at a round's begin and when he comes back, and a single write at the wrong moment is
lost (seen 12-25: one match had it, the next not). So `apo_keep` looks in every step of the fight and puts both in again.
Guard mode without an enemy does not exist in the story's set, like in the game at launch. The attacks follow from her two emotes, with the player's buttons (the conditions are in the root branchings of each attack
graph, +0xB0), within the emote's second:

| Emote | Button | Attack |
|---|---|---|
| combat emote (value 1) | light | spinning blade from the right |
| | heavy top, then top, left, right, right | the chain of five; another side ends it |
| | heavy left | spinning blade from the left |
| | guard break | guard break |
| combat taunt (value 2) | dodge forward | impale: back, charge, through the enemy and on with him |

### On the normal buttons (12-25)
In the story only a bot plays her, and he starts her attacks with an emote. For a player that felt like a trick, so the Warden's heavies, zone and sprint attack and bash lead to hers now, for her fighter only.
How a graph is chosen: a node `DecisionSubRootNode` (slot 34, 120c02c; also `DecisionRootLinkNode`, 120b4b0) checks its condition (the button), takes the graph at +0x70, or one of the layers by the
node's GraphType (+0x30, `ActorDecisionContext` slot 21), and then asks whether another graph stands in for it: `FUN_140d0b74c(graph, root set id)` and slot 23 of the context (`FUN_14142eb18`, a map of the
root set). The context's +0x50 + 8 is the fighter's state (fighter +0x998). `apollyon.c` answers there (ids of the
story's set): Attack_TH b5f4243a -> ExtendedWardenChain_Attack_1 b5f45095, Attack_LH b5f4243e -> her third strike b5f4509d, Attack_RH b5f4243c -> the fourth b5f450a1, the heavies after an attack b5f42ecf / d9 / d4 ->
second, third, fourth, Attack_Sprint b5f42376 -> SpinningBlade, AOE_Special_Strike b5f4241b -> SpinningBlade b5f450a9 / b5f450ad, Push_Front b5f4209c -> Impale_Attack b5f45a99. What comes in is a copy of the graph's head with one entry without a condition: the entries of her graphs ask for the
button (chain: heavy top) or for the emote's.

## LAN (12-25 afternoon, with two games since 12-27)
Every PC runs the whole fight, so all make her from the same hero and give her the moves in the same step: see the comment on top of `apollyon.c`. The host says who is her (names), each PC changes that
player's fighter while it is made (`FUN_141720f38`, 3rd argument: +0 the name, +0x10 the player's id, the key of his loadouts in DAT_1446bc8b8), and the layer comes with the game's own match event.
`FUN_141720f38` runs on the player's own PC only, the others get the finished choice from him. So he says that his fighter is her ("FHU1|APOID|<id>|<name>"): until 12-27 the host never knew it of somebody else,
and she had the Warden's moves there.

## Her picture
A fighter's record (UIActorData) has the hero's at +0xAA8 and, for a player, one at +0xAB0 that the game makes while the match is loaded, from his loadout; the bar at the top shows that one (a Warden).
+0xAB8 and +0xAC0 are hers by themselves. `apo_portrait` puts hers into the first two.
The game has hers: UI_Portrait_Apollyon 131210463 (also UI_HalfBody_Boss_FApollyon 13124e287, UI_Char_FApollyon 131210448).

The story's phases (Modifier_Campaign_Boss_Apollyon_Phase1 .. 3, status effect 5f876f91) are only numbers of a boss: 370 more health, 35 to 55 % less damage taken, revenge. Not used.

Test: tests/live/live_apollyon.py.
