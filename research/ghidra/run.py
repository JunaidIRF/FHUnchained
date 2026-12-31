r"""run.py: the Ghidra part of the research from start to end, without the window (needs Ghidra 12 in GHIDRA_HOME, about 10 GB of RAM).

  python run.py analyze     imports the game's exe and analyses all of it (hours)
  python run.py names       our function names into the project, then functions / calls / strings / datarefs .tsv
  python run.py decompile   every function decompiled into out\decomp (goes on where it stopped)
  python run.py types       the type registry's structures into the project, then the decompile again into out_typed\decomp

Order: analyze, vtables.py + named_globals.py (README.md), names, decompile; types needs registry_named.txt of fieldnames.py.
Everything goes into paths.RESEARCH (see tools\paths.py): the output is made from the game's code and doesn't belong in the repo."""
import os, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.append(os.path.join(HERE, '..', '..', 'tools'))
import paths
EXE = os.path.join(paths.RESEARCH, 'bin', 'scimitar_70737.exe')      # a copy of the game's exe: the project remembers this name
HEADLESS = os.path.join(os.environ.get('GHIDRA_HOME', r'C:\ghidra'), 'support', 'analyzeHeadless.bat')
LOGS = os.path.join(paths.RESEARCH, 'logs')

def ghidra(step, mem, *args):
    os.makedirs(LOGS, exist_ok=True)
    env = dict(os.environ, GHIDRA_HEADLESS_MAXMEM=mem)
    cmd = [HEADLESS, os.path.join(paths.RESEARCH, 'ghidra'), 'FH', *args, '-log', os.path.join(LOGS, step + '_ghidra.log'), '-scriptlog', os.path.join(LOGS, step + '_script.log')]
    with open(os.path.join(LOGS, step + '_console.txt'), 'w') as f: r = subprocess.run(cmd, env=env, stdout=f, stderr=subprocess.STDOUT).returncode
    print(step, 'done' if r == 0 else 'FAILED (%d)' % r, '- logs in', LOGS)
    if r: sys.exit(r)

PROGRAM = ['-process', os.path.basename(EXE), '-noanalysis']
SCRIPTS = ['-scriptPath', HERE]
def decompile(out):
    os.makedirs(out, exist_ok=True)
    ghidra('decompile', '6G', *PROGRAM, '-readOnly', '-max-cpu', '4', *SCRIPTS, '-postScript', 'ExportDecomp.java', out, '1500', '60')

what = sys.argv[1] if len(sys.argv) > 1 else ''
if what == 'analyze':
    if not os.path.exists(EXE):
        import shutil
        os.makedirs(os.path.dirname(EXE), exist_ok=True); shutil.copy2(paths.EXE, EXE)
    os.makedirs(os.path.join(paths.RESEARCH, 'ghidra'), exist_ok=True)
    ghidra('analyze', '10G', '-import', EXE, '-max-cpu', '6', '-analysisTimeoutPerFile', '60000')
elif what == 'names':
    os.makedirs(paths.OUT, exist_ok=True)
    subprocess.run([sys.executable, os.path.join(HERE, 'known_names.py'), paths.SRC, os.path.join(paths.OUT, 'known_names.tsv')], check=True)
    ghidra('names', '10G', *PROGRAM, *SCRIPTS, '-postScript', 'ApplyNames.java', paths.OUT, '-postScript', 'ExportIndex.java', paths.OUT)
elif what == 'decompile': decompile(paths.OUT)
elif what == 'types':
    ghidra('types', '8G', *PROGRAM, *SCRIPTS, '-postScript', 'ApplyTypes.java', paths.OUT)
    decompile(os.path.join(paths.RESEARCH, 'out_typed'))
else: print(__doc__)
