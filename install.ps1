# peggle-pad installer for Windows. install.cmd starts this script.
#
# What it does, in plain words:
#   1. Finds your Steam libraries: Steam's folder from the registry, and the extra library folders
#      listed in steamapps\libraryfolders.vdf.
#   2. For Peggle Deluxe and Peggle Nights, if installed: copies wsock32.dll next to Peggle.exe or
#      PeggleNights.exe. It skips a game that is running.
#   3. If another mod's wsock32.dll is already there, it asks first, then renames that one to
#      wsock32.dll.peggle-pad-backup.
#   4. Writes down the game's own ScreenMode and WaitForVSync values (HKCU\Software\peggle-pad),
#      so -Uninstall can put them back.
# It never changes the game's own files and never downloads anything.
#
# -Uninstall does it backwards: removes wsock32.dll, peggle-pad.ini and peggle-pad.log, puts back a renamed
# wsock32.dll, and sets ScreenMode and WaitForVSync back to what they were.
#
#   install.cmd                  install (double-click)
#   install.cmd -Uninstall       remove again
#   powershell -ExecutionPolicy Bypass -File install.ps1 [-Uninstall] [-Force] [-NoPause]
#
# -Force: replace another mod's wsock32.dll without asking. -NoPause: don't wait for Enter at the end.
param([switch]$Uninstall, [switch]$Force, [switch]$NoPause)

$ErrorActionPreference = 'Stop'
$games = @(
    @{ name = 'Peggle Deluxe'; id = 3480; dir = 'Peggle Deluxe'; exe = 'Peggle.exe';       key = 'Peggle';       proc = 'Peggle' },
    @{ name = 'Peggle Nights'; id = 3540; dir = 'Peggle Nights'; exe = 'PeggleNights.exe'; key = 'PeggleNights'; proc = 'PeggleNights' }
)

function Say($t, $c = 'Gray') { Write-Host $t -ForegroundColor $c }
function Done($code) {
    if (-not $NoPause) { Write-Host ''; Read-Host 'Press Enter to close' | Out-Null }
    exit $code
}

# Is the file ours? The product name in the version resource is "peggle-pad".
function Test-Ours($path) {
    try { return (Get-Item $path).VersionInfo.ProductName -eq 'peggle-pad' } catch { return $false }
}
function Get-Ver($path) {
    try { return (Get-Item $path).VersionInfo.FileVersion } catch { return '?' }
}

