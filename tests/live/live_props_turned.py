"""live_props_turned.py [seed]: placed objects that are turned and tilted, of all sizes, are drawn from wherever the camera looks (src/features/props.c, prop_box_put). 28 of them high above the map; from 50 places
in between the same picture is made twice: as it is, and with boxes so big that nothing is ever left out (fh_prop whole 1). They have to be the same. 2 minutes; pictures of what fails: build\\reports\\live_props_turned_*
   --running: use the match that is on, and leave it; --old: with the mistake of before (it has to fail)"""
import math, os, random, re, sys, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fhlive as G
from PIL import Image, ImageChops
SURE = ['GP_INT_N_Ladder12m', 'GP_INT_N_Ladder05m', 'A01_STR_K_DamWall_02A', 'A01_STR_K_DamWallRail_02A', 'A01_STR_K_WallModule_01A', 'W06_STR_N_WoodenWall_01A', 'GEN_STR_K_DoorArch3m_04A', 'GEN_PRO_S_Crate_02A', 'GEN_VEG_N_DeadTree_03A',
        'A01_PRO_K_ArenaThrone_01A', 'GEN_PRO_K_KnightStatueStone_01A', 'GEN_PRO_K_Barrel_01A']
seed = int(([a for a in sys.argv[1:] if a.isdigit()] or ['1'])[0]); R = random.Random(seed); good = []; OLD = 2 if '--old' in sys.argv else 0
def check(name, ok, more=''): good.append(bool(ok)); print('PASS' if ok else 'FAIL', name, more, flush=True)
def cmd(c, t=6):
    for _ in range(3):
        try: return G.cmd(c, t)
        except TimeoutError: pass
    return []
TMP = paths.report('live_props_turned_now.bmp')
def shot():
    if os.path.exists(TMP): os.remove(TMP)
    G.send('fh_shot ' + TMP.replace('\\', '/')); end = time.time() + 4
    while time.time() < end:
        try: return Image.open(TMP).convert('L').resize((960, 540)).copy()
        except (OSError, SyntaxError): time.sleep(.04)
def seen(a, b):                                          # in thousandths of the picture; a leaf that moves or an edge that flickers is none
    d = ImageChops.difference(a.resize((192, 108), Image.BOX), b.resize((192, 108), Image.BOX)).point(lambda v: 255 if v > 14 else 0); return 1000 * d.histogram()[255] / (192 * 108)
if '--running' not in sys.argv:
    G.start(); G.menu(); time.sleep(3)
    for c in ('fh_gamemode 0', 'fh_teamsize 1 1', 'fh_teamsize 2 1'): cmd(c)
    G.match(mode='Elimination'); time.sleep(8)
cmd('fh_keepround -1'); cmd('fh_respawn me'); cmd('fh_health me 100'); start = G.log_size(); cmd('fh_prop remove all')
at = [float(v) for v in re.search(r' at (\S+) (\S+) (\S+)', [l for l in cmd('fh_fighters') if ' team 1 ' in l][0]).groups()]; Z = at[2] + 90
table = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'src', 'features', 'prop_table.h'), encoding='utf-8').read()
names = SURE + R.sample([n for n in re.findall(r'"(\w+)"', table) if re.search(r'_(STR|PRO)_', n) and not re.search(r'GFX|Fire|Smoke|Light|Torch|Fog|Brasero|Flag|Banner|Water|Cloth|Lantern|Candle', n)], 16)
where = []
for i, n in enumerate(names):
    x, y, z = at[0] + (i % 7 - 3) * 14, at[1] + (i // 7 - 1.5) * 14, Z + R.uniform(-6, 6); h = R.choice((90, 180, 270, R.uniform(0, 360))); tilt = (0, 0) if i % 2 == 0 or 'Ladder' in n else (R.uniform(0, 360), R.choice((0, R.uniform(0, 360))))
    G.send('fh_prop add %s %.2f %.2f %.2f %.1f %.2f 0 %.1f %.1f' % (n, x, y, z, h, R.choice((.6, 1, 1, 2)), *tilt)); time.sleep(.12); where.append((x, y, z))
end = time.time() + 100
while time.time() < end and any('(loading)' in l for l in cmd('fh_prop')): time.sleep(1)
there = [l for l in cmd('fh_prop') if re.match(r'  \d+ ', l)]; check('they are there', len([l for l in there if 'loading' not in l and 'failed' not in l]) >= 26, '%d' % len(there))
G.send('fh_prop whole %d' % OLD); time.sleep(1); bad = 0; most = 0; t0 = time.time()
for k in range(50):
    t = R.choice(where); a = R.uniform(0, 360); d = R.uniform(4, 16); v = (t[0] + d * math.sin(math.radians(a)), t[1] + d * math.cos(math.radians(a)), t[2] + R.uniform(-3, 6), (a + 180 + R.uniform(-60, 60)) % 360, R.uniform(-35, 25))
    G.send('fh_camera %.2f %.2f %.2f %.1f %.1f' % v); time.sleep(.35); s = 1000
    for again in range(3):                               # (after a turn the eye gets used to the light first: only what differs three times counts)
        if again: time.sleep(.7)
        A = shot(); G.send('fh_prop whole 1'); time.sleep(.2); B = shot(); G.send('fh_prop whole %d' % OLD); time.sleep(.05)
        if A and B: s = min(s, seen(A, B))
        if s <= 6: break
    if not A or not B: bad += 1; print('no picture', v); continue
    most = max(most, s)
    if s > 6: bad += 1; print('  %.1f of 1000 differ, camera %s' % (s, ' '.join('%.1f' % x for x in v))); A.save(paths.report('live_props_turned_%d_is.png' % k)); B.save(paths.report('live_props_turned_%d_all.png' % k))
check('every object is drawn in all 50 pictures', not bad, 'the biggest difference %.2f of 1000, %d s' % (most, time.time() - t0))
again = [l for l in G.log_since(start) if 'made its box anew' in l]; print('the game made a box anew %d time(s)' % len(again), *again[:3], sep='\n  ')
cmd('fh_prop remove all'); cmd('fh_camera 0')
check('no crash', G.pid() and not any('! crash' in l for l in G.log_since(start)))
if '--running' not in sys.argv: G.stop()
print('RESULT: %d of %d passed' % (sum(good), len(good))); sys.exit(0 if all(good) else 1)
