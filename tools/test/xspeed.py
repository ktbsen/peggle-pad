"""Does holding X speed the ball up? Fires (A), then samples the Board while the ball is in play,
with X released and held in turn, and prints the growth rate of the Board's steadily growing counters
per phase. Also prints how long the ball was in play (Board+0x1a4 is 1 while a ball is in play).
  xspeed.py ORDER   ORDER e.g. "nx" = 1.5 s without X, then 1.5 s with X ("xn" the other way round)
The game must be in the foreground (f.ps1 with no steps, or run after it)."""
import struct, sys, time, io, contextlib
order = sys.argv[1] if len(sys.argv) > 1 else "nx"
sys.argv = [sys.argv[0], "addr"]
with contextlib.redirect_stdout(io.StringIO()):
    import board
import vgamepad as vg
b = board.b; size = 0x400
pad = vg.VX360Gamepad(); time.sleep(1.5)
X = vg.XUSB_BUTTON.XUSB_GAMEPAD_X; A = vg.XUSB_BUTTON.XUSB_GAMEPAD_A
pad.press_button(A); pad.update(); time.sleep(0.1); pad.release_button(A); pad.update()
t_shot = time.time()
while board.r32(b + 0x1a4) != 1 and time.time() - t_shot < 3: time.sleep(0.005)
t_in = time.time()
time.sleep(0.4)
phases = []
for ph in order:
    if ph == "x": pad.press_button(X)
    else: pad.release_button(X)
    pad.update(); time.sleep(0.1)
    s = []
    t0 = time.time()
    while time.time() - t0 < 1.5:
        s.append((time.time(), board.rd(b, size))); time.sleep(0.02)
    phases.append((ph, s))
pad.release_button(X); pad.update()
while board.r32(b + 0x1a4) == 1 and time.time() - t_in < 30: time.sleep(0.005)
print(f"ball in play {time.time() - t_in:.2f} s (order {order})")
for off in range(0, size, 4):
    rates = []
    for ph, s in phases:
        v = [struct.unpack_from("<i", d, off)[0] for _, d in s]
        if not all(v[i] <= v[i + 1] for i in range(len(v) - 1)) or v[-1] - v[0] < 20: break
        rates.append(f"{'X held' if ph == 'x' else 'no X'} {(v[-1] - v[0]) / (s[-1][0] - s[0][0]):.1f}/s")
    else:
        print(f"Board+{off:#05x}: " + ", ".join(rates))
time.sleep(0.3)
