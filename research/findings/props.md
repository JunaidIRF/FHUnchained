# Objects in a running match (2026-12-24, src/features/props.c)

## A copy of an object
The effect "FXSpawnedEntity" (an effect that puts an object into the world) shows the way: cc1f0c (make), cc20c8 (into the world), cc22a8 (place), cc21fc (away).
- `FUN_141065b6c(Entity *template, Entity **copy)`: a copy. The template is an `Entity` of the files; loaded with all it links to (`dataload.c`).
- `FUN_140628638(World *, Entity *)`: into the world. The world = `+0xD0` (AssociatedWorld) of an entity that is in it, e.g. a fighter's (his virtual slot 5).
- `FUN_141063cc8(Entity *, matrix)`: its place, 4 rows of 4: right, forward, up, position. Also every frame. (Its size: below.)
- `FUN_14062867c(Entity *)`: out of the world.
All of it from the main thread: the game puts it into a queue of its own (DAT_14436b170).

## Which objects
`objects_all.tsv` has 872704 entities, nearly all of them placed parts of maps ("GEN_PRO_K_BarrelStack_01A_010"). The loader takes an id when the object is the first one of exactly one
file; the sections of a map all begin with some tree or rock and are refused (`FUN_14079acec`; `FUN_140777ff4`, "is it an id", says yes to everything). That leaves 772 names, all tried
in the game (one was refused).

The parts of the maps are in the files of their sections (`WorldDivisionContextContent`, `WorldDivisionContextSubContent`, `WorldDivisionContextLocationContent`,
`WorldUnitContentEntityList`; 87 to 4500 objects each). Those can be loaded by their first object, and out of them only the wanted entity and what it links to is kept
(`dl_load_prop`): 2600 names more, many with their own collision shape. Twelve of all kinds tried: all came, 1 to 1.6 s; the one out of a file of 3100 objects took 5 s and the picture stood
still for 1.2 s. `research/generators/prop_table.py` makes the list (for each name the smallest section that has it).

## Why the fighters walked through them
There are two Havok (hknp) worlds. The entity's own body (RigidBodyComponent, vtable 33639c0; RigidBody at +0x170, body id +0x74, world +0x78 of that) goes into the one for cloth, ragdolls and
debris. The fight has its own: `*(*(sim))+0x18`, with sim = `+0x160` of a fighter's character physics (GameplaySimulationCharacterPhysicsComponent).
- The map's walls and floors come into it at the match start: `FUN_140c1d5fc` calls `FUN_140be2404(proxy, sim)` for each. proxy = { like, ?, body id at +0x10 }, like: +0x40 position, +0x50
  rotation (quaternion), +0xC0 the component. `FUN_140be2508(proxy, sim)` takes it out. Both lock the physics (DAT_14463b718).
- A step of the fight runs on several threads at once (once for each fighter): one of them has to claim the work, or a body goes in twice (seen) and out twice (crash at 2461bf8).
- The ground check, `FUN_140c005b4(physics, ..)`, casts a ray down with `FUN_140bf3a38(sim, from, to, filter, all, hits)`; a hit has 0x40 bytes: place, +0x10 normal, +0x20 component. It
  remembers its last 8 rays (+0xD10, 0x60 bytes each) with a pointer to the component: after a change they have to be emptied (+0x20 = 0, and bit 4 of +0x170 = cast now), and an object
  that had a body must not be deleted during the match.
- Tests that repeat a place get the remembered answer. That looked like "no collision" for an hour.

## A box for everything
Only four of the 772 have a collision shape (CliffRock_02A, NoisyBoulderMedium_01A, two stone stairs; and the invisible ground of the menus). `FUN_1406bc450(half size, middle, 0)` makes a box,
`FUN_1406bc20c` a cylinder (the game uses them for moving things, GameplaySimulationKeyframedPhysicsComponent). The size: Mesh +0xB8 (min, max). A body needs a component: that of one
hidden copy of the invisible ground, whose RigidBody +0x80 (a ready shape, used first by `FUN_140e97b10`) is set for the moment of the call.
Measured: a hero stands on a barrel 1.35 m high at +1.35, on a crate at +1.0; 36 objects added, moved and removed while 7 fighters fought.

