r"""live_prophunt.py: the prop hunt example mod (examples/prophunt) in a real Elimination match with bots, without keys or the mouse.
Round 1, the player is the seeker: he can't move while the others hide, every bot stands safely and is an object, the four feats are there, the bomb outlines the props around it, the props shout, all are
found: the round is his, once. Round 2, a bot is the seeker: three rolls and not four, he walks, jumps, shouts by hand, frozen he doesn't, he can't attack, he shouts too, the time is over: the props win.
Needs prophunt.dll in FHUnchained\mods. About 6 minutes, half of it loading. Report: build\reports\live_prophunt.txt, pictures beside it"""
import math, os, re, sys, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G
lines, ok = [], []
def say(*a):
    s = ' '.join(str(x) for x in a); print(s, flush=True); lines.append(s)
def check(c, what): ok.append(bool(c)); say('PASS' if c else 'FAIL', what)
def one(c, t=6):
    for _ in range(3):
        try: return ' / '.join(G.cmd(c, t))
        except TimeoutError: pass
    return ''
def status(): return one('fh_prophunt')
def fighters():
    r = {}
    for l in one('fh_fighters').split(' / '):
        m = re.match(r'(.+?)  team (\d)(  dead)?  HP (\S+?)/\S+ .* at (\S+) (\S+) (\S+)  K', l)
        if m: r[m[1]] = {'team': int(m[2]), 'dead': bool(m[3]), 'hp': float(m[4]), 'at': [float(m[i]) for i in (5, 6, 7)]}
    return r
def wait(f, t, step=0.7):
    end = time.time() + t
    while time.time() < end:
        if f(): return True
        time.sleep(step)
    return bool(f())
def shot(n): one('fh_shot ' + paths.report('prophunt_%s.bmp' % n).replace('\\', '/')); time.sleep(0.5)
def dist(a, b): return sum((p - q) ** 2 for p, q in zip(a, b)) ** 0.5
def log(rx, since): return [l for l in G.log_since(since) if re.search(rx, l)]
def moved(ms=1200):
    a = fighters()[me]['at']; one('fh_fighter press 1 %d' % ms); time.sleep(ms / 1000 + 0.2); return dist(a, fighters()[me]['at'])

if '--running' not in sys.argv:
    if not G.pid(): G.start(); G.menu(); time.sleep(3)
    for c in ('fh_gamemode prophunt', 'fh_teamsize 1 1', 'fh_teamsize 2 5', 'fh_prophunt seeker me', 'fh_prophunt hide 25', 'fh_prophunt hunt 300', 'fh_prophunt shout 12'): one(c); time.sleep(0.5)
    G.match(mode='Elimination', map=next((a[4:] for a in sys.argv if a.startswith('map=')), ''))
