r"""movenames_extra.py: writes <mod folder>\movesets\movenames_extra.txt (2026-12-18): the names of every move (ActorFightDecisionClipNode)
of the move scan (marks.pkl of movedb_scan.py) that movedb.json has no name for: emotes, paired emotes, executions, revives, taunts ...
One "id_hex<TAB>name" a line, sorted by id. The DLL reads it when a move has no name in movedb.json (move names on screen)."""
import sys, os, pickle, json
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
MOD = paths.MOD
files = pickle.load(open(os.path.join(paths.SCAN, 'marks.pkl'), 'rb'))
known = set(int(k, 16) for k in json.load(open(os.path.join(MOD, 'movesets', 'movedb.json'), encoding='utf-8'))['moves'])
names = {}
for fk, (size, ms) in files.items():
    for p, oid, cn, nm, kind in ms:
        if cn == 'ActorFightDecisionClipNode' and nm and oid not in known: names.setdefault(oid, nm)
out = os.path.join(MOD, 'movesets', 'movenames_extra.txt')
with open(out, 'w', encoding='utf-8', newline='\n') as f:
    for i in sorted(names): f.write('%x\t%s\n' % (i, names[i].replace('\t', ' ').replace('\n', ' ')))
import shutil; shutil.copy2(out, paths.DATA)      # for the package
print(len(names), 'names ->', out, os.path.getsize(out) // 1024, 'KB')
