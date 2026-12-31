"""live_modifiers.py: whose modifiers are on whom (src/features/modview.c "fh_mods on") and the switch "not in story / arcade" (fh_mods nostory), with a list of ten for everyone: all of them are on in a normal match, and more
than four icons take turns over the fighters (pictures build\\reports\\live_modifiers_*.bmp, look at them); in an arcade quest only the quest's own are on, each enemy's too; with the switch off the list is there as well.
Starts the game itself, about 6 minutes. The quest is a copy with a name of its own, deleted afterwards."""
import json, os, re, sys, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fhlive as G
good = []
def check(name, ok, more=''): good.append(bool(ok)); print('PASS' if ok else 'FAIL', name, more, flush=True)
def cmd(c):
    for _ in range(3):
        try: return G.cmd(c, 6)
        except TimeoutError: pass
    return []
def on():                                                # {fighter: {modifier: level}}
    p = G.log_size(); cmd('fh_mods on'); time.sleep(.5); r = {}
    for l in G.log_since(p):
        m = re.search(r'~ mods on: (.+?): (\d+)(?:  (.*))?$', l.rstrip())
        if m: r[m[1]] = {x.rsplit(' ', 1)[0]: x.rsplit(' ', 1)[1] for x in (m[3] or '').split(', ') if x}
    return r
def shot(n): cmd('fh_shot ' + paths.report('live_modifiers_%s.bmp' % n).replace('\\', '/')); time.sleep(.4)
D = json.loads(re.sub(r';?\s*$', '', re.sub(r'^[^{]*', '', open(os.path.join(paths.MOD, 'tools', 'arcade_builder_data.js'), encoding='utf-8').read(), count=1)))
name = {m['id']: m['title'] for m in D['modifiers'] if m.get('title')}; ident = {v: k for k, v in name.items()}
LIST = ['Fire damage', 'Damage++', 'Knocks down', 'HP++ on kills', 'Blocks drain stamina', 'Attacks drain stamina', 'Stamina Cost++', 'Regenerates shield', 'Light Attack++', 'Never thrown']
E1 = [('Inflicts Bleed', 1)]; E2 = [('HP++ from attacks', 3), ('Max HP++', 2), ('Never stumbles', 1), ('Shield', 1), ('Unblockable', 1), ('Inflicts Bleed', 2)]      # enemy 2 comes twice, with more than the game's 4
MINE = [('Block damage++', 2), ('Heavy Attack++', 1)]
val = lambda t, lv: [{'value': str(int(ident[t]) + (lv << 56))}]
mission = next(e for e in D['encounters'] if e.get('fighters') == [1, 2] and 'Weekly' not in str(e.get('group', '')) and e['group'] != 'Experimental')
m0 = D['maps'][0]; bots = [next(b for b in D['bots'] if b['rank'] == 1 and b['hero'] == h) for h in ('Warden', 'Nobushi', 'Raider', 'Raider')]
props = [{'nameId': 'mapChoices', 'values': [{'properties': [{'nameId': k, 'values': [{'value': str(m0[k])}]} for k in ('worldID', 'divisionID', 'contextID', 'locationID')]}]}]
for b in range(4):
    props.append({'nameId': 'bot_%d_bsdChoices' % b, 'values': [{'value': bots[b]['id']}]})
    for k, x in enumerate([E1, E2[:4], [], []][b]): props.append({'nameId': 'bot_%d_modifierSlot_%d_choices' % (b, k), 'values': val(*x)})
for i, x in enumerate(MINE): props.append({'nameId': 'playerModifierSlot_%d_choices' % i, 'values': val(*x)})
QUEST = os.path.join(paths.MOD, 'custom_arcade', 'zz_live_modifiers.json')
def arcade():
    p = G.log_size(); cmd('fh_arcade zz_live_modifiers'); cmd('fh_arcade /play'); G.wait_log(r'flowmsg UpdateCharacterSelection taken=1', 90, since=p); time.sleep(8); G.send('!charsel'); end = time.time() + 100
    while time.time() < end and not any('mods: spawn' in l for l in G.log_since(p)): time.sleep(2)
    time.sleep(9); return p, on()
def leave(): cmd('fh_flow QuitToMainMenu'); time.sleep(18)
try:
    json.dump({'id': 'weekly', 'itemId': D['bases'][0]['itemId'], 'quantity': 1, 'creationDate': '', 'obj': {'data': {'encounters': [{'definitionId': mission['id'], 'properties': props}]}}, 'custom': {'botLevel': 0, 'more': ' '.join('0:%d:%d:%s' % (w, lv, ident[x]) for w in (1, 2) for x, lv in E2[4:])}}, open(QUEST, 'w'))
    G.start(); G.menu(); time.sleep(3); start = G.log_size()
    for c in ('fh_gamemode 0', 'fh_teamsize 1 1', 'fh_teamsize 2 1', 'fh_mods clear', 'fh_mods icons 0', 'fh_mods nostory 1'): cmd(c)
    for x in LIST: cmd('fh_mods add %s 3' % x)
    G.match(mode='Elimination'); time.sleep(8); cmd('fh_keepround -1'); r = on(); print('  ', r)
    check('a normal match: all ten on both', len(r) == 2 and all(set(LIST) <= set(v) for v in r.values()))
    check('with their strength', all(v[x] in ('III', 'II', 'I') for v in r.values() for x in LIST if x in v) and any(v.get('Damage++') == 'III' for v in r.values()))
    cmd('fh_input lock 1'); time.sleep(1.5); shot('icons_off_1'); time.sleep(2.6); shot('icons_off_2'); cmd('fh_mods icons 1')
    for i in range(4): time.sleep(2.1); shot('icons_on_%d' % i)
    cmd('fh_mods icons 0'); cmd('fh_input off'); leave()
    p, r = arcade(); print('  ', r); me = next((k for k in r if not k.startswith('[BOT]') and set(x for x, _ in MINE) <= set(r[k])), None); foes = [v for k, v in r.items() if k != me]
    check('the quest: the list is left out', any('story or arcade: the list' in l for l in G.log_since(p)) and not any(set(LIST) & set(v) for v in r.values()))
    num = {'I': 1, 'II': 2, 'III': 3}; have = lambda v: sorted((k, num[l]) for k, l in v.items())
    check('the player has his own of the quest', me and have(r[me]) == sorted(MINE))
    check('three enemies: the first has his one, the second comes twice, each time with all six', len(foes) == 3 and sorted(map(have, foes)) == sorted([sorted(E1), sorted(E2), sorted(E2)]))
    heroes = {m[1]: m[2] for m in (re.search(r'movewatch: (.+?) \(team 2, bot\) -> (\w+) ', l) for l in G.log_since(p)) if m}; print('  ', heroes)
    check('a Warden and two Nobushi, as chosen', sorted(heroes.values()) == ['Nobushi', 'Nobushi', 'Warden'])
    shot('quest'); leave(); cmd('fh_mods nostory 0'); p, r = arcade(); print('  ', r)
    check('the switch off: the list is there too', r and all(set(LIST[:3]) <= set(v) for v in r.values())); leave()
    check('no crash', G.pid() and not any('! crash' in l for l in G.log_since(start)))
finally:
    if G.pid():
        for c in ('fh_arcade off', 'fh_mods nostory 1', 'fh_mods icons 0', 'fh_mods clear'): cmd(c)
    if os.path.exists(QUEST): os.remove(QUEST)
    G.stop()
print('RESULT: %d of %d passed' % (sum(good), len(good))); sys.exit(0 if all(good) else 1)
