# Builds build\wsock32.dll (32-bit) on Windows without MSYS2, with zig as the C compiler.
# The first run makes a local .venv with ziglang, pefile and capstone.
#   .\build.ps1                                   build
#   .\build.ps1 -Install -GameDir '<game folder>' build and copy into a game folder (close the game first)
param([switch]$Install, [string]$GameDir)
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
if ($Install -and -not $GameDir) { throw "-Install needs -GameDir, for example 'C:\Program Files (x86)\Steam\steamapps\common\Peggle Deluxe'" }
if (-not (Test-Path .venv)) {
    py -3 -m venv .venv
    .\.venv\Scripts\python.exe -m pip install -q --disable-pip-version-check ziglang pefile capstone
}
New-Item -ItemType Directory -Force build | Out-Null
.\.venv\Scripts\python.exe -m ziglang cc -target x86-windows-gnu -O2 -Wall -Wextra -shared -s -o build\wsock32.dll src\pad.c src\version.rc src\wsock32.def -lgdi32 -ladvapi32 -ldxguid -luuid
if ($LASTEXITCODE -ne 0) { throw "build failed" }
"built: build\wsock32.dll"
if ($Install) { Copy-Item build\wsock32.dll $GameDir -Force; "copied to $GameDir" }
