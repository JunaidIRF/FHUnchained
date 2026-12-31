r"""live_oldmoves.py: fh_oldmoves on | off (src/features/oldmoves.c) in a real match with pressed inputs. The profile's last played
hero must be Warden (LastPlayedCharacter 1141287975); needs the PC unlocked. Report: build\reports\live_oldmoves.txt"""
import json, os, re, sys, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G
REPORT = paths.report('live_oldmoves.txt')
D = json.load(open(os.path.join(paths.DATA, 'movedb.json'), encoding='utf-8'))
DB = D['moves']; OWN = {int(i, 16): h['name'] for h in D['heroes'] for i in h['own']}
lines, fails = [], []
def say(*a): s = ' '.join(str(x) for x in a); print(s, flush=True); lines.append(s)
def ck(ok, what):
    say(('PASS ' if ok else 'FAIL ') + what)
    if not ok: fails.append(what)
def nm(v): return '%s %s [%x]' % (OWN.get(v, '(shared)' if '%x' % v in DB else 'NOT IN TODAYS DB'), DB.get('%x' % v, {}).get('n', ''), v)
def run(c, t=20):
    out = G.cmd(c, t); say('> ' + c, '|', ' / '.join(out)[:220]); return out
def press(steps, settle=4):
    pos = G.log_size(); run('fh_input ' + steps); time.sleep(settle)
    seq = []
    for l in G.log_since(pos):
        m = re.search(r'input: move now ([0-9a-f]+)', l)
        if m:
            v = int(m.group(1), 16)
            if v and (not seq or seq[-1] != v): seq.append(v)
    say('    you:', ' -> '.join(nm(v) for v in seq)); return seq
SETS = [('guard r', 'heavy r 2'), ('guard l', 'heavy l 2'), ('guard t', 'heavy t 2'), ('guard r', 'light r 2'), ('guard l', 'light l 2'), ('guard t', 'light t 2')]
def round_(tag):
    say('--- ' + tag); r = {}
    for g, a in SETS: run('fh_input ' + g); time.sleep(1); r[a] = press(a)
    return r
say('live oldmoves', time.strftime('%Y-%m-%d %H:%M'))
if not G.pid(): G.start(); G.menu()
say('match:', G.match(timeout=420)[:120]); time.sleep(12)
run('fh_input probe'); time.sleep(1); run('fh_input lock on'); time.sleep(2)
new = round_('today')
ck(any(OWN.get(v) == 'Warden' for s in new.values() for v in s), 'the hero is Warden')
pos = G.log_size(); run('fh_oldmoves on')
try: say(G.wait_log(r'Old .* ON \(fh_oldmoves', 60, since=pos)); ok = True
except Exception as e: ok = False; say(e)
for l in G.log_since(pos):
    if 'old moveset' in l or 'loadset' in l: say('   ', l[:200])
ck(ok, 'the old moveset is switched on')
if ok:
    time.sleep(2); old = round_('old')
    n = sum(any('%x' % v not in DB for v in s) for s in old.values())
    ck(n >= 5, 'attacks done with old moves: %d of %d' % (n, len(old)))
    run('fh_oldmoves off'); say('   ', [l[-60:] for l in G.log_since(pos) if 'decisions made' in l][-1:]); time.sleep(3); back = round_('off again')
    n = sum(any(OWN.get(v) == 'Warden' for v in s) for s in back.values())
    rest = list(back.values())[1:]          # the first attack after a switch still comes from the moveset before
    ck(n >= 5 and not any('%x' % v not in DB for s in rest for v in s), 'attacks with today\'s moves again (from the second on): %d of %d' % (n, len(back)))
run('fh_input off'); ck(bool(G.pid()), 'game still running')
for l in G.log_since(pos):
    if 'crash' in l: say(l[:250])
say('RESULT: ' + ('%d failed: %s' % (len(fails), fails) if fails else 'ALL PASS'))
open(REPORT, 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