## Walking into an object
Standing on an object was tested, walking into one was not, and every fighter went straight through (found by a player). Three things:
- The collision filter: all 661 solid parts of a map have 1 (RigidBody +0x60, three invisible cliffs 4), the hidden object's is fffc0001. Set for the moment of the call.
- A fighter remembers his last 8 checks of a step too (+0xA10, 0x60 bytes each), like the ground checks.
- The main thing: a fighter on the ground makes no such check. FUN_140c01c38 (slot 105 of the character physics, each step) calls FUN_140c0037c only in the air (+0x1014 clear or no ground).
  Walls stop him by lines that were made when the map was built: `GameplaySimulationGuidanceLine`, type Wall (10), in `GameplaySimulationGuidanceWorldUnitData`. So `hook_Step` makes the check near
  objects itself with the game's own function (FUN_140bf3bcc) and takes the part of the speed away that goes into the object.
- The shape for that check begins about half a metre above the ground, so he steps over low things as on the map. An extra lift of 0.4 m let him walk through a fence 0.87 m high.
- At a real wall he turns along it and keeps more speed than the angle alone would leave (measured: 62 % at 65 degrees, 79 % at 30). `hook_Step` does the same: all contacts of the step are
  collected, `step_along` takes the nearest direction that goes into none of them. Cutting the speed once for each contact threw him back and forth at the corner of a crate.
  The game's shape of a fence has posts and boards that stick out, and he was caught between two of them: then the way goes along the side of the box around that shape (`step_side`), round the post.
Measured: barrels, a crate, a fence, spikes and a pillar stop a hero who walks into them; the origin of some models is at one end (Fence4m). `fh_prop probe side` / `probe step` show it, `tests/live/live_props_walk.py` checks it.

## LAN (src/features/proplan.c)
The solid part changes in the same step of the fight on every PC, once all have the object loaded. `tests/unit/test_proplan.c` plays that with three PCs, lost messages and random changes, and
found two mistakes that would have been rare in a match: a change that has its step already must be made even if the next one is known, and a PC that is a few steps behind the host has to make the
one before first. `fh_prop lan 1` goes the same way alone.

A new round keeps the objects and their bodies.

## The size of the solid part
- `research/generators/prop_shapes.py`: 1751 of the 2833 names in the maps have a copy with a shape of its own; prop_table.py takes such a copy (section up to 1500 objects): 89 entries changed.
- Resized: the body gets the same shape inside a compound shape, whose parts have a scale of their own. That is how the game makes its ListShape (`FUN_1406cd8c4`): a part is an hknpShapeInstance (0x80 bytes: matrix,
  +0x40 scale, +0x50 shape, +0x58 number; `FUN_141fef1b4` sets the shape, `FUN_141fef1f4` the matrix, `FUN_141fef2a0(part, scale, mode)` the scale), `FUN_141fef43c` the info, `FUN_141ff08c0` the compound (0xE0 bytes of
  the thread's physics memory: TLS value number `DAT_1446e98a0`, +0x58, slot 1); `FUN_141fcd400` / `FUN_141fcd45c` count its holders. Rays and the fighters' casts go by it at 0.5, 1.37, 1.4, 1.6 and 2 times the size.
- Any kind of ObjectShape (MeshShape, BoxShape, ListShape ..): slot 14 = the hknp shape, slot 16 (matrix, min, max) = its box.
- Objects without a RigidBodyComponent have nothing but their Visual (53 of 140 looked at): the maps have the collision of those places in other entities.
- The model of a Visual can be a `LODSelector` (+0x48 the handle of the nearest Mesh) instead of a Mesh: those got no box at all (CathedralSideFence).
- `fh_prop probe grid <gap>` measures it from above. Bots with solid fences on three sides of the hero come in through the open one (4 waves, everybody within 1 to 6 m after 40 s).

- Bigger or smaller: not in the matrix. An entity has a size of its own (+0x114 ScaleVector), `FUN_1410661e0(entity, x y z)` sets it, with the scene's node and the BoundingVolume (+0x148).
  The picture is made from a record per frame (scene node: +0x70 the size, +0x7C flags), and the game writes the size into it only when it changes. An object that is moved in every frame (in the hand in the map editor) got
  records without its size and flickered between big and small: `prop_box_put` writes the size with every move.
- The solid boxes belong to one hidden object, so whose box a line hit is found by its place. While an object is moved its boxes stay where they were until it rests for 0.3 s: compared with the place the object has now, the
  editor took the old box of the object in the hand for a part of the map, put the object onto it, and it jumped to and fro between two places. `prop.put` is where the boxes really are.
  With the size in the matrix the object looked right, but its bounds stayed small, and it was gone when those left the picture (found by a player, 12-25).
  That was not all: entity slot 24 `(entity, 0)`, used for a day, makes the box from the models that are there at that moment, and a model that is only a LODSelector or still loading gives none: the box
  became a point at the object's foot, and the object was gone whenever its foot was out of the picture, also at size 1 (the arena's throne). Since 12-26 `prop_box_put` writes the box itself, from the measured model
  and the size: Entity +0x148 (min, max; +0x160 its kind, 0 = a box), and the scene's record of it (`FUN_14033ffec(entity)`: +0x40 / +0x50 the box in the world, `FUN_1406b9a40` works it out, +0x7C bit 0 = changed).
  An object that isn't in the scene yet gets it as soon as it is. Test: tests/live/live_props_sides.py (7 kinds of objects, their foot out of the picture on every side, near and far, all sizes).
  And the third part of it (12-28): a box of kind 0 goes along the axes of the world, from the object's place. The game adds only the place to it (`FUN_1406b7fd0`: min + the matrix' translation, +0x20 of the BoundingVolume
  points to the matrix), not how the object is turned. We wrote the box of the model as it is, so everything that was turned and long, or had its middle beside its place, was gone in some directions (ladders, walls). Of 3400
  turned objects of a map 3233 have exactly the box around their turned model there (the rest a tighter one). `turn_box` makes it now. Test: tests/live/live_props_turned.py: 28 objects turned, tilted, of all sizes, 50 cameras in
  between, each picture made twice, the second time with boxes that are never out of the picture (`fh_prop whole 1`); `--old` shows that it finds the mistake (12 of 50). The tests before had only objects with heading 0.
