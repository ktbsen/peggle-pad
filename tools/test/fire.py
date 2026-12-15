"""Fires N balls with the virtual pad, holding X (speed) while each ball is in play, and waits for each
ball to finish (Board+0x1a4 is 1 while a ball is in play). fire.py N [aim_stick_x aim_secs]
Stops early when there is no board with a ball to shoot (e.g. a dialog came up)."""
import sys, time, io, contextlib
n = int(sys.argv[1]); ax = float(sys.argv[2]) if len(sys.argv) > 2 else 0; asec = float(sys.argv[3]) if len(sys.argv) > 3 else 0
sys.argv = [sys.argv[0], "addr"]
with contextlib.redirect_stdout(io.StringIO()):
    import board
import vgamepad as vg
B = vg.XUSB_BUTTON
pad = vg.VX360Gamepad(); time.sleep(1.5)
def tap(btn, t=0.1):
    pad.press_button(btn); pad.update(); time.sleep(t); pad.release_button(btn); pad.update(); time.sleep(0.05)
b = board.find_board()
for i in range(n):
    if ax and asec:
        pad.left_joystick_float(ax, 0); pad.update(); time.sleep(asec); pad.left_joystick_float(0, 0); pad.update()
    for attempt in range(4):   # the cannon may still be reloading, or a message is up
        tap(B.XUSB_GAMEPAD_A)
        t0 = time.time()
        while board.r32(b + 0x1a4) != 1 and time.time() - t0 < 2.5: time.sleep(0.01)
        if board.r32(b + 0x1a4) == 1: break
    if board.r32(b + 0x1a4) != 1:
        print(f"shot {i + 1}: no ball in play, stopping"); break
    pad.press_button(B.XUSB_GAMEPAD_X); pad.update()
    while board.r32(b + 0x1a4) == 1 and time.time() - t0 < 40: time.sleep(0.02)
    pad.release_button(B.XUSB_GAMEPAD_X); pad.update()
    print(f"shot {i + 1}: ball in play {time.time() - t0:.1f} s")
    time.sleep(1.0)
time.sleep(0.5)
