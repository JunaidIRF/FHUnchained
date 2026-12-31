r"""live_tool_timings.py: the in-game Moves page's timings level with key presses posted to the game window (game in
the menu). Moves -> Warden (Up x4 from the top: 35th of 39) -> Attack_LL_Strike (Down x25) -> Up x3 = "Timings and
links" -> Enter -> Right on row 0 (link 0 opens): movesets\Warden.txt gets "move 45627382 link0_start 13" (the line
OfflineTool writes, tests/unit/test_tool_timings.ps1) and fh_move reload; Left -> the files exactly as before; Esc x5 closes.
Report: build/reports/live_tool_timings.txt"""
import os, sys, time, ctypes, glob
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G
from winkeys import game_window, key

REPORT = paths.report('live_tool_timings.txt')
MOVESETS = os.path.join(paths.MOD, 'movesets')
u32 = ctypes.windll.user32
lines, fails = [], []
def say(*a):
    s = ' '.join(str(x) for x in a); print(s, flush=True); lines.append(s)
def check(ok, what):
    say(('PASS ' if ok else 'FAIL ') + what)
    if not ok: fails.append(what)
def files_text():
    return {os.path.basename(f): open(f, encoding='utf-8').read() for f in glob.glob(os.path.join(MOVESETS, '*.txt'))}

say('live tool timings', time.strftime('%Y-%m-%d %H:%M'))
pid = G.pid()
hwnd = game_window(pid) if pid else None
check(bool(hwnd), 'game window found (pid %s)' % pid)
if not hwnd: open(REPORT, 'w').write('\n'.join(lines) + '\n'); sys.exit(1)
u32.SetForegroundWindow(hwnd); time.sleep(0.5)
before = files_text()
pos = G.log_size()
G.cmd('fh_overlay moves', 10); time.sleep(1.5)
for _ in range(4): key(hwnd, 'up')
key(hwnd, 'enter')
for _ in range(25): key(hwnd, 'down')
key(hwnd, 'enter')
for _ in range(3): key(hwnd, 'up')
key(hwnd, 'enter'); time.sleep(0.5)
key(hwnd, 'right'); time.sleep(1.0)
mid = files_text()
w = mid.get('Warden.txt', '')
check('move 45627382 link0_start 13 ; Warden: Attack_LL_Strike (Attack_LL_Strike), link to Link To Attack_LL_Recoveries' in w,
      'Right on link 0 opens -> the line OfflineTool writes')
log = [l.strip() for l in G.log_since(pos) if 'tool: moves:' in l or 'fh_move: ' in l]
say('    log:', [l[15:100] for l in log])
check(any('fh_move: 1 edit' in l for l in log) or any('fh_move:' in l and 'edit(s)' in l for l in log), 'fh_move reload ran')
key(hwnd, 'left'); time.sleep(1.0)
check(files_text() == before, 'Left -> the files exactly as before')
for _ in range(5): key(hwnd, 'esc')
time.sleep(0.5)
out = G.cmd('fh_overlay', 10)
check(any('Overlay open' in l for l in out), 'Esc x5 closed the overlay (%s)' % out)
if any('Overlay open' in l for l in out): G.cmd('fh_overlay', 10)
check(bool(G.pid()), 'game still running')
say('RESULT: %d failed' % len(fails), fails)
open(REPORT, 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
