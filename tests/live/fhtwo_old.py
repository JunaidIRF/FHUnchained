r"""fhtwo_old.py [rounds | late]: fh_oldmoves and fh_npcmoves on a LAN (src/features/oldmoves.c). Two Wardens: one has the launch moves, then the guardian's; the other today's, then the launch's. Both PCs must do the same
fight, and both must really use the other set. FHTWO_LAG="70 40"."""
import os, re, sys, time
import fhtwo as T, fhtwo_modes as M
A, B = T.A, T.B
def used(g):
    p = g.log_size(); g.cmd('fh_oldmoves'); time.sleep(.3); m = [x[1] for l in g.log_since(p) if (x := re.search(r'\((\d+) decisions', l))]; return int(m[-1]) if m else None
def heroes(g, n):
    with open(os.path.join(g.GAME, 'FHUnchained', 'save', 'profile.txt'), encoding='utf-8') as f: was = re.search(r'"LastPlayedCharacter":"(\d+)"', f.read())[1]
    M.out(g, 'fh_match hero %s' % n); return was
def part(what, a, b):
    """a, b: what each types before the match; who of them has other moves"""
    print('== ' + what, flush=True); T.leave(); pos = {g: g.log_size() for g in (A, B)}
    for g, c in ((A, a), (B, b)): M.out(g, c)
    time.sleep(2); M.match('Elimination'); M.out(A, 'fh_timer 900'); M.out(A, 'fh_keepround -1'); M.play('before', 4)
    want = [n for n, c in ((T.player(A), a), (T.player(B), b)) if not c.endswith(' 0')]
    for g in (A, B):
        for n in want: g.wait_log(r'oldmoves: LAN: %s .* are here' % re.escape(n), 230, since=pos[g])
    time.sleep(6); M.ok('loaded'); u0 = {g: used(g) for g in (A, B)}; M.play(what, 22); u1 = {g: used(g) for g in (A, B)}
    print('   decisions from other sets:', {('A' if g is A else 'B'): (u0[g], u1[g]) for g in u0}, [l.split('] ', 1)[1][:130] for g in (A, B) for l in g.log_since(pos[g]) if 'oldmoves:' in l or 'moveset: ON' in l or 'moves: ON' in l][-8:], flush=True)
    for g in (A, B):
        if want and not (isinstance(u1[g], int) and u1[g] > u0[g] + 50): M.bad.append('%s: no decisions from the other set on %s' % (what, 'AB'[g is B]))
        if not want and u1[g] != u0[g]: M.bad.append('%s: other moves without being asked' % what)
def rounds():
    """both fall and come back, and a new round begins: the other moves are there again"""
    print('== falling, coming back, a new round', flush=True); T.leave(); M.out(A, 'fh_oldmoves 1'); M.out(B, 'fh_oldmoves 1'); M.match('Elimination', sizes=(2, 2)); M.out(A, 'fh_timer 900'); time.sleep(20); M.play('before', 4); M.out(A, 'fh_keepround -1')
    for who in (T.player(A), T.player(B)): M.out(A, 'fh_fighter kill ' + who); M.play('%s fell' % who, 4); M.out(A, 'fh_respawn ' + who); u = [used(g) for g in (A, B)]; M.play('%s is back' % who, 8); print('   decisions:', u, [used(g) for g in (A, B)], flush=True)
    M.out(A, 'fh_keepround 0'); M.out(A, 'fh_fighter win 1'); time.sleep(16); M.ok('a new round'); u = [used(g) for g in (A, B)]; M.play('the next round', 12); v = [used(g) for g in (A, B)]; print('   decisions:', u, v, flush=True)
    if v[0] < u[0] + 40 or v[1] < u[1] + 40: M.bad.append('the next round: hardly any decision from the other set')
def late():
    """A plays with the launch moves already when B comes in"""
    print('== B comes in the middle', flush=True); T.leave(); M.out(A, 'fh_oldmoves 1'); M.out(B, 'fh_oldmoves 0'); [M.out(A, c) for c in ('fh_gamemode 0', 'fh_teamsize 1 2', 'fh_teamsize 2 2', 'fh_storycoop 1', 'fh_match Dominion %s' % M.MAP)]
    a = T._size(A); A.cmd('fh_flow HeroTactics'); T._state(A, r"to 'Team Selection'", 60, a); time.sleep(3); A.cmd('fh_lan team 1'); T._state(A, r"to 'Character Selection'", 240, a); time.sleep(10); A.send('!charsel'); T._state(A, r"to 'Gameplay - Game - In Match'", 240, a)
    pos = B.log_size(); time.sleep(45); print('   A plays:', used(A), flush=True); b = T.join(); time.sleep(6); B.cmd('fh_lan team'); T._state(B, r"to 'Character Selection'", 120, b); time.sleep(8); B.send('!charsel'); T._state(B, r"to 'Gameplay - Game - In Match'", 240, b)
    M.since = (T._size(A), T._size(B)); time.sleep(5); u = [used(g) for g in (A, B)]; M.play('both in', 20); v = [used(g) for g in (A, B)]
    print('   decisions:', u, v, [l.split('] ', 1)[1][:130] for l in B.log_since(pos) if 'oldmoves: ' in l][-4:], flush=True); v[1] > u[1] + 30 or M.bad.append('B does not use the other set')
if __name__ == '__main__':
    T.start(); T.leave(); was = {g: heroes(g, 1163852963) for g in (A, B)}
    try:
        rounds() if 'rounds' in sys.argv else late() if 'late' in sys.argv else part('A has the launch moves', 'fh_oldmoves 1', 'fh_oldmoves 0')
        if len(sys.argv) < 2: part('both, B as the guardian', 'fh_oldmoves 1', 'fh_npcmoves guardian'); B.cmd('fh_npcmoves 0'); part('nobody any more', 'fh_oldmoves 0', 'fh_oldmoves 0')
    except Exception as e: M.bad.append('%s: %s' % (type(e).__name__, str(e)[:200]))
    finally:
        for g in (A, B):
            if g.pid(): g.cmd('fh_oldmoves 0'); g.cmd('fh_npcmoves 0'); g.cmd('fh_match hero ' + was[g])
        T.leave()
    print('RESULT:', 'all the same' if not M.bad else 'not good: %s' % M.bad); sys.exit(bool(M.bad))
