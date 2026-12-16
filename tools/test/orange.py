"""Test only (to reach the end-of-level screens without playing a whole level): sets the number of orange
pegs the game thinks are left (LogicMgr+0x360 in Deluxe 1.01, +0x414 in Nights). orange.py [N]  (default 1: the next orange
peg hit wins the level). Prints the old value; writes nothing if the value does not look like a count."""
import sys, struct, ctypes, io, contextlib
n = int(sys.argv[1]) if len(sys.argv) > 1 else 1
sys.argv = [sys.argv[0], "addr"]
with contextlib.redirect_stdout(io.StringIO()):
    import board
from wtree import *
b = board.find_board(); lm = board.logic_mgr(b)
if cls(lm) != "LogicMgr@Sexy": sys.exit("no LogicMgr")
old = r32(lm + board.ORANGE_LEFT)
print("orange pegs left", old)
if not (0 < old <= 200): sys.exit("does not look like the orange count, nothing written")
hp2 = k.OpenProcess(0x0438, False, pid.value); put = ctypes.c_size_t()
k.WriteProcessMemory.argtypes = [w.HANDLE, ctypes.c_void_p, ctypes.c_char_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
print("write", n, k.WriteProcessMemory(hp2, lm + board.ORANGE_LEFT, struct.pack("<i", n), 4, ctypes.byref(put)))
