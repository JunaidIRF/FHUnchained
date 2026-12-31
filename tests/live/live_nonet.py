r"""live_nonet.py: offline.ini [lan] nonetworkadapter in the real game, without touching this PC's network: with
[lan] test_no_adapter=1 the DLL tells the game there are no adapters (src/features/nonet.c).
  1. setting off: the game must stop at its cable error (the main menu is never reached)
  2. setting on:  main menu, then a bot match held for 60 s
offline.ini is put back afterwards. Needs the PC unlocked. Report: build/reports/live_nonet.txt"""
import ctypes, os, sys, time
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhlive as G

INI = os.path.join(G.GAME, 'FHUnchained', 'offline.ini')
keep = open(INI, 'rb').read()
lines, bad = [], 0
def say(*a): s = ' '.join(str(x) for x in a); print(s, flush=True); lines.append(s)
def ck(what, ok):
    global bad
    say('ok  ' if ok else 'FAIL', what); bad += not ok
def put(key, val):
    if not ctypes.windll.kernel32.WritePrivateProfileStringA(b'lan', key, val, INI.encode()): raise OSError('offline.ini')
say('no network adapter', time.strftime('%Y-%m-%d %H:%M'))
try:
    put(b'test_no_adapter', b'1')
    for on in (0, 1):
        G.stop(); time.sleep(3)
        put(b'nonetworkadapter', b'%d' % on)
        reached = True
        try: G.start(200); G.menu(240 if not on else 180)     # a normal start takes about 70 s here
        except Exception as e: reached = False; say('   ', type(e).__name__, str(e)[:120])
        ck('setting %d: main menu %s' % (on, 'reached' if on else 'not reached (the cable error)'), reached == bool(on))
        if on and reached:
            say('   ', [l[:160] for l in G.log_since(0) if '~ lan' in l])
            try:
                say('    match:', G.match(timeout=420)[:120]); time.sleep(60)
                ck('60 s in a match without an adapter', bool(G.pid()))
            except Exception as e: ck('match: %s' % str(e)[:120], False)
finally:
    G.stop(); time.sleep(2)
    open(INI, 'wb').write(keep)
say('%d failed' % bad if bad else 'nonet live: all ok')
open(paths.report('live_nonet.txt'), 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
sys.exit(bad != 0)
