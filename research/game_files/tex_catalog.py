"""Catalogue of every embedded MapSpec (0x989dc6b2) and TextureMap (0xA2B7E917) name in the given archives.
Line: archive  container_fid  offset  kind  objectId  name  [inline fmt w h]"""
import sys, os, struct
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import forge, ui_tex
CLS = {0x989dc6b2: 'spec', 0xA2B7E917: 'map'}
out = open(sys.argv[1], 'w')
for arc in sys.argv[2].split(','):
    fg = forge.Forge(os.path.join(forge.GAME, arc + '.forge'))
    for e in fg.entries:
        try: d = fg.read(e)
        except Exception: continue
        inl = {oid: (fmt, w, h) for nm, oid, fmt, w, h, _ in ui_tex.inline_maps(d)}
        for c, kind in CLS.items():
            pat = struct.pack('<I', c); i = d.find(pat)
            while i >= 0:
                s = i - 9
                if s >= 0 and d[s + 8] in (0x26, 0x27):
                    ln = d[i + 4]; nm = d[i + 5:i + 5 + ln]
                    if ln > 2 and all(32 <= ch < 127 for ch in nm):
                        oid = struct.unpack_from('<Q', d, s)[0]
                        x = inl.get(oid) if kind == 'map' else None
                        out.write('%s\t%016x\t%d\t%s\t%x\t%s%s\n' % (arc, e[1], s, kind, oid, nm.decode(), '\tinline %d %d %d' % x if x else ''))
                i = d.find(pat, i + 1)
    out.flush()
