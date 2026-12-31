r"""live_tool_arcade.py: the in-game tool's Arcade page in the game menu: Up (to "Make it"), Enter -> the random quest
is made (custom_arcade\random_quest.json) and put on the Weekly card (the game's answer in the log). Then the real
weekly back and the test quest deleted. Report build/reports/live_tool_arcade.txt."""
import os, sys, time, json
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G
from winkeys import game_window, key
QUEST = os.path.join(paths.MOD, 'custom_arcade', 'random_quest.json')
lines, fails = [], []
def say(*a):
    s = ' '.join(str(x) for x in a); print(s, flush=True); lines.append(s)
def check(ok, what):
    say(('PASS ' if ok else 'FAIL ') + what)
    if not ok: fails.append(what)
existed = os.path.exists(QUEST)
hwnd = game_window(G.pid())
pos = G.log_size()
G.cmd('fh_overlay arcade', 10); time.sleep(1.2)
key(hwnd, 'up'); key(hwnd, 'up'); key(hwnd, 'enter'); time.sleep(3)      # Up x2: past "Quest editor" to "Make it..."
log = G.log_since(pos)
made = [l for l in log if 'arcade: random_quest made' in l]
weekly = [l for l in log if "custom quest 'random_quest' is on the Weekly card" in l]
check(bool(made), 'quest made: %s' % (made[0].strip()[15:] if made else 'no'))
ok_json = False
if os.path.exists(QUEST):
    try: d = json.load(open(QUEST, encoding='utf-8')); ok_json = len(d['obj']['data']['encounters']) == 4
    except Exception as e: say('json error', e)
check(ok_json, 'custom_arcade/random_quest.json valid, 4 chapters')
check(bool(weekly), 'the game put it on the Weekly card: %s' % (weekly[0].strip()[15:] if weekly else [l.strip()[15:110] for l in log if 'rcade' in l][:4]))
key(hwnd, 'esc'); key(hwnd, 'esc'); time.sleep(0.5)
G.cmd('fh_arcade off', 10)
if not existed and os.path.exists(QUEST): os.remove(QUEST)
check(bool(G.pid()), 'game still running')
say('RESULT: %d failed' % len(fails), fails)
open(paths.report('live_tool_arcade.txt'), 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
