"""animgroup_scan.py <scan_dir> [out.json]: each move's animation group (WelderGroup) from the data files.
A move node's +0x318 is the handle of its own WelderGroup; in the files a node refers to it by id.
  1. every WelderGroup object (headed / embedded layout, like movedb_scan.py) in gamedatapc_* / gameobjectpc_*
     -> <scan_dir>/groups.pkl  {group id: (archive, entry, offset, name)}
  2. every file with move nodes (marks.pkl of movedb_scan.py): the WelderGroup ids referenced inside each node's
     bytes (from its header to the next object's)  -> out.json {node id hex: [group id hex, ...]}, plus counts.
Progress lines go to stdout (flush). Re-run skips step 1 if groups.pkl exists."""
import sys, os, struct, zlib, pickle, time, json
import numpy as np
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import forge

scan = sys.argv[1]
out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(scan, 'animgroups.json')
ARCS = ['gamedatapc_00', 'gamedatapc_01', 'gameobjectpc_00', 'gameobjectpc_01']
GCLS = zlib.crc32(b'WelderGroup')
t0 = time.time()

def groups_of(d):
    L = len(d); res = []; cb = struct.pack('<I', GCLS); i = d.find(cb)
    while i >= 0:
        if i >= 9 and d[i - 1] in (0x26, 0x27) and i + 5 < L:
            ln = d[i + 4]; nm = d[i + 5:i + 5 + ln]
            if 0 < ln < 200 and all(32 <= x < 127 for x in nm):
                res.append((i - 9, struct.unpack_from('<Q', d, i - 9)[0], nm.decode()))
        if i >= 8 and i + 17 < L:
            ln = struct.unpack_from('<I', d, i + 13)[0]
            if 0 < ln < 200:
                nm = d[i + 17:i + 17 + ln]
                if all(32 <= x < 127 for x in nm):
                    res.append((i - 8, struct.unpack_from('<Q', d, i - 8)[0], nm.decode()))
        i = d.find(cb, i + 1)
    return res

gp = os.path.join(scan, 'groups.pkl')
if os.path.exists(gp):
    groups = pickle.load(open(gp, 'rb'))
else:
    groups = {}
    for a in ARCS:
        fg = forge.Forge(os.path.join(forge.GAME, a + '.forge'))
        for e in fg.entries:
            try: d = fg.read(e)
            except Exception: continue
            for off, gid, nm in groups_of(d):
                if gid: groups.setdefault(gid, (a, e[1], off, nm))
        print('step 1', a, len(groups), 'groups', round(time.time() - t0), 's', flush=True)
    pickle.dump(groups, open(gp, 'wb'))
print('WelderGroup objects:', len(groups), flush=True)

files = pickle.load(open(os.path.join(scan, 'marks.pkl'), 'rb'))   # (arc, entry) -> (len, [(off, id, cls, name, kind)])
known = np.array(sorted(groups), dtype=np.uint64)
res, nodes_seen = {}, 0
for a in ARCS:
    fg = forge.Forge(os.path.join(forge.GAME, a + '.forge'))
    for e in fg.entries:
        fk = (a, e[1])
        if fk not in files: continue
        marks = files[fk][1]
        nodes = [m for m in marks if m[2] == 'ActorFightDecisionClipNode']
        if not nodes: continue
        try: d = fg.read(e)
        except Exception: continue
        L = len(d)
        starts = sorted(m[0] for m in marks)
        hits = []
        for s in range(8):
            n = (L - s) // 8
            if n <= 0: continue
            v = np.frombuffer(d, dtype=np.uint64, count=n, offset=s)
            c = np.flatnonzero(np.isin(v, known))
            hits += [(s + 8 * int(k), int(v[k])) for k in c]
        hits.sort()
        import bisect
        for off, nid, cls, nm, kind in nodes:
            nodes_seen += 1
            j = bisect.bisect_right(starts, off)
            end = starts[j] if j < len(starts) else L
            lo = bisect.bisect_left(hits, (off, 0))
            gs = []
            while lo < len(hits) and hits[lo][0] < end:
                if hits[lo][1] not in gs: gs.append(hits[lo][1])
                lo += 1
            if gs: res.setdefault('%x' % nid, [])
            for g in gs:
                if '%x' % g not in res['%x' % nid]: res['%x' % nid].append('%x' % g)
    print('step 2', a, len(res), 'nodes with a group', round(time.time() - t0), 's', flush=True)

cnt = {}
for v in res.values(): cnt[len(v)] = cnt.get(len(v), 0) + 1
json.dump({'note': 'move node id -> WelderGroup ids referenced in its data (animgroup_scan.py)', 'groups': len(groups),
           'nodes_seen': nodes_seen, 'per_node_counts': cnt, 'nodes': res,
           'group_names': {'%x' % g: groups[g][3] for g in groups}}, open(out, 'w'), indent=0)
print('done: %d of %d node copies have groups; groups per node %s; %d s' % (len(res), nodes_seen, cnt, round(time.time() - t0)), flush=True)
