r"""fhtwo_props.py: two games on this PC (fhtwo.py), a LAN match, and both fighters on and at placed objects: no step may differ on the two (what a
difference looks like for the players: "recovering game state", then the end of the session). Both walk with fh_pad, a player's own input, which
goes to the other PC; fh_input would only work on its own PC. In a match of fhtwo.py play. Usage: python fhtwo_props.py [part ...]
Parts: none throne ladder move spikes fire many tilt ice"""
import math, random, re, sys, time
import fhtwo as T
A, B = T.A, T.B
parts = sys.argv[1:] or ['none', 'throne', 'ladder', 'move', 'spikes', 'fire', 'many', 'tilt', 'ice']
name_ = lambda l: re.search(r'\](\S+)', l)[1] if ']' in l else l.split()[0]
def lines(g): return [l for l in g.cmd('fh_fighters', 5) if ' at ' in l and ' team ' in l]
def fighters(g): return {name_(l): tuple(float(v) for v in re.search(r' at (\S+) (\S+) (\S+)', l).groups()) for l in lines(g)}
def health(g): return {name_(l): re.search(r'health\D*([\d.]+)', l)[1] if 'health' in l else l for l in lines(g)}
since = (T._size(A), T._size(B)); log = (A.log_size(), B.log_size()); bad = 0
def ok(what):
    d = T.differences(since)
    if d: print('FAIL  %s: %s' % (what, d[0][:230])); print('A', fighters(A)); print('B', fighters(B)); sys.exit(1)
f = fighters(A); who = {g: T.player(g) for g in (A, B)}; mine = who[A]
x, y, z = f[mine]
WAYS = ((100, 0), (0, 100), (-100, 0), (0, -100), (70, 70), (-70, -70), (70, -70), (-70, 70))
def to(g, p, spread=.6): A.cmd('fh_teleport %s %.2f %.2f %.2f' % (who[g], p[0] + random.uniform(-spread, spread), p[1] + random.uniform(-spread, spread), p[2]))
def walk(what, n, at=None, buttons=0):
    for i in range(n):
        for g in (A, B):
            if at and i % 3 == 0: to(g, at)
            g.send('fh_pad %d %d %x 1300' % (random.choice(WAYS) + (buttons if i % 2 else 0,)))
        time.sleep(1.5); ok('%s, walk %d' % (what, i))
def towards(g, start, way, ms):                       # walk from there in a direction of the map: the stick goes by the camera, so a short step first shows which way that is
    to(g, start, 0); time.sleep(.9); p = fighters(A)[who[g]]; g.cmd('fh_pad 0 100 0 350'); time.sleep(.9); q = fighters(A)[who[g]]
    turn = math.atan2(q[1] - p[1], q[0] - p[0]) - math.pi / 2; to(g, start, 0); time.sleep(.6)
    a = math.atan2(way[1], way[0]) - turn; g.send('fh_pad %d %d 0 %d' % (100 * math.cos(a), 100 * math.sin(a), ms))
def alive():
    for g in (A, B):
        if any(' dead ' in l and name_(l) == who[g] for l in lines(A)): A.cmd('fh_respawn ' + who[g])
