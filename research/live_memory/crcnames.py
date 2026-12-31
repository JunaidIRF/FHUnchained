r"""crcnames.py: the engine names its classes, fields and enums by the crc32 of the name. names() = {crc32: name} for every word in
the game's exe. Made on first use and kept in paths.DUMPS\crcnames.json; a running game's registry (regdump.py) adds more names."""
import json, os, re, sys, zlib
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools'))
import paths
FILE = os.path.join(paths.DUMPS, 'crcnames.json')
def names():
    if os.path.exists(FILE): return {int(k): v for k, v in json.load(open(FILE, encoding='utf-8')).items()}
    r = {}
    for s in re.findall(rb'[A-Za-z_][A-Za-z0-9_:]{1,127}', open(paths.EXE, 'rb').read()): r.setdefault(zlib.crc32(s), s.decode())
    os.makedirs(paths.DUMPS, exist_ok=True)
    json.dump(r, open(FILE, 'w', encoding='utf-8'))
    return r
if __name__ == '__main__': print(len(names()), 'names in', FILE)
