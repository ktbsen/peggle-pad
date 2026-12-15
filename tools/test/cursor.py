"""Prints whether the mouse pointer is showing (GetCursorInfo) and where it is. Usage: cursor.py [move]
move: nudges the real mouse by +-1 pixel with SendInput (a real mouse move, makes raw input)."""
import ctypes, sys, time
from ctypes import wintypes as w
u = ctypes.WinDLL("user32")
class CI(ctypes.Structure): _fields_ = [("cbSize", w.DWORD), ("flags", w.DWORD), ("hCursor", w.HANDLE), ("pt", w.POINT)]
class MI(ctypes.Structure): _fields_ = [("dx", w.LONG), ("dy", w.LONG), ("mouseData", w.DWORD), ("dwFlags", w.DWORD), ("time", w.DWORD), ("extra", ctypes.c_size_t)]
class INP(ctypes.Structure): _fields_ = [("type", w.DWORD), ("mi", MI)]
def show():
    c = CI(); c.cbSize = ctypes.sizeof(CI); u.GetCursorInfo(ctypes.byref(c))
    print("pointer showing=%d at (%d,%d)" % (c.flags & 1, c.pt.x, c.pt.y))
if len(sys.argv) > 1 and sys.argv[1] == "move":
    for d in (1, -1):
        i = INP(); i.type = 0; i.mi.dx = d; i.mi.dwFlags = 1   # MOUSEEVENTF_MOVE
        n = u.SendInput(1, ctypes.byref(i), ctypes.sizeof(INP)); time.sleep(0.05)
        if not n: print("SendInput failed, size", ctypes.sizeof(INP))
    time.sleep(0.2)
show()
