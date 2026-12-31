r"""live_tool_gear.py: drives the in-game tool's Gear page with key presses posted to the game window. Game in the menu.
  1. fh_overlay gear, Enter on the first entry -> "All heroes (defaults)"
  2. Down x9 to "Currency (next start)", Right -> [all] currency changes in save\gear.ini, Left -> back
  3. Down to "Dev gear pieces", Right -> dev_gear flips, Right again -> back
  4. Down to Single pieces, Enter, Enter (Helm), Esc, Esc: gear.ini unchanged
  5. Esc to the hero list, Esc, Esc (closed)
gear.ini is backed up first and written back byte for byte at the end.
Report: build/reports/live_tool_gear.txt"""
import os, sys, time, ctypes, configparser
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G
from winkeys import game_window, key

REPORT = paths.report('live_tool_gear.txt')
GEAR = os.path.join(paths.MOD, 'save', 'gear.ini')
u32 = ctypes.windll.user32
lines, fails = [], []
def say(*a):
    s = ' '.join(str(x) for x in a); print(s, flush=True); lines.append(s)
def check(ok, what):
    say(('PASS ' if ok else 'FAIL ') + what)
    if not ok: fails.append(what)
def all_val(k):
    c = configparser.RawConfigParser(strict=False)
    c.read(GEAR, encoding='utf-8')
    return c.get('all', k, fallback='').strip() if c.has_section('all') else ''

say('live tool gear', time.strftime('%Y-%m-%d %H:%M'))
backup = open(GEAR, 'rb').read()
try:
    pid = G.pid()
    hwnd = game_window(pid) if pid else None
    check(bool(hwnd), 'game window found (pid %s)' % pid)
    if not hwnd: raise SystemExit
    u32.SetForegroundWindow(hwnd); time.sleep(0.5)
    cur0, dev0 = all_val('currency'), all_val('dev_gear')
    say('    before: currency=%r dev_gear=%r' % (cur0, dev0))
    G.cmd('fh_overlay gear', 10); time.sleep(1.5)
    key(hwnd, 'enter'); time.sleep(0.5)
    for _ in range(9): key(hwnd, 'down')
    key(hwnd, 'right'); time.sleep(0.6)
    cur1 = all_val('currency')
    check(cur1 != '' and cur1 != cur0, 'Currency: Right -> %r (was %r)' % (cur1, cur0))
    key(hwnd, 'left'); time.sleep(0.6)
    check(all_val('currency') == (cur0 or '999999'),'Currency: Left -> %r' % all_val('currency'))
    key(hwnd, 'down'); key(hwnd, 'right'); time.sleep(0.6)
    dev1 = all_val('dev_gear')
    check(dev1 in ('0', '1') and dev1 != ('0' if dev0 == '0' else '1'), 'Dev gear: Right -> %r (was %r)' % (dev1, dev0))
    key(hwnd, 'right'); time.sleep(0.6)
    check(all_val('dev_gear') == ('0' if dev0 == '0' else '1'), 'Dev gear: Right again -> %r' % all_val('dev_gear'))
    # single pieces of [all]: in and out again without a change (Down from Dev gear = Single pieces)
    mid = open(GEAR, 'rb').read()
    key(hwnd, 'down'); key(hwnd, 'enter'); key(hwnd, 'enter'); time.sleep(0.5)      # Single pieces -> Helm
    key(hwnd, 'esc'); key(hwnd, 'esc'); time.sleep(0.3)                              # back to the All heroes page
    check(open(GEAR, 'rb').read() == mid, 'Single pieces -> Helm and back: gear.ini unchanged')
    key(hwnd, 'esc'); key(hwnd, 'esc'); key(hwnd, 'esc'); time.sleep(0.5)
    out = G.cmd('fh_overlay', 10)
    check(any('Overlay open' in l for l in out), 'Esc x5 closed the overlay (%s)' % out)
    if any('Overlay open' in l for l in out): G.cmd('fh_overlay', 10)
    check(bool(G.pid()), 'game still running')
finally:
    open(GEAR, 'wb').write(backup)
    check(open(GEAR, 'rb').read() == backup, 'gear.ini written back as it was')
    say('RESULT: %d failed' % len(fails), fails)
    open(REPORT, 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