- Kind 2 of a box (min, max, turned with the matrix) is what flags in the wind have in the files, bigger than their model: it is counted in (`prop.wide`).

## Tilted (12-28)
- Heading, then pitch round its own right side, then roll round its own front (`propturn.c`; tests/unit/test_propturn.c). The entity's matrix has the rows right, front, up, the physics body a quaternion made of the same angles with
  the same + and * on every PC.
- Everything else of an object (wall lines, the way along its side, the ground under it) goes by a box in axes that are only turned by the heading. For a tilted one that is the box around it as it leans (`prop_put.lo, hi, zz,
  box`); the walls are measured with rays in the fight's world anyway, so they come out right by themselves. Only whose box a ray hit is looked up in its own axes (`prop_put.raw`).
- Ladders stay upright: the way up is an ActorTrajectory with moves for an upright ladder. Test: tests/live/live_props_tilt.py.

## Ice that breaks (12-28)
- `GP_INT_C02_BreakableIce_Patch_..` (Ice Brawlers, world C02 = 1290382336: `fh_match Ice_Brawlers 1290382336`): an entity with an InteractiveObject (3413470), three Visuals (whole, cracked, the rest at the edge), a skeleton, a
  RigidBodyComponent. InteractiveObject: +0xCF0 Health (ObjectEnergy, +0x18 now, 100), +0xA48 its InteractiveObjectHealthStages (+0x54 / +0x58 from / to in percent: 100, 80-99, 60-79, 30-59, 1-29, 0; +0x68 the effects of the
  stage), +0x8E4 RespawnDelayMS 10000, +0x450 the modifier Modifier_DamageOverTime_IcePlatform.
- Measured: 3.5 every 0.42 s while somebody stands on it, 12 s in all; it doesn't heal; at 0 the solid part is out and who stands there falls into the water; whole again after 10 s.
- Effects of a stage: InteractiveObjectVisibilityEffect (341ddc8, +0x10 3 = hide, 4 = show, +0x18 the models) and InteractiveObjectFeedbackSystemEffect (341d3b0, +0x40 0 = at the object, 1 / 3 = at players): slot 13
  (effect, 0, entity) does it, also for a copy.
- A copy in a running match isn't a map object of the fight, so its health never changes. `propbreak.c` counts it: every PC for the looks, and the host says when it breaks and comes back, as a change of the solid part.

