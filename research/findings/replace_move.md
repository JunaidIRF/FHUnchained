# Whole-move copies (2026-12-16): the fighter runs another hero's own move object

The reason: Highlander's right heavy <- Lawbringer's running attack (Attack_Sprint_Strike_Close, hit =
Sprint_Att_PushBack_Hit) only copied damage, timing and the animation: "still like a simple attack". Right: an "anim"
copy keeps the hero's own move node; its movement phases (+0x380), hit events (+0x2D8), ability (+0x410), defense phases,
windows and recoveries stay. Copying those field by field can't work (owned objects bound to their node).

## How the game picks a move (decompile, build 70737)
- A parse walks links and builds a path (list of { node, link, time }, 0x20 each, count +8) in a result object.
  FUN_141202ab0 (link slot 13 "try"): target = FUN_141202dc8(link, ctx); conditions (slot 21/22); push { target, link };
  target->slot 34 (visit); pop if refused.
- FUN_141202dc8: the node a link goes to (TargetType +0x40: 0 = +0x50 node, 1 = the owner's graph, 2 = the fighter's root
  set). Callers: the try, FUN_1412063d4 (a clip's links), DecisionGraphEntry slot 34, FUN_14120a9bc (graph), the bots.
- DecisionRootLinkNode ("Link To ..."): slot 34 FUN_14120b4b0 goes to a graph (by handle, or by GraphType in the
  fighter's own root set) -> graph slot 71 FUN_14120a948(graph, target node): if the target belongs to the graph it is
  visited directly. The path then holds only the link node.
- The result is read from the path: FUN_1412087a4 takes the last entry whose node->slot 22 (+0xB0) is of kind 5 (a clip).
  Slot 22 of a clip = itself; of a DecisionRootLinkNode = FUN_14120b43c = its target node.
- FUN_1412062d8 (clip slot 34): slot 33 = may this clip type play now (Type/SubType), then its links.
- A current move outside the fighter's root set is fine: FUN_14142d1f4 looks its graph up (FUN_140d0d710), and when it
  is not there, by graph type (FUN_140d0d76c).
=> answering src for dst once in FUN_141202dc8, FUN_14120b43c and FUN_14120a948 replaces the move everywhere.

## Built: src/moves/movereplace.c ("replace <dst> <src>", fh_move replace, LAN FHU1|MOVEREPL, mod API 6 move_replace)
OfflineTool: Copy from another hero > What to copy > The whole move (default); in game: Moves > attack > Whole move.
Offline tests: tests/unit/test_moves_link.c test_replace, tests/unit/test_tool_replace.ps1. Live 2026-12-16: tests/live/live_replace.py ALL PASS (Highlander right heavy <- Lawbringer sprint attack: strike, shove, wall hit, back to own stance).
Known: combos after it go on with the other hero's chains (his links). The version of an attack without lock-on (_OOL) is
another move: replace it too if wanted.
