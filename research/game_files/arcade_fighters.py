"""arcade_fighters.py: how many fighters each enemy slot of the arcade's missions puts into the match, from the game's archives: writes <private>\\game-files\\analysis\\enc_fighters.txt ("object id  n n ..", one number for each
slot), which tools/make_arcade_data.py reads. A slot (EncounterBotRecipe, crc32 ee5668c7) ends with the list of its spawn tags (+0xC0): one fighter for each (ArcEncounter2, 141a608cc)."""
import os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import objrefs
paths = objrefs.paths
A = os.path.join(paths.GAME_FILES, 'analysis'); N, W = objrefs.names(); CRC = struct.pack('<I', 0xee5668c7)
want = {int(l.split('|')[0].split()[0]): l.split('|')[1].count('[') for l in open(os.path.join(A, 'encounters.txt'), encoding='utf-8')}
def tags(b):                                             # b: from its crc32 on. Its name (3 = none, 0 = 76 bytes of text), 1, the modifier slots (a number, 17 bytes each), 8 bytes, 6 lists of looks, then the spawn tags
    i = 5 if b[4] == 3 else 0x50
    if b[i] != 1: return 0
    n = struct.unpack_from('<I', b, i + 1)[0]; i += 5
    if n > 4: return 0
    for _ in range(n):
        if b[i + 9:i + 13] != b'\xb8\xbb\x78\x10': return 0
        i += 17
    i += 8
    for k in range(7):
        n = struct.unpack_from('<I', b, i)[0]; i += 4
        if n > 2000 or i + 8 * n > len(b): return 0
        i += 8 * n
    return n if n <= 8 else 0
out = {}; odd = []
for oid, slots in want.items():
    if oid not in W: odd.append(oid); continue
    d = objrefs.container(*W[oid][0]); _, s = objrefs.data(d, oid, N); b = d[s:s + 40000]; at = []; i = b.find(CRC)
    while i >= 0 and len(at) < slots + 1: at.append(i); i = b.find(CRC, i + 4)
    r = [tags(b[x:]) for x in at[:slots]]
    out[oid] = r
    if len(r) != slots or 0 in r: odd.append((oid, slots, r))
open(os.path.join(A, 'enc_fighters.txt'), 'w').write(''.join('%d %s\n' % (o, ' '.join(map(str, r))) for o, r in out.items()))
print(len(out), 'missions,', len(odd), 'odd:', odd[:12])