## The list (12-28)
- Until then only GEN / X00 _STR _PRO _ROC _VEG, ladders, spikes and fires. `prop_shapes.py` now notes for every placed entity of the maps what it is made of, and `prop_table.py` takes everything with a Visual: GP_INT things (ice,
  levers, gates, vases, traps), ground, water, stains, backdrops, lights (one of each kind: the maps have them for every faction and time of the day), fires and weather (GFX_). tests/live/live_props_all.py (loads, solid) and live_props_seen.py (is it drawn) put them into
  a match.
- 362 more files of map sections begin with an object of the marker 0e / 0f (0e: `<object id><0e><class><8 bytes><name>`, "A03_Official_MainSubContext_0x9c856d76"), which `index_objects.py` doesn't note: for it they began with some
  tree or rock, and the loader refused that id. (Asked for by the file's own key they are taken, and the game ends with an error.) `file_heads.py` notes the right one, and with it they load like the others: 9700 names more,
  14200 in all. Of the kinds of things on two maps the list had 44 % and 39 % before, now 98 % and 97 %.

## Objects to use: ballistas and levers (12-28)
- Not finished, off by default (`fh_prop usable 1`): icons of these objects were seen hanging in the air, cause not known. One that is removed stays in the match (below), it may be its icon.
- An InteractiveObject (3413470; Lever 34142c0, Trap 3414780, ProjectileLauncher 3416100) works when the match knows it. At its start `FUN_1419a8f58` goes through the manager's list (DAT_14436a4a0 +0xB0; a copy gets into it by itself,
  slot 67) and calls `FUN_14171ab58(director FUN_14171730c(), object)` for each (`FUN_14171abb0` is the one for capture points). That makes a SessionMapIngredient (config kind 3, tag d128bece, 0x39 bytes: +0x20 the object) and asks the
  session for an agent (`FUN_140b943b4` RequestAgentAdd). The agent gets a simulation proxy: +0x1D0 = 6afbca93, +0x668 the object, object +0xFE0 the proxy, +0x140 the agent's number.
- In a running match: the session refuses local agents outside of "RequestLocalAgents" (flag session +0x154F); the object goes through its number (`FUN_14192fa88` with HandleMgr_GetById, 76c654); and `FUN_140bed0c0` starts the proxy at
  once when the fight is running, before SessionMapIngredient slot 15 has put proxy and object together (crash 193f872). `proplive.c` does all three.
- Not taken out again: `FUN_140b95254` calls slot 16, which clears proxy +0x668, and the fight asks the proxy once more (crash 193d39f). One that is removed is put far off instead.
- Left out: objects that watch an area (InteractiveObjectTargetingSettings, +0xB18 and the list +0x8C0, +0x38 the GameplaySimulationZone: +0x70 0 ball / 1 box / 2 cylinder, +0x10 its size, +0x30 its matrix). Who stands in it is
  kept in the state of the MapIngredientManager (director +0xB08), laid out once by `FUN_14196ced4` at the start, which gives each object its places (+0x1098, count +0x10A0). A later one has none: index -1, `FUN_140bfd33c` answers 0,
  and it is read (`FUN_1419b43c4`) and written (message of `FUN_14193e784`, 19ca0ca) without a look. Geysers, explosive traps, spike walls, fires, paper walls, the spike door.
- A slot (+0x438, matrix +0x10) says where one stands; the game reads the entity's place each time, so a moved one is used where it is.
- Lever: +0x10F8 the traps it sets off (handles), a trap waits for one when +0x10F4 = 1. Its move is in proxy +0x750 / +0x780 (`FUN_140bfd388`, index +0x24, clip +0x374: 4 = being pulled, 5 = down). The button has to be held.
- The controller's button for it is B (0x2000), and he has to face it. Test: tests/live/live_props_use.py.

## The crash with the first object (12-28)
- "Cannot start game. It seems some files are broken [05020000]" is not about the files: after a crash the game starts itself again with `/showerror:5` to say so (`FUN_141fbc17c`, `FUN_140304ab8`). That second start overwrote
  fh_console.log with the reason in it; it writes fh_console_error.log now.
- The reason: `NumberOf` and `ObjectOf` (propsum.c) are hooked with the first object of a session, while the loader's thread runs. The hook was in before `orig_ObjectOf` was set, and the loader called address 0
  (76b395 called from 78418c). `install_detour_to` sets the way to the original first; every hook uses it.

