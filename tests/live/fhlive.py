r"""fhlive.py: drive the running game for unattended tests (no input, no screenshots): start/stop it with the
mod's usual flags, wait until the console channel answers, send console commands and get their output.

    import fhlive as G
    G.start()                          # starts the game if it is not running, waits for the console channel
    out = G.cmd('fh_move')             # -> list of the console lines the command printed
    G.wait_log(r'moves: .* installed', 60)
    G.stop()

Command line:  python fhlive.py start | menu | match | stop | status | cmd "<command>" [seconds] | wait "<regex>" [seconds]

Channel: the DLL reads <game>\fh_cmd.txt (written via a temp file + rename) and logs to <game>\fh_console.log;
lines starting with "| " are console output. Every command is followed by a marker command (fh_help is NOT used:
'fh_move status' style commands print at once) so the output of one command is exactly the lines between.
"""
import ctypes, os, re, subprocess, sys, tempfile, time

sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
GAME, EXE = os.path.abspath(paths.GAME), os.path.abspath(paths.EXE)
if os.environ.get('FHLIVE_GAME'):            # another game folder on this PC (fhtwo.py: two games that play each other)
    GAME = os.path.abspath(os.environ['FHLIVE_GAME']); EXE = os.path.join(GAME, os.path.basename(EXE))
LOG = os.path.join(GAME, 'fh_console.log')
CMD = os.path.join(GAME, 'fh_cmd.txt')
FLAGS = ['/uplaypc:off', '/offlinechat:on', '/mainmenupopups:off', '/lockfps:0', '/padneedsfocus:on',
         '/persistentoptions:on', '/unlockallprogression:on', '/generateallgearlocally:on', '/noafk',
         '/chatallscopesavailable:on']

OURS = os.path.join(tempfile.gettempdir(), 'fhlive_game%s.txt' % ('_2' if os.environ.get('FHLIVE_GAME') else ''))       # the pid of the game start() started
def exe_of(p):
    k = ctypes.windll.kernel32
    k.OpenProcess.restype = ctypes.c_void_p
    h = k.OpenProcess(0x1000, False, p)           # PROCESS_QUERY_LIMITED_INFORMATION
    if not h: return ''
    b, n = ctypes.create_unicode_buffer(1024), ctypes.c_uint32(1024)
    k.QueryFullProcessImageNameW(ctypes.c_void_p(h), 0, b, ctypes.byref(n)); k.CloseHandle(ctypes.c_void_p(h))
    return b.value
def pid():
    """The game of this folder that runs (0 = none)."""
    out = subprocess.run(['tasklist', '/FI', 'IMAGENAME eq scimitar_memtagfinal_x64.exe', '/FO', 'CSV', '/NH'],
                         capture_output=True, text=True).stdout
    for m in re.finditer(r'"scimitar_memtagfinal_x64\.exe","(\d+)"', out):
        e = exe_of(int(m.group(1)))
        if not e or os.path.normcase(e) == os.path.normcase(EXE): return int(m.group(1))
    return 0

def log_size():
    try: return os.path.getsize(LOG)
    except OSError: return 0

def log_since(pos):
    try:
        with open(LOG, 'rb') as f:
            f.seek(pos)
            return f.read().decode('utf-8', 'replace').splitlines()
    except OSError:
        return []

def send(text):
    tmp = CMD + '.tmp'
    with open(tmp, 'w', encoding='utf-8') as f: f.write(text + '\n')
    for _ in range(100):                      # the DLL deletes fh_cmd.txt once read
        if not os.path.exists(CMD): break
        time.sleep(0.1)
    os.replace(tmp, CMD)

ASK = ("fh_fighters", "fh_survival", "fh_survival players", "fh_lastman", "fh_feat slots", "fh_boosts")      # only show something: can be asked again
def cmd(text, timeout=15, again=True):
    """Runs a console command; returns its output lines (without the "| " prefix)."""
    if not pid(): raise RuntimeError('game not running')
    pos = log_size()
    send(text)
    end = time.time() + max(timeout, 5)          # (a frame that makes many fighters can take half a second)
    lines, got = [], False
    while time.time() < end:
        time.sleep(0.4)
        new = [l for l in log_since(pos) if '] | ' in l]
        if new:
            got = True
            lines = [l.split('] | ', 1)[1] for l in new]
            time.sleep(0.6)                      # the rest of a multi-line answer
            lines = [l.split('] | ', 1)[1] for l in log_since(pos) if '] | ' in l]
            break
    if not got and again and text in ASK: return cmd(text, timeout, False)      # (a command file gets lost now and then)
    if not got: raise TimeoutError('no answer to: ' + text)
    return lines

def wait_log(regex, timeout=60, since=None):
    """Waits for a log line matching regex (new lines only, or since a log position); returns it."""
    rx = re.compile(regex)
    pos = log_size() if since is None else since
    t0 = time.time(); end = t0 + timeout
    while time.time() < end:
        for l in log_since(pos):
            if rx.search(l): return l
        if time.time() - t0 > 20 and not pid(): raise RuntimeError('game exited while waiting for ' + regex)
        time.sleep(0.5)
    raise TimeoutError('not seen in %d s: %s' % (timeout, regex))

def start(timeout=240):
    """Starts the game (if needed) and waits until console commands are answered."""
    if not pid():
        if os.path.exists(LOG):                # the DLL starts a new log: keep the last one, and never match it
            os.replace(LOG, os.path.join(GAME, 'fh_console.prev.log'))
        subprocess.Popen([EXE] + FLAGS, cwd=GAME, creationflags=0x00000008)    # DETACHED_PROCESS
        wait_log(r'control channel ready', timeout, since=0)
        with open(OURS, 'w') as f: f.write(str(pid()))
    end = time.time() + max(timeout, 5)          # (a frame that makes many fighters can take half a second)
    while time.time() < end:                   # the console object exists only once the menus run
        try:
            cmd('fh_move', 8)
            return pid()
        except TimeoutError:
            pass
    raise TimeoutError('console never answered')

