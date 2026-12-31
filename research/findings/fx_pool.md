# Effects that vanish after some matches (2026-12-26, `src/features/fxpool.c`)

What one sees: no white sparks at a parry any more, with any hero, also in the next matches, until the game is started again. Sparks of a normal block, blood and sounds are there.

- The parry's effect is FX `623fc82f` (`FX_BLOCK_Parry_Heavy_defender`), 4 elements; elements 0 and 1 are `FXSpawnedEntity` (vtable 3345c68): they put a copy of an Entity into the world, 0 `4aaa2a8c` `GFX_BLOCK_Parry_Heavy`
  (a SplashFX, the sparks), 1 `44bd6258`.
- An element with bit 0x10 at +0x8C keeps its copies in a pool (+0x90): +0 the free ones, +0x18 (element +0xA8) the ones in use, +0x30 (element +0xC0) how many it may have. `FUN_140cc16a8(pool, world, original)` gives a free one
  whose world (Entity +0xD0) is this one; else, if there are fewer than allowed, a new one (`FUN_141065b6c`); else nothing. `FUN_140cc190c` puts one back. The same for `FXSpawnSkeleton` and `FXSpawnTrail`.
- When a match is left, its world goes. The copies stay in the pool with no world (+0xD0 = 0), are never taken again, and count. This FX stays loaded all the time and may have 4, so after four matches with a parry there is none
  left: 3 free, then 4 free, then no sparks. Two parries at the same moment use two up. Which mode is played doesn't matter.
- Others found with a pool: 20 and 120 allowed, so it takes far longer there.
- The fix: when the function gives nothing, it is asked again for a copy with no world. What called it puts the copy into the world of now (`FUN_140cc20c8`: "is it in this world? else add it"), as it does with a new one.
