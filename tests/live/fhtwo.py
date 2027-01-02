r"""fhtwo.py: two games on this PC that play each other over the LAN, without input.

    import fhtwo as T
    A, B = T.start()                 # A = the game folder, B = a second folder (FHTWO_DIR, default F:\FHU_second)
    T.play('Duel')                   # A hosts, B joins, both in the match
    A.cmd('fh_fighters'); B.cmd('fh_fighters')
    T.stop()

The second folder is a copy of the game (hard links to the big files are enough; version.dll, the .ini files and FHUnchained\ have to be real
copies) with another player name in its FHUnchained\offline.ini. A and B are fhlive modules, one for each folder. The mod's own link needs two
ports on one PC: the environment variable FHU_LINK=own:peer (src/version_proxy.c)."""
import importlib.util, os, re, shutil, sys, threading, time
HERE = os.path.dirname(os.path.abspath(__file__))
SECOND = os.environ.get('FHTWO_DIR', r'F:\FHU_second')

def _load(name, game, link):
    os.environ.pop('FHLIVE_GAME', None)
    if game: os.environ['FHLIVE_GAME'] = game
    s = importlib.util.spec_from_file_location(name, os.path.join(HERE, 'fhlive.py'))
    m = importlib.util.module_from_spec(s); s.loader.exec_module(m)
    os.environ.pop('FHLIVE_GAME', None)
    m.link = link
    m.FLAGS = [f.replace('padneedsfocus:on', 'padneedsfocus:off') for f in m.FLAGS]      # fh_pad works in both, whichever has the focus
    return m
A = _load('fhlive_a', None, '47815:47816')
B = _load('fhlive_b', SECOND, '47816:47815')

def install():
    """The second folder gets the DLL and the mods of the first one (its own offline.ini and saves stay)."""
    shutil.copy2(os.path.join(A.GAME, 'version.dll'), os.path.join(B.GAME, 'version.dll'))
    a, b = os.path.join(A.GAME, 'FHUnchained', 'mods'), os.path.join(B.GAME, 'FHUnchained', 'mods')
    for f in os.listdir(a):
        if f.endswith('.dll'): shutil.copy2(os.path.join(a, f), os.path.join(b, f))
    aside = os.path.join(B.GAME, 'FHUnchained', 'mods_aside')        # the same mods on both, else the game says so all the time
    for f in os.listdir(b):
        if (f.endswith('.dll') or os.path.isdir(os.path.join(b, f))) and not os.path.exists(os.path.join(a, f)): os.makedirs(aside, exist_ok=True); os.replace(os.path.join(b, f), os.path.join(aside, f))

def start(menu=True):
    if not B.pid(): install()
    def go(g):
        if g.pid(): return
        g.start(); g.cmd('fh_lan report 1'); g.cmd('fh_pad 0 0')      # (the controller is there from now on)
        if os.environ.get('FHTWO_LAG'): g.cmd('fh_lan lag ' + os.environ['FHTWO_LAG'])      # e.g. "70 40": as over a slow Wi-Fi. Many faults only show then
        if menu: g.menu()
    ts = [threading.Thread(target=go, args=(g,)) for g in (A, B)]
    for g, t in zip((A, B), ts):                  # B a little later: A gets the usual ports (3074, 6300)
        os.environ['FHU_LINK'] = g.link           # (start() makes the process at once)
        t.start(); time.sleep(12)
    os.environ.pop('FHU_LINK', None)
    for t in ts: t.join()
    if not (A.pid() and B.pid()): raise RuntimeError('a game did not start')
    return A, B

def _state(g, rx, timeout, since): return g.wait_file(g.GAMELOG, rx, timeout, since=since)
def _size(g): return os.path.getsize(g.GAMELOG) if os.path.exists(g.GAMELOG) else 0

def player(g):
    """The name of the player at it (offline.ini)."""
    with open(os.path.join(g.GAME, 'FHUnchained', 'offline.ini'), encoding='utf-8-sig') as f: return re.search(r'(?m)^name=(.*)$', f.read())[1].strip()

def where(g):
    """The state of its session, e.g. 'Gameplay - Game - In Match' ('' = none yet)."""
    try:
        with open(g.GAMELOG, 'rb') as f: m = re.findall(r"State change requested '[^']*' to '([^']*)'", f.read().decode('utf-8', 'replace'))
    except OSError: m = []
    return m[-1] if m else ''

