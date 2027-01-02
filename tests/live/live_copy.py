r"""live_copy.py: private copies of moves (src/moves/movecopy.c) in a real match with pressed inputs. Starts the game and a Hero Tactics
match by itself. Parts: python live_copy.py [running]
  1. right heavy <- a private copy of Lawbringer's running attack: it plays, its parts are its own (fh_move copydiff)
  2. a value of the copy: the copy's damage changes, Lawbringer's own move keeps his
  3. the copy's speed, back again, the copy taken away: the hero's own right heavy"""
import json, os, re, sys, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G
D = json.load(open(os.path.join(paths.DATA, 'movedb.json'), encoding='utf-8')); DB = D['moves']
OWN = {int(i, 16): h['name'] for h in D['heroes'] for i in h['own']}
lines, fails = [], []
def say(*a): s = ' '.join(str(x) for x in a); print(s, flush=True); lines.append(s)
def ck(ok, what):
    say(('PASS ' if ok else 'FAIL ') + what)
    if not ok: fails.append(what)
    return ok
def nm(v): return ('COPY %x' % (v & 0xFFFFFFFFFF)) if v >> 60 == 0xC else '%s %s' % (OWN.get(v, '(shared)'), DB.get('%x' % v, {}).get('n', '%x' % v))
def run(c, t=20):
    out = G.cmd(c, t); say('> ' + c, '|', ' / '.join(out)[:900]); return out
def press(steps, settle=3.0):
    pos = G.log_size(); run('fh_input ' + steps); time.sleep(settle)
    seq = []
    for l in G.log_since(pos):
        m = re.search(r'input: move now ([0-9a-f]+)', l)
        if m:
            v = int(m.group(1), 16)
            if v and (not seq or seq[-1] != v): seq.append(v)
    say('    you:', ' -> '.join(nm(v) for v in seq)); time.sleep(1.0)
    return seq
def match():
    if not (len(sys.argv) > 1 and sys.argv[1] == 'running'):
        if not G.pid(): G.start(); G.menu()
        G.cmd('fh_match hero 1141287975')            # Warden
        say('match:', G.match(timeout=420)[:120]); time.sleep(12)
def hero():
    """lock on, guard right; the hero played now"""
    run('fh_move reload'); run('fh_input probe'); time.sleep(3); run('fh_input lock on'); run('fh_input guard r'); time.sleep(2)
    for _ in range(3):
        h = next((OWN[v] for v in press('heavy r 2') if v in OWN and DB['%x' % v]['n'] == 'Attack_RH_Strike'), '')
        if h: return h
    return ''
def own(h, name): return next(v for v, o in OWN.items() if o == h and DB['%x' % v]['n'] == name and DB['%x' % v]['g'] == name)
def finish(name):
    say('RESULT: ' + ('%d failed: %s' % (len(fails), fails) if fails else 'ALL PASS'))
    open(paths.report(name), 'w', encoding='utf-8').write('\n'.join(lines) + '\n'); sys.exit(bool(fails))
if __name__ == '__main__':
    SPRINT = 0x6098f64f; AB = DB['6098f64f']['a']; match(); H = hero()
    if not ck(bool(H), 'the hero (%s)' % H): finish('live_copy.txt')
    RH = own(H, 'Attack_RH_Strike'); C = 0xC << 60 | RH; A = 0xA << 60 | RH
    pos = G.log_size()
    run('fh_move copy %x %x' % (C, SPRINT)); run('fh_move replace %x %x' % (RH, C))
    try: say(G.wait_log(r'moves: [1-9]\d* private cop.* made now', 90, since=pos)); ok = True
    except Exception as e: ok = False; say(e)
    for l in G.log_since(pos):
        if 'moves:' in l or '! ' in l: say('   ', l[:200])
    if not ck(ok, 'the copy is made'): finish('live_copy.txt')
    time.sleep(2); run('fh_move copydiff %x' % C)
    for i in range(3):
        s = press('heavy r 2'); ck(C in s and RH not in s and SPRINT not in s, 'right heavy plays the copy'); ck(bool(s) and s[-1] != C, 'and it ends')
    ck(bool(G.pid()), 'game running')
    run('fh_move set ability %x damage 41' % A); time.sleep(1.5)
    say('\n'.join(l[:200] for l in G.log_since(pos) if 'moves:' in l)[-900:])
    run('fh_move set move %x speed 200' % C); time.sleep(1); run('fh_move links %x' % C); run('fh_move links %x' % SPRINT)
    press('heavy r 2'); run('fh_move unset move %x speed' % C)
    run('fh_move unreplace %x' % RH); run('fh_move uncopy %x' % C); time.sleep(2)
    s = press('heavy r 2'); ck(RH in s and C not in s, 'his own right heavy again'); run('fh_input off'); ck(bool(G.pid()), 'game still running')
    finish('live_copy.txt')
