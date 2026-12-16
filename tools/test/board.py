"""Board state helpers (read-only). Usage:
  board.py addr                 print the Board object address
  board.py watch SEC [SIZE]     sample the Board object every 50 ms and print dwords that change
                                between "idle" and "ball in play" patterns (for finding fields)
  board.py shot SEC OFF         print time from now until dword Board+OFF goes back to its first value
"""
import struct, sys, time
cmd = sys.argv[1:] or ["addr"]
sys.argv = [sys.argv[0], "none"]
from wtree import *

# Fields that differ between the games (GAME comes from the window title, see wtree.py)
#   ball in play: Deluxe 1.01 Board+0x1a4 (dword 1), Nights Board+0x774 (dword > 0, balls on the board;
#                 it drops back about 0.7 s before the shot's score is added)
#   LogicMgr: found by its class name (Deluxe Board+0x154, Nights Board+0x720)
#   orange pegs left: LogicMgr+0x360 (Deluxe), LogicMgr+0x414 (Nights)
ORANGE_LEFT = 0x414 if GAME == "nights" else 0x360

def ball_in_play(b):
    if GAME == "nights":
        v = r32(b + 0x774)
        return bool(v and 0 < v < 10)
    return r32(b + 0x1a4) == 1

def logic_mgr(b):
    for off in range(0, 0x1000, 4):
        v = r32(b + off)
        if v and v > 0x10000 and cls(v) == "LogicMgr@Sexy": return v
    return None

def find_board():
    wm = r32(app + 0x320)
    def walk(wd, depth):
        if cls(wd) == "Board@Sexy": return wd
        if depth > 4: return None
        for c in (list_at(wd, 8) or []):
            r = walk(c, depth + 1)
            if r: return r
        return None
    for c in (list_at(wm, 8) or []):
        r = walk(c, 0)
        if r: return r
    return None

b = find_board()
if cmd[0] == "addr":
    print(hex(b) if b else "no board")
elif cmd[0] == "watch":
    secs = float(cmd[1]); size = int(cmd[2], 16) if len(cmd) > 2 else 0x2000
    t0 = time.time(); samples = []
    while time.time() - t0 < secs:
        d = rd(b, size)
        if d: samples.append((time.time() - t0, d))
        time.sleep(0.05)
    n = size // 4
    for off in range(n):
        vals = [struct.unpack_from("<i", d, off * 4)[0] for _, d in samples]
        distinct = sorted(set(vals))
        if 1 < len(distinct) <= 4 and all(abs(v) < 100000 for v in distinct):
            # compress runs
            runs = []; last = None
            for (t, _), v in zip(samples, vals):
                if v != last: runs.append(f"{t:.2f}:{v}"); last = v
            if len(runs) <= 8: print(f"+{off*4:#06x}", " ".join(runs))
elif cmd[0] == "shot":
    secs = float(cmd[1]); off = int(cmd[2], 16)
    first = r32(b + off); t0 = time.time(); changed = None
    while time.time() - t0 < secs:
        v = r32(b + off)
        if changed is None and v != first: changed = time.time() - t0
        if changed is not None and v == first:
            print(f"left at {changed:.2f}s, back at {time.time() - t0:.2f}s, in play {time.time() - t0 - changed:.2f}s"); break
        time.sleep(0.01)
    else: print("no full cycle", changed)
