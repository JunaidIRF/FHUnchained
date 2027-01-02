r"""live_story.py [first] [last]: every mission of the story with another hero (fh_storyhero, src/features/storyhero.c): he is the one who stands there, he walks, light and heavy attacks come, and the mission can be left
again. At the end one mission without it: its own hero. Pictures: build\reports\live_story_<n>.png, all in one: live_story.png"""
import json, os, re, sys, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G
from PIL import Image, ImageDraw
D = json.load(open(os.path.join(paths.DATA, 'movedb.json'), encoding='utf-8'))['moves']
MISSIONS = '''fa871a73b0f89eba 4c5143a0 LordsAndCowards;df1b92cc3ef87956 4c5143b5 Reckoning;c5ae0f59134a72bb 4c5143c3 AndStayOut;e3b42fc731a53102 4c5143d1 ValkenheimInWinter;f7cd5c8450c9248d 4c5143e6 Sabotage
9e961741f04afdd7 4c5143fb WolvesAmongSheep;e3631aaa1ca59226 4bffa457 Reconnaissance;b598a8c0141b4634 5358c200 RaidingTheRaiders;eaa5281232e6f134 4c514425 Prisoners;89ee3236840187b0 5358e8c8 WoodIronAndSteel
ee06735beface906 4bffa29d UpTheBeach;bb98730d496f0ba9 4bffa2a4 LostViking;f6ddb6fab36ffd54 4bffb825 ImperialAssault;ceb7ea78f81e1db0 4c514480 Duty;fda5211edaa4b238 4c51448e PestControl
c995f683e9acdb41 4c514495 ThinningTheHerd;e55e1f29179079f3 4c5144aa Unity;e1f14430ae9ee043 4c5144b8 Scouting;bdf450fcbbd6700e 4c5144bf ScoutingH05;aa0b3457b28ee099 4c5144d4 Blackstone'''.replace('\n', ';').split(';')
HEROES = ['Raider', 'Orochi', 'Shaman', 'Warden', 'Black Prior', 'Hitokiri', 'Valkyrie', 'Conqueror', 'Shinobi', 'Gladiator', 'Kensei', 'Jiang Jun', 'Warlord', 'Nobushi', 'Medjay', 'Centurion', 'Berserker', 'Afeera', 'Lawbringer', 'Ocelotl', 'Peacekeeper']
fails, tiles = [], []
def ck(ok, what): print(('PASS ' if ok else 'FAIL ') + what, flush=True); ok or fails.append(what); return ok
def cmd(c, t=8):
    for _ in range(3):
        try: return G.cmd(c, t)
        except TimeoutError: pass
    return []
def moves(pos): return [D.get(m[1], {}).get('n', m[1]) for l in G.log_since(pos) if (m := re.search(r'input: move now ([0-9a-f]+)', l)) and m[1] != '0']
def mission(n, hero):
    f, o, name = MISSIONS[n].split(); tag = '%d %s with %s' % (n, name, hero); pos = G.log_size(); s = os.path.getsize(G.GAMELOG); cmd('fh_storyhero ' + hero)
    for _ in range(25):
        if any('(0 = started)' in l for l in cmd('fh_flow order %s %s' % (f, o))): break
        time.sleep(2)
    t0 = time.time(); last = ''; sent = 0
    while time.time() - t0 < 170 and G.pid():
        time.sleep(1)
        with open(G.GAMELOG, 'rb') as h: h.seek(s); st = re.findall(r"State change requested '[^']*' to '([^']*)'", h.read().decode('utf-8', 'replace'))
        last = st[-1] if st else ''
        if 'Selection' in last and time.time() - t0 > 10 and time.time() - sent > 6: G.send('!charsel'); sent = time.time()
        if 'In Match' in last or 'Error' in last: break
    if not ck('In Match' in last, '%s: it begins (%s, %.0f s)' % (tag, last, time.time() - t0)): return G.pid()
    time.sleep(11); l = [x for x in cmd('fh_fighters') if ' team 1 ' in x]; said = [x.split('] ', 1)[1] for x in G.log_since(pos) if 'storyhero: agent' in x]; print('   ', l[:1], said[-1:], flush=True)
    if hero != '0': ck(bool(said), tag + ': he is the chosen one')
    cmd('fh_input probe'); p = G.log_size(); at = lambda: (lambda m: tuple(float(v) for v in m.groups()) if m else None)(re.search(r' at (\S+) (\S+) (\S+)', ([x for x in cmd('fh_fighters') if ' team 1 ' in x] or [''])[0])); a = at(); far = 0
    for d in ((0, 100), (100, 0), (0, -100), (-100, 0)):
        cmd('fh_pad %d %d 0 900' % d); time.sleep(1.3); b = at(); far = max(far, abs(a[0] - b[0]) + abs(a[1] - b[1])) if a and b else far
    for c in ('light l 2', 'heavy r 2', 'light r 2'): cmd('fh_input ' + c); time.sleep(1.8)
    m = moves(p); print('    walked %.1f m, moves %s' % (far, m[:14]), flush=True); riding = name in ('Scouting', 'RaidingTheRaiders')      # (the launch heroes have moves of their own in the story, which movedb.json doesn't know: numbers)
    ck(far > 1, tag + ': he walks'); ck(any('Attack' in x or 'Strike' in x or 'Light' in x or 'Heavy' in x for x in m) or len({x for x in m if re.fullmatch('[0-9a-f]+', x)}) > 3, tag + ': he attacks')
    t = paths.report('live_story.bmp').replace('\\', '/'); G.send('fh_shot ' + t); time.sleep(1)
    try: im = Image.open(t).convert('RGB').resize((640, 360)); ImageDraw.Draw(im).text((8, 340), tag, fill=(255, 255, 0)); im.save(paths.report('live_story_%d.png' % n)); tiles.append(im)
    except (OSError, SyntaxError): pass
    cr = [x for x in G.log_since(pos) if '! crash' in x]; ck(G.pid() and not cr, tag + ': no crash'); cmd('fh_input 0'); cmd('fh_lan leave'); time.sleep(13); return G.pid()
if __name__ == '__main__':
    a, b = [int(x) for x in sys.argv[1:3] + ['0', str(len(MISSIONS) - 1)][len(sys.argv[1:3]):]]
    if not G.pid(): G.start(); G.menu(); time.sleep(4)
    for n in range(a, b + 1):
        try: ok = mission(n, HEROES[n % len(HEROES)])
        except Exception as e: ck(False, '%d: %s %s' % (n, type(e).__name__, str(e)[:120])); ok = G.pid()
        if not ok or any(f.startswith('%d ' % n) and ('it begins' in f or 'crash' in f or 'Error' in f) for f in fails): G.stop(); time.sleep(3); G.start(); G.menu(); time.sleep(4)
    if b == len(MISSIONS) - 1: p = G.log_size(); mission(0, '0'); ck(not any('storyhero: agent' in x for x in G.log_since(p)), 'without it: the mission has its own hero')
    im = Image.new('RGB', (640 * 3, 360 * ((len(tiles) + 2) // 3)))
    for i, x in enumerate(tiles): im.paste(x, ((i % 3) * 640, (i // 3) * 360))
    im.save(paths.report('live_story_%d.png' % a)); cmd('fh_storyhero 0'); print('RESULT:', '%d failed: %s' % (len(fails), fails) if fails else 'ALL PASS'); sys.exit(bool(fails))
