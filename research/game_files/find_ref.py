"""find_ref.py <object id hex> [...]: containers in the .forge archives (FORGES env glob, default *)
that hold that 8-byte id anywhere, with the name of the object around each hit."""
import sys, os, struct, glob
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import forge

ids = {struct.pack('<Q', int(a, 16)): a for a in sys.argv[1:]}

def owner(d, i):
    """name of the object whose header comes last before offset i"""
    j = i
    while j > 9:
        j -= 1
        if d[j] in (0x26, 0x27) and j + 14 < len(d):
            ln = d[j + 5]
            if 3 < ln < 120 and all(32 <= c < 127 for c in d[j + 6:j + 6 + ln]):
                return d[j + 6:j + 6 + ln].decode()
        if i - j > 20000: break
    return '?'

for path in sorted(glob.glob(os.path.join(forge.GAME, os.environ.get('FORGES', '*') + '.forge'))):
    arc = os.path.basename(path)[:-6]
    try:
        fg = forge.Forge(path)
    except Exception as ex:
        print('skip', arc, ex, flush=True)
        continue
    for e in fg.entries:
        if e[2] > int(os.environ.get('MAXSIZE', 8000000)): continue
        try:
            d = fg.read(e)
        except Exception:
            continue
        for pat, a in ids.items():
            i = d.find(pat)
            n = 0
            while i >= 0 and n < 20:
                print(arc, '%016x' % e[1], a, 'off', i, owner(d, i), flush=True)
                n += 1
                i = d.find(pat, i + 1)
