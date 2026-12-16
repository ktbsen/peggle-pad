"""Dumps the app object (first 0xa00 bytes) to a file, or compares two dumps (byte flags and dwords that
differ). Read-only. Usage: appdump.py save FILE [SIZEHEX] | appdump.py diff A B"""
import struct, sys
import os; sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "test"))  # wtree.py
if sys.argv[1] == "diff":
    a = open(sys.argv[2], "rb").read(); b = open(sys.argv[3], "rb").read()
    for off in range(0, min(len(a), len(b)), 4):
        if a[off:off + 4] != b[off:off + 4]:
            print("+%#05x %s -> %s" % (off, a[off:off + 4].hex(" "), b[off:off + 4].hex(" ")))
    sys.exit()
sys.argv = [sys.argv[0], "none"] + sys.argv[1:]
from wtree import *
open(sys.argv[3], "wb").write(rd(app, int(sys.argv[4], 16) if len(sys.argv) > 4 else 0xa00))
print("saved app %#x" % app)
