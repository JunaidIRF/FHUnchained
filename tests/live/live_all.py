r"""live_all.py: every live check in one match (start one first: python tests\live\fhlive.py match).
  1. tests\live\live_links1.py (added links, API v4, speed + links, unlink, anim + link)   -> build\reports\live_links1.txt
  2. tests\live\live_match1.py d3748d91 459b6d1e (animation copy install / restore)        -> build\reports\live_match1.txt
  3. absent hero: fh_move anim Warden TH <- Shugoki TH with Shugoki not in the match: the DLL loads him, the copy
     installs (same group, object present), then unanim
Prints one line per part and a total."""
import os, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G, fhmem
res = []
for name, args in (('links', ['live_links1.py']), ('anim copy', ['live_match1.py', 'd3748d91', '459b6d1e'])):
    p = subprocess.run([sys.executable] + [os.path.join(HERE, a) if a.endswith('.py') else a for a in args], capture_output=True, text=True, timeout=600)
    last = [l for l in p.stdout.splitlines() if l.startswith('RESULT')]
    ok = bool(last) and ('ALL PASS' in last[-1] or ('install OK' in last[-1] and 'restore OK' in last[-1]))
    res.append((name, ok, last[-1] if last else p.stdout[-300:]))
pos = G.log_size()
G.cmd('fh_move anim d3748d91 d374942f')
time.sleep(30)
m = fhmem.Game(); n = m.move_nodes([0xd3748d91, 0xd374942f])
w = m.q(n[0xd3748d91][0] + 0x318) if 0xd3748d91 in n else 0
s = m.q(n[0xd374942f][0] + 0x318) if 0xd374942f in n else 0
ok = bool(w) and w == s and m.q(s) != 0
loaded = any('loading Shugoki' in l for l in G.log_since(pos))
res.append(('absent hero animation', ok, 'auto-load %s, Warden TH group %x == Shugoki TH group %x (object %x)' % ('seen' if loaded else 'NOT seen', w, s, m.q(s) if s else 0)))
G.cmd('fh_move unanim d3748d91')
for name, ok, info in res: print('%-22s %s  %s' % (name, 'PASS' if ok else 'FAIL', info))
print('TOTAL', 'ALL PASS' if all(r[1] for r in res) else 'FAILURES')
