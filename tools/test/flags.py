"""Frame pacing fields of the running game (read-only): app+0x5b4..0x5cb, DDInterface refresh fields,
and how fast the WidgetManager update counter (wm+0x28) runs. Usage: flags.py [seconds]"""
import struct, sys, time
sys.argv = [sys.argv[0], "none"] + sys.argv[1:]
from wtree import *
ddi = r32(app + 0x36c); wm = r32(app + 0x320)
b = lambda o: rd(app + o, 1)[0]
print("windowed(0x344)=%d forceFull(0x346)=%d vsyncUpdates(0x5b8)=%d vsyncBroken(0x5b9)=%d brokenCount(0x5bc)=%d "
      "waitForVSync(0x5c8)=%d softVSyncWait(0x5c9)=%d syncRefresh(0x5b4)=%d frameTime(0x454)=%d mult(0x490)=%.2f" % (
      b(0x344), b(0x346), b(0x5b8), b(0x5b9), r32(app+0x5bc), b(0x5c8), b(0x5c9), r32(app+0x5b4), r32(app+0x454),
      struct.unpack("<d", rd(app+0x490, 8))[0]))
print("ddi +0x8c..+0xc8:", [struct.unpack("<i", rd(ddi+o, 4))[0] for o in range(0x8c, 0xcc, 4)])
secs = float(sys.argv[2]) if len(sys.argv) > 2 else 3
c0 = r32(wm + 0x28); t0 = time.perf_counter(); time.sleep(secs); c1 = r32(wm + 0x28); t1 = time.perf_counter()
print("wm+0x28 updates/s: %.2f" % ((c1 - c0) / (t1 - t0)))
