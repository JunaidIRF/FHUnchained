r"""q.py: quick questions to the For Honor (build 70737) knowledge base in paths.OUT (see README.md here: you make it yourself, from your own copy of the game). Addresses are rvas (hex, the
game's address minus 0x140000000), or a function name.

  python q.py fn <rva|name>             the decompiled function (with its header line)
  python q.py grep <regex> [max]        decompile lines matching, with the function they are in
  python q.py fgrep <regex> [max]       functions whose decompile matches (one line per function)
  python q.py callers <rva|name>        who calls it (calls.tsv)
  python q.py callees <rva|name>        what it calls
  python q.py class <Class>             the class's vtable(s) and methods (vtables.tsv; registry classes)
  python q.py vt <vtable rva>           the methods of one vtable
  python q.py str <regex>               strings matching, with the functions that use them
  python q.py global <rva>              functions that reference a global (datarefs.tsv)
  python q.py named <regex>             statically named globals (flow messages: object rva, name)
  python q.py info <rva|name>           functions.tsv line (size, callers, callees)
  python q.py layout <Class> [offset]  the class's fields with its parents' (type registry, names resolved by
                                        fieldnames.py; ~ = guessed); with an offset: the field at that offset
  python q.py obj <regex> [max]         objects of the data archives by name / class / id (objects_all.tsv:
                                        archive, file id, class, object id, name)

Files: decomp\*.c (ExportDecomp.java), functions/calls/strings/datarefs.tsv (ExportIndex.java), vtables.tsv
(vtables.py), named_globals.tsv (named_globals.py), known_names.tsv (known_names.py).
"""
import bisect, glob, os, re, sys

sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
OUT = paths.OUT
def tsv(name):
    p = os.path.join(OUT, name)
    if not os.path.exists(p): sys.exit('missing ' + p + ' (run the export first)')
    with open(p, encoding='utf-8', errors='replace') as f:
        for ln in f:
            if not ln.startswith('#'): yield ln.rstrip('\n').split('\t')

_funcs = None
def funcs():
    global _funcs
    if _funcs is None:
        _funcs = {}
        for p in tsv('functions.tsv'): _funcs[int(p[0], 16)] = p
    return _funcs
def resolve(x):
    x = x.lower().replace('0x', '')
    if x.startswith('fun_14'): x = x[4:]
    try:
        v = int(x, 16)
        return v - 0x140000000 if v >= 0x140000000 else v
    except ValueError:
        for r, p in funcs().items():
            if p[2].lower() == x.lower(): return r
        sys.exit('no function ' + x)
def fname(r):
    p = funcs().get(r) if os.path.exists(os.path.join(OUT, 'functions.tsv')) else None
    return p[2] if p else 'FUN_%x' % (r + 0x140000000)

_starts = None
def decomp_dir():
    """re\\out_typed\\decomp (class types: this->Field) once its export finished, else re\\out\\decomp; FHU_DECOMP=plain
    forces the old one"""
    typed = os.path.join(OUT, '..', 'out_typed')
    prog = os.path.join(typed, 'decomp_progress.txt')
    if os.environ.get('FHU_DECOMP') != 'plain' and os.path.exists(prog):
        last = open(prog, encoding='utf-8', errors='replace').read().strip().splitlines()[-1:]
        m = re.match(r'batch (\d+)/(\d+)', last[0]) if last else None
        if m and m.group(1) == m.group(2): return os.path.join(typed, 'decomp')
    return os.path.join(OUT, 'decomp')
def decomp_files():
    global _starts
    fs = sorted(glob.glob(os.path.join(decomp_dir(), '*.c')))
    if not fs: sys.exit('no decompile yet (re\\out\\decomp)')
    _starts = [int(os.path.basename(f)[:-2], 16) for f in fs]
    return fs
def each_function(fs):
    for f in fs:
        cur, buf = None, []
        with open(f, encoding='utf-8', errors='replace') as h:
            for ln in h:
                if ln.startswith('//== '):
                    if cur: yield cur, buf
                    cur, buf = ln[5:].strip(), [ln]
                else: buf.append(ln)
        if cur: yield cur, buf

