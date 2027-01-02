r"""live_react.py [running]: "react" (src/moves/movecopy.c): what only the other hero does when hit in his move. The Warden's right heavy <- Black
Prior's all-block counter, against a bot that attacks (Duel). Without "react" a hit gives the Warden's stagger, with it Black Prior's flip."""
from live_copy import *
if not (len(sys.argv) > 1 and sys.argv[1] == 'running'):
    if not G.pid(): G.start(); G.menu()
    G.cmd('fh_match hero 1141287975'); say('match:', G.match(timeout=420, mode='Duel')[:120]); time.sleep(20)
ME = re.search(r'(?m)^name=(.*)$', open(os.path.join(G.GAME, 'FHUnchained', 'offline.ini'), encoding='utf-8-sig').read())[1].strip()
run('fh_fighter health %s 5000' % ME);
H = hero(); H = H or hero()
if not ck(H == 'Warden', 'Warden (%s)' % H): finish('live_react.txt')
RH = own(H, 'Attack_RH_Strike'); C = 0xC << 60 | RH; ENTRY, ACTIVE = 0xd35488d0, 0xd3548f2b
OK = {int(k, 16) for k, v in DB.items() if v['g'] == 'Melee_Counter_Success'}
def tries(n):
    flips, hits, seqs = 0, 0, 0
    for _ in range(n):
        s = press('heavy r 2', 3.2)
        if SUB in s:
            seqs += 1; a = s[s.index(SUB) + 1:]
            flips += any(v in OK for v in a); hits += any(v not in OK and ('Reaction' in nm(v) or 'Hit' in nm(v) or 'Contact' in nm(v) or nm(v).startswith('(shared)')) for v in a[:2])
        if flips >= 2: break
    return seqs, hits, flips
SUB = C | (ACTIVE & 0x3FFFFFF) << 34; run('fh_move set move %x speed 25' % SUB)
for mode in ('', ' react'):
    pos = G.log_size(); run('fh_move copy %x %x%s' % (C, ENTRY, mode)); run('fh_move replace %x %x' % (RH, C))
    try: say(G.wait_log(r'moves: \d+ private cop\S+ made now', 90, since=pos)[:160])
    except Exception as e: say(e)
    time.sleep(3); run('fh_move reactlog 60'); run('fh_fighter health %s 5000' % ME); r = tries(9); say('   %s: counter stood %d times, hit %d, flips %d' % (mode or 'without', *r))
    if mode: ck(r[2] > 0, 'hit in the counter: the flip')
    else: ck(r[2] == 0, 'without react: no flip')
    run('fh_move unreplace %x' % RH); run('fh_move uncopy %x' % C); time.sleep(2.5)
[say('   ', l[:200]) for l in G.log_since(0) if 'react:' in l][-60:]; run('fh_move reactlog 0'); run('fh_input off'); ck(bool(G.pid()), 'game running'); finish('live_react.txt')
