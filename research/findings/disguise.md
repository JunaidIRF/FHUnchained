# Hiding a fighter, outlines, voices, one fighter's rules (2026-12-26, `src/features/fighters.c`)

All checked live in Elimination (tests/live/live_prophunt.py).

## Hidden
- `Entity` +0xC0 is a word of flags: bit 0x11 `IsHidden`, bit 0x22 = something has set it (then bit 0x23 keeps what it was before). Slot 22 (`FUN_14106661c(entity, 1)`) hides, slot 23 (`FUN_1410666b8`) gives back
  what was. The game's own `VisibilityEvent` does the same (0 show, 1 hide, 2 the other one).
- A fighter is more than one entity: the ones below him (+0xA0 Hierarchy: +0x48 first child, +0x50 the next beside it), and the ones his skeleton holds, the weapon among them: component `FUN_141068730(entity)`, count
  at +0xDC0 (+0x18 for the other thread's copy, `FUN_1405b1334`), `FUN_140dd4cec(component, i)` the i-th.
- The place he is drawn at is his Entity's +0x20 matrix (rows right, forward, up, place): smoother than the fight's own steps (30 a second). An object that follows it doesn't shake.

## Outline
`SilhouetteEvent` (slot 18, `FUN_14127d594`) and `FXSilhouette` end in `FUN_14127c488(manager DAT_144368000, entity, 0xffff, colour, colour inside, 0xff, with its children, handle)`; the colours are 4 bytes R G B A, the handle is
the empty one. `FUN_14127c7ec(manager, entity, 0xffff)` takes it off. Works for any entity with a picture, also behind walls.

## Voices
- What a hero can say hangs on him: FeedbackComponent (`FUN_141067e70(entity, 3fce120)`) +0x60 handles of his sound sets, +0x68 how many. A `VoiceSoundSet` (vtable 33690d8) or, for the emotes and executions of some heroes,
  a `DynamicSoundSet` (3364510) has at +0x40 entries { definition, SoundEvent * }. SoundEvent +8 the Wwise id, +0x10 the name.
- The names say what it is: `.._EMOTE_COMNEG01` (combat emote, taunt), `COMPOS` (cheer), `FREENEG` / `FREEPOS` (free roam), `FINISHKILL_KILLEXEC1`, `FEAT_FFURY`. `ONO` = without words, `SPK` = spoken (newer heroes), `EMLAUG` a laugh.
- Played with `SoundPostEvent(event, sound object, 0, 0, 0)`, the sound object from `FUN_140ecc3d8(&ref, entity, -1)` (one reference). It returns 0 when he is too far away to be heard.
- The battle cries ("Incredibilis!", "Miserum!") have `NATSP` (native speech) in their names and are in the set `Voice_.._<hero>_Specials`: 459 events, 262 of them with words, 249 after leaving out those with near-silent sounds (measured; `QUIET`) (`research/generators/voice_lines.py`; the others are `ONO`).
  An event's number is the FNV-1 of its name in small letters. Each hero voice has one sound bank with all its events, loaded only with the hero; `FUN_1420a1160` loads it for somebody else.
- Where those banks are: `SoundPackages\*.pck`, only lists of pieces, most of them entries of the `*_sound.forge` archives (`research/game_files/sound_packages.py`, checked: the pieces add up to the package to the byte). The native lines
  are the same in every language, so their sounds are in the sfx packages while their events are in the `vo` ones.

## One fighter's rules
Nearly all questions about the 50 switches (rules.c) go through `FUN_141501b4c(context, crc32)`; the context is a piece of the fighter (+0x8E8, +0x990 ..). Aimed feats need `AllowAimedAt` of the target: without it a kunai or an
arrow never leaves; sent to a place (`place_feat`) they fly and hit him all the same.

## Areas of effect
`FUN_141a1e984(manager, what)` starts each one: +0x20 its place, +0x30 the description (+0x20 the handle of the `AreaOfEffectArchetype`), +0x60 the handle of whose it is. The archetype's stages (+0x20) have the kind of effect
(+0x3C) and the radius (+0x4C). The Lawbringer's bomb (Pugno Mortis) is 4ca007e2.

## The end of a round
A decision written once (`FUN_1412eea48`, round_end.md) with a team of our choice ends the round for it. It must not be written again later: the next round would end at once.

## Quiet, still, jumping (2026-12-26)
- Sounds: `SoundPostEvent(event, sound object, ..)`; the sound object's +0x28 is the handle of its entity. A muted fighter's are left out there and at `AK::SoundEngine::PostEvent` (some don't come through the first one), for
  him, what hangs on him and his weapons.
- A standing fighter breathes, shifts his feet and looks around, and hanging in the air his picture swings by 8 cm; his place in the fight (fighter +0x40) stands perfectly still. So the object is drawn at the fight's place
  while he stands or is held, and at the picture's place (30 steps a second made smooth) while he goes. Rest limits in centimetres and degrees instead of that looked wrong: it lagged behind and then slid into place.
- No hero can jump. `jump` sets his speed in the physics step (`hook_Step`, props.c): up 4.9 m/s, less by 10 m/s each second, 1.2 m high. On the ground a fighter is kept from walls by lines along them, not by their shapes,
  and those know nothing of a jump: the first version went through things. So each step is tried first: a ray down (`FUN_140bf3a38`) for what he lands on, and his own shape moved along the step (`FUN_140bf3bcc`, the call
  his check in the air makes) for walls and roofs; the part of the speed that goes into something is taken off, so he slides along it.
- Held in a place, in the air too: speed 0 in the same step, and the speed he falls with (physics component +0x199) 0 as well. That one grew all the time he hung there, and a fighter is drawn ahead by it: at 20 m/s he bobbed up
  and down by 0.6 m, and hit the ground with it when he was let go. `Movement` 0 only takes the walking away: he falls, turns and shifts his feet.
- In free roam a bot takes his guard up when an enemy is near: `Lock`, `LockTarget` and `StanceChange` forbid it. The same three keep a player out of guard mode when he presses the key; given while his guard is still up they would hold it up, so 1.5 s after the round start. For the player the input record has the wish for it (+0x19 bits 6-7, 0x40 = free).
