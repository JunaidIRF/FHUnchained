r"""pad_map.py (read only, in a match): which controller buttons the game uses for which action. The local player's Actor +0x468 = InputActionMap; its
fields (re layout) point to InputAction objects (+8 ButtonID = PadButton enum, +0x38 sub actions = button combinations)."""
import os, re, sys, subprocess
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G, fhmem, time
BTN = ['A', 'X', 'Y', 'B', 'Down', 'Left', 'Up', 'Right', 'Back', 'Start', 'LT', 'LB', 'RT', 'RB', 'L3', 'R3']
if '--start' in sys.argv: G.start(); G.menu(); G.match(); time.sleep(12)
m = fhmem.Game(); f = 0
for l in G.log_since(0):
    g = re.search(r'fighter ([0-9A-Fa-f]{16}) player', l)
    if g: f = int(g.group(1), 16)
a = m.q(f + 0x668); mp = m.q(a + 0x468); print('actor %x map %x vt %x' % (a, mp, m.q(mp) - m.base))
lay = subprocess.run([sys.executable, os.path.join(paths.REPO, 'research', 'ghidra', 'q.py'), 'layout', 'InputActionMap'], capture_output=True, text=True).stdout
def btn(p, d=0):
    b = m.d(p + 8); s = BTN[b] if b is not None and b < 16 else '-'
    arr, n = m.q(p + 0x38), (m.d(p + 0x40) or 0) & 0x3fff
    if n and n < 8 and d < 2: s += '(' + '+'.join(btn(m.q(arr + 8 * i), d + 1) for i in range(n)) + ')'
    return s
use = {}
for l in lay.splitlines():
    g = re.match(r'\s+\+0x([0-9a-f]+)\s+type 0x15/0x15\s+(\S+)\s+InputAction', l)
    if not g: continue
    p = m.q(mp + int(g.group(1), 16))
    if 0x10000 < p < 0x7fffffffffff: use.setdefault(btn(p), []).append(g.group(2))
for k in sorted(use): print('%-18s %s' % (k, ' '.join(use[k])))
if '--start' in sys.argv: G.stop()
