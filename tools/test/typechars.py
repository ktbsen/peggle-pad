"""Test only: post WM_CHAR for each character of the argument to the game window (\\b = backspace)."""
import sys, time
s = sys.argv[1].replace("\\b", "\b")
sys.argv = [sys.argv[0], "none"]
from wtree import *
import ctypes
u.PostMessageW.argtypes = [w.HWND, ctypes.c_uint, ctypes.c_size_t, ctypes.c_size_t]
for ch in s:
    u.PostMessageW(hwnd, 0x102, ord(ch), 1); time.sleep(0.05)
