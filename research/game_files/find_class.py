"""find_class.py <class name> [<class name> ...]: every object of those classes in the game's .forge
archives (class id = crc32 of the name), with its archive, container file id and object name.
Object header in a container: <u64 object id><0x26|0x27><u32 class id><...><u8 name len at +13><name>."""
import sys, os, struct, zlib, glob
sys.stdout.reconfigure(encoding='utf-8', errors='replace')
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import forge

names = sys.argv[1:]
cls = {struct.pack('<I', zlib.crc32(n.encode())): n for n in names}
for path in sorted(glob.glob(os.path.join(forge.GAME, os.environ.get("FORGES", "*") + ".forge"))):
    arc = os.path.basename(path)[:-6]
    if arc < os.environ.get('START', ''): continue   # resume: skip archives before START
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
        for cb, cn in cls.items():
            i = d.find(cb)
            while i >= 0:
                if i >= 9 and d[i - 1] in (0x26, 0x27) and i + 5 < len(d):
                    oid = struct.unpack_from('<Q', d, i - 9)[0]
                    ln = d[i + 4]
                    nm = d[i + 5:i + 5 + ln].decode('latin-1', 'replace') if 0 < ln < 200 else ''
                    print(arc, '%016x' % e[1], cn, '%016x' % oid, nm, flush=True)
                i = d.find(cb, i + 1)
