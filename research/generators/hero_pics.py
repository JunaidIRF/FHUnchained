r"""hero_pics.py: the game's own pictures of each hero (default body), read from the running game (read only) -> src/overlay/hero_pics.h"""
import os, re, sys
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhmem
m = fhmem.Game(); B = m.base; NULL = B + 0x03E85DF8
hid = {int(i, 16): n for i, n in re.findall(r'\{ (0x[0-9A-F]{8}), "(\w+)" \}', open(os.path.join(paths.REPO, 'src', 'features', 'mixlooks.c'), encoding='utf-8').read())}
def obj(h): f = m.d(h + 0xC); return m.q(h) if not (f >> 26 & 1) and f >> 28 & 1 else 0
def tex(p):
    for o in (0, 8):
        h = m.q(p + o)
        try:
            if h and h != NULL and m.q(h + 0x10): return m.q(h + 0x10)
        except Exception: pass
    return 0
hs = m.q(B + 0x0436A660); arr = m.q(hs + 0xD8); rows = []
for i in range(m.d(hs + 0xE0) & 0x3FFF):
    hh = m.q(arr + 8 * i); n = hid.get(m.q(hh + 0x10)); hero = obj(hh)
    if not n or not hero: continue
    a = obj(m.q(hero + 0x58)); rows.append((n, tex(a + 0x2F0), tex(a + 0x340)))
rows.sort(); print(len(rows), 'char', sum(bool(r[1]) for r in rows), 'half', sum(bool(r[2]) for r in rows))
if len(sys.argv) > 1 and sys.argv[1] == 'write':
    with open(os.path.join(paths.REPO, 'src', 'overlay', 'hero_pics.h'), 'w', newline='\n') as f:
        f.write('/* made by research/generators/hero_pics.py write: the ids of the game\'s own pictures of each hero: figure (512 x 540), half body */\n'
                'static const struct { const char *hero; uint64_t figure, half; } g_hero_pics[] = {\n')
        for r in rows: f.write('    { "%s", %dULL, %dULL },\n' % r)
        f.write('};\n')
for r in rows: print(*r)
