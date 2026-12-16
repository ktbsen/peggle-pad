# Test only: gets through the level that is on screen. Presses A on dialogs until the board has the input,
# sets the orange-peg count to 1 (orange.py) and shoots with the pad until an end-of-level dialog shows.
# Ends with a screenshot of that dialog (build\test\<shot>.png).
param([string]$shot = 'winlevel')
$root = Resolve-Path "$PSScriptRoot\..\.."; $py = "$root\.venv\Scripts\python.exe"; $t = $PSScriptRoot
function Tree { & $py "$t\tree.py" 1 }
for ($i = 0; $i -lt 6; $i++) {
    $tr = Tree
    if (($tr | Select-String "focus=\('0x[0-9a-f]+', 'Board@Sexy'\)") -and -not ($tr | Select-String '^\S+Dialog@Sexy .* VM')) { break }
    & "$t\f.ps1" -pad 'btn:a:0.1','wait:2.5' | Out-Null
}
& $py "$t\orange.py" 1
$aims = '-0.6','0.6','-0.3','0.3','-0.8','0.8','-0.45','0.45','-0.15','0.15','-0.7','0.7'
foreach ($a in $aims) {
    & "$t\f.ps1" -pad "ls:${a}:0:0.25",'btn:a:0.1','hold:x','wait:8','rel:x','wait:6' | Out-Null
    $tr = Tree
    if ($tr | Select-String '^EndLevelDialog@Sexy .* VM') { break }
    & $py "$t\orange.py" 1 | Out-Null
}
& "$t\f.ps1" -pad 'wait:1.5' -at 2.6 -shot $shot -w 1200 -tree
