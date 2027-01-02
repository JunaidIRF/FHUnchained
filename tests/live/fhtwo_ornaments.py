r"""fhtwo_ornaments.py: ornaments of Mixed looks with two games on a LAN (src/features/ornaments.c): each player's own, moved ones and the extra ones have to stand on both PCs with the same values, also
when one is changed while the fight runs, and after Mixed looks is switched off on the host. Pictures: build/reports/orn_lan_<PC>_<fighter>.png. FHTWO_LAG="70 40"."""
import os, re, sys, time
import fhtwo as T, fhtwo_modes as M, paths
from PIL import Image
A, B = T.A, T.B; bad = M.bad
def ck(ok, what):
    print('  ', 'PASS' if ok else 'FAIL', what, flush=True)
    if not ok: bad.append(what)
def now(g): return sorted(l.strip() for l in g.cmd('fh_ornament now') if re.match(r'\s+[0-9a-f]{6,} ', l))
def shot(g, who, name):
    p = [float(v) for v in re.search(r' at (\S+) (\S+) (\S+)', [l for l in g.cmd('fh_fighters', 5) if l.split('  team')[0].strip() == who][0]).groups()]; ims = []
    for dx, dy, hd in ((0, -1.4, 0), (0, 1.4, 180)):
        g.cmd('fh_camera %.2f %.2f %.2f %d -4' % (p[0] + dx, p[1] + dy, p[2] + 1.75, hd)); time.sleep(.7); f = paths.report('orn_lan.bmp').replace('\\', '/'); g.send('fh_shot ' + f); time.sleep(1); ims.append(Image.open(f).convert('RGB').resize((800, 450)))
    o = Image.new('RGB', (1600, 450)); o.paste(ims[0], (0, 0)); o.paste(ims[1], (800, 0)); g.cmd('fh_camera 0'); o.save(paths.report('orn_lan_%s.png' % name))
SET = {A: ['Warden 1 id 36', 'Warden 1 size 130', 'Warden 2 id 126', 'Warden 2 z 150', 'Warden 2 turn 40', 'Warden helmet size 110'], B: ['Warden 1 id 414', 'Warden 1 size 70', 'Warden 1 x -60', 'Warden 3 id 200', 'Warden helmet z 30']}
if __name__ == '__main__':
    INI = {g: os.path.join(g.GAME, 'FHUnchained', 'save', 'ornaments.ini') for g in (A, B)}; keep = {g: open(f, 'rb').read() if os.path.exists(f) else None for g, f in INI.items()}
    T.start(); was = {g: g.cmd('fh_looks')[-1:] for g in (A, B)}
    try:
        M.out(A, 'fh_looks 1'); M.out(B, 'fh_looks 1')
        for g, L in SET.items(): [g.cmd('fh_ornament ' + s) for s in L]; g.cmd('fh_match hero 1141287975')
        M.match('Duel'); [A.cmd('fh_rule %s 0' % r) for r in ('AllowMovement', 'AllowLightAttack', 'AllowStrongAttack', 'AllowGuardBreak')]; time.sleep(2)
        a, b = now(A), now(B); print('   A:', *a, sep='\n      '); print('   B:', *b, sep='\n      ', flush=True)
        ck(len(a) == 6, 'two extra ornaments and a changed helmet for each of the two players'); ck(a == b, 'both PCs have the same')
        for g, n in ((A, 'A'), (B, 'B')): [shot(g, T.player(w), n + '_' + 'AB'[w is B]) for w in (A, B)]
        A.cmd('fh_ornament Warden 1 size 250'); A.cmd('fh_ornament Warden 1 y 100'); B.cmd('fh_ornament Warden 3 off'); A.cmd('fh_ornament Warden helmet size 125'); B.cmd('fh_ornament Warden helmet reset'); time.sleep(4)
        a, b = now(A), now(B); print('   A:', *a, sep='\n      '); ck(any('250' in l for l in a) and any('helmet' in l and '125' in l for l in a) and len(a) == 4 and a == b, 'changed in the fight: both PCs follow'); shot(B, T.player(A), 'B_A_changed')
        M.ok('ornaments'); A.cmd('fh_looks 0'); time.sleep(4); a, b = now(A), now(B); ck(a == b == [], 'Mixed looks off on the host: gone on both (%d, %d)' % (len(a), len(b))); A.cmd('fh_looks 1'); time.sleep(4); ck(now(A) == now(B) != [], 'on again: back on both')
        [A.cmd('fh_rule %s 1' % r) for r in ('AllowMovement', 'AllowLightAttack', 'AllowStrongAttack', 'AllowGuardBreak')]; M.play('fight', 8)
    except Exception as e: bad.append('%s: %s' % (type(e).__name__, str(e)[:200]))
    finally:
        for g in (A, B):
            if g.pid(): g.cmd('fh_looks %d' % ('fh_looks 1' in ' '.join(was[g])))
            if keep[g] is None: os.path.exists(INI[g]) and os.remove(INI[g])
            else: open(INI[g], 'wb').write(keep[g])
            if g.pid(): g.cmd('fh_ornament reload')
        T.leave()
    print('RESULT:', 'all the same' if not bad else 'not good: %s' % bad); sys.exit(bool(bad))
