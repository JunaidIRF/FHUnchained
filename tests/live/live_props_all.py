"""live_props_all.py [how many in each match, default 450: there is room for 512] [file with names, one a line: only these]: every object of the list once into a match (starts the game itself, about 35 minutes): what is solid about it (its own collider, a box, nothing),
is it measured, does anything fail. High above the map, all solid, half of them resized. Report: build\\reports\\live_props_all.txt"""
import collections, os, re, sys, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fhlive as G

names = re.findall(r'\{ "(\w+)"', open(os.path.join(paths.SRC, 'features', 'prop_table.h'), encoding='utf-8').read()); each = int(sys.argv[1]) if len(sys.argv) > 1 else 450
names = [n for n in names if not n.startswith('GP_INT_')] if len(sys.argv) < 3 else [l.strip() for l in open(sys.argv[2]) if l.strip()]; out = {}; bad = []; kinds = collections.Counter(); most = 0
for start in range(0, len(names), each):
    G.start(); G.menu(); time.sleep(3)
    for c in ('fh_gamemode 0', 'fh_teamsize 1 1', 'fh_teamsize 2 1'): G.cmd(c)
    G.match(mode='Elimination'); time.sleep(8); G.cmd('fh_keepround -1'); pos = G.log_size()
    at = [float(v) for v in re.search(r' at (\S+) (\S+) (\S+)', [l for l in G.cmd('fh_fighters', .5) if ' team 1 ' in l][0]).groups()]
    part = names[start:start + each]
    for k in range(0, len(part), 100):
        for i, n in enumerate(part[k:k + 100]): G.send('fh_prop add %s %.1f %.1f %.1f 0 %s 1' % (n, at[0] + i % 10 * 60, at[1] + i // 10 * 60, at[2] + 400, '1' if i % 2 else '1.4')); time.sleep(.12)
        last, had = time.time(), -1                      # as long as there is progress (a big map section takes some seconds)
        while time.time() - last < 25:
            time.sleep(1); log = G.log_since(pos); n = sum(' props: ' in l and ' (entity ' in l for l in log) + sum('could not be loaded' in l for l in log)
            if not G.pid() or n >= k + len(part[k:k + 100]): break
            if n != had: last, had = time.time(), n
        time.sleep(4); G.send('fh_prop remove all'); time.sleep(2)
        if not G.pid(): bad.append('THE GAME IS GONE after %s ..' % part[k]); break
    log = G.log_since(pos); num = {}
    for l in log:
        m = re.search(r'props: (\d+) (\S+) at .* \(entity', l)
        if m: num[m[1]] = m[2]; out.setdefault(m[2], 'loaded')
        m = re.search(r'props: at \d+ (\d+) is in the fight, size \S+, (\d+) solid part\(s\), (.*?), body', l)
        if m and m[1] in num: out[num[m[1]]] = '%s, %s part(s)' % (m[3], m[2]); kinds[m[3]] += 1
        m = re.search(r'props: (\S+) measured: (.*?), (\d+) wall.*\((\S+) ms\)', l)
        if m: out[m[1]] = out.get(m[1], '') + '; %s, %s lines' % (m[2], m[3]); kinds['measured ' + m[2]] += 1; most = max(most, float(m[4]))
        if '! ' in l and ('props' in l or 'crash' in l): bad.append(l[15:170])
    print('%d of %d' % (len(out), len(names)), dict(kinds), 'slowest %.0f ms' % most, 'problems', len(bad), flush=True); G.stop(); time.sleep(4)
miss = [n for n in names if n not in out]
open(paths.report('live_props_all.txt'), 'w', encoding='utf-8').write('\n'.join('%-60s %s' % (n, out.get(n, 'NOT LOADED')) for n in names) + '\n\n' + '\n'.join(bad))
print('not loaded: %d' % len(miss), miss[:10]); print(*bad[:20], sep='\n'); print('RESULT: %d objects, %d with a collider of their own, %d problem(s)' % (len(out), kinds['its own'], len(bad))); sys.exit(0 if not bad and not miss else 1)
