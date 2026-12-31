"""objrefs.py <file id, hex> <object id, hex> [...]: what an object of the .forge archives links to: every known id in its data, with class and name (objects_all.tsv of index_objects.py).
An object's data goes from its header (0x26 / 0x27, crc32 of the class, the name's length, the name; its id is in the 8 bytes before) to the next object's. File id 'any' = the first with it."""
import os, pickle, re, struct, sys
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import forge

def names():
    src = os.path.join(paths.OUT, 'objects_all.tsv'); pk = os.path.join(os.environ['TEMP'], 'objects_all.pkl')
    if not os.path.exists(pk) or os.path.getmtime(pk) < os.path.getmtime(src):
        n = {}; where = {}
        for l in open(src, encoding='utf-8', errors='replace'):
            a = l.rstrip('\n').split('\t')
            if len(a) >= 5 and a[0][0] != '#': i = int(a[3], 16); n.setdefault(i, (a[2], a[4])); where.setdefault(i, []).append((a[0], a[1]))
        pickle.dump((n, where), open(pk, 'wb'), 4)
    return pickle.load(open(pk, 'rb'))

CACHE = {}
def container(arc, fid):
    if (arc, fid) not in CACHE:
        if arc not in CACHE: CACHE[arc] = forge.Forge(os.path.join(forge.GAME, arc + '.forge'))
        fg = CACHE[arc]; CACHE[arc, fid] = next(fg.read(e) for e in fg.entries if e[1] == int(fid, 16))
    return CACHE[arc, fid]

def data(d, oid, N):
    i = d.find(struct.pack('<Q', oid))
    while i >= 0:
        if d[i + 8] in (0x26, 0x27) and i + 14 < len(d): break
        i = d.find(struct.pack('<Q', oid), i + 1)
    if i < 0: return b'', 0
    ln = d[i + 13]; s = i + 14 + ln; e = s
    while e < len(d) - 14:
        e += 1
        if d[e + 8] in (0x26, 0x27) and struct.unpack_from('<Q', d, e)[0] in N and struct.unpack_from('<Q', d, e)[0] != oid: break
    return d[s:e], s

def refs(b, N):
    out = []; i = 0
    while i + 8 <= len(b):
        q = struct.unpack_from('<Q', b, i)[0]
        if q > 0xffffff and q in N: out.append((i, q)); i += 8
        else: i += 1
    return out

if __name__ == '__main__':
    N, W = names()
    for a in sys.argv[2:]:
        oid = int(a, 16); w = [x for x in W.get(oid, []) if sys.argv[1] in ('any', x[1])]
        if not w: print(a, 'not found'); continue
        b, at = data(container(*w[0]), oid, N)
        print('== %x %s %s (%s %s at %x, %d bytes)' % (oid, *N[oid], *w[0], at, len(b)))
        for i, q in refs(b, N): print('   +%x %x %s %s' % (i, q, *N[q]))
