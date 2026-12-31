"""fsm_edges.py <function rva> [regex]: the menu-flow state machine transitions built by one FSM builder function
(decompiled), as "state --message--> target". Patterns (Ghidra output of the flowsm builders):
  FUN_140d130e4(fsm, ~crc, "State")          begin describing a state
  FUN_140d11fc4(transition, &DAT_x)           the transition fires on flow message DAT_x (named_globals.tsv)
  FUN_140d1337c(fsm, ~crc, "Target", transition, data)   add the transition to Target
  FUN_140d131d8 / FUN_140d1372c (fsm, ~crc, "Name")       sub-state / entry declarations (printed as notes)
"""
import os, re, sys
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import q

def names():
    m = {}
    for p in q.tsv('named_globals.tsv'): m.setdefault(int(p[1], 16), p[2])
    return m

def edges(rva):
    fs = q.decomp_files()
    import bisect
    i = bisect.bisect_right(q._starts, rva) - 1
    body = None
    for head, buf in q.each_function([fs[max(i, 0)]]):
        if int(head.split()[0], 16) == rva: body = buf; break
    if body is None: sys.exit('not in the dump')
    nm = names()
    state, msg, out = None, None, []
    for ln in body:
        m = re.search(r'FUN_140d130e4\([^,]*,[^,]*,"([^"]+)"', ln)
        if m: state = m.group(1); continue
        m = re.search(r'FUN_140d11fc4\([^,]*,&DAT_14([0-9a-f]+)\)', ln)
        if m: msg = nm.get(int(m.group(1), 16), 'DAT_14' + m.group(1)); continue
        m = re.search(r'FUN_140d1337c\([^,]*,[^,]*,"([^"]+)"', ln)
        if m: out.append((state, msg, m.group(1))); msg = None; continue
        m = re.search(r'FUN_140d1(31d8|372c)\([^,]*,[^,]*,"([^"]+)"', ln)
        if m: out.append((state, '(' + ('sub' if m.group(1) == '31d8' else 'entry') + ')', m.group(2)))
    return out

if __name__ == '__main__':
    rva = q.resolve(sys.argv[1])
    rx = re.compile(sys.argv[2], re.I) if len(sys.argv) > 2 else None
    for s, m, t in edges(rva):
        line = '%-28s --%s--> %s' % (s, m, t)
        if not rx or rx.search(line): print(line)
