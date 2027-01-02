r"""live_npc.py [running]: moves of characters that are no heroes in the move editor (data/movedb.json "Npc...", made by research/game_files/movedb_npc.py): a move of the guardian and one of Apollyon as private
copies on the own right heavy, then the commander's and the guardian's whole moveset, and the hero's own again. Pictures in the middle of each: build\reports\live_npc_*.png"""
from live_copy import *
from PIL import Image
NPC = {h['name'].split()[0]: h for h in D['heroes'] if h['key'].startswith('Npc')}
def move_of(who, name): return next(int(i, 16) for i in NPC[who]['own'] if DB[i]['n'] == name)
def shots(tag, steps):
    """the move once more, with three pictures of it"""
    G.cmd('fh_input ' + steps); ims = []
    for k in range(3):
        time.sleep(.22); p = paths.report('live_npc.bmp').replace('\\', '/'); G.send('fh_shot ' + p); time.sleep(.3)
        try: ims.append(Image.open(p).convert('RGB').resize((640, 360)))
        except (OSError, SyntaxError): pass
    if ims:
        im = Image.new('RGB', (640 * len(ims), 360)); [im.paste(x, (640 * i, 0)) for i, x in enumerate(ims)]; im.save(paths.report('live_npc_%s.png' % tag))
    time.sleep(1.5)
def waits(rx, pos, t=150):
    try: say(G.wait_log(rx, t, since=pos)[:200]); return True
    except Exception as e: say(e); return False
if __name__ == '__main__':
    match(); run('fh_keepround -1'); run('fh_timer 900'); H = hero()
    if not ck(bool(H), 'the hero (%s)' % H): finish('live_npc.txt')
    RH = own(H, 'Attack_RH_Strike'); C = 0xC << 60 | RH; SET = next(h['rootset'] for h in D['heroes'] if h['name'] == H)
    for who, name in (('Guardian', 'Attack_TopSpecial_Strike'), ('Apollyon', 'Spinning_Blade_RH_Attack'), ('Apollyon', 'Extended_Warden_Chain_Attack_1_TH_Strike')):
        src = move_of(who, name); pos = G.log_size(); run('fh_move copy %x %x' % (C, src)); run('fh_move replace %x %x' % (RH, C))
        ok = waits(r'moves: [1-9]\d* private cop.* made now', pos); [say('   ', l[:200]) for l in G.log_since(pos) if 'moves:' in l or l[15:].startswith('!')]
        if ck(ok, '%s: %s is made' % (who, name)):
            time.sleep(4)
            for _ in range(2): s = press('heavy r 2'); ck(C in s and RH not in s, 'right heavy plays it'); ck(bool(s) and s[-1] != C, 'and it ends')
            shots(who + '_' + name[:8], 'heavy r 2')
        run('fh_move unreplace %x' % RH); run('fh_move uncopy %x' % C); time.sleep(2)
    for who in ('Commander', 'Guardian'):
        pos = G.log_size(); run('fh_move moveset %s %s' % (SET, NPC[who]['rootset'])); mine = {int(i, 16) for i in NPC[who]['own']}; got = []
        for k in range(40):
            time.sleep(3); s = press('heavy r 2', 1.5); got = [v for v in s if v in mine]
            if got: break
        ck(bool(got), 'the whole moveset of the %s' % who); time.sleep(1)
        for steps in ('light l 2', 'heavy t 2', 'zone r 2', 'dodge'): s = press(steps); ck(bool(s) and not [v for v in s if OWN.get(v) == H], '%s: only his moves' % steps)
        shots(who + '_set', 'heavy t 2')
    run('fh_move unmoveset %s' % SET); time.sleep(3); press('heavy r 2'); s = press('heavy r 2'); ck(RH in s, 'his own again'); run('fh_input off'); ck(bool(G.pid()), 'game running')
    finish('live_npc.txt')
