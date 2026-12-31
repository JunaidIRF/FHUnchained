# Each move's animation group (WelderGroup) from the data files: partial (2026-12-10)

research/game_files/animgroup_scan.py -> movescan_v2/animgroups.json (7 min):
- 7874 WelderGroup objects in gamedatapc_* / gameobjectpc_* (names like Kick_Special_0x1b118ae0,
  FEAT00032_POP_AOEFreeze_0x1b18467b: the group name ends with its id).
- Move node copies referencing a known group: 22422 of 108168; per node almost always exactly one (20291 one, 2121
  two) = the node's +0x318 group, as expected.
- movedb moves resolved: 9501 of 14550 (8049 exactly one group); attacks only 966 of 2161. Warden / Shugoki top heavy
  NOT resolved: hero attack groups are not in these 4 archives (probably in the hero asset archives gameassetpc_*).
- 2037 distinct groups, 1236 used by more than one move (shared animations, e.g. OOS twins).
- The reference has no fixed marker before it (variable layout), so unknown group ids can't be read blind; finishing
  it needs either the WelderGroup objects of the asset archives (scan gameassetpc_* for class crc32("WelderGroup"),
  big) or the serializer's field order (decompile).
Use now: the copy tool could show "same animation" for resolved pairs; not wired in.
