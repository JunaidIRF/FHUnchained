"""live_props_walk.py: the hero walks into objects from the side (starts the game itself, about 10 minutes): he stops where he walks straight into one, turns along it when he comes at an angle, and is
never thrown back or stuck between two speeds (src/features/props.c, hook_Step)."""
import math, os, re, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fhlive as G

good = []
def check(name, ok, more=''):
    good.append(bool(ok)); print('%s  %s  %s' % ('PASS' if ok else 'FAIL', name, more), flush=True)
def fighter(team): return [l for l in G.cmd('fh_fighters', .4) if ' team %d ' % team in l][0]
def me(): return [float(v) for v in re.search(r' at (\S+) (\S+) (\S+)', fighter(1)).groups()]
way = 0
def walk(ticks='45', wait=2.4): G.send('fh_input walk %d %s' % (way, ticks)); time.sleep(wait); return me()
def back(): G.cmd('fh_prop remove all', .2); G.cmd('fh_teleport me %.2f %.2f %.2f' % tuple(home)); time.sleep(1.3)
def add(name, at, turn, scale='1'): G.cmd('fh_prop add %s %.2f %.2f %.2f %.0f %s 1' % (name, at[0], at[1], home[2], turn, scale), .2); time.sleep(3)

for tries in range(6):                                   # a map with room ahead and to both sides of the start (walk: 0 = +y, 90 = +x)
    G.start(); G.menu(); time.sleep(3)
    for c in ('fh_gamemode 0', 'fh_teamsize 1 1', 'fh_teamsize 2 1'): G.cmd(c)
    G.match(mode='Elimination'); time.sleep(10); G.cmd('fh_keepround -1'); start = G.log_size()
    a = me(); G.cmd('fh_teleport %s %.1f %.1f %.1f' % (re.search(r'\](\S+)', fighter(2))[1], a[0], a[1] + 3, a[2] + 70)); time.sleep(6)
    if ' dead ' in fighter(1): G.cmd('fh_respawn me'); time.sleep(4)
    home = me(); room = {}
    for way in range(0, 360, 45): back(); q = walk('80', 3.4); d = math.hypot(q[0] - home[0], q[1] - home[1]); room[way] = d if abs(q[2] - home[2]) < .9 and abs((q[0] - home[0]) * math.cos(math.radians(way)) - (q[1] - home[1]) * math.sin(math.radians(way))) < .25 else 0      # (not along a wall of the map)
    most, way = max((min(room[w], room[(w + 45) % 360], room[(w - 45) % 360]), w) for w in room); print('   room: %.1f m' % most, flush=True)
    if most > 4: break
    if tries < 5: G.stop(); time.sleep(3)
back(); q = walk(); d = (q[0] - home[0], q[1] - home[1]); free = math.hypot(*d)
check('he walks %.1f m without an object' % free, free > 2.8)
u = (d[0] / free, d[1] / free); right = (u[1], -u[0]); way = round(math.degrees(math.atan2(*u))) % 360
# straight into them; Fence4m's origin is at one end
for name, turn, scale, side in (('A01_STR_N_CathedralSideFence_01A', 0, '1', 0), ('A01_STR_N_CathedralSideFence_01A', 90, '1', 0), ('F04_PRO_V_CrateTreasure_01A', 0, '1.5', 0),
                                ('GEN_STR_K_Fence4m_01A', 0, '1', 1.9), ('GEN_PRO_C_Crates_01A', 0, '1', 0)):
    back(); add(name, (home[0] + u[0] * 2.6 - right[0] * side, home[1] + u[1] * 2.6 - right[1] * side), way + turn, scale); b = me(); q = walk()
    f = (q[0] - b[0]) * u[0] + (q[1] - b[1]) * u[1]; check('%s, turned %d: stops him after %.1f m' % (name, turn, f), f < 2.5)
# measured walls (walls.c): through a door frame, not through a door, up some stairs (from one of their two ends)
for name, open_, size in (('GEN_STR_K_DoorArch3m_04A', 1, '1'), ('GEN_STR_K_DoubleDoor_01A', 0, '1'), ('GEN_STR_K_DoorArch3m_04A', 1, '1.5'), ('GEN_STR_K_DoubleDoor_01A', 0, '1.5')):
    back(); add(name, (home[0] + u[0] * 2, home[1] + u[1] * 2), way, size); b = me(); q = walk()
    f = (q[0] - b[0]) * u[0] + (q[1] - b[1]) * u[1]; check('%s, size %s: %s' % (name, size, 'he walks through' if open_ else 'he does not get through'), f > 3.3 if open_ else f < 2.4, '%.1f m of %.1f' % (f, free))
