"""find_obj2.py <id hex>...: which container in the .forge archives (FORGES glob) DEFINES each object
(its header: <u64 id><0x26|0x27><u32 class><...><u8 len at +13><name>)."""
import sys, os, struct, glob
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import forge
ids = {struct.pack('<Q', int(a, 16)): a for a in sys.argv[1:]}
left = set(ids.values())
for path in sorted(glob.glob(os.path.join(forge.GAME, os.environ.get('FORGES', '*') + '.forge'))):
    if not left: break
    arc = os.path.basename(path)[:-6]
    try: fg = forge.Forge(path)
    except Exception: continue
    for e in fg.entries:
        if e[2] > int(os.environ.get('MAXSIZE', 8000000)): continue
        try: d = fg.read(e)
        except Exception: continue
        for pat, a in ids.items():
            i = d.find(pat)
            while i >= 0:
                if i + 14 < len(d) and d[i + 8] in (0x26, 0x27):
                    ln = d[i + 13]
                    print(a, arc, '%016x' % e[1], 'cls %08x' % struct.unpack_from('<I', d, i + 9)[0], d[i + 14:i + 14 + ln], flush=True)
                    left.discard(a)
                    break
                i = d.find(pat, i + 1)
print('not found:', sorted(left))
