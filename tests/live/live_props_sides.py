"""live_props_sides.py [part of a name ...]: placed objects of all kinds and sizes must be drawn however the camera stands (src/features/props.c, prop_box_put): their foot out of the picture to the left, right, below
and above, from near and far; put up at once in a size, or changed in the map editor's way. Every picture is compared with the same one without the object. About 4 minutes for the first, 30 s for each of the others; pictures of what fails and one
of each: build\\reports\\live_props_sides_*   --running: use the match that is on, and leave it"""
import math, os, re, sys, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fhlive as G
from PIL import Image, ImageChops
NAMES = ['A01_PRO_K_ArenaThrone_01A', 'GEN_PRO_S_Crate_02A', 'GEN_PRO_K_Barrel_01A', 'GEN_VEG_N_DeadTree_03A', 'W06_STR_N_WoodenWall_01A', 'GEN_PRO_K_KnightStatueStone_01A', 'GEN_STR_K_DoorArch3m_04A']
want = [a for a in sys.argv[1:] if a[0] != '-']; ALL = NAMES; NAMES = [n for n in NAMES if not want or any(w.lower() in n.lower() for w in want)] or want
good = []
def check(name, ok, more=''): good.append(bool(ok)); print('PASS' if ok else 'FAIL', name, more, flush=True)
def cmd(c, t=6):
    for _ in range(3):
        try: return G.cmd(c, t)
        except TimeoutError: pass
    return []
TMP = paths.report('live_props_sides_now.bmp')
def shot(view):
    cmd('fh_camera %.2f %.2f %.2f %.1f %.1f' % view); time.sleep(.3)
    if os.path.exists(TMP): os.remove(TMP)
    cmd('fh_shot ' + TMP.replace('\\', '/')); end = time.time() + 3
    while time.time() < end:
        try: return Image.open(TMP).convert('RGB').copy()
        except (OSError, SyntaxError): time.sleep(.05)
def seen(a, b):                                          # how much of the picture differs, in thousandths
    d = ImageChops.difference(a.convert('L'), b.convert('L')).point(lambda v: 255 if v > 24 else 0); w, h = d.size; return 1000 * d.histogram()[255] / (w * h)
if '--running' not in sys.argv:
    G.start(); G.menu(); time.sleep(3)
    for c in ('fh_gamemode 0', 'fh_teamsize 1 1', 'fh_teamsize 2 1'): cmd(c)
    G.match(mode='Elimination'); time.sleep(8)
cmd('fh_keepround -1'); start = G.log_size()
at = [float(v) for v in re.search(r' at (\S+) (\S+) (\S+)', [l for l in cmd('fh_fighters') if ' team 1 ' in l][0]).groups()]; Z = at[2] + 70      # high above the map: nothing else is in the way
HV = 55.8 / 2; HH = math.degrees(math.atan(math.tan(math.radians(HV)) * 16 / 9))                        # half the picture's height and width in degrees
def views(r, h):                                         # r: half its smaller width, h its height
    mid = Z + h * .5; near = max(r * 2.2, h * .8, 1.2); deg = lambda a, b: math.degrees(math.atan2(a, b)); out = max(1.0, deg(r, near) * .25); v = {}
    v['whole'] = (at[0], at[1] - 3 * max(r, h, .5), mid, 0, 0)
    v['foot left of it'] = (at[0], at[1] - near, mid, HH + out, 0)
    v['foot right of it'] = (at[0], at[1] - near, mid, 360 - HH - out, 0)
    d = max(h * .55, .6) + r; v['foot below it'] = (at[0], at[1] - d, Z + h, 0, min(80, deg(h, d) * -1 + HV + 2))
    v['from behind'] = (at[0], at[1] + near, mid, 180 + HH + out, 0)
    v['from above, foot out'] = (at[0], at[1] - near, Z + h + near, 0, max(-85, -deg(near + h, near) - HV + max(3, deg(h, near) * .4)))
    v['far'] = (at[0], at[1] - 14 * max(r, h, .5), mid, 0, 0)
    return v
def number(): return max([int(m[1]) for m in (re.match(r'  (\d+) ', l) for l in cmd('fh_prop')) if m] or [0])
for name in NAMES:
    for how, size in (('1', 1), ('3', 3), ('1 made 3 in the editor', 3), ('1 made 0.5 in the editor', .5))[1 if name != ALL[0] else 0:4 if name == ALL[0] else 2]:      # (the first in every way, the others 3 times as big)
        cmd('fh_prop remove all'); time.sleep(.3); p = G.log_size(); first = size if how in '13' else 1
        cmd('fh_prop add %s %.2f %.2f %.2f 0 %s 0' % (name, at[0], at[1], Z, first)); end = time.time() + 12; m = None
        while time.time() < end and not number(): time.sleep(.3)
        time.sleep(1.2)
        b = [re.search(r'(\S+) x (\S+) x (\S+) m', l) for l in cmd('fh_prop size %d' % number())]; b = [x for x in b if x]
        if not b: check('%s size %s' % (name, how), 0, 'not there'); continue
        w, d, h = [float(x) for x in b[0].groups()]
        if first != size:
            for s in [1 + (size - 1) * k / 6 for k in range(1, 7)]: cmd('fh_prop move %d %.2f %.2f %.2f 0 %s' % (number(), at[0], at[1], Z, s)); time.sleep(.1)
            w, d, h = w * size, d * size, h * size
        vs = views(min(w, d) / 2, h)
        if name != ALL[0]: vs = {k: vs[k] for k in ('foot left of it', 'foot below it', 'from above, foot out')}
        on = {k: shot(v) for k, v in vs.items()}; cmd('fh_prop remove all'); time.sleep(.5); bad = []; amount = []
        for k, v in vs.items():
            off = shot(v); s = seen(on[k], off); amount.append('%.0f' % s)
            if s < (.4 if k == 'far' else 2): bad.append(k)
            if s < (.4 if k == 'far' else 2) or (k == 'foot below it' and how == '3'): on[k].resize((960, 540)).save(paths.report('live_props_sides_%s_%s_%s.png' % (name, how.replace(' ', '_'), k.replace(' ', '_').replace(',', ''))))
        check('%s size %s (%.1f x %.1f x %.1f m)' % (name, how, w, d, h), not bad, ' '.join(amount) + ('  not drawn: ' + ', '.join(bad) if bad else ''))
cmd('fh_camera 0')
check('no crash', G.pid() and not any('! crash' in l for l in G.log_since(start)))
if '--running' not in sys.argv: G.stop()
print('RESULT: %d of %d passed' % (sum(good), len(good))); sys.exit(0 if all(good) else 1)
