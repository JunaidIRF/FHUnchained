"""live_props_seen.py <from> <to> [names file]: puts every object of the list (src/features/prop_table.h; by its place in it, or the lines of a file) into the running match, eight at a time high above the map, and notes for each
if it comes, how big it is and if it can be seen. A crash says at which eight it was. Result: build\\reports\\live_props_seen_<from>.tsv (name, came, size, thousandths of the picture). About 3 s for each. A match has to be on."""
import os, re, sys, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fhlive as G
from PIL import Image, ImageChops
a, b = int(sys.argv[1]), int(sys.argv[2])
names = [l.strip() for l in open(sys.argv[3])] if len(sys.argv) > 3 else re.findall(r'\{ "(\w+)"', open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'src', 'features', 'prop_table.h'), encoding='utf-8').read())
names = names[a:b]; TMP = paths.report('live_props_seen_%d.bmp' % a)
def cmd(c, t=10):
    for _ in range(4):
        try: return G.cmd(c, t)
        except TimeoutError: pass
    return []
def shot():
    if os.path.exists(TMP): os.remove(TMP)
    G.send('fh_shot ' + TMP.replace('\\', '/')); end = time.time() + 4
    while time.time() < end:
        try: return Image.open(TMP).convert('L').resize((192, 108), Image.BOX).copy()
        except (OSError, SyntaxError): time.sleep(.04)
cmd('fh_keepround -1'); at = [float(v) for v in re.search(r' at (\S+) (\S+) (\S+)', [l for l in cmd('fh_fighters') if ' team 1 ' in l][0]).groups()]; Z = at[2] + 150
cmd('fh_prop remove all'); out = open(paths.report('live_props_seen_%d.tsv' % a), 'w'); came = seen = 0; t0 = time.time()
for k in range(0, len(names), 8):
    part = names[k:k + 8]; pos = G.log_size()
    for i, n in enumerate(part): G.send('fh_prop add %s %.1f %.1f %.1f 0 1 0' % (n, at[0] + i * 300, at[1], Z))
    end = time.time() + 45; state = {}
    while time.time() < end and len(state) < len(part):
        for l in G.log_since(pos):
            m = re.search(r'props: (\d+) (\w+) at', l); f = re.search(r'props: (?:no copy of )?(\w+?)(?: could not be loaded)?$', l)
            if m: state[m[2]] = int(m[1])
            elif '! props' in l and f: state[f[1]] = 0
        if not G.pid(): print('CRASH with', part, flush=True); out.flush(); sys.exit(1)
        time.sleep(.2)
    time.sleep(.4); size = {}; A = {}; views = {}
    for i, n in enumerate(part):
        if not state.get(n): continue
        l = cmd('fh_prop size %d' % state[n]); m = re.search(r'(\S+) x (\S+) x (\S+) m', ' '.join(l)); size[n] = m[0] if m else '-'
        s = max([float(x) for x in m.groups()] if m else [2]); d = max(2.5, s * 1.3); views[n] = (at[0] + i * 300, at[1] - d, Z + d * .3, 0, -10)
        G.send('fh_camera %.1f %.1f %.1f %.0f %.0f' % views[n]); time.sleep(.3); A[n] = shot()
    cmd('fh_prop remove all'); time.sleep(.3)
    for n in part:
        s = -1
        if n in A and A[n]:
            G.send('fh_camera %.1f %.1f %.1f %.0f %.0f' % views[n]); time.sleep(.25); B = shot()
            if B: s = 1000 * ImageChops.difference(A[n], B).point(lambda v: 255 if v > 12 else 0).histogram()[255] / (192 * 108)
        came += bool(state.get(n)); seen += s > 1; out.write('%s\t%d\t%s\t%.1f\n' % (n, bool(state.get(n)), size.get(n, '-'), s))
    out.flush()
    if k % 80 == 0: print(k, 'of', len(names), 'came', came, 'seen', seen, '%d s' % (time.time() - t0), flush=True)
cmd('fh_camera 0'); print('DONE', len(names), 'came', came, 'seen', seen, '%d s' % (time.time() - t0))
