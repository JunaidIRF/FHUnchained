import sys, os, re, glob, struct
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import forge
def tags(d):
    nb = d[8] >> 3; p = 8 + (5 + 4 * nb + 7) // 8 + 4
    while p + 2 <= len(d):
        h = struct.unpack_from('<H', d, p)[0]; p += 2; code, ln = h >> 6, h & 0x3f
        if ln == 0x3f: ln = struct.unpack_from('<I', d, p)[0]; p += 4
        yield code, p, ln; p += ln
        if code == 0: break
def exports(d):
    out = []
    for code, p, ln in tags(d):
        if code in (56, 76):
            n = struct.unpack_from('<H', d, p)[0]; q = p + 2
            for _ in range(n):
                q += 2; z = d.index(b'\0', q); out.append(d[q:z].decode('latin1')); q = z + 1
    return out
if __name__ == '__main__':
    out = open(sys.argv[1], 'w')
    for path in sorted(glob.glob(os.path.join(forge.GAME, 'gameassetpc_*.forge'))):
        if '_sound' in path: continue
        fg = forge.Forge(path); arc = os.path.basename(path)[:-6]
        for e in fg.entries:
            if e[2] > 192 * 1024: continue
            try: d = fg.read(e)
            except Exception: continue
            if not d.startswith(b'UEF'): continue
            try: ex = exports(d)
            except Exception as x: ex = ['ERR']
            bm = sorted(set(m.decode() for m in re.findall(rb'0x([0-9a-f]{8,9})\0', d)))
            out.write('%s\t%016x\t%d\t%s\t%s\n' % (arc, e[1], len(d), ','.join(ex), ' '.join(bm))); out.flush()
