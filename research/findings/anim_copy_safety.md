# Animation copies at match end, from the decompile (2026-12-10)

Handles (handle manager DAT_143E85C60) have TWO counts:
- +0x8: handle references. A move node's +0x318 (its WelderGroup) holds one; the node's base destructor releases it.
  fh_move anim takes one more on the source's handle (InterlockedIncrement +0x8) and gives it back on restore.
- +0xC low 24 bits (packed with flags; bit 24 = unload queued, bit 26 = invalid, bit 27 = ?): object references.
  FUN_14076c7dc(mgr, id, ...) = get the handle of an id and take an object reference (+0xC += 1).
  FUN_14076c95c(mgr, h) = drop to zero: if the handle still has an object, set bit 24 and queue it on the
  manager's list (+0x88) -> the object is unloaded later (FUN_14076bdac); otherwise FUN_14076c8bc frees it.
  HandleMgr_Free FUN_14076c870 = release of +0x8 (frees when +0x8 and the packed count are both 0).

So the object's lifetime follows +0xC; +0x8 only keeps the handle struct. At match end the source hero's groups
lose their object references -> unloaded -> the handle's object becomes 0, the handle itself stays valid (our +0x8).
A destination move still pointing at it is in exactly the state the source move is in; the next pass (<= 2 s)
finds the source handle without an object (mva_handle_ok) and restores the destination's own handle.
Node destructors (either side) restore first (hook_MvDtor). => No unbalanced counts and no use of a freed handle.
Remaining risk: something animating the destination move in the 2 s after unload (no fighters in the menu).
Confirmed in play later (leaving training with a copy installed).