def main(a):
    if len(a) < 2: print(__doc__); return
    cmd, arg = a[0], a[1]
    mx = int(a[2]) if len(a) > 2 and a[2].isdigit() and cmd != 'layout' else 200
    if cmd == 'fn':
        r = resolve(arg); fs = decomp_files()
        i = bisect.bisect_right(_starts, r) - 1
        for head, buf in each_function([fs[max(i, 0)]]):
            if int(head.split()[0], 16) == r: print(''.join(buf)); return
        print('not in the dump (thunk?)')
    elif cmd in ('grep', 'fgrep'):
        rx = re.compile(arg); n = 0
        for head, buf in each_function(decomp_files()):
            hits = [l.rstrip() for l in buf[1:] if rx.search(l)]
            if not hits: continue
            if cmd == 'fgrep': print(head); n += 1
            else:
                for l in hits:
                    print('%s | %s' % (head.split()[0] + ' ' + head.split()[1], l.strip()[:220])); n += 1
                    if n >= mx: break
            if n >= mx: print('... (max %d)' % mx); break
    elif cmd in ('callers', 'callees'):
        r = resolve(arg)
        for p in tsv('calls.tsv'):
            a0, b0 = int(p[0], 16), int(p[1], 16)
            if cmd == 'callers' and b0 == r: print('%x  %s' % (a0, fname(a0)))
            if cmd == 'callees' and a0 == r: print('%x  %s' % (b0, fname(b0)))
    elif cmd in ('class', 'vt'):
        for p in tsv('vtables.tsv'):
            if (cmd == 'class' and p[1].lower() == arg.lower()) or (cmd == 'vt' and p[0] == arg.lower().replace('0x', '')):
                print('vtable %s  %s (parent %s), %s slots' % (p[0], p[1], p[2], p[3]))
                for i, m in enumerate(p[4].split()): print('  [%2d] %s  %s' % (i, m, fname(int(m, 16))))
    elif cmd == 'str':
        rx = re.compile(arg, re.I)
        for p in tsv('strings.tsv'):
            if len(p) > 2 and rx.search(p[2]):
                print('%s  "%s"' % (p[0], p[2][:120]))
                for u in p[1].split()[:20]: print('      used by %s  %s' % (u, fname(int(u, 16))))
    elif cmd == 'global':
        r = resolve(arg)
        for p in tsv('datarefs.tsv'):
            if '%x' % r in p[1].split(): print('%s  %s' % (p[0], fname(int(p[0], 16))))
    elif cmd == 'named':
        rx = re.compile(arg, re.I)
        for p in tsv('named_globals.tsv'):
            if rx.search(p[2]): print('%s  %s' % (p[1], p[2]))
    elif cmd == 'info':
        r = resolve(arg); p = funcs().get(r)
        print('\t'.join(p) if p else 'unknown')
    elif cmd == 'layout':
        layout(arg, int(a[2], 16) if len(a) > 2 else None)
    elif cmd == 'obj':
        rx = re.compile(arg, re.I); n = 0
        for p in tsv('objects_all.tsv'):
            if len(p) >= 5 and (rx.search(p[4]) or rx.search(p[2]) or rx.fullmatch(p[3].lstrip('0'))):
                print('%-20s %s  %-40s %s  %s' % (p[0], p[1], p[2], p[3].lstrip('0') or '0', p[4])); n += 1
                if n >= mx: print('... (more: add a max)'); break
    else: print(__doc__)

def layout(cls, off=None):
    """the class's fields with its parents' (type registry; names from fieldnames.py, "~" = guessed from words)"""
    reg = os.path.join(OUT, 'registry_named.txt')
    if not os.path.exists(reg): reg = os.path.join(paths.DUMPS, 'registry_70737.txt')
    blocks, cur = {}, None
    for ln in open(reg, encoding='utf-8', errors='replace'):
        if ln.startswith('== '):
            p = ln.split()
            cur = {'parent': p[4] if len(p) > 4 else '', 'size': p[6] if len(p) > 6 else '?', 'fields': []}
            blocks.setdefault(p[1], []).append(cur)
        elif ln.startswith('   +0x') and cur is not None:
            cur['fields'].append(ln.rstrip('\n'))
    # a name can have several records (Actor: a broken one with size 0xd21a76a0, then the real one): keep the one
    # with the most fields, then the one with a parent
    blocks = {n: max(v, key=lambda b: (len(b['fields']), b['parent'] not in ('', '0x0'))) for n, v in blocks.items()}
    k = next((n for n in blocks if n.lower() == cls.lower()), None)
    if not k: print('no class', cls); return
    chain, c = [], k
    while c in blocks and c not in chain: chain.append(c); c = blocks[c]['parent']
    rows = []
    for c in reversed(chain):
        for f in blocks[c]['fields']:
            o = int(f.split()[0][1:], 16)
            rows.append((o, c, f.strip()))
    rows.sort(key=lambda r: r[0])
    print('%s (size %s): %s' % (k, blocks[k]['size'], ' <- '.join(chain[1:]) or 'no parent'))
    for i, (o, c, f) in enumerate(rows):
        if off is not None:
            nxt = rows[i + 1][0] if i + 1 < len(rows) else o + 8
            if not (o <= off < max(nxt, o + 1)): continue
        print('  %-70s [%s]' % (f, c))

if __name__ == '__main__': main(sys.argv[1:])
