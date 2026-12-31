r"""profile_names.py [fh_profile.txt] [rows]: the result of fh_profile with function names (out/functions.tsv, and our DLL's from
its map if there is one). For every thread: the functions by own time and by time including what they call."""
import bisect, os, sys
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(paths.GAME, 'fh_profile.txt')
rows = int(sys.argv[2]) if len(sys.argv) > 2 else 25
fn = sorted((int(p[0], 16), p[2]) for p in (l.rstrip('\n').split('\t') for l in open(os.path.join(paths.OUT, 'functions.tsv'))) if len(p) > 2 and p[1].isdigit())
st = [a for a, _ in fn]
T, F, M = [], [], []
for l in open(path):
    p = l.split()
    if l[0] == '#': print(l.strip())
    elif p[0] == 'T': T.append(p[1:])
    elif p[0] == 'F': F.append((int(p[1]), int(p[2]), int(p[3], 16), int(p[4]), int(p[5])))
    elif p[0] == 'M': M.append((int(p[1], 16), int(p[2], 16), p[3]))
def name(m, a):
    if m == 1:
        i = bisect.bisect(st, a) - 1
        return '%x %s' % (a, fn[i][1] if i >= 0 and fn[i][0] == a else '?')
    if m == 2: return 'OURS version.dll+%x' % a
    return next((n for b, s, n in M if b <= a <= b + s), 'other %x' % a)
for t in T:
    k, n = int(t[0]), max(1, int(t[3]))
    print('\n== thread %s%s: %s %% of a core, %s samples, our code on the stack in %.2f %%' % (t[1], ' (main)' if len(t) > 5 else '', t[2], t[3], 100.0 * int(t[4]) / n))
    agg = {}
    for (kk, m, a, s, i) in F:
        if kk == k: x = agg.setdefault(name(m, a), [0, 0]); x[0] += s; x[1] = max(x[1], i) if m != 3 else x[1] + i
    print('  own time:'); [print('    %5.1f %%  %s' % (100.0 * v[0] / n, q)) for q, v in sorted(agg.items(), key=lambda z: -z[1][0])[:rows]]
    print('  with calls:'); [print('    %5.1f %%  %s' % (100.0 * v[1] / n, q)) for q, v in sorted(agg.items(), key=lambda z: -z[1][1])[:rows * 2] if v[1] < n]
