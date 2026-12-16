#!/usr/bin/env python3
"""Virtual Xbox 360 controller on Linux (uinput, python-evdev), for testing under Proton/gamescope.

    python3 vpad_linux.py step step ...

Steps (like vpad.py on Windows):
    wait:S           wait S seconds
    btn:NAME:S       press NAME for S seconds (a b x y lb rb start back up down left right)
    hold:NAME        press and keep holding
    rel:NAME         release
    ls:X:Y:S         left stick at X,Y (-1..1, y down positive) for S seconds, then centre
    lt:V:S           left trigger at V (0..1) for S seconds
    shot:NAME        screenshot of the TV through gamescope, to /tmp/pp-NAME.png
The device needs about 2 seconds before Wine sees it; the script waits that long first.
Needs write access to /dev/uinput (SteamOS/Bazzite give it to the logged-in user).
"""
import os
import subprocess
import sys
import time

from evdev import AbsInfo, UInput, ecodes as e

BTN = {
    "a": e.BTN_A, "b": e.BTN_B, "x": e.BTN_X, "y": e.BTN_Y,
    "lb": e.BTN_TL, "rb": e.BTN_TR, "start": e.BTN_START, "back": e.BTN_SELECT,
}
HAT = {"up": (e.ABS_HAT0Y, -1), "down": (e.ABS_HAT0Y, 1), "left": (e.ABS_HAT0X, -1), "right": (e.ABS_HAT0X, 1)}

stick = AbsInfo(value=0, min=-32768, max=32767, fuzz=16, flat=128, resolution=0)
trig = AbsInfo(value=0, min=0, max=255, fuzz=0, flat=0, resolution=0)
hat = AbsInfo(value=0, min=-1, max=1, fuzz=0, flat=0, resolution=0)
caps = {
    e.EV_KEY: list(BTN.values()) + [e.BTN_MODE, e.BTN_THUMBL, e.BTN_THUMBR],
    e.EV_ABS: [(e.ABS_X, stick), (e.ABS_Y, stick), (e.ABS_RX, stick), (e.ABS_RY, stick),
               (e.ABS_Z, trig), (e.ABS_RZ, trig), (e.ABS_HAT0X, hat), (e.ABS_HAT0Y, hat)],
}
pad = UInput(caps, name="Microsoft X-Box 360 pad", vendor=0x045E, product=0x028E, version=0x110, bustype=e.BUS_USB)


def press(name, down):
    if name in HAT:
        code, v = HAT[name]
        pad.write(e.EV_ABS, code, v if down else 0)
    else:
        pad.write(e.EV_KEY, BTN[name], 1 if down else 0)
    pad.syn()


def shot(name):
    env = dict(os.environ, WAYLAND_DISPLAY=os.environ.get("WAYLAND_DISPLAY", "gamescope-0"),
               XDG_RUNTIME_DIR=os.environ.get("XDG_RUNTIME_DIR", f"/run/user/{os.getuid()}"))
    path = f"/tmp/pp-{name}.png"
    subprocess.run(["gamescopectl", "screenshot", path], env=env, stdout=subprocess.DEVNULL)
    time.sleep(1.0)
    print("shot", path, flush=True)


try:
    time.sleep(2.0)
    for step in sys.argv[1:]:
        p = step.split(":")
        k = p[0]
        if k == "wait":
            time.sleep(float(p[1]))
        elif k == "btn":
            press(p[1], True); time.sleep(float(p[2]) if len(p) > 2 else 0.1); press(p[1], False)
            time.sleep(0.15)
        elif k == "hold":
            press(p[1], True)
        elif k == "rel":
            press(p[1], False)
        elif k == "ls":
            pad.write(e.EV_ABS, e.ABS_X, int(float(p[1]) * 32767))
            pad.write(e.EV_ABS, e.ABS_Y, int(float(p[2]) * 32767))
            pad.syn(); time.sleep(float(p[3]))
            pad.write(e.EV_ABS, e.ABS_X, 0); pad.write(e.EV_ABS, e.ABS_Y, 0); pad.syn()
        elif k == "lt":
            pad.write(e.EV_ABS, e.ABS_Z, int(float(p[1]) * 255)); pad.syn(); time.sleep(float(p[2]))
            pad.write(e.EV_ABS, e.ABS_Z, 0); pad.syn()
        elif k == "shot":
            shot(p[1])
        else:
            print("unknown step", step, file=sys.stderr)
finally:
    pad.close()
