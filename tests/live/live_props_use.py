"""live_props_use.py [--running] [--quit]: placed objects one can use (src/features/proplive.c). The hero shoots with a ballista, pulls levers: one opens a pit cover, one opens a door made of any object; a ballista is taken away
while it is part of the match. --quit: at the end the match is left with them in it, and another one played (what stays behind would crash there). 4 minutes, a match has to be on with --running."""
import math, os, re, sys, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fhlive as G
from PIL import Image
good = []
def check(name, ok, more=''): good.append(bool(ok)); print('PASS' if ok else 'FAIL', name, more, flush=True)
def cmd(c, t=8):
    for _ in range(3):
        try: return G.cmd(c, t)
        except TimeoutError: pass
    return []
def quiet():                                             # the bot does nothing to him
    for r in ('LightAttack', 'StrongAttack', 'ZoneAttack', 'GuardBreak', 'Throw'): cmd('fh_rule %s 0' % r)
def match():
    quiet(); G.match(mode='Elimination'); time.sleep(3); quiet(); time.sleep(5); cmd('fh_keepround -1')
if '--running' not in sys.argv:
    G.start(); G.menu(); time.sleep(3)
    for c in ('fh_gamemode 0', 'fh_teamsize 1 1', 'fh_teamsize 2 1'): cmd(c)
    match()
else: quiet()
was = 'can be used' in ' '.join(cmd('fh_prop usable')); cmd('fh_prop usable 1'); start = G.log_size(); cmd('fh_prop remove all'); time.sleep(1)
def line(t): return [l for l in cmd('fh_fighters') if ' team %d ' % t in l][0]
def me(t=1): return [float(v) for v in re.search(r' at (\S+) (\S+) (\S+)', line(t)).groups()]
def shot(n):
    f = paths.report('live_props_use.bmp').replace('\\', '/'); G.send('fh_shot ' + f); time.sleep(.6)
    try: Image.open(f).convert('RGB').resize((960, 540)).save(paths.report('live_props_use_%s.png' % n))
    except (OSError, SyntaxError): pass
def add(name, x, y, z, turn=0, kind=6):
    p = G.log_size(); cmd('fh_prop add %s %.2f %.2f %.2f %.0f 1 %d' % (name, x, y, z, turn, kind)); l = G.wait_log(r'props: \d+ .*can be used|props: at \d+ \d+ is in the fight' if kind != 6 else r'can be used \(agent', 25, p); n = int(re.search(r'props: (?:at \d+ )?(\d+) ', l)[1]); return n
safe = []
def press(ms, wait): cmd('fh_teleport me %.2f %.2f %.2f' % (safe[0], safe[1], safe[2] + .2)); time.sleep(1.2); p = G.log_size(); G.send('fh_pad 0 0 2000 %d' % ms); time.sleep(wait); return p
def put(name, off, ms, wait):                            # where one stands to use it is where he started: there is ground. off: from the object to there. He only takes what he faces, a teleport keeps his direction: four ways
    for turn in (0, 90, 180, 270):
        c, s = math.cos(math.radians(turn)), math.sin(math.radians(turn)); at = (safe[0] - off[0] * c - off[1] * s, safe[1] - off[1] * c + off[0] * s, safe[2], turn)
        n = add(name, *at); p = press(ms, wait)
        if any('Ballista' in a or 'Lever' in a for a in moves(p)): break
        if turn < 270: cmd('fh_prop remove %d' % n); time.sleep(1)
    return n, p, at
def moves(p): return re.findall(r'movewatch: (?!\[BOT\]).*?->\s+(.*?) \(', '\n'.join(G.log_since(p)))
def bot(x, y, z):                                        # he stays there, and out of the way
    n = re.search(r'\](\S+)', line(2))[1]; cmd('fh_fighter rule %s Hold -1' % n); cmd('fh_teleport %s %.2f %.2f %.2f' % (n, x, y, z)); time.sleep(.8); cmd('fh_fighter rule %s Hold 1' % n); return n
