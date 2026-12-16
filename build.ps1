# Bygger build\wsock32.dll (32-bit) paa Windows uten MSYS2, med zig som C-kompilator.
# Foerste gang lages .venv med ziglang, pefile og capstone.
# Bruk: .\build.ps1            bygger
#       .\build.ps1 -Install   bygger og kopierer til Peggle Deluxe-mappen (spillet maa vaere lukket)
param([switch]$Install, [string]$GameDir = 'D:\SteamLibrary\steamapps\common\Peggle Deluxe')
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
if (-not (Test-Path .venv)) {
    py -3 -m venv .venv
    .\.venv\Scripts\python.exe -m pip install -q --disable-pip-version-check ziglang pefile capstone
}
New-Item -ItemType Directory -Force build | Out-Null
.\.venv\Scripts\python.exe -m ziglang cc -target x86-windows-gnu -O2 -Wall -Wextra -shared -s -o build\wsock32.dll src\pad.c src\version.rc src\wsock32.def -lgdi32 -ladvapi32 -ldxguid -luuid
if ($LASTEXITCODE -ne 0) { throw "bygging feilet" }
"bygd: build\wsock32.dll"
if ($Install) { Copy-Item build\wsock32.dll $GameDir -Force; "kopiert til $GameDir" }
