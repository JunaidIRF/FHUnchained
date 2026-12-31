r"""live_links1.py: in-match checks of added links (src/moves/movelink.c) and mod API v4 (a match must be running, e.g.
python tests\live\fhlive.py match: Hero Tactics, Warden vs a bot). Report: build\reports\live_links1.txt.
  1. fh_move link: Warden's left light gets the left heavy's feint link -> the node's array has one more link, the
     clone's target is the feint move, its condition is a copy bound to the light (+0x10 = node + 0x58)
  2. mod API v4 (movetweak): feint on the right light -> template chosen in the DLL, installed
  3. speed 50 on the left light with its added feint: the copied window doubles; speed off: back
  4. unlink (one line / all): the arrays come back exactly
  5. animation copy + added link on the same move, then both removed: exact
  6. fh_console.log: no "! moves:" warnings
Read-only memory checks (tests\live\fhmem.py); everything else through the console channel.
"""
import os, sys, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G, fhmem

REPORT = paths.report('live_links1.txt')
LL, RL, LH, RH, TH, TL = 0x45627382, 0x45627228, 0xd3748d2b, 0xd3748d14, 0xd3748d91, 0x456279cd
lines, fails = [], []
def say(*a):
    s = ' '.join(str(x) for x in a); print(s, flush=True); lines.append(s)
def save(): open(REPORT, 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
def run(c, t=15):
    try: out = G.cmd(c, t)
    except Exception as e: out = ['(no answer: %s)' % e]
    say('> ' + c); [say('    ' + l) for l in out]
    return out
def check(ok, what):
    say(('PASS ' if ok else 'FAIL ') + what)
    if not ok: fails.append(what)

m = fhmem.Game()
nodes = m.move_nodes([LL, RL, LH, RH, TH, TL])
for k, v in sorted(nodes.items()): say('move %x: %d loaded copies %s' % (k, len(v), [hex(x) for x in v]))
def links(n):
    p, c = m.array(n + 0x60)
    return p, c, [m.q(p + 8 * i) for i in range(c)]
def target_id(br):
    t = m.q(br + 0x50); return m.q(t + 0x18) if t else 0
def timing(br):
    t = m.q(br + 0x80); return (m.i(t + 8), m.i(t + 0xC), m.i(t + 0x10), m.q(t + 0x18)) if t else None
def wait_pass(pos, t=12):
    try: return G.wait_log(r'added link\(s\) wanted', t, since=pos)
    except Exception as e: return 'none (%s)' % e

say('live links 1', time.strftime('%Y-%m-%d %H:%M'))
ll = nodes.get(LL, [None])[0]; rl = nodes.get(RL, [None])[0]; lh = nodes.get(LH, [None])[0]
check(ll and rl and lh, 'Warden LL / RL / LH loaded')
if not (ll and rl and lh): save(); sys.exit(1)
b_ll, b_rl = links(ll), links(rl)
lh_links = links(lh)[2]
say('LL links before:', b_ll[1], [hex(target_id(x)) for x in b_ll[2]])
say('LH link 0 -> %x, timing %s' % (target_id(lh_links[0]), timing(lh_links[0])))

# 1. fh_move link
pos = G.log_size()
run('fh_move link %x %x 0' % (LL, LH))
say('log:', wait_pass(pos)); time.sleep(0.5)
a = links(ll)
cl = a[2][-1] if a[1] else 0
cond = m.q(cl + 0x38) if cl else 0
check(a[1] == b_ll[1] + 1 and a[0] != b_ll[0], 'link: LL has one more link in a new array (%d -> %d)' % (b_ll[1], a[1]))
check(cl and target_id(cl) == target_id(lh_links[0]), 'link: the clone goes to LH link 0\'s target (%x)' % (target_id(cl) if cl else 0))
tm = timing(cl) if cl else None
check(tm and tm[3] == ll, 'link: the clone timing belongs to LL: %s' % (tm,))
check(cond and cond != m.q(lh_links[0] + 0x38) and m.q(cond + 0x10) == ll + 0x58, 'link: own condition copy bound to LL (cond %x, +0x10 %x, LL+0x58 %x)' % (cond, m.q(cond + 0x10) if cond else 0, ll + 0x58))
run('fh_move links %x' % LL)

# 2. mod API v4 through movetweak
pos = G.log_size()
out = run('fh_movetweak Warden Attack_RL_Strike feint')
say('log:', wait_pass(pos)); time.sleep(0.5)
r = links(rl)
check(any('can be feinted' in l for l in out) and r[1] == b_rl[1] + 1, 'API v4: RL got a feint (%d -> %d links)' % (b_rl[1], r[1]))
if r[1] > b_rl[1]: say('RL clone -> %x (RH feint target expected), timing %s' % (target_id(r[2][-1]), timing(r[2][-1])))
run('fh_movetweak Warden Attack_RL_Strike links')

# 3. speed with an added link
pos = G.log_size()
len0 = m.i(ll + 0x2F0)
run('fh_move set move %x speed 50' % LL)
say('log:', wait_pass(pos, 15)); time.sleep(2.5)
a2 = links(ll); t2 = timing(a2[2][-1])
check(m.i(ll + 0x2F0) == 2 * len0 and a2[1] == b_ll[1] + 1 and t2 and t2[2] in (2 * tm[2], m.i(ll + 0x2F0)),
      'speed 50: length %d -> %d, added link window %s -> %s' % (len0, m.i(ll + 0x2F0), tm[1:3] if tm else None, t2[1:3] if t2 else None))
pos = G.log_size()
run('fh_move unset move %x speed' % LL)
time.sleep(4)
a3 = links(ll); t3 = timing(a3[2][-1])
check(m.i(ll + 0x2F0) == len0 and t3 and t3[1:3] == tm[1:3], 'speed off: length %d, window %s' % (m.i(ll + 0x2F0), t3[1:3] if t3 else None))

# 4. unlink
pos = G.log_size()
run('fh_move unlink %x' % LL)
say('log:', wait_pass(pos)); time.sleep(0.5)
a4 = links(ll)
check(a4[0] == b_ll[0] and a4[1] == b_ll[1], 'unlink: LL array and count exactly back (%x, %d)' % (a4[0], a4[1]))
run('fh_movetweak reset')
time.sleep(3)
r4 = links(rl)
check(r4[0] == b_rl[0] and r4[1] == b_rl[1], 'mods reset: RL exactly back (%x, %d)' % (r4[0], r4[1]))

# 5. animation copy + link on the same move
th = nodes.get(TH, [None])[0]
if th:
    g0 = m.q(ll + 0x318)
    run('fh_move anim %x %x' % (LL, TH)); run('fh_move link %x %x 0' % (LL, LH))
    time.sleep(4)
    check(m.q(ll + 0x318) == m.q(th + 0x318) and links(ll)[1] == b_ll[1] + 1, 'anim copy + link together installed')
    run('fh_move unanim %x' % LL); run('fh_move unlink %x' % LL)
    time.sleep(4)
    check(m.q(ll + 0x318) == g0 and links(ll)[0] == b_ll[0] and links(ll)[1] == b_ll[1], 'both removed: exact')

# 6. warnings
warn = [l for l in G.log_since(0) if '! moves:' in l]
check(not warn, 'no "! moves:" warnings in fh_console.log (%d)' % len(warn))
for w in warn[:10]: say('   ', w)
say('RESULT', 'ALL PASS' if not fails else '%d FAIL: %s' % (len(fails), '; '.join(fails)))
save()
