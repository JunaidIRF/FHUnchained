# Emotes in a match (2026-12-19, code src/features/emotes.c)

Checked live (read only, Conqueror and Warden in training):
- The four equipped emotes: fighter +0x830 (and +0x4db8) = UnitEmoteCustomization (vtable 3386458): handles +0x20 free roam 1, +0x28 free
  roam 2, +0x30 combat 1, +0x38 combat 2 (the emote's EmoteType +0x64: 0, 1, 2, 3; every event emote is type 0 = free roam).
- The fighter's override list is in his synced state: part 0x24, +0x20 = entries of 12 bytes {DecisionRoot*, GraphType}, +0xC8 count (max 14).
  Emotes: GraphType 1 combat 1, 2 combat 2, 3 free roam 1, 4 free roam 2. At the spawn FUN_14150202c puts the four in (FUN_14180e184).
  FUN_1414f76f4(state, GraphOverrideContext, graph type, reset, replace, only if different) adds / replaces, FUN_1414f7a70 removes. The game has a
  message for it too (class 0xd7329c0e, FUN_14158ac58, used by ActorGraphOverrideContextClipEvent).
- The emote's override: handle at +0x300 (SKUReference_GraphOverrideContext) -> object, +0x50 DecisionRootOverrides (one root).
- All emotes of a hero (156 for Conqueror, 155 Warden): emote +0x58 = its item pack, pack +0x28 = the hero's variation, variation +0x60 = all his
  packs (86, all loaded), pack +0x90 = the pack's emotes. All descriptors and overrides are loaded in a match, the animations are not:
  FUN_1412219ac(emote, 1, kind 0) loads (counts at +0x30A), FUN_141221858 ready, FUN_141221be8 releases.
- Names: UIData +0x1F0, DisplayName text id at emote +0x278. No emote has a picture (all texture references are empty, live check of 156).
- Paired emotes (21 of Conqueror's): the override has two roots: "..._Waiting" (graph type 0, goes into the slot) and the part with the partner
  (graph type 10). FUN_141548780 (every tick): a fighter whose input names another one as emote target (record +4 handle, +0x18 bits 4-6 = 5) gets
  that one's override as type 10; when the target is gone it is taken out again, so the target must be held. The answer = WantedEmote 6.
- AI bots don't submit inputs (FUN_14152ace8 is for players): their input is worked out in the simulation (FUN_1415387fc from state part 0x78 +0x14f).

The input: ActorInputState record (31 bytes, all names in FUN_1414eb180) +0x18 bits 0-3 = WantedEmote: 1 = the combat 2 slot, 2 = combat 1, 3 = free
roam 1, 4 = free roam 2 (checked live: each started within 35 ms), 6 = paired. FUN_14152ace8(fighter, record) stores and sends this PC's input.

Objects and sounds of an emote (violin, card): effect tables at emote +0x68 (handles; e.g. 6_EMOTE_DeathCard), sounds +0xB0. FUN_1412219ac loads them, but the
hero only shows those in his FeedbackComponent (entity = Actor +0x20; FUN_141067e70(entity, class 3fce120); tables +0x30, count +0x38). The spawn
(FUN_141751354) puts in the four equipped emotes'. The hero menu's way for a hero who is there: FUN_141797c1c = FUN_1410c8ad4(component, tables, 0) +
FUN_14113aa7c(entity, emote, 0) + FUN_1410c8824(component, 0); to take them out FUN_1410c8d2c + FUN_14113ab28. Not done: the partner's part of a paired emote
(+0x80) is looked up in the customization's four emotes (FUN_1415081cc).

## Who may join a paired emote (2026-12-19)
Decided on the PC of the one who joins. FUN_1415702d8 (targeting, Actor +0x2f8) gives ContextualTargetType 5 (EmoteTarget) only when: not locked on
(targeting +0x88 == 0), no other context target (filter +0x7c8), condition AllowEmote (crc a8679f06), and somebody passes the emote filter of
FUN_14156c34c: within 3 m, his current move has tag 0x1e (EmotePaired), and relation == 2 (same team; FUN_14171c104: 1 = enemy, 2 = own team).
The game option EnableEmoteHostileTargeting (crc 42736b74, index DAT_144369ffc, options DAT_1442bba48, value +0x78) chooses the second filter
(+0x7f0), which has no team check. It is off in this copy, so enemies (every duel) could never join. fh_enemyemotes 1 turns it on (per PC, saved).
Also fixed: our code put the own emote back while he was still waiting ("Waiting_..." has no "Emote" in its name); now by the move's root (node +0x28).
