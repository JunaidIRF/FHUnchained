r"""live_feint_window.py: the added feint on Warden's left light with different windows (copied 1-12, typed 1-11 /
1-10 / 2-8), 4 presses each (light left, then feint): does the feint win against the light's own follow-up link
(12-18), which starts on the frame the copied window ends? Needs a running match. Report build\reports\live_feint_window.txt."""
import os, re, sys, time, json
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G

REPORT = paths.report('live_feint_window.txt')
DB = json.load(open(os.path.join(paths.DATA, 'movedb.json'), encoding='utf-8'))['moves']
LL, LH = 0x45627382, 0xd3748d2b
lines = []
def say(*a):
    s = ' '.join(str(x) for x in a); print(s, flush=True); lines.append(s)
def name(h): return DB.get('%x' % h, {}).get('n', '?')
def c(x):
    out = G.cmd(x, 15); say('>', x, '|', ' / '.join(out)); return out
def trial(steps):
    pos = G.log_size(); G.cmd('fh_input ' + steps, 15); time.sleep(2.5)
    seq, t0 = [], None
    for l in G.log_since(pos):
        m = re.search(r'\[(\d+):(\d+):(\d+)\.(\d+)\].*input: move now ([0-9a-f]+)', l)
        if m:
            t = int(m.group(1)) * 3600 + int(m.group(2)) * 60 + int(m.group(3)) + int(m.group(4)) / 1000
            v = int(m.group(5), 16)
            if v == LL and t0 is None: t0 = t
            seq.append((round(t - t0, 3) if t0 is not None else None, name(v)))
    time.sleep(1.0)
    return seq

say('live feint window', time.strftime('%Y-%m-%d %H:%M'))
c('fh_input lock on'); c('fh_input guard l'); time.sleep(1.5)
res = {}
for label, extra in (('copied', ''), ('1-11', ' 1 11'), ('1-10', ' 1 10'), ('2-8', ' 2 8')):
    c('fh_move link %x %x 0%s' % (LL, LH, extra)); time.sleep(1.5)
    c('fh_move links %x' % LL)
    ok = 0
    G.cmd('fh_move unlink %x' % LL, 15); time.sleep(1.0)
    say('    control (no link):', trial('light l 2'))           # in reach? (Attack_LL_Hit / _Blocked / _Miss)
    c('fh_move link %x %x 0%s' % (LL, LH, extra)); time.sleep(1.5)
    for i in range(4):
        seq = trial('light l 2, wait 2, feint 3')
        f = any('Feint' in n for _, n in seq)
        ok += f
        say('   ', label, i, 'FEINT' if f else 'no', seq)
    res[label] = ok
    c('fh_move unlink %x' % LL); time.sleep(1.0)
c('fh_input off')
say('RESULT feints out of 4:', res)
open(REPORT, 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
