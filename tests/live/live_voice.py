r"""live_voice.py [running]: "voice" (src/moves/movevoice.c): the sounds of the Warden's right heavy as it is, with a shout of his, as Shinobi's kick
with a shout of Shinobi's, and silent. Looks at the names of the sounds that start (fh_soundlog)."""
from live_copy import *
def heard(steps):
    pos = G.log_size(); run('fh_soundlog 400'); press(steps, 2.5); run('fh_soundlog 0')
    l = [m[1] for m in (re.search(r'~ sound: id \d+ (Play_AI_\S+) .*(?:from \+0x19A4DC9|NATSP)', x) for x in G.log_since(pos)) if m]      # (19A4DC9: it is really played; before it the same is asked for)
    say('    voices:', l); return l
match(); H = hero()
if not ck(H == 'Warden', 'Warden (%s)' % H): finish('live_voice.txt')
RH = own(H, 'Attack_RH_Strike'); C = 0xC << 60 | RH; KICK = 0xd374a39c
def rule(w):
    run('fh_move ' + w); time.sleep(2.5)
a = heard('heavy r 2'); b = heard('heavy r 2')
rule('voice %x shout' % RH); l = heard('heavy r 2') + heard('heavy r 2'); ck(any('KWD' in x and 'NATSP' in x for x in l), 'a shout of the Warden\'s')
rule('voice %x off' % RH); l = heard('heavy r 2') + heard('heavy r 2'); ck(not [x for x in l if 'KWDM' in x], 'silent (before: %d, %d)' % (len(a), len(b)))
rule('unvoice %x' % RH); run('fh_move copy %x %x' % (C, KICK)); rule('replace %x %x' % (RH, C)); time.sleep(6)
rule('voice %x other' % C); l = heard('heavy r 2') + heard('heavy r 2'); ck(any('SHIN' in x for x in l), 'the kick with a shout of Shinobi\'s')
run('fh_move unreplace %x' % RH); run('fh_move uncopy %x' % C); run('fh_move unvoice %x' % C)
run('fh_input off'); ck(bool(G.pid()), 'game running'); finish('live_voice.txt')
