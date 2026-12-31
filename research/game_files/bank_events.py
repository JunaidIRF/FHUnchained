"""bank_events.py: which sound event is in which bank of the game: reads the Wwise banks (BKHD + HIRC) in *_sound.forge and writes out\\bank_events.tsv (event, bank).
What a bank belongs to: entry 0x6d of gamedatapc_01.forge (research/findings/big_lobby_audio.md)."""
import collections, glob, mmap, os, struct, sys
from concurrent.futures import ProcessPoolExecutor
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
def scan(f):
    out = set()
    with open(f, 'rb') as h:
        m = mmap.mmap(h.fileno(), 0, access=mmap.ACCESS_READ)
        i = m.find(b'BKHD')
        while i >= 0:
            bank, p = struct.unpack_from('<I', m, i + 12)[0], i
            for _ in range(12):                                     # the bank's parts: name, size
                if p + 8 > len(m): break
                tag, size = m[p:p + 4], struct.unpack_from('<I', m, p + 4)[0]
                if not tag.isalpha() or size > 80_000_000: break
                if tag == b'HIRC' and size >= 4 and p + 12 <= len(m):
                    q, n = p + 12, struct.unpack_from('<I', m, p + 8)[0]
                    for _ in range(min(n, 200000)):
                        if q + 9 > len(m): break
                        kind, sz, oid = struct.unpack_from('<BII', m, q)
                        if kind == 4: out.add((oid, bank))
                        q += 5 + sz
                p += 8 + size
            i = m.find(b'BKHD', i + 4)
    return out
if __name__ == '__main__':
    all_ = set()
    with ProcessPoolExecutor(5) as p:
        for o in p.map(scan, sorted(glob.glob(os.path.join(paths.GAME, '*sound.forge')))): all_ |= o
    with open(os.path.join(paths.OUT, 'bank_events.tsv'), 'w') as f: f.writelines('%d\t%d\n' % x for x in sorted(all_))
    print(len({e for e, b in all_}), 'events in', len({b for e, b in all_}), 'banks')
