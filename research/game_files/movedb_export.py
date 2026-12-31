"""movedb_export.py <moves.json> <defaults.json> <out movedb.json> [<links.json> <marks.pkl>]
The move database for OfflineTool's Moves tab and fh_move: every move once (name, graph, ability), every
ability once (name + the game's own values), and per hero which moves it has (own = only this hero has it).
Defaults come from the data files (movedb_defaults.py, checked against the game's memory).
With links.json (movedb_links.py) every move also gets "len" (length in frames, 30/s) and "l" (its links:
[target id, type (2 window / 1 at the end / 0 no timing), start, end] in the game's order = the link index), and
"targets" names the "Link To <graph>" nodes the links go to."""
import sys, json, pickle
moves, defs, outp = json.load(open(sys.argv[1], encoding='utf-8')), json.load(open(sys.argv[2])), sys.argv[3]
links = json.load(open(sys.argv[4])) if len(sys.argv) > 4 else {}
names = {}
if len(sys.argv) > 5:
    for fk, (size, ms) in pickle.load(open(sys.argv[5], 'rb')).items():
        for m in ms:
            if m[2] in ('DecisionRootLinkNode', 'ActorFightDecisionGraph'): names.setdefault('%x' % m[1], m[3])
M, A, H = {}, {}, []
for h in moves['heroes']:
    own, shared = [], []
    for m in h['moves']:
        nid = m['node']
        if nid not in M:
            d = defs['moves'].get(nid, {})
            ph = d.get('phases')
            armor = None
            if ph and None not in ph:
                sa = [int(p[6:8], 16) for p in ph]       # +0x23 SuperArmor of each phase
                armor = 'yes' if all(sa) else 'no' if not any(sa) else 'partly'
            M[nid] = {'n': m['name'], 'g': m['graph'], 'a': m['ability']}
            if 'stamina_cost' in d: M[nid]['stamina_cost'] = d['stamina_cost']
            if 'range' in d and m['ability']: M[nid]['range'] = d['range']
            if armor: M[nid]['hyper_armor'] = armor
            lk = links.get(nid)
            if lk and lk['len']: M[nid]['len'] = lk['len']
            if lk and lk['links']: M[nid]['l'] = [[l[0] or '', l[1], l[2], l[3]] for l in lk['links']]
        if m['ability'] and m['ability'] not in A:
            A[m['ability']] = dict(defs['abilities'].get(m['ability'], {}), n=m['ability_name'])
        (shared if m['shared'] else own).append(nid)
    H.append({'name': h['name'], 'key': h['key'], 'rootset': h['rootset'], 'own': own, 'shared': shared})
T = {}
for m in M.values():
    for l in m.get('l', ()):
        if l[0] and l[0] not in M and l[0] in names: T[l[0]] = names[l[0]]
json.dump({'version': 2, 'note': 'generated from the game data by research/game_files (movedb_*.py)',
           'heroes': H, 'moves': M, 'abilities': A, 'targets': T}, open(outp, 'w', encoding='utf-8'), separators=(',', ':'))
print(len(H), 'heroes', len(M), 'moves', len(A), 'abilities', sum(1 for m in M.values() if 'len' in m), 'with length',
      sum(len(m.get('l', ())) for m in M.values()), 'links', len(T), 'link targets named')