## The end of a match
Two crashes, both only with objects still in the match when it ended (seen after the first version, 2ae3772):
- One second after the world was gone: called from 7698e7 b275a5 (WelderGroup's release) 76bc9e. A part of a map section was kept with everything it links to, so also other entities of that
  section with their skeletons and lights (327 objects for a stone head). Now an object's walk follows only what it is made of: its own components, models, materials, textures, shapes,
  effects (`dla_foreign`). These are held even if they were loaded before: without that, a collision shape was gone in the second match (e9a2c5, in a ray of the ground check).
- In the second match, a call through freed memory (875f12, called from Havok's step): the physics world of the fight is not made anew for a match, its body numbers go on (271 at the end of the
  first, 272 in the second). At the end the game takes its own bodies out with `FUN_140c1d6c8(sim)` (world at +0x1E0). Ours go out right before it (`hook_AllOut`).

- A match of the CREATE MATCH page that is left by the menu ends with the flow messages QuitToMainMenu and ExitSession, **EngineStopped does not come**. The objects were still known in the next
  match and the first step of a fighter there called through their freed bodies (be2434). Now `hook_AllOut` marks them as over, and what was loaded for the match is let go 4 s after the next
  EnterSession (`tests/live/live_props_quit.py`).

Checked: matches one after the other with six objects of all kinds each. Also left in the middle, twice, the way the pause menu does it (`FUN_141c54bdc`): an event UIMenuQuitGameEvent from
`FUN_141360da4()`, sent with `FUN_1410b2e7c(event, *(DAT_14436a488) + 8, 0)`, then the flow message 46da0f0.

## Walls, ledges and ladders of the map: guidance lines
The bodies above stop the fighter's own movement. What stops a thrown or knocked back one, lets him hit a wall, fall from a ledge or climb is not a body but a line of the map,
`GameplaySimulationGuidanceLine` (0x58 bytes) in a `GameplaySimulationGuidanceWorldUnitData`:

| offset | |
|---|---|
| +0x00, +0x04 | its two points, places in the unit's list |
| +0x08, +0x0C | the lines before and after it, places in the list (`DAT_143f61908` = none) |
| +0x10 | the kind: 1 MaxStep, 2 BasicDrop, 3 LowDrop, 4 MediumDrop, 5 HighDrop, 6 AutoFall, 7 DeathFromAbove, 8 UpperLadder, 9 LowerLadder, 10 Wall, 11 CertainDeath |
| +0x18 | the entity it belongs to (dynamic ones: ladders, gates) |
| +0x20 | the unit data: +0x50 the points (12 bytes each) of fixed lines, +0x68 those of dynamic ones, in the entity's axes |
| +0x40, +0x41 | on; dynamic |
| +0x48, +0x50 | the lines before and after it, pointers |

- `FUN_140bddd5c(line, a, b)` gives the two points, `FUN_140bde2c8(line, n)` the normal: cross(a - b, up). For a wall it points into the wall, one walks on the other side.
- `FUN_140be01c8(unit, matrix, min, max, out)` = the fixed lines in a box (a tree at +0xB0). Over all loaded units: `FUN_140e988e0(matrix, min, max, out, only the ones that are on)`, called for
  a fighter's movement (c1fda0, with a cache), effects and teleport feats. The bots' own: `FUN_141a7a0c0`.
- `FUN_140be8ea8` moves a fighter along the lines (up to 64 at +0x50 of its state): 0.41 m from a wall, 0.2 m from an edge.
- `FUN_14153d1d8`: a ladder he can climb = a line of kind 8 or 9 whose entity has a `GameplaySimulationLadderComponent` and an `ActorTrajectory` with at least 4 points.

What is made of it (`hook_Lines`, `prop_lines`, `prop_ladder_lines`): the answer of `FUN_140e988e0` gets lines of our own as well.
- Four of kind 10 (Wall) round every solid object, at the size of its shape. Joined at the corners (+0x48, +0x50), like the maps' own:
  he slides round them, and stops where he walks straight at a corner, as on the map. Their +0x20 is a unit data of our own with nothing
  but the list of points, in world coordinates (+0x41 = 0). Measured: a bot thrown forward gets 3.8 m far, with a rack of spikes 3.4 m ahead 2.2 m.
- Where an object is a wall is measured (`src/features/walls.c`, 12-25 afternoon; before that the name decided, and a closed door was no wall because it was called Door): rays of the fight's own world
  (`FUN_140bf3a38`) go into the shape from its four sides, at five heights above the ground under it. Closed all round: the four lines of its box. Else lines only where the rays are stopped, none in openings
  from 0.8 m on and none where each higher ray gets farther in (stairs, ramps). Once for each kind of object and height of the ground, 0.1 to 14 ms. 140 objects looked at: every door closed, the frames and
  gateways open in the middle.
- The movement along the lines is flat (`FUN_140be8ea8` looks at x and y only), height comes from the search box (1 m up and down from his feet). An object's origin can be in its middle (the arena door:
  1.5 m above its foot), so `hook_Lines` compares his feet with the object's lower and upper end instead of the line's height.
