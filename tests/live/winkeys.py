r"""winkeys.py: the game window and keys posted to it (WM_KEYDOWN/UP), for driving the overlay in tests."""
import ctypes, time
from ctypes import wintypes
u32 = ctypes.windll.user32

def game_window(pid):
    found = []
    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def cb(h, l):
        p = wintypes.DWORD(); u32.GetWindowThreadProcessId(h, ctypes.byref(p))
        if p.value == pid and u32.IsWindowVisible(h): found.append(h)
        return True
    u32.EnumWindows(cb, 0)
    return found[0] if found else None
VK = {'left': 0x25, 'up': 0x26, 'right': 0x27, 'down': 0x28, 'enter': 0x0D, 'esc': 0x1B}
def key(hwnd, name, wait=0.35):
    vk = VK[name]
    sc = u32.MapVirtualKeyW(vk, 0)
    ext = 1 << 24 if name in ('left', 'up', 'right', 'down') else 0
    u32.PostMessageW(hwnd, 0x0100, vk, 1 | (sc << 16) | ext)                       # WM_KEYDOWN
    time.sleep(0.08)
    u32.PostMessageW(hwnd, 0x0101, vk, 1 | (sc << 16) | ext | (1 << 30) | (1 << 31))   # WM_KEYUP
    time.sleep(wait)
def chars(hwnd, text, wait=0.3):
    """Types text into the focused edit box (WM_CHAR per character)."""
    for ch in text:
        u32.PostMessageW(hwnd, 0x0102, ord(ch), 1)                                   # WM_CHAR
        time.sleep(0.03)
    time.sleep(wait)
