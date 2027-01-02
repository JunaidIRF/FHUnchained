r"""live_mixlooks.py <folder for pictures>: mixed armour (src/features/mixlooks.c) in the real game. Needs the PC unlocked, the game closed.
Saves, offline.ini and the last played hero are backed up and put back. Report: build\reports\live_mixlooks.txt
  menus: the looks list is written; on = Warden shows the chosen parts while his gear keeps its own; off = normal again; on
  the page with pictures; a match as Warden: picture from behind and, camera turned, from the front; then the saves must not
  contain the foreign looks."""
import json, os, re, shutil, subprocess, sys, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G
MOD = os.path.join(G.GAME, 'FHUnchained'); OUT = os.path.abspath(sys.argv[1])
REPORT = paths.report('live_mixlooks.txt')
lines, fails = [], []
def say(*a): s = ' '.join(str(x) for x in a); print(s, flush=True); lines.append(s)
def ck(ok, what):
    say(('PASS ' if ok else 'FAIL ') + what)
    if not ok: fails.append(what)
def run(c, t=20): out = G.cmd(c, t); say('> ' + c, '|', ' / '.join(out)[:400]); return out
def shown():
    r = []
    for l in run('fh_looks check KnightChampion'):
        m = re.search(r'wears([ \d]*); gear([ \d]*)', l)
        if m: r.append((m.group(1).split(), m.group(2).split()))
    return r
def picture(name, side):
    """from one side of the player, with the game's own camera and picture (nothing of Windows is used)"""
    from PIL import Image
    x, y, z = [float(v) for v in re.search(r' at (\S+) (\S+) (\S+)', [l for l in G.cmd('fh_fighters', 5) if ' team 1 ' in l][0]).groups()]; dx, dy, hd = ((0, -2.1, 0), (2.1, 0, 270), (0, 2.1, 180))[side]
    G.cmd('fh_camera %.2f %.2f %.2f %d -6' % (x + dx, y + dy, z + 1.3, hd)); time.sleep(.7); f = os.path.join(OUT, 'mixlooks.bmp').replace('\\', '/'); G.send('fh_shot ' + f); time.sleep(1); Image.open(f).convert('RGB').save(os.path.join(OUT, name))
    G.cmd('fh_camera 0'); say('picture', name); return True
L = json.load(open(os.path.join(paths.GAME_FILES, 'analysis', 'default_looks.json')))
WANT = ['14894944218', '11970796744', '16234935879']     # not default pieces (Juren's Jinhou Alternate Helm, Shugoki's Genkaku Chest, Heathmoor Legend Arms)
if G.pid(): print('the game is running: close it first'); sys.exit(2)
bak = os.path.join(OUT, 'bak'); shutil.rmtree(bak, ignore_errors=True); shutil.copytree(os.path.join(MOD, 'save'), os.path.join(bak, 'save')); shutil.copy(os.path.join(MOD, 'offline.ini'), bak)
say('live mixlooks', time.strftime('%Y-%m-%d %H:%M'))
try:
    p = os.path.join(MOD, 'save', 'profile.txt'); t = open(p, 'rb').read(); open(p, 'wb').write(re.sub(rb'"LastPlayedCharacter":"\d+"', b'"LastPlayedCharacter":"1141287975"', t))
    lst = os.path.join(MOD, 'looks_list.txt')
    had = [open(os.path.join(MOD, 'save', 'inventory.json'), encoding='utf-8').read().count(i) for i in WANT]; G.start(); G.menu(); time.sleep(15)
    run('fh_looks off'); time.sleep(3); normal = shown(); ck(bool(normal) and all(len(s) == 3 for s, g in normal), 'Warden has loadouts with three looks')
    pos = G.log_size(); run('fh_looks list'); say(G.wait_log(r'looks_list\.txt: \d+ looks', 60, since=pos))
    rows = [l.split('|') for l in open(lst, encoding='utf-8').read().splitlines() if l[:1] != '#' and not l.startswith('Soldiers|')]
    ck(len({r[0] for r in rows}) == 40, 'the list has %d looks of %d heroes, %d with a name, %d with a picture' % (len(rows), len({r[0] for r in rows}), sum(bool(r[3]) for r in rows), sum(r[4] != '0' for r in rows)))
    run('fh_looks on')
    for k, i in zip(('helm', 'chest', 'arms'), WANT): run('fh_looks KnightChampion %s %s' % (k, i))
    time.sleep(3); s = shown(); ck(all(sorted(a) == sorted(WANT) for a, g in s), 'on: a fighter made from his loadouts gets the three chosen looks (the game\'s own function)')
    ck([g for a, g in s] == [g for a, g in normal], 'on: the equipped gear is the same')
    run('fh_looks off'); time.sleep(3); s = shown(); ck([sorted(a) for a, g in s] == [sorted(a) for a, g in normal], 'off: the normal parts again')
    run('fh_looks on'); time.sleep(3); s = shown(); ck(all(sorted(a) == sorted(WANT) for a, g in s), 'on again')
    G.cmd('fh_match hero 1141287975'); pos = G.log_size(); say('match:', G.match(timeout=420)[:100]); time.sleep(14)
    w = [l for l in G.log_since(pos) if '~ looks: KnightChampion wears' in l]; say('\n'.join(w[-6:])); ck(all(any(i + ' instead' in l for l in w) for i in WANT), 'the match itself asked for the looks and got the three chosen ones')
    s = shown(); ck(all(sorted(a) == sorted(WANT) for a, g in s), 'in the match: still the chosen looks (the pictures tell what is really worn)'); [picture(n, k) for k, n in enumerate(('back.png', 'turned.png', 'turned2.png'))]
    ck(bool(G.pid()), 'game still running'); say([l[:200] for l in G.log_since(0) if '! crash' in l or 'not in this game' in l][:5])
    time.sleep(4)
finally:
    G.stop(); inv = open(os.path.join(MOD, 'save', 'inventory.json'), encoding='utf-8').read()
    ck([inv.count(i) for i in WANT] == had, 'the saved inventory has no foreign look more than before (the item lists in it have some)')
    for f in os.listdir(os.path.join(bak, 'save')): shutil.copy2(os.path.join(bak, 'save', f), os.path.join(MOD, 'save', f))
    if not os.path.exists(os.path.join(bak, 'save', 'mixed_looks.ini')) and os.path.exists(os.path.join(MOD, 'save', 'mixed_looks.ini')): os.remove(os.path.join(MOD, 'save', 'mixed_looks.ini'))
    shutil.copy2(os.path.join(bak, 'offline.ini'), os.path.join(MOD, 'offline.ini'))
    say('RESULT: ' + ('%d failed: %s' % (len(fails), fails) if fails else 'ALL PASS'))
    open(REPORT, 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
