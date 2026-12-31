r"""live_replace.py: whole-move copies (src/moves/movereplace.c) in a real match with pressed inputs (fh_input). Starts the game
and a Hero Tactics match (Warden vs a bot) by itself; needs the PC unlocked. Report: build\reports\live_replace.txt
  1. right heavy: Warden's own move
  2. fh_move replace <Warden right heavy> <Lawbringer Attack_Sprint_Strike_Close> (his hero is not in the match: loaded):
     right heavy -> Lawbringer's move, then one of HIS recoveries (Sprint_Att_PushBack_Hit ... or _Miss), never Warden's;
     several times; the fighter ends idle and can act again; what the bot does after a hit is listed
  3. a swap of two of Warden's own moves (top <-> left heavy): each button does the other one
  4. unreplace: his own moves again"""
import json, os, re, sys, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G

REPORT = paths.report('live_replace.txt')
D = json.load(open(os.path.join(paths.DATA, 'movedb.json'), encoding='utf-8'))
DB = D['moves']
OWN = {int(i, 16): h['name'] for h in D['heroes'] for i in h['own']}
SPRINT, SPRINT_AB = 0x6098f64f, DB['6098f64f']['a']
HERO = ''
lines, fails = [], []
def say(*a): s = ' '.join(str(x) for x in a); print(s, flush=True); lines.append(s)
def ck(ok, what):
    say(('PASS ' if ok else 'FAIL ') + what)
    if not ok: fails.append(what)
def nm(v): return '%s %s' % (OWN.get(v, '(shared)'), DB.get('%x' % v, {}).get('n', '%x' % v))
def run(c, t=20):
    out = G.cmd(c, t); say('> ' + c, '|', ' / '.join(out)[:200]); return out
def press(steps, settle=3.5):
    pos = G.log_size(); run('fh_input ' + steps); time.sleep(settle)
    seq, bot = [], []
    for l in G.log_since(pos):
        m = re.search(r'input: move now ([0-9a-f]+)', l)
        if m:
            v = int(m.group(1), 16)
            if v and (not seq or seq[-1] != v): seq.append(v)
        m = re.search(r'movewatch: .*\(team \d, bot\) -> (.*) \(([0-9a-f]+)\) at', l)
        if m and (not bot or bot[-1] != m.group(1)): bot.append(m.group(1))
    say('    you:', ' -> '.join(nm(v) for v in seq)); say('    bot:', ' -> '.join(bot)[:400])
    time.sleep(1.5)
    return seq
def done():
    say('RESULT: ' + ('%d failed: %s' % (len(fails), fails) if fails else 'ALL PASS'))
    open(REPORT, 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
    sys.exit(bool(fails))

say('live replace', time.strftime('%Y-%m-%d %H:%M'))
if not (len(sys.argv) > 1 and sys.argv[1] == 'running'):      # running = a match is on already
    if not G.pid(): G.start(); G.menu()
    say('match:', G.match(timeout=420)[:120])
    time.sleep(12)
run('fh_input probe'); time.sleep(1); run('fh_input lock on'); run('fh_input guard r'); time.sleep(2)
for _ in range(3):                                            # the hero the profile last used
    s = press('heavy r 2')
    HERO = next((OWN[v] for v in s if v in OWN and DB['%x' % v]['n'] == 'Attack_RH_Strike'), '')
    if HERO: break
ck(bool(HERO), 'right heavy: the hero\'s own move (%s)' % HERO)
if not HERO: done()
def own(name): return next(v for v, h in OWN.items() if h == HERO and DB['%x' % v]['n'] == name and DB['%x' % v]['g'] == name)
RH, LH, TH = own('Attack_RH_Strike'), own('Attack_LH_Strike'), own('Attack_TH_Strike')
pos = G.log_size()
run('fh_move replace %x %x' % (RH, SPRINT))
try: say('   ', G.wait_log(r'moves: \d+ replaced move\(s\) wanted, \d+ with the other move loaded, [1-9]', 90, since=pos)[:200]); ok = True
except Exception as e: ok = False; say('    ', e); [say('    ', l[:200]) for l in G.log_since(pos) if 'moves:' in l or 'loadset' in l]
ck(ok, 'Lawbringer\'s move is loaded and in effect')
if not ok: done()
hits, land = 0, False
for i in range(6):
    if i == 3: run('fh_move set ability %s unblockable 1' % SPRINT_AB); time.sleep(2)     # the bot blocks everything: make it land
    s = press('heavy r 2')
    if SPRINT not in s: continue
    hits += 1
    rest = s[s.index(SPRINT) + 1:]
    if i >= 3: land = land or any('Sprint_Att_PushBack' in nm(v) or 'Attack_Sprint_Hit' in nm(v) for v in rest)
    ck(RH not in s, 'try %d: his own right heavy did not play' % (i + 1))
    ck(bool(rest) and (OWN.get(rest[0]) != HERO or 'Idle' in nm(rest[0])), 'try %d: next is %s' % (i + 1, nm(rest[0]) if rest else 'nothing'))
    ck(bool(s) and len(rest) >= 2 or s[-1] != SPRINT, 'try %d: the fighter got out of the move' % (i + 1))
ck(hits >= 4, 'right heavy is Lawbringer\'s move in %d of 6 tries' % hits)
ck(land, 'on a hit: Lawbringer\'s own hit move (the shove)')
run('fh_move unset ability %s unblockable' % SPRINT_AB)
ck(bool(G.pid()), 'game running')
run('fh_move replace %x %x' % (TH, LH)); run('fh_move replace %x %x' % (LH, TH)); time.sleep(4)
run('fh_input guard t'); time.sleep(1); s = press('heavy t 2'); ck(LH in s and TH not in s, 'swap: top heavy button -> the left heavy')
run('fh_input guard l'); time.sleep(1); s = press('heavy l 2'); ck(TH in s and LH not in s, 'swap: left heavy button -> the top heavy')
for m in (RH, TH, LH): run('fh_move unreplace %x' % m)
time.sleep(4)
run('fh_input guard r'); time.sleep(1); s = press('heavy r 2'); ck(RH in s and SPRINT not in s, 'unreplace: his own right heavy again')
run('fh_input off')
ck(bool(G.pid()), 'game still running')
done()
