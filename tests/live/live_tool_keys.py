r"""live_tool_keys.py: drives the in-game tool (overlay pages) with key presses posted to the game window (the
overlay reads them through its window hook, like real keys) and checks the log. Game running in the menu.
  1. Settings: Right on "Players per team" -> fh_maxplayers 1, Left -> 0
  2. Moves: Enter (first hero), Enter (first attack), Down x2 (third row), Right -> a change line in the hero's file,
     Left -> removed again (file back as before)
  3. Esc back to the panel and closed
Report: build/reports/live_tool_keys.txt"""
import os, sys, time, ctypes, glob
from ctypes import wintypes
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G

REPORT = paths.report('live_tool_keys.txt')
MOVESETS = os.path.join(paths.MOD, 'movesets')
u32 = ctypes.windll.user32
lines, fails = [], []
def say(*a):
    s = ' '.join(str(x) for x in a); print(s, flush=True); lines.append(s)
def check(ok, what):
    say(('PASS ' if ok else 'FAIL ') + what)
    if not ok: fails.append(what)

from winkeys import game_window, key
def files_text():
    return {os.path.basename(f): open(f, encoding='utf-8').read() for f in glob.glob(os.path.join(MOVESETS, '*.txt'))}

say('live tool keys', time.strftime('%Y-%m-%d %H:%M'))
pid = G.pid()
hwnd = game_window(pid) if pid else None
check(bool(hwnd), 'game window found (pid %s)' % pid)
if not hwnd: open(REPORT, 'w').write('\n'.join(lines) + '\n'); sys.exit(1)
u32.SetForegroundWindow(hwnd); time.sleep(0.5)

# 1. Settings
G.cmd('fh_maxplayers 0', 10)
pos = G.log_size()
G.cmd('fh_overlay settings', 10); time.sleep(1.0)
key(hwnd, 'right'); time.sleep(0.6)
got = [l for l in G.log_since(pos) if 'settings command: fh_maxplayers' in l]
check(any('fh_maxplayers 1' in l for l in got), 'Settings: Right on Players per team -> fh_maxplayers 1 (%s)' % [l.strip()[-30:] for l in got])
pos = G.log_size()
key(hwnd, 'left'); time.sleep(0.6)
got = [l for l in G.log_since(pos) if 'settings command: fh_maxplayers' in l]
check(any('fh_maxplayers 0' in l for l in got), 'Settings: Left -> fh_maxplayers 0')
key(hwnd, 'esc'); time.sleep(0.5)

# 2. Moves
before = files_text()
pos = G.log_size()
G.cmd('fh_overlay moves', 10); time.sleep(1.5)
key(hwnd, 'enter'); key(hwnd, 'enter'); key(hwnd, 'down'); key(hwnd, 'down'); key(hwnd, 'right'); time.sleep(1.0)
mid = files_text()
tl = [l for l in G.log_since(pos) if 'tool: moves:' in l or 'fh_move reload' in l]
say('    log:', [l.strip()[15:90] for l in tl])
added = {k: v for k, v in mid.items() if before.get(k) != v}
check(bool(added), 'Moves: Right on the third row -> a change line in %s' % list(added))
key(hwnd, 'left'); time.sleep(1.0)
after = files_text()
check(after == before, 'Moves: Left -> the files are back as before')
for _ in range(4): key(hwnd, 'esc')              # attack -> attacks -> heroes -> panel -> closed
time.sleep(0.5)
out = G.cmd('fh_overlay', 10)                     # a toggle: it opens now if the Esc presses closed it
check(any('Overlay open' in l for l in out), 'Esc x4 closed the overlay (%s)' % out)
if any('Overlay open' in l for l in out): G.cmd('fh_overlay', 10)   # close it again
check(bool(G.pid()), 'game still running')
say('RESULT: %d failed' % len(fails), fails)
open(REPORT, 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
