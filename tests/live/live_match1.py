r"""live_match1.py <dst move> <src move>: in-match checks (a match must be running, e.g. Hero Tactics started with
fh_flow HeroTactics + !charsel). Report: build\reports\live_match1.txt.
  1. animation copy: install (dst +0x318 = src's handle, src count + copies), restore (exact), counts back
  2. mod API v2 through movetweak on the dst move: get / default / set / get / reset
"""
import os, sys, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G, fhmem

REPORT = paths.report('live_match1.txt')
dst, src = int(sys.argv[1], 16), int(sys.argv[2], 16)
lines = []
def say(*a):
    s = ' '.join(str(x) for x in a); print(s, flush=True); lines.append(s)
def save(): open(REPORT, 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
def run(c, t=15):
    try: out = G.cmd(c, t)
    except Exception as e: out = ['(no answer: %s)' % e]
    say('> ' + c); [say('    ' + l) for l in out]
    return out

m = fhmem.Game()
nodes = m.move_nodes([dst, src])
dn, sn = nodes.get(dst, []), nodes.get(src, [])
def state():
    dh = [m.q(n + 0x318) for n in dn]
    sh = m.q(sn[0] + 0x318) if sn else 0
    return dh, sh, m.i(sh + 8) if sh else None, {h: (m.i(h + 8), hex(m.d(h + 0xC) or 0)) for h in set(dh)}
say('live match 1', time.strftime('%Y-%m-%d %H:%M'), 'dst %x (%d copies) src %x (%d copies)' % (dst, len(dn), src, len(sn)))
b = state()
say('before: dst handles', [hex(x) for x in b[0]], 'src handle %x count %s obj %x' % (b[1], b[2], m.q(b[1])), 'dst handle counts', b[3])

pos = G.log_size()
run('fh_move anim %x %x' % (dst, src))
try: say('log:', G.wait_log(r'animation cop\(ies\) wanted', 10, since=pos))
except Exception as e: say('log: none (%s)' % e)
time.sleep(1)
a = state()
ok1 = all(h == b[1] for h in a[0]) and a[2] == b[2] + len(dn)
say('installed: dst handles', [hex(x) for x in a[0]], 'src count %s (want %s)' % (a[2], b[2] + len(dn)), '->', 'OK' if ok1 else 'FAIL')
run('fh_move')

pos = G.log_size()
run('fh_move unanim %x' % dst)
try: say('log:', G.wait_log(r'animation cop\(ies\) wanted', 10, since=pos))
except Exception as e: say('log: none (%s)' % e)
time.sleep(1)
r = state()
ok2 = r[0] == b[0] and r[2] == b[2] and r[3] == b[3]
say('restored: dst handles', [hex(x) for x in r[0]], 'src count %s, dst counts %s' % (r[2], r[3]), '->', 'OK' if ok2 else 'FAIL')
save()

# --- mod API through movetweak (the dst move's hero/name from movedb)
import json
db = json.load(open(os.path.join(paths.DATA, 'movedb.json'), encoding='utf-8'))
hero = next(h['name'] for h in db['heroes'] if '%x' % dst in h['own'])
name = db['moves']['%x' % dst]['n']
run('fh_movetweak %s %s get damage' % (hero, name))
run('fh_movetweak %s %s damage 99' % (hero, name)); time.sleep(1.5)
run('fh_movetweak %s %s get damage' % (hero, name))
run('fh_movetweak %s %s speed 150' % (hero, name)); time.sleep(1.5)
run('fh_movetweak %s %s get speed' % (hero, name))
run('fh_movetweak %s %s get length' % (hero, name))
run('fh_movetweak %s %s reset' % (hero, name)); time.sleep(1.5)
run('fh_movetweak %s %s get damage' % (hero, name))
run('fh_movetweak %s %s get length' % (hero, name))
say('RESULT animation copy install', 'OK' if ok1 else 'FAIL', 'restore', 'OK' if ok2 else 'FAIL')
save()
