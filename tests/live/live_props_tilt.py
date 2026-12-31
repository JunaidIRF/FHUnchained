"""live_props_tilt.py [--running]: a tilted object is solid as it is seen (src/features/props.c). Objects are put up tilted in many ways and lines from above into the fight's world (fh_prop probe grid) must meet them where their box, tilted the
same way, is; then the hero lands on a tilted board. A match has to be on with --running. 1 minute."""
import math, os, re, sys, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fhlive as G
good = []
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
at = me(); X, Y, Z = at[0], at[1], at[2] + 60; R = math.radians
def rows(h, p, r):
    c, s, cp, sp, cr, sr = math.cos(R(h)), math.sin(R(h)), math.cos(R(p)), math.sin(R(p)), math.cos(R(r)), math.sin(R(r))
    right, front, up = (c, -s, 0), (s * cp, c * cp, sp), (-s * sp, -c * sp, cp)
    return [[right[k] * cr - up[k] * sr for k in range(3)], list(front), [up[k] * cr + right[k] * sr for k in range(3)]]
def top(lo, hi, m, x, y):                                # how high a line from above meets the box there, None = beside it
    a, b = -1e9, 1e9
    for i in range(3):
        o = x * m[i][0] + y * m[i][1] + 12 * m[i][2]; v = -m[i][2]
        if abs(v) < 1e-9:
            if o < lo[i] or o > hi[i]: return None
            continue
        t0, t1 = sorted(((lo[i] - o) / v, (hi[i] - o) / v)); a, b = max(a, t0), min(b, t1)
    return 12 - a if a <= b else None
NAME = 'GEN_PRO_S_Crate_02A'
for turn in ((0, 0, 0), (90, 0, 0), (0, 30, 0), (0, 0, 30), (40, 25, -50), (200, 90, 0), (310, -35, 120)):
    cmd('fh_prop remove all'); time.sleep(.4); p = G.log_size()
    cmd('fh_prop add %s %.2f %.2f %.2f %d 3 1 %d %d' % ((NAME, X, Y, Z) + turn)); G.wait_log(r'props: at \d+ \d+ is in the fight', 25, p); time.sleep(.6)
    p = G.log_size(); cmd('fh_prop probe grid 0.4')
    try: G.wait_log(r'props: grid y-7:', 10, p)
    except TimeoutError: check('%s %s' % (NAME, turn), 0, 'no answer'); continue
    log = G.log_since(p); m = [re.search(r'props: at \d+ \d+ is in the fight.*', l) for l in G.log_since(start)]; n = [int(l.split()[0]) for l in cmd('fh_prop') if re.match(r'  \d+ ', l)][-1]
    b = [re.search(r'box (\S+) (\S+) (\S+) to (\S+) (\S+) (\S+)', l) for l in cmd('fh_prop size %d' % n)]; b = [x for x in b if x]
    if not b: check('%s %s' % (NAME, turn), 0, 'no box'); continue
    box = [float(v) for v in b[0].groups()]; M = rows(*turn); far = bad = hits = 0
    for l in log:
        g = re.search(r'props: grid y([+-]\d+):(.*)', l)
        if not g: continue
        for ix, v in enumerate(g[2].split()):
            z = float(v.split('/')[0]); e = top(box[:3], box[3:], M, (ix - 7) * .4, int(g[1]) * .4); hits += z < 90
            if (z < 90) != (e is not None): bad += 1
            elif e is not None: far = max(far, abs(z - e))
    check('%s turned %d, tilted %d and %d: solid where it is seen' % ((NAME,) + turn), hits > 20 and bad <= 12 and far < .35, '%d lines meet it, %d at its edge differ, height at most %.2f off' % (hits, bad, far))
cmd('fh_prop remove all'); time.sleep(.5); p = G.log_size(); at = me(); M = rows(0, 20, 0); mid = [(box[k] + box[k + 3]) / 2 for k in range(3)]; off = [sum(mid[i] * M[i][k] for i in range(3)) for k in range(2)]      # (box: the crate's)
cmd('fh_prop add %s %.2f %.2f %.2f 0 3 1 20 0' % (NAME, at[0] - off[0], at[1] - off[1], at[2] + 2)); G.wait_log(r'props: at \d+ \d+ is in the fight', 25, p); time.sleep(1); cmd('fh_teleport me %.2f %.2f %.2f' % (at[0], at[1], at[2] + 6)); time.sleep(2.5); now = me()
check('the hero stands on the tilted one', now[2] > at[2] + 2, 'at %.2f, before %.2f' % (now[2], at[2]))
cmd('fh_prop remove all'); check('no crash', G.pid() and not any('! crash' in l for l in G.log_since(start)))
if '--running' not in sys.argv: G.stop()
print('RESULT: %d of %d passed' % (sum(good), len(good))); sys.exit(0 if all(good) else 1)
