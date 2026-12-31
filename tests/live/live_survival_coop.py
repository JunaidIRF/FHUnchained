r"""live_survival_coop.py: survival (examples/survival) for two players in a real Elimination match, unattended: the second one is a bot of the team
(fh_survival mates 1), everything the host does for him is the same as for a player on another PC. One pool of points, own feats, more enemies, waiting for each other, 3 2 1 before the wave,
one falls and comes back after the wave with his feats, both fall = the run is over. The messages between two PCs are in tests\unit\test_survival_lan.c.
Needs the PC unlocked and survival.dll in FHUnchained\mods. About 5 minutes. Report: build\reports\live_survival_coop.txt"""
import os, re, sys, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G
lines, ok = [], []
def say(*a):
    s = ' '.join(str(x) for x in a); print(s, flush=True); lines.append(s)
def check(c, what): ok.append(bool(c)); say('PASS' if c else 'FAIL', what)
def one(c, t=0.6): return ' '.join(G.cmd(c, t))
def status(): return one('fh_survival')
def seats(): return [x for x in G.cmd('fh_survival players') if re.match(r'\d ', x)]
def fighters(team): return [x for x in G.cmd('fh_fighters', 0.5) if ' team %d ' % team in x]
def wait(f, t, step=0.5):
    end = time.time() + t
    while time.time() < end:
        try:
            if f(): return True
        except TimeoutError: pass                      # (a command file can get lost)
        time.sleep(step)
    return bool(f())
def shot(n): G.cmd('fh_shot ' + paths.report('survival_%s.bmp' % n).replace('\\', '/'), 0.6)      # the game's own picture
if '--running' not in sys.argv:
    G.start(); G.menu(); time.sleep(3)
    for c in ('fh_gamemode survival', 'fh_teamsize 1 2', 'fh_teamsize 2 1', 'fh_survival mates 1', 'fh_survival safe 1'): G.cmd(c, 1.5)
    G.match(mode='Elimination')
pos = G.log_size()
check(wait(lambda: 'wave 1,' in status() and len(seats()) == 2, 60), 'a run with two players')
say('  ', status(), *seats())
check('0/3' in status(), 'wave 1 has three enemies instead of two')
mate = re.match(r'2 (.*): \d+ points', seats()[1]).group(1)
wait(lambda: len(fighters(2)) == 3, 40)
G.cmd('fh_survival killall')
check(wait(lambda: 'shop' in status(), 20), 'all enemies down: the shop')
G.cmd('fh_survival points 300')
say('  ', one('fh_survival offers 1')[:150], '|', one('fh_survival offers 2')[:150])
before = [int(re.search(r': (\d+) points', x).group(1)) for x in seats()]
for i in (1, 2): G.cmd('fh_survival buy %d 2' % i); time.sleep(0.5)
time.sleep(1.5)
after = [int(re.search(r': (\d+) points', x).group(1)) for x in seats()]
m, me = one('fh_feat slots ' + mate), one('fh_feat slots')
say('  ', before, after, m[:180])
check(m.count('*') == 2 and '*' not in me, 'player 2 bought two feats, player 1 none')
check(before[0] == before[1] and after[0] == after[1] < before[0], 'both have the same points, and what player 2 bought is paid from them')
G.cmd('fh_survival ready 2'); time.sleep(2)
check('shop' in status() and 'ready' in seats()[1], 'player 2 is ready: the shop stays open for player 1')
shot('clear'); G.cmd('fh_survival ready 1', .1); t0 = time.time(); shot('count'); s = status()      # (pictures: "0:27", then "2" or "1" at the top)
check('shop' in s or time.time() - t0 > 3, 'both ready: counted down first')
check(wait(lambda: 'wave 2,' in status(), 6), 'then wave 2')
wait(lambda: len([x for x in fighters(2) if ' dead ' not in x]) >= 4, 30)
shot('coop')
G.cmd('fh_survival fall 2')
check(wait(lambda: 'down' in seats()[1], 8), 'player 2 falls'); time.sleep(3); shot('coop_fallen')
check('wave 2,' in status() and 'over' not in status(), 'the run goes on')
G.cmd('fh_survival killall')
check(wait(lambda: 'shop' in status(), 20), 'wave 2 cleared by player 1')
check(wait(lambda: 'down' not in seats()[1] and ' dead ' not in [x for x in fighters(1) if mate in x][0], 12), 'player 2 is back')
time.sleep(5); m = one('fh_feat slots ' + mate); say('  ', m[:180])
check(m.count('*') == 2, 'with his two feats')
t = time.time(); G.cmd('fh_survival ready 1')
check(wait(lambda: 'wave 3,' in status(), 45), 'only player 1 is ready: wave 3 comes'); say('   after %.0f s' % (time.time() - t))
check(time.time() - t > 20, 'after half a minute')
time.sleep(8); G.cmd('fh_survival fall 1'); time.sleep(4)
check('wave 3,' in status() and 'over' not in status(), 'player 1 (the host) falls: the run goes on')
G.cmd('fh_survival fall 2')
check(wait(lambda: 'over' in status(), 10), 'both are down: the run is over')
check(wait(lambda: any('round end' in l for l in G.log_since(pos)), 15), 'the round ends')
check(wait(lambda: 'wave 1,' in status() and len(seats()) == 2, 60, 1), 'the next round starts a new run for both')
time.sleep(8); say('  ', status(), *seats()); m = one('fh_feat slots ' + mate); say('  ', m[:180])
check('*' not in m and all(': 0 points' in x for x in seats()), 'without points, the own feats locked')
log = G.log_since(pos)
check(not any('! crash' in l for l in log), 'no crash')
for l in log:
    if re.search(r'survival|~ bots|~ round|gets .* in slot|brought back|! ', l): lines.append('  log ' + l[:180])
say('RESULT: %d of %d passed' % (sum(ok), len(ok)))
open(paths.report('live_survival_coop.txt'), 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
