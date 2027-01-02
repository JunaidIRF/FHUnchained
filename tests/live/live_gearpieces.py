r"""live_gearpieces.py: several pieces of one part (fh_gear pieces n). The pieces come into the running game's inventory and its save; one of them worn (the loadout of the save is changed for it, the game is
closed then) is still worn after the start and in a match; with fewer pieces the loadout goes back to the first one. gear.ini and the inventory are put back at the end."""
import re, shutil
from live_copy import *
from PIL import Image
D = os.path.join(G.GAME, 'FHUnchained', 'save'); FILES = [os.path.join(D, f) for f in ('inventory.json', 'gear.ini', os.path.join('..', 'offline.ini'))]
for f in FILES: shutil.copy2(f, f + '.test')
def items(): return json.load(open(FILES[0], encoding='utf-8'))['items']
def ids(part): return sorted(i['id'] for i in items() if re.match('0000b6e3-%04x-%04x-' % (H, part), i['id']))
def worn(part): return [g for i in items() for g in ((i.get('obj') or {}).get('data') or {}).get('gear', []) if re.match('0000b6e3-%04x-%04x-' % (H, part), g)]
def until(f, s=40):
    t = time.time()
    while time.time() - t < s:
        try:
            if f(): return True
        except ValueError: pass                       # (just being written)
        time.sleep(2)
    return bool(f())
def ID(part, no): return '0000b6e3-%04x-%04x-%04x-000000000000' % (H, part, no - 1)
def close(): G.stop(); time.sleep(4)
def begin(): G.start(); G.menu(); time.sleep(8); G.cmd('fh_looks 0')      # (Mixed looks would hide the gear's own look)
NAME = re.search(r'(?m)^name=(.*)$', open(os.path.join(G.GAME, 'FHUnchained', 'offline.ini'), encoding='utf-8-sig').read())[1].strip()
def duel(): G.cmd('fh_match hero 1141287975'); say('match:', G.match(timeout=420, mode='Duel')[:60]); time.sleep(12)      # Warden
def shot(name):                                     # from the front and the back
    me = [float(v) for v in re.search(r' at (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)', [l for l in G.cmd('fh_fighters', 5) if NAME in l and ' at ' in l][0]).groups()]; im = Image.new('RGB', (1280, 360))
    for i, (dx, dy, hd) in enumerate(((0, 2.2, 180), (0, -2.2, 0))):
        G.cmd('fh_camera %.2f %.2f %.2f %d -6' % (me[0] + dx, me[1] + dy, me[2] + 1.3, hd)); time.sleep(.6); f = paths.report('live_gearpieces.bmp').replace('\\', '/'); G.send('fh_shot ' + f); time.sleep(1)
        im.paste(Image.open(f).convert('RGB').resize((640, 360)), (640 * i, 0))
    G.cmd('fh_camera 0'); im.save(paths.report('gearpieces_%s.png' % name))
try:
    if not G.pid(): begin()
    H = int([l for l in open(os.path.join(G.GAME, 'FHUnchained', 'gear_heroes.txt'), encoding='utf-8') if '|Warden|' in l][0].split('|')[0])
    say('   ', G.cmd('fh_gear Warden 1', 40)[-2:]); say('   ', G.cmd('fh_gear Warden pieces 3', 40)); r = G.cmd('fh_gear Warden chest 2 look 25', 40); G.cmd('fh_gear Warden arms 2 look 25', 40); G.cmd('fh_gear Warden weapon3 2 look 60', 40); say('   ', r); G.cmd('fh_gear Warden helm 3 perks 1,4', 40)
    ck(any('12 more piece' in l for l in r), 'the console names the number of the others'); ck(all(len(l) <= 110 for l in r), 'short lines')
    ck(until(lambda: all(len(ids(p)) == 3 for p in range(6))), 'three of each part in the inventory of the running game (its save): %s' % [len(ids(p)) for p in range(6)])
    say('    worn:', [worn(p) for p in range(6)]); close()
    t = open(FILES[0], encoding='utf-8').read(); n = 0; P = [p for p in range(6) if worn(p)]
    for p in P:
        for w in set(worn(p)):                        # only inside the loadouts: "gear":[...]
            t = re.sub(r'"gear"\s*:\s*\[[^\]]*\]', lambda m: m[0].replace(w, ID(p, 2)), t); n += 1
    ck(n == len(P) > 0, 'the loadout is changed: parts %s' % P); open(FILES[0], 'w', encoding='utf-8', newline='').write(t)
    begin(); G.cmd('fh_gear Warden gearlevel 29', 40); G.cmd('fh_gear Warden gearlevel 30', 40); time.sleep(15)        # (a change, so that it is saved again)
    ck(all(set(worn(p)) == {ID(p, 2)} for p in P), 'after the start: the second ones are worn: %s' % [worn(p) for p in P])
    duel(); shot('second'); ck(bool(G.pid()), 'a match with them')
    say('   ', G.cmd('fh_gear Warden pieces 1', 40)[-3:]); close()
    begin(); G.cmd('fh_gear Warden gearlevel 29', 40); G.cmd('fh_gear Warden gearlevel 30', 40); ck(until(lambda: all(len(ids(p)) == 1 for p in range(6))), 'pieces 1: one of each again after the start')
    ck(all(set(worn(p)) == {ID(p, 1)} for p in P), 'the loadout wears the first ones: %s' % [worn(p) for p in P])
    duel(); shot('first'); ck(bool(G.pid()), 'a match with them')
except Exception as e: ck(False, '%s: %s' % (type(e).__name__, str(e)[:200]))
finally:
    close()
    for f in FILES: shutil.move(f + '.test', f)
    say('the files are back')
finish('live_gearpieces.txt')
