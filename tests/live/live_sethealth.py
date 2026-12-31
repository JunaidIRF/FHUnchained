r"""live_sethealth.py: does the game's own set-health command show in the practice mode? Compares it with the API's (fh_apitest of crashdemo.dll)."""
import re, time, threading, fhlive as G, fhmem, struct
G.start(); G.menu(); G.match(); time.sleep(14)
m = fhmem.Game(); FP = {}; KIND = {}
for l in G.log_since(0):
    g = re.search(r'spawn #\d+ at \d+ fighter ([0-9A-Fa-f]{16}) (\w+) "([^"]*)"', l)
    if g: FP[g.group(3)] = int(g.group(1), 16); KIND[g.group(3)] = g.group(2)
me = next(n for n in FP if KIND[n] == 'player'); bot = next(n for n in FP if KIND[n] == 'bot')
def energy(name, e):
    f = FP[name]; lay, st = m.q(f + 0x998), m.q(f + 0xa28); i = m.d(lay + e); p = st + m.d(m.q(lay + 8) + i * 0xc0 + 0x84)
    return m.i(p + 0x10) / 100
def sample(line, name, e, secs=2.2):
    seen = []; end = time.time() + secs; pos = G.log_size()
    th = threading.Thread(target=lambda: G.send(line)); th.start()
    while time.time() < end:
        v = energy(name, e)
        if not seen or seen[-1] != v: seen.append(v)
    th.join(); print(line, '->', name, seen[:12], [l.split('] ', 1)[1] for l in G.log_since(pos) if '| ' in l or 'rror' in l][:4], flush=True)
# the game's own commands with health in their name
pat = re.compile(rb'gp_[a-z_]*(?:health|stamina|kill)[a-z_]*\0'); names = set()
for base, size in m.regions():
    if size > 64 << 20: continue
    r = m.rd(base, size)
    if r: names |= {x[:-1].decode() for x in pat.findall(r)}
print(sorted(names), flush=True)
for c in ('gp_player_sethealth 50', 'gp_player_sethealth_gamertag %s 50' % me, 'gp_player_sethealth_gamertag 50 %s' % me): sample(c, me, 0x38)
sample('fh_apitest health %s 50' % me, me, 0x38); sample('fh_apitest health %s 50' % bot, bot, 0x38); sample('fh_apitest add %s -30' % me, me, 0x38)
for k in range(3): sample('fh_apitest stamina %s 10' % me, me, 0x3c)
G.stop()
