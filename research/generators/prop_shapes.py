"""makes out\\prop_shapes.tsv for prop_table.py: what the objects placed in the maps are made of: file, id, name, the kinds of parts in the entity's data (RigidBodyComponent = it has a solid shape of its own, Visual = it can
 be seen ..), with commas.
Reads the files of the map sections (their first object is a World... one or an entity, and more than one entity is in them), 20 minutes."""
import os, re, struct, sys, zlib
from collections import defaultdict
from concurrent.futures import ProcessPoolExecutor
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'game_files')); import forge
PARTS = ('Visual RigidBodyComponent SkeletonComponent BreakableComponent GameplaySimulationLadderComponent GameplaySimulationZoneComponent GameplaySimulationKeyframedPhysicsComponent InteractiveObject InteractiveObjectComponent '
         'FXComponent SoundComponent SoundBankEntityComponent TriggerComponent AnimComponent ActionComponent DynMeshComponent GameplayComponent PhysicComponent ParticleSystem LightComponent EnvironmentDecalComponent').split()
CRC = {struct.pack('<I', zlib.crc32(p.encode())): p for p in PARTS}; ANY = re.compile(b'|'.join(re.escape(c) for c in CRC), re.S)

def scan(job):
    arc, files = job; fg = forge.Forge(os.path.join(forge.GAME, arc + '.forge')); out = []
    for e in fg.entries:
        want = files.get('%016x' % e[1])
        if not want: continue
        d = fg.read(e); at = []
        for i, cls, name in want:                       # every object of the file, in order
            p = struct.pack('<Q', i); q = d.find(p)
            while q >= 0 and d[q + 8:q + 9] not in (b'\x26', b'\x27'): q = d.find(p, q + 1)
            if q >= 0: at.append((q, i, cls, name))
        at.sort()
        for k, (q, i, cls, name) in enumerate(at):
            if cls == 'Entity' and name:
                end = at[k + 1][0] if k + 1 < len(at) else len(d)
                out.append(('%016x' % e[1], i, name, ','.join(sorted({CRC[m] for m in ANY.findall(d, q, end)}))))
    return out

if __name__ == '__main__':
    F, heads, first, prev = defaultdict(lambda: defaultdict(list)), defaultdict(set), {}, None
    for l in open(os.path.join(paths.OUT, 'objects_all.tsv'), encoding='utf-8', errors='replace'):
        f = l.rstrip('\n').split('\t')
        if len(f) < 4: continue
        k = (f[0], f[1])
        if k != prev: prev = k; first[k] = (int(f[3], 16), f[2]); heads[int(f[3], 16)].add(f[1])
        F[f[0]][f[1]].append((int(f[3], 16), f[2], f[4].strip() if len(f) > 4 else ''))
    jobs = []
    for a, fs in F.items():
        ok = {f: o for f, o in fs.items() if (first[a, f][1].startswith('World') or (first[a, f][1].startswith('Entity') and sum(x[1] == 'Entity' for x in o) > 1)) and len(heads[first[a, f][0]]) == 1}
        ks = sorted(ok); n = 60
        jobs += [(a, {x: ok[x] for x in ks[i:i + n]}) for i in range(0, len(ks), n)]
    print(len(jobs), 'jobs', flush=True); got = 0
    with ProcessPoolExecutor(max(1, os.cpu_count() // 2)) as ex, open(os.path.join(paths.OUT, 'prop_shapes.tsv'), 'w', encoding='utf-8') as o:
        for r in ex.map(scan, jobs):
            for x in r: o.write('%s\t%x\t%s\t%s\n' % x); got += 1
    print(got, 'placed objects')
