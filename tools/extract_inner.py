"""Extract the real game exe embedded in a PopCap-DRM-wrapped Peggle.exe (read-only).

Usage: python -I extract_inner.py <Peggle.exe> <out.exe>
Requires: pip install pefile
"""
import sys
import pefile

pe = pefile.PE(sys.argv[1])
data = pe.__data__
start = pe.get_overlay_data_start_offset()
assert data[start:start + 18] == b"!popcapdrmprotect!", "no PopCap DRM marker in overlay"
mz = data.find(b"MZ\x90\x00", start)
open(sys.argv[2], "wb").write(data[mz:])
inner = pefile.PE(sys.argv[2])
print(f"inner PE at file offset {mz:#x}, image base {inner.OPTIONAL_HEADER.ImageBase:#x}")
