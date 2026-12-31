r"""live_lastman.py [fighters in each team, default 4]: the last man standing example mod (examples/lastman) in a real Elimination match with bots:
everybody is an enemy of everybody (kills inside a team), nobody is revived, the round goes on until one is left and then ends. In the next round the time runs out: everybody still there bleeds, slowly, until one is left.
Needs the PC unlocked and lastman.dll in FHUnchained\mods. Report: build\reports\live_lastman.txt"""
import os, re, sys, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G
size = int(sys.argv[1]) if len(sys.argv) > 1 else 4
lines, ok = [], []
def say(*a):
    s = ' '.join(str(x) for x in a); print(s, flush=True); lines.append(s)
def check(c, what): ok.append(bool(c)); say('PASS' if c else 'FAIL', what)
def one(c, t=0.6): return ' '.join(G.cmd(c, t))
G.start(); G.menu(); time.sleep(3)
for c in ('fh_gamemode lastman', 'fh_teamsize 1 %d' % size, 'fh_teamsize 2 %d' % size, 'fh_lastman time 5'): G.cmd(c, 1.5)      # (5 minutes, then the bleeding ends the first round if the last two don't find each other)
pos = G.log_size()
G.match(mode='Elimination')
time.sleep(8)
team = {m.group(1).strip(): m.group(2) for m in (re.match(r'(.+?)  team (\d)', x) for x in G.cmd('fh_fighters', 1.5)) if m}
say('  %d fighters' % len(team)); check(len(team) == 2 * size, 'all fighters are in')
moved = [l for l in G.log_since(pos) if re.search(r'lastman: \d+ fighters on', l)]
check(bool(moved) == (2 * size > 8), 'spread over the start places only with more than 8 (%d here)' % (2 * size))
# after your fall you can watch everybody (what Q and E do), also the other team
me = next(x for x in G.cmd('fh_fighters', 1) if ' team ' in x and '[BOT]' not in x); mt = re.search(r' team (\d)', me)[1]
at = [float(v) for v in re.search(r' at (\S+) (\S+) (\S+)', me).groups()]
G.cmd('fh_teleport me %.1f %.1f %.1f' % (at[0], at[1], at[2] + 60), 1); time.sleep(8)
watched = []
for k in range(2 * size + 2):
    m = re.search(r'fh_spectate: now (.+)', one('fh_spectate next', .4)); watched.append(m[1].strip() if m else ''); time.sleep(.8)
say('   watched:', watched)
check(len(set(w for w in watched if w and w != '?')) >= min(3, size) and any(team.get(w) and team.get(w) != mt for w in watched), 'fallen, one can watch enemies too')
back1 = re.search(r'fh_spectate: now (.+)', one('fh_spectate prev', .4)); check(back1, 'and back to the one before')
seen, low, back = [], 999, 0
end = time.time() + 480
while time.time() < end:
    s = one('fh_lastman'); m = re.search(r': (\w+), (\d+) of (\d+)', s)
    if m and m.group(1) == 'fight': n = int(m.group(2)); back += n > low; low = min(low, n)
    if m and m.group(1) == 'won': break
    time.sleep(2)
say('  ', s)
log = G.log_since(pos)
check(not any('brought together' in l for l in log), 'nobody is brought together')
kills = [m.groups()[::-1] for m in (re.search(r'fightdemo: (.+?) killed (.+)', l) for l in log) if m] or \
    [m.groups() for m in (re.search(r'\d+ (.+?) was killed by (.+)', l) for l in log) if m]          # (the game log has only the first 40 lines of this kind)
inside = [k for k in kills if team.get(k[0]) and team.get(k[0]) == team.get(k[1].strip())]
say('   %d kills, %d of them inside a team' % (len(kills), len(inside)))
check(inside, 'teammates kill each other')
check(not back, 'nobody comes back')
check('won' in s, 'one is left')
check(any('round end' in l for l in G.log_since(pos)) or (time.sleep(5) or any('round end' in l for l in G.log_since(pos))), 'then the round ends')
def fight():
    m = re.search(r': (\w+), (\d+) of (\d+)', one('fh_lastman')); return m and m[1] == 'fight'
def hp(): return {m[1].strip(): float(m[2]) for m in (re.match(r'(.+?)  team \d  HP (\S+?)/', x) for x in G.cmd('fh_fighters', 1)) if m}
end = time.time() + 60
while time.time() < end and not fight(): time.sleep(1)
check(fight(), 'the next round starts')
for x in ('LightAttack', 'StrongAttack', 'GuardBreak', 'Throw', 'ZoneAttack'): G.cmd('fh_rule %s 0' % x)      # only the bleeding hurts now
say('  ', one('fh_lastman time 1')); p2 = G.log_size(); end = time.time() + 75
while time.time() < end and not any('everybody bleeds' in l for l in G.log_since(p2)): time.sleep(.5)
check(any('time is over, everybody bleeds' in l for l in G.log_since(p2)), 'at 0:00 everybody bleeds'); a = hp(); t0 = time.time(); one('fh_shot ' + paths.report('lastman_bleed.bmp').replace('\\', '/'))
time.sleep(6); b = hp(); say('  ', a, b)
check(a and sum(b.get(k, 0) >= v for k, v in a.items()) <= 1, 'the %d lose health (one may heal himself meanwhile)' % len(a))
check(min(b.values() or [0]) > 0, 'slowly: nobody has fallen after 6 seconds')
end = time.time() + 160
while time.time() < end and fight(): time.sleep(1)
check(not fight(), 'it goes on until the round is over (%d s)' % (time.time() - t0))
for x in ('LightAttack', 'StrongAttack', 'GuardBreak', 'Throw', 'ZoneAttack'): G.cmd('fh_rule %s -1' % x)
log = G.log_since(pos)
check(not any('! crash' in l for l in log), 'no crash')
for l in G.log_since(pos):
    if re.search(r'lastman|~ ffa|~ rules|~ round|was killed|! crash', l) and '> fh_' not in l and '< done' not in l: lines.append('  log ' + l[:160])
say('RESULT: %d of %d passed' % (sum(ok), len(ok)))
open(paths.report('live_lastman.txt'), 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
