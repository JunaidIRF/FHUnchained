r"""live_clothfix.py: src/features/clothfix.c in a 32v32 bot match (Hero Tactics).
  1. 30 s in check mode: the game's own search and ours, every answer compared: 0 different
  2. the frame rate with it off and on, 12 s each, 8 times in turns in the same match (the fight changes all the time)
Report: build\reports\live_clothfix.txt. Needs the PC unlocked."""
import os, re, shutil, statistics as st, sys, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G
lines = []
def say(*a): s = ' '.join(str(x) for x in a); print(s, flush=True); lines.append(s)
def prof(secs):
    pos = G.log_size(); G.cmd('fh_profile %d' % secs, 20)
    r = G.wait_log(r'fh_profile: \d+ s, ', secs + 40, since=pos)
    return float(re.search(r's, ([\d.]+) fps', r).group(1))
say('live clothfix', time.strftime('%Y-%m-%d %H:%M'))
import atexit, ctypes
INI = os.path.join(G.GAME, 'FHUnchained', 'offline.ini'); KEEP = open(INI, 'rb').read()
atexit.register(lambda: open(INI, 'wb').write(KEEP))      # fast_cloth only for this run
G.stop(); time.sleep(3)
ctypes.windll.kernel32.WritePrivateProfileStringA(b'performance', b'fast_cloth', b'1', INI.encode())
G.start(); G.menu(); time.sleep(5)
for c in ('fh_humans 1', 'fh_maxplayers 32', 'fh_teamsize 1 32', 'fh_teamsize 2 32'): G.cmd(c, 20)
say('match:', G.match(timeout=420)[:60]); time.sleep(40)
ok = False
try:
    G.cmd('fh_clothfix check', 20); time.sleep(30)
    r = ' '.join(G.cmd('fh_clothfix', 20)); say(r)
    m = re.search(r'search: (\d+) answers, (\d+) different', r); ok = bool(m) and int(m.group(1)) > 1000 and m.group(2) == '0'
    say('PASS' if ok else 'FAIL', 'every answer the same as the game\'s')
    off, on = [], []
    for i in range(8):
        for mode, L in ((('off', off), ('on', on)) if i % 2 == 0 else (('on', on), ('off', off))):
            G.cmd('fh_clothfix ' + mode, 20); time.sleep(1); L.append(prof(12))
            shutil.copy(os.path.join(G.GAME, 'fh_profile.txt'), paths.report('cloth_%d_%s.txt' % (i, mode)))
        say('   turn %d: off %.1f fps, on %.1f fps' % (i + 1, off[-1], on[-1]))
    say('median: off %.1f fps, on %.1f fps; on was faster in %d of %d turns' % (st.median(off), st.median(on), sum(b > a for a, b in zip(off, on)), len(on)))
except Exception as e: say('STOPPED:', type(e).__name__, str(e)[:200], '| game running:', bool(G.pid()))
for l in G.log_since(0):
    if '! crash' in l: say('   ', l[:400])
G.stop()
open(paths.report('live_clothfix.txt'), 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