# Steam libraries: the Steam folder from the registry, and every "path" in libraryfolders.vdf.
function Get-SteamLibraries {
    $roots = @()
    foreach ($k in 'HKCU:\Software\Valve\Steam', 'HKLM:\SOFTWARE\WOW6432Node\Valve\Steam', 'HKLM:\SOFTWARE\Valve\Steam') {
        try {
            $p = Get-ItemProperty $k -ErrorAction Stop
            if ($p.SteamPath) { $roots += ($p.SteamPath -replace '/', '\') }
            if ($p.InstallPath) { $roots += $p.InstallPath }
        } catch {}
    }
    $libs = @()
    foreach ($r in ($roots | Select-Object -Unique)) {
        if (-not (Test-Path $r)) { continue }
        $libs += $r
        $vdf = Join-Path $r 'steamapps\libraryfolders.vdf'
        if (Test-Path $vdf) {
            foreach ($m in [regex]::Matches((Get-Content $vdf -Raw), '"path"\s+"([^"]+)"')) {
                $libs += ($m.Groups[1].Value -replace '\\\\', '\')
            }
        }
    }
    $libs | Where-Object { Test-Path $_ } | ForEach-Object { (Resolve-Path $_).Path.TrimEnd('\') } | Sort-Object -Unique
}

# Game folder: installdir from appmanifest_<id>.acf, otherwise the default name.
function Find-Game($g, $libs) {
    foreach ($l in $libs) {
        $dir = Join-Path $l "steamapps\common\$($g.dir)"
        $acf = Join-Path $l "steamapps\appmanifest_$($g.id).acf"
        if (Test-Path $acf) {
            $m = [regex]::Match((Get-Content $acf -Raw), '"installdir"\s+"([^"]+)"')
            if ($m.Success) { $dir = Join-Path $l "steamapps\common\$($m.Groups[1].Value)" }
        }
        if (Test-Path (Join-Path $dir $g.exe)) { return $dir }
    }
    return $null
}

function Test-Running($g) {
    $p = Get-Process -Name $g.proc, 'popcapgame1' -ErrorAction SilentlyContinue
    return [bool]$p
}

# Remember the game's own values before we touch them (the DLL does the same on first start).
# 0xffffffff means the value did not exist.
function Save-Originals($g) {
    $ours = "HKCU:\Software\peggle-pad\$($g.key)"
    if (-not (Test-Path $ours)) { New-Item $ours -Force | Out-Null }
    $steam = "HKCU:\Software\Steam\$($g.key)"
    foreach ($v in 'ScreenMode', 'WaitForVSync') {
        $have = (Get-ItemProperty $ours -Name "Orig$v" -ErrorAction SilentlyContinue)
        if ($null -ne $have) { continue }
        $val = $null
        try { $val = (Get-ItemProperty $steam -Name $v -ErrorAction Stop).$v } catch {}
        if ($null -eq $val) { $val = -1 }
        New-ItemProperty $ours -Name "Orig$v" -PropertyType DWord -Value ([int]$val) -Force | Out-Null
    }
}

function Restore-Originals($g) {
    $ours = "HKCU:\Software\peggle-pad\$($g.key)"
    if (-not (Test-Path $ours)) { return }
    $steam = "HKCU:\Software\Steam\$($g.key)"
    foreach ($v in 'ScreenMode', 'WaitForVSync') {
        $o = Get-ItemProperty $ours -Name "Orig$v" -ErrorAction SilentlyContinue
        if ($null -eq $o) { continue }
        $val = [int64]($o."Orig$v")
        if ($val -eq -1 -or $val -eq 4294967295) {
            if (Test-Path $steam) { Remove-ItemProperty $steam -Name $v -ErrorAction SilentlyContinue }
            Say "    ${v}: removed (did not exist before)"
        } else {
            if (-not (Test-Path $steam)) { New-Item $steam -Force | Out-Null }
            New-ItemProperty $steam -Name $v -PropertyType DWord -Value $val -Force | Out-Null
            Say "    $v set back to $val"
        }
    }
    Remove-Item $ours -Recurse -Force
    $top = 'HKCU:\Software\peggle-pad'
    if ((Test-Path $top) -and -not (Get-ChildItem $top) -and -not (Get-Item $top).Property) { Remove-Item $top -Force }
}

# ---------------------------------------------------------------------------------------------

Say ''
Say 'peggle-pad: controller support for Peggle Deluxe and Peggle Nights' White
Say ''

$src = Join-Path $PSScriptRoot 'wsock32.dll'
if (-not (Test-Path $src)) { $src = Join-Path $PSScriptRoot 'dist\wsock32.dll' }
if (-not $Uninstall) {
    if (-not (Test-Path $src) -or -not (Test-Ours $src)) {
        Say 'Could not find peggle-pad''s wsock32.dll next to the installer (or in dist\).' Red
        Done 1
    }
    Say "Version: $(Get-Ver $src)"
}

$libs = @(Get-SteamLibraries)
if (-not $libs) { Say 'Could not find Steam on this computer.' Red; Done 1 }

$found = 0; $failed = 0; $skipped = 0
foreach ($g in $games) {
    $dir = Find-Game $g $libs
    if (-not $dir) { Say "$($g.name): not installed, skipping." DarkGray; continue }
    $found++
    Say "$($g.name): $dir" White
    if (Test-Running $g) {
        Say "    The game is running. Close it and try again." Yellow
        $failed++; continue
    }
    $dll = Join-Path $dir 'wsock32.dll'
    $ini = Join-Path $dir 'peggle-pad.ini'
    $log = Join-Path $dir 'peggle-pad.log'

    if ($Uninstall) {
        if (Test-Path $dll) {
            if (Test-Ours $dll) { Remove-Item $dll -Force; Say '    wsock32.dll removed' Green }
            else { Say '    wsock32.dll is not from peggle-pad, leaving it alone' Yellow }
        } else { Say '    no wsock32.dll' DarkGray }
        $bak = "$dll.peggle-pad-backup"
        if ((Test-Path $bak) -and -not (Test-Path $dll)) { Move-Item $bak $dll; Say '    the previous wsock32.dll is back' Green }
        foreach ($f in $ini, $log) { if (Test-Path $f) { Remove-Item $f -Force; Say "    $(Split-Path $f -Leaf) removed" Green } }
        Restore-Originals $g
        continue
    }

    if ((Test-Path $dll) -and -not (Test-Ours $dll)) {
        Say '    There is already a wsock32.dll here that is not from peggle-pad' Yellow
        Say '    (maybe another mod). It will be kept as wsock32.dll.peggle-pad-backup.' Yellow
        if (-not $Force) {
            $a = Read-Host '    Replace it? (y/n)'
            if ($a -notmatch '^[jJyY]') { Say '    Skipped.' Yellow; $skipped++; continue }
        }
        Move-Item $dll "$dll.peggle-pad-backup" -Force
    }
    $old = if (Test-Path $dll) { Get-Ver $dll } else { $null }
    try {
        Save-Originals $g
        Copy-Item $src $dll -Force
    } catch {
        Say "    Could not copy: $($_.Exception.Message)" Red
        $failed++; continue
    }
    if ($old) { Say "    updated ($old -> $(Get-Ver $dll))" Green } else { Say '    installed' Green }
}

Say ''
if (-not $found) { Say 'Found neither Peggle Deluxe nor Peggle Nights in your Steam libraries.' Red; Done 1 }
if ($failed) { Say 'Not everything worked. See above.' Yellow; Done 1 }
if ($skipped) { Say 'A game was skipped (see above). Run the installer again and answer y to include it.' Yellow }
if ($Uninstall) {
    Say 'Done. The games are as before.' Green
} else {
    Say 'Done. Start the game from Steam as usual, with the controller connected.' Green
    Say 'Settings: peggle-pad.ini in the game folder (written on first start).'
    Say 'To remove: install.cmd -Uninstall'
}
Done 0
