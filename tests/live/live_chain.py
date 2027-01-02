r"""live_chain.py [running]: what follows a replaced move (src/moves/movecopy.c), whole movesets, moves only for one hero, voices. Warden against the bot that blocks.
  1. right heavy <- a copy of Kensei's: his chains, then ("chain") the Warden's own
  2. "moveset": the Warden fights with Kensei's whole moveset; "replace .. for": one move of it is another one, only for the Warden
  3. "voice": another hero's line, silence"""
from live_copy import *
def setup(ls, rx=r'moves: \d+ private cop\S+ made now'):
    pos = G.log_size()
    for l in ls: run('fh_move ' + l)
    try: say('   ', G.wait_log(rx, 90, since=pos)[:200]); time.sleep(2.5); return True
    except Exception as e:
        say(e); [say('   ', l[:220]) for l in G.log_since(pos) if 'moves:' in l or '! ' in l]; return False
def drop(ls):
    for l in ls: run('fh_move ' + l)
    time.sleep(2.5)
def after(s, v): return s[s.index(v) + 1:] if v in s else []
def of(s, h): return [nm(v) for v in s if v >> 60 != 0xC and OWN.get(v) == h and 'Idle' not in nm(v)]
match(); H = hero()
if not ck(H == 'Warden', 'Warden (%s)' % H): finish('live_chain.txt')
RH = own(H, 'Attack_RH_Strike'); TH = own(H, 'Attack_TH_Strike'); C = 0xC << 60 | RH; KEN = own('Kensei', 'Attack_RH_Strike')
part = sys.argv[-1] if sys.argv[-1] in '123' else '123'
if '1' in part:
    for mode, who in (('', 'Kensei'), (' chain %x' % RH, 'Warden')):
        if not ck(setup(['copy %x %x%s' % (C, KEN, mode), 'replace %x %x' % (RH, C)]), 'made (%s)' % (mode or 'his chains')): continue
        s = press('heavy r 2, wait 30, heavy l 12', 3.5); a = after(s, C)
        ck(any(v >> 60 == 0xC for v in a), 'its recovery is a copy'); ck(bool(of(a, who)), 'then a chain of %s: %s' % (who, of(a, who))); other = 'Warden' if who == 'Kensei' else 'Kensei'
        ck(not of(a, other), 'and none of %s' % other)
        drop(['unreplace %x' % RH, 'uncopy %x' % C])
if '2' in part:
    SW, SK = 0x430e193f, 0x49b680e6
    if ck(setup(['moveset %x %x' % (SW, SK)], r'moves: 1 whole moveset'), 'Kensei\'s moveset'):
        press('heavy r 2')                         # (the first move after the change still comes from the old set: he stands in its idle)
        s = press('heavy r 2, wait 30, light r 12', 3.5); ck(len(of(s, 'Kensei')) > 1 and not of(s, 'Warden'), 'heavy, light: %s' % of(s, 'Kensei'))
        s = press('dodge 2'); ck(bool(of(s, 'Kensei')), 'dodge: %s' % of(s, 'Kensei'))
        run('fh_input guard t'); time.sleep(1); KT = own('Kensei', 'Attack_TH_Strike'); CT = 0xC << 60 | KT
        setup(['copy %x %x' % (CT, TH), 'replace %x %x for %x' % (KT, CT, SW)])
        s = press('heavy t 2'); ck(CT in s, 'top heavy: a copy of the Warden\'s, only for him'); run('fh_move list')
        drop(['uncopy %x' % CT, 'unmoveset %x' % SW]); run('fh_input guard r')
        press('heavy r 2'); s = press('heavy r 2'); ck(RH in s, 'his own moveset again')
if '3' in part:
    pos = G.log_size(); run('fh_move voice %x shout' % RH); time.sleep(2.5); press('heavy r 2'); press('heavy r 2')
    run('fh_move voice %x off' % RH); time.sleep(2.5); press('heavy r 2'); run('fh_move unvoice %x' % RH)
    for l in G.log_since(pos):
        if 'voice' in l or '! ' in l: say('   ', l[:200])
run('fh_input off'); ck(bool(G.pid()), 'game running'); finish('live_chain.txt')
