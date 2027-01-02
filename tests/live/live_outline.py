r"""live_outline.py [running | practice]: the outline around a fighter (fh_fighter line): four pictures from the same place: none, green around the enemy, red, and none again. Counts the
pixels of the colour (build\reports\live_outline_*.bmp)."""
from live_copy import *
from PIL import Image
def shot(n, rgb):
    p = paths.report('live_outline_%s.bmp' % n).replace('\\', '/'); G.cmd('fh_shot ' + p, .8); time.sleep(.8)
    im = Image.open(p).convert('RGB'); im.thumbnail((960, 540)); c = sum(1 for q in im.getdata() if all(abs(a - b) < 70 for a, b in zip(q, rgb))); say('   ', n, 'pixels near the colour:', c); return c
MODE = next((x for x in sys.argv[1:] if x != 'running'), 'Elimination')
if 'running' not in sys.argv:
    if not G.pid(): G.start(); G.menu()
    for c in ('fh_teamsize 1 1', 'fh_teamsize 2 1'): G.cmd(c)
    G.match(timeout=420, mode=MODE if MODE != 'practice' else None); time.sleep(9)
for r in ('AllowMovement', 'AllowLightAttack', 'AllowStrongAttack'): G.cmd('fh_rule %s 0' % r)
l = [x for x in G.cmd('fh_fighters', 5) if ' team ' in x]; say(l); me = G.cmd('fh_fighter')[-1:]; foe = next(re.match(r'(.+?)  team', x.lstrip('| '))[1] for x in l if 'BOT' in x)
say('enemy:', foe); run('fh_teleport me to ' + foe.replace('[BOT]', '')); time.sleep(2); at = [[float(v) for v in re.search(r' at (\S+) (\S+) (\S+)', x).groups()] for x in G.cmd('fh_fighters', 5) if ' team ' in x and ' at ' in x]; run('fh_camera %.2f %.2f %.2f 0 -8' % (at[1][0], at[1][1] - 3.2, at[1][2] + 1.6)); run('fh_teleport me %.2f %.2f %.2f' % (at[1][0] + 3, at[1][1] + 2, at[1][2] + .3)); time.sleep(1); G0 = shot('none', (0, 255, 0))
run('fh_fighter line %s 00ff00ff 60000' % foe.split()[0]); time.sleep(1.5); g = shot('green', (0, 255, 0)); run('fh_fighter line %s ff0000ff 60000' % foe.split()[0]); time.sleep(1); r = shot('red', (255, 0, 0)); R0 = None
run('fh_fighter line %s ff0000ff 0' % foe.split()[0]); time.sleep(1); z = shot('off', (255, 0, 0))
run('fh_fighter line %s 00ff00ff 60000' % foe.split()[0]); time.sleep(1); g2 = shot('again', (0, 255, 0)); ck(g2 > G0 + 60, 'and green again (%d)' % g2); ck(g > G0 + 60, 'green around him (%d, before %d)' % (g, G0)); ck(r > z + 60, 'red, and off again (%d, %d)' % (r, z)); run('fh_camera 0'); say([l[:160] for l in G.log_since(0) if '~ outline' in l][-4:]); ck(bool(G.pid()), 'game running'); finish('live_outline.txt')
