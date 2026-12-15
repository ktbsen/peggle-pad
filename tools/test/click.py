"""Test only: click at game coords (800x600) by moving the real pointer there and posting mouse messages.
click.py X Y   (the game window must be in the foreground: run f.ps1 first)"""
import sys, struct, time, ctypes
x, y = float(sys.argv[1]), float(sys.argv[2])
sys.argv = [sys.argv[0], "none"]
from wtree import *
wm = r32(app + 0x320)
sx, sy, sw, sh = struct.unpack_from("<4i", rd(wm + 0xcc, 16))
cx, cy = int(sx + (x + 0.5) * sw / 800), int(sy + (y + 0.5) * sh / 600)
class P(ctypes.Structure): _fields_ = [("x", ctypes.c_long), ("y", ctypes.c_long)]
p = P(cx, cy); u.ClientToScreen(hwnd, ctypes.byref(p)); u.SetCursorPos(p.x, p.y)
lp = (cy << 16) | (cx & 0xffff)
u.PostMessageW.argtypes = [w.HWND, ctypes.c_uint, ctypes.c_size_t, ctypes.c_size_t]
u.PostMessageW(hwnd, 0x200, 0, lp); time.sleep(0.05)
u.PostMessageW(hwnd, 0x201, 1, lp); time.sleep(0.08)
u.PostMessageW(hwnd, 0x202, 0, lp); time.sleep(0.05)
print("clicked", x, y, "client", cx, cy)
