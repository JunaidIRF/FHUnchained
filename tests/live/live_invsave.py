r"""live_invsave.py: is a change of the inventory (here the gear) still saved, without the hitch every 3 s (version_proxy.c inventory_step)? In the menu and in a match; then
the frames of a match: none may be long at a steady pace. The save is put back at the end (the game is closed for it)."""
import re, shutil
from live_copy import *
S = os.path.join(G.GAME, 'FHUnchained', 'save', 'inventory.json'); shutil.copy2(S, S + '.test')
def change(cmd, limit, what):
    pos = G.log_size(); t = time.time(); run(cmd)
    try: say('   ', G.wait_log(r'inventory: saved', limit, since=pos)[:120], '%.1f s after' % (time.time() - t)); ck(True, what)
    except Exception as e: say(e); ck(False, what)
try:
    if not G.pid(): G.start(); G.menu()
    time.sleep(8); run('fh_gear Warden')
    change('fh_gear Warden gearlevel 26', 15, 'saved in the menu'); change('fh_gear Warden gearlevel 27', 15, 'saved in the menu again')
    a = open(S, encoding='utf-8').read(); json.loads(a); ck(True, 'the file is whole (%d bytes)' % len(a))
    match(); pos = G.log_size(); time.sleep(62)
    f = [re.search(r'frames: (\d+) in 10 s, avg ([\d.]+) ms.*worst ([\d.]+) ms, over 33 ms (\d+), over 50 ms (\d+)', l) for l in G.log_since(pos)]; f = [[float(v) for v in m.groups()] for m in f if m]
    for m in f: say('    %d frames in 10 s, avg %.1f ms, worst %.1f ms, over 33 ms %d, over 50 ms %d' % tuple(m))
    ck(sum(m[4] for m in f[1:]) <= 2, 'no steady hitch: %d frames over 50 ms in %d s' % (sum(m[4] for m in f[1:]), 10 * len(f[1:])))
    ck(not any('inventory: saved' in l for l in G.log_since(pos)), 'nothing written in the match without a change')
    change('fh_gear Warden gearlevel 30', 60, 'a change in a match is saved, too')
finally: G.stop(); time.sleep(3); shutil.move(S + '.test', S); say('the save is back')
finish('live_invsave.txt')