pos = G.log_size() if '--running' not in sys.argv else 0
check(wait(lambda: ': hide,' in status(), 90), 'round 1: they hide'); say('  ', status())
f = fighters(); me = [n for n in f if not n.startswith('[BOT]')][0]; bots = [n for n in f if n != me]; home = tuple(f[me]['at'])
shot('1_seeker_waits')
check(moved() < 0.3, 'the seeker can\'t move yet')
check(re.search(r'at \S+ \S+ -6000', one('fh_camera')), 'he sees nothing, also behind a menu')
one('fh_flow OpenGameMenu'); time.sleep(1.5); time.sleep(2); s0 = status(); shot('1b_behind_the_menu'); cam = one('fh_camera'); time.sleep(3); s1 = status(); one('fh_flow CloseGameMenu'); time.sleep(1.5)
check(re.search(r'at \S+ \S+ -6000', cam), 'and nothing behind the menu, which pauses the match'); check(s0 == s1, 'the time stands still then')
say('  ', one('fh_feat slots')[:200])
one('fh_fighter kill ' + bots[0])                       # as if its place was deadly
check(wait(lambda: ': hunt,' in status(), 40), 'the hunt begins')
f = fighters(); looks = {re.search(r'disguise: (.+?) is (\S+),', l).groups() for l in log(r'disguise: .+ is ', pos)}
say('  ', *[re.sub(r'GEN_PRO_._', '', b) for a, b in sorted(looks)])
say('  ', len(log('fell while hiding', pos)), 'fell while hiding')
check(all(not f[b]['dead'] for b in bots), 'everybody is alive when the hunt begins')
check(len({a for a, b in looks if a in bots}) == len(bots), 'every bot is an object')
full = {m[1]: float(m[2]) for m in (re.match(r'(.+?)  team \d.*?  HP \S+?/(\S+) ', l) for l in one('fh_fighters').split(' / ')) if m}; say('   health', full)
check(all(30 <= full[b] <= 150 for b in bots) and len({full[b] for b in bots}) > 1, 'their health goes by their size, 150 at most')
check(not any(re.search(r'GuardStance|_Guard', l) for l in G.log_since(pos) if 'movewatch' in l and '[BOT]' in l.split('->')[0]), 'no prop takes its guard up')
check(moved() > 0.4, 'the seeker walks')
b = min((x for x in bots if not f[x]['dead']), key=lambda x: f[x]['at'][2]); p = G.log_size()
at = fighters()[b]['at']; one('fh_teleport me to ' + b); time.sleep(1.5); shot('2_a_prop')
def under_crosshair(b):                                # the prop where the middle of the picture points, at a hero's chest, 5 to 8 m from the camera, held there (it could fall off a wall); False: something pushed it away
    m = re.search(r'at (\S+) (\S+) (\S+), heading (\S+), pitch (\S+?),', one('fh_camera')); x, y, z, h, p = [float(v) for v in m.groups()]; h, p = math.radians(h), math.radians(p); g = fighters()[me]['at'][2]
    d = (g + 1.2 - z) / math.sin(p) if p < -.02 else 7; d = min(8, max(5, d)); to = [x + d * math.cos(p) * math.sin(h), y + d * math.cos(p) * math.cos(h), g + .1]
    one('fh_fighter rule %s Hold -1' % b); G.send('fh_teleport %s %.2f %.2f %.2f' % (b, *to)); time.sleep(.1); G.send('fh_fighter rule %s Hold 1' % b); time.sleep(1.8); r = fighters().get(b); return bool(r) and not r['dead'] and dist(r['at'], to) < 1
def throw(slot, what, want, hit=False):                # as a player does it: the key, the crosshair, the click; nobody is marked, it goes where the crosshair is
    q = G.log_size(); h0 = h1 = 0; aimed = used = None
    for s in [home] + bots if hit else [None]:         # hit: a prop stands there; something of the map can be in the way, then the same from another place
        at = None
        if s:
            now = fighters(); at = next((x for x in bots if x != s and x in now and not now[x]['dead']), None)
            if not at: break
            if s != home and (s not in now or now[s]['dead']): continue
            one('fh_teleport me %.2f %.2f %.2f' % s if s == home else 'fh_teleport me to ' + s); time.sleep(1.5)
            if not under_crosshair(at): say('   no room for a prop at', s); continue
            if used is not None: time.sleep(5)         # ready again
            h0 = fighters()[at]['hp']
        k = G.log_size(); one('fh_input feat %d 6' % slot); time.sleep(1.0); a = not log('used feat %d' % slot, k); one('fh_fighter click'); time.sleep(3.5 if slot != 4 else 5)
        if used is None: aimed, used = a, log('used feat %d' % slot, k)
        if at: h1 = fighters()[at]['hp']; one('fh_fighter rule %s Hold -1' % at); say('   from', s, 'at', at, h0, '->', h1)
        if not at or h1 < h0: break
    say('  ', what, 'not at the key press:', aimed, *[l[15:140] for l in log(r'an area|used feat|refused|prophunt: the bomb', q)[:4]])
    check(aimed, what + ': the key only aims'); check(bool(used) == want, what + (': the click throws it, with nobody marked' if want else ': not ready yet'))
    if hit: check(h1 < h0, what + ' hits the prop there: %.0f -> %.0f' % (h0, h1))
    return used
