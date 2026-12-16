# Test only: plays through Adventure levels with winlevel.ps1 (orange-peg cheat) and presses A on the
# end-of-level dialog, N times. Screenshots build\test\<prefix><i>.png, a line per level in build\test\<prefix>loop.txt.
param([int]$n = 5, [int]$start = 1, [string]$prefix = 'adv')
$t = $PSScriptRoot; $root = Resolve-Path "$t\..\.."; $py = "$root\.venv\Scripts\python.exe"
$out = "$root\build\test\${prefix}loop.txt"
for ($i = $start; $i -lt $start + $n; $i++) {
    $r = & "$t\winlevel.ps1" -shot ("{0}{1:d2}" -f $prefix, $i)
    $btn = ($r | Select-String "VM--O '([^']*)'" | Select -Last 1)
    $lab = if ($btn) { $btn.Matches[0].Groups[1].Value } else { '?' }
    $ok = [bool]($r | Select-String '^EndLevelDialog@Sexy .* VM')
    "{0:d2} {1} end={2} selected='{3}'" -f $i, (Get-Date -Format HH:mm:ss), $ok, $lab | Add-Content $out
    if (-not $ok) { "stopped: no end-of-level dialog" | Add-Content $out; break }
    & "$t\f.ps1" -pad 'btn:a:0.1','wait:3' | Out-Null
}
