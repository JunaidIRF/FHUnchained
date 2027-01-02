r"""fhtwo_modes.py: two games on this PC (fhtwo.py): LAN matches with the example modes and the settings a mod can change during a fight; both players
walk and fight with fh_pad, no step may differ. Usage: python fhtwo_modes.py [part ...]
Parts (each a match of its own): settings modifiers survival lastman prophunt apollyon api looks editor leave stall plain rounds lockrounds removes strolls feats jumps shouts crates bosses bosses2 api looks weapon"""
import ctypes, os, random, re, shutil, sys, time
import fhtwo as T
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
A, B = T.A, T.B
parts = ([a for a in sys.argv[1:] if a[:2] != '--'] if __name__ == '__main__' else []) or ['settings', 'modifiers', 'survival', 'lastman', 'prophunt', 'apollyon']
with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'src', 'features', 'feat_table.h'), encoding='utf-8', errors='replace') as f: FEATS = f.read()
MAP = os.environ.get('FHTWO_MAP', '1258282353')      # some maps have no online part for a mode ("Map does not support online features"): not a random one. This is The Shard
WAYS = ((100, 0), (0, 100), (-100, 0), (0, -100), (70, 70), (-70, -70), (70, -70), (-70, 70))
since = (0, 0); bad = []
def lines(g): return [l for l in g.cmd('fh_fighters', 5) if ' at ' in l and ' team ' in l]
def out(g, c):
    r = ' / '.join(g.cmd(c, 8)); print('   %s: %s -> %s' % ('AB'[g is B], c, r[:170]), flush=True); return r
def ok(what):
    """No step differed. When one did and both PCs are in the fight again some seconds later ("Recovering game state"), that is noted and it goes on; when not, the part ends."""
    global since
    d = T.differences(since)
    if not d: return
    end = time.time() + 25
    while time.time() < end and not all(T.where(g).endswith('In Match') for g in (A, B)): time.sleep(1)
    alive = all(T.where(g).endswith('In Match') for g in (A, B))
    print('%s  %s: %s' % ('WENT BACK' if alive else 'FAIL ', what, d[0][:230]), flush=True)
    if not alive: raise Exception(what)
    bad.append('went back at ' + what); time.sleep(3); since = (T._size(A), T._size(B))
def play(what, n, fight=True):
    """n times 1.5 s: walk somewhere; attack (right shoulder light, right trigger heavy), guard (left trigger), dodge (A), break (X)"""
    for i in range(n):
        for g in (A, B):
            k = random.randrange(6) if fight else 0
            g.send('fh_pad %d %d %x %d %d %d' % (random.choice(WAYS) + ({1: 0x200, 3: 0x1000, 4: 0x4000}.get(k, 0), 250 if k else 1300, 255 if k else 0, 255 if k == 2 else 0)))
        time.sleep(1.5); ok('%s, %d' % (what, i))
def match(mode, *before, sizes=(1, 1)):
    global since
    T.leave()
    for c in ('fh_gamemode 0', 'fh_teamsize 1 %d' % sizes[0], 'fh_teamsize 2 %d' % sizes[1]) + before: out(A, c)
    since = T.play(mode, MAP, together=any('survival' in c for c in before)); time.sleep(9); ok('start'); 'fh_gamemode prophunt' in before or T.walks()
def same(what, a, b): print('   %s %s' % ('the same:' if a == b else 'NOT THE SAME:', what), a if a == b else (a, b)); a == b or bad.append(what)
def on(g):                                             # what every fighter really has: {name: 'Burns to death 1, ...'}
    p = g.log_size(); g.cmd('fh_mods on', 8); time.sleep(.6)
    return {m[1]: m[2] for m in (re.search(r'~ mods on: (.+?): \d+(?:  (.*))?$', l.rstrip()) for l in g.log_since(p)) if m}
