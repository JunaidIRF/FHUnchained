r"""fhtwo_arcade.py: two games on this PC (fhtwo.py): an arcade quest for two over the LAN (fh_arcadecoop 1): A plays it, B joins. Both walk and fight with
fh_pad: no step may differ, and every fighter has the same modifiers on both, also an enemy with six of them (the game's own list has four places).
The quest is the one of live_modifiers.py, deleted afterwards. Usage: python fhtwo_arcade.py"""
import json, os, re, sys, time
import fhtwo as T, fhtwo_modes as M
A, B = T.A, T.B
with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'live_modifiers.py'), encoding='utf-8') as f: src = f.read()
q = {'json': json, 'os': os, 're': re, 'paths': M.paths}
exec(src[src.index("D = json.loads("):src.index("def arcade():")], q)          # what is in the quest
exec(re.search(r"(?m)^    (json\.dump\(\{'id': 'weekly'.*)$", src)[1], q)        # and the file
try:
    T.leave()
    for c in ('fh_gamemode 0', 'fh_mods clear', 'fh_teamsize 0', 'fh_arcadecoop 1', 'fh_arcade zz_live_modifiers'): M.out(A, c)
    a = T._size(A); A.cmd('fh_arcade /play')
    T._state(A, r"to '(Team|Character) Selection'", 90, a); b = T.join(); time.sleep(2)
    if T.where(A) == 'Team Selection': T.teams(together=True)
    M.since = T.fight(a, b); time.sleep(12); M.ok('start'); T.walks()
    x, y = M.on(A), M.on(B)
    for n in sorted(x): print('   %s: %s' % (n, x[n]))
    M.same('modifiers of every fighter', x, y); M.play('arcade', 16)
    print('PASS  arcade' if not M.bad else 'FAIL  arcade', M.heads(A), M.heads(B))
except Exception as e: print('FAIL  arcade', type(e).__name__, str(e)[:250])
finally:
    if os.path.exists(q['QUEST']): os.remove(q['QUEST'])
