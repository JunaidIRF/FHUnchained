r"""live_input.py: functional test of moves with inputs pressed by the DLL (fh_input, developer command), so links
can be tested without a player. Needs a running match (python tests\live\fhlive.py match: Hero Tactics, Warden vs a bot).
Report: build\reports\live_input.txt.
  1. fh_input probe: the hook runs and finds the local fighter's agent
  2. light left / heavy left / heavy left + feint: the moves the fighter does (fh_console.log "~ input:" lines)
  3. added link: fh_move link <LL> <LH> 0 (the left light gets the left heavy's feint link), then light left +
     feint after a few ticks: the fighter should go from Attack_LL_Strike to the heavy's feint move
  4. fh_move unlink: back
"""
import os, re, sys, time, json
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G

REPORT = paths.report('live_input.txt')
DB = json.load(open(os.path.join(paths.DATA, 'movedb.json'), encoding='utf-8'))['moves']
LL, LH = 0x45627382, 0xd3748d2b
lines, fails = [], []
def say(*a):
    s = ' '.join(str(x) for x in a); print(s, flush=True); lines.append(s)
def save(): open(REPORT, 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
def name(h): return DB.get('%x' % h, {}).get('n', '?')
def run(c, t=15):
    try: out = G.cmd(c, t)
    except Exception as e:                  # the command file was missed once (15:44): send it again
        try: out = G.cmd(c, t); out = ['(sent again after no answer)'] + out
        except Exception as e2: out = ['(no answer: %s)' % e2]
    say('> ' + c); [say('    ' + l) for l in out]
    return out
def check(ok, what):
    say(('PASS ' if ok else 'FAIL ') + what)
    if not ok: fails.append(what)
def moves_after(pos):
    """the moves the local fighter did since log position pos, in order (from '~ input: move now X')"""
    seq = []
    for l in G.log_since(pos):
        m = re.search(r'input: move now ([0-9a-f]+)', l)
        if m:
            v = int(m.group(1), 16)
            if v and (not seq or seq[-1] != v): seq.append(v)
    return seq
def press(steps, settle=2.5):
    pos = G.log_size()
    run('fh_input ' + steps)
    time.sleep(settle)
    seq = moves_after(pos)
    say('    moves: ' + ' -> '.join('%s (%x)' % (name(v), v) for v in seq))
    return seq
def feints_after_ll(s):
    return LL in s and any('Feint' in name(v) for v in s[s.index(LL) + 1:])
def idle():
    time.sleep(2.0)

say('live input', time.strftime('%Y-%m-%d %H:%M'))
run('fh_input probe'); time.sleep(1.0)
out = run('fh_input probe')
hit = [l for l in out if 'ours' in l]
FIGHTER = int(re.search(r'your fighter ([0-9A-Fa-f]+)', ' '.join(out)).group(1), 16) if re.search(r'your fighter ([0-9A-Fa-f]+)', ' '.join(out)) else 0
m = re.search(r'ours (\d+)', hit[0]) if hit else None
check(m and int(m.group(1)) > 0, 'probe: the builder hook sees the local fighter')
if not (m and int(m.group(1)) > 0): save(); sys.exit(1)

run('fh_input lock on')                    # guard mode: the locked moves (else the _OOL_ ones, which have no feints)
run('fh_input guard l')                    # in guard mode an attack needs the guard on its side (+0x1C & 7)
time.sleep(1.5)
idle()
s = press('light l 2')
check(LL in s, 'light left -> Attack_LL_Strike')
idle()
s = press('heavy l 2')
check(any(name(v).startswith('Attack_LH') for v in s), 'heavy left -> an Attack_LH move')
idle()
feint_seen = []
for w in (2, 4, 6, 9):
    idle()
    s = press('heavy l 2, wait %d, feint 3' % w)
    feint_seen = [v for v in s if 'Feint' in name(v)]
    if feint_seen: say('    feint with wait %d' % w); break
check(bool(feint_seen), 'heavy left + feint -> a feint move')
idle()

# 3. added link: LL gets LH's link 0 (the feint)
run('fh_move link %x %x 0' % (LL, LH)); time.sleep(1.5)
run('fh_move links %x' % LL)
run('fh_move linkwatch %x' % LL)           # which of LL's links the game checks (and from where)
ok = False
for w in (2, 4, 6, 9, 12):
    idle()
    s = press('light l 2, wait %d, feint 3' % w)
    if LL in s and any('Feint' in name(v) for v in s[s.index(LL) + 1:]):
        ok = True
        say('    feint after Attack_LL_Strike with wait %d' % w)
        break
run('fh_move linkwatch show'); run('fh_move linkwatch off')
check(ok, 'added link: light left + feint -> Attack_LL_Strike then a feint move')
if not ok:                                  # diagnostics: the clone's condition tree next to the template's
    try:
        import fhmem
        mm = fhmem.Game()
        nn = mm.move_nodes([LL, LH])
        def tree(cnd, d=0):
            if not cnd or d > 3: return
            say('      %s%x %s' % ('  ' * d, cnd, (mm.rd(cnd, 0x40) or b'').hex(' ')))
            p, cnt = mm.array(cnd + 0x20)
            for i in range(min(cnt, 8)): tree(mm.q(p + 8 * i), d + 1)
        for k, v in nn.items(): say('    node %x copies %s' % (k, [hex(x) for x in v]))
        p, cnt = mm.array(nn[LL][0] + 0x60); cl = mm.q(p + 8 * (cnt - 1))
        p2, c2 = mm.array(nn[LH][0] + 0x60); tb = mm.q(p2)
        say('    clone %x (+0x78 %d), timing %s' % (cl, mm.rd(cl + 0x78, 1)[0], (mm.rd(mm.q(cl + 0x80), 0x30) or b'').hex(' ')))
        tree(mm.q(cl + 0x38))
        say('    template link %x, timing %s' % (tb, (mm.rd(mm.q(tb + 0x80), 0x30) or b'').hex(' ')))
        tree(mm.q(tb + 0x38))
    except Exception as e: say('    diagnostics failed:', e)
    # is the clone evaluated at all? a forced copy (condition off, whole move) must fire at once if it is
    run('fh_move unlink %x' % LL); time.sleep(1.0)
    run('fh_move link %x %x 0 force' % (LL, LH)); time.sleep(1.5)
    idle(); s = press('light l 2')
    say('    DIAG forced link: %s' % ('TAKEN (the clone is evaluated: its condition fails)' if feints_after_ll(s) else 'NOT taken (the clone is not evaluated)'))
    run('fh_move unlink %x' % LL); time.sleep(1.0)
    run('fh_move link %x %x 0' % (LL, LH)); time.sleep(1.5)
    idle(); s = press('light l 2, wait 2, feint 3')
    say('    DIAG relinked once more: %s' % ('feint' if feints_after_ll(s) else 'no feint'))
    # which node object does the fighter play? (fighter +0x668 Actor, +0x368 handler, +0x48 main entry, +0x18 clip)
    try:
        import fhmem, threading
        mm = fhmem.Game(); seen = {}
        nn = mm.move_nodes([LL])
        def poll():
            for _ in range(60):
                act = mm.q(FIGHTER + 0x668); h = mm.q(act + 0x368) if act else 0; clip = mm.q(h + 0x48 + 0x18) if h else 0
                if clip and clip not in seen: seen[clip] = (mm.q(clip + 0x18), mm.q(clip) - mm.base, mm.array(clip + 0x60)[1])
                time.sleep(0.02)
        th = threading.Thread(target=poll); th.start()
        G.cmd('fh_input light l 2', 15); th.join()
        say('    DIAG installed LL node(s): %s' % [hex(x) for x in nn.get(LL, [])])
        for clip, (mid, vt, cnt) in seen.items():
            say('    DIAG fighter played node %x: move %x (%s), vtable rva %x, %d links%s' % (clip, mid, name(mid), vt, cnt, '  <- ours' if clip in nn.get(LL, []) else ''))
    except Exception as e: say('    DIAG clip poll failed:', e)
    # first-use theory: the top light, never played yet in this match. Played once WITHOUT a link, then linked
    # (TH feint, link 0): if this also fails, a move played before its link is the trigger
    TL, TH = 0x456279cd, 0xd3748d91
    run('fh_move unlink %x' % LL); run('fh_input guard t'); time.sleep(1.0)
    idle(); s0 = press('light t 2')
    run('fh_move link %x %x 0' % (TL, TH)); time.sleep(1.5)
    idle(); s1 = press('light t 2, wait 2, feint 3')
    say('    DIAG top light played first, then linked: %s' % ('feint' if TL in s1 and any('Feint' in name(v) for v in s1[s1.index(TL) + 1:]) else 'NO feint'))
    run('fh_move unlink %x' % TL); run('fh_input guard l'); time.sleep(1.0)
    run('fh_move link %x %x 0' % (LL, LH)); time.sleep(1.0)

# control: without the link the same input gives no feint
run('fh_move unlink %x' % LL); time.sleep(1.5)
idle()
s = press('light l 2, wait %d, feint 3' % (w if ok else 6))
check(LL in s and not any('Feint' in name(v) for v in s[s.index(LL) + 1:] if LL in s), 'no link: light left + feint -> no feint')

def feints_after(s, first):
    return first in s and any('Feint' in name(v) for v in s[s.index(first) + 1:])

# 5. mod API v4 (movetweak): the right light gets a feint (template chosen in the DLL)
RL = 0x45627228
run('fh_movetweak Warden Attack_RL_Strike feint'); time.sleep(1.5)
run('fh_input guard r'); time.sleep(1.0)
s = press('light r 2, wait 2, feint 3')
check(feints_after(s, RL), 'API feint: right light + feint -> Attack_RL_Strike then a feint move')
run('fh_movetweak reset'); time.sleep(1.5)
idle()
s = press('light r 2, wait 2, feint 3')
check(RL in s and not feints_after(s, RL), 'API reset: right light + feint -> no feint')

# 6. speed 50 on the left light with its added feint: the copied window is scaled, so a late feint works only slowed
run('fh_input guard l'); time.sleep(1.0)
run('fh_move link %x %x 0' % (LL, LH)); time.sleep(1.5)
late = {}
for w in (10, 20, 30, 40):
    idle()
    late[w] = feints_after(press('light l 2, wait %d, feint 3' % w), LL)
last_normal = max([w for w in late if late[w]] or [0])
say('    normal speed: feint works up to wait %d %s' % (last_normal, late))
run('fh_move set move %x speed 50' % LL); time.sleep(1.5)
slow = {}
for w in (20, 30, 40, 50, 60):
    idle()
    slow[w] = feints_after(press('light l 2, wait %d, feint 3' % w, settle=3.5), LL)
last_slow = max([w for w in slow if slow[w]] or [0])
say('    speed 50: feint works up to wait %d %s' % (last_slow, slow))
check(last_normal > 0 and last_slow > last_normal, 'speed 50: the added feint window is later (%d -> %d ticks)' % (last_normal, last_slow))
run('fh_move unset move %x speed' % LL)
run('fh_move unlink %x' % LL); time.sleep(1.0)

run('fh_input off')
bad = [l for l in G.log_since(0) if '! moves:' in l]
check(not bad, 'fh_console.log: no "! moves:" warnings (%d)' % len(bad))
say('RESULT: %d failed' % len(fails), fails)
save()
