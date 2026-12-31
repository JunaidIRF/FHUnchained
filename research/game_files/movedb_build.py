"""movedb_build.py <scan_dir> <gear_heroes.txt> <out moves.json> [live_nodes.json]
Step 3 of the move database (fast): hero -> moves from marks.pkl / refs.pkl (movedb_scan.py).
- a reference belongs to the innermost object it lies in (copies of an object in other files add their refs,
  kept with the hero of the file they were read in)
- a move node / link node belongs to the graph it follows in its file
- a hero = everything reachable from its live ActorDecisionRootSet through references (links to other graphs
  included); the walk stops at abilities and at other heroes' root sets and objects, and follows only
  references read in files of no hero or of this hero
- per hero (display name from gear_heroes.txt) the live root set = the matching one with most moves
- a move used by more than one hero is marked shared."""
import sys, os, json, pickle, bisect, collections, re
scan, gear, outp = sys.argv[1:4]
files = pickle.load(open(os.path.join(scan, 'marks.pkl'), 'rb'))
refs = pickle.load(open(os.path.join(scan, 'refs.pkl'), 'rb'))
def hero_of(name):
    m = re.search(r'H(\d{3})', name)
    if m: return 'H' + m.group(1)
    p = name.split('_')
    for i, t in enumerate(p):                 # DLC4General / DLC1 + Centurion (skipping M / F)
        if t.startswith('DLC'):
            if len(t) > 4: return t
            nxt = [x for x in p[i + 1:] if x not in ('M', 'F')]
            return t + (nxt[0] if nxt else '')
    return p[1] + '_' + p[2] if len(p) > 2 else name
# A file holding exactly one hero root set belongs to that HERO (all of a hero's root sets count: live, old
# pre-rework, alternate, Ezio skin...).
fhero = {}
for fk, (size, ms) in files.items():
    rs = [m for m in ms if m[2] == 'ActorDecisionRootSet']
    fhero[fk] = hero_of(rs[0][3]) if len(rs) == 1 and rs[0][3].startswith('Hero_') else None
# Shared objects (LedgeLookDown...) have a copy in every hero's file, and each copy carries that hero's own
# references (its Dodge_Duel graph...). So every reference and graph membership is kept with the hero of the
# file it was read in (None = a file of no hero); a walk for hero H follows only edges labelled None or H.
objs = {}
for fk, (size, ms) in files.items():
    lab = fhero[fk]
    pos = [m[0] for m in ms]
    cur = None
    for p, oid, cn, nm, kind in ms:
        o = objs.setdefault(oid, {'cls': cn, 'name': nm, 'refs': collections.defaultdict(set), 'nodes': collections.defaultdict(set)})
        if cn == 'ActorFightDecisionGraph': cur = oid
        elif cn in ('ActorFightDecisionClipNode', 'DecisionRootLinkNode') and cur is not None: objs[cur]['nodes'][oid].add(lab)
    for p, rid in refs.get(fk, ()):
        k = bisect.bisect_right(pos, p) - 1
        if k >= 0 and ms[k][1] != rid and not (ms[k][0] <= p < ms[k][0] + 8): objs[ms[k][1]]['refs'][rid].add(lab)
# Ownership: an object defined in a hero's file belongs to that hero. A walk for hero H may pass through shared
# objects (no owner) but never enters an object owned only by other heroes (shared containers reference
# containers inside hero files, e.g. a "Fight" container in Warlord's file).
owner = collections.defaultdict(set)
for fk, (size, ms) in files.items():
    if fhero[fk] is None: continue
    for m in ms: owner[m[1]].add(fhero[fk])
def walk(rid):
    me = hero_of(objs[rid]['name'])
    seen = set(); stack = [rid]; graphs = set()
    while stack:
        x = stack.pop()
        if x in seen or x not in objs: continue
        seen.add(x); o = objs[x]
        ow = owner.get(x)
        if ow and me not in ow: continue                                  # another hero's object
        if o['cls'] == 'ActorDecisionRootSet' and x != rid: continue
        if o['cls'] == 'AbilityDescriptor': continue
        if o['cls'] == 'ActorFightDecisionGraph': graphs.add(x)
        stack += [r for r, lab in o['refs'].items() if None in lab or me in lab]
        stack += [r for r, lab in o['nodes'].items() if None in lab or me in lab]
    return graphs
heroes = []
for line in open(gear, encoding='utf-8'):
    p = line.strip().split('|')
    if len(p) >= 3: heroes.append((p[1], p[2] or {'SamuraiH035Benkei': 'Sohei'}.get(p[1], p[1])))
roots = {k: o for k, o in objs.items() if o['cls'] == 'ActorDecisionRootSet' and o['name'].startswith('Hero_')
         and 'Ezio' not in o['name'] and 'HorseRider' not in o['name']}
result = []
for key, disp in heroes:
    code = re.findall(r'DLC\d[A-Za-z]*|H\d{3}[A-Za-z]*', key)
    ps = [code[0][:4] if code and code[0].startswith('H') else None] if code else None
    def match(nm):
        if code:
            c = code[0]
            if c.startswith('H'): return c[:4] in nm                       # H023.. unique, faction may differ
            return all(x in nm for x in re.findall(r'DLC\d|[A-Z][a-z]+', key))
        f, cl = re.findall(r'[A-Z][a-z]+', key)[:2]
        return f'_{f}_{cl}_' in nm and 'DLC' not in nm and not re.search(r'_H\d{3}', nm)
    cands = [(k, walk(k)) for k, o in roots.items() if match(o['name']) and 'Alternate' not in o['name']]
    if not cands: print('no root set for', key); continue
    rid, graphs = max(cands, key=lambda c: len(c[1]))
    moves = []
    for g in graphs:
        for nd in objs[g]['nodes']:
            if objs[nd]['cls'] != 'ActorFightDecisionClipNode': continue
            ab = sorted(r for r in objs[nd]['refs'] if r in objs and objs[r]['cls'] == 'AbilityDescriptor')
            moves.append({'node': '%x' % nd, 'name': objs[nd]['name'], 'graph': objs[g]['name'], 'graph_id': '%x' % g,
                          'ability': '%x' % ab[0] if ab else '', 'ability_name': objs[ab[0]]['name'] if ab else ''})
    result.append({'key': key, 'name': disp, 'rootset': '%x' % rid, 'rootset_name': objs[rid]['name'], 'graphs': len(graphs), 'moves': moves})
use = collections.Counter()
for h in result:
    for nid in {m['node'] for m in h['moves']}: use[nid] += 1
for h in result:
    for m in h['moves']: m['shared'] = use[m['node']] > 1
json.dump({'version': 1, 'heroes': result}, open(outp, 'w', encoding='utf-8'), indent=1)
live = set(int(k, 16) for k in json.load(open(sys.argv[4]))) if len(sys.argv) > 4 else set()
for h in result:
    ids = {int(m['node'], 16) for m in h['moves']}
    print(f"{h['name']:16s} {h['rootset_name'][:48]:48s} graphs {h['graphs']:4d} moves {len(ids):5d} own {sum(1 for m in h['moves'] if not m['shared']):4d}"
          f" ability {sum(1 for m in h['moves'] if m['ability']):4d}" + (f" live {len(ids & live)}" if live else ''))
