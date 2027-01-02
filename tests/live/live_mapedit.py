r"""live_mapedit.py: the map editor (examples/mapedit) and the functions of API version 10 behind it (camera, trace, mouse) in a real match. Starts the game itself (--running: uses the match that is on), about 4 minutes; mapedit.dll in
FHUnchained\mods. Nothing is pressed in Windows: fh_uikey only reaches the overlay. Pictures: build\reports\live_mapedit*"""
import math, os, re, sys, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fhlive as G

good = []
def check(name, ok, more=''): good.append(bool(ok)); print('PASS' if ok else 'FAIL', name, more, flush=True)
def shot(n): G.cmd('fh_shot ' + paths.report('live_mapedit_%s.bmp' % n).replace('\\', '/'), .8)
def key(k, ms=80, wait=.35): G.send('fh_uikey %s %d' % (k, ms)); time.sleep(ms / 1000 + wait)
def props(): return {int(m[1]): (m[2], float(m[3]), float(m[4]), float(m[5]), float(m[6]), float(m[7])) for m in
                     (re.match(r'  (\d+) (\S+) at (\S+) (\S+) (\S+), heading (\S+), size ([\d.]+)', l) for l in G.cmd('fh_prop', .5)) if m}
def camera(): return [float(x) for x in re.findall(r'-?\d+\.\d+', G.cmd('fh_camera', .4)[-1])]      # x y z heading pitch fov
def far(a, b): return math.dist(a[:3], b[:3])

if '--running' not in sys.argv:
    G.start(); G.menu(); time.sleep(3)
    for c in ('fh_gamemode 0', 'fh_teamsize 1 1', 'fh_teamsize 2 1'): G.cmd(c)
    G.match(mode='Elimination'); time.sleep(10)
start = G.log_size(); G.cmd('fh_keepround -1'); G.cmd('fh_rule Movement 0')
a = camera(); G.cmd('fh_camera %.2f %.2f %.2f 90 -20' % (a[0], a[1], a[2] + 8)); time.sleep(.5); b = camera()
check('a camera of its own: 8 m higher, to the east', abs(b[2] - a[2] - 8) < .1 and abs(b[3] - 90) < .5 and abs(b[4] + 20) < .5, b)
G.cmd('fh_camera 0'); time.sleep(.5); check('and the game has it back', far(camera(), a) < 3)
m = re.match(r'fh_prop parts: (\d+), near you: (\S+)', G.cmd('fh_prop parts', 1)[-1]); check('the objects of the map are known', m and int(m[1]) > 500, m and m[0])
G.send('fh_mapedit'); time.sleep(3)
took = {}
for x, y in [(x, y) for y in (300, 480, 660, 800) for x in (300, 640, 960, 1300, 1620)]:       # something of the map that can be placed: C takes one like it
    key('at:%d,%d' % (x, y), 20, .45); key('c'); took = props()
    if took: shot('ofmap'); key('esc'); time.sleep(.8); break