def add(n, dx, dy, turn=0, size=1, kind=1, dz=0): print('   ' + A.cmd('fh_prop add %s %.2f %.2f %.2f %g %g %d' % (n, x + dx, y + dy, z + dz, turn, size, kind))[-1]); time.sleep(.5)
def number(): return max(int(l.split()[0]) for l in A.cmd('fh_prop') if re.match(r'  \d+ ', l))
def clear(): A.cmd('fh_prop remove all'); time.sleep(1.5); alive(); time.sleep(1); [to(g, (x, y, z + .1), 1.5) for g in (A, B)]; time.sleep(1.5); ok('cleared')
random.seed(4); A.cmd('fh_keepround -1')
for p in parts:
    clear(); A.cmd('fh_timer 900')          # (at 0:00 the game stops both players)
    if p == 'none': walk(p, 4)
    if p == 'throne': add('A01_PRO_K_ArenaThrone_01A', 3, 1, 0, 1.46); time.sleep(3); walk(p, 9, (x + 3, y + 1, z + 4))
    if p == 'ladder':                                  # at the throne's side, up and onto the throne, as in a match that ended
        add('A01_PRO_K_ArenaThrone_01A', 3, 1, 0, 1.46); add('GP_INT_N_Ladder03m', 1.2, 1, 90); time.sleep(3)
        log = (A.log_size(), B.log_size())
        for turn in range(4):
            for g in ((A, B) if turn % 2 else (B, A)):         # one after the other (at the same place they stand in each other's way)
                to(B if g is A else A, (x + 3, y + 1, z + 4), .4); towards(g, (x - 1.2, y + 1, z + .1), (1, 0), 5500)
                for k in range(5): time.sleep(1.1); ok('ladder %d' % turn)
                print('  ', 'AB'[g is B], 'is at', fighters(A)[who[g]], flush=True)
            walk('on top', 3)
        print('   on a ladder: ' + ', '.join('%s %d times' % ('AB'[g is B], sum('LadderClimb' in l for l in g.log_since(q))) for g, q in zip((A, B), log)))
    if p == 'move':                                    # it moves, grows and goes away while they stand on it
        add('A01_PRO_K_ArenaThrone_01A', 3, 1, 0, 1.46); time.sleep(3)
        for i in range(5):
            for g in (A, B): to(g, (x + 3, y + 1, z + 4))
            time.sleep(1); A.cmd('fh_prop move 1 %.2f %.2f %.2f %d %.2f' % (x + 3 + .3 * i, y + 1, z, 25 * i, 1.46 - .1 * i)); walk(p, 2)
        for g in (A, B): to(g, (x + 3, y + 1, z + 4))
        time.sleep(1); A.cmd('fh_prop remove all'); walk('removed', 2)
    if p in ('spikes', 'fire'):
        add('GEN_PRO_C_Crates_01A', 2, 1, 0, 1, 2 if p == 'spikes' else 3); time.sleep(3)
        for i in range(4): alive(); time.sleep(.6); walk(p, 2, (x + 2, y + 1, z + 2))
        a, b = health(A), health(B); print('   health', a, b)
    if p == 'many':
        for i in range(12): add(('F04_PRO_V_CrateTreasure_01A', 'GEN_STR_K_Fence4m_01A', 'A01_STR_N_CathedralSideFence_01A', 'GEN_PRO_C_Crates_01A')[i % 4], random.uniform(-5, 5), random.uniform(-5, 5), 30 * i, random.uniform(.6, 1.6))
        time.sleep(3); walk(p, 10, (x, y, z + 3))
    if p == 'tilt':                                    # boards and crates that lean, and lean otherwise while they stand on them
        for i in range(6): add(('GEN_PRO_C_Crates_01A', 'GEN_STR_K_Fence4m_01A', 'A01_PRO_K_ArenaThrone_01A')[i % 3], random.uniform(-3, 3), random.uniform(-3, 3), 47 * i, 1.3, 1); A.cmd('fh_prop tilt %d %d %d' % (number(), random.randint(-80, 80), random.randint(-180, 180)))
        time.sleep(4); walk(p, 6, (x, y, z + 3)); last = number()
        for i in range(4):
            for n in range(last - 5, last + 1): A.cmd('fh_prop tilt %d %d %d' % (n, random.randint(-60, 60), random.randint(-60, 60)))
            walk('tilted again', 2, (x, y, z + 3))
        print('   B has them tilted: %d' % sum('tilted' in l for l in B.cmd('fh_prop')))
    if p == 'ice':                                     # it breaks under them and comes back, a few times
        log = (A.log_size(), B.log_size()); add('GP_INT_C02_BreakableIce_Patch_02A', 0, 0, 30, 1, 5, 3); add('GEN_PRO_C_Crates_01A', 1, 2, 0, 1.5, 5, 3.4); time.sleep(3)
        for i in range(30): walk(p, 1, (x, y, z + 4))
        for g, q in zip((A, B), log): L = [l for l in g.log_since(q)]; print('   %s: out %d times, in %d times' % ('AB'[g is B], sum(' is out' in l for l in L), sum('is in the fight' in l for l in L)))
    ok(p); print('PASS ', p, flush=True)
a, b = fighters(A), fighters(B); print('A', a, 'B', b)
print('RESULT: no difference in %d parts' % len(parts))
