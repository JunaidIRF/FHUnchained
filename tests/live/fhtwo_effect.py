r"""fhtwo_effect.py [effect ...]: what a hit leaves (src/moves/moveeffect.c) on a LAN: every hero's strikes get the effect, A hits B, who stands still, and B's health is
read for 7 s on both PCs: with bleed and fire it goes on falling after the hit. No step may differ."""
import json, os, re, sys, time
import fhtwo as T, fhtwo_modes as M
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
A, B = T.A, T.B; D = json.load(open(os.path.join(paths.DATA, 'movedb.json'), encoding='utf-8')); DB = D['moves']
ABS = sorted({DB[i]['a'] for h in D['heroes'] for i in h['own'] if i in DB and DB[i].get('a') and re.search(r'^Attack_(LH|RH|TH)_Strike$|Heavy.*Strike$|^Attack_(LL|RL|TL)_Strike$', DB[i]['n'])})
def hp(g): return next((float(m[1]) for m in (re.search(r'^.*Second .*HP (\d+)/', l) for l in M.lines(g)) if m), None)
if __name__ == '__main__':
    bad = 0; T.start(); f = os.path.join(A.GAME, 'FHUnchained', 'movesets', 'zz_lan_test.txt'); res = {}
    try:
        for e in [int(x) for x in sys.argv[1:]] or [0, 5, 1]:
            open(f, 'w').write('\n'.join('ability %s effect %d' % (a, e) for a in ABS) + '\n'); pa = A.log_size(); print('effect', e, A.cmd('fh_move reload')[-1][:90], flush=True); time.sleep(3)
            M.match('Duel', 'fh_mods clear'); A.cmd('fh_timer 900'); print('  ', A.cmd('fh_move effects')[-3:]); falls = []
            for k in range(4):
                A.cmd('fh_set_health') if 0 else None; A.cmd('fh_teleport me to Second'); A.send('fh_pad 0 0 0 900 255 0 %d 0' % (-100, 100)[k % 2]); time.sleep(.8); h0 = hp(A)
                A.send('fh_pad 0 0 0 350 255 255 %d 0' % (-100, 100)[k % 2]); s = []
                for _ in range(9): time.sleep(.8); s.append((hp(A), hp(B)))
                print('   %s -> %s' % (h0, s), flush=True); M.ok('effect %d, %d' % (e, k))
                v = [x for x, _ in s if x is not None]; hit = next((i for i, x in enumerate(v) if h0 and x < h0), None)
                if hit is not None and v[-1] > 0: falls.append(v[hit] - min(v[hit:]))
                if not v or min(v) <= 30: break
            res[e] = falls; print('   went on falling by', falls); M.same('health', hp(A), hp(B)); print('\n'.join('      ' + l[:170] for l in A.log_since(pa) if 'effects of' in l or '! moves' in l or 'used from' in l)[:900])
    finally:
        if os.path.exists(f): os.remove(f)
        print('differences:', T.differences()[-5:] or 'none', 'notes:', M.bad)
    for e, v in res.items():
        ok = bool(v) and (max(v) > 1) == (e != 0); print('PASS' if ok else 'FAIL', 'effect', e, v); bad += not ok
    sys.exit(bool(bad or M.bad))
