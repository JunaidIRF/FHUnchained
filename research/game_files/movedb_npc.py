"""movedb_npc.py <scan_dir> <movedb.json> <out movedb.json>
Adds characters that are no heroes to the move database, as more "heroes" one can take moves from (2027-01-01): the guardian, the captain and the commander (each has a root set of its own) and the
boss Apollyon (only the graphs of her layer over the launch Warden: the long chain, the spinning blade, the impale; what she shares with him is the launch moveset's). The first three have the same moves
and differ in how they are put together. Everything about them is in the scan of movedb_scan.py
(marks.pkl, refs.pkl) and its defaults.json / links.json. They get "npc": 1, and Apollyon "part": 1 (no whole moveset). Run twice it changes nothing."""
import sys, os, json, re, collections
here = os.path.dirname(os.path.abspath(__file__)); scan, src, out_db = sys.argv[1:4]
code = open(os.path.join(here, 'movedb_build.py'), encoding='utf-8').read()
sys.argv = [sys.argv[0], scan, '', '']
exec(code[code.index('import sys, os, json'):code.index('heroes = []\nfor line in open(gear')])       # files, refs, objs, owner, walk
NPC = [('Guardian (Breach)', 'NpcGuardian', 0x16B4384B1), ('Captain (Breach)', 'NpcCaptain', 0x786A0974), ('Commander (Breach)', 'NpcCommander', 0x149E6876E), ('Apollyon (story)', 'NpcApollyon', 0xB5F4500C)]
db = json.load(open(src, encoding='utf-8')); D = json.load(open(os.path.join(scan, 'defaults.json'))); L = json.load(open(os.path.join(scan, 'links.json')))
db['heroes'] = [h for h in db['heroes'] if not h.get('npc')]
M, A = db['moves'], db['abilities']
def graph_nodes(g): return [n for n in objs[g]['nodes'] if objs[n]['cls'] == 'ActorFightDecisionClipNode']
def add(nid, g):
    k = '%x' % nid
    ab = sorted(r for r in objs[nid]['refs'] if r in objs and objs[r]['cls'] == 'AbilityDescriptor'); a = '%x' % ab[0] if ab else ''
    if k not in M:
        d, lk = D['moves'].get(k, {}), L.get(k)
        m = M[k] = {'n': objs[nid]['name'], 'g': objs[g]['name'], 'a': a}
        if 'stamina_cost' in d: m['stamina_cost'] = d['stamina_cost']
        if 'range' in d and a: m['range'] = d['range']
        ph = d.get('phases')
        if ph and None not in ph: sa = [int(p[6:8], 16) for p in ph]; m['hyper_armor'] = 'yes' if all(sa) else 'no' if not any(sa) else 'partly'
        if lk and lk['len']: m['len'] = lk['len']
        if lk and lk['links']: m['l'] = [[l[0] or '', l[1], l[2], l[3]] for l in lk['links']]
    if a and a not in A: A[a] = dict(D['abilities'].get(a, {}), n=objs[ab[0]]['name'], effect=0)
    return k
sets = []
for name, key, root in NPC:
    if key == 'NpcApollyon':                                         # her layer for the launch moves: graphs b5f4....
        base = walk(root)
        graphs = [g for g, o in objs.items() if o['cls'] == 'ActorFightDecisionGraph' and 0xB5F45000 <= g < 0xB5F46000 and g not in base and re.match('ExtendedWardenChain|SpinningBlade|Impale', o['name'])]
    else: graphs = walk(root)
    sets.append((name, key, root, {add(n, g): 1 for g in sorted(graphs, key=lambda g: objs[g]['name']) for n in graph_nodes(g)}))
old = {k for h in db['heroes'] for k in h['own'] + h['shared']}
for name, key, root, ks in sets:
    own = [k for k in ks if k not in old]      # (the guardian's, the captain's and the commander's are the same: in the list of each; the first one counts as theirs)
    db['heroes'].append(dict({'name': name, 'key': key, 'rootset': '%x' % root, 'own': own, 'shared': [k for k in ks if k not in set(own)], 'npc': 1}, **({'part': 1} if key == 'NpcApollyon' else {})))
    print('%-20s moves %4d, own %4d' % (name, len(ks), len(own)))
T = db['targets']
for m in M.values():
    for l in m.get('l', ()):
        if l[0] and l[0] not in M and l[0] not in T:
            o = objs.get(int(l[0], 16))
            if o and o['cls'] in ('DecisionRootLinkNode', 'ActorFightDecisionGraph'): T[l[0]] = o['name']
json.dump(db, open(out_db, 'w', encoding='utf-8'), separators=(',', ':')); print(len(db['heroes']), 'heroes', len(M), 'moves', len(A), 'abilities')
