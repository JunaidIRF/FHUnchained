"""movedb_scan.py <out_dir>: step 1+2 of the move database (slow, run once per game version).
Step 1: every fight object in the data archives, both layouts, with its file and offset  -> marks.pkl
  headed   <u64 id><0x26|0x27><u32 class><u8 len><name>
  embedded <u64 id><u32 class><9 bytes><u32 len><name>
Step 2: for every file that holds such objects: each reference (8-byte id of a found object, any
alignment) with its offset                                                                  -> refs.pkl
Analysis is done separately (movedb_build.py) so it can be changed without rescanning."""
import sys, os, struct, zlib, pickle, time
import numpy as np
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import forge
CLASSES = ['ActorDecisionRootSet', 'ActorFightDecisionTree', 'ActorFightDecisionGraphContainer',
           'ActorFightDecisionGraph', 'AbilityDescriptor', 'ActorFightDecisionClipNode', 'DecisionRootLinkNode']
CLS = {zlib.crc32(n.encode()): n for n in CLASSES}
ARCS = ['gamedatapc_00', 'gamedatapc_01', 'gameobjectpc_00', 'gameobjectpc_01']
out = sys.argv[1]; os.makedirs(out, exist_ok=True)

def marks_of(d):
    L = len(d); res = []
    for cid, cn in CLS.items():
        cb = struct.pack('<I', cid); i = d.find(cb)
        while i >= 0:
            if i >= 9 and d[i - 1] in (0x26, 0x27) and i + 5 < L:
                ln = d[i + 4]; nm = d[i + 5:i + 5 + ln]
                if 0 < ln < 200 and all(32 <= x < 127 for x in nm):
                    res.append((i - 9, struct.unpack_from('<Q', d, i - 9)[0], cn, nm.decode(), 'h'))
            if i >= 8 and i + 17 < L:
                ln = struct.unpack_from('<I', d, i + 13)[0]
                if 0 < ln < 200:
                    nm = d[i + 17:i + 17 + ln]
                    if all(32 <= x < 127 for x in nm):
                        res.append((i - 8, struct.unpack_from('<Q', d, i - 8)[0], cn, nm.decode(), 'e'))
            i = d.find(cb, i + 1)
    res.sort()
    return res

t0 = time.time()
mp = os.path.join(out, 'marks.pkl')
if os.path.exists(mp):
    files = pickle.load(open(mp, 'rb'))
else:
    files = {}
    for a in ARCS:
        fg = forge.Forge(os.path.join(forge.GAME, a + '.forge'))
        for e in fg.entries:
            try: d = fg.read(e)
            except Exception: continue
            m = marks_of(d)
            if m: files[(a, e[1])] = (len(d), m)
        print('step 1', a, len(files), 'files', round(time.time() - t0), 's', flush=True)
    pickle.dump(files, open(mp, 'wb'))
known = np.array(sorted({m[1] for _, ms in files.values() for m in ms if m[1]}), dtype=np.uint64)
hi = int(known.max()) >> 32
refs = {}
for a in ARCS:
    fg = forge.Forge(os.path.join(forge.GAME, a + '.forge'))
    for e in fg.entries:
        fk = (a, e[1])
        if fk not in files: continue
        try: d = fg.read(e)
        except Exception: continue
        L = len(d); r = []
        for s in range(8):
            n = (L - s) // 8
            if n <= 0: continue
            v = np.frombuffer(d, dtype=np.uint64, count=n, offset=s)
            c = np.flatnonzero(((v >> np.uint64(32)) <= hi) & (v != 0))   # ids are small: cheap pre-filter
            if not len(c): continue
            c = c[np.isin(v[c], known)]
            r += [(s + 8 * int(k), int(v[k])) for k in c]
        r.sort(); refs[fk] = r
    print('step 2', a, round(time.time() - t0), 's', flush=True)
pickle.dump(refs, open(os.path.join(out, 'refs.pkl'), 'wb'))
print('done', round(time.time() - t0), 's')
