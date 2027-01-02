"""live_apollyon.py: fh_apollyon in a real match: she is made, speaks, and all her boss attacks come out with the player's buttons. Starts the game itself, about 5 minutes. The hero last played is
set to the Warden for it (save\\profile.txt, put back at the end). --buttons: only the normal buttons; --lan: the way of a LAN match, without another PC."""
import os, re, shutil, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fhlive as G

PROFILE = os.path.join(G.GAME, 'FHUnchained', 'save', 'profile.txt'); good = []
def check(name, ok, more=''): good.append(bool(ok)); print('PASS' if ok else 'FAIL', name, more, flush=True)
def moves(pos): return [m[1].strip() for m in (re.search(r'movewatch: \S+ \(team 1, player\) -> (.*?) \([0-9a-f]+\) at', l.replace('Apollyon (story) ', '')) for l in G.log_since(pos)) if m]
def fighters(): return [x for x in G.cmd('fh_fighters', .5) if ' team ' in x]
def place(x): return [float(v) for v in re.search(r' at (\S+) (\S+) (\S+)', x).groups()]

G.stop(); time.sleep(2); shutil.copy(PROFILE, PROFILE + '.test')
s = open(PROFILE, encoding='utf-8').read()
open(PROFILE, 'w', encoding='utf-8', newline='').write(re.sub(r'"LastPlayedCharacter":"\d+"', '"LastPlayedCharacter":"1163852963"', s, count=1))
try:
    G.start(); G.menu(); time.sleep(3)
    for c in ('fh_gamemode 0', 'fh_teamsize 1 1', 'fh_teamsize 2 1', 'fh_apollyon lan' if '--lan' in sys.argv else 'fh_apollyon 1'): G.cmd(c)
    G.match(mode='Elimination'); start = G.log_size(); time.sleep(10); G.cmd('fh_keepround -1')
    said = lambda t: any(t in l for l in G.log_since(0))
    check('the fighter is made from her hero', said('is made from her hero')); check('her voice', said('her voice is ready: 18 sounds')); check('her boss moves are on', said('her boss moves are on'))
    end = time.time() + 20
    while time.time() < end and not said('her picture is up'): time.sleep(1)
    check('her picture', said('her picture is up')); G.cmd('fh_shot ' + os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'build', 'reports', 'live_apollyon.bmp').replace('\\', '/'), .6)
    bot = [x for x in fighters() if '[BOT]' in x][0]; me = place([x for x in fighters() if '[BOT]' not in x][0])
    # guard mode needs an enemy to lock on (the story's moves have none without): one who can't move, 5 m away
    for r in ('Movement', 'Sprint'): G.cmd('fh_rule %s 0' % r, .2)
    G.cmd('fh_input lock 1', .3)
    def beside(dx=0, dy=0):
        for x in fighters():
            if ' dead ' in x: G.cmd('fh_respawn ' + (re.search(r'\](\S+)', x)[1] if '[BOT]' in x else 'me')); time.sleep(4)
        G.cmd('fh_teleport me %.1f %.1f %.1f' % (me[0] + dx, me[1] + dy, me[2] + .4)); G.cmd('fh_teleport %s %.1f %.1f %.1f' % (re.search(r'\](\S+)', bot)[1], me[0] + dx, me[1] + dy + 5, me[2] + .4)); time.sleep(1.7)
    def combo(emote, button, want, more=''):
        for dx, dy in ((0, 0), (0, 5), (0, -5), (5, 0), (-5, 0), (0, 0)):              # (a wall can stop an attack: from another place then)
            beside(dx, dy)
            G.cmd('fh_input guard ' + (button.split()[1] if button.split()[1] in 'lrt' else 'r'), .3); time.sleep(.6)
            pos, t, k = G.log_size(), time.time(), 0
            G.send('fh_emote %d' % emote); time.sleep(.42); G.send('fh_input ' + button)
            while time.time() - t < (11 if more else 4):
                m = moves(pos)
                if k < len(more) and any('Attack_%d_' % (k + 1) in x and x.endswith(('Miss', 'Hit')) for x in m): G.send('fh_input heavy %s 14' % more[k]); k += 1
                elif any('IdleCombat' in x for x in m[1:]): break
                time.sleep(.03)
            m = moves(pos)
            if any(want in x for x in m): return m
        return m
    if '--buttons' not in sys.argv:                          # (only the normal buttons)
        m = combo(1, 'light r 3', 'Spinning_Blade_RH_Attack'); check('emote + light: spinning blade', any('Spinning_Blade_RH' in x for x in m), m[:4])
        m = combo(1, 'heavy l 3', 'SpinningBlade_Attack_LH'); check('emote + heavy left: from the other side', any('SpinningBlade_Attack_LH' in x for x in m), m[:4])
        m = combo(2, 'dodge f 4', 'Impale_Charge'); check('taunt + dodge forward: impale', any('Impale_Charge' in x for x in m), m[:4])
        m = combo(1, 'heavy t 3', 'Chain_Attack_5', 'tlrr'); check('emote + heavy top, top, left, right, right: five attacks', any('Chain_Attack_5' in x for x in m), [x[-14:] for x in m if 'Strike' in x])
    # the normal buttons
    def guard(side, button, want, more=()):
        for n in range(5):                               # (a chain has its moment: another one each time)
            beside()
            G.cmd('fh_input guard ' + side, .3); time.sleep(.5); pos = G.log_size(); G.send('fh_input ' + (button % (6 + 6 * n) if '%d' in button else button)); time.sleep(3.2)
            m = moves(pos)
            if any(want in x for x in m): return m
        return m
    ids = {int(m[1], 16) >> 20 for m in (re.search(r'movewatch: \S+ \(team 1, player\) -> .*? \((\w+)\) at', l) for l in G.log_since(start)[-400:]) if m}
    check('she fights with the moves of the story (ids b5f.....)', 0xb5f in ids, ['%x' % i for i in ids][:6])
    G.cmd('fh_teleport me %.1f %.1f %.1f' % (me[0], me[1], me[2] + 60)); time.sleep(7); fell = ' dead ' in [x for x in fighters() if '[BOT]' not in x][0]; beside(); time.sleep(1); pos = G.log_size()
    G.send('fh_input light r 3'); time.sleep(2); new = {int(m[1], 16) >> 20 for m in (re.search(r'movewatch: \S+ \(team 1, player\) -> .*? \((\w+)\) at', l) for l in G.log_since(pos)) if m}
    check('also after a fall and coming back', fell and new == {0xb5f}, ['%x' % i for i in new])
    for side, button, want, what in (('t', 'heavy t 4', 'Extended_Warden_Chain_Attack_1', 'heavy from the top: her chain'), ('r', 'zone r 4', 'Spinning_Blade_RH', 'zone attack: spinning blade'),
                                     ('l', 'zone l 4', 'SpinningBlade_Attack_LH', 'zone attack with the guard on the left: from the other side'), ('l', 'heavy l 4', 'Extended_Warden_Chain_Attack_3', 'heavy from the left: her third strike'), ('r', 'heavy r 4', 'Extended_Warden_Chain_Attack_4', 'heavy from the right: her fourth'),
                                     ('r', 'light r 3, wait %d, heavy l 4', 'Extended_Warden_Chain_Attack_3', 'light, then heavy left: hers too'),
                                     ('r', 'dodge f 3, wait %d, guardbreak 3', 'Impale_', 'dodge and guard break: impale')):
        m = guard(side, button, want); check(what, any(want in x for x in m), m[:4])
    G.cmd('fh_input guard 0', .3)
    for r in ('Movement', 'Sprint'): G.cmd('fh_rule %s -1' % r, .2)
    pos = G.log_size(); G.cmd('fh_bots add 2 GMES25_W1_Apollyon'); time.sleep(9); check('she comes as an enemy', any('Apollyon' in x for x in fighters()))
    check('no crash', G.pid() and not any('! crash' in l for l in G.log_since(start)))
finally:
    G.stop(); time.sleep(2); shutil.move(PROFILE + '.test', PROFILE)
print('RESULT: %d of %d passed' % (sum(good), len(good))); sys.exit(0 if good and all(good) else 1)
