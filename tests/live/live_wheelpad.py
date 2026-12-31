r"""live_wheelpad.py: the emote wheel with a virtual controller (vgamepad) in a real match: L3+R3 opens it, the stick points, A plays, X on the list
puts an emote on the wheel, B closes. Your favourites file is kept and put back."""
import time, os, shutil, ctypes, vgamepad as vg, fhlive as G
INI = os.path.join(G.GAME, 'FHUnchained', 'mods', 'emotewheel.ini'); BAK = INI + '.bak'
if os.path.exists(INI): shutil.copy2(INI, BAK)
pad = vg.VX360Gamepad(); B = vg.XUSB_BUTTON; pad.update()
res = []
def check(n, ok, i=''): res.append(ok); print('OK  ' if ok else 'FAIL', n, i, flush=True)
def press(*b, hold=0.15):
    for x in b: pad.press_button(x)
    pad.update(); time.sleep(hold)
    for x in b: pad.release_button(x)
    pad.update(); time.sleep(0.5)
def new(pos, *w): return [l.split('] ', 1)[1] for l in G.log_since(pos) if any(x in l for x in w)]
G.start(); G.menu(); G.match(); time.sleep(14)
u = ctypes.windll.user32; want = G.pid(); W = []
CB = ctypes.WINFUNCTYPE(ctypes.c_bool, ctypes.c_void_p, ctypes.c_void_p)
def cb(h, _):
    p = ctypes.c_ulong(); u.GetWindowThreadProcessId(ctypes.c_void_p(h), ctypes.byref(p))
    if p.value == want and u.IsWindowVisible(ctypes.c_void_p(h)): W.append(h)
    return True
u.EnumWindows(CB(cb), None)
u.keybd_event(0x12, 0, 0, 0); u.SetForegroundWindow(ctypes.c_void_p(W[0])); u.keybd_event(0x12, 0, 2, 0); time.sleep(3)
L3R3 = (B.XUSB_GAMEPAD_LEFT_THUMB, B.XUSB_GAMEPAD_RIGHT_THUMB)
p = G.log_size(); press(*L3R3); time.sleep(0.7); o = new(p, 'overlay:'); check('L3+R3 opens the wheel', any('open' in l or 'mouse' in l for l in o), o[:4])
pad.right_joystick_float(0.0, -1.0); pad.update(); time.sleep(0.6)
p = G.log_size(); press(B.XUSB_GAMEPAD_A); pad.right_joystick_float(0.0, 0.0); pad.update(); time.sleep(2.5); o = new(p, 'emotes:', 'mote', 'confirm'); check('stick down + A plays an emote', any('slot' in l or 'asked' in l for l in o), o[:6])
time.sleep(4)
p = G.log_size(); press(*L3R3); pad.left_trigger_float(1.0); pad.update(); time.sleep(0.2); pad.left_trigger_float(0); pad.update(); time.sleep(0.6)      # LT = all emotes
for _ in range(3): press(B.XUSB_GAMEPAD_DPAD_DOWN, hold=0.08)
a = open(INI).read(); press(B.XUSB_GAMEPAD_X); time.sleep(0.8); b = open(INI).read(); check('X puts one on the wheel / takes it off', a != b, [x for x in b.splitlines() if x not in a.splitlines()][:3])
press(B.XUSB_GAMEPAD_B); time.sleep(0.5); o = new(p, 'overlay:'); print(o[:14], flush=True)
p = G.log_size(); press(B.XUSB_GAMEPAD_A); check('closed with B (A goes to the game)', not new(p, 'confirm'))
print(G.cmd('fh_emotewheel pad back+y'), G.cmd('fh_emotewheel pad nix'), G.cmd('fh_emotewheel pad l3+r3'), flush=True)
check('no crash', not [l for l in G.log_since(0) if '! crash' in l or 'mods api: emotewheel' in l and 'crash' in l])
G.stop()
if os.path.exists(BAK): shutil.move(BAK, INI)
print('ALL OK' if all(res) else 'SOME FAILED')