GAMELOG = os.path.join(GAME, 'game_internal.log')

def wait_file(path, regex, timeout=60, since=None):
    """Waits for a new line matching regex in any log file (handles the file being recreated)."""
    rx = re.compile(regex)
    try: pos = os.path.getsize(path) if since is None else since
    except OSError: pos = 0
    end = time.time() + max(timeout, 5)          # (a frame that makes many fighters can take half a second)
    while time.time() < end:
        try:
            if os.path.getsize(path) < pos: pos = 0
            with open(path, 'rb') as f:
                f.seek(pos)
                for l in f.read().decode('utf-8', 'replace').splitlines():
                    if rx.search(l): return l
        except OSError:
            pass
        time.sleep(0.5)
    raise TimeoutError('not seen in %d s in %s: %s' % (timeout, os.path.basename(path), regex))

def menu(timeout=300):
    """From the press start screen to the main menu without input (fh_autostart, src/features/flowcmd.c): the flag stays
    set until the boot sequence reaches press start, so one command is enough. Done = the engine started after
    MainFlow (the landing page)."""
    pos = log_size()
    cmd('fh_autostart')
    wait_log(r'fh_autostart: press start taken', timeout, since=pos)
    wait_log(r'flowmsg MainFlow taken=1', timeout, since=pos)
    return wait_log(r'flowmsg (EngineStarted|UpdateLandingPageChar) taken=1', timeout, since=pos)

def locked():
    """True while Windows shows the lock screen (LogonUI.exe runs)."""
    out = subprocess.run(['tasklist', '/FI', 'IMAGENAME eq LogonUI.exe', '/FO', 'CSV', '/NH'],
                         capture_output=True, text=True).stdout
    return 'LogonUI.exe' in out

def match(timeout=300, tries=3, mode=None, map=''):
    """A real match without input (2026-12-10): main menu -> fh_flow HeroTactics (the Way of the Warrior practice
    mode: its lobby state starts an offline game session by itself, FUN_1416a4980) -> the lobby page picks the
    default hero (flowmsg UpdateCharacterSelection) -> !charsel (the DLL's skip) -> 'In Match'. Player vs one bot.
    Sometimes the lobby does not pick the hero (seen right after the menu appeared); then charsel would fail with
    error 6-133, so the session is left to time out to the menu and it is tried again. Returns the 'In Match' line.
    Needs the PC UNLOCKED: on the lock screen the lobby never reaches its selection state (research/findings/
    leave_match.md), so this refuses to start then."""
    if locked(): raise RuntimeError('the PC is on the lock screen: the lobby cannot pick a hero (unlock it first)')
    if not pid(): start(); menu()
    if mode: print(cmd('fh_match %s %s' % (mode, map))[-1])      # any mode of the game (fh_match list), e.g. TeamLastManStanding = Elimination
    for attempt in range(tries):
        try: wait_file(GAMELOG, r'WMMState_Active_MainMenu', 120, since=0)
        except TimeoutError: pass
        time.sleep(8)
        gp = os.path.getsize(GAMELOG) if os.path.exists(GAMELOG) else 0
        p = log_size()
        out = cmd('fh_flow HeroTactics')
        if not any('taken=1' in l for l in out): raise RuntimeError('HeroTactics not taken: ' + ' '.join(out))
        wait_file(GAMELOG, r"to 'Character Selection'", timeout, since=gp)
        try:
            wait_log(r'flowmsg UpdateCharacterSelection taken=1', 40, since=p)
        except TimeoutError:
            send('!charsel')                     # no hero picked: this ends in error 6-133 and back to the menu
            wait_file(GAMELOG, r'Error code|In Match', 120, since=gp)
            time.sleep(20)
            continue
        time.sleep(8)
        send('!charsel')
        return wait_file(GAMELOG, r"to 'Gameplay - Game - In Match'", timeout, since=gp)
    raise RuntimeError('no match after %d tries' % tries)

def ours():
    try:
        with open(OURS) as f: return int(f.read() or 0)
    except (OSError, ValueError): return 0

def stop(any_game=False):
    """Closes the game, but only one that start() started: a game somebody opened by hand stays (any_game=True closes that too)."""
    p = pid()
    if p and p != ours() and not any_game: raise SystemExit('the game that is on (pid %d) was not started by a test: close it yourself, or: fhlive.py stop any' % p)
    if p:
        subprocess.run(['taskkill', '/PID', str(p), '/F'], capture_output=True)
        for _ in range(60):
            if not pid(): break
            time.sleep(0.5)
    return not pid()

if __name__ == '__main__':
    a = sys.argv[1:]
    if not a: print(__doc__); sys.exit(0)
    if a[0] == 'start': print('pid', start())
    elif a[0] == 'stop': print('stopped' if stop(a[1:] == ['any']) else 'still running')
    elif a[0] == 'menu': print(menu())
    elif a[0] == 'match': print(match())
    elif a[0] == 'status': print('pid', pid())
    elif a[0] == 'cmd': print('\n'.join(cmd(a[1], float(a[2]) if len(a) > 2 else 15)))
    elif a[0] == 'wait': print(wait_log(a[1], float(a[2]) if len(a) > 2 else 60))
    else: print(__doc__)
