# python known_names.py <src dir> <out.tsv>
# Names for game functions we already know, for the Ghidra project (ApplyNames.java):
#  - every function the DLL hooks (install_detour(base + RVA, ..., "Name") and orig_<Name> = ...install_detour(base + RVA)
#    and hook tables { 0xRVA, ..., "Name" }),
#  - the ones found by hand in the RE notes (HAND below; keep adding).
# Output: rva (hex, no 0x) <TAB> name <TAB> source
import os, re, sys

src, out = sys.argv[1], sys.argv[2]
HAND = [  # rva, name, where it was found
    (0x1816D54, 'WelderCharacterHandler_UpdateLayers', 'per frame, picks clip +0x318 group'),
    (0x181AA64, 'Welder_RefineGroup', 'animation copies'),
    (0x181AC08, 'Welder_StartGroup', 'animation copies'),
    (0x076C6E8, 'HandleMgr_HandleForObject', 'animation copies'),
    (0x076C870, 'HandleMgr_Free', 'release rule: findings/anim_copy_safety.md'),
    (0x076C654, 'HandleMgr_GetById', 'fhu_core mod_desc'),
    (0x144F1F4, 'MoveNode_Dtor', 'moves.c'),
    (0x142C3B0, 'DecisionObjectClipNode_BaseDtor', 'releases +0x318'),
    (0x1216908, 'DecisionBranchingTiming_LoadFixup', 'notes: clamps delay to node +0x2F0'),
    (0x1202714, 'DecisionBranching_Factory', 'references decisionbranching.cpp'),
    (0x1561D10, 'ActorDecisionHandler_Clone', 'vtable slot 4'),
    (0x10661E0, 'ActorRuntimeScale_SetSize', 'notes: FUN_1410661e0 = actor size (dead end)'),
]
names = {}
def add(rva, name, where):
    rva &= 0xFFFFFFF
    if rva and rva not in names: names[rva] = (name, where)

for r, n, w in HAND: add(r, n, w)
pat_named = re.compile(r'install_detour\(\s*(?:g_game_)?base\s*\+\s*(0x[0-9A-Fa-f]+)[^;]*?"([A-Za-z_][A-Za-z0-9_]*)"\s*\)', re.S)
pat_orig = re.compile(r'orig_([A-Za-z0-9_]+)(?:\[[^\]]*\])?\s*=\s*\([^)]*\)\s*install_detour\(\s*(?:g_game_)?base\s*\+\s*(0x[0-9A-Fa-f]+)', re.S)
pat_table = re.compile(r'\{\s*(0x0[0-9A-Fa-f]{7})\s*,[^{}]*?"([A-Za-z_][A-Za-z0-9_]*)"\s*\}')
for fn in sorted(os.listdir(src)):
    if not fn.endswith(('.c', '.cpp', '.h')): continue
    t = open(os.path.join(src, fn), encoding='utf-8', errors='replace').read()
    for m in pat_named.finditer(t): add(int(m.group(1), 16), m.group(2), fn + ' hook')
    for m in pat_orig.finditer(t): add(int(m.group(2), 16), m.group(1), fn + ' hook')
    for m in pat_table.finditer(t): add(int(m.group(1), 16), m.group(2), fn + ' hook table')
with open(out, 'w', encoding='utf-8') as f:
    f.write('# rva\tname\tsource\n')
    for r in sorted(names): f.write('%x\t%s\t%s\n' % (r, names[r][0], names[r][1]))
print(len(names), 'names ->', out)
