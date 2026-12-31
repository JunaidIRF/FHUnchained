r"""live_bigmatch.py [humans] [per team]: a big match vs bots without input. Sets fh_humans (human slots; bots get the
rest of the 64 fighter slots) and fh_maxplayers and fh_teamsize 1/2 (Hero Tactics' AI team has capacity 0) in the menu, starts Hero Tactics (tests\live\fhlive.py match), then
counts the spawns in fh_console.log and checks the game is still running after 90 s. Default 1 32 = 32v32.
Report: build\reports\live_bigmatch.txt."""
import os, re, sys, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G

REPORT = paths.report('live_bigmatch.txt')
humans = int(sys.argv[1]) if len(sys.argv) > 1 else 1
per = int(sys.argv[2]) if len(sys.argv) > 2 else 32
lines = []
def say(*a):
    s = ' '.join(str(x) for x in a); print(s, flush=True); lines.append(s)
def save(): open(REPORT, 'w', encoding='utf-8').write('\n'.join(lines) + '\n')

say('big match', time.strftime('%Y-%m-%d %H:%M'), 'fh_humans', humans, 'fh_maxplayers', per)
G.stop(); time.sleep(3)
G.start(); G.menu()
time.sleep(5)
for c in ('fh_humans %d' % humans, 'fh_maxplayers %d' % per, 'fh_teamsize 1 %d' % per, 'fh_teamsize 2 %d' % per):
    say('>', c, '|', ' / '.join(G.cmd(c, 20)))
pos = G.log_size()
try:
    say('match:', G.match(timeout=420))
except Exception as e:
    say('NO MATCH:', e)
time.sleep(30)
spawns = [l for l in G.log_since(pos) if 'mods: spawn #' in l]
teams = {}
for l in spawns:
    m = re.search(r'team (\d+)', l)
    if m: teams[m.group(1)] = teams.get(m.group(1), 0) + 1
say('spawns after 30 s:', len(spawns), 'per team', teams)
time.sleep(60)
spawns2 = [l for l in G.log_since(pos) if 'mods: spawn #' in l]
alive = bool(G.pid())
say('after 90 s: game %s, spawns %d' % ('RUNNING' if alive else 'GONE (crash?)', len(spawns2)))
for l in G.log_since(pos):
    if any(k in l for k in ('verflow', 'guard:', 'agent indices', 'would pass', 'capacity', 'bots:', 'rror', 'game begin', 'bot 1 ', 'bot 32 ', 'bot 63 ')):
        say('  log:', l.strip()[:200])
want = 2 * per
names = set(m.group(1) for l in spawns2 for m in [re.search(r'(?:bot|player) "([^"]*)"', l)] if m)
import shutil
try: shutil.copy(G.GAMELOG, paths.report('bigmatch_game_internal.log'))
except Exception as e: say('game log copy failed:', e)
try: shutil.copy(os.path.join(paths.GAME, 'fh_console.log'), paths.report('bigmatch_fh_console.log'))
except Exception as e: say('console log copy failed:', e)
say('RESULT: %d of %d fighters spawned (%d spawn lines), game %s' % (len(names), want, len(spawns2), 'running' if alive else 'GONE'))
save()
