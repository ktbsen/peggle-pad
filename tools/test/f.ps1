# Test with the game in the foreground (needed for shooting: the game pauses without focus).
# Brings the game window to the front, drives a virtual Xbox pad (vpad.py steps), optionally dumps the
# widget tree and saves a screenshot to build\test\<shot>.png.
#   .\tools\test\f.ps1 -pad 'btn:a:0.1','wait:2.5' -shot name [-crop] [-w 1200] [-tree] [-at sec]
# -at: run the pad steps in the background and take the shot that many seconds after they start, while the
#      virtual pad is still connected (the controller UI hides when the pad goes away). End the steps with a wait.
param([string]$shot, [string[]]$pad, [switch]$tree, [int]$w = 1200, [switch]$crop, [double]$at = 0)
$sp = $PSScriptRoot; $root = Resolve-Path "$PSScriptRoot\..\.."; $py = "$root\.venv\Scripts\python.exe"
$out = "$root\build\test"; New-Item -ItemType Directory -Force $out | Out-Null
Add-Type -Path "$sp\U.cs" -ReferencedAssemblies System.Drawing; [void][U]::SetProcessDPIAware()
$h = [U]::FindWindowW("MainWindow", [NullString]::Value)
if ([U]::GetForegroundWindow() -ne $h) { [void][U]::SetForegroundWindow($h); Start-Sleep -Milliseconds 400 }
"foreground: $([U]::GetForegroundWindow() -eq $h)"
$bg = $null
if ($pad -and $at -gt 0) { $bg = Start-Process $py -ArgumentList (@("$sp\vpad.py") + $pad) -NoNewWindow -PassThru; Start-Sleep -Milliseconds ([int]($at * 1000)) }
elseif ($pad) { & $py "$sp\vpad.py" @pad }
$r = New-Object U+RECT; [void][U]::GetWindowRect($h,[ref]$r)
if ($tree) { & $py "$sp\tree.py" }
if ($shot) { if ($crop) { $pw = [int](($r.b-$r.t)*4/3); [U]::Shot("$out\$shot.png", $r.l + (($r.r-$r.l)-$pw)/2, $r.t, $pw, $r.b-$r.t, $w) } else { [U]::Shot("$out\$shot.png", $r.l, $r.t, $r.r-$r.l, $r.b-$r.t, $w) } }
if ($bg) { $bg.WaitForExit() }
