r"""fhtwo_close.py: fh_closelobby (src/features/closelobby.c): A hosts and closes: B finds no way in. Open again: B comes in. Closed once more with B inside: B stays, and both play."""
import re, sys, time
import fhtwo as T, fhtwo_modes as M
A, B = T.A, T.B; bad = 0
def ck(ok, what):
    global bad; print(('PASS ' if ok else 'FAIL ') + what, flush=True); bad += not ok
def lobby(a):
    A.cmd('fh_storycoop 1'); A.cmd('fh_match Duel %s' % M.MAP); A.cmd('fh_flow HeroTactics'); T._state(A, r"to 'Team Selection'", 60, a)
if __name__ == '__main__':
    T.start(); T.leave(); print(A.cmd('fh_closelobby 1')[-1]); lobby(T._size(A)); print(A.cmd('fh_closelobby 1')[-1])
    b = T._size(B); B.cmd('fh_lan join 25'); time.sleep(32); ck('Selection' not in T.where(B), 'closed: B is not in (%s)' % (T.where(B) or 'no session'))
    B.cmd('fh_lan leave'); time.sleep(4); print(A.cmd('fh_closelobby 0')[-1]); ck(T.where(A) == 'Team Selection', 'the host is still in his lobby')
    b = T.join(); ck('Selection' in T.where(B), 'open again: B is in'); print(A.cmd('fh_closelobby 1')[-1]); time.sleep(6); ck('Selection' in T.where(B), 'closed with B inside: he stays')
    a = T._size(A) * 0; T.teams(); s = T.fight(T._size(A) - 4000, b); time.sleep(6); M.since = s; M.ok('start'); T.walks(); M.play('closed', 6); ck(not M.bad, 'both play')
    T.leave(); lobby(T._size(A)); T.join(); ck('Selection' in T.where(B), 'the next lobby is open by itself')
    T.leave(); print([l[:120] for l in open(A.LOG if hasattr(A, 'LOG') else '', encoding='utf-8', errors='replace') if '~ lobby:' in l][-6:] if hasattr(A, 'LOG') else '')
    sys.exit(bool(bad))