def heads(g): return sorted(re.sub(r'  +(dead|HP) .*', '', l) for l in lines(g))      # (the health can change between the two questions)
if __name__ == '__main__':
    random.seed(5)
    for p in parts:
        print(p, flush=True)
        try:
            if p == 'settings':                            # everything that changes the fight while it runs, one after the other
                match('Elimination', sizes=(2, 2)); A.cmd('fh_timer 900'); play('plain', 4)
                for c in ('fh_ffa 1', 'fh_keepround -1', 'fh_feat lock 1', 'fh_rule Sprint 0', 'fh_rule Sprint -1', 'fh_ffa 0', 'fh_ffa 1', 'fh_feat lock 0', 'fh_boosts 1', 'fh_ffa 0', 'fh_teleport me to 2', 'fh_respawn me', 'fh_keepround 0'):
                    out(A, c); play(c, 3)
            if p == 'modifiers':
                match('Elimination', 'fh_mods clear', 'fh_mods add Burns to death', 'fh_mods add HP++ from attacks', sizes=(2, 2)); play(p, 8); x = on(A), on(B)
                for _ in range(3):
                    if x[0] != x[1]: time.sleep(5); x = on(A), on(B)      # (a round ended between the two questions)
                same('modifiers of every fighter', *x)
                out(A, 'fh_mods add Unblockable attacks'); play('added', 5); out(A, 'fh_mods clear'); play('cleared', 5)
            if p == 'survival':
                match('Elimination', 'fh_gamemode survival', 'fh_survival mates 1', sizes=(2, 1)); play(p, 14); out(A, 'fh_survival'); out(B, 'fh_survival')
                for c in ('fh_survival killall', 'fh_survival points 3000', 'fh_survival buy 1 2', 'fh_survival ready 1', 'fh_survival ready 2'): out(A, c); play(c, 5)
                for k in range(4):                         # wave after wave: enemies are taken out and new ones brought in; then both fall, and a new run begins
                    A.cmd('fh_survival safe 1'); out(A, 'fh_survival killall'); play('wave %d over' % k, 4)
                    for c in ('fh_survival ready 1', 'fh_survival ready 2'): A.cmd(c)
                    play('next wave %d' % k, 5)
                A.cmd('fh_survival safe 0'); out(A, 'fh_survival')
                for c in ('fh_survival fall 1', 'fh_survival fall 2'): out(A, c)
                play('both fell', 10); out(A, 'fh_survival'); out(B, 'fh_survival')
            if p == 'survival8':                          # a team of eight (the bots count as players): more enemies, everybody with his own shop
                out(A, 'fh_survival players 8'); match('Elimination', 'fh_gamemode survival', 'fh_survival mates 1', 'fh_survival safe 1', sizes=(8, 1)); [g.cmd('fh_profile 150 300') for g in (A, B) if '--profile' in sys.argv]; play(p, 8); out(A, 'fh_survival'); out(B, 'fh_survival'); out(A, 'fh_survival players')
                for k in range(3):
                    out(A, 'fh_survival killall'); play('wave %d over' % k, 5); print('   ', A.cmd('fh_survival offers 2')[:2], flush=True); A.cmd('fh_survival next'); play('next wave %d' % k, 4); out(A, 'fh_survival'); out(B, 'fh_survival')
            if p == 'lastman': match('Elimination', 'fh_gamemode lastman', sizes=(4, 4)); out(A, 'fh_boosts'); out(B, 'fh_boosts'); play(p, 26); out(A, 'fh_lastman'); out(B, 'fh_lastman')
            if p == 'prophunt': match('Elimination', 'fh_gamemode prophunt', sizes=(3, 3)); play(p, 26); out(A, 'fh_prophunt'); out(B, 'fh_prophunt')
            if p == 'feats':                               # the PC that joined attacks and asks for feats of other heroes in it: each goes off without a move, after half a second. With FHTWO_LAG="70 40"
                T.leave(); out(B, 'fh_match hero 1101550781'); match('Elimination'); out(A, 'fh_timer 900'); out(A, 'fh_keepround -1'); out(A, 'fh_feat lock 1'); q = B.log_size()
                names = [m[1] for n in (66, 47, 56, 32, 38, 9, 41, 15, 4, 22, 10, 81, 70, 42, 68, 57, 21, 26, 20) if (m := re.search(r'"((?:H\d+_)?FEAT%05d_\w+)"' % n, FEATS))]
                for k, name in enumerate(names):           # (a feat keeps its cooldown: each once)
                    x, y = WAYS[random.randrange(8)]; A.cmd('fh_feat %s %s 3' % (T.player(B), name)); time.sleep(.4)
                    B.cmd('fh_pad %d %d 0 90 0 255' % (x, y)); time.sleep(random.choice((.1, .2, .3)))
                    for _ in range(3):                     # mashed, while the host's player changes his way: then the joined PC goes back a few steps again and again
                        B.send('fh_pad %d %d 2 90 0 0' % (x, y)); A.send('fh_pad %d %d 0 400 0 0' % WAYS[random.randrange(8)]); time.sleep(.1)
                        B.send('fh_pad %d %d 0 400 0 0' % (x, y)); time.sleep(.12); A.send('fh_pad %d %d 0 400 0 0' % WAYS[random.randrange(8)]); time.sleep(.1)
                    time.sleep(.9)
                    if k % 4 == 3: ok('feat %d' % k)
                ok('feats'); used = sum(' used feat ' in l and T.player(B) in l for l in B.log_since(q)); print('   feats used: %d of %d' % (used, len(names)), flush=True)
                if used < 5: raise Exception('hardly any feat was used')
            if p == 'jumps':                               # prop hunt, a bot is the seeker: both players are props, run and jump all the time, and freeze in the air now and then
                match('Elimination', 'fh_gamemode prophunt', 'fh_prophunt hide 600', 'fh_prophunt seeker bot', sizes=(2, 2)); time.sleep(12); q = (A.log_size(), B.log_size())
                for k in range(45):
                    for g in (A, B): x, y = random.uniform(-100, 100), random.uniform(-100, 100); g.send('fh_pad %d %d %d 1500 0 0' % (x, y, 0x40 if k % 3 == 0 else 0))
                    time.sleep(.45)
                    for g in (A, B): g.send('fh_prophunt jump')
                    time.sleep(.75)
                    if k % 9 == 8:
                        for _ in range(2):
                            for g in (A, B): g.send('fh_prophunt freeze')
                            time.sleep(.5)
                        ok('jump %d' % k)
                    time.sleep(.35)
                ok('jumps'); up = [sum('~ jump:' in l and ' m up' in l for l in g.log_since(s0)) for g, s0 in zip((A, B), q)]; late = [l for l in B.log_since(q[1]) if 'came late' in l]
                print('   jumps seen: A %d, B %d; late messages %d' % (*up, len(late)), flush=True)
                if min(up) < 30: raise Exception('hardly anybody jumped')
            if p == 'shouts':                              # prop hunt, a bot is the seeker: both props shout 90 times, lines of all heroes. Every one has to be heard, also with the game's own sound memory
                match('Elimination', 'fh_gamemode prophunt', 'fh_prophunt hide 10', 'fh_prophunt hunt 600', 'fh_prophunt seeker bot', sizes=(2, 2)); time.sleep(24); q = (A.log_size(), B.log_size())
                for k in range(90):
                    for g in (A, B): g.send('fh_prophunt say')
                    time.sleep(.85)
                    if k % 30 == 29: ok('shout %d' % k)
                time.sleep(5)
                said = sum(' shouts ' in l for l in A.log_since(q[0])); print('   shouts %d' % said, flush=True)
                for g, s0 in zip((A, B), q):
                    own = [l for l in g.log_since(0) if '~ sound: default pool' in l]; miss = [l for l in g.log_since(s0) if 'does not come' in l]; no = [l for l in g.log_since(s0) if 'could not be loaded' in l]
                    print('   %s: big sound memory %s, not heard %d, a bank refused %d' % ('AB'[g is B], 'on' if own else 'OFF', len(miss), len(no)), flush=True)
                    if miss: raise Exception('%d shouts were not heard on %s' % (len(miss), 'AB'[g is B]))
                if said < 90: raise Exception('hardly anybody shouted')
            if p == 'crates':                              # both players are props in prop hunt; the joined PC leaves some seconds before the host; then a plain match on the same map, three times over
                for k in range(3):
                    match('Elimination', 'fh_gamemode prophunt', 'fh_prophunt hide 10', 'fh_prophunt seeker bot', sizes=(2, 2)); play('props %d' % k, 14)
                    B.cmd('fh_lan leave'); time.sleep(6)       # (the host's lists still come)
                    match('Elimination', sizes=(1, 1)); s0 = [g.log_size() for g in (A, B)]; play('plain %d' % k, 8)
                    for g in (A, B):
                        end = [i for i, l in enumerate(g.log_since(0)) if 'the fight begins with' in l][-1]; old = [l.strip()[:90] for l in g.log_since(0)[end:] if 'disguise: ' in l]
                        if old: raise Exception('still a prop on %s: %s' % ('AB'[g is B], old))
            if p in ('bosses', 'bosses2'):                 # characters that have to be loaded first come in a running fight, in a second match the same ones again
                match('Elimination', sizes=(1, 1)); out(A, 'fh_timer 900'); out(A, 'fh_keepround -1'); q = A.log_size(); out(B, 'fh_lan slow %d' % (12 if p == 'bosses2' else 0))
                for name in ('Ragnar_Viking_Champion_Rank1', 'Gudmundr_Viking_Tank_Rank3', 'Mercy_Knight_Assassin_Rank1', 'Runa_Viking_Hybrid_Rank1', 'Siv_Viking_Assassin_Rank2', 'Stone_Knight_Tank_Rank3')[:6 if p == 'bosses' else 2]:
                    out(A, 'fh_bots add 2 Arcade_Boss_' + name); play(name, 26 if p == 'bosses2' else 14, fight=False)
                print('   waited:', [l.split('~ bots: ')[1].strip() for l in A.log_since(q) if 'every PC has' in l or 'plain bot' in l], flush=True)
            if p == 'apollyon':                            # both are her: the Warden is the hero last played (put back at the end)
                T.leave(); was = {}
                for g in (A, B):
                    with open(os.path.join(g.GAME, 'FHUnchained', 'save', 'profile.txt'), encoding='utf-8') as f: was[g] = re.search(r'"LastPlayedCharacter":"(\d+)"', f.read())[1]
                    out(g, 'fh_apollyon 1'); out(g, 'fh_match hero 1163852963')
                try:
                    match('Elimination'); out(A, 'fh_timer 900'); out(A, 'fh_keepround -1'); play(p, 16)
                    for g in (A, B): g.wait_log(r'apollyon: her boss moves are on', 230, since=0)      # (loading her moves takes this PC a while with two games)
                    play('with her moves', 16)
                    for g in (A, B): g.cmd('fh_shot ' + paths.report('fhtwo_apollyon_%s.bmp' % 'ab'[g is B]).replace('\\', '/'))
                    for g in (A, B): print('   %s:' % 'AB'[g is B], [l.split('] ', 1)[1] for l in g.log_since(0) if 'apollyon:' in l and ('is her' in l or 'moves are on' in l)][-6:], flush=True)
                finally:
                    for g in (A, B): g.cmd('fh_apollyon 0'); g.cmd('fh_match hero ' + was[g])
            if p == 'api':                                 # what mods do to single fighters, feats, boosts and bots
                match('Elimination', sizes=(2, 2)); me, he = T.player(A), T.player(B)
                for c in ('fh_timer 900', 'fh_keepround -1', 'fh_feat lock 1', 'fh_feat %s Campaign_FeatPickup_Kunai 1' % me, 'fh_feat %s FEAT00007_Catapult 1' % he, 'fh_feat %s Campaign_Feat_Active_DamageBuff_Lvl1 2' % he): out(A, c)
                play('feats come', 9)
                for i in range(4):                         # the feats' keys on a controller: the cross
                    for g in (A, B): g.send('fh_pad 0 0 %x 400' % (1, 2, 4, 8)[i])
                    time.sleep(2); ok('feat key %d' % i); play('after it', 2)
                for c in ('fh_feat place %s 1 %s' % (he, me), 'fh_boosts 0 me', 'fh_boosts 1 me', 'fh_bots add 2 GMES25_W1_Apollyon', 'fh_emote 1', 'fh_fighter hide %s 1' % he, 'fh_fighter hide %s 0' % he, 'fh_mods add Burns to death', 'fh_mods clear', 'fh_teleport %s to %s' % (he, me)):
                    out(A, c); play(c, 4)
                out(B, 'fh_emote 1'); play('his emote', 3)
            if p in ('rounds', 'lockrounds'):          # the next rounds: does everybody begin them the same way? (lockrounds: with lock_feats, as survival has it)
                match('Elimination', sizes=(2, 2)); play(p, 3)
                if p == 'lockrounds': out(A, 'fh_feat lock 1'); play('locked', 2)
                for r in range(3):
                    q = A.log_size(); out(A, 'fh_fighter win %d' % (1 + r % 2)); A.wait_log(r'round event 1 arg', 60, since=q); time.sleep(3); ok('round %d' % (r + 2)); play('round %d' % (r + 2), 4)
            if p == 'plain': match('Elimination', sizes=(2, 2)); play(p, 6)      # after another part: does the match before leave something behind?
            if p == 'looks':
                was = {}
                for g in (A, B):                           # (a saved setting of the player: as it was at the end)
                    with open(os.path.join(g.GAME, 'FHUnchained', 'offline.ini'), encoding='utf-8-sig') as f: was[g] = (re.search(r'(?m)^mixed_armor=(\d)', f.read()) or [0, '0'])[1]
                    out(g, 'fh_looks 1')
                try: match('Elimination', sizes=(2, 2)); play(p, 12)
                finally:
                    for g in (A, B): g.send('fh_looks ' + was[g])
            if p == 'weapon':                              # the joined player has a soldier's sword (Mixed looks): both PCs see it
                ini = os.path.join(B.GAME, 'FHUnchained', 'save', 'mixed_looks.ini'); keep = ini + '.test'; shutil.copyfile(ini, keep) if os.path.exists(ini) else None
                with open(os.path.join(B.GAME, 'FHUnchained', 'looks_list.txt'), encoding='utf-8', errors='replace') as f: L = f.read()
                w = re.search(r'(?m)^Soldiers\|weapon\|(\d+)\|Footman, knight: sword and shield\|', L)[1]
                try:
                    for g in (A, B): out(g, 'fh_looks 1')
                    for h in sorted({l.split('|')[0] for l in L.splitlines()[1:] if '|slots|' in l}): B.cmd('fh_looks %s weapon %s' % (h, w), 8)
                    q = (A.log_size(), B.log_size()); match('Elimination'); play(p, 10)
                    for g, s0 in zip((A, B), q):
                        l = [x.split('] ', 1)[1][:170] for x in g.log_since(s0) if '~ looks:' in x and w in x]; print('   %s:' % 'AB'[g is B], l[:3], flush=True)
                        if not l and g is B: bad.append('he does not have the weapon')      # (the other PC gets his finished fighter and says nothing)
                    for g in (A, B): g.send('fh_shot ' + paths.report('lan_weapon_%s.bmp' % 'AB'[g is B]).replace('\\', '/'))
                finally:
                    if os.path.exists(keep): os.replace(keep, ini)
                    elif os.path.exists(ini): os.remove(ini)
            if p == 'editor':                              # A builds with the map editor's keys (fh_uikey: the overlay only) while B walks about; then both walk among the objects
                match('Elimination'); out(A, 'fh_timer 900'); out(A, 'fh_keepround -1')
                def key(k, ms=80, wait=.35): A.send('fh_uikey %s %d' % (k, ms)); time.sleep(ms / 1000 + wait)
                def there(g): return sorted(l for l in g.cmd('fh_prop', 5) if ' heading ' in l and ' at ' in l)
                def b_walks(n=1):
                    for _ in range(n): B.send('fh_pad %d %d 0 1300' % random.choice(WAYS)); time.sleep(1.4); ok('editor')
                A.send('fh_mapedit'); time.sleep(3); key('tab'); [key('down') for _ in range(4)]; key('enter'); time.sleep(2)
                for x, y in ((760, 640), (1100, 600), (900, 480), (640, 560), (1250, 700)): key('at:%d,%d' % (x, y)); b_walks(); key('wheel+'); key('lmb'); time.sleep(.8)
                key('m'); key('right', 700); b_walks(); key('m'); key('lmb'); b_walks(); key('esc'); time.sleep(.6); key('at:760,625'); key('del'); b_walks(2); key('z'); b_walks(2)
                key('esc'); time.sleep(1); key('esc'); time.sleep(1); key('at:off', 20, .1); time.sleep(4)
                a, b = there(A), there(B); same('objects', a, b); play('among them', 8, fight=False)
                at = [re.search(r' at (\S+) (\S+) (\S+),', l).groups() for l in a]
                for i, q in enumerate(at):                  # both onto each of them
                    for g in (A, B): A.cmd('fh_teleport %s %s %s %.2f' % (T.player(g), q[0], q[1], float(q[2]) + 3 + (g is B)))
                    time.sleep(2.5); ok('on object %d' % i); play('from object %d' % i, 2, fight=False)
                A.cmd('fh_prop remove all'); play('all gone', 2)
            if p == 'stall':                               # A stands still for some seconds (as when a PC loads something big): the match may end, the game has to stay
                match('Elimination'); h = ctypes.windll.kernel32.OpenProcess(0x800, False, A.pid()); q = A.log_size()
                ctypes.windll.ntdll.NtSuspendProcess(h); time.sleep(12); ctypes.windll.ntdll.NtResumeProcess(h); time.sleep(25)
                print('   A:', [l.split('] ', 1)[1][:120] for l in A.log_since(q) if 'guard:' in l or 'crash' in l], T.where(A), '/ B:', T.where(B)); out(A, 'fh_mods'); out(B, 'fh_mods')
                print('PASS ' if A.pid() and B.pid() else 'FAIL ', p, flush=True); continue
            if p in ('removes', 'strolls'):                             # objects come and all go at once, again and again, while both walk among them
                match('Elimination'); out(A, 'fh_timer 900'); out(A, 'fh_keepround -1'); at = [l for l in lines(A) if l.startswith(T.player(A))][0]
                x, y, z = (float(v) for v in re.search(r' at (\S+) (\S+) (\S+)', at).groups())
                for k in range(10):
                    for i in range(6 if p == 'removes' else 0): A.cmd('fh_prop add %s %.2f %.2f %.2f %d 1 1' % (('GEN_PRO_C_Crates_01A', 'GEN_STR_K_Fence4m_01A', 'F04_PRO_V_CrateTreasure_01A')[i % 3], x + random.uniform(-4, 4), y + random.uniform(-4, 4), z, 50 * i))
                    time.sleep(2)
                    for g in (A, B): A.cmd('fh_teleport %s %.2f %.2f %.2f' % (T.player(g), x + (g is B) * 1.5, y, z + 2))
                    play('among them %d' % k, 2, fight=False)
                    if p == 'removes': A.cmd('fh_prop remove all')
                    play('all gone %d' % k, 3, fight=False)
            if p == 'leave':                               # B leaves in the middle of a survival run: A goes on alone
                match('Elimination', 'fh_gamemode survival', 'fh_survival mates 0', sizes=(2, 1)); play(p, 5); out(A, 'fh_survival players'); q = A.log_size(); B.cmd('fh_lan leave')
                A.wait_log(r'mods api: %s left the match' % T.player(B), 20, since=q); time.sleep(5)
                r = out(A, 'fh_survival players'); alone = [l for l in lines(A) if T.player(B) in l]; print('   he is', 'still there: %s' % alone if alone else 'gone')
                for c in ('fh_survival killall', 'fh_survival ready 1'): out(A, c); time.sleep(6)
                out(A, 'fh_survival'); ok('after he left'); print('PASS ', p, flush=True); continue
            a, b = heads(A), heads(B); same('fighters', a, b); ok('end'); print('PASS ', p, flush=True)
        except Exception as e: bad.append(p); print('FAIL ', p, type(e).__name__, str(e)[:200], flush=True)
    print('RESULT:', 'all the same' if not bad else 'not good: ' + ', '.join(bad))
