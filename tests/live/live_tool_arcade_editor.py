r"""live_tool_arcade_editor.py: the in-game arcade quest editor with key presses posted to the game window (game in the
menu). Arcade page -> Up (wraps to "Quest editor") -> Enter -> New quest -> Quest name: Enter, type zz_tooltest, Enter
-> Down to "Save and put it on the Weekly card" -> Enter: custom_arcade\zz_tooltest.json (valid, builder block, the
name) and the game puts it on the Weekly card; Esc x3 closes. Then the real weekly back and the test quest deleted.
Report: build/reports/live_tool_arcade_editor.txt"""
import os, sys, time, ctypes, json
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G
from winkeys import game_window, key, chars

REPORT = paths.report('live_tool_arcade_editor.txt')
QUEST = os.path.join(paths.MOD, 'custom_arcade', 'zz_tooltest.json')
u32 = ctypes.windll.user32
lines, fails = [], []
def say(*a):
    s = ' '.join(str(x) for x in a); print(s, flush=True); lines.append(s)
def check(ok, what):
    say(('PASS ' if ok else 'FAIL ') + what)
    if not ok: fails.append(what)

say('live tool arcade editor', time.strftime('%Y-%m-%d %H:%M'))
pid = G.pid()
hwnd = game_window(pid) if pid else None
check(bool(hwnd), 'game window found (pid %s)' % pid)
if not hwnd: open(REPORT, 'w').write('\n'.join(lines) + '\n'); sys.exit(1)
check(not os.path.exists(QUEST), 'no zz_tooltest.json before')
u32.SetForegroundWindow(hwnd); time.sleep(0.5)
pos = G.log_size()
try:
    G.cmd('fh_overlay arcade', 10); time.sleep(1.5)
    key(hwnd, 'up'); key(hwnd, 'enter'); time.sleep(0.5)          # Quest editor (the last item)
    key(hwnd, 'down'); key(hwnd, 'enter')                         # New quest
    key(hwnd, 'down'); key(hwnd, 'enter'); time.sleep(0.4)        # Quest name: edit
    chars(hwnd, 'zz_tooltest'); key(hwnd, 'enter')
    for _ in range(10): key(hwnd, 'down')                         # row 12 = Save and put it on the Weekly card
    key(hwnd, 'enter'); time.sleep(2.0)
    ok = os.path.exists(QUEST)
    check(ok, 'custom_arcade\\zz_tooltest.json saved')
    if ok:
        q = json.load(open(QUEST, encoding='utf-8'))
        b = q.get('builder', {})
        check(b.get('version') == 3 and b.get('name') == 'zz_tooltest' and len(b.get('chapters', [])) == 1 and len(q['obj']['data']['encounters']) == 1,
              'the file: builder v3, the typed name, 1 chapter and 1 mission')
    log = [l.strip() for l in G.log_since(pos)]
    say('    log:', [l[15:110] for l in log if 'arcade' in l.lower()][:8])
    check(any("custom quest 'zz_tooltest' is on the Weekly card" in l for l in log), 'the game: zz_tooltest is on the Weekly card')
    for _ in range(3): key(hwnd, 'esc')
    time.sleep(0.5)
    out = G.cmd('fh_overlay', 10)
    check(any('Overlay open' in l for l in out), 'Esc x3 closed the overlay (%s)' % out)
    if any('Overlay open' in l for l in out): G.cmd('fh_overlay', 10)
finally:
    out = G.cmd('fh_arcade off', 10)
    say('    fh_arcade off:', out)
    if os.path.exists(QUEST): os.remove(QUEST)
    check(not os.path.exists(QUEST), 'test quest deleted, real weekly back')
check(bool(G.pid()), 'game still running')
say('RESULT: %d failed' % len(fails), fails)
open(REPORT, 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
