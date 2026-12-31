r"""live_props_traps.py: what placed objects do to fighters (src/features/props.c): a thrown one stops at a solid object (the game's own wall lines), spikes kill him, a fire burns, ladders are
climbed, also when one is taken away under the climber. Needs the PC unlocked; no keys are pressed in Windows. About 12 minutes (with --fire only the fire, with --walls only what stops a thrown one: 4 and 9; --lan: the way of a LAN match without another PC). Pictures and the report: build\reports\live_props_traps*"""
import math, os, re, sys, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G
WALLS = '--walls' in sys.argv                                # only what a thrown one hits
FIRE = '--fire' in sys.argv or WALLS                         # only the fire, a minute after the start
lines, ok = [], []
def say(*a):
    s = ' '.join(str(x) for x in a); print(s, flush=True); lines.append(s)
def check(c, what): ok.append(bool(c)); say('PASS' if c else 'FAIL', what)
def line(team): return [x for x in G.cmd('fh_fighters', 0.5) if ' team %d ' % team in x][0]
def place(team): return [float(v) for v in re.search(r' at (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)', line(team)).groups()]
def health(team): return float(re.search(r'HP (\d+)', line(team))[1])
def shot(n): G.cmd('fh_shot ' + paths.report('live_props_traps_%s.bmp' % n).replace('\\', '/'), 0.8)
def moves(since, who): return [re.search(r'-> (.*?) \(', l)[1] for l in G.log_since(since) if who + ') ->' in l]
def alive():
    for t, w in ((1, 'me'), (2, bot)):
        if ' dead ' in line(t): G.cmd('fh_respawn ' + w, 0.4); time.sleep(4)
def put(x, y, z, who='me'): G.cmd('fh_teleport %s %.2f %.2f %.2f' % (who, x, y, z + 0.2), 0.1)

for tries in range(4):                                   # a map with room ahead: a thrown one shall meet the object, not a wall of the map behind it
    G.start(); G.menu(); time.sleep(3)
    for c in ('fh_gamemode 0', 'fh_teamsize 1 1', 'fh_teamsize 2 1'): G.cmd(c, 1)
    G.match(mode='Elimination'); time.sleep(12)
    start = G.log_size(); G.cmd('fh_keepround -1', 0.3); G.cmd('fh_prop lan 1') if '--lan' in sys.argv else 0; bot = re.search(r'\](\S+)', line(2))[1]
    g = place(1)
    put(g[0], g[1], g[2] + 70, bot); time.sleep(5)            # the bot is out of the way
    far = []                                                  # the way with the most room (fh_input walk: 0 = +y, 90 = +x)
    for d in range(0, 360, 90 if FIRE and not WALLS else 45): put(*g); time.sleep(1.2); G.send('fh_input walk %d 80' % d); time.sleep(3.2); q = place(1); far.append((math.hypot(q[0] - g[0], q[1] - g[1]) if abs(q[2] - g[2]) < 0.7 and abs((q[0] - g[0]) * math.cos(math.radians(d)) - (q[1] - g[1]) * math.sin(math.radians(d))) < .3 else 0, d))
    room, way = max(far); w = math.radians(way); ux, uy = math.sin(w), math.cos(w); say('   the most room: %.1f m to %d' % (room, way))
    if room > 5.5 or tries == 3: break
    G.stop(); time.sleep(4)
def ladder(n='05m'): G.cmd('fh_prop remove all', 0.5); time.sleep(1); G.cmd('fh_prop add GP_INT_N_Ladder%s %.2f %.2f %.2f %.1f 1 1' % (n, g[0] + 2 * ux, g[1] + 2 * uy, g[2], math.degrees(w) % 360), 0.4); time.sleep(3.5); put(g[0] + 0.7 * ux, g[1] + 0.7 * uy, g[2]); time.sleep(1.2)
def ladders():
    put(g[0], g[1], g[2] + 70, bot); time.sleep(1)
    for n, high in (('05m', 4.5), ('08m', 7.5)):
        alive() if ' dead ' in line(1) else 0
        ladder(n); p = G.log_size(); G.send('fh_input walk %d 480' % way); top = 0
        for i in range(18):
            time.sleep(0.4); top = max(top, place(1)[2] - g[2])
            if i == 1: shot('ladder' + n)
        m = moves(p, 'player'); check(top > high / 2 and any('LadderExitTop' in x for x in m), 'ladder of %s: %.1f m up, %s' % (n, top, ', '.join(x.strip() for x in m[:5]))); G.cmd('fh_input 0', 0.3); time.sleep(3)
        if ' dead ' in line(1): G.cmd('fh_respawn me', 0.4); time.sleep(4)
    ladder(); G.send('fh_input walk %d 60' % way); time.sleep(3.2); up = place(1)[2] - g[2]; G.cmd('fh_prop remove all', 0.5); time.sleep(1.5); there = len([x for x in G.cmd('fh_prop') if 'Ladder' in x])
    G.send('fh_input walk %d 480' % way); time.sleep(9); G.cmd('fh_input 0', 0.3); time.sleep(3)
    check(up > 0.8 and G.pid(), 'taken away while he is on it (%.1f m up): nothing happens to him' % up)
