"""Test only: write bytes into the app object of the running game. Usage: poke.py OFFSET HEXBYTES (e.g. 5c8 0100)"""
import sys, ctypes
import os; sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "test"))  # wtree.py
off, data = int(sys.argv[1], 16), bytes.fromhex(sys.argv[2])
sys.argv = [sys.argv[0], "none"]
from wtree import *
hp2 = k.OpenProcess(0x0438, False, pid.value); n = ctypes.c_size_t()
k.WriteProcessMemory.argtypes = [w.HANDLE, ctypes.c_void_p, ctypes.c_char_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
print("write", k.WriteProcessMemory(hp2, app + off, data, len(data), ctypes.byref(n)))
