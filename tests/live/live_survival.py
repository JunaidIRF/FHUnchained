r"""live_survival.py: the survival example mod (examples/survival) in a real Elimination match, without a player and without keys or the mouse: the
hero's own feats are locked, wave 1 falls (fh_survival killall) and the round goes on, the shop sells the story's feats (fh_survival buy), the enemy
that was there from the start comes back for wave 2, the boosts come near, a bought feat is used (fh_input feat), waves 5, 10 and 15 bring bosses, dying ends the round, the next round is a new run.
Needs the PC unlocked and survival.dll in FHUnchained\mods. About 5 minutes, most of it loading. Report: build\reports\live_survival.txt"""
import os, re, sys, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G
lines, ok = [], []
def say(*a):
    s = ' '.join(str(x) for x in a); print(s, flush=True); lines.append(s)
def check(c, what): ok.append(bool(c)); say('PASS' if c else 'FAIL', what)
def one(c, t=0.6): return ' '.join(G.cmd(c, t))
def status(): return one('fh_survival')
def fighters(): return [x for x in G.cmd('fh_fighters', 0.5) if ' team ' in x]
def enemies(): return [x for x in fighters() if ' team 2 ' in x]
def wait(f, t, step=0.5):
    end = time.time() + t
    while time.time() < end:
        try:
            if f(): return True
        except TimeoutError: pass                      # (a command file can get lost)
        time.sleep(step)
    return bool(f())
def shot(n): G.cmd('fh_shot ' + paths.report('survival_%s.bmp' % n).replace('\\', '/'), 0.6)      # the game's own picture
def place(x): return [float(v) for v in re.search(r' at (\S+) (\S+) (\S+)', x).groups()]
def dist(a, b): return sum((p - q) ** 2 for p, q in zip(a, b)) ** 0.5

if '--running' not in sys.argv:                        # the game is already in the match (started like below)
    G.start(); G.menu(); time.sleep(3)
    for c in ('fh_gamemode survival', 'fh_teamsize 1 1', 'fh_teamsize 2 1', 'fh_survival safe 1'): G.cmd(c, 1.5)
    G.match(mode='Elimination')
pos = G.log_size()
check(wait(lambda: 'wave 1,' in status() and len(enemies()) == 2, 40), 'wave 1: two enemies')
s = one('fh_feat slots'); say('  ', s[:200])
check('slots' in s and '*' not in s and re.search(r'1 +\w', s), 'the hero has his own feats and all are locked')
me = [x for x in fighters() if ' team 1 ' in x][0]
b = [x for x in G.cmd('fh_boosts', 0.6) if ' at ' in x]
say('  ', *[x.strip()[:60] for x in b])
check(b and min(dist(place(x), place(me)) for x in b) < 50, 'the boosts are near')
shot('wave')
G.cmd('fh_survival killall', 0.5)
check(wait(lambda: 'shop' in status(), 15), 'all enemies down, the round goes on, the shop is open')
G.cmd('fh_survival points 500', 0.4)
say('  ', one('fh_survival offers')[:200]); shot('shop')
for i in (1, 2, 3): G.cmd('fh_survival buy %d' % i, 0.7)
s = one('fh_feat slots'); say('  ', s[:200])
check(s.count('*') == 3, 'three feats bought and unlocked, the others still locked')
G.cmd('fh_survival next', 0.4)
check(wait(lambda: len([x for x in enemies() if ' dead ' not in x]) == 3, 20), 'wave 2: three enemies up')
check(not [x for x in enemies() if ' dead ' in x], 'nobody of them lies there dead')
shot('wave2')
p2 = G.log_size()                                     # one without a target or a condition, over the first one
G.cmd('fh_feat me Campaign_Feat_Active_Shield_Lvl1 1', 0.6); used = []
for k in range(3):                                    # it has an animation, and an enemy can hit him out of it
    if any('used feat' in l for l in used): break
    G.cmd('fh_input feat 1 4', 0.2); time.sleep(1.5)
    used = [l for l in G.log_since(p2) if 'used feat' in l or 'was refused' in l]
say('  ', *[l[15:110] for l in used[:4]])
check(any('used feat' in l for l in used), 'a story feat with a button is used')
bosses = lambda: [x.split('  ')[0] for x in enemies() if '[BOT]' not in x and ' dead ' not in x]
for n, want in ((5, 1), (10, 1), (15, 2)):            # boss waves: one of the arcade's bosses, two every fifteenth
    G.cmd('fh_survival killall', 0.5)
    if not wait(lambda: 'shop' in status(), 60): say('  ', status())
    G.cmd('fh_survival wave %d' % n, 0.3); G.cmd('fh_survival next', 0.4)
    good = wait(lambda: len(bosses()) >= want, 40)
    say('  ', status()[:120], '|', *bosses())
    check(good, 'wave %d: %d boss%s' % (n, want, 'es' if want > 1 else ''))
    time.sleep(6); shot('boss%d' % n)
G.cmd('fh_survival safe 0', 0.5)
check(wait(lambda: 'over' in status(), 90, 2), 'the hero dies: the run is over')
check(wait(lambda: any('round end' in l for l in G.log_since(pos)), 10), 'and the round ends')
G.cmd('fh_survival safe 1', 0.5)                      # the match's next round is a new run
check(wait(lambda: 'wave 1,' in status(), 60, 1), 'the next round starts a new run')
time.sleep(12); e = enemies(); s = one('fh_feat slots'); say('  ', status()[:110], '|', len(e), 'enemies |', s[:170])
check(len(e) == 2 and '*' not in s and ' 0 points' in status(), 'with two enemies, no points and the own feats locked')
log = G.log_since(pos)
check(not any('! crash' in l for l in log), 'no crash')
for l in log:
    if re.search(r'survival|~ bots|~ boosts|~ round|gets .* in slot|was refused|brought back|! crash', l): lines.append('  log ' + l[:180])
say('RESULT: %d of %d passed' % (sum(ok), len(ok)))
open(paths.report('live_survival.txt'), 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
