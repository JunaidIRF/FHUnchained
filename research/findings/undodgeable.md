# Undodgeable attacks (2026-12-19)
- An attack can be dodged only while its move carries the clip tag 9, ActorDecisionClipTag_Fight_Dodge (move node +0x418 tag containers, container
  +0x20 tag, +0x28 ActorFightClipTiming: +8 type 2, +0xC start, +0x10 end, frames). Tag 8 (Fight_Parry) is the parry window in the same way.
- A dodge (the dodger's move has tag 0xa DodgeActive or 0x23 SuperDodgeActive) tells the attacker (event 0x98a9f364 in FUN_141549b34; FUN_141531734); with tag
  9 active he stores the dodger's place (+0x50c) and the attack stops following him. No tag: it keeps following.
- Bots: BotTargetStatePredicate_IsDoingDodgeableAttack (0x11) = FUN_141490cb0 = the move has tag 9; parriable (0xf) = tag 8; unblockable (0x10) = ability +0x20.
- The game's own undodgeable attacks have no tag 9 (111 of them) or an empty window (Warlord Attack_CounterSlash_Strike 21..21): read from the data files
  with research/game_files/movedb_dodge.py, checked against 1208 loaded moves (all the same). In movedb.json: "undodgeable" 0 / 1.
- The blue glow is separate: a cosmetic timing (node +0x2F8, DecisionCosmeticClipTiming) whose FeedbackSelector (id 0xAF = custom) has the
  CustomActorFeedbackDefinition edd5f7e3; the actor effect table 42eff573 answers it with FX_ACT_UndodgableAttack_shadow (123d74ed7). Of 1907 loaded
  attacks only the two undodgeable Warlord ones had it.
- Our edit (src/moves/movedodge.c, field "undodgeable"): tag 9 -> 63 (unused) and the glow's entry added to the list; both undone when the edit goes.
- 2026-12-19, first test in play: the rule worked, but no glow, because md_install looked for the parent class's vtable (DecisionCosmeticClipTiming 33b4368); every
  move's timings are ActorCosmeticClipTiming (33e4418). Fixed; tests/live/live_undodgeable.py checks the conditions against the running game. Warden's and
  Lawbringer's FeedbackComponent (+0x30 FXTables) both have table 42eff573, so the effect is there for heroes without a glow of their own.
