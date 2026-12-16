# Sets keys in a game's peggle-pad.ini (test helper; the file stays in Windows-1252):
#   ini.ps1 -game deluxe Borderless=0 WindowWidth=1024        keys in [pad]
#   ini.ps1 -game nights debug.NoD3D11=1                       keys in another section: section.key
#   ini.ps1 -game deluxe -reset                                 deletes the ini (the DLL writes a default one)
param([ValidateSet('deluxe', 'nights')][string]$game = 'deluxe', [switch]$reset, [Parameter(ValueFromRemainingArguments)][string[]]$set)
$dir = @{ deluxe = 'D:\SteamLibrary\steamapps\common\Peggle Deluxe'; nights = 'D:\SteamLibrary\steamapps\common\Peggle Nights' }[$game]
$ini = "$dir\peggle-pad.ini"
if ($reset) { Remove-Item $ini -ErrorAction SilentlyContinue; "removed $ini"; return }
Add-Type -Namespace W -Name K -MemberDefinition '[DllImport("kernel32.dll", CharSet=CharSet.Ansi)] public static extern bool WritePrivateProfileString(string s, string k, string v, string f);'
foreach ($kv in $set) {
    $k, $v = $kv -split '=', 2; $sec = 'pad'
    if ($k -match '^(\w+)\.(\w+)$') { $sec = $matches[1]; $k = $matches[2] }
    [void][W.K]::WritePrivateProfileString($sec, $k, $(if ($v -eq '') { $null } else { $v }), $ini)
    "[$sec] $k=$v"
}
