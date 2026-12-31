r"""live_props.py: objects of the game's files in a real match (src/features/props.c; the editor: live_mapedit.py): seen, solid (the hero stands on them), moved, taken
away, saved and loaded, many of them while everybody fights. Needs the PC unlocked. About 4 minutes. No keys are pressed in Windows.
Pictures and the report: build\reports\live_props*"""
import os, random, re, sys, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G
lines, ok = [], []
def say(*a):
    s = ' '.join(str(x) for x in a); print(s, flush=True); lines.append(s)
def check(c, what): ok.append(bool(c)); say('PASS' if c else 'FAIL', what)
def fighters(): return [x for x in G.cmd('fh_fighters', 0.6) if ' team ' in x]
def hero(): return [x for x in fighters() if '[BOT]' not in x][0]
def place(x): return [float(v) for v in re.search(r' at (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)', x).groups()]
def props(): return [x for x in G.cmd('fh_prop', 0.6) if re.match(r'  \d', x)]
def shot(n): G.cmd('fh_shot ' + paths.report('live_props_%s.bmp' % n).replace('\\', '/'), 0.8)
def up():
    if ' dead ' in hero(): G.cmd('fh_respawn me', 0.5); time.sleep(4)

G.start(); G.menu(); time.sleep(3)
for c in ('fh_gamemode 0', 'fh_teamsize 1 1', 'fh_teamsize 2 1'): G.cmd(c, 1)
G.match(mode='Elimination'); time.sleep(12)
start = G.log_size(); RULES = 'LightAttack StrongAttack ZoneAttack GuardBreak Throw Movement Sprint Dodge Roll'.split()
for r in RULES: G.cmd('fh_rule %s 0' % r, 0.2)
G.cmd('fh_keepround -1', 0.3)
name = hero().split('  ')[0]; g = place(hero())
def onto(obj, high, size=1, solid=1):
    """an object where the hero stands, he comes down on it from above: how much higher than the ground is he"""
    G.cmd('fh_prop add %s %.2f %.2f %.2f 0 %s %d' % (obj, g[0], g[1], g[2], size, solid), 0.4); time.sleep(2.5)
    G.cmd('fh_teleport %s %.2f %.2f %.2f' % (name, g[0], g[1], g[2] + high), 0.4); time.sleep(2.8); up()
    return place(hero())[2] - g[2]
h = onto('GEN_PRO_K_BarrelStack_01A', 2.5); check(1.2 < h < 1.5, 'he stands on a barrel, %.2f m up (it is 1.35 m high)' % h); shot('barrel')
n = props()[0].split()[0]; G.cmd('fh_prop remove ' + n, 0.4); time.sleep(1.5); z = place(hero())[2] - g[2]; check(abs(z) < 0.2, 'it is taken away: he is on the ground again (%.2f)' % z)
h = onto('GEN_PRO_N_CrateDamaged_01A', 3.2, 2); check(1.8 < h < 2.2, 'on a crate twice as big, %.2f m up' % h); G.cmd('fh_prop remove all', 0.4); time.sleep(1.5)
h = onto('GEN_PRO_K_BarrelStack_01A', 2.5, 1, 0); check(abs(h) < 0.2, 'one that is only seen: he falls through (%.2f)' % h)
G.cmd('fh_prop remove all', 0.4); time.sleep(1); h = onto('GEN_PRO_F_BarrelStack_01A', 4); check(0.4 < h < 3.8, 'a part of a map, out of the file of its section: %.2f m up' % h); G.cmd('fh_prop remove all', 0.4); time.sleep(1.5)
G.cmd('fh_prop lan 1', 0.4); h = onto('GEN_PRO_K_BarrelStack_01A', 0.1); time.sleep(3); G.cmd('fh_teleport %s %.2f %.2f %.2f' % (name, g[0], g[1], g[2] + 2.5), 0.4); time.sleep(3); h = place(hero())[2] - g[2]
check(1.2 < h < 1.5, 'the way of a LAN match, tried alone: %.2f m up' % h); G.cmd('fh_prop lan 0', 0.3)
G.cmd('fh_prop add GEN_ROC_N_CliffRock_03A', 0.5); time.sleep(2.5); a = ' '.join(G.cmd('fh_prop save live_props', 0.5)); before = [re.sub(r'^  \d+ ', '', x) for x in props()]
G.cmd('fh_prop remove all', 0.5); b = ' '.join(G.cmd('fh_prop load live_props', 0.5)); time.sleep(2.5); after = [re.sub(r'^  \d+ ', '', x) for x in props()]
check('2 object' in a and '2 object' in b and before == after, 'saved and loaded: the same two'); G.cmd('fh_prop remove all', 0.4)
# many, while they fight
for r in RULES: G.cmd('fh_rule %s -1' % r, 0.2)
G.cmd('fh_bots add 2 5', 0.4); random.seed(1); T = ['GEN_PRO_K_BarrelStack_01A', 'GEN_ROC_N_CliffRock_02A', 'GEN_STR_K_Altar_01A', 'GEN_PRO_N_CrateDamaged_01A']; most = 0
at = lambda: '%.1f %.1f %.1f' % (g[0] + random.uniform(-8, 8), g[1] + random.uniform(-8, 8), g[2] - random.uniform(0, 1))
for _ in range(3):
    for i in range(12): G.send('fh_prop add %s %s %d 1' % (random.choice(T), at(), random.randrange(360))); time.sleep(0.15)
    time.sleep(3); L = props(); most = max(most, len(L))
    for l in L: G.send('fh_prop move %s %s 45 1' % (l.split()[0], at())); time.sleep(0.12)
    time.sleep(1.5); G.cmd('fh_prop remove all', 0.5); time.sleep(1)
check(most == 12 and G.pid() and len(fighters()) >= 5, '3 times 12 objects come, move and go while %d fighters fight' % len(fighters()))
os.remove(os.path.join(G.GAME, 'FHUnchained', 'maps', 'live_props.txt'))
check(not any('! crash' in l or '! props' in l for l in G.log_since(start)), 'no crash, nothing failed')
say('RESULT: %d of %d passed' % (sum(ok), len(ok)))
open(paths.report('live_props.txt'), 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
