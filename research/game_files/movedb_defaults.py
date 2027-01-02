"""movedb_defaults.py <scan_dir> <out defaults.json> [movescan output to check against ...]
The game's own values of every ability and move, read from the data files (marks.pkl from movedb_scan.py).
Serialized ability (AbilityDescriptor, fields in serializer order FUN_141810AA8):
  ... category u32, attack type u32, u32, u32,
  properties: conditional object, its data object <u64 id><u32 0x55F6EF95> then HealthDamage f32,
  StaminaDamage f32, BleedDamage f32, Unblockable u8, CanBeInterrupted u8, Knockback f32, KnockbackOnBlock f32,
  reaction u32, NeedToBeReachable u8, u8;  then the conditions count u32,
  ConsumeBleed u8, CanCauseChipDamage u8, an enum object <u64 id><u32 0x36EB021B> u32,
  u8 (+0xB3), CanUnbalance, UnbalanceOnlyWhenOOS, CanKill, CanBleed, CanStun, CanGenerateRevenge, u8 (+0xBA), UpdateLastAttacker
Move stamina: <u64 id><u32 0x40281697> StaminaCost i32.
Move range: the f32 right after the ability reference (8-byte ability id), = AttackRange (+0x430).
Defense phases: <u64 id><u32 0x2459006F> DecisionClipPhase (u32, u8, reference), +0x20 u8, DefenseGrid
  reference, +0x21..+0x25 u8 (+0x23 = SuperArmor). A reference = kind byte, the 8-byte id when kind is 1, 3 bytes."""
import sys, os, struct, pickle, json, re, collections
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import forge
FX = {0x1ef05bc95: 1, 0x14a61f6e5: 2, 0xcca32592: 3, 0x8147f4bb: 4, 0x4d33ce40: 5, 0x14bfece6c: 6}      # the numbers of "effect"
scan, outp = sys.argv[1], sys.argv[2]
files = pickle.load(open(os.path.join(scan, 'marks.pkl'), 'rb'))
PH_CLS = struct.pack('<I', 0x2459006F)
P_CLS = struct.pack('<I', 0x55F6EF95); E_CLS = struct.pack('<I', 0x36EB021B); S_CLS = struct.pack('<I', 0x40281697)
want = collections.defaultdict(list)            # file -> [(index in marks)]
seen = set()
ab_ids = {m[1] for size, ms in files.values() for m in ms if m[2] == 'AbilityDescriptor'}
import numpy as np
ab_arr = np.array(sorted(ab_ids), dtype=np.uint64)
for fk, (size, ms) in files.items():
    for i, m in enumerate(ms):
        if m[2] in ('AbilityDescriptor', 'ActorFightDecisionClipNode') and m[1] not in seen:
            seen.add(m[1]); want[fk].append(i)
ab, mv = {}, {}
bad = collections.Counter()
for a in sorted({fk[0] for fk in want}):
    fg = forge.Forge(os.path.join(forge.GAME, a + '.forge'))
    for e in fg.entries:
        fk = (a, e[1])
        if fk not in want: continue
        d = fg.read(e); ms = files[fk][1]
        for i in want[fk]:
            p0, oid, cn = ms[i][0], ms[i][1], ms[i][2]
            end = ms[i + 1][0] if i + 1 < len(ms) else len(d)
            span = d[p0:end]
            if cn == 'AbilityDescriptor':
                j = span.find(P_CLS)
                if j < 8 or j + 4 + 30 > len(span): bad['no properties'] += 1; continue
                v = span[j + 4:j + 4 + 30]
                dmg, sdmg, bleed = struct.unpack_from('<fff', v, 0)
                unbl, intr = v[12], v[13]
                kb, kbb = struct.unpack_from('<ff', v, 14)
                rec = {'damage': round(dmg, 4), 'stamina_damage': round(sdmg, 4), 'bleed': round(bleed, 4),
                       'unblockable': unbl, 'interruptible': intr, 'knockback': round(kb, 4), 'knockback_block': round(kbb, 4)}
                q = j + 4 + 30                                   # after the properties data
                k = span.find(E_CLS, q)
                if k > 0 and k - q <= 16:                        # count u32 + ConsumeBleed + Chip right before the enum object
                    rec['chip_damage'] = span[k - 9]
                    f = k + 4 + 4                                # enum value u32, then the flags from +0xB3
                    if f + 9 <= len(span):
                        b3, unb, oos, kill, bl, stun, rev = span[f:f + 7]
                        rec.update({'can_unbalance': unb, 'can_kill': kill, 'can_bleed': bl, 'can_stun': stun, 'revenge_gain': rev})
                    m = k + 8 + 16                               # ModifiersToApply: count u32, then a reference each; the bleeds and the fire of src/moves/moveeffect.c
                    nm = struct.unpack_from('<I', span, m)[0] if m + 4 <= len(span) else 0
                    rec['effect'] = 0
                    for c in range(min(nm, 8)):
                        r = m + 4 + 12 * c
                        if r + 9 <= len(span) and span[r] == 1: rec['effect'] = rec['effect'] or FX.get(struct.unpack_from('<Q', span, r + 1)[0], 0)
                else: bad['no flags'] += 1
                ab['%x' % oid] = rec
            else:
                rec = {}
                j = span.find(S_CLS)
                if j >= 8 and j + 8 <= len(span): rec['stamina_cost'] = struct.unpack_from('<i', span, j + 4)[0]
                else: bad['move without stamina data'] += 1
                last = -1                                         # the ability reference: last ability id in the node
                for s_ in range(8):
                    n_ = (len(span) - s_) // 8
                    if n_ <= 0: continue
                    v_ = np.frombuffer(span, dtype=np.uint64, count=n_, offset=s_)
                    hit = np.flatnonzero(np.isin(v_, ab_arr))
                    if len(hit): last = max(last, s_ + 8 * int(hit[-1]))
                if last >= 0 and last + 12 <= len(span): rec['range'] = round(struct.unpack_from('<f', span, last + 8)[0], 4)
                ph = []
                k = span.find(PH_CLS)
                def ref_size(pos):                                # reference: kind byte, 8-byte id if kind 1, 3 bytes
                    return 1 + (8 if span[pos] == 1 else 0) + 3
                while k >= 8:
                    try:
                        pos = k + 4 + 4 + 1                       # DecisionClipPhase: u32, u8, reference
                        if span[pos] == 1:                        # a phase that links a node (taunts): layout not confirmed
                            ph.append(None); k = span.find(PH_CLS, k + 1); continue
                        pos += ref_size(pos)
                        f20 = span[pos]; pos += 1                 # +0x20
                        pos += ref_size(pos)                      # DefenseGrid reference
                        ph.append((bytes([f20]) + span[pos:pos + 5]).hex() if pos + 5 <= len(span) else None)
                    except IndexError:
                        ph.append(None)
                    k = span.find(PH_CLS, k + 1)
                rec['phases'] = ph
                mv['%x' % oid] = rec
    print(a, len(ab), 'abilities', len(mv), 'moves', flush=True)