check('C at a part of the map: one like it in the hand', len(took) == 1 and not props(), took)
key('at:960,540'); a = camera()
key('e', 900); b = camera(); check('E flies up', b[2] > a[2] + 4, '%.1f m' % (b[2] - a[2]))
G.send('fh_uikey rmb 1200'); time.sleep(.2)
for _ in range(5): key('turn:0,60', 20, .1)
time.sleep(1); c = camera(); check('the right mouse button looks around: down', c[4] < b[4] - 20, '%.0f degrees' % (c[4] - b[4])); shot('fly')
key('tab'); key('down'); key('right'); shot('list')          # the group Things: big enough to point at
for _ in range(4): key('down')
key('enter'); time.sleep(2.5); p = props(); check('the first of the things in the list hangs at the mouse', len(p) == 1, p); n = min(p)
key('at:760,640'); time.sleep(.8); q = props(); check('it follows the mouse', n in q and far(q[n][1:], p[n][1:]) > .15)
key('wheel+'); key('wheel+'); q = props(); check('the wheel turns it', abs((q[n][4] - p[n][4]) % 360 - 30) < 1, '%.0f degrees' % ((q[n][4] - p[n][4]) % 360)); shot('hand')
def tilted(): return any(', tilted' in l for l in G.cmd('fh_prop', .5))
G.send('fh_uikey x 500'); time.sleep(.12); key('wheel+', 40, .5); check('X and the wheel tilt it', tilted()); shot('tilted'); key('t'); check('T: upright again', not tilted())
G.send('fh_uikey c 500'); time.sleep(.12); key('wheel-', 40, .5); check('C and the wheel tilt it to the side', tilted()); key('t'); q = props(); n = min(q)
key('lmb'); time.sleep(1.2); p = props(); check('a click puts it there, nothing else comes in the same place', len(p) == 1 and far(p[n][1:], q[n][1:]) < .05)
key('at:1100,600'); time.sleep(1.2); q = props(); check('the mouse moves on: one more hangs at it', len(q) == 2); k = max(q)
key('m'); key('right', 700); key('up', 400); r = props(); check('M: the arrow keys move it', far(r[k][1:], q[k][1:]) > 1, '%.1f m' % far(r[k][1:], q[k][1:]))
key('e', 400); key('at:1000,620'); time.sleep(.6); s = props(); check('E turns it, the mouse does not move it', abs(s[k][4] - r[k][4]) > 10 and far(s[k][1:], r[k][1:]) < .05, '%.0f degrees' % (s[k][4] - r[k][4]))
key('m'); time.sleep(.5); check('M again: no jump', far(props()[k][1:], r[k][1:]) < .05); key('at:1010,560'); time.sleep(.8); check('and the mouse has it', far(props()[k][1:], r[k][1:]) > .06); key('lmb'); time.sleep(1.2); key('esc'); time.sleep(.6); q = props(); check('two are placed, the hand is empty', len(q) == 2, q)
key('z'); time.sleep(.8)                                # the second one goes again: on a narrow spot it can stand in front of the first
at = q[n]; key('at:760,625'); time.sleep(.6); key('lmb'); time.sleep(.8); check('taken up: it stays until the mouse moves', far(props()[n][1:], at[1:]) < .05); key('at:900,700'); time.sleep(.9); key('lmb'); time.sleep(1); q = props(); check('picked up and put somewhere else', far(q[n][1:], at[1:]) > .15)
key('z'); time.sleep(.8); q = props(); check('undone', far(q[n][1:], at[1:]) < .05)
key('at:760,625'); time.sleep(.6); key('del'); time.sleep(.8); check('removed', n not in props())
key('z'); time.sleep(1.5); q = props(); check('undone: it is back', len(q) == 1 and any(far(v[1:], at[1:]) < .05 for v in q.values())); shot('placed')
# a big one in the hand and the mouse still: it stays in one place (its solid box comes after it, and the line hit that: it jumped to and fro between two places)
G.cmd('fh_prop remove all'); time.sleep(.5); key('tab')
for _ in range(5): key('down')
key('enter'); time.sleep(2)
for _ in range(8): G.send('fh_uikey ctrl 400'); time.sleep(.08); key('wheel+', 40, .5)
big = props(); still = []
for x, y in ((700, 500), (960, 560), (1200, 640), (820, 700), (1050, 430)):
    key('at:%d,%d' % (x, y)); time.sleep(1); seen = set()
    for _ in range(9): seen |= {v[1:] for v in props().values()}; time.sleep(.12)
    still.append(len(seen))
check('a big object in the hand stands still while the mouse does', big and max(v[5] for v in big.values()) > 1.7 and max(still) == 1, '%s places at five spots, size %s' % (still, [v[5] for v in big.values()])); shot('big')
key('esc'); time.sleep(.5)
key('esc'); time.sleep(1); check('closed: the camera is the game\'s again', '(0 = ' not in G.cmd('fh_camera', .4)[-1])
key('at:off', 20, .1); G.cmd('fh_prop remove all')
check('no crash', G.pid() and not any('! crash' in l for l in G.log_since(start)))
G.stop()
print('RESULT: %d of %d passed' % (sum(good), len(good))); sys.exit(0 if all(good) and len(good) == 24 else 1)
