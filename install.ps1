# peggle-pad: installerer eller fjerner kontrollerstøtten i Peggle Deluxe og Peggle Nights (Steam).
#
#   install.cmd                  installer (dobbeltklikk)
#   install.cmd -Uninstall       fjern igjen
#   powershell -ExecutionPolicy Bypass -File install.ps1 [-Uninstall] [-Force] [-NoPause]
#
# -Force: skriv over en fremmed wsock32.dll uten å spørre (den blir lagt til side som wsock32.dll.peggle-pad-backup).
# Endrer aldri spillets egne filer. Rører bare wsock32.dll, peggle-pad.ini og peggle-pad.log i spillmappen,
# og (ved avinstallering) ScreenMode og WaitForVSync i spillets registernøkkel.
param([switch]$Uninstall, [switch]$Force, [switch]$NoPause)

$ErrorActionPreference = 'Stop'
$games = @(
    @{ name = 'Peggle Deluxe'; id = 3480; dir = 'Peggle Deluxe'; exe = 'Peggle.exe';       key = 'Peggle';       proc = 'Peggle' },
    @{ name = 'Peggle Nights'; id = 3540; dir = 'Peggle Nights'; exe = 'PeggleNights.exe'; key = 'PeggleNights'; proc = 'PeggleNights' }
)

function Say($t, $c = 'Gray') { Write-Host $t -ForegroundColor $c }
function Done($code) {
    if (-not $NoPause) { Write-Host ''; Read-Host 'Trykk Enter for å lukke' | Out-Null }
    exit $code
}

# Er fila vår? Produktnavnet i versjonsressursen er «peggle-pad».
function Test-Ours($path) {
    try { return (Get-Item $path).VersionInfo.ProductName -eq 'peggle-pad' } catch { return $false }
}
function Get-Ver($path) {
    try { return (Get-Item $path).VersionInfo.FileVersion } catch { return '?' }
}

# Steam-bibliotekene: Steam-mappen fra registeret, og alle «path» i libraryfolders.vdf.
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

# Spillmappen: installdir fra appmanifest_<id>.acf, ellers standardnavnet.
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

# Husk spillets egne verdier før vi har vært der (DLL-en gjør det samme ved første start).
# 0xffffffff betyr at verdien ikke fantes.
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
            Say "    ${v}: fjernet (fantes ikke før)"
        } else {
            if (-not (Test-Path $steam)) { New-Item $steam -Force | Out-Null }
            New-ItemProperty $steam -Name $v -PropertyType DWord -Value $val -Force | Out-Null
            Say "    $v satt tilbake til $val"
        }
    }
    Remove-Item $ours -Recurse -Force
    $top = 'HKCU:\Software\peggle-pad'
    if ((Test-Path $top) -and -not (Get-ChildItem $top) -and -not (Get-Item $top).Property) { Remove-Item $top -Force }
}

# ---------------------------------------------------------------------------------------------

Say ''
Say 'peggle-pad: kontroller i Peggle Deluxe og Peggle Nights' White
Say ''

$src = Join-Path $PSScriptRoot 'wsock32.dll'
if (-not (Test-Path $src)) { $src = Join-Path $PSScriptRoot 'dist\wsock32.dll' }
if (-not $Uninstall) {
    if (-not (Test-Path $src) -or -not (Test-Ours $src)) {
        Say 'Fant ikke peggle-pad sin wsock32.dll ved siden av installasjonsfila (eller i dist\).' Red
        Done 1
    }
    Say "Versjon: $(Get-Ver $src)"
}

$libs = @(Get-SteamLibraries)
if (-not $libs) { Say 'Fant ikke Steam på denne maskinen.' Red; Done 1 }

$found = 0; $failed = 0; $skipped = 0
foreach ($g in $games) {
    $dir = Find-Game $g $libs
    if (-not $dir) { Say "$($g.name): ikke installert, hopper over." DarkGray; continue }
    $found++
    Say "$($g.name): $dir" White
    if (Test-Running $g) {
        Say "    Spillet kjører. Lukk det og prøv igjen." Yellow
        $failed++; continue
    }
    $dll = Join-Path $dir 'wsock32.dll'
    $ini = Join-Path $dir 'peggle-pad.ini'
    $log = Join-Path $dir 'peggle-pad.log'

    if ($Uninstall) {
        if (Test-Path $dll) {
            if (Test-Ours $dll) { Remove-Item $dll -Force; Say '    wsock32.dll fjernet' Green }
            else { Say '    wsock32.dll er ikke fra peggle-pad, lar den være' Yellow }
        } else { Say '    ingen wsock32.dll' DarkGray }
        $bak = "$dll.peggle-pad-backup"
        if ((Test-Path $bak) -and -not (Test-Path $dll)) { Move-Item $bak $dll; Say '    den gamle wsock32.dll er lagt tilbake' Green }
        foreach ($f in $ini, $log) { if (Test-Path $f) { Remove-Item $f -Force; Say "    $(Split-Path $f -Leaf) fjernet" Green } }
        Restore-Originals $g
        continue
    }

    if ((Test-Path $dll) -and -not (Test-Ours $dll)) {
        Say '    Det ligger allerede en wsock32.dll her som ikke er fra peggle-pad' Yellow
        Say '    (kanskje en annen modd). Den blir lagt til side som wsock32.dll.peggle-pad-backup.' Yellow
        if (-not $Force) {
            $a = Read-Host '    Erstatte den? (j/n)'
            if ($a -notmatch '^[jJyY]') { Say '    Hoppet over.' Yellow; $skipped++; continue }
        }
        Move-Item $dll "$dll.peggle-pad-backup" -Force
    }
    $old = if (Test-Path $dll) { Get-Ver $dll } else { $null }
    try {
        Save-Originals $g
        Copy-Item $src $dll -Force
    } catch {
        Say "    Klarte ikke å kopiere: $($_.Exception.Message)" Red
        $failed++; continue
    }
    if ($old) { Say "    oppdatert ($old -> $(Get-Ver $dll))" Green } else { Say '    installert' Green }
}

Say ''
if (-not $found) { Say 'Fant verken Peggle Deluxe eller Peggle Nights i Steam-bibliotekene.' Red; Done 1 }
if ($failed) { Say 'Ikke alt gikk. Se over.' Yellow; Done 1 }
if ($skipped) { Say 'Et spill ble hoppet over (se over). Kjør installasjonen igjen og svar j for å ta det med.' Yellow }
if ($Uninstall) {
    Say 'Ferdig. Spillene er som før.' Green
} else {
    Say 'Ferdig. Start spillet fra Steam som vanlig, med kontrolleren koblet til.' Green
    Say 'Innstillinger: peggle-pad.ini i spillmappen (lages ved første start).'
    Say 'Fjerne igjen: install.cmd -Uninstall'
}
Done 0
