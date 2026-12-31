r"""live_undodgeable.py (read only): src/moves/movedodge.c's conditions against the running game: for every loaded attack of movedb.json with a dodge window, would the
blue glow be added? With an "undodgeable" edit in effect it also shows that move's effect list."""
import collections, json, os, re, sys
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhmem
src = open(os.path.join(paths.REPO, 'src', 'moves', 'movedodge.c'), encoding='utf-8').read()
K = {n: int(v, 16) for n, v in re.findall(r'#define (MD_\w+)\s+(0x[0-9A-Fa-f]+)', src)}
m = fhmem.Game(); db = json.load(open(os.path.join(paths.DATA, 'movedb.json'), encoding='utf-8'))['moves']
vt = lambda o: m.q(o) - m.base if o else 0
C = collections.Counter(); glow = []
for i, ads in m.move_nodes().items():
    mv = db.get('%x' % i)
    if not mv or 'undodgeable' not in mv: continue
    n = ads[0]; p, c = m.array(n + 0x2F8); why = 'no effect list' if not c else 'no entry to copy'; has = False
    for k in range(min(c, 120)):
        t = m.q(p + 8 * k)
        if vt(t) != K['MD_VT_TIMING'] or m.q(t + 0x18) != n: why = 'other timing type'; continue
        s = m.q(t + 0x20)
        if vt(s) != K['MD_VT_SELECT'] or m.d(s + 8) != K['MD_SEL_CUSTOM']: continue
        d = m.q(s + 0x18)
        if vt(d) != K['MD_VT_DESCR']: continue
        o = m.q(m.q(d + 8)); why = 'ok'
        if o and m.q(o + 0x18) == K['MD_FX_ID']: has = True
    tp, tc = m.array(n + 0x418); tags = [m.d(m.q(tp + 8 * k) + 0x20) for k in range(min(tc, 64))]
    C[(mv['undodgeable'], why)] += 1
    if has or 63 in tags: glow.append((hex(i), mv['n'], 'own' if mv['undodgeable'] else 'edit', 'glow' if has else 'NO GLOW', tags))
print('attacks (undodgeable in the game, can the glow be added):', dict(C))
for g in glow: print(*g)
