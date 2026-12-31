r"""live_input_files.py: the added feint from a movesets FILE (installed when the moves load, the way OfflineTool's
Feint box works), checked with pressed inputs. The caller puts a movesets file with
"link 45627382 d3748d2b 0" in place before the game starts and removes it after. Prints RESULT."""
import os, re, sys, time, json
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G

DB = json.load(open(os.path.join(paths.DATA, 'movedb.json'), encoding='utf-8'))['moves']
LL = 0x45627382
def name(h): return DB.get('%x' % h, {}).get('n', '?')
def press(steps, settle=2.5):
    pos = G.log_size(); G.cmd('fh_input ' + steps, 15); time.sleep(settle)
    seq = []
    for l in G.log_since(pos):
        m = re.search(r'input: move now ([0-9a-f]+)', l)
        if m:
            v = int(m.group(1), 16)
            if v and (not seq or seq[-1] != v): seq.append(v)
    time.sleep(1.0)
    return seq
def feint_after(s): return LL in s and any('Feint' in name(v) for v in s[s.index(LL) + 1:])

print(' / '.join(G.cmd('fh_move links %x' % LL, 15)))
G.cmd('fh_input probe', 15); time.sleep(1)
G.cmd('fh_input lock on', 15); G.cmd('fh_input guard l', 15); time.sleep(1.5)
plain = press('light l 2')
print('plain light:', [name(v) for v in plain])
ok = 0
for i in range(4):
    s = press('light l 2, wait 2, feint 3')
    f = feint_after(s); ok += f
    print('light + feint', i, 'FEINT' if f else 'no', [name(v) for v in s])
G.cmd('fh_input off', 15)
print('RESULT files link: %d/4 feints, plain light %s' % (ok, 'no feint (right)' if not feint_after(plain) else 'FEINTED (wrong)'))