- The maps themselves: a gate fence at the arena's edge has a line along its face, 0.33 m from its middle (`fh_prop probe walls <text>` lists them); things outside the way one can go have none.
- They also lead him round the object when he walks into it, smoothly, like the map's walls. `hook_Step` (above) leaves such an object alone: with both, he jittered between two directions along
  a crate at 30 degrees. It is still what stops him at objects without lines.
- A fighter's physics keeps the lines of his last 8 boxes (+0x240, 0x80 bytes each, stamp at +0x60) and finds them by the box's exact place (`FUN_140be57b8`), without an end: teleported back to
  the same spot he met the lines of an object that had been taken away. `hook_LineCache` empties it for everybody after each change.
- Ladders: `GP_INT_N_Ladder03m` ... `Ladder12m` are entities of their own in many maps, with both components. Placed as they are they could only be seen. With a line of kind 9 at the first point of
  the trajectory and one of kind 8 at the fourth (virtual slot 67 gives the points), both owned by the ladder, the hero climbs it with the game's own moves: LadderEnterBottom,
  LadderEnterBottomCommit, LadderClimb, LadderExitTop. Taken out of the world while somebody is on it: crash at 15bc152 (his state +0x548 is the trajectory). So it stays until he is off, and
  like everything with a solid part it is only put away far below.
- Spikes: the maps' deadly ones are entities `GP_INT_<K|S|V>_SpikeBarricade_2m`, `GP_INT_<K|S>_SpikeWall_2m`, `GP_INT_V_Saga_SpikeBarricade_..` (the engine's own words: InteractiveObjectType_SpikeWall,
  ActorThrowResult_IntoSpikes), with their own look. Counted over the 124 map sections that have one: `GEN_PRO_V_Spikes_..` stands near one in 2 to 5 of 100 cases, so it is decoration;
  `GEN_PRO_N_WeaponSpikesSupport..` in 25 to 40, it is the wooden stand of a trap whose stakes are objects of their own. An entity's place in a file: 14 bytes after its name, a 4x4 matrix, the
  place in its last row.
- The death on them: the trap (an InteractiveObject) has an InteractiveObjectEnergyStateEffect (kill, death status 2) with the ActorGraphOverrideContext IO_Death_Spike_Override (d2e31d3c), and that the graph
  Spike_Death with "Dead Static Spike Front / Right / Back / Left": he stays stuck in them. Slot 20 of the effect (`FUN_1419c23bc`) makes the damage: `FUN_14158fc30` empty, +0x98 from whom, +0xA8 the context,
  +0xC4 the status, +0xF8 to whom, `FUN_1417ec20c(it, 10000, 0)`, sent with `FUN_141590378`. The match event "kill" (`FUN_1412f2a98` type 11) makes the same without a context, on every PC in the same
  step: `hook_MatchEvent` adds it when the event's value is 7. The context's moves are fetched with `FUN_14120cd2c`, given back with `FUN_14120cde8` before the match's data goes.
  It has to come while he is thrown: teleported right before, he fell over like anybody (Death_No_Reaction_Standing). So nothing may stop him before the points: no Wall lines round a trap, and only its
  core is solid (0.6 m behind the points). The event takes 0.1 s: it is sent for the place where he will be then.
- Fire: the maps' are entities `GP_INT_FireDamageVolume_..` with their own flames and area (InteractiveObjectType_FireDamageVolume). Their targeting settings have two EnterEffects: an
  InteractiveObjectModifierEffect with Modifier_Generic_FireDamageOverTime (4d33ce40: 4 times 6 health, every 2 s for 8 s, the flames on him; given again meanwhile it starts anew) and an InteractiveObjectAtorSlaveClipEffect with the move
  HitReaction_Fire_Custom (d37f4d98, of the context IO_Trap_Fire 238dbc63e). `fire_event` sends the same two messages (`FUN_14155b99c`, 0xaf2 bytes; `FUN_141524af4`, 0x18 bytes), in the match event
  "kill" with the value 8, 9 for the modifier alone. The sender has to be a fighter or an object of the fight: from the match manager both were dropped (`FUN_1414d3974`).