up = []
for turn in (0, 90, 180, 270):
    back(); add('F05_STR_C_StairsStones1x4_01A_HCOL', (home[0] + u[0] * 3, home[1] + u[1] * 3), way + turn, '1'); b = me(); pos = G.log_size()
    G.cmd('fh_prop probe step 60', .1); walk('50', 2.4); G.cmd('fh_prop probe step 0', .1)      # (1 m high: every step he makes, at the end he is down again behind them)
    up.append(max([float(z) - b[2] for z in re.findall(r'step at \S+ \S+ (-?[\d.]+),', ' '.join(G.log_since(pos)))] or [0]))
check('some stairs: up from one side, not from the others', max(up) > .7 and sorted(up)[-2] < .5, ' '.join('%.1f' % x for x in up) + ' m up')
# at an angle: how far he gets along it (the game's own wall lines round the object turn him, or props.c, hook_Step: its steps are counted too)
for name, side in (('GEN_STR_K_Fence4m_01A', 2), ('A01_STR_N_CathedralSideFence_01A', 0), ('F04_PRO_V_CrateTreasure_01A', 0)):
    for angle in ((30, 60, 75) if 'Crate' in name else (30, 45, 60)):      # (45 degrees is straight at the crate's corner: there he stops, as on the map)
        back(); w = math.radians(way + angle); d = (math.sin(w), math.cos(w)); b = me()
        add(name, (b[0] + u[0] * 2 - d[0] * side, b[1] + u[1] * 2 - d[1] * side), way + angle - (0 if 'Cathedral' in name else 90)); pos = G.log_size()
        G.cmd('fh_prop probe step 60', .1); q = walk('50', 2.6); G.cmd('fh_prop probe step 0', .1)
        m = (q[0] - b[0], q[1] - b[1]); along = m[0] * d[0] + m[1] * d[1]; into = abs(m[0] * d[1] - m[1] * d[0])       # d: the way the side runs, he comes at <angle> to it from 2 m; past its end he goes on the way he walks
        P = [tuple(map(float, x)) for x in re.findall(r'step at (\S+) (\S+) ', ' '.join(l for l in G.log_since(pos)))]; go = [(x[0] - b[0]) * d[0] + (x[1] - b[1]) * d[1] for x in P]
        back_ = sum(y < x - .015 for x, y in zip(go, go[1:]))                        # steps in which he goes back
        text = ' '.join(l for l in G.log_since(pos) if 'step at' in l)
        steps = [tuple(map(float, m)) for m in re.findall(r'speed (\S+) (\S+) -> (\S+) (\S+)', text)]
        turned = [s for s in steps if abs(s[0] - s[2]) + abs(s[1] - s[3]) > .05]
        thrown = [s for s in turned if s[0] * s[2] + s[1] * s[3] < -.5 * math.hypot(s[0], s[1]) * math.hypot(s[2], s[3])]   # (a little back is right: round a post of the fence)
        stuck = sum(math.hypot(s[2], s[3]) < .1 for s in turned)
        speeds = [(math.hypot(s[2], s[3]), (math.degrees(math.atan2(s[2], s[3])) - way + 180) % 360 - 180) for s in turned]
        jumps = sum(abs(x[1] - y[1]) > 25 or abs(x[0] - y[0]) > 1 for x, y in zip(speeds, speeds[1:]))
        check('%s at %d degrees: along it, not caught' % (name, angle), along > 1.5 and into < 2 * math.sin(math.radians(angle)) + (2.5 if 'Crate' in name else 1.2 if along > 3 else .1) and back_ < 3 and not thrown and stuck < 4,
              '%.1f m along, %.1f m towards it, %d of %d steps back; %d turned here, %d jumps, %d stuck: %s' % (along, into, back_, len(P), len(turned), jumps, stuck, ' '.join('%.1f/%.0f' % s for s in speeds[::max(1, len(speeds) // 8)])))
G.cmd('fh_prop remove all', .2)
check('no crash', G.pid() and not any('! crash' in l for l in G.log_since(start)))
print('RESULT: %d of %d passed' % (sum(good), len(good)))
sys.exit(0 if all(good) and len(good) == 21 else 1)
