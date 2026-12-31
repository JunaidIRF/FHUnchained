# Low fps in crowds with many fighters: where the time goes (2026-12-16)

fh_profile (src/features/profile.c), 32v32 bots, Hero Tactics, i5-9600T (6 cores), GTX 1660 Ti, 1280x720; logs/profile_*.txt, names by
research/ghidra/profile_names.py. Three facts:
- OUR CODE: on the stack in 2.5-3.6 % of the main thread's samples, 0.2-2.3 % of the others', and that includes the game
  functions our hooks wrap. Big-match voices off / on and move changes off / on: no consistent difference.
- No thread is at 100 %: the frame waits for single long jobs.
- Slow (24 fps) against fast (47 fps) in the same match: of +34.6 ms work per frame +17.9 ms is the cloth step (FUN_140e9e64c ->
  FUN_1420e6610 -> FUN_142761570, Havok cloth), nearly all of it ONE function: FUN_142bf0e60, 2.6 -> 13.4 ms, on one thread.
  +5.3 ms is sound mixing (FUN_140dd9bc4; other threads), the rest is spread out.
FUN_142bf0e60 answers "is a piece of this group tied to another group" by walking the whole table of pieces for every piece,
and FUN_142bf0990 starts again after every merge.

FIX (src/features/clothfix.c): the table indexed once per FUN_142bf0990 in the walk's order; same answers. tests/unit/test_clothfix.c runs the
game's own machine code (exe copy) and ours on 3000 random sets: 74271 merges and 1.32 million answers identical; 500 pieces: 134 ms
-> 1.2 ms. Live test (check mode + fps off / on in turns): tests/live/live_clothfix.py.

LIVE 2026-12-16 16:29 (32v32 bots, Hero Tactics, one match): check mode 4521234 answers, 0 different from the game's. Off / on in
turns, 8 x 12 s each: median 21.9 -> 46.5 fps, faster in 8 of 8 turns (off 15.7-31.6, on 45.1-49.2). The grouping step 11-38 ms a
frame -> 0.7-1.0 ms. Switch: offline.ini [performance] fast_cloth=1, off by default.

DOMINION 32v32 (one match each, the first 80 s of fighting, fps per 10 s): off 42 50 22 16 15 17 18 31, on 44 54 43 28 26 35 40 45.
