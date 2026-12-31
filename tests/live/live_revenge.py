r"""live_revenge.py: the big-match crash (src/features/bigfix.c) in the real game, 32v32 bots. The game's revenge time window is
stretched to 10 minutes (fh_revengetest), so fighters collect more than 6 attackers within seconds.
  1. with the fix: 4 minutes, the 7th-attacker case must happen often, the game must keep running
  2. without it (the game's own code): must damage memory and crash (shows it was the cause; also tests our crash log)
Report: build\reports\live_revenge.txt. Needs the PC unlocked."""
import os, re, sys, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G
lines, bad = [], 0
def say(*a): s = ' '.join(str(x) for x in a); print(s, flush=True); lines.append(s)
def ck(ok, what):
    global bad
    say('PASS' if ok else 'FAIL', what); bad += not ok
def count(out): m = re.search(r'came (\d+) times', ' '.join(out)); return int(m.group(1)) if m else -1
say('live revenge', time.strftime('%Y-%m-%d %H:%M'))
G.stop(); time.sleep(3); G.start(); G.menu(); time.sleep(5)
for c in ('fh_humans 1', 'fh_maxplayers 32', 'fh_teamsize 1 32', 'fh_teamsize 2 32'): G.cmd(c, 20)
say('match:', G.match(timeout=420)[:100]); time.sleep(20)
out = G.cmd('fh_revengetest 600000', 20); say(out)
n = 0
for i in range(8):
    time.sleep(30)
    if not G.pid(): break
    n = count(G.cmd('fh_revengetest', 20)); say('   %d s: a 7th attacker %d times' % ((i + 1) * 30, n))
ck(n > 50, 'the lists were full often (%d)' % n)
ck(bool(G.pid()), 'with the fix: still running after 4 minutes')
ck(not any('! crash' in l or 'broken handle' in l for l in G.log_since(0)), 'no damaged memory seen')
if G.pid():
    pos = G.log_size()
    say(G.cmd('fh_revengetest 600000 noguard', 20)); t0 = time.time()
    while time.time() - t0 < 300 and not any('! crash' in l for l in G.log_since(pos)) and G.pid(): time.sleep(1)
    L = G.log_since(pos); hit = [l for l in L if '! crash' in l or 'broken handle' in l]
    say('   without the fix, after %d s:' % (time.time() - t0)); [say('     ', l[:420]) for l in hit[:8]]
    ck(bool(hit) or not G.pid(), 'without the fix: memory damaged / crash')
time.sleep(5); G.stop()
say('RESULT: %s' % ('%d failed' % bad if bad else 'ALL PASS'))
open(paths.report('live_revenge.txt'), 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
