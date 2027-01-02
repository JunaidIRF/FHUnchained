r"""fhtwo_moves.py [part ...]: two games on this PC (fhtwo.py), a duel over the LAN with changed moves; both walk, fight and dodge at random, no step may
differ. The host's changes count, whatever hero the two play: every hero gets them.
  copies     the heavies are private copies of other heroes' attacks (own follow-ups, reactions, values, voices); buttons in dodges and standing
  late       as copies, and the second PC has the other heroes' moves 90 s later (fh_move slow): they begin in the same step on both, in the middle of the fight
  movesets   every hero fights with another hero's whole moveset, one move of it is another one only for them
  npc        every hero fights with the moveset of Breach's commander, guardian or captain, with two of the story's Apollyon's attacks as heavies"""
import json, random, re, sys, time
import fhtwo as T, fhtwo_modes as M
import os; sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
A, B = T.A, T.B
D = json.load(open(os.path.join(paths.DATA, 'movedb.json'), encoding='utf-8')); DB = D['moves']; HS = D['heroes']
def find(h, rx, group=None): return [i for i in h['own'] if i in DB and re.search(rx, DB[i]['n']) and (not group or DB[i]['g'].lower() == group)]
def cid(i, t='c'): return '%s%015x' % (t, int(i, 16))
def changes(part):
    R = random.Random(11); L = []
    if part == 'npc':
        N = [h for h in HS if h.get('npc') and not h.get('part')]; apo = [i for i in find(next(h for h in HS if h['name'].startswith('Apollyon')), r'(Strike|Attack)$') if DB[i].get('a')]
        for k, h in enumerate(h for h in HS if not h.get('npc')):
            L += ['moveset %s %s' % (h['rootset'], N[k % 3]['rootset'])]
            for n, d in enumerate(find(N[k % 3], r'^Attack_(RH|TH)_(Strike|Charge)$')[:2]): L += ['copy %s %s' % (cid(d), apo[(k + n) % len(apo)]), 'replace %s %s for %s' % (d, cid(d), h['rootset'])]
        return list(dict.fromkeys(l for l in L if not (l.startswith('copy') and any(x.startswith(l[:21]) and x != l for x in L[:L.index(l)]))))
    for k, h in enumerate(HS):
        o = HS[(k * 7 + 5) % len(HS)]; o = HS[(k * 7 + 6) % len(HS)] if o is h else o
        if h.get('npc') or (o.get('part') and part == 'movesets'): continue
        if part in ('copies', 'late'):
            for n, d in enumerate(find(h, r'^Attack_(RH|TH)_(Strike|Charge)$')[:2]):
                src = R.choice([i for i in find(o, r'Strike$') if DB[i].get('a')]); c = cid(d)
                L += ['copy %s %s%s%s' % (c, src, ' chain ' + d if k % 2 else '', ' react' if k % 3 else ''), 'replace %s %s' % (d, c)]
                if not n: L += ['set ability %s damage 9' % cid(d, 'a'), 'set move %s speed %d' % (c, R.choice((80, 130)))]
                elif k % 4 == 0: L += ['voice %s other' % c]
            if k < 30: L += ['add %s c0000003f0000001 %s' % (i, b) for i in find(h, '', 'idles_combat')[:1] for b in ('guardbreak', 'feint')] + ['add %s c0000003f0000002 light 6 20' % i for i in find(h, '', 'dodge_duel')[:4]]
        else:
            L += ['moveset %s %s' % (h['rootset'], o['rootset'])]
            t = find(o, r'^Attack_TH_(Strike|Charge)$')[:1]
            if t: L += ['copy %s %s' % (cid(t[0]), R.choice([i for i in find(h, r'Strike$') if DB[i].get('a')])), 'replace %s %s for %s' % (t[0], cid(t[0]), h['rootset'])]
    if part in ('copies', 'late'):
        L += ['copy c0000003f0000001 ' + find(next(h for h in HS if h['name'] == 'Shinobi'), '^Attacks_Kick_Dodge_Right_Strike$')[0], 'copy c0000003f0000002 ' + find(next(h for h in HS if h['name'] == 'Kensei'), '^Attack_TH_Strike$')[0]]
    return L
def said(g, pos, rx): return [l for l in g.log_since(pos) if re.search(rx, l)]
def seen(g, pos): return len(said(g, pos, r'\(c[0-9a-f]{15}\)|move now c'))
if __name__ == '__main__':
    random.seed(3); bad = 0
    T.start()
    f = os.path.join(A.GAME, 'FHUnchained', 'movesets', 'zz_lan_test.txt')      # (a file: hundreds of commands would take minutes). Taken away again at the end
    try:
        for part in sys.argv[1:] or ['copies', 'movesets']:
            print(part, flush=True); L = changes(part)
            open(f, 'w').write('\n'.join(l[4:] if l.startswith('set ') else l for l in L) + '\n')
            pa, pb = A.log_size(), B.log_size()
            print('  ', A.cmd('fh_move reload')[-1][:150], len(L), 'lines'); B.cmd('fh_move slow %d' % (90000 if part == 'late' else 0)); time.sleep(4)
            try:
                M.match('Duel', 'fh_mods clear'); A.cmd('fh_timer 900')
                for g in (A, B): g.cmd('fh_movelog all') if 0 else None
                M.play(part, 34)
                for c in ('fh_fighters',): print('  ', A.cmd(c)[:3]); print('  ', B.cmd(c)[:3])
                M.same('fighters', M.heads(A), M.heads(B))
                if part == 'late' and not said(A, pa, 'used from'): print('FAIL: nothing began in the middle of the fight'); bad += 1
            except Exception as e: print('FAIL', part, e); bad += 1
            for g, p in ((A, pa), (B, pb)):
                l = said(g, p, r'used from|came late|not as they were|not the same moves|private cop|whole moveset|from the host|^.{0,20}! (?!sound)'); print('   %s:' % 'AB'[g is B]); [print('      ', x[:170]) for x in l[-9:]]
    finally:
        if os.path.exists(f): os.remove(f)
        if A.pid(): A.cmd('fh_move reload')
        print('differences:', T.differences()[-5:] or 'none'); print('notes:', M.bad)
    sys.exit(bool(bad or M.bad))
