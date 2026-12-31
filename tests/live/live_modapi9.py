r"""live_modapi9.py: the mod API's version 9 functions through their console commands, in a real Elimination match without a player: the map's boosts (list,
move, taken), rules (no feints), feats (given, used), a fallen bot brought back, everyone against everyone. Needs the PC unlocked.
Pictures and the report: build\reports\live_modapi9*"""
import os, re, sys, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G
lines, ok = [], []
def say(*a):
    s = ' '.join(str(x) for x in a); print(s, flush=True); lines.append(s)
def check(c, what): ok.append(bool(c)); say('PASS' if c else 'FAIL', what)
def one(c, t=0.6): return ' '.join(G.cmd(c, t))
def fighters(): return [x for x in G.cmd('fh_fighters', 0.5) if ' team ' in x]
def wait(f, t, step=0.4):
    end = time.time() + t
    while time.time() < end:
        if f(): return True
        time.sleep(step)
    return bool(f())
def place(x): return [float(v) for v in re.search(r' at (\S+) (\S+) (\S+)', x).groups()]
def boosts(): return [x for x in G.cmd('fh_boosts', 0.5) if ' at ' in x]
def moves(pos): return [re.search(r'-> (.*?) \(', l).group(1) for l in G.log_since(pos) if 'movewatch: ' in l and '(team 1, player)' in l and re.search(r'-> (.*?) \(', l)]

G.start(); G.menu(); time.sleep(3)
for c in ('fh_gamemode 0', 'fh_teamsize 1 1', 'fh_teamsize 2 1'): G.cmd(c, 1.5)
G.match(mode='Elimination')
start = G.log_size()
wait(lambda: len(fighters()) >= 2, 30)
G.cmd('fh_keepround -1', 0.4)
me = [x for x in fighters() if ' team 1 ' in x][0]; bot = [x for x in fighters() if ' team 2 ' in x][0]; name = re.search(r'\](\S+)', bot).group(1)
x, y, z = place(me)
# the bot falls first: nobody disturbs the rest
G.cmd('fh_teleport %s %.1f %.1f %.1f' % (name, x, y, z + 60), 1.0)
check(wait(lambda: any(' dead ' in f for f in fighters() if name in f), 12), 'the bot fell from 60 m')
wait(lambda: any('ready' in b for b in boosts()), 25)
b = boosts(); say('  ', *[s.strip()[:46] + ' |' for s in b]); check(len(b) >= 2, 'the map has boosts')
first = next((i for i, s in enumerate(b) if ' ready' in s), 0)          # (not all are there at once)
for i, (dx, dy) in enumerate(((4, 0), (0, 4), (-4, 0), (0, -4))):
    if i < len(b) and i != first: G.cmd('fh_boosts %d %.1f %.1f %.1f' % (i, x + dx, y + dy, z), 0.2)
time.sleep(2)
G.cmd('fh_shot ' + paths.report('live_modapi9_boosts.bmp').replace('\\', '/'), 0.6)
G.cmd('fh_boosts %d me' % first, 0.4)
check(wait(lambda: 'taken' in boosts()[first] and 'being' not in boosts()[first], 8), 'the one that came to the hero is taken')
# a light attack: allowed, forbidden, allowed again
def light():
    p = G.log_size(); G.cmd('fh_input light t 3', 0.3); time.sleep(2.2); return [m for m in moves(p) if 'ttack' in m]
m1 = light(); G.cmd('fh_rule LightAttack 0', 0.4); m2 = light(); G.cmd('fh_rule LightAttack -1', 0.4); m3 = light()
say('   allowed:', m1[:2], ' forbidden:', m2[:2], ' allowed again:', m3[:2])
check(m1 and not m2 and m3, 'rule LightAttack 0: no light attacks, and back')
G.cmd('fh_feat lock 1', 0.3); G.cmd('fh_feat me Campaign_Feat_Active_DamageBuff_Lvl1 1', 0.6); p = G.log_size(); G.cmd('fh_input feat 1 4', 0.3); time.sleep(1)
check(any('used feat 1' in l for l in G.log_since(p)), 'a story feat is used')
p = G.log_size(); G.cmd('fh_respawn ' + name, 0.5)
check(wait(lambda: any(' dead ' not in f for f in fighters() if name in f), 6), 'the fallen bot is back')
check(any('came back' in l for l in G.log_since(p)), 'and the game says so')
# an aimed feat goes to a place and lands there: everyone stands still and nobody attacks meanwhile (it takes a few seconds)
STILL = ('LightAttack', 'StrongAttack', 'ZoneAttack', 'GuardBreak', 'Movement', 'Dodge', 'Roll')
hp = lambda: next((int(re.search(r'HP (\d+)/', f).group(1)) for f in fighters() if name in f and ' dead ' not in f), 0)
for r in STILL: G.cmd('fh_rule %s 0' % r, 0.3)
time.sleep(4)                                         # the bot has just come back: he still walks a little
me = [f for f in fighters() if name not in f][0]; mx, my, mz = [float(v) for v in re.search(r' at (\S+) (\S+) (\S+)', me).groups()]
G.cmd('fh_teleport %s %f %f %f' % (name, mx + 5, my, mz + 0.3), 0.4); time.sleep(1)
G.cmd('fh_feat me Campaign_FeatPickup_Exotic_FireStorm 1', 0.6); time.sleep(1)
if not hp(): G.cmd('fh_respawn ' + name, 0.5); time.sleep(4); G.cmd('fh_teleport %s %f %f %f' % (name, mx + 5, my, mz + 0.3), 0.4); time.sleep(1)      # (killed in the moments before)
h = hp(); G.cmd('fh_feat place me 1 ' + name, 0.4)
check(h and wait(lambda: hp() < h - 20, 8), 'place_feat: a thrown flask hits the bot (%d -> %d)' % (h, hp()))
def fallen_up():
    n = 0
    for f in fighters():
        if ' dead ' in f: G.cmd('fh_respawn ' + ('me' if name not in f else name), 0.5); n += 1
    return n