throw(1, 'the kunai', True, True); shot('2b_kunai'); q = G.log_size(); end = time.time() + 14                # again and again: how soon does it go?
while time.time() < end: one('fh_input feat 1 4'); time.sleep(.25); one('fh_fighter click'); time.sleep(.25)
at = [int(m[1]) for m in (re.search(r'at (\d+) \S+ used feat 1', l) for l in log('used feat 1', pos)) if m]; gaps = [b - a for a, b in zip(at, at[1:])]; say('   kunai after', gaps, 'ms')
check(gaps and 5000 <= min(gaps) <= 10000, 'the kunai is ready again after 5 seconds (one try takes 2 to 4), the game\'s own is 60')
throw(2, 'the arrow', True, True)
if throw(4, 'the bomb', True): shot('3_the_bomb'); check(log(r'prophunt: the bomb', G.log_size() - 200000 if G.log_size() > 200000 else 0), 'the bomb outlines who is near')
q = G.log_size(); one('fh_input feat 3 6'); time.sleep(2); check(log('used feat 3', q), 'fury')
check(wait(lambda: len({re.search(r'prophunt: (.+) shouts', l)[1] for l in log('shouts', pos)} & set(bots)) >= 3, 30), 'the props shout'); say('  ', len(log('shouts', pos)), 'shouts,', len(log('is not heard now|has no line', pos)), 'not heard')
shot('4_hunt')
s = one('fh_fighter mute'); m = re.search(r'(\d+) \+ (\d+) sounds not', s); check(m and int(m[1]) + int(m[2]) > 5, 'the props make no other sound: ' + s)
one('fh_prophunt seeker bot'); one('fh_prophunt hunt 110'); p = G.log_size()
for x in bots: one('fh_fighter kill ' + x)
check(wait(lambda: log(r'the seeker has found everybody', p), 12), 'all found: the seeker wins')
shot('5_won')
check(wait(lambda: log(r'round end: winner team %d' % f[me]['team'], p), 12), 'the round is his')
check(wait(lambda: ': hide,' in status(), 60), 'round 2 begins'); s = status(); say('  ', s)
check(len(log(r'round end: winner', p)) == 1, 'and only that one round had ended')
check('[BOT]' in s and ' 5 of 5' in s, 'a bot is the seeker, five props')
time.sleep(1); shot('6_prop')
for _ in range(4): one('fh_prophunt roll'); time.sleep(0.6)
check(len(log(r'%s rolls' % re.escape(me), p)) == 3, 'three rolls, not four'); time.sleep(1.5); shot('7_rolled')
check(moved() > 0.4, 'a prop walks')
time.sleep(1.5); at = [re.search(r'object (.+), he ([^,]+)', one('fh_fighter at me')).groups() for _ in range(8) if not time.sleep(.3)]
say('   at rest: object', len({a for a, _ in at}), 'place(s), the fighter', len({b for _, b in at}), at[-1]); check(len({a for a, _ in at}) == 1, 'standing, it doesn\'t move at all')
check(dist([float(x) for x in at[-1][0].split()[:3]], [float(x) for x in at[-1][1].split()]) < .15, 'and is where he is')
z0, q = fighters()[me]['at'][2], G.log_size(); one('fh_prophunt jump'); time.sleep(1.6); m = [re.search(r'~ jump: .+ is (\S+) m up', l) for l in log('~ jump: .+ m up', q)]
check(m and .8 < float(m[0][1]) < 1.5 and abs(fighters()[me]['at'][2] - z0) < .4, 'Space: it jumps %s m high and lands' % (m[0][1] if m else 'not'))
q = G.log_size(); time.sleep(2.6); one('fh_prophunt say'); time.sleep(1); check(log(r'%s shouts' % re.escape(me), q), 'Q: it shouts')
def objz(): return [float(x) for x in re.search(r'object (\S+) (\S+) (\S+)', one('fh_fighter at me')).groups()]
q = G.log_size(); one('fh_input lock 1'); time.sleep(2); one('fh_input lock 0'); time.sleep(.5); d = moved()
check(d > .4 and not any(re.search(r'GuardStance|_Guard|_Lock', l) for l in G.log_since(q) if 'movewatch' in l and '[BOT]' not in l.split('->')[0]), 'the guard key: no guard mode, it walks as before (%.1f m)' % d)
one('fh_prophunt freeze'); time.sleep(0.4); d = moved(); check(d < 0.05, 'frozen: no key moves it (%.2f m)' % d); shot('8_frozen')
one('fh_prophunt freeze'); time.sleep(.5); z0 = objz()[2]; G.send('fh_prophunt jump'); time.sleep(.35); G.send('fh_prophunt freeze'); time.sleep(.6); a = objz(); time.sleep(2); c = objz(); shot('8b_in_the_air')
check(a[2] > z0 + .3 and dist(a, c) < .01, 'frozen in the air: it stays there, %.2f m up' % (a[2] - z0)); d = moved(); check(d < .02, 'and no key moves it there (%.2f m)' % d)
one('fh_prophunt freeze'); time.sleep(1.5); c = objz(); check(abs(c[2] - z0) < .3, 'let go: it comes down again (%.2f m)' % (c[2] - z0))
h = fighters()[me]['at']; one('fh_prop add F04_PRO_V_CrateTreasure_01A %.2f %.2f %.2f 0 1 1' % (h[0], h[1], h[2])); time.sleep(2.5); one('fh_teleport me %.2f %.2f %.2f' % (h[0], h[1], h[2] + 2.5)); time.sleep(1.5)
q = G.log_size(); top = fighters()[me]['at'][2]; one('fh_prophunt jump'); time.sleep(1.6); c = fighters()[me]['at'][2]; check(top > h[2] + .3 and abs(c - top) < .1, 'on a crate %.2f m high: it jumps and lands on it again (%.2f m)' % (top - h[2], c - h[2])); shot('8c_on_the_crate')
one('fh_prop remove all'); time.sleep(1.5); h = fighters()[me]['at']; one('fh_prop add F04_PRO_V_CrateTreasure_01A %.2f %.2f %.2f 0 2 1' % (h[0], h[1], h[2] + 2.2)); time.sleep(2.5); q = G.log_size(); one('fh_prophunt jump'); time.sleep(1.5)
m = [float(re.search(r' is (\S+) m up', l)[1]) for l in log('~ jump: .+ m up', q)]; check(m and m[0] < .6, 'under a crate 2.2 m up: it bumps against it (%s m)' % m); one('fh_prop remove all'); time.sleep(1)
def run_jump(): one('fh_teleport me %.2f %.2f %.2f' % (h[0], h[1], h[2] + .1)); time.sleep(1.5); G.send('fh_fighter press 1 1500'); time.sleep(.35); G.send('fh_prophunt jump'); time.sleep(2.2); return fighters()[me]['at']
a = run_jump(); far = max(dist(a[:2], h[:2]), .01); u = [(a[i] - h[i]) / far for i in (0, 1)]
one('fh_teleport me %.2f %.2f %.2f' % (h[0], h[1], h[2] + .1)); one('fh_prop add GEN_STR_K_DoubleDoor_01A %.2f %.2f %.2f %.0f 1.5 1' % (h[0] + u[0] * 1.6, h[1] + u[1] * 1.6, h[2], math.degrees(math.atan2(*u)))); time.sleep(3); a = run_jump(); on = sum((a[i] - h[i]) * u[i] for i in (0, 1))
check(far < 2 or on < 1.9, 'jumping against a closed door: not through it (%.1f m, %.1f m without the door)' % (on, far)); one('fh_prop remove all'); time.sleep(1.5); q = G.log_size(); one('fh_fighter press 2 600'); time.sleep(1)
check(not log(r'%s .*Attack_' % re.escape(me), q), 'a prop can\'t attack')
check(wait(lambda: log(r'%s shouts' % re.escape(me), p), 60), 'the player\'s prop shouts')
z0 = fighters()[me]['at'][2]
def in_the_air(): G.send('fh_prophunt jump'); time.sleep(.35); G.send('fh_prophunt freeze'); return True
wait(lambda: int((re.search(r'left, (\d+) s', status()) or [0, 0])[1]) < 6, 120, .3); in_the_air()      # frozen in the air when the round ends
check(wait(lambda: log(r'the props win', p), 60), 'the time is over: the props win'); time.sleep(1.5); check(abs(fighters()[me]['at'][2] - z0) < .4, 'who was frozen in the air is down again'); shot('9_props_win')
check(wait(lambda: len(log(r'round end: winner', p)) == 2, 12), 'and the round ends')
check(not log('! crash|failed:', pos), 'no crash, no failed mod')
say('RESULT: %d of %d passed' % (sum(ok), len(ok)))
open(paths.report('live_prophunt.txt'), 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
sys.exit(0 if all(ok) else 1)