if not FIRE: ladders()

RULES = ('LightAttack', 'StrongAttack', 'ZoneAttack')
for r in RULES: G.cmd('fh_rule %s 0' % r, 0.2)
G.cmd('fh_input lock 1', 0.3)
AIM = [0.0]                                              # how far to the side he is after 3 m: most throws go off at a slight angle, and a tree or a crate is narrow
def throw(obj, kind, side=0, up=0, wall=True, ahead=3.0, size=1):
    """he throws the bot forward (freely about 1.4 m), the object stands 3 m ahead of him: how far does the bot get, does he hit a wall (Stagger_...), is he dead"""
    alive(); G.cmd('fh_prop remove all', 0.4); time.sleep(1)
    if 'Fence4m' in obj: side = 2                        # (its origin is at one end)
    here = G.log_size()
    if obj: G.cmd('fh_prop add %s %.2f %.2f %.2f %.1f %s %d' % (obj, g[0] + ahead * ux - (side + AIM[0]) * uy, g[1] + ahead * uy + (side + AIM[0]) * ux, g[2] + up, math.degrees(w) % 360, size, kind), 0.4); time.sleep(2.2)
    if obj:                                              # (some come out of a big map section)
        try: G.wait_log(r'props: at \d+ \d+ is in the fight', 25, here); time.sleep(.4)
        except TimeoutError: say('   %s never came' % obj); return False, False, 9.9
    if kind == 2 and obj:                                # (the middle of the game's traps is up to 2 m behind their spikes: these 2.2 m ahead of him: not every hero flies further)
        l = [x for x in G.log_since(start) if 'spikes: model' in x][-1]; v = [float(x) for x in re.findall(r'-?\d+\.\d', l.split('model')[1])]; d = 2.2 - min(v[1], v[6])
        n = re.search(r'props: (\d+) spikes', l)[1]; G.cmd('fh_prop move %s %.2f %.2f %.2f %.1f' % (n, g[0] + d * ux, g[1] + d * uy, g[2], math.degrees(w) % 360), 0.4); time.sleep(1.5)
    for _ in range(4):                                   # (the bot may dodge the guard break)
        alive(); put(*g); put(g[0] + 1.6 * ux, g[1] + 1.6 * uy, g[2], bot); time.sleep(1.0); p = G.log_size()
        G.send('fh_input guardbreak 3, wait 14, walk %d 2, guardbreak 4' % way); far = off = 0; path = []
        for i in range(5): time.sleep(0.3); q = place(2); path.append(((q[0] - g[0]) * ux + (q[1] - g[1]) * uy, (q[1] - g[1]) * ux - (q[0] - g[0]) * uy)); far = max(far, (q[0] - g[0]) * ux + (q[1] - g[1]) * uy if abs(path[-1][1] - AIM[0]) < 1.2 else 0); off = max(off, abs(path[-1][1] - AIM[0]) if i < 3 else 0)      # (not when he runs round it afterwards)
        m = moves(p, 'bot'); hit = any('Stagger' in x for x in m)
        if any('Contact_Throw' in x for x in m) and not any('Dodge' in x for x in m[:4]) and (any('Death' in x for x in m) if kind == 2 else hit and far < ahead + .5 or not obj or not wall) and not (hit and not wall and off > .8): break      # (a throw can also go past it, or at an angle into the post of a frame)
    if not obj and WALLS: AIM[0] = next((a[1] + (b[1] - a[1]) * (3 - a[0]) / (b[0] - a[0]) for a, b in zip(path, path[1:]) if a[0] < 3 <= b[0]), 0.0); say('   he flies %.2f m to the side' % AIM[0])
    say('  ', obj or 'nothing', kind, '%.1f m' % far, [x.strip() for x in m][:6]); time.sleep(1); shot('throw_%s_%d' % (obj[8:20] or 'free', kind)); return hit, ' dead ' in line(2), far
