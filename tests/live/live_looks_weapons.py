r"""live_looks_weapons.py [names ...]: soldiers' weapons in Mixed looks (src/features/looks_weapons.h): the list has them, and the hero holds them in a match (one match for each name; pictures
build\reports\live_sw_*.png). The choices and the switch are put back at the end."""
import os, re, shutil, sys, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G
from PIL import Image
NAMES = sys.argv[1:] or ['Footman, knight: sword and shield', 'Pikeman, viking: spear and shield']
fails = []
def ck(ok, what): print(('PASS ' if ok else 'FAIL ') + what, flush=True); ok or fails.append(what)
LIST = os.path.join(G.GAME, 'FHUnchained', 'looks_list.txt'); INI = os.path.join(G.GAME, 'FHUnchained', 'save', 'mixed_looks.ini'); KEEP = INI + '.test'
if not G.pid(): G.start(); G.menu()
was = G.cmd('fh_looks')[-1]; print(was); os.path.exists(INI) and shutil.copyfile(INI, KEEP); p = 0; G.cmd('fh_looks 1')
for _ in range(100):
    t = open(LIST, encoding='utf-8', errors='replace').read() if os.path.exists(LIST) else ''
    if t.startswith('#12 ') and 'Soldiers|weapon|' in t: break
    time.sleep(2)
W = {m[2]: m[1] for m in re.finditer(r'(?m)^Soldiers\|weapon\|(\d+)\|([^|]+)\|', t)}
print([l[:160] for l in G.log_since(0) if "soldiers' weapons" in l]); ck(len(W) >= 50, 'weapons in the list: %d' % len(W))
heroes = sorted({l.split('|')[0] for l in t.splitlines()[1:] if '|slots|' in l})
try:
    for k, n in enumerate(NAMES):
        for h in heroes: G.cmd('fh_looks %s weapon %s' % (h, W[n]), 8)
        [G.cmd(c) for c in ('fh_teamsize 1 1', 'fh_teamsize 2 1')]; p = G.log_size(); G.match(timeout=420, mode='Elimination'); time.sleep(7); [G.cmd('fh_rule %s 0' % r) for r in ('AllowMovement', 'AllowLightAttack', 'AllowStrongAttack', 'AllowGuardBreak')]; G.cmd('fh_input guard r'); time.sleep(1); ims = []
        w = [l.split('] ', 1)[1][:150] for l in G.log_since(p) if '~ looks:' in l and 'weapon' in l]; print('  ', n, W[n], w[:4], flush=True); ck(any('wears weapon1 ' + W[n] in l for l in w), n + ': he has it')
        me = [float(v) for v in re.search(r' at (\S+) (\S+) (\S+)', [l for l in G.cmd('fh_fighters', 5) if ' team 1 ' in l][0]).groups()]
        for dx, dy, hd in ((0, -2.1, 0), (2.1, 0, 270), (0, 2.1, 180), (-2.1, 0, 90)):
            G.cmd('fh_camera %.2f %.2f %.2f %d -6' % (me[0] + dx, me[1] + dy, me[2] + 1.3, hd)); time.sleep(.6); f = paths.report('live_sw.bmp').replace('\\', '/'); G.send('fh_shot ' + f); time.sleep(.8); ims.append(Image.open(f).convert('RGB').resize((640, 360)))
        im = Image.new('RGB', (1280, 720)); [im.paste(x, (640 * (i % 2), 360 * (i // 2))) for i, x in enumerate(ims)]; G.cmd('fh_input 0'); im.save(paths.report('live_sw_%d.png' % k)); G.cmd('fh_camera 0'); G.cmd('fh_lan leave'); time.sleep(14)
finally:
    if os.path.exists(KEEP): shutil.move(KEEP, INI)
    elif os.path.exists(INI): os.remove(INI)
    G.cmd('fh_looks 1'); G.cmd('fh_looks %d' % (': Mixed looks is on' in was)); ck(bool(G.pid()), 'game running')
print('RESULT:', fails or 'ALL PASS'); sys.exit(bool(fails))
