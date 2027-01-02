r"""fhtwo_teams.py [size]: the team selection with bigger teams (src/features/teamsel.c): two games, Elimination with fh_teamsize <size> for both teams. Both are put into
team 1, then 2; what the page knew and a picture of it on each PC (build\reports\teams_A.bmp, teams_B.bmp)."""
import os, re, sys, time
import fhtwo as T, fhtwo_modes as M
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
A, B = T.A, T.B; size = int((sys.argv[1:] or ['6'])[0])
def log(g, pos, rx): return [l[:200] for l in g.log_since(pos) if re.search(rx, l)]
if __name__ == '__main__':
    T.start(); T.leave(); pa, pb = A.log_size(), B.log_size()
    for c in ('fh_gamemode 0', 'fh_teamsize 1 %d' % size, 'fh_teamsize 2 %d' % size): print(A.cmd(c)[-1])
    a = T._size(A); A.cmd('fh_storycoop 1'); A.cmd('fh_match TeamLastManStanding %s' % M.MAP); A.cmd('fh_flow HeroTactics'); T._state(A, r"to 'Team Selection'", 60, a)
    b = T.join(); time.sleep(4)
    for g, n, p in ((A, 'A', pa), (B, 'B', pb)):
        g.cmd('fh_shot ' + os.path.join(paths.REPORTS, 'teams_%s.bmp' % n)); print(n, '\n   '.join(log(g, p, r'~ teams:|settings: team')))
    for t in (1, 2):
        for g in (A, B): print(g.cmd('fh_lan pick %d' % t)[-1]); time.sleep(1.5)
        with open(A.GAMELOG, 'rb') as f: print(re.findall(r"(Assigning PlayerId:\S+ to team \d|was denied[^\r\n]*)", f.read().decode('utf-8', 'replace')[-60000:])[-3:])
    for g in (B, A): g.cmd('fh_lan leave'); time.sleep(3)
