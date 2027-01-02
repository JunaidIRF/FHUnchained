r"""fhtwo_story.py [hero A] [hero B] [mission ...]: a story mission for two on a LAN (fh_storycoop 1). First as it is, then with a hero of one's own for each player (fh_storyhero, src/features/storyhero.c). A mission is
"<file id>:<order id>" (the list: research of 2027-01-01). Both must come into the fight, move and attack, and calculate the same. FHTWO_LAG="70 40"."""
import os, re, sys, time
import fhtwo as T, fhtwo_modes as M, paths
from PIL import Image
A, B = T.A, T.B
ONLY = 'only' in sys.argv; sys.argv = [x for x in sys.argv if x != 'only']      # only: not first with the mission's own heroes
EXITS = 'exits' in sys.argv; sys.argv = [x for x in sys.argv if x != 'exits']   # exits: only the other ways out of the waiting room
ME, HE = (sys.argv[1:3] + ['Raider', 'Orochi'][len(sys.argv[1:3]):])[:2]
MISSIONS = sys.argv[3:] or ['fa871a73b0f89eba:4c5143a0']
WAIT = 8
def ck(ok, what):
    print('  ', 'PASS' if ok else 'FAIL', what, flush=True)
    if not ok: M.bad.append(what)
def shot(g, name):
    f = paths.report('fhtwo_story.bmp').replace('\\', '/'); g.send('fh_shot ' + f); time.sleep(.9); Image.open(f).convert('RGB').resize((960, 540)).save(paths.report('storywait_%s.png' % name))
def order(g, m):
    f, o = m.split(':')
    for _ in range(30):
        r = g.cmd('fh_flow order %s %s' % (f, o))
        if any('(0 = started)' in l for l in r): return r
        time.sleep(2)
    raise Exception('the mission does not start: %s' % r)
def mission(m, a, b):
    print('== %s: A %s, B %s' % (m, a, b), flush=True); T.leave(); pos = {g: g.log_size() for g in (A, B)}
    for g, h in ((A, a), (B, b)): M.out(g, 'fh_storyhero ' + h)
    M.out(A, 'fh_storycoop 1'); sa, sb = T._size(A), None; print('  ', order(A, m)[-1:]); T._state(A, r"to 'Team Selection'", 60, sa); time.sleep(WAIT)
    ck(T.where(A) == 'Team Selection', 'the host waits (%d s)' % WAIT); shot(A, 'alone'); sb = T.join(); time.sleep(4)      # (the waiting room, src/features/storywait.c)
    ck(T.where(A) == T.where(B) == 'Team Selection', 'both are in the waiting room'); room = [' '.join(g.cmd('fh_storycoop')) for g in (A, B)]; ck(all(T.player(x) in r for r in room for x in (A, B)), 'both know who is there: %s' % room)
    shot(A, 'host'); shot(B, 'joined'); A.cmd('fh_uikey enter'); time.sleep(3); ck(T.where(A) != 'Team Selection' and T.where(B) != 'Team Selection', 'Enter on the host: it goes on for both')
    print('   in the lobby:', T.where(A), '|', T.where(B), flush=True); since = (T._size(A), T._size(B))
    for g in (A, B): g.send('!charsel')
    for g, n in ((A, since[0]), (B, since[1])): T._state(g, r"to 'Gameplay - Game - In Match'", 240, n)
    for t in range(4):                            # what of the feats is loaded on each PC (a missing one makes the PCs differ)
        for g in (A, B): print('   %d %s: %s | %s' % (t, 'AB'[g is B], g.cmd('fh_feat list')[-1:], [l[:120] for l in g.cmd('fh_feat slots')][-6:]), flush=True)
        time.sleep(2.5)
    M.since = since; M.ok('start')
    for g in (A, B):
        print('   %s:' % 'AB'[g is B], [l[:110] for l in g.cmd('fh_fighters', 5) if ' team 1 ' in l], [l.split('] ', 1)[1][:170] for l in g.log_since(pos[g]) if 'storyhero:' in l][-4:], flush=True)
        if (a if g is A else b) != '0' and not any('storyhero: agent' in l for l in g.log_since(pos[g])): M.bad.append('%s: not his own hero (%s)' % ('AB'[g is B], m))
        f = paths.report('fhtwo_story.bmp').replace('\\', '/'); g.send('fh_shot ' + f); time.sleep(.9); Image.open(f).convert('RGB').resize((960, 540)).save(paths.report('fhtwo_story_%s_%s.png' % (m[-4:], (a if g is A else b) + '_' + 'AB'[g is B])))
    T.walks(); M.play('mission', 16)
def until(f, s=25):
    t = time.time()
    while time.time() - t < s:
        if f(): return True
        time.sleep(1)
    return bool(f())
def exits(m):                                     # the other ways out of the waiting room
    menu = lambda g: lambda: T.where(g) in ('', 'None')
    def room(): since = T._size(A); order(A, m); T._state(A, r"to 'Team Selection'", 60, since); time.sleep(4)
    print('== the ways out', flush=True); T.leave(); M.out(A, 'fh_storycoop 1')
    room(); A.cmd('fh_uikey down'); time.sleep(.5); A.cmd('fh_uikey enter'); ck(until(menu(A)), 'the host: Back to the menu'); time.sleep(12)
    room(); T.join(); time.sleep(4); B.cmd('fh_uikey enter'); ck(until(menu(B)), 'the other one: Leave'); time.sleep(3)
    r = ' '.join(A.cmd('fh_storycoop')); ck(T.where(A) == 'Team Selection' and T.player(A) in r and T.player(B) not in r, 'the host still waits, alone: ' + r[-60:])
    since = T._size(A); M.out(A, 'fh_storycoop start'); ck(bool(T._state(A, r"to 'Gameplay - Game - In Match'", 120, since)), 'the host starts alone'); ck(A.cmd('fh_overlay') is not None and 'Waiting room' not in ' '.join(A.cmd('fh_storycoop')), 'no waiting room any more'); A.cmd('fh_overlay')
    T.leave(); M.match('Duel'); print('   a normal match after it was played', flush=True)
if __name__ == '__main__':
    T.start()
    try:
        if EXITS: exits(MISSIONS[0]); MISSIONS = []
        for m in MISSIONS:
            if not ONLY: mission(m, '0', '0')
            mission(m, ME, HE)
    except Exception as e: M.bad.append('%s: %s' % (type(e).__name__, str(e)[:200]))
    finally:
        for g in (A, B):
            if g.pid(): g.cmd('fh_storyhero 0'); g.cmd('fh_storycoop 0')
        T.leave()
    print('RESULT:', 'all the same' if not M.bad else 'not good: %s' % M.bad); sys.exit(bool(M.bad))