G.send('fh_pad 0 0 0 200'); time.sleep(.5); at = me(); x, y, z = at; safe[:] = at; bot(x - 9, y, z)
b, p, at = put('GP_INT_TSGM_Ballista_PVP', (0, -1.32), 300, 3.2); shot('ballista'); G.send('fh_pad 0 0 200 400'); time.sleep(4.5); v = moves(p); shot('fired')
check('ballista: he takes it, fires and loads it again', any('Ballista' in a for a in v) and 'Fire' in v and any('Reload' in a for a in v), v); G.send('fh_pad 0 0 2000 300'); time.sleep(2.5)
v = moves(press(300, 3)); check('and once more', any('Ballista' in a for a in v), v); G.send('fh_pad 0 0 2000 300'); time.sleep(2.5)
for d in (5, 0): cmd('fh_prop move %d %.2f %.2f %.2f %.0f 1' % (b, at[0] + d, at[1], at[2], at[3])); time.sleep(2)
v = moves(press(300, 3)); print('NOTE  5 m away and back again (not finished: only told, no check):', v, flush=True)      # no check: not finished
if v: G.send('fh_pad 0 0 2000 300'); time.sleep(2.5)
cmd('fh_prop remove %d' % b); time.sleep(2); check('taken away', not any(re.match(r'  %d ' % b, l) for l in cmd('fh_prop')))
door = add('GEN_STR_K_DoorArch3m_04A', x + 6, y, z, 0, 1); l, p, at = put('GP_INT_Lever', (0, 1.32), 3200, 6.5); L = '\n'.join(G.log_since(p)); shot('gate')
check('a lever opens a door made of any object', 'the gate opens' in L and re.search(r'at \d+ %d is out' % door, L), moves(p)); time.sleep(4); p = press(3200, 7); L = '\n'.join(G.log_since(p)); check('and closes it with the next pull', 'the gate closes' in L and re.search(r'at \d+ %d is in the fight' % door, L), re.findall(r'lever \d+: \d+ -> \d+', L))
cmd('fh_prop remove all'); time.sleep(2.5); t = add('GP_INT_PitCover', x + 5, y, z); l, p, at = put('GP_INT_Lever', (0, 1.32), 3200, 5); shot('trap'); L = '\n'.join(G.log_since(p)); check('a lever finds the nearest trap by itself and is pulled', 'is pulled' in L and any('lever %d moves %d GP_INT_PitCover' % (l, t) in x for x in G.log_since(start)), moves(p))
cmd('fh_prop remove all'); time.sleep(2); p = G.log_size(); cmd('fh_prop add GP_INT_GEN_GeyserTrap %.2f %.2f %.2f 0 1 6' % (x, y + 5, z)); G.wait_log(r"can't be used: it watches an area", 25, p); time.sleep(4)
check('one that watches an area is refused, stays there, and nothing crashes', any('GeyserTrap' in l for l in cmd('fh_prop')) and G.pid() and not any('can be used (agent' in l or '! crash' in l for l in G.log_since(p)))
if '--quit' in sys.argv:
    add('GP_INT_TSGM_Ballista_PVP', x, y + 8, z); G.cmd('fh_flow QuitToMainMenu'); time.sleep(15); check('left with four of them in the match: no crash', G.pid() and not any('! crash' in a for a in G.log_since(start)))
    match(); at = me(); x, y, z = at; b = add('GP_INT_TSGM_Ballista_PVP', x, y + 4, z); check('and in the next match there is one to use again', b)
cmd('fh_prop remove all'); cmd('fh_prop usable %d' % was); time.sleep(1.5); check('he lived', ' HP 0/' not in line(1), line(1)[:60]); check('no crash', G.pid() and not any('! crash' in l for l in G.log_since(start)))
if '--running' not in sys.argv: G.stop()
print('RESULT: %d of %d passed' % (sum(good), len(good))); sys.exit(0 if all(good) else 1)
