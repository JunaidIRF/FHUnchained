"""live_props_ice.py [--running] [name]: a placed object that breaks under who stands on it (src/features/propbreak.c): the hero stands on it, falls after 12 seconds, it is gone for 10 seconds and there again. The ice of the
game's Ice Brawlers, and a board. Pictures of the stages: build\\reports\\live_props_ice_*.png. 80 seconds for each. A match has to be on with --running."""
import os, re, sys, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fhlive as G
from PIL import Image
good = []; NAMES = [a for a in sys.argv[1:] if a[0] != '-'] or ['GP_INT_C02_BreakableIce_Patch_02A', 'H03_STR_N_Floor_01A']
def check(name, ok, more=''): good.append(bool(ok)); print('PASS' if ok else 'FAIL', name, more, flush=True)
def cmd(c, t=8):
    for _ in range(3):
        try: return G.cmd(c, t)
        except TimeoutError: pass
    return []
if '--running' not in sys.argv:
    G.start(); G.menu(); time.sleep(3)
    for c in ('fh_gamemode 0', 'fh_teamsize 1 1', 'fh_teamsize 2 1'): cmd(c)
    G.match(mode='Elimination'); time.sleep(8)
cmd('fh_keepround -1'); start = G.log_size(); cmd('fh_prop remove all'); time.sleep(.5)
def me(): return [float(v) for v in re.search(r' at (\S+) (\S+) (\S+)', [l for l in cmd('fh_fighters') if ' team 1 ' in l][0]).groups()]
def shot(name):
    t = paths.report('live_props_ice.bmp').replace('\\', '/'); G.send('fh_shot ' + t); time.sleep(.5)
    try: Image.open(t).convert('RGB').resize((960, 540)).save(paths.report('live_props_ice_%s.png' % name))
    except (OSError, SyntaxError): pass
at = me()
for name in NAMES:
    cmd('fh_prop remove all'); time.sleep(.5); H = at[2] + 4; p = G.log_size()
    cmd('fh_prop add %s %.2f %.2f %.2f 0 1 5' % (name, at[0], at[1], H)); G.wait_log(r'props: at \d+ \d+ is in the fight', 30, p); time.sleep(1)
    n = int([l.split()[0] for l in cmd('fh_prop') if re.match(r'  \d+ ', l)][-1]); b = [m for m in (re.search(r'box (\S+) (\S+) (\S+) to (\S+) (\S+) (\S+)', l) for l in cmd('fh_prop size %d' % n)) if m]; box = [float(v) for v in b[0].groups()]
    x, y = at[0] + (box[0] + box[3]) / 2, at[1] + (box[1] + box[4]) / 2; s = max(box[3] - box[0], box[4] - box[1])
    cmd('fh_camera %.1f %.1f %.1f 0 -30' % (x, y - s * 1.1, H + s * .75)); cmd('fh_teleport me %.2f %.2f %.2f' % (x, y, H + max(box[5], 0) + .4)); time.sleep(.5); t0 = time.time(); on = me(); fell = 0; shots = 0
    while time.time() - t0 < 22:
        z = me()[2]; t = time.time() - t0
        if t > shots * 3: shot('%s_%02d' % (name[:24], t)); shots += 1
        if z < on[2] - 1: fell = t; break
    check('%s: he stands on it' % name, on[2] > H - 1.2, 'at %.2f, it is at %.2f' % (on[2], H))
    check('%s: it breaks under him after 12 s' % name, 10 < fell < 15.5, '%.1f s' % fell); shot('%s_broken' % name[:24]); time.sleep(2); shot('%s_gone' % name[:24])
    check('%s: broken' % name, any('broken' in l for l in cmd('fh_prop')))
    cmd('fh_health me 100'); G.wait_log(r'whole again', 14, p); L = G.log_since(p); sec = lambda l: sum(float(v) * w for v, w in zip(re.match(r'\[(\d+):(\d+):([\d.]+)', l).groups(), (3600, 60, 1)))
    ev = {w: sec([l for l in L if w in l][-1]) for w in (' breaks', 'is out', 'whole again')}; check('%s: there again after 10 s' % name, 9.9 < ev['whole again'] - ev['is out'] < 10.6, '%.1f s' % (ev['whole again'] - ev['is out'])); time.sleep(.6); shot('%s_again' % name[:24])
    cmd('fh_teleport me %.2f %.2f %.2f' % (x, y, H + max(box[5], 0) + .4)); time.sleep(1.5); z = me()[2]; check('%s: he stands on it again' % name, abs(z - on[2]) < .6, 'at %.2f' % z)
cmd('fh_camera 0'); cmd('fh_prop remove all'); check('no crash', G.pid() and not any('! crash' in l for l in G.log_since(start)))
if '--running' not in sys.argv: G.stop()
print('RESULT: %d of %d passed' % (sum(good), len(good))); sys.exit(0 if all(good) else 1)
