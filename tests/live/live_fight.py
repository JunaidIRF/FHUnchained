r"""live_fight.py (read only, while somebody plays): checks fightinfo.c's offsets and looks for the fighter's emotes.
    python live_fight.py watch [seconds]   place, heading, health, stamina, kills of every fighter of the newest match (from the log)
    python live_fight.py emotes            where a fighter (and what it points to) holds GameplayActorEmoteDescriptor handles / pointers"""
import sys, re, time, struct, math, os
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhmem
GAME = paths.GAME
EMOTE_VT, FIGHTER_VT, CUSTOM_VT = 0x33B73F0, 0x33E18A0, 0x3386458
def fighters(m):
    out = {}
    for l in open(os.path.join(GAME, 'fh_console.log'), encoding='utf-8', errors='replace'):
        if 'modifier(s) in the list' in l: out = {}
        g = re.search(r'spawn #\d+ at \d+ fighter ([0-9A-Fa-f]{16}) (\w+) "([^"]*)"', l)
        if g: out[int(g.group(1), 16)] = g.group(3)
    return {f: n for f, n in out.items() if m.q(f) == m.base + FIGHTER_VT}
def part(m, f, e):
    lay, st = m.q(f + 0x998), m.q(f + 0xa28); i = m.d(lay + e)
    if i is None or i >= (m.d(lay + 0x10) & 0x3fff): return 0
    return st + m.d(m.q(lay + 8) + i * 0xc0 + 0x84)
def show(m, f, n):
    x, y, z = (m.f(f + 0x40 + 4 * k) for k in range(3)); q = [m.f(f + 0x50 + 4 * k) for k in range(4)]
    hd = math.degrees(math.atan2(2 * (q[0] * q[1] - q[3] * q[2]), 1 - 2 * (q[0] ** 2 + q[2] ** 2))) % 360
    h, s, sc = part(m, f, 0x38), part(m, f, 0x3c), part(m, f, 0x6c)
    e = lambda p: '%.0f/%.0f' % (m.i(p + 0x10) / 100, m.i(p + 0x1c) / 100) if p else '-'
    return '%-18s kind %s/%s at %7.2f %7.2f %7.2f facing %5.1f hp %s st %s deaths %s kills %s streak %s' % (n, m.d(f + 0x798), m.d(f + 0x52c8), x, y, z, hd, e(h), e(s),
        [m.d(sc + 4 * k) for k in range(4)], [m.d(sc + 0x54 + 4 * k) for k in range(4)], m.d(sc + 0x80)) if sc else n
def is_emote(m, p):
    if not (0x10000 < p < 0x7fffffffffff): return None
    if m.q(p) == m.base + EMOTE_VT: return p
    o = m.q(p)
    return o if 0x10000 < o < 0x7fffffffffff and m.q(o) == m.base + EMOTE_VT else None
def scan(m, a, size, label):
    raw = m.rd(a, size)
    if not raw: return
    for o in range(0, size - 7, 4):
        p = struct.unpack_from('<Q', raw, o)[0]
        e = is_emote(m, p)
        if e: print('  %s+0x%x -> %s emote %x type %s' % (label, o, 'handle' if e != p else 'pointer', e, m.d(e + 0x64)))
m = fhmem.Game(); F = fighters(m)
print(len(F), 'fighters')
if sys.argv[1:2] == ['emotes']:
    for f, n in list(F.items())[:2]:
        print(n); scan(m, f, 0x5400, 'fighter')
        raw = m.rd(f, 0x5400)
        for o in range(0, 0x5400, 8):
            p = struct.unpack_from('<Q', raw, o)[0]
            if 0x10000 < p < 0x7fffffffffff and p & 7 == 0 and m.q(p) > m.base and m.q(p) < m.base + 0x6000000: scan(m, p, 0x900, 'fighter+0x%x:' % o)
else:
    end = time.time() + float(sys.argv[2] if len(sys.argv) > 2 else 10)
    while time.time() < end:
        for f, n in F.items(): print(show(m, f, n))
        print(); time.sleep(1)
