r"""fh_pad.py: a virtual Xbox 360 controller driven by the number pad, to test controller input in For Honor and in the in-game
tool without a real controller (2026-12-18). Needs vgamepad (pip install vgamepad; it installs the ViGEm driver).

  python fh_pad.py              keys -> controller until Ctrl+C (the keys below; Num Lock must be ON)
  python fh_pad.py run a b ...  presses buttons one after another and quits (for scripted tests), e.g.
                                python fh_pad.py run wait2 down down a b
                                names: up down left right a b x y lb rb lt rt start back ls rs, sl_up sl_down sl_left sl_right
                                (left stick pushed), waitN (N seconds), hold=0.15 (how long a press lasts, seconds)

Keys (number pad, so they never mix with W A S D / arrows / Enter / Space / Esc, which the tool also reads from the keyboard):
  Num 8 / 2 / 4 / 6   d-pad up / down / left / right
  Num 5               A          Num 0   B          Num 7   X          Num 9   Y
  Num 1               LB         Num 3   RB         Num /   LT         Num *   RT
  Num +               Start      Num -   Back
  I / K / J / L       left stick up / down / left / right (full push)
With Num Lock OFF Windows turns Num 8 / 2 / 4 / 6 into the arrow keys, so the tool would also see keyboard arrows: keep it ON.
Keys are read with GetAsyncKeyState (any window); they still reach the focused window as keys too."""
import ctypes, sys, time
try:
    import vgamepad as vg
except ImportError:
    sys.exit('vgamepad is missing: pip install vgamepad')

B = vg.XUSB_BUTTON
BUTTONS = {
    'up': B.XUSB_GAMEPAD_DPAD_UP, 'down': B.XUSB_GAMEPAD_DPAD_DOWN, 'left': B.XUSB_GAMEPAD_DPAD_LEFT, 'right': B.XUSB_GAMEPAD_DPAD_RIGHT,
    'a': B.XUSB_GAMEPAD_A, 'b': B.XUSB_GAMEPAD_B, 'x': B.XUSB_GAMEPAD_X, 'y': B.XUSB_GAMEPAD_Y,
    'lb': B.XUSB_GAMEPAD_LEFT_SHOULDER, 'rb': B.XUSB_GAMEPAD_RIGHT_SHOULDER, 'start': B.XUSB_GAMEPAD_START, 'back': B.XUSB_GAMEPAD_BACK,
    'ls': B.XUSB_GAMEPAD_LEFT_THUMB, 'rs': B.XUSB_GAMEPAD_RIGHT_THUMB,
}
STICK = {'sl_up': (0, 1), 'sl_down': (0, -1), 'sl_left': (-1, 0), 'sl_right': (1, 0)}
KEYS = {   # virtual-key code -> control
    0x68: 'up', 0x62: 'down', 0x64: 'left', 0x66: 'right', 0x65: 'a', 0x60: 'b', 0x67: 'x', 0x69: 'y',
    0x61: 'lb', 0x63: 'rb', 0x6F: 'lt', 0x6A: 'rt', 0x6B: 'start', 0x6D: 'back',
    ord('I'): 'sl_up', ord('K'): 'sl_down', ord('J'): 'sl_left', ord('L'): 'sl_right',
}
user32 = ctypes.windll.user32

def apply(pad, held):
    """the pad state from the set of held controls"""
    pad.reset()
    for c in held:
        if c in BUTTONS: pad.press_button(button=BUTTONS[c])
    pad.left_trigger(value=255 if 'lt' in held else 0)
    pad.right_trigger(value=255 if 'rt' in held else 0)
    x = sum(STICK[c][0] for c in held if c in STICK); y = sum(STICK[c][1] for c in held if c in STICK)
    pad.left_joystick_float(x_value_float=float(max(-1, min(1, x))), y_value_float=float(max(-1, min(1, y))))
    pad.update()

def live(pad):
    if not user32.GetKeyState(0x90) & 1: print('Num Lock is OFF: Num 8/2/4/6 would also be arrow keys. Turn it on.')
    print('Virtual controller on. Number pad: 8 2 4 6 d-pad, 5 A, 0 B, 7 X, 9 Y, 1 LB, 3 RB, / LT, * RT, + Start, - Back; I K J L left stick.')
    print('Ctrl+C here to stop.')
    last = None
    try:
        while True:
            held = {c for vk, c in KEYS.items() if user32.GetAsyncKeyState(vk) & 0x8000}
            if held != last:
                apply(pad, held)
                if held: print('  ' + ' + '.join(sorted(held)))
                last = held
            time.sleep(0.005)
    except KeyboardInterrupt:
        pass

def run(pad, steps):
    hold = 0.15
    time.sleep(1.0)                       # the game sees the new controller first
    for s in steps:
        s = s.lower()
        if s.startswith('hold='): hold = float(s[5:]); continue
        if s.startswith('wait'): time.sleep(float(s[4:] or 1)); continue
        if s not in BUTTONS and s not in STICK and s not in ('lt', 'rt'): print('unknown:', s); continue
        apply(pad, {s}); time.sleep(hold)
        apply(pad, set()); time.sleep(0.25)
        print('pressed', s, flush=True)

if __name__ == '__main__':
    pad = vg.VX360Gamepad()
    try:
        if len(sys.argv) > 1 and sys.argv[1] == 'run': run(pad, sys.argv[2:])
        else: live(pad)
    finally:
        apply(pad, set())
        time.sleep(0.3)
        print('Virtual controller off.')
