"""Rates of the Board's counters: rate.py SEC -> for each dword that grows steadily, its growth per second
in each half of the sample period (use with X released in one half and held in the other)."""
import struct, sys, time
secs = float(sys.argv[1]); sys.argv = [sys.argv[0], "addr"]
import io, contextlib
with contextlib.redirect_stdout(io.StringIO()):
    import board
b = board.b
size = 0x2000; s = []
t0 = time.time()
while time.time() - t0 < secs:
    s.append((time.time() - t0, board.rd(b, size))); time.sleep(0.05)
half = len(s) // 2
for off in range(0, size, 4):
    v = [struct.unpack_from("<i", d, off)[0] for _, d in s]
    if all(v[i] <= v[i + 1] for i in range(len(v) - 1)) and v[-1] - v[0] > 50 and v[-1] - v[0] < 100000:
        r1 = (v[half] - v[0]) / (s[half][0] - s[0][0]); r2 = (v[-1] - v[half]) / (s[-1][0] - s[half][0])
        print(f"+{off:#06x} first half {r1:.1f}/s, second half {r2:.1f}/s")
