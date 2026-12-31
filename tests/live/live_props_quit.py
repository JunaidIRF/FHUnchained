"""live_props_quit.py: matches of the CREATE MATCH page left through the pause menu's way with objects in them (starts the game itself, about 6 minutes; survival and lastman mods needed).
Such a match ends without EngineStopped: the objects of the first one were still known in the next and crashed it (research/findings/props.md). Survival, then last man standing, then survival
with a guardian, whose data is loaded for the match."""
import os, re, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fhlive as G

NAMES = ('F04_PRO_V_CrateTreasure_01A', 'A01_STR_N_CathedralSideFence_01A', 'GEN_PRO_K_BarrelStack_01A')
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
def one(c): return ' '.join(G.cmd(c, .4))

G.start(); G.menu(); time.sleep(3)
G.cmd('fh_teamsize 1 1'); G.cmd('fh_teamsize 2 1'); first = G.log_size()
for n, mode in enumerate(('survival', 'lastman', 'survival'), 1):
    G.cmd('fh_gamemode ' + mode); G.match(mode='Elimination'); pos = G.log_size()
    here = (lambda: 'wave 1,' in one('fh_survival')) if mode == 'survival' else (lambda: ': fight,' in one('fh_lastman'))
    check('match %d (%s): it begins' % (n, mode), wait(here, 90)); time.sleep(1)
    if n > 1: check('match %d: the objects of the last one were taken out' % n, seen(left, "out of the fight's world"))      # (when the next match is made)
    check('match %d: nothing left of the last one' % n, not [l for l in G.cmd('fh_prop') if ', solid' in l or 'loading' in l])
    for name in NAMES: G.cmd('fh_prop add ' + name)
    me = re.search(r'at (\S+) (\S+) (\S+)  K', one('fh_fighters')); G.cmd('fh_prop add GP_INT_V_SpikeBarricade_2m_01A %s %.1f %s 0 1 2' % (me[1], float(me[2]) + 12, me[3]))
    check('match %d: three objects and a spike trap are there' % n, wait(lambda: sum(', solid' in l for l in G.cmd('fh_prop')) == 4, 40)); time.sleep(3)
    check('match %d: with the death on spikes' % n, seen(pos, 'the death on spikes is there'))
    if n == 3:
        G.cmd('fh_survival safe 1'); wait(lambda: ': wave,' in one('fh_survival'), 40); G.cmd('fh_survival killall')
        wait(lambda: 'shop' in one('fh_survival'), 15); G.send('fh_survival wave 4'); G.send('fh_survival next')
        check('match 3: the guardian comes', wait(lambda: any('Guardian' in l and ' dead ' not in l for l in G.cmd('fh_fighters')), 30)); time.sleep(4); G.cmd('fh_survival safe 0')
    left = G.log_size(); G.cmd('fh_flow QuitToMainMenu'); time.sleep(14)
    check('match %d: no crash' % n, G.pid() and not seen(first, '! crash'))
    if not G.pid(): break
print('RESULT: %d of %d passed' % (sum(good), len(good)))
sys.exit(0 if all(good) and len(good) == 18 else 1)