hit = False                                           # the catapult's stone comes from the sky: not under a roof, so at up to five places (where the map had its boosts)
time.sleep(7)                                         # the fire of the flask is out
for at in [None, None] + [re.search(r' at (\S+) (\S+) (\S+)', x).groups() for x in b][:4]:
    if fallen_up(): time.sleep(4)                      # (the hero can burn in his own fire)
    if not at: G.cmd('fh_teleport me %f %f %f' % (mx, my, mz + 0.3), 0.3); G.cmd('fh_teleport %s %f %f %f' % (name, mx + 5, my, mz + 0.3), 0.4); time.sleep(1)
    if at: G.cmd('fh_teleport %s %f %f %f' % (name, float(at[0]) + 1, float(at[1]), float(at[2]) + 0.3), 0.4); time.sleep(1)
    G.cmd('fh_feat me Campaign_FeatPickup_Kunai 1', 0.4); G.cmd('fh_feat me FEAT00007_Catapult 1', 0.6); time.sleep(1); h = hp(); G.cmd('fh_feat place me 1 ' + name, 0.4)
    hit = bool(h) and wait(lambda: hp() < h - 50, 7)
    if hit: break
check(hit, 'place_feat: the catapult lands on the bot (%d -> %d)' % (h, hp()))
for r in STILL: G.cmd('fh_rule %s -1' % r, 0.3)
# FHU_EV_HIT, told by the example mod fightdemo: the hero parries by himself, then only holds the wrong side (hits) and the right one (blocks)
if os.path.exists(os.path.join(G.GAME, 'FHUnchained', 'mods', 'fightdemo.dll')):
    G.cmd('fh_killfeed 1', 0.3)
    for r in ('LightAttack', 'GuardBreak', 'Throw', 'ZoneAttack', 'Dodge'): G.cmd('fh_rule %s 0' % r, 0.2)
    def met(mode, word, t=60):
        p, end, seen = G.log_size(), time.time() + t, []
        while time.time() < end and not seen:                 # (one of them can fall or be executed meanwhile)
            if fallen_up(): time.sleep(4)
            G.cmd('fh_input lock 1', 0.4); G.cmd('fh_input parry %d' % mode, 0.4)
            wait(lambda: any('fightdemo: ' in l and word in l for l in G.log_since(p)), 10, 1)
            seen = [l[l.index('fightdemo'):][:90] for l in G.log_since(p) if 'fightdemo: ' in l and word in l]
        G.cmd('fh_input off', 0.3); say('   ', *seen[:2]); return bool(seen)
    check(met(1, ' parried [BOT]' + name), 'FHU_EV_HIT: a parry, with who parried whom')
    check(met(3, name + ' was blocked '), 'FHU_EV_HIT: a block')
    check(met(4, name + ' hit '), 'FHU_EV_HIT: a hit with its damage')
    for r in ('LightAttack', 'GuardBreak', 'Throw', 'ZoneAttack', 'Dodge'): G.cmd('fh_rule %s -1' % r, 0.2)
    G.cmd('fh_killfeed 0', 0.3)
else: say('SKIP FHU_EV_HIT: fightdemo.dll is not in FHUnchained\\mods')
check('everyone against everyone' in one('fh_ffa 1') and 'teams' in one('fh_ffa 0'), 'fh_ffa on and off')
log = G.log_since(start)
check(not any('! crash' in l for l in log), 'no crash')
for l in log:
    if re.search(r'~ boosts|~ rules|~ ffa|~ round|~ feats|used feat|brought back|came back|! crash', l) and '> fh_' not in l and '< done' not in l: lines.append('  log ' + l[:170])
say('RESULT: %d of %d passed' % (sum(ok), len(ok)))
open(paths.report('live_modapi9.txt'), 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
