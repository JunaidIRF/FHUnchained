"""localplayers.py: the game's local players list (DAT_1443743c0: +8 array of handles, +0x10 count) and each
player's slot index (+0x28), plus the lobby ready flag (*(DAT_1442bba58 + 0xd8) + 0x418). Read only."""
import sys, os
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhmem
m = fhmem.Game()
mgr = m.q(m.base + 0x43743c0)
arr, cnt = m.q(mgr + 8), (m.d(mgr + 0x10) or 0)
print('local players: mgr %x raw %08x count %d' % (mgr, cnt, cnt & 0x3FFF))
for i in range(cnt & 0x3FFF if cnt & 0xFFFC000 else 0):
    h = m.q(arr + 8 * i); o = m.q(h) if h else 0
    print('  [%d] handle %x obj %x slot +0x28 = %s' % (i, h, o, m.i(o + 0x28) if o else None))
g = m.q(m.base + 0x42bba58); f = m.q(g + 0xd8) if g else 0
print('ready flag object %x flag +0x418 = %s' % (f, m.rd(f + 0x418, 1)[0] if f else None))
