"""live_fxpool.py: effects that vanish after some matches (src/features/fxpool.c). The parry's sparks may have 4 objects, and every match with a parry leaves one behind that is never taken again. Here that is done in one
match: after a parry "fh_fxlog pool" takes the pool's objects out of the world, as leaving a match does, and lets it have no more. Then the next parries have to take an old one: sparks on the pictures
build\\reports\\live_fxpool_full_*.bmp. About 3 minutes, starts the game itself (--running: uses the match that is on)."""
import glob, os, shutil, sys, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fhlive as G
good = []
def check(name, ok, more=''): good.append(bool(ok)); print('PASS' if ok else 'FAIL', name, more, flush=True)
def cmd(c):
    for _ in range(3):
        try: return ' '.join(G.cmd(c, 6))
        except TimeoutError: pass
    return ''
def parry(tag, want=3):
    p = G.log_size(); [os.remove(f) for f in glob.glob(G.GAME + '/fh_parry_*.bmp')]; cmd('fh_fxlog 2'); cmd('fh_input parry 1'); end = time.time() + 60; n = 0
    while time.time() < end and n < want: time.sleep(1); n = len([l for l in G.log_since(p) if '_Parry' in l and '[BOT]' not in l.split('->')[0] and 'movewatch' in l])
    cmd('fh_input parry 0'); cmd('fh_fxlog 0'); time.sleep(.5)
    for f in glob.glob(paths.report('live_fxpool_%s_*.bmp' % tag)): os.remove(f)
    for i, f in enumerate(sorted(glob.glob(G.GAME + '/fh_parry_*.bmp'), key=os.path.getmtime)): shutil.move(f, paths.report('live_fxpool_%s_%d.bmp' % (tag, i)))
    return n
if '--running' not in sys.argv:
    G.start(); G.menu(); time.sleep(3)
    for c in ('fh_gamemode 0', 'fh_teamsize 1 1', 'fh_teamsize 2 1'): cmd(c)
start = G.log_size()
for k in range(1 if '--running' in sys.argv else 3):          # some bots hardly use heavy attacks: then another match
    if '--running' not in sys.argv: G.match(mode='Elimination'); time.sleep(6)
    for c in ('fh_fighter health me 5000', 'fh_keepround -1', 'fh_feat lock 1', 'fh_rule LightAttack 0', 'fh_rule GuardBreak 0', 'fh_rule Throw 0', 'fh_rule ZoneAttack 0', 'fh_rule Dodge 0', 'fh_input lock 1'): cmd(c)
    n = parry('first', 2)
    if n >= 2: break
    print('   (this bot does not attack)', flush=True)
    if '--running' not in sys.argv and k < 2: cmd('fh_input off'); cmd('fh_flow QuitToMainMenu'); time.sleep(16)
check('parries', n >= 2)
s = cmd('fh_fxlog pool 623fc82f'); print('  ', s); check('the pools are full of old ones now', s.count('out of the world now') >= 2 and ' 0 out of' not in s)
check('parries with the full pool', parry('full') >= 3)
check('an old one was used again', any('~ fx: a pool was full' in l for l in G.log_since(start)))
s = cmd('fh_fxlog pool 623fc82f'); print('  ', s); check('and there are not more of them', s.count(' 1 free, 0 in use') + s.count(' 0 free, 1 in use') >= 2)
check('no crash', G.pid() and not any('! crash' in l for l in G.log_since(start)))
for r in ('LightAttack', 'GuardBreak', 'Throw', 'ZoneAttack', 'Dodge'): cmd('fh_rule %s -1' % r)
cmd('fh_input off')
if '--running' not in sys.argv: G.stop()
print('RESULT: %d of %d passed' % (sum(good), len(good))); sys.exit(0 if all(good) else 1)
