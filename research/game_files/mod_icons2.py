import sys, os, struct, json
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import forge
names = {}
for line in open(os.path.join(paths.DUMPS, 'ui_tex_catalog.txt')):
    f = line.rstrip('\n').split('\t')
    if f[3] == 'spec': names[int(f[4], 16)] = f[5]
s = open(os.path.join(paths.DATA, 'arcade_builder_data.js'), encoding='utf-8').read()
mods = [m for m in json.loads(s[s.index('{'):s.rindex('}') + 1])['modifiers'] if not m['internal']]
want = {struct.pack('<Q', int(m['id'])): m['name'] for m in mods if m['name'] in sys.argv[1].split(',')}
MK = struct.pack('<I', 0xb84fc8d1)
seen = set()
for arc in ('gamedatapc_00', 'gamedatapc_01', 'gameobjectpc_00', 'gameobjectpc_01'):
    fg = forge.Forge(os.path.join(forge.GAME, arc + '.forge'))
    for e in fg.entries:
        try: d = fg.read(e)
        except Exception: continue
        for p, n in want.items():
            if n in seen: continue
            i = d.find(p)
            while i >= 0:
                if i + 9 <= len(d) and d[i + 8] in (0x26, 0x27):
                    ln = d[i + 13]; nm = d[i + 14:i + 14 + ln]
                    refs = []; j = d.find(MK, i)
                    while 0 <= j < i + 6000 and len(refs) < 8:
                        v = struct.unpack_from('<Q', d, j + 4)[0]; refs.append(names.get(v, '?%x' % v).replace('UI_HUD_Adventure_Modifier_', '')); j = d.find(MK, j + 1)
                    print('%-22s %s %016x %d %s | %s' % (n, arc, e[1], i, nm, ' '.join(refs)), flush=True); seen.add(n); break
                i = d.find(p, i + 1)