def throws():
    SP = 'GEN_PRO_N_WeaponSpikesSupport4M_01A'
    free = throw('', 0); wall = throw(SP, 1); fence = throw('GEN_STR_K_Fence4m_01A', 1)
    TRAPS = [n for n in re.findall(r'"(GP_INT_\w*Spike\w+)"', open(os.path.join(paths.SRC, 'features', 'prop_table.h')).read())]; died = {n: throw(n, 2)[1] for n in TRAPS}
    say('   thrown freely: %.1f m' % free[2]); check(wall[0] and not wall[1] and wall[2] < 2.9, 'a solid rack: he hits it like a wall (%.1f m) and lives' % wall[2])
    check(fence[0] and fence[2] < 2.9, 'a fence: he hits it too (%.1f m)' % fence[2]); check(len(died) >= 9 and all(died.values()), 'the spike traps of the game: he is dead in %d of %d %s' % (sum(died.values()), len(died), [n for n in died if not died[n]]))
def walls():
    """where an object is closed he hits a wall, where it is open he flies on (src/features/walls.c), and FHU_PROP_WALL (4) is one everywhere"""
    G.cmd('fh_prop add GEN_VEG_N_BushMedium_01A %.2f %.2f %.2f 0 1 4' % (g[0], g[1], g[2] + 60), 3); G.send('fh_prop watch 5'); time.sleep(2)      # how far it reaches: its box in the file for OfflineTool
    o = [l.split() for l in open(os.path.join(paths.GAME, 'FHUnchained', 'maps', '_running.txt')) if 'BushMedium' in l][-1]; reach = max(abs(float(v)) for v in o[-4:]); say('   the bush reaches %.2f m' % reach)
    free = throw('', 0)[2]; DOOR, WAY, BUSH = 'A02_STR_V_ArenaMainDoor_01A', 'GEN_STR_K_DoorArch3m_04A', 'GEN_VEG_N_BushMedium_01A'
    for what, a, want in (('a door', (DOOR, 1), 1), ('the same with its foot on the ground', (DOOR, 1, 0, 1.5), 1), ('a double door', ('GEN_STR_K_DoubleDoor_01A', 1), 1), ('the same 1.6 times as big', ('GEN_STR_K_DoubleDoor_01A', 1, 0, 0, True, 3.0, 1.6), 1), ('a door frame 0.8 times as big, through the middle', (WAY, 1, 0, 0, False, 3.0, 0.8), 0), ('a gate fence', ('A03_STR_S_ArenaGateFence_01A', 1), 1),
                          ('a door frame, through the middle', (WAY, 1, 0, 0, False), 0), ('its post', (WAY, 1, 1.85), 1), ('the frame as a Wall', (WAY, 4), 1), ('a tree', ('GEN_VEG_N_Cherry_02A', 1), 1), ('a crate', ('A02_PRO_V_Crate_01A', 1), 1),
                          ('a bush', (BUSH, 1, 0, 0, False), 0), ('a bush as a Wall', (BUSH, 4, 0, 0, True, 2.6 + reach), 1)):
        hit, dead, far = throw(*a); reach = a[5] if len(a) > 5 else 3.0; hit = hit and far < reach + .5; check(hit == bool(want) and not dead, '%s: %s, %.1f m (freely %.1f)' % (what, 'a wall' if hit else 'he flies on', far, free))
if WALLS:
    walls()
    for r in RULES: G.cmd('fh_rule %s -1' % r, 0.2)
    check(G.pid() and not any('! crash' in l or '! props' in l for l in G.log_since(start)), 'no crash, nothing failed'); say('RESULT: %d of %d passed' % (sum(ok), len(ok))); G.stop(); sys.exit(0 if all(ok) else 1)
if not FIRE: throws()
put(g[0], g[1], g[2] + 60, bot); time.sleep(7)          # (he may carry a shield boost of the map, which takes the fire's damage: he falls and comes back without)
alive(); G.cmd('fh_input lock 0', 0.2); G.cmd('fh_prop remove all', 0.4); G.cmd('fh_rule Movement 0', 0.2)
put(g[0] + 3 * ux, g[1] + 3 * uy, g[2], bot); G.cmd('fh_prop add GP_INT_FireDamageVolume_LargeFire %.2f %.2f %.2f 0 1 3' % (g[0] + 3 * ux, g[1] + 3 * uy, g[2]), 0.4); put(*g); a = health(2); time.sleep(3); b = health(2); shot('fire'); mine = health(1)
check(0 < a - b, 'in a fire: his health %d, 3 s later %d' % (a, b)); G.cmd('fh_prop remove all', 0.4); time.sleep(9); alive(); a = health(2); time.sleep(4); check(health(2) >= a, 'without it, when he has burned out (8 s), he keeps it (%d)' % a)
for r in RULES + ('Movement',): G.cmd('fh_rule %s -1' % r, 0.2)
check(G.pid() and not any('! crash' in l or '! props' in l for l in G.log_since(start)), 'no crash, nothing failed')
say('RESULT: %d of %d passed' % (sum(ok), len(ok)))
open(paths.report('live_props_traps.txt'), 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
