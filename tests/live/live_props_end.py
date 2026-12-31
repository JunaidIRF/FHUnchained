"""live_props_end.py: two matches one after the other, each with objects in it when it ends (starts the game itself, about 8 minutes; survival mod needed).
A match that ended with objects crashed the game twice in different ways (research/findings/props.md)."""
import sys, time, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fhlive as G

NAMES = ('GEN_STR_V_WolfHead_01A', 'A01_STR_N_BridgePillar_01A', 'GEN_PRO_K_BarrelStack_01A', 'GEN_ROC_N_CliffRock_02A', 'GEN_VEG_N_StumpHigh_03A', 'GEN_STR_K_Altar_01A')
good = []

def check(name, ok, more=''):
    good.append(bool(ok)); print('%s  %s  %s' % ('PASS' if ok else 'FAIL', name, more), flush=True)

def wait(f, seconds):
    end = time.time() + seconds
    while time.time() < end:
        try:
            if f(): return True
        except (TimeoutError, RuntimeError):
            if not G.pid(): return False
        time.sleep(.5)
    return False

def seen(pos, *texts): return any(t in l for l in G.log_since(pos) for t in texts)

G.start(); G.menu(); time.sleep(3)
for c in ('fh_gamemode survival', 'fh_teamsize 1 1', 'fh_teamsize 2 1', 'fh_survival safe 0'): G.cmd(c)
start = 0
for n in (1, 2):
    if n == 1: G.match(mode='Elimination'); start = G.log_size()
    else:
        wait(lambda: seen(start, 'UpdateCharacterSelection taken=1'), 30); start = G.log_size(); G.send('!charsel')
    wait(lambda: 'wave 1,' in ' '.join(G.cmd('fh_survival')), 120); time.sleep(1)
    for name in NAMES: G.cmd('fh_prop add ' + name)
    ready = lambda: sum(', solid' in l for l in G.cmd('fh_prop')) == len(NAMES)
    check('match %d: %d objects are there' % (n, len(NAMES)), wait(ready, 25))
    time.sleep(3)
    for r in range(4):
        pos = G.log_size(); G.cmd('fh_survival fall 1')
        if not wait(lambda: seen(pos, 'match over', 'run started'), 70) or seen(pos, 'match over'): break
        time.sleep(2)
    check('match %d: over' % n, seen(pos, 'match over'))
    check('match %d: their solid parts are taken out' % n, wait(lambda: seen(pos, "out of the fight's world"), 60))
    check('match %d: all let go' % n, wait(lambda: seen(pos, 'let go ('), 100)); time.sleep(8)
    check('match %d: no crash' % n, G.pid() and not seen(start, '! crash'))
    if not G.pid(): break
print('RESULT: %d of %d passed' % (sum(good), len(good)))
sys.exit(0 if all(good) and len(good) == 10 else 1)
