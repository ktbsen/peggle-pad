"""A virtual pad whose very first state already has a button down (the button is pressed right after the pad
is created, without the usual wait): tests that the first press after a controller connects is not lost.
Usage: vpad_first.py [button=a] [idle_seconds_after=1.5] [seconds_before_press=0]"""
import sys, time
import vgamepad as vg
B = vg.XUSB_BUTTON
names = dict(a=B.XUSB_GAMEPAD_A, b=B.XUSB_GAMEPAD_B, start=B.XUSB_GAMEPAD_START, back=B.XUSB_GAMEPAD_BACK)
btn = names[sys.argv[1] if len(sys.argv) > 1 else "a"]
pad = vg.VX360Gamepad()
time.sleep(float(sys.argv[3]) if len(sys.argv) > 3 else 0)
pad.press_button(btn); pad.update()
time.sleep(0.15)
pad.release_button(btn); pad.update()
time.sleep(float(sys.argv[2]) if len(sys.argv) > 2 else 1.5)
