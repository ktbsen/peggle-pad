"""Watches where the top-level widgets are (read-only) and prints every change with a time stamp, to see
how screens and dialogs slide in. Usage: watchpos.py [seconds]"""
import struct, sys, time
import os; sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "test"))  # wtree.py
sys.argv = [sys.argv[0], "none"] + sys.argv[1:]
from wtree import *
wm = r32(app + 0x320)
secs = float(sys.argv[2]) if len(sys.argv) > 2 else 5
t0 = time.perf_counter(); last = {}
while time.perf_counter() - t0 < secs:
    now = {}
    for w_ in (list_at(wm, 8) or []):
        d = rd(w_, 0x60)
        if not d: continue
        x, y, wd, h = struct.unpack_from("<iiii", d, 0x30)
        now[w_] = (cls(w_), x, y, wd, h, d[0x54])
    for k, v in now.items():
        if last.get(k) != v: print("%6.0f ms %08x %s at %d,%d %dx%d vis %d" % ((time.perf_counter() - t0) * 1000, k, *v))
    for k in last:
        if k not in now: print("%6.0f ms %08x gone" % ((time.perf_counter() - t0) * 1000, k))
    last = now
    time.sleep(0.01)
