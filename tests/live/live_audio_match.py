r"""live_audio_match.py <tag> [humans] [per team] [seconds]: a bot match (Hero Tactics, like live_bigmatch.py) held for a
while to collect the mod's sound logs (requests, failures and why, pools, limits). Default 32v32 for 180 s.
Saves fh_console.log and game_internal.log to build/reports/audio_<tag>_*.log and a short report to
build/reports/live_audio_<tag>.txt (the sound lines of the match).
Needs the PC unlocked (fhlive.match)."""
import os, re, sys, time, shutil
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G

tag = sys.argv[1] if len(sys.argv) > 1 else 'test'
humans = int(sys.argv[2]) if len(sys.argv) > 2 else 1
per = int(sys.argv[3]) if len(sys.argv) > 3 else 32
secs = int(sys.argv[4]) if len(sys.argv) > 4 else 180
big = b'0' if 'gamelimits' in sys.argv else b'1'        # gamelimits = bigmatch_audio=0
REPORT = paths.report('live_audio_%s.txt' % tag)
lines = []
def say(*a):
    s = ' '.join(str(x) for x in a); print(s, flush=True); lines.append(s)
def save(): open(REPORT, 'w', encoding='utf-8').write('\n'.join(lines) + '\n')

say('audio match', tag, time.strftime('%Y-%m-%d %H:%M'), 'humans', humans, 'per team', per, 'seconds', secs)
INI = os.path.join(G.GAME, 'FHUnchained', 'offline.ini')
KEEP = open(INI, 'rb').read()
import atexit, ctypes
atexit.register(lambda: open(INI, 'wb').write(KEEP))      # your own file comes back at the end (gamelimits = the game's own sound: no sound logs)
G.stop(); time.sleep(3)
ctypes.windll.kernel32.WritePrivateProfileStringA(b'sound', b'bigmatch_audio', big, INI.encode())
G.start(); G.menu()
time.sleep(5)
cmds = ['fh_humans %d' % humans, 'fh_maxplayers %d' % per]
if per > 4: cmds += ['fh_teamsize 1 %d' % per, 'fh_teamsize 2 %d' % per]
for c in cmds:
    say('>', c, '|', ' / '.join(G.cmd(c, 20)))
pos = G.log_size()
try:
    say('match:', G.match(timeout=420)[:120])
except Exception as e:
    say('NO MATCH:', e); save(); sys.exit(1)
t0 = time.time()
while time.time() - t0 < secs and G.pid(): time.sleep(5)
say('after %d s: game %s' % (secs, 'RUNNING' if G.pid() else 'GONE'))
stamp = time.strftime('%Y%m%d_%H%M')
for src, name in ((G.LOG, 'console'), (G.GAMELOG, 'game'), (os.path.join(G.GAME, 'fh_sound_fails.txt'), 'fails')):
    if os.path.exists(src): shutil.copy(src, paths.report('audio_%s_%s_%s.log' % (tag, stamp, name)))
snd = [l for l in G.log_since(pos) if re.search(r'sound|pool|bank|voice|duck', l, re.I)]
say('sound lines: %d (all in build/reports/audio_%s_%s_console.log)' % (len(snd), tag, stamp))
for l in snd[-40:]: say('  ' + l.strip()[:300])
save()
