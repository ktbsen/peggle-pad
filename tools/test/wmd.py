"""Dumps WidgetManager +0xe0..+0x13c: last mouse x,y (+0xe0), down buttons (+0xe8, 1 = left, 2 = right)."""
import struct, sys, time
sys.argv = [sys.argv[0], "none"]
from wtree import *
wm = r32(app + 0x320)
d = rd(wm, 0x140)
print(" ".join(f"{o:x}:{struct.unpack_from('<i', d, o)[0]}" for o in range(0xe0, 0x140, 4)))
