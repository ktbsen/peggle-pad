"""Drive a virtual Xbox 360 pad. Args are steps:
  wait:SEC  btn:NAME:SEC  ls:X:Y:SEC  rs:X:Y:SEC  lt:V:SEC  rt:V:SEC  hold:NAME  rel:NAME
"""
import sys, time
import vgamepad as vg
B = vg.XUSB_BUTTON
names = dict(a=B.XUSB_GAMEPAD_A, b=B.XUSB_GAMEPAD_B, x=B.XUSB_GAMEPAD_X, y=B.XUSB_GAMEPAD_Y,
    lb=B.XUSB_GAMEPAD_LEFT_SHOULDER, rb=B.XUSB_GAMEPAD_RIGHT_SHOULDER, start=B.XUSB_GAMEPAD_START,
    back=B.XUSB_GAMEPAD_BACK, up=B.XUSB_GAMEPAD_DPAD_UP, down=B.XUSB_GAMEPAD_DPAD_DOWN,
    left=B.XUSB_GAMEPAD_DPAD_LEFT, right=B.XUSB_GAMEPAD_DPAD_RIGHT)
pad = vg.VX360Gamepad(); time.sleep(1.5)
for step in sys.argv[1:]:
    p = step.split(":"); k = p[0]
    if k == "wait": time.sleep(float(p[1]))
    elif k == "btn":
        pad.press_button(names[p[1]]); pad.update(); time.sleep(float(p[2])); pad.release_button(names[p[1]]); pad.update(); time.sleep(0.05)
    elif k == "hold": pad.press_button(names[p[1]]); pad.update()
    elif k == "rel": pad.release_button(names[p[1]]); pad.update()
    elif k in ("ls", "rs"):
        f = pad.left_joystick_float if k == "ls" else pad.right_joystick_float
        f(float(p[1]), float(p[2])); pad.update(); time.sleep(float(p[3]))
        if len(p) < 5: f(0, 0); pad.update(); time.sleep(0.05)
    elif k in ("lt", "rt"):
        f = pad.left_trigger_float if k == "lt" else pad.right_trigger_float
        f(float(p[1])); pad.update(); time.sleep(float(p[2])); f(0); pad.update(); time.sleep(0.05)
time.sleep(0.3)
