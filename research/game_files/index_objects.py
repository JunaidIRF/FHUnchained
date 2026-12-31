"""index_objects.py <out.tsv> [class-name regex]: index of every object (id, class, name, archive, file id)
whose class name matches the regex (default: fight/ability/moveset/hero/decision related), over ALL .forge
archives, in parallel (FHU_WORKERS = processes). regex "@registry" = every class of
registry_70737.txt (live_memory/regdump.py) (exact). Object header in a container: <u64 id><0x26|0x27><u32 class id><...><u8 name len><name>."""
import sys, os, re, glob, struct, zlib
from multiprocessing import Pool
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import forge
import numpy as np
EXE = os.path.join(forge.GAME, 'scimitar_memtagfinal_x64.exe')
PAT = sys.argv[2] if len(sys.argv) > 2 else r'(Fight|Abilit|Moveset|Hero|Decision|Clip|Stamina|Modifier|Attack|Defense|Capabilit)'

def classes():
    if PAT == '@registry':                     # every class of the type registry dump (exact ids = crc32(name))
        reg = os.path.join(paths.DUMPS, 'registry_70737.txt')
        r = {}
        for ln in open(reg, encoding='utf-8', errors='replace'):
            mm = re.match(r'== (\S+) 0x([0-9a-f]+) ', ln)
            if mm and zlib.crc32(mm.group(1).encode()) == int(mm.group(2), 16): r[int(mm.group(2), 16)] = mm.group(1)
        return r
    d = open(EXE, 'rb').read()
    names = set(m.group().decode() for m in re.finditer(rb'[A-Z][A-Za-z0-9_]{3,90}', d))
    rx = re.compile(PAT)
    return {zlib.crc32(n.encode()): n for n in names if rx.search(n) and '_' not in n}

def scan(path):
    cls = classes_g
    out = []
    try: fg = forge.Forge(path)
    except Exception as ex: return [('#skip', os.path.basename(path), str(ex))]
    arc = os.path.basename(path)[:-6]
    for e in fg.entries:
        try: d = fg.read(e)
        except Exception: continue
        n = len(d)
        if n < 32: continue
        a = np.frombuffer(d, dtype=np.uint8)
        idx = np.flatnonzero((a == 0x26) | (a == 0x27))
        idx = idx[(idx >= 8) & (idx < n - 14)]
        if not len(idx): continue
        c32 = (a[idx + 1].astype(np.uint32) | (a[idx + 2].astype(np.uint32) << 8)
               | (a[idx + 3].astype(np.uint32) << 16) | (a[idx + 4].astype(np.uint32) << 24))
        for i in idx[np.isin(c32, cls_arr)]:
            i = int(i); c = struct.unpack_from('<I', d, i + 1)[0]
            ln = d[i + 5]
            nm = d[i + 6:i + 6 + ln] if 0 < ln < 200 else b''
            if nm and not all(32 <= x < 127 for x in nm): continue
            oid = struct.unpack_from('<Q', d, i - 8)[0]
            out.append((arc, '%016x' % e[1], cls[c], '%016x' % oid, nm.decode('latin-1')))
    return out

def init(c):
    global classes_g, cls_arr
    classes_g = c
    cls_arr = np.array(sorted(c), dtype=np.uint32)

if __name__ == '__main__':
    c = classes()
    paths = sorted(p for p in glob.glob(os.path.join(forge.GAME, '*.forge')) if '_sound' not in p)
    print(len(c), 'classes,', len(paths), 'archives', flush=True)
    with open(sys.argv[1], 'w', encoding='utf-8') as f, Pool(int(os.environ.get('FHU_WORKERS', max(1, os.cpu_count() - 2))), initializer=init, initargs=(c,)) as pool:
        for k, res in enumerate(pool.imap_unordered(scan, paths)):
            for r in res: f.write('\t'.join(r) + '\n')
            f.flush()
            print(f'{k + 1}/{len(paths)} done', flush=True)
