"""Generate src/wsock32.def from the real 32-bit wsock32.dll (same names and ordinals,
every function forwarded to ws2_32, which has the same functions).

Usage: python -I tools/gen_def.py > src/wsock32.def
"""
import os
import pefile

sysdir = os.path.join(os.environ["WINDIR"], "SysWOW64")
real = pefile.PE(os.path.join(sysdir, "wsock32.dll"))
ws2 = pefile.PE(os.path.join(sysdir, "ws2_32.dll"))
ws2_names = {s.name.decode() for s in ws2.DIRECTORY_ENTRY_EXPORT.symbols if s.name}

print("LIBRARY wsock32.dll")
print("EXPORTS")
for s in sorted(real.DIRECTORY_ENTRY_EXPORT.symbols, key=lambda s: s.ordinal):
    if not s.name:
        continue
    name = s.name.decode()
    if name in ws2_names:
        print(f"    {name} = ws2_32.{name} @{s.ordinal}")
# our own marker: the installer and the log tell our wsock32.dll apart by it (and by the version resource)
print("    PegglePadVersion @3000")
