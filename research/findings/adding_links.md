# Adding links to a move: what the code says, and the design (2026-12-10, decompile of build 70737)

## How links are evaluated
- A move node's links: +0x60 pointer to an array of DecisionClipBranching* (owned objects), +0x68 u32 = count in
  the low 14 bits, flags above. Loops test `+0x68 & 0xfffc000`: non-zero = +0x60 is a heap pointer (move nodes:
  0xC000 set; kick d38dc14f had 0x7000c003). A replacement array must keep those bits and change only the count.
- Every loop does, per entry: branch->vf7 (+0x38) class descriptor, version check (+0x9c/+0x9e against the build's
  range) -> then DecisionClipBranching_vf22 (vtable +0xB0) = "can this link be taken now":
    timing (+0x80) present -> FUN_141216980(timing, ctx) must be true;
    then condition (+0x38): none, or flag +0x78 set, or FUN_1412012f4(condition, ctx) true.
- FUN_141216980 (DecisionBranchingTiming window check), timing type +0x8:
    1 = at the end of the clip: ctx->vf(+0x98)(owner node);
    2 = window: frame = FUN_1412066a4(ctx, owner node at timing +0x18); open if +0xC <= frame <= +0x10
        (with +0x28/+0x20 variants for a one-frame / duration mode).
  => the timing's owner (+0x18) must be the node that plays (ours).
- Load fix-ups: DecisionClipBranching_vf14 sets +0x88 = owner node and calls the timing's fix-up (vtable +0x60 =
  DecisionTiming_vf12): timing +0x18 = owner, type 1 -> +0xC = +0x10 = node length (+0x2F0), type 2 clamps to it.
  A clone made at runtime must have these already set (copy + set owner fields), the fix-up is not re-run.
