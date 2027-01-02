r"""fhtwo_diffver.py: fh_allowdiffver (src/features/diffver.c): the second game has another version.dll (a few bytes more at its end: another checksum). It is refused and told
why; with fh_allowdiffver 1 on the host it comes in; the same version comes in without it."""
import os, re, sys, time
import fhtwo as T, fhtwo_modes as M
A, B = T.A, T.B; bad = 0
def ck(ok, what):
    global bad; print(('PASS ' if ok else 'FAIL ') + what, flush=True); bad += not ok
def host():
    a = T._size(A); A.cmd('fh_storycoop 1'); A.cmd('fh_match Duel %s' % M.MAP); A.cmd('fh_flow HeroTactics'); T._state(A, r"to 'Team Selection'", 60, a)
def said(g, pos, rx): return [l[:170] for l in g.log_since(pos) if re.search(rx, l)]
def try_join(secs=25):
    b, pb, pa = T._size(B), B.log_size(), A.log_size(); B.cmd('fh_lan join %d' % secs); t = time.time()
    while time.time() - t < secs + 8 and 'Selection' not in T.where(B): time.sleep(1)
    return 'Selection' in T.where(B), said(A, pa, r'~ lobby:')[:2], said(B, pb, r'! The host has|another version')[:2]
if __name__ == '__main__':
    if not B.pid():
        T.install(); dll = os.path.join(B.GAME, 'version.dll')
        with open(dll, 'ab') as f: f.write(b'another version')
        T.install = lambda: None                            # (start() would put the same one there again)
    T.start(); was = A.cmd('fh_allowdiffver')[-1]; print(was); A.cmd('fh_allowdiffver 0'); B.cmd('fh_allowdiffver 0')
    try:
        host(); r = try_join(); print(r); ck(not r[0], 'another version: refused'); ck(bool(r[1]), 'the host says so'); ck(bool(r[2]), 'the other one is told why'); ck(T.where(A) == 'Team Selection', 'the host is still in his lobby')
        B.cmd('fh_lan leave'); time.sleep(4); print(A.cmd('fh_allowdiffver 1')[-1])
        for _ in range(3):
            r = try_join()
            if r[0]: break
            B.cmd('fh_lan leave'); time.sleep(4)
        print(r); ck(r[0], 'fh_allowdiffver 1: he comes in')
    finally:
        A.cmd('fh_allowdiffver ' + ('1' if was.startswith('fh_allowdiffver 1') else '0')); T.leave()
    sys.exit(bool(bad))
