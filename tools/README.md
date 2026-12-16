# tools

Developer tools. Nothing here is needed to play.

- `gen_def.py` writes `src/wsock32.def` from Windows' own `wsock32.dll`, so names and ordinal numbers match.
- `extract_inner.py` pulls the real game exe out of the DRM shell (`Peggle.exe`) for study. Reading only.
- `dis.py` is a small disassembler for looking up addresses (`python -P tools/dis.py <exe> d <addr> <bytes>`).
- `test/` holds the scripts used to test peggle-pad without holding a controller: a virtual Xbox controller
  (`vpad.py` on Windows, `vpad_linux.py` on Linux/SteamOS), screenshot series, widget-tree dumps and small
  helpers that read or poke the running game. They were written for one test PC, so some have its Steam
  library path (`D:\SteamLibrary`) written in. Change it to yours.

How they are used is described (in Norwegian) in `CLAUDE.md`, under "Teste uten å holde kontrolleren".
