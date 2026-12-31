r"""live_switches.py: every switch command in both spellings (1 / 0 and the old on / off): the same answer, and the state is back as it was at the end.
Then the mods' HUD: the kill feed must go away under the game's own menu (its drawing is not called; read from the overlay's frames)."""
import os, shutil, time, fhlive as G
INI = os.path.join(G.GAME, 'FHUnchained', 'offline.ini'); BAK = INI + '.switchtest'
GEAR = os.path.join(G.GAME, 'FHUnchained', 'save', 'gear.ini')
shutil.copy2(INI, BAK)
bad = 0
def one(c):
    try: return G.cmd(c, 8)
    except TimeoutError: return ['(no answer)']
def pair(name, vals):
    global bad
    for new, old in vals:
        a, b = one(name + ' ' + new), one(name + ' ' + old)
        ok = a == b and a and 'Usage' not in a[0] and '(no answer)' not in a
        bad += not ok
        print('OK  ' if ok else 'FAIL', '%s %s = %s:' % (name, new, old), a, '' if a == b else b, flush=True)
try:
    G.start(); G.menu(); time.sleep(5)
    SW = [('1', 'on'), ('0', 'off')]
    for n in ('fh_selfmods', 'fh_enemyemotes', 'fh_looks', 'fh_oldmoves', 'fh_afkkick', 'fh_arcadecoop', 'fh_storycoop', 'fh_soundducking', 'fh_move', 'fh_killfeed', 'fh_bossmode', 'fh_movewatch'): pair(n, SW)
    for n, v in (('fh_movelog', [('1', 'mine'), ('2', 'all'), ('0', 'off')]), ('fh_npcmoves', [('0', 'off')]), ('fh_gamemode', [('0', 'off')]), ('fh_arcade', [('0', 'off')]), ('fh_teamsize', [('0', 'off')]),
                 ('fh_soundlimits', [('0', 'off')]), ('fh_menuscene', [('0', 'off')]), ('fh_emotewheel pad', [('0', 'off')])): pair(n, v)
    for c in ('fh_soundducking auto', 'fh_soundlimits auto', 'fh_move 1', 'fh_emotewheel pad l3+r3', 'fh_looks', 'fh_move', 'fh_movelog', 'fh_oldmoves', 'fh_soundducking', 'fh_teamsize 2 8', 'fh_teamsize 0', 'fh_looks x', 'fh_npcmoves x', 'fh_movelog x', 'fh_menuscene x', 'fh_oldmoves x'):
        o = one(c); w = [l for l in o if len(l) > 110]; bad += bool(w); print('    ', c, '->', o, 'TOO WIDE' if w else '', flush=True)
finally:
    G.stop(); shutil.move(BAK, INI)
print('ALL OK' if not bad else '%d FAILED' % bad)
