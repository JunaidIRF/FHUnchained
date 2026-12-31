r"""looks_models.py [hero | all | table]: (table writes src/features/looks_whole.h: the skins that are one model)
 for each hero skin: its parts' model ids with their names in the game files, the ornament override (read only, running game)."""
import os, re, sys
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhmem
m = fhmem.Game(); B = m.base; NULL = B + 0x03E85DF8
hid = {int(i, 16): n for i, n in re.findall(r'\{ (0x[0-9A-F]{8}), "(\w+)" \}', open(os.path.join(paths.REPO, 'src', 'features', 'mixlooks.c'), encoding='utf-8').read())}
names, where, files = {}, {}, {}
for l in open(os.path.join(paths.OUT, 'objects_all.tsv'), encoding='utf-8', errors='replace'):
    r = l.rstrip('\n').split('\t')
    if len(r) < 5: continue
    try: i = int(r[3], 16)
    except ValueError: continue
    if r[2] in ('Entity', 'GameplayActorCostumeDescriptor', 'GameplayActorOrnamentDescriptor', 'GameplayActorArmorPartCollectionDescriptor'): names.setdefault(i, r[2][:14] + ' ' + r[4]); where.setdefault(i, (r[0], r[1]))
    if r[2] in ('Mesh', 'Entity', 'MotionClothPackage', 'FX'): files.setdefault((r[0], r[1]), []).append((r[2], r[4]))
def obj(h): f = m.d(h + 0xC); return m.q(h) if not (f >> 26 & 1) and f >> 28 & 1 else 0
def hid_(p): h = m.q(p); return 0 if not h or h == NULL else m.q(h + 0x10)
hs = m.q(B + 0x0436A660); arr = m.q(hs + 0xD8); only = sys.argv[1] if len(sys.argv) > 1 else ''; TABLE = only == 'table'; only = 'all' if TABLE else only; rows = []
for i in range(m.d(hs + 0xE0) & 0x3FFF):
    hh = m.q(arr + 8 * i); nm = hid.get(m.q(hh + 0x10)); hero = obj(hh)
    if not nm or not hero or (only != "all" and only not in nm): continue
    pa = m.q(hero + 0x60)
    for k in range(m.d(hero + 0x68) & 0x3FFF):
        pk = obj(m.q(pa + 8 * k))
        if not pk: continue
        n = m.d(pk + 0x128) & 0x3FFF; ca = m.q(pk + 0x120) if n else 0
        for j in range(n):
            h = m.q(ca + 8 * j); c = obj(h)
            if not c or (not m.d(c + 0x818) and only != "all"): continue
            if TABLE:                            # parts: piece -> (id, has a mesh for male, for female; None = no model at all for that body)
                ps = {}
                for q in range(3):
                    ph = m.q(m.q(c + 0x160) + 8 * q); o = obj(ph); bs = []
                    for off in (0x140, 0x148):
                        e = hid_(o + off); bs.append(None if not e else any(a == 'Mesh' for a, b in files.get(where.get(e), [])))
                    ps[m.d(o + 0x28) - 6] = (m.q(ph + 0x10), bs)
                if any(False in ps[p][1] for p in ps):
                    full = [p for p in (1, 0, 2) if False not in ps[p][1]]
                    if not full: print('NO PIECE WITH A MODEL', names.get(m.q(h + 0x10)), ps); continue
                    rows.append((ps[full[0]][0], full[0], [ps[p][0] for p in range(3)], names.get(m.q(h + 0x10), '?')[15:]))
                continue
            print('\n', names.get(m.q(h + 0x10)), 'flags %x' % m.d(c + 0x60), 'ornament', names.get(hid_(c + 0x68 + 0x4D8), hid_(c + 0x68 + 0x4D8)))
            for q in range(3):
                o = obj(m.q(m.q(c + 0x160) + 8 * q))
                for lab, off in (('male', 0x140), ('female', 0x148)):
                    e = hid_(o + off)
                    print('   ', {6: 'helm ', 7: 'chest', 8: 'arms '}[m.d(o + 0x28)], lab.ljust(6), '%x' % e, names.get(e, '?') if e else '-', where.get(e, ''), '; '.join(sorted({a + ' ' + b for a, b in files.get(where.get(e), []) if a != 'Entity'}))[:400])

if TABLE:
    with open(os.path.join(paths.REPO, 'src', 'features', 'looks_whole.h'), 'w', newline='\n') as f:
        f.write('/* made by research/generators/looks_models.py table: the hero skins that are ONE model. carrier = the piece that has it (0 helmet, 1 chest,\n'
                ' * 2 arms), part = the look ids of the skin\'s three pieces; the other two are empty (a head or body would just vanish) */\n'
                'struct ml_whole_t { uint8_t carrier; uint64_t part[3]; };\nstatic const struct ml_whole_t g_ml_whole[] = {\n')
        for cid, c, ps, n in rows: f.write('    { %d, { %dULL, %dULL, %dULL } },   /* %s */\n' % (c, ps[0], ps[1], ps[2], n))
        f.write('};\n')
    print(len(rows), 'whole skins', {c: sum(r[1] == c for r in rows) for c in range(3)})
