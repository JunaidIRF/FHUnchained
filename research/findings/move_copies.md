# A move of one's own from another hero's (2027-01-01)

Built: `src/moves/movecopy.c` (copies, chains, reactions, whole movesets), `movelink.c` ("add": a button), `movevoice.c`. Lines and ids: the head of movecopy.c.
Live tests: `tests/live/live_copy.py`, `live_chain.py`, `live_add.py`, `live_react.py`. Offline: `tests/unit/test_moves_link.c` (test_copies), `test_tool_movesmore.ps1`.

## How the game copies an object
- Every class has a clone function in vtable slot 4: (this, into or NULL, flags). NULL = it makes the new object itself. Owned objects (phases, events, links, conditions) are cloned
  too, references (handles) are taken over and counted.
- Around it: `FUN_1407834e0(0, 0)` and `FUN_140783588()` (one level of the thread's DuplicationManagerInfo). Every clone notes (old, new) and the places that point to
  something; the end puts the new object wherever the old one was meant (a link's owner, a handle to itself). Examples: `FUN_140707844`, `FUN_1408e1910`.
- A copied object has no id. `FUN_14076b5a4(id manager *DAT_1442bb870, object, id, 0, 0)` gives it one; without, the handle manager gives it the next free small number the first
  time somebody asks for its handle, another one on every PC.
- Slot 11 takes an object out of the id and handle managers, `FUN_1402fb3d8(object, line, file)` deletes it.
- A move node has to be set up after that: slot 13 (node, its graph, context). It binds links, timings, conditions and events to the node, and puts it at the end of the graph's list
  of nodes (+0x80) with its place in there as its number (+0x24). The context is only used as a stack of the objects it is in (+0x20). The masks of the links (+0x78) come from slot
  14, which needs the real context: taken from the original, they are the same.
- The damage is in the ability of the move (+0x410), not in the one inside its hit event. The only place that compares abilities is a condition with a certain ability in it
  (`FUN_141445bf8`, flag +0xB9), so a copy keeps the original's ability until a value of it is changed.

## Follow-ups
- What comes after a strike hangs on its recovery: strike -> "Link To X_Recoveries" (a graph: one move for each outcome, conditions on the result) -> links with the buttons. So a
  copy brings copies of its recoveries, and while the fighter is in the copy the graph's move is exchanged for them (`mvc_route`, asked in the two places where a link's target is
  read). Nothing is kept per fighter: the move he is in (state +0x568) says it, also when the fight goes back a few steps.
- Another hero's follow-ups can hang on a capability he sets himself (`ActorCapabilityCondition`): those don't come.

## Buttons
- `ActorInputStateDecisionCondition` (0xC8 bytes) has a field for every button, 0 = not asked. `FUN_1414190f4` reads them: +0x18 light (1 none, 2 left, 3 right, 4 top), +0x28 heavy, +0x3C
  zone, +0x40 guardbreak, +0x50 dodge, +0x58 sprint, +0x60 all-block, +0x7C emote, +0x8C feat, +0x94 feint (2). +0x0C = not. +0xC0.. = pressed just now (the game's chains don't ask
  for it: the input keeps a press for a moment).
- A link's timing +0x20 = 0: taken as soon as it may; else at the end of its window (feints). Links are tried in order, the first one that passes is taken.
- Standing still is a move too (IdleCombat): its links are tried in every step, before the attacks of the stance.
- `research/live_memory/linktree.py` prints a move's links with their conditions, `chaindump.py` what follows what (data/movechains.json).

## Hit in a move
- Each step asks first if something interrupts the move (`FUN_14142d1f4`): the root set's graph is walked, and the graph found wins if it comes before the current one in the set. Hit
  reactions are such graphs. Black Prior's flip (Melee_Counter_Success) is only in his set.

## LAN: the same on every PC, from the same step
- The loader sets a loaded move up again when more gets loaded in a match (`DecisionGraphNode_vf13` from the package's own walk). In a move without an end (`FUN_1412060bc`: standing,
  walking, holding) every link then loses its timing (+0x80), freed with the game's allocator. An added link has to have none there.
- A move is in the list of loaded moves before its links are bound (+0x58) and before the handles in them lead anywhere. A copy made then has no recoveries; the next PC, a little
  slower, makes them: "Snapshot mismatch" in the first counter. So a copy waits for all it goes to (`mvc_recoveries`, `g_mvc_wait`).
- Loading takes a different time on every PC. What needs another hero's moves begins at a time of the simulation that the host sets when all PCs have them
  (`src/moves/movegate.c`), and only if all of them made the same.
