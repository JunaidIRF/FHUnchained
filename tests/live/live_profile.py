r"""live_profile.py [per team]: 32v32 bots (Hero Tactics), then in the same match, one after the other:
  fh_profile 25 twice (which functions take the time, how much is our code), then the frame rate for 20 s each with parts of
  ours off and on again (big-match voices, move changes), to see what each costs. Copies: build\reports\profile_*.txt
Report: build\reports\live_profile.txt. Needs the PC unlocked."""
import os, re, shutil, sys, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G
per = int(sys.argv[1]) if len(sys.argv) > 1 else 32
lines = []
def say(*a): s = ' '.join(str(x) for x in a); print(s, flush=True); lines.append(s)
def prof(tag, secs):
    pos = G.log_size(); G.cmd('fh_profile %d' % secs, 20)
    r = G.wait_log(r'fh_profile: \d+ s, ', secs + 40, since=pos)
    shutil.copy(os.path.join(G.GAME, 'fh_profile.txt'), paths.report('profile_%s.txt' % tag))
    say('%-34s %s' % (tag, r[15:330].strip())); return r
say('live profile', time.strftime('%Y-%m-%d %H:%M'), 'per team', per)
G.stop(); time.sleep(3); G.start(); G.menu(); time.sleep(5)
for c in ('fh_humans 1', 'fh_maxplayers %d' % per, 'fh_teamsize 1 %d' % per, 'fh_teamsize 2 %d' % per): G.cmd(c, 20)
say('match:', G.match(timeout=420)[:60]); time.sleep(45)
try:
    prof('a_all_on', 25)
    prof('b_all_on', 25)
    for i in (1, 2):                                  # twice, in turns: the fight changes all the time
        G.cmd('fh_maxvoices 0', 20); time.sleep(3); prof('%d_voices_64' % i, 20)
        G.cmd('fh_maxvoices auto', 20); time.sleep(3); prof('%d_voices_auto' % i, 20)
        G.cmd('fh_move off', 20); time.sleep(3); prof('%d_moves_off' % i, 20)
        G.cmd('fh_move on', 20); time.sleep(3); prof('%d_moves_on' % i, 20)
    prof('c_all_on', 25)
except Exception as e: say('STOPPED:', type(e).__name__, str(e)[:200], '| game running:', bool(G.pid()))
for l in G.log_since(0):
    if '! crash' in l or 'guard: ' in l: say('   ', l[:300])
G.stop()
open(paths.report('live_profile.txt'), 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
