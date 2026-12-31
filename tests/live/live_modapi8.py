r"""live_modapi8.py: unattended test in the real game (training-like match, player vs one bot): the mod API's teleport, health, stamina, kill,
an emote that isn't equipped, two mods that fail on purpose (a command, a HUD), and a clean end of the game. Needs crashdemo.dll / crashhud.dll
in FHUnchained\mods (built from crashdemo.c; this script removes them at the end)."""
import re, time, os, subprocess, ctypes
import fhlive as G
MODS = os.path.join(G.GAME, 'FHUnchained', 'mods')
res = []
def check(name, ok, info=''): res.append(ok); print('OK  ' if ok else 'FAIL', name, info, flush=True)
def fighters():
    out = {}
    for l in G.cmd('fh_fighters'):
        m = re.match(r'(\S+)  team (\d)(  dead)?  HP (\d+)/(\d+)  ST (\d+)/(\d+)  at ([-\d.]+) ([-\d.]+) ([-\d.]+)  K (\d+)  D (\d+)', l)
        if m: out[m.group(1)] = dict(bot=m.group(1).startswith('[BOT]'), dead=bool(m.group(3)), pos=tuple(map(float, m.group(8, 9, 10))), hp=int(m.group(4)), maxhp=int(m.group(5)), st=int(m.group(6)), maxst=int(m.group(7)), deaths=int(m.group(12)))
    return out
def dist(a, b): return sum((x - y) ** 2 for x, y in zip(a, b)) ** 0.5
G.start(); print('started', flush=True); G.menu(); print('menu', flush=True); print(G.match(), flush=True)
p0 = G.log_size()
try: G.wait_log(r'mods: spawn .* bot', 90, since=0)
except TimeoutError: pass
time.sleep(12)
F = fighters(); me = next(n for n in F if not F[n]['bot']); bot = next(n for n in F if F[n]['bot']); print(F, flush=True)
print(G.cmd('fh_modlist'), flush=True)
d0 = dist(F[me]['pos'], F[bot]['pos'])
G.cmd('fh_teleport %s to me' % bot); time.sleep(2.0); F = fighters(); d = dist(F[me]['pos'], F[bot]['pos'])
check('teleport bot to me', d < 4, '%.1f m -> %.1f m' % (d0, d))
x, y, z = F[me]['pos']
G.cmd('fh_teleport me %.2f %.2f %.2f' % (x + 3, y + 2, z + 0.2)); time.sleep(1.2); F = fighters()
check('teleport me', dist(F[me]['pos'], (x + 3, y + 2, z)) < 1.5, '%s -> %s' % ((x, y, z), F[me]['pos']))
import fhmem, threading
m = fhmem.Game()
FP = {}
for l in G.log_since(0):
    g = re.search(r'spawn #\d+ at \d+ fighter ([0-9A-Fa-f]{16}) (\w+) "([^"]*)"', l)
    if g: FP[g.group(3)] = int(g.group(1), 16)
def energy(name, e):                              # 0x38 health, 0x3c stamina (research/findings/fight_info.md)
    f = FP[name]; lay, st = m.q(f + 0x998), m.q(f + 0xa28); i = m.d(lay + e); p = st + m.d(m.q(lay + 8) + i * 0xc0 + 0x84)
    return m.i(p + 0x10) / 100, m.i(p + 0x1c) / 100
def sample(line, name, e, secs=2.5):              # every value it has in that time; the practice mode refills after one tick, so up to 5 tries
    for _ in range(5):
        v = sample1(line, name, e, secs)
        if len(v) > 1: break
    return v
def sample1(line, name, e, secs):
    seen = []; end = time.time() + secs; th = threading.Thread(target=G.cmd, args=(line,)); th.start()
    while time.time() < end:
        v = energy(name, e)[0]
        if not seen or seen[-1] != v: seen.append(v)
        time.sleep(0.005)
    th.join(); return seen
mx = energy(bot, 0x38)[1]
v = sample('fh_apitest health %s 50' % bot, bot, 0x38); check('set_health 50 (bot)', any(abs(x - mx / 2) < 2 for x in v), 'max %.0f, values %s' % (mx, v[:8]))
v = sample('fh_apitest add %s -30' % bot, bot, 0x38); check('add_health -30 (bot)', any(abs(b - a + 30) < 1.5 for a, b in zip(v, v[1:])), v[:8])
v = sample('fh_apitest add %s 20' % bot, bot, 0x38); check('add_health +20 (bot)', any(abs(b - a - 20) < 1.5 for a, b in zip(v, v[1:])) or max(v) == mx, v[:8])
v = sample('fh_apitest stamina %s 10' % bot, bot, 0x3c); check('set_stamina 10 (bot)', min(v) < energy(bot, 0x3c)[1] * 0.2, v[:8])
v = sample('fh_apitest health %s 50' % me, me, 0x38); check('set_health 50 (me)', any(abs(x - energy(me, 0x38)[1] / 2) < 2 for x in v), v[:8])
pos = G.log_size(); G.cmd('fh_apitest kill %s' % bot)
try: l = G.wait_log(r'apitest: kill event', 8, since=pos); check('kill the bot', bot in l, l.split('mod: ')[-1])
except TimeoutError: check('kill the bot', False, 'no kill event')
pos = G.log_size(); print(G.cmd('fh_emote fiddle') + G.cmd('fh_emote coin'), flush=True); time.sleep(3)
print([l for l in G.log_since(pos) if 'emotes:' in l or 'mote' in l][:8], flush=True)
pos = G.log_size(); G.send('fh_apitest crash')
try: l = G.wait_log(r'! mods api: crashdemo failed', 10, since=pos); check('a failing command', True, l.split('api: ')[1])
except Exception as e: check('a failing command', False, repr(e))
check('the game goes on', bool(G.pid()) and bool(fighters()))
try: l = G.wait_log(r'! mods api: crashhud failed', 60, since=0); check('a failing HUD', True, l.split('api: ')[1])
except Exception as e: check('a failing HUD', False, repr(e))
print(G.cmd('fh_modlist'), flush=True)
time.sleep(5); check('still running', bool(G.pid()) and bool(fighters()))
check('no crash so far', not [l for l in G.log_since(0) if '! crash' in l])
# close it the normal way (WM_CLOSE to its window)
u = ctypes.windll.user32; want = G.pid(); wins = []
CB = ctypes.WINFUNCTYPE(ctypes.c_bool, ctypes.c_void_p, ctypes.c_void_p)
def cb(h, _):
    p = ctypes.c_ulong(); u.GetWindowThreadProcessId(ctypes.c_void_p(h), ctypes.byref(p))
    if p.value == want and u.IsWindowVisible(ctypes.c_void_p(h)): wins.append(h)
    return True
u.EnumWindows(CB(cb), None)
for h in wins: u.PostMessageW(ctypes.c_void_p(h), 0x10, 0, 0)
for _ in range(60):
    if not G.pid(): break
    time.sleep(1)
closed = not G.pid()
check('closed by itself', closed)
if not closed: G.stop()
L = G.log_since(0); check('no crash while closing', not [l for l in L if '! crash' in l], ' | '.join(l for l in L if 'taken out' in l or '! crash: error' in l))
for f in ('crashdemo.dll', 'crashhud.dll'):
    try: os.remove(os.path.join(MODS, f))
    except OSError as e: print(e)
print('ALL OK' if all(res) else 'SOME FAILED', len(res))
