# Slow-down hitch (fh_move speed below 100): findings

State: partly solved. The sound cues scale with the speed now and the swoosh comes with the swing, but below 100 the move still has a "stuck" moment at
the start with the movement sound early, so slowing down stays experimental. The problem (2026-12-10): speed up was good; with SLOW DOWN the move is stuck a moment, then the animation plays,
and the sound plays first (early).

## What speed scales today (src/moves/moves.c mv_speed_items)
length (+0x2F0), link windows (+0x60 branchings -> timing +0xC/+0x10), clip events (+0x2D8 and +0x368 arrays, event
frame +0x8), cosmetic timings (+0x2F8), clip tag timings (+0x418 -> +0x28), phase durations (welder +0x320/+0x338,
movement +0x380, defense +0x3E0, physics +0x3F8), AmoAnimationSettings sync point (welder phase +0x60 -> +0x4 s,
+0x8 frame).

## Not scaled (type registry)
- **DecisionObjectClipNode +0x350: array of FeedbackAnimTiming** (class record 0x143fcde90, header 0x143fcde50,
  size 0x40): +0x30 int, +0x34 int, +0x38 float; base FeedbackBaseSelector: +0x8 int, +0xC int, +0x10 FilterType,
  +0x18 FeedbackDescriptor (the sound / effect), +0x20 FeedbackTableIdentifier.
  Feedback = sounds/effects of the move. +0x30/+0x34 look like a start/end time: NOT scaled -> on a slowed move the
  sound starts at the original (earlier) time = "the sound plays first". Very likely the sound part of the hitch.
- ActorFightDecisionClipNode unnamed numbers: +0x398 int, +0x39c float, +0x438 float, +0x48c int, +0x490/+0x494/
  +0x498 floats (could be timing or AI values).

## Next (needs the game, in the menu is enough: the data is loaded there)
1. Read FeedbackAnimTiming entries of a known move (Warden TH d3748d91, 30 frames): +0x30/+0x34/+0x38 and the base
   +0x8/+0xC. Values within 0..30 = frames, 0..1000 = ms.
2. Add them to mv_speed_items (class check by header, owner check if any), same scaling as clip events.
3. Test: Warden TH speed 50 in training: sound in time? still the stuck moment? If the stuck moment stays,
   look at the welder phase start (WelderParameterPhase / AmoAnimationSettings other fields, StartRatio).

## Done 2026-12-10 16:50
Live (menu): FeedbackAnimTiming +0x30/+0x34 are milliseconds (30-frame move: 0..133; 11 s move: up to ~4233),
+0x38 = 1.0, base +0x8 = 175 and +0xC constant. 25628 objects in 5455 loaded moves, every one owned by exactly one
move. src/moves/moves.c now scales them with speed (SPK_MS: ms * 100/speed, any length; MV_SPITEMS 256).
To check: Warden TH speed 50 in training: is the sound in time now? Is the "stuck a moment" still
there? If yes: next suspects are the welder phase start (WelderParameterPhase +0x10 duration is scaled; the
AmoAnimationSettings sync is scaled; StartRatio/EndRatio of the group are not) and ActorFightDecisionClipNode
+0x398 (int) / +0x48c (int).

## The game's own slow moves (2026-12-10 20:35, live, Warden): what OOS changes
Attack_TH_Strike (30 frames) vs OOS_Attack_TH_Strike (39), Attack_LL_Strike (18) vs OOS_Attack_LL_Strike (27):
- welder phase (+0x320) duration 30 -> 39 / 18 -> 27; its AmoAnimationSettings sync seconds/frame 0.9 s/27 -> 1.2 s/36,
  0.5 s/15 -> 0.8 s/24: the sync frame stays 3 frames before the end (not proportional; our speed scales it
  proportionally: at 50 % TH gets 54 of 60, the game's rule would give 57).
- every other phase / settings field identical (+0x6C..+0x78 = 0.2/0.3/1.0/2.0, AMO +0xC 0.0, +0x10 1.0, no curve).
- the OOS move uses the SAME ability (KC_Ability_Attack_TH_Strike): no hit timing in the ability.
=> speed already changes everything the game changes for its own slow versions (plus the sound cues now). If the
"stuck" moment is still there after the sound fix, try the game's sync rule (sync = new length - (old length -
old sync)) instead of proportional scaling.
