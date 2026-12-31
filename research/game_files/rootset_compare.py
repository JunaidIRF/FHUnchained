"""rootset_compare.py [scan_dir]: compare a hero's other root sets (RootSet_Alternate, the Ezio Peacekeeper,
HorseRider, the second copies) with its primary one, using the move scan of movedb_build.py (default scan dir
paths.SCAN: marks.pkl, refs.pkl). For each other root set: graphs and moves it reaches, how many are not in the
primary's, and the names of those graphs and moves. Research for "old / alternate movesets".
The walk is movedb_build.py's (a hero's objects + shared ones, never another hero's)."""
import sys, os, pickle, bisect, collections, re
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
scan = sys.argv[1] if len(sys.argv) > 1 and __name__ == '__main__' else paths.SCAN
files = pickle.load(open(os.path.join(scan, 'marks.pkl'), 'rb'))
refs = pickle.load(open(os.path.join(scan, 'refs.pkl'), 'rb'))

def hero_of(name):
    m = re.search(r'H(\d{3})', name)
    if m: return 'H' + m.group(1)
    p = name.split('_')
    for i, t in enumerate(p):
        if t.startswith('DLC'):
            if len(t) > 4: return t
            nxt = [x for x in p[i + 1:] if x not in ('M', 'F')]
            return t + (nxt[0] if nxt else '')
    return p[1] + '_' + p[2] if len(p) > 2 else name

fhero = {}
for fk, (size, ms) in files.items():
    rs = [m for m in ms if m[2] == 'ActorDecisionRootSet']
    fhero[fk] = hero_of(rs[0][3]) if len(rs) == 1 and rs[0][3].startswith('Hero_') else None
objs = {}
where = collections.defaultdict(set)            # object id -> files it is defined in
for fk, (size, ms) in files.items():
    lab = fhero[fk]
    pos = [m[0] for m in ms]
    cur = None
    for p, oid, cn, nm, kind in ms:
        o = objs.setdefault(oid, {'cls': cn, 'name': nm, 'refs': collections.defaultdict(set), 'nodes': collections.defaultdict(set)})
        where[oid].add(fk)
        if cn == 'ActorFightDecisionGraph': cur = oid
        elif cn in ('ActorFightDecisionClipNode', 'DecisionRootLinkNode') and cur is not None: objs[cur]['nodes'][oid].add(lab)
    for p, rid in refs.get(fk, ()):
        k = bisect.bisect_right(pos, p) - 1
        if k >= 0 and ms[k][1] != rid and not (ms[k][0] <= p < ms[k][0] + 8): objs[ms[k][1]]['refs'][rid].add(lab)
owner = collections.defaultdict(set)
for fk, (size, ms) in files.items():
    if fhero[fk] is None: continue
    for m in ms: owner[m[1]].add(fhero[fk])

def walk(rid, me=None):
    me = me or hero_of(objs[rid]['name'])
    seen = set(); stack = [rid]; graphs = set()
    while stack:
        x = stack.pop()
        if x in seen or x not in objs: continue
        seen.add(x); o = objs[x]
        ow = owner.get(x)
        if ow and me not in ow: continue
        if o['cls'] == 'ActorDecisionRootSet' and x != rid: continue
        if o['cls'] == 'AbilityDescriptor': continue
        if o['cls'] == 'ActorFightDecisionGraph': graphs.add(x)
        stack += [r for r, lab in o['refs'].items() if None in lab or me in lab]
        stack += [r for r, lab in o['nodes'].items() if None in lab or me in lab]
    return graphs

def moves_of(graphs):
    r = set()
    for g in graphs:
        for nd in objs[g]['nodes']:
            if objs.get(nd, {}).get('cls') == 'ActorFightDecisionClipNode': r.add(nd)
    return r

def main():
    roots = sorted(((k, o['name']) for k, o in objs.items() if o['cls'] == 'ActorDecisionRootSet' and o['name'].startswith('Hero_')), key=lambda x: x[1])
    by_hero = collections.defaultdict(list)
    for k, n in roots: by_hero[hero_of(n)].append((k, n))
    for h, lst in sorted(by_hero.items()):
        if len(lst) < 2: continue
        prim = [x for x in lst if x[1].endswith('_RootSet_Primary')] or lst[:1]
        pk = max(prim, key=lambda x: len(walk(x[0], h)))
        pg = walk(pk[0], h); pm = moves_of(pg)
        print('=== %s: primary %s %x (%s): %d graphs, %d moves' % (h, pk[1], pk[0], ','.join('%s:%x' % f for f in sorted(where[pk[0]])), len(pg), len(pm)))
        for k, n in lst:
            if k == pk[0]: continue
            g = walk(k, h); m = moves_of(g)
            newg = sorted(objs[x]['name'] for x in g - pg); newm = m - pm
            print('  %-55s %x (%s): %d graphs, %d moves; not in the primary: %d graphs, %d moves'
                  % (n, k, ','.join('%s:%x' % f for f in sorted(where[k])), len(g), len(m), len(g - pg), len(newm)))
            for x in newg[:25]: print('      graph', x)
            names = collections.Counter(objs[x]['name'] for x in newm)
            if names: print('      moves e.g.', ', '.join(sorted(names)[:30]))

if __name__ == '__main__': main()
