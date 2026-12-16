# Closes the game, installs build\wsock32.dll and starts the game again through Steam (test helper).
#   .\tools\test\restart.ps1 [-game deluxe|nights] [-nocopy] [-user NAME]
# -user: sets CurUser in the game's registry key first (a killed game does not save the current player,
#        so the next start would otherwise come back with the previous one).
param([ValidateSet('deluxe', 'nights')][string]$game = 'deluxe', [switch]$nocopy, [string]$user)
$root = Resolve-Path "$PSScriptRoot\..\.."
$g = @{ deluxe = @{ dir = 'D:\SteamLibrary\steamapps\common\Peggle Deluxe'; id = 3480; key = 'HKCU:\Software\Steam\Peggle' }
        nights = @{ dir = 'D:\SteamLibrary\steamapps\common\Peggle Nights'; id = 3540; key = 'HKCU:\Software\Steam\PeggleNights' } }[$game]
Get-Process popcapgame1 -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep 4
if ($user) { Set-ItemProperty $g.key CurUser $user }
if (-not $nocopy) { Copy-Item "$root\build\wsock32.dll" $g.dir -Force }
Start-Process "steam://rungameid/$($g.id)"
Start-Sleep 10
"started $game"
