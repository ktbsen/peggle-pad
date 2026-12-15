# Closes the game, installs build\wsock32.dll and starts the game again through Steam (test helper).
$root = Resolve-Path "$PSScriptRoot\..\.."
Get-Process popcapgame1 -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep 4
Copy-Item "$root\build\wsock32.dll" 'D:\SteamLibrary\steamapps\common\Peggle Deluxe\' -Force
Start-Process 'steam://rungameid/3480'
Start-Sleep 10
"started"
