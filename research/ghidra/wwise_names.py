r"""wwise_names.py <id> [<id> ...]: finds names whose Wwise id (FNV-1 32 of the lowercased name) is one of the ids,
among the object names of out/objects_all.tsv and the exe strings of out/strings.tsv (also with Play_/Stop_ added)."""
import sys, os
ids = {int(a) for a in sys.argv[1:]}
def fnv(s):
    h = 0x811C9DC5
    for b in s.lower().encode('utf-8', 'replace'):
        h = (h * 16777619) & 0xFFFFFFFF
        h ^= b
    return h
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
found = {}
def test(name, where):
    for cand in (name, 'Play_' + name, 'Stop_' + name):
        v = fnv(cand)
        if v in ids: found.setdefault(v, set()).add('%s  (%s)' % (cand, where))
seen = set()
with open(os.path.join(paths.OUT, 'objects_all.tsv'), encoding='utf-8', errors='replace') as f:
    for line in f:
        p = line.rstrip('\n').split('\t')
        if len(p) >= 5 and p[4] and p[4] not in seen:
            seen.add(p[4]); test(p[4], p[2])
with open(os.path.join(paths.OUT, 'strings.tsv'), encoding='utf-8', errors='replace') as f:
    for line in f:
        t = line.rstrip('\n').split('\t')[-1].strip('"')
        if t not in seen: seen.add(t); test(t, 'exe string')
print('names tested:', len(seen))
for i in sorted(ids):
    print(i, hex(i), '->', sorted(found.get(i, ['?'])))