- The map's own objects, for the name in `trace` (12-25 afternoon): the fight's bodies don't tell it, many walls have none and much belongs to "WorldDivision Terrain". Every object is an `Entity` (vtable
  337ad90) with its name at +8 (GEN_PRO_S_LanternStone_01B_005), matrix +0x20, size +0x114, world +0xD0. `parts_step` reads them out of the handle manager once a match (3000 to 3500 on a map), `part_on`
  takes the smallest box round the place that the line hits. Boxes, not the models themselves: beside a thin or crooked thing it can name what is behind it.

## Not solved
- Bots plan their way on the navigation mesh, which doesn't know the objects. (An earlier check with a fence around the hero said nothing: fighters could walk through it then.) An event for a changed mesh exists (`DynamicNavMeshEvent`, PhysicComponent +0x78 NavMeshDynamicCutType), but nothing in the
  game's code was found that sends it.
- Two real PCs since the fix below: only two games on one PC so far.

## What a LAN match with two real PCs showed (2026-12-26)
- An object that was moved while its first change was still being agreed on never got solid and never reached its last place on the other PC: the change waited for the object to rest, and the rest was only looked at when no change
  was waiting. Now a newer place takes the place of a change whose step isn't set yet.
- The message of a change carries the place as it was when the change was made (`prop.said`), not the place at the moment of sending: otherwise the solid part could be made in different places.
- An object in somebody's hand (`prop_draft`) is only on his PC and not solid; the others get it when it is put down.
- What everybody may do (`rule`, rules.c) changed when the message came, up to a second later on the other PC. The simulation then ran with other rules on each side, and the match ended after "Recovering game state". Every change
  has a step of the fight from which it counts now, 0.7 s ahead (`tests/unit/test_rules_lan.c`).
- The game compares both PCs once a second, bit for bit: `game_internal.log` names the second ("Snapshot mismatch @ 196000 ms"), then it goes back and tries again, and ends the session when that fails. The first LAN test had three: a
  hero fell from the top of a placed ladder, and twice one ran into a tree with measured walls. What can differ between two PCs in here, and what was done:
  - `sinf`, `cosf`, `hypotf` are Windows' own (ucrtbase.dll): the last digit can depend on its version and the processor. `turn_of` uses only + and *, `far_of` the exact square root.
  - The simulation read an object's place, size and boxes from values that the main thread changes earlier (moved, taken away, in the hand). Everything it asks for is in `prop.put` now, which changes in the object's step.
  - The editor's ray (`trace`), asked on one PC only, went into the fighter's own list of hits (physics component +0x7B0). The list is given back as it was.
  - Measured walls were kept from match to match; measured at another angle one can come out 1/16 m away. Now each match measures anew, and both PCs see the same objects in the same order.
  - To check: the log has a sum of each object's place and lines (the same on both PCs?), and `fh_steps.txt` has the last steps of all fighters, bit for bit, when the game went back.
- That was not the cause (or not all of it): the next tests broke with every place, speed and object sum the same to the last bit (`fh_steps.txt` of both PCs). What did differ was found with two games on one PC (below).

## The cause: the number of an object in the snapshot (2026-12-26)
Once a second the simulation writes itself into a snapshot, a stream of about 75 KB (`DAT_1446324b0` +0xE0 the list; a snapshot: +0 time, +4 and +8 the sums of its two parts, +0xA8 the bytes, +0xB0 how many). The sums go to the other PC.
In a match that ended, the two streams differed in 2 bytes of 74992: twice the same digit, once for each fighter, in the number of the object he stood on (the bytes 38 D4 00 78 against 35 D4 00 78).

- Objects of the map have numbers from the game's files. A copy made during the match gets the next free one (`FUN_14076b168(registry, object)`), and that is another one on every PC, by all that happened there before.
- `src/features/propsum.c` gives the functions that write such states a number made from the object's place in the list, which is the same everywhere: 48 functions, among them `FUN_140bff59c` (physics state, +0x65 what he stands on, +0x75
  the material), `FUN_140be7c84` (the lines he goes along) and `FUN_1414f00c4` (what he can use, a ladder). The same functions read a snapshot when the game goes back, so `FUN_14076b1bc` (number to object) knows these numbers too.
