"""Explore the widget tree of the running game (read-only). Usage: wtree.py [app|tree|raw ADDR N]"""
import ctypes, struct, sys
from ctypes import wintypes as w
k = ctypes.WinDLL("kernel32", use_last_error=True); u = ctypes.WinDLL("user32", use_last_error=True)
u.FindWindowW.restype = w.HWND; u.GetWindowLongPtrW.restype = ctypes.c_longlong; u.GetWindowLongPtrW.argtypes = [w.HWND, ctypes.c_int]
k.OpenProcess.restype = w.HANDLE
k.ReadProcessMemory.argtypes = [w.HANDLE, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
hwnd = u.FindWindowW("MainWindow", None); pid = w.DWORD(); u.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
_title = ctypes.create_unicode_buffer(128); u.GetWindowTextW(hwnd, _title, 128)
GAME = "nights" if "Nights" in _title.value else "deluxe"   # which game is running (by window title)
hp = k.OpenProcess(0x0410, False, pid.value)
def rd(a, n):
    b = ctypes.create_string_buffer(n); got = ctypes.c_size_t()
    if not k.ReadProcessMemory(hp, a, b, n, ctypes.byref(got)) or got.value != n: return None
    return b.raw
def r32(a):
    b = rd(a, 4); return struct.unpack("<I", b)[0] if b else None
_names = {}
def cls(obj):
    vt = r32(obj) if obj and obj > 0x10000 else None
    if not vt or vt < 0x400000 or vt > 0x900000: return None
    if vt in _names: return _names[vt]
    n = None
    col = r32(vt - 4)
    if col and 0x400000 < col < 0x900000:
        td = r32(col + 12)
        if td and 0x400000 < td < 0x900000:
            s = rd(td + 8, 96)
            if s and s.startswith(b".?A"): n = s.split(b"\0")[0].decode("latin1")[4:].rstrip("@")
    _names[vt] = n; return n
app = u.GetWindowLongPtrW(hwnd, -21) & 0xffffffff
def dump_ptrs(obj, size):
    data = rd(obj, size)
    for off in range(0, size, 4):
        v = struct.unpack_from("<I", data, off)[0]; c = cls(v)
        if c: print(f"  +{off:#05x} -> {v:#x} {c}")
def raw(obj, size):
    data = rd(obj, size)
    for off in range(0, size, 4):
        v = struct.unpack_from("<I", data, off)[0]; c = cls(v)
        print(f"  +{off:#05x} {v:#010x} {v if v < 100000 else ''} {c or ''}")
def list_at(obj, off):
    """try to read std::list<Widget*> whose head pointer is at obj+off; returns values or None"""
    head = r32(obj + off)
    if not head or head < 0x10000: return None
    out = []; n = r32(head)
    for _ in range(500):
        if n is None or n < 0x10000: return None
        if n == head: return out
        v = r32(n + 8)
        if not cls(v): return None
        out.append(v); n = r32(n)
    return None
if __name__ == "__main__":
    cmd = sys.argv[1] if len(sys.argv) > 1 else "app"
    print(f"hwnd={hwnd:#x} pid={pid.value} app={app:#x} {cls(app)}")
    if cmd == "app": dump_ptrs(app, 0x900)
    elif cmd == "raw": raw(int(sys.argv[2], 16), int(sys.argv[3], 16))
    elif cmd == "lists":
        obj = int(sys.argv[2], 16)
        for off in range(0, 0x100, 4):
            l = list_at(obj, off)
            if l is not None: print(f"  list at +{off:#x}: {[(hex(v), cls(v)) for v in l]}")
