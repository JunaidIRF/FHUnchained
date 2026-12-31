"""asset_groups_scan.py <out.tsv> [id hex ...]: every WelderGroup object in the asset archives (gameassetpc_*,
without the *_sound and *_high ones), with the forge entry (file) that holds it. Resumable: archives already in
out.tsv are skipped. Also prints every entry that contains one of the given ids (8 bytes) anywhere.
Output lines: archive, entry id, group id, group name.
Purpose (findings/anim_without_hero.md): find the file to load (fh_loadset) for a hero's animation groups."""
import sys, os, glob, struct, zlib, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import forge

out = sys.argv[1]
watch = [struct.pack('<Q', int(x, 16)) for x in sys.argv[2:]]
GCLS = struct.pack('<I', zlib.crc32(b'WelderGroup'))
done = set()
if os.path.exists(out):
    for ln in open(out, encoding='utf-8'):
        if ln.startswith('# done '): done.add(ln.split()[2])
f = open(out, 'a', encoding='utf-8')
t0 = time.time()
arcs = [p for p in sorted(glob.glob(os.path.join(forge.GAME, 'gameassetpc_*.forge')))
        if not p.endswith(('_sound.forge', '_high.forge'))]
print('%d archives to scan, %d done before' % (len(arcs), len(done)), flush=True)
for ai, p in enumerate(arcs):
    a = os.path.basename(p)[:-6]
    if a in done: continue
    try: fg = forge.Forge(p)
    except Exception as e:
        print('skip', a, e, flush=True); continue
    ng = 0
    for e in fg.entries:
        try: d = fg.read(e)
        except Exception: continue
        for w in watch:
            if w in d: print('WATCH %s entry %x size %d has %s' % (a, e[1], len(d), w[::-1].hex().lstrip('0')), flush=True)
        i = d.find(GCLS)
        while i >= 0:
            nm = None; gid = 0
            if i >= 9 and d[i - 1] in (0x26, 0x27) and i + 5 < len(d):
                ln = d[i + 4]; s = d[i + 5:i + 5 + ln]
                if 0 < ln < 200 and all(32 <= x < 127 for x in s): gid = struct.unpack_from('<Q', d, i - 9)[0]; nm = s
            if nm is None and i >= 8 and i + 17 < len(d):
                ln = struct.unpack_from('<I', d, i + 13)[0]
                if 0 < ln < 200:
                    s = d[i + 17:i + 17 + ln]
                    if all(32 <= x < 127 for x in s): gid = struct.unpack_from('<Q', d, i - 8)[0]; nm = s
            if nm is not None and gid:
                f.write('%s\t%x\t%x\t%s\n' % (a, e[1], gid, nm.decode())); ng += 1
            i = d.find(GCLS, i + 1)
    f.write('# done %s %d\n' % (a, ng)); f.flush()
    print('[%d/%d] %s: %d groups, %.0f s' % (ai + 1, len(arcs), a, ng, time.time() - t0), flush=True)
print('finished in %.0f s' % (time.time() - t0), flush=True)