def join():
    """B into A's lobby. After a match the search finds the old session for a while: refused, away from the error, once more."""
    t0 = time.time()
    for tries in range(12):
        time.sleep(4); b = _size(B)
        B.cmd('fh_lan join 60')
        l = _state(B, r"to '(Team|Character) Selection'|to 'Error - Idle'", 60, b)
        if 'Selection' in l: break
        time.sleep(1); B.cmd('fh_lan leave'); time.sleep(3)
    if tries: print('   joined after %d tries, %.0f s' % (tries + 1, time.time() - t0), flush=True)
    return b
def teams(together=False):
    if together:                                  # (asked too early the choice isn't taken: again, until the host has put both into team 1)
        for tries in range(6):
            for g in (B, A): g.cmd('fh_lan pick 1')
            time.sleep(2)
            with open(A.GAMELOG, 'rb') as f: said = re.findall(r"Assigning PlayerId:(\S+) to team (\d)", f.read().decode('utf-8', 'replace').rsplit("to 'Team Selection'", 1)[-1])
            if [t for _, t in dict(said).items()].count('1') >= 2: break
    else: B.cmd('fh_lan team'); A.cmd('fh_lan team')
    time.sleep(1); A.cmd('fh_lan team 1')
def fight(a, b, timeout=240):
    """From the choice of the hero (the last one played) into the match; returns both logs' sizes at the start of it."""
    for g in (A, B): _state(g, r"to 'Character Selection'", timeout, a if g is A else b)
    time.sleep(10); s = (_size(A), _size(B))
    for g in (A, B): g.send('!charsel')
    for g, n in ((A, s[0]), (B, s[1])): _state(g, r"to 'Gameplay - Game - In Match'", timeout, n)
    return s

def play(mode, map='', timeout=240, together=False):
    """A hosts (the menu's Hero Tactics with another mode, made joinable by fh_storycoop), B joins, both get into the match."""
    a = _size(A)
    if where(A) != 'Team Selection':              # (there already: a try before this one)
        A.cmd('fh_storycoop 1'); A.cmd('fh_match %s %s' % (mode, map))
        A.cmd('fh_flow HeroTactics'); _state(A, r"to 'Team Selection'", 60, a)
    b = join(); A.cmd('fh_closelobby 1')          # (strangers on the same VPN find the test's match: one came in with another version, and the match was over)
    time.sleep(2); teams(together)
    return fight(a, b, timeout)

def leave():
    """Both out of the match, back to the menu."""
    for g in (B, A):
        if where(g) not in ('', 'None'): g.cmd('fh_lan leave'); time.sleep(3)
    for g in (A, B):
        for _ in range(20):
            if where(g) in ('', 'None'): break
            time.sleep(1)
    time.sleep(12)

def walks():
    """Does each player's own input move him, on both PCs? (A test with two who stand still says nothing: it passed for hours when the controller wasn't there.)"""
    def at(g): return {l.split('  team')[0]: tuple(float(v) for v in re.search(r' at (\S+) (\S+) (\S+)', l).groups()) for l in g.cmd('fh_fighters', 5) if ' at ' in l and ' team ' in l}
    far = {A: 0, B: 0}
    for x, y in ((0, 100), (100, 0), (0, -100), (-100, 0)):
        p = at(A)
        for g in (A, B): g.send('fh_pad %d %d 0 700' % (x, y))
        time.sleep(1.2); q = at(A)
        for g in (A, B):
            n = player(g)
            if n in p and n in q: far[g] += sum((u - v) ** 2 for u, v in zip(p[n], q[n])) ** .5
    print('   they walk: A %.1f m, B %.1f m' % (far[A], far[B]), flush=True)
    if min(far.values()) < 1: raise RuntimeError('a player does not move')

def differences(since=(0, 0)):
    """What the games said about steps that were not the same on both (game_internal.log)."""
    out = []
    for g, s, n in ((A, since[0], 'A'), (B, since[1], 'B')):
        with open(g.GAMELOG, 'rb') as f:
            f.seek(s if s <= os.path.getsize(g.GAMELOG) else 0)
            for l in f.read().decode('utf-8', 'replace').splitlines():
                if re.search(r'Snapshot mismatch|[Rr]ecover|UNRECOVERABLE', l): out.append(n + ' ' + l[:180])
    return out

def stop():
    return A.stop(), B.stop()

if __name__ == '__main__':
    w = sys.argv[1:] or ['start']
    if w[0] == 'start': start()
    elif w[0] == 'play': start(); print(play(*w[1:]))
    elif w[0] == 'stop': print(stop())
    elif w[0] in 'ab': print('\n'.join((A if w[0] == 'a' else B).cmd(' '.join(w[1:]))))
    elif w[0] == 'diff': print('\n'.join(differences()[-40:]) or 'no differences')
