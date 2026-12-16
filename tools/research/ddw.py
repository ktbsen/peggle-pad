"""Reads DDInterface fields +0x80..+0xbc and the app mouse-in flag (app+0x4cc). "set W H" writes the display size at +0xa0 (test only)."""
import struct, sys, ctypes
import os; sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "test"))  # wtree.py
sys.argv = [sys.argv[0], "none"] + sys.argv[1:]
from wtree import *
ddi = r32(app + 0x36c)
print("app", hex(app), "ddi", hex(ddi), cls(ddi), "mouseIn(app+0x4cc)", rd(app+0x4cc,1))
d = rd(ddi, 0xc0)
for off in range(0x80, 0xc0, 4): print(hex(off), struct.unpack_from("<i", d, off)[0])
if len(sys.argv) > 2 and sys.argv[2] == "set":
    hp2 = k.OpenProcess(0x0438, False, pid.value)
    v = struct.pack("<ii", int(sys.argv[3]), int(sys.argv[4])); n = ctypes.c_size_t()
    k.WriteProcessMemory.argtypes = [w.HANDLE, ctypes.c_void_p, ctypes.c_char_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
    print("write", k.WriteProcessMemory(hp2, ddi + 0xa0, v, 8, ctypes.byref(n)))