- A first try changed the 47 functions next to them (`FUN_140bff95c` ...). They make the sums in the game's written report of a difference, not the comparison: no effect.
- The report: `fh_lan report 1`, then `fh_snap_<time>.bin` (the stream) and `.xml` (the game's own list with names) of every second that differed, on each PC. Comparing the two streams byte for byte is the quickest way to a cause.
- The counter-test, `fh_prop numbers 0` on both: the match ends within seconds.
- Cost: 40 to 70 ns a call, 3 ms of every second with 48 fighters, the fps the same (`fh_prop sums`).

## Solid things live on into the next match (2026-12-27)
The simulation's physics object keeps a list of everything solid on the map (+0x168, count +0x170: GameplaySimulatorCollidableEntry). An entity with a collision shape gets in when it comes into the world (`FUN_140c1e7ac`, `FUN_140c21f68`)
and out when it leaves it (`FUN_140c1e828`, `FUN_140c2203c`); at the start of a match all of the list go into the fight's world (`FUN_140c1d5fc`), at its end they come out of that (`FUN_140c1d6c8`) but stay in the list. The object itself is the
same for the whole session of the game.

So a copy that is put into the world during a match isn't solid in that match, but in the next one, unseen, where it was made, if nobody took it out of the world (`FUN_14062867c`). That happened with the disguises of prop hunt: two heroes were
pushed away with 11 m/s in the first step of the next match, on the PC that had joined. `copy_out` (props.c) takes every copy out when the match ends. The log says "the fight begins with 501 solid things of the map": the same number on all PCs.

## The fight goes back a few steps (2026-12-27)
When the other player's input comes, the game goes back to its step and does the ones since then once more. On the PC that joined that happens several times a second, 1 to 5 steps (0.03 to 0.17 s) each time; on the host rarely.
Everything in the snapshot is put back for it. Our objects are not in the snapshot: one that was taken out in step 110066 was also missing when step 110016 was done again, so a fighter who stood against it walked on there, and on the
other PC only 0.1 s later. "Snapshot mismatch" at the next full second. Six objects taken away at once among two walking fighters: 4 of 5 times; the same walk without objects: never in 10.

`propback.c`: each change of the solid parts is noted with what was there before (bodies, place, wall lines). A step before it undoes it, and it comes again in its own step. The next change of the same object waits 0.4 s. `tests/unit/test_propback.c` compares a fight that goes back all the time with one that never does. The map's boosts that a mod moves are done the same way (boosts.c).
That alone was not enough. The game also does the same step again, and the change was made in the middle of it (in the modifiers' update of the first fighter), after the fighters had decided where to go: the second time they decided without the
object. So all these changes are made in `FUN_140beda60(simulation, time)`, where the simulation's one thread sets its time (`DAT_144631d70`) before each piece of work (`hook_SimTime`). -1 is set between the pieces.

In general: whatever changes the fight from outside its snapshot has to depend on the number of the step alone, never on "it was already done".
What can't be worked out from the time (since when a feat's button is pressed, whether its move has begun, when a jump ended) is kept for each time and put back before a piece of time is calculated:
`FUN_140bee234(simulation, from, to, done, ..)`, several times a second; the work at each time in it begins with `FUN_140bedc0c(simulation, time)`. A time that comes in a later piece again is done completely again (`keep.c`;
`fh_lan runs` writes the order down). To see such faults with two games on one PC the network has to be slow: `fh_lan lag 70 40`. Found with two PCs: prop hunt's seeker on the joined PC sprinted and used Fury or the
bomb; the bomb came on one PC only.

## Two games on one PC (2026-12-26)
`tests/live/fhtwo.py`: a second game folder (hard links to the big files; `patchsrc` has to be there, or joining ends with "Patch validation error"), the environment variable `FHU_LINK=own:peer`, and:
- The game looks for its mutex and says "Game already running" (`FUN_1403029bc`); the DLL lets it take the next number when `FHU_LINK` is set.
- Ports: 3074 and 3075 for the match, 6200 shared, 6300 (the search) only once: the second one searches from 6301.
- `fh_lan join | team`, `fh_storycoop 1` + `fh_match` for the host, `fh_pad` for walking and fighting: `fh_input` works inside the fight of its own PC only, so in a LAN match it makes a difference by itself.
