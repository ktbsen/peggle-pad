import struct, sys
sys.argv = [sys.argv[0], "none"] + sys.argv[1:]
from wtree import *
wm = r32(app + 0x320)
def info(wd):
    d = rd(wd, 0x60)
    x, y, wdt, h = struct.unpack_from("<iiii", d, 0x30)
    vis, mvis, dis, foc, down, over = struct.unpack_from("<6B", d, 0x54)
    return x, y, wdt, h, vis, mvis, dis, foc, down, over
def tree(wd, ox, oy, depth, maxd):
    x, y, wdt, h, vis, mvis, dis, foc, down, over = info(wd)
    ax, ay = ox + x, oy + y
    flags = ("V" if vis else "-") + ("M" if mvis else "-") + ("D" if dis else "-") + ("F" if foc else "-") + ("O" if over else "-")
    lab = ""
    c = cls(wd) or ""
    off = 0x90 if "Button" in c else 0xf4 if "Checkbox" in c else 0
    if off:
        s = rd(wd + off, 24)
        if s:
            ln, cap = struct.unpack_from("<II", s, 16)
            if 0 < ln <= cap and ln < 200:
                raw = s[:ln] if cap < 16 else rd(struct.unpack_from("<I", s, 0)[0], ln)
                if raw: lab = " '" + raw.decode("latin1") + "'"
    print(f"{'  '*depth}{c} {wd:#x} abs=({ax},{ay}) {wdt}x{h} {flags}{lab}")
    if depth >= maxd: return
    for c in (list_at(wd, 8) or []): tree(c, ax, ay, depth + 1, maxd)
d = rd(wm, 0x100)
print("focus=%s lastdown=%s over=%s modal=%s" % tuple((hex(v), cls(v)) for v in struct.unpack_from("<4I", d, 0x88)))
print("mouse dest", struct.unpack_from("<4i", d, 0xbc), "src", struct.unpack_from("<4i", d, 0xcc), "last", struct.unpack_from("<2i", d, 0xe0))
print("app mouse-in flag (app+0x4cc):", rd(app + 0x4cc, 1)[0])
for c in (list_at(wm, 8) or []): tree(c, 0, 0, 0, int(sys.argv[2]) if len(sys.argv) > 2 else 6)
