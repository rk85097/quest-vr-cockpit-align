# Supply a freshly extracted release. No MSFS, real registry or headset calls.
param([Parameter(Mandatory)][string]$ReleaseDir)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path -LiteralPath $ReleaseDir).Path
. (Join-Path $root 'setup\Setup.ps1')
$box = Join-Path $root ('test-' + [guid]::NewGuid().ToString('N'))
$program = Join-Path $box 'Local App Data\Programs\VRCockpitAlign\1.0'
$manifest = Join-Path $program 'layer.json'
$receipt = Join-Path $program 'barcode-install.json'
$loader = 'fake-loader'
$target = 'fake-target'
$reg = @{}
function Get-Setting($Key, $Name) { $reg["$Key|$Name"] }
function Set-Setting($Key, $Name, $Value, $Kind) { $reg["$Key|$Name"] = $Value }
function Remove-Setting($Key, $Name) { $reg.Remove("$Key|$Name") }
function Read-Host($Prompt) { if ($Prompt -like '*Also remove*') {return 'n'}; 'y' }
function Assert-Condition($Value, $Reason) { if (!$Value) { throw "Test failed: $Reason" } }
$env:LOCALAPPDATA=Join-Path $box 'Local App Data'
$env:APPDATA=Join-Path $box 'Roaming'
$gameDir=Join-Path $box 'Steam library\steamapps\common\Limitless'
$game=Join-Path $gameDir 'FlightSimulator2024.exe'
$comm=Join-Path $box 'Flight Sim\Community'
$cfg=Join-Path $env:APPDATA 'Microsoft Flight Simulator 2024'
foreach ($d in $comm,$gameDir,$cfg) { [IO.Directory]::CreateDirectory($d) | Out-Null }
[IO.File]::WriteAllText($game,'dummy')
[IO.File]::WriteAllText((Join-Path $cfg 'UserCfg.opt'), ('InstalledPackagesPath "' + (Split-Path -Parent $comm) + '"'))
function Find-Simulator { $game }
function Invoke-Quest { throw 'Unexpected USB access' }
function Install-Reader { return $true }
Initialize-Bundle
Assert-Condition ([IO.File]::Exists($adb)) 'adb path'
Assert-Condition ([IO.File]::Exists($apk)) 'APK path'
Assert-Condition ([IO.File]::Exists($layer)) 'layer path'
$expectedPanel=Join-Path $comm 'vr-cockpit-align-qr'
$existing=Join-Path $expectedPanel 'keep-me.txt'
$null=[IO.Directory]::CreateDirectory($expectedPanel)
[IO.File]::WriteAllText($existing,'unmanaged')
function Expect-Conflict($Pattern) {
    $rejected = $false
    try { Install-CockpitAlign } catch {
        if ($_.Exception.Message -notlike $Pattern) { throw }
        $rejected=$true
    }
    Assert-Condition $rejected 'expected setup refusal'
}
Expect-Conflict '*unmanaged*'
Assert-Condition ([IO.File]::ReadAllText($existing) -eq 'unmanaged') 'existing files'
[IO.File]::Delete($existing)
[IO.Directory]::Delete($expectedPanel,$false)
Install-CockpitAlign
$info=Read-Receipt
Assert-Condition ($info.sim -eq $game -and $info.panel -eq $expectedPanel) 'paths'
Assert-Condition ($reg["$target|Simulator"] -eq $game -and $reg["$loader|$manifest"] -eq 0) 'registration'
$lib=(Read-Document $manifest).api_layer.library_path
Assert-Condition ((Get-Digest $lib) -eq (Get-Digest $layer)) 'DLL hash'
$panelFile=Join-Path $expectedPanel 'manifest.json'
[IO.File]::Delete($panelFile)
Install-CockpitAlign
Assert-Condition ([IO.File]::Exists($panelFile)) 'repair'
[IO.File]::WriteAllText($panelFile,'modified')
[IO.File]::WriteAllText($existing,'extra')
Expect-Conflict '*changed outside*'
Uninstall-CockpitAlign
Assert-Condition ($reg.Count -eq 0 -and !(Test-Path -LiteralPath $receipt) -and !(Test-Path -LiteralPath $lib)) 'unregister'
Assert-Condition ([IO.File]::ReadAllText($panelFile) -eq 'modified' -and [IO.File]::Exists($existing)) 'modified files preserved'
[IO.File]::Delete($panelFile)
[IO.File]::Delete($existing)
[IO.Directory]::Delete($expectedPanel,$false)
Install-CockpitAlign
Uninstall-CockpitAlign
Assert-Condition (!(Test-Path -LiteralPath $expectedPanel) -and !(Test-Path -LiteralPath $program)) 'normal removal'
Assert-Condition (!(Get-ChildItem -LiteralPath (Join-Path $root 'runtime\tmp') -Filter 'panel-*')) 'clean scratch'
Write-Host 'Offline installation, repair, conflict and uninstall tests passed.'