- DecisionClipBranching_vf21 computes the link's next possible time (uses vf22 too).
- Example loop: FUN_14161985c (current node = ctx +0x108; checks vf22, then the branch's BranchingEvents +0x20).
  Other loops calling vf22 over +0x60: FUN_140feeb30, FUN_140ba844c, FUN_1418b79ac (to read for caching).

## Design: "link <move> <template move> <k>"
1. Template = link k of another move (same hero), e.g. Warden's top heavy feint link, for a light attack feint.
2. Clone: new 0x98 block = copy of the template DecisionClipBranching (same vtable, condition +0x38 shared,
   BranchingEvents +0x20 shared, EarlyOutBits +0x60 shared: read-only pointers, never freed by us); new 0x30 timing
   = copy of the template's DecisionBranchingTiming with +0x18 = our node, +0xC/+0x10 = our window (frames);
   clone +0x80 = our timing, +0x58 and +0x88 = our node; target (+0x48 handle, +0x50 node) = the template's
   (the handle count +0x8 taken once, given back at restore).
3. New array = the node's pointers + the clone; write +0x60, then +0x68 = (old & ~0x3FFF) | (count + 1).
4. Restore (edit removed, node or template node dying: hook_MvDtor, like animation copies): +0x60/+0x68 back
   first, then free our array, clone and timing, release the handle reference.
Risks to check in a match: anything caching a node's branch count/array between frames (read FUN_140feeb30 and
FUN_140ba844c first); the shared sub-arrays when the template node is destroyed (restore on the template's dtor
too); the target being a node of another graph (fine for the same hero's graphs, untested across heroes).

## Live results 2026-12-10 19:40-20:15 (played in training, Warden vs Warden bot)
- WORKS: Warden top light (Attack_TL_Crushing_Counterstrike_Strike 456279cd, links: counter success [cond, early-out
  {0x20,0x80}], [1] time 12-18, [2] miss) + clone of the TH feint link (TH composite condition, window frames 1-9,
  appended as [3]): the top light can be feinted; recorded TL_Strike -> Attack_TH_Feint -> IdleCombat (x4).
- DOES NOT WORK on Warden left/right lights (Attack_LL/RL_Strike, links: [0] time 12-18 [early-out {0x30,0x80,0xa0}],
  [1] miss; no conditional link), tried: TH feint template; matching LH/RH feint templates; condition = only the
  input check (composite child ActorInputStateDecisionCondition); clone first in the array; clone with the TL
  counter link's early-out bits. Clip type/subtype are the same as TL (2/51); node early-out (+0x38) empty on all.
- Idle-state links are not evaluated continuously (forced clone on IdleCombat never taken).
- Every install/restore was exact; the game stayed stable through ~12 installs/restores in a live match.
- Feint condition = DecisionCompositeCondition { ActorInputStateDecisionCondition (input), ActorActionStateDecision
  Condition (ActorType, layer, ActorFightClipType, GraphType, subtype, ability category, lock target...) }.
## Open at that point (solved below)
- The input-link loop FUN_140feeb30 walks a per-fighter list of branch HANDLES (fighter object +0x1B0), not the
  node array. Find who fills it (when a move starts: which of the node's links get registered, e.g. only links
  whose condition/early-out mark them as input links, or links found via a per-graph table) and why TL's clone
  gets in. Then the DLL version (src/moves/movelink.c) can register its clone the same way.

## Built (2026-12-10/11): src/moves/movelink.c + OfflineTool
- 20:20 root cause of the left/right failure: the condition is bound to its owner node (cond +0x10 = node + 0x58);
  clones now get their own condition copies bound to the new move (see the file header).
- Lines `link <move> <template move> <k> [force|keep] [start end]` in the movesets files (and fh_move link).
  A line is identified by move + template + k: one move can have up to 8 added links, all installed together
  (one new array = old entries + the clones; any change = restore + install anew in the same pass). At most 256
  lines (LAN: parts of 24, sorted by the clients). Unit test on fake game objects: tests/unit/test_moves_link.c test_link_install.
- OfflineTool Moves: the Feint box adds the same-side heavy's feint to an attack without one; the Timings panel
  has "Add a link..." (copy any link of the hero's moves onto the selected move; window = the copied link's, or
  the whole move), editable Opens/Closes on added links (= the line's own window), Delete removes one.
- FUNCTIONAL CHECK 2026-12-11 with inputs pressed by the DLL (fh_input, tests/live/live_input.py): left light + feint with
  the left heavy's feint added -> Attack_LL_Strike -> Attack_LH_Feint; right light via the mod API -> Attack_RH_Feint.
- ORDER MATTERS (found 10:58): the feint happens at the END of its window (frame 12 of the light, not at the input);
  the light's own unconditioned link (12-18, the hit follow-up) starts on the same frame, and the game takes the
  first link that passes. Appended clones lost whenever the light hit (won only on a block). Since 11:10 the clones
  come FIRST in the new array (like the game's own heavies, whose feint is link 0). Own-link users read the game's
  old array instead: mvl_own_links (speed, Timings edits), mvl_orig (template k, feint lookup); fh_move links lists
  "[k]" own links then "[added k]".
- Speed and link window edits only see the game's own links (they read the game's own array; the clones come first in the live one since 12-11 11:10): fixed 12-11 after
  a review found that speed refused a move once a link was added or removed (undo failed). An added link's COPIED
  window follows the move's speed (x 100 / speed, like the game's own windows; a speed change reinstalls); a window
  typed in the line stays as typed (like the Timings panel's explicit edits).
- FLAKY IN SOME MATCHES (2026-12-11, tests/live/live_input.py in 14 fresh matches: bad in 3): for the whole match the
  left light ignores its added links, even a forced one, though the fighter plays exactly the patched node (array
  with the clone, polled CurrentClip = that node). The right light's added feint works in the same match. So some
  copy of a node's links is made outside the array; theory: when the move is first played (the test plays a plain
  left light before linking). Files-based links are installed when the move loads, before any play.
- ROOT CAUSE (2026-12-11 14:28, fh_move linkwatch = hooks on the branch vf13 "try", vf21 "next time", vf22 "check"):
  the per-frame link walk FUN_1412063d4 (caller of vf13 at rva 12064e9) reads, for link k of the playing node,
  node +0x78[k] = a 0x48-byte record of early-out bit masks (4 pairs of u64 + 1 u64; count in +0x80 low 14 bits;
  built at load from the links' early-out conditions). The link is tried only if the agent's state bits (agent
  +0x10/+0x18) meet each mask pair; when +0x80 count is 0 every link is tried. Clones appended to +0x60 had NO
  record: the walk read past the end of the +0x78 array, so the clone was skipped or not depending on that memory.
  Clones first gave every own link its neighbour's masks, which broke them all. Fix: grow +0x78/+0x80 with the
  links, the clone's record = its template link's record (mvl_install; restore links first, then masks).