json.dump({'abilities': ab, 'moves': mv}, open(outp, 'w'), indent=0)
print('not read:', dict(bad))
# check against what the game had in memory (movescan.py output)
for chk in [a for a in sys.argv[3:] if not a.endswith('.json')]:
    ok = n = 0; mism = []
    for line in open(chk, encoding='utf-8', errors='replace'):
        m = re.search(r'n18 (0x[0-9a-f]+)', line); a = re.search(r'abil_id (0x[0-9a-f]+)', line)
        s = re.search(r'stamina@0x8 8:(-?\d+)/', line)
        if m and s:
            key = '%x' % int(m.group(1), 16)
            if key in mv:
                n += 1; ok += mv[key]['stamina_cost'] == int(s.group(1))
                if mv[key]['stamina_cost'] != int(s.group(1)) and len(mism) < 5: mism.append(('stamina', key, mv[key]['stamina_cost'], s.group(1)))
        pr = re.search(r'props@0x8 8:-?\d+/(-?[\d.]+) c:-?\d+/(-?[\d.]+) 10:-?\d+/(-?[\d.]+) .* bytes ([0-9a-f]{8})', line)
        fl = re.search(r'flags b0-bf ([0-9a-f]{32})', line)
        if a and pr:
            key = '%x' % int(a.group(1), 16)
            if key in ab:
                r = ab[key]; fb = bytes.fromhex(fl.group(1)) if fl else None; pb = bytes.fromhex(pr.group(4))
                exp = [round(float(pr.group(1)), 2), round(float(pr.group(2)), 2), round(float(pr.group(3)), 2), pb[0], pb[1]]
                got = [round(r['damage'], 2), round(r['stamina_damage'], 2), round(r['bleed'], 2), r['unblockable'], r['interruptible']]
                if fb and 'can_kill' in r:
                    exp += [fb[0xb2 - 0xb0], fb[0xb4 - 0xb0], fb[0xb6 - 0xb0], fb[0xb7 - 0xb0], fb[0xb8 - 0xb0], fb[0xb9 - 0xb0]]
                    got += [r['chip_damage'], r['can_unbalance'], r['can_kill'], r['can_bleed'], r['can_stun'], r['revenge_gain']]
                n += 1; ok += exp == got
                if exp != got and len(mism) < 8: mism.append(('ability', key, got, exp))
    print(f'check {os.path.basename(chk)}: {ok}/{n} match', mism)
for chk in [a for a in sys.argv[3:] if a.endswith('.json')]:
    live = json.load(open(chk)); r_ok = r_n = p_ok = p_n = 0; mism = []
    for key, v in live.items():
        if key not in mv: continue
        if 'range' in mv[key]:
            r_n += 1; r_ok += abs(mv[key]['range'] - v['range']) < 1e-3
            if abs(mv[key]['range'] - v['range']) >= 1e-3 and len(mism) < 5: mism.append(('range', key, mv[key]['range'], v['range']))
        fp = mv[key]['phases']
        if None in fp: unknown = locals().get('unknown', 0) + 1; continue     # left unknown on purpose
        p_n += 1; p_ok += fp == v['phases']
        if fp != v['phases'] and len(mism) < 10: mism.append(('phases', key, fp, v['phases']))
    print(f'check {os.path.basename(chk)}: range {r_ok}/{r_n}, phases {p_ok}/{p_n} (unknown left out: {locals().get("unknown", 0)})', mism)
