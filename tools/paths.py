r"""paths.py: where things are, for every Python script of the repo. Nothing is hard-coded: local.ini in the repo's root (not in git) can say

    [paths]
    game=C:\Games\For Honor
    private=D:\fhu-private

game: the game folder (build 70.737). Without it: the folder the repo is in, if the game is there.
private: what can't be in the repo, because it is Ubisoft's or made from the game's code: research\ (the decompiled code and tables of
research\ghidra, data scans) and game-files\ (saved store data, game text, original DLLs). Without it:
FHUnchained-private in the game folder.

Importing it also makes the repo's script folders importable (fhlive, fhmem, forge ...)."""
import configparser, os, sys
REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
_ini = configparser.ConfigParser(interpolation=None)
_ini.read(os.path.join(REPO, 'local.ini'), encoding='utf-8-sig')
EXE_NAME = 'scimitar_memtagfinal_x64.exe'
GAME = _ini.get('paths', 'game', fallback='') or os.environ.get('FHU_GAME', '') or os.path.dirname(REPO)
PRIVATE = _ini.get('paths', 'private', fallback='') or os.path.join(GAME, 'FHUnchained-private')
EXE = os.path.join(GAME, EXE_NAME)
MOD = os.path.join(GAME, 'FHUnchained')              # the installed mod
SRC, DATA, BUILD = (os.path.join(REPO, d) for d in ('src', 'data', 'build'))
REPORTS = os.path.join(BUILD, 'reports')             # what the live tests write
RESEARCH = os.path.join(PRIVATE, 'research')
OUT = os.path.join(RESEARCH, 'out')                  # research\ghidra: decompiled code, strings, tables
SCAN = os.path.join(RESEARCH, 'movescan_v2')         # research\game_files\movedb_scan.py
DUMPS = os.path.join(RESEARCH, 'dumps')              # registry_70737.txt, ui_tex_catalog.txt, crcnames.json
GAME_FILES = os.path.join(PRIVATE, 'game-files')
for _d in ('tests/live', 'research/game_files', 'research/live_memory', 'research/generators'):
    sys.path.append(os.path.join(REPO, *_d.split('/')))

def report(name):
    """a file in build\\reports (the folder is made)"""
    os.makedirs(REPORTS, exist_ok=True)
    return os.path.join(REPORTS, name)

if __name__ == '__main__':
    for n in ('REPO', 'GAME', 'PRIVATE', 'MOD', 'OUT', 'SCAN', 'DUMPS', 'GAME_FILES'):
        print('%-11s %s%s' % (n, globals()[n], '' if os.path.exists(globals()[n]) else '   (not there)'))
