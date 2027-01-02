r"""fhtwo_react.py: "react" on a LAN with two players who do what they are told (fhtwo.py): every hero's right heavy is Black Prior's all-block counter (slowed
down), with what only he does when hit. B counters, A hits him in it: B has to flip A, on both PCs, and no step may differ."""
import json, os, re, sys, time
import fhtwo as T, fhtwo_modes as M
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
A, B = T.A, T.B
D = json.load(open(os.path.join(paths.DATA, 'movedb.json'), encoding='utf-8')); DB = D['moves']
FLIP = {int(k, 16) for k, v in DB.items() if v['g'] == 'Melee_Counter_Success'}
ENTRY, ACTIVE = 'd35488d0', 0xd3548f2b
SUB = {int(i, 16) & 0x3FFFFFF: DB[i]['n'] for h in D['heroes'] if h['name'] == 'Black Prior' for i in h['own'] if i in DB}
def nm(v):
    if v >> 60 != 0xC: return DB.get('%x' % v, {}).get('n', '%x' % v)
    s = v >> 34 & 0x3FFFFFF; return 'copy(%s)' % (SUB.get(s, '%x' % s) if s else 'itself')
def file(react):
    L = []
    for h in D['heroes']:
        for i in h['own']:
            if DB.get(i, {}).get('n') == 'Attack_RH_Strike' and DB[i]['g'] == 'Attack_RH_Strike':
                c = 0xC << 60 | int(i, 16); L += ['copy %x %s%s' % (c, ENTRY, react), 'replace %s %x' % (i, c), 'move %x speed 25' % (c | (ACTIVE & 0x3FFFFFF) << 34)]
    return L
class Moves:
    """the moves of both fighters as one PC sees them (fh_movelog watch writes the last 40, the newest first)"""
    def __init__(s, g): s.p = os.path.join(g.GAME, 'FHUnchained', 'save', 'last_moves.txt'); s.g = g; g.send('fh_movelog watch 120'); time.sleep(.5); s.old = s.read()
    def read(s): return [l.rstrip().split('|') for l in open(s.p, encoding='utf-8', errors='replace') if '|' in l] if os.path.exists(s.p) else []
    def new(s):
        s.g.send('fh_movelog watch 120')
        n = s.read(); k = next(k for k in range(len(n) + 1) if n[k:] == s.old[:len(n) - k]); s.old = n
        return [(x[2], int(x[0], 16)) for x in n[:k][::-1]]
if __name__ == '__main__':
    bad = 0; T.start(); f = os.path.join(A.GAME, 'FHUnchained', 'movesets', 'zz_lan_test.txt')
    try:
        for react in ('', ' react'):
            open(f, 'w').write('\n'.join(file(react)) + '\n'); pa, pb = A.log_size(), B.log_size(); print(react or 'without', A.cmd('fh_move reload')[-1][:120]); time.sleep(4)
            M.match('Duel', 'fh_mods clear'); A.cmd('fh_timer 900'); A.cmd('fh_move reactlog 80'); B.cmd('fh_move reactlog 80')
            va, vb = Moves(A), Moves(B); flips = stood = 0
            for k in range(14):
                print('   ', A.cmd('fh_teleport me to Second')[-1][:90] if k < 1 else '', end=''); k and A.cmd('fh_teleport me to Second')
                for g, x in ((A, -100), (B, 100)): g.send('fh_pad 0 0 0 900 255 0 %d 0' % x)                      # guard mode, the side of the attack
                time.sleep(.8); va.new(); vb.new(); d = (-.3, -.1, .1, .25, .4, .55, .7)[k % 7]                      # B's counter that long after A's heavy
                one, two = ((B, 100), (A, -100)) if d < 0 else ((A, -100), (B, 100))
                one[0].send('fh_pad 0 0 0 350 255 255 %d 0' % one[1]); time.sleep(abs(d)); two[0].send('fh_pad 0 0 0 350 255 255 %d 0' % two[1]); time.sleep(3.5)
                na, nb = va.new(), vb.new(); mb = [v for w, v in na if 'Second' in w]
                stood += any(v >> 60 == 0xC and v >> 34 & 0x3FFFFFF for v in mb); flips += any(v in FLIP for v in mb)
                print('%5.2f' % d, ' '.join('%s:%s' % ('b' if 'Second' in w else 'a', nm(v)) for w, v in na)[:260], '' if na == nb else '\n      (the other PC: %s)' % ' '.join('%s:%s' % ('b' if 'Second' in w else 'a', nm(v)) for w, v in nb)[:200], flush=True)
                M.ok('%s %d' % (react or 'without', k))
                if not M.lines(A): time.sleep(8)
            print('   stood %d, flips %d' % (stood, flips)); ok = (flips > 0) == bool(react) and stood > 0; print('PASS' if ok else 'FAIL', react or 'without'); bad += not ok
            for _ in range(20):                       # (between two rounds nobody stands there for a moment)
                if M.lines(A) and M.lines(B): break
                time.sleep(1)
            M.same('fighters', M.heads(A), M.heads(B))
            for g in (A, B): print('\n'.join('      ' + l[:190] for l in g.log_since(pa if g is A else pb) if 'react:' in l or 'private cop' in l or '! moves' in l)[:2600])
    finally:
        if os.path.exists(f): os.remove(f)
        print('differences:', T.differences()[-5:] or 'none', 'notes:', M.bad)
    sys.exit(bool(bad or M.bad))
