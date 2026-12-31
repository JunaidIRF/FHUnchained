"""makes out\\file_heads.tsv for prop_table.py: the files of map sections whose first object objects_all.tsv doesn't have: archive, file id, the object they are loaded by, its name. index_objects.py looks for objects with the
marker 26 / 27; these files begin with one that has 0e or 0f (a WorldDivision...Content of which they are a part), and the loader refuses the first entity in them."""
import collections, os, re, struct, sys
from concurrent.futures import ProcessPoolExecutor
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
sys.path.append(os.path.dirname(os.path.abspath(__file__))); import forge

def job(a):
    arc, keys = a; fg = forge.Forge(os.path.join(forge.GAME, arc + '.forge')); out = []
    for e in fg.entries:
        if e[1] not in keys: continue
        d = fg.read(e)
        if d[10] in (0x0e, 0x0f): m = re.search(rb'[A-Z]\w{8,80}', d[11:140]); out.append((arc, e[1], struct.unpack_from('<Q', d, 2)[0], m[0].decode() if m else ''))
    return out
if __name__ == '__main__':
    F = collections.defaultdict(set); prev = None
    for l in open(os.path.join(paths.OUT, 'objects_all.tsv'), encoding='utf-8', errors='replace'):
        f = l.split('\t'); k = (f[0], f[1])
        if k == prev or len(f) < 4: continue
        prev = k
        if f[2].startswith('Entity') and int(f[1], 16) != int(f[3], 16): F[f[0]].add(int(f[1], 16))
    jobs = [(a, set(sorted(v)[i:i + 250])) for a, v in F.items() for i in range(0, len(v), 250)]
    with ProcessPoolExecutor(max(1, os.cpu_count() // 2)) as ex, open(os.path.join(paths.OUT, 'file_heads.tsv'), 'w', encoding='utf-8') as o:
        n = 0
        for r in ex.map(job, jobs):
            for x in r: o.write('%s\t%016x\t%x\t%s\n' % x); n += 1
    print(n, 'files')
