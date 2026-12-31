"""Compiles every C example of sdk/MODDING.md and the mods in examples/ against sdk/fhu_api.h, so that the guide can't be wrong about a name or a parameter,
and looks whether every function, event and link is there.
An example of whole functions is a file of its own; lines from inside a function get one around them, with the names the examples use."""
import os, re, subprocess, sys, tempfile
ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
HEAD = '#include "fhu_api.h"\n#include <stdio.h>\n#include <string.h>\n#include <stdlib.h>\n#include <math.h>\nstatic const fhu_api *A;\n'
IN = 'int example(const fhu_api *api, const fhu_ui *ui) {\n    int alive = 1, bought = 0, i = 0; float y = 0; fhu_player_info me = { 0 }; fhu_feat feat = { 0 }, *c = &feat;\n'
OUT = '\n    (void)alive; (void)bought; (void)i; (void)y; (void)me; (void)c;\n    return 0;\n}\n'
def cc(name, args, cwd):
    r = subprocess.run(['gcc', '-fsyntax-only', '-Wall', '-Wno-unused-function', '-Wno-unused-variable', '-Wno-unused-but-set-variable', '-I' + os.path.join(ROOT, 'sdk')] + args,
                       capture_output=True, text=True, cwd=cwd)
    if r.returncode or 'warning' in r.stderr: print('%s:\n%s' % (name, r.stderr)); return 1
    return 0
bad = n = 0
text = open(os.path.join(ROOT, 'sdk', 'MODDING.md'), encoding='utf-8').read().replace('\r\n', '\n')
with tempfile.TemporaryDirectory() as d:
    for m in re.finditer(r'```c\n(.*?)```', text, re.S):
        code = re.sub(r'(?m)^\s*\.\.\.\s*$', '', m[1]); line = text[:m.start(1)].count('\n') + 1
        if '#include' not in code: code = HEAD + (code if re.search(r'(?m)^static \w+ \w+\(', code) else IN + code + OUT)
        open(os.path.join(d, 'x.c'), 'w', encoding='utf-8').write(code)
        bad += cc('sdk/MODDING.md line %d' % line, ['x.c'], d); n += 1
head = open(os.path.join(ROOT, 'sdk', 'fhu_api.h'), encoding='utf-8').read()
table = text[text.index('## All functions'):text.index('## Versions')]
for part, where, what in ((re.findall(r'\(\*(\w+)\)\(', head[head.index('typedef struct fhu_api {'):head.index('} fhu_api;')]), table, 'the list "All functions"'),      # nothing without a word about it
                          ([e for e in re.findall(r'^    (FHU_EV_\w+)', head, re.M) if e != 'FHU_EV_COUNT'], text, 'MODDING.md'),
                          (re.findall(r'\(\*(\w+)\)\(', head[head.index('typedef struct fhu_ui {'):head.index('} fhu_ui;')]), text, 'MODDING.md')):
    for w in part:
        if '`' + w not in where and not re.search(r'\b%s\(' % w, where): print('%s is not in %s' % (w, what)); bad += 1
for m in re.finditer(r'\]\(#([\w-]+)\)', text):                       # the links to the sections
    if m[1] not in [re.sub(r'[^\w -]', '', h.lower()).replace(' ', '-') for h in re.findall(r'^#+ (.+)$', text, re.M)]: print('no section #' + m[1]); bad += 1
r = subprocess.run([sys.executable, os.path.join(ROOT, 'research', 'generators', 'commands_md.py'), 'check'], capture_output=True, text=True)      # docs/COMMANDS.md: every command is in it
if r.returncode: print(r.stdout.strip()); bad += 1
for a, _, files in os.walk(os.path.join(ROOT, 'examples')):
    for f in files:
        if f.endswith('.c'): bad += cc(os.path.relpath(os.path.join(a, f), ROOT), [os.path.join(a, f)], ROOT); n += 1
print('%s: %d examples compiled%s' % ('FAILED' if bad else 'OK', n, ', %d wrong' % bad if bad else ''))
sys.exit(bad > 0)
