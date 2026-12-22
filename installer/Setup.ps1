# Windows PowerShell 5.1, per-user installation. This script lives next to bundle.json.
[CmdletBinding()]
param([ValidateSet('Install','Uninstall')][string]$Action = 'Install')
$ErrorActionPreference = 'Stop'
$homeDir = Split-Path -Parent $PSScriptRoot
$exe = Join-Path $homeDir 'Barcode Cockpit Align.exe'
$program = Join-Path $env:LOCALAPPDATA 'Programs\VRCockpitAlign\1.0'
$receipt = Join-Path $program 'barcode-install.json'
$manifest = Join-Path $program 'layer.json'
$loader = 'HKCU:\SOFTWARE\Khronos\OpenXR\1\ApiLayers\Implicit'
$target = 'HKCU:\Software\VRCockpitAlign'
$package = 'local.cockpitalign.qrtest'
$panelName = 'vr-cockpit-align-qr'
$layerName = 'XR_APILAYER_NOVENDOR_vr_cockpit_align'

function Read-Document($Path) {
    Get-Content -LiteralPath $Path -Raw -Encoding UTF8 | ConvertFrom-Json
}

function Write-Document($Path, $Object) {
    $text = ConvertTo-Json -InputObject $Object -Depth 6
    $tmp = "$Path.$([guid]::NewGuid().ToString('N')).tmp"
    [IO.File]::WriteAllText($tmp, $text, [Text.UTF8Encoding]::new($false))
    if ([IO.File]::Exists($Path)) { [IO.File]::Replace($tmp, $Path, [NullString]::Value) }
    else { [IO.File]::Move($tmp, $Path) }
}

function Get-Digest($Path) {
    if ([IO.File]::Exists($Path)) { (Get-FileHash -Algorithm SHA256 -LiteralPath $Path).Hash }
}

function Read-PathChoice($Prompt, $Candidates, [switch]$Folder) {
    $options = @($Candidates | Where-Object { $_ -and (Test-Path -LiteralPath $_) } | Select-Object -Unique)
    foreach ($path in $options) {
        Write-Host "  $path"
        if ((Read-Host "$Prompt here? [Y/n]") -match '^(y|yes)?$') { return [IO.Path]::GetFullPath($path) }
    }
    do {
        $value = (Read-Host "$Prompt - paste the full path, or press Enter to cancel").Trim().Trim('"')
        if (!$value) { throw 'Setup cancelled.' }
        if ($Folder -and [IO.Directory]::Exists($value)) { return [IO.Path]::GetFullPath($value) }
        if (!$Folder -and [IO.Path]::GetFileName($value) -ieq 'FlightSimulator2024.exe' -and [IO.File]::Exists($value)) {
            return [IO.Path]::GetFullPath($value)
        }
        Write-Host 'Path not found. Check the location and try again.'
    } while ($true)
}

function Find-Simulator {
    $steam = Get-ItemPropertyValue -LiteralPath 'HKCU:\Software\Valve\Steam' -Name SteamPath -ErrorAction SilentlyContinue
    if ($steam) {
        $libraries = @($steam)
        $vdf = Join-Path $steam 'steamapps\libraryfolders.vdf'
        if ([IO.File]::Exists($vdf)) {
            foreach ($line in [IO.File]::ReadAllLines($vdf)) {
                if ($line -match '^\s*"path"\s*"([^"]+)"') { $libraries += $Matches[1].Replace('\\','\') }
            }
        }
        foreach ($lib in $libraries) {
            Join-Path $lib 'steamapps\common\Limitless\FlightSimulator2024.exe'
            Join-Path $lib 'steamapps\common\Microsoft Flight Simulator 2024\FlightSimulator2024.exe'
        }
    }
    if (Get-Command Get-AppxPackage -ErrorAction SilentlyContinue) {
        Get-AppxPackage -Name Microsoft.Limitless -ErrorAction SilentlyContinue | ForEach-Object {
            if ($_.InstallLocation) { Join-Path $_.InstallLocation 'FlightSimulator2024.exe' }
        }
    }
    foreach ($drive in [IO.DriveInfo]::GetDrives()) {
        if ($drive.DriveType -eq 'Fixed' -and $drive.IsReady) {
            Join-Path $drive.RootDirectory.FullName 'XboxGames\Microsoft Flight Simulator 2024\Content\FlightSimulator2024.exe'
        }
    }
}

function Find-Community {
    foreach ($cfg in @(
        (Join-Path $env:APPDATA 'Microsoft Flight Simulator 2024\UserCfg.opt'),
        (Join-Path $env:LOCALAPPDATA 'Packages\Microsoft.Limitless_8wekyb3d8bbwe\LocalCache\UserCfg.opt')
    )) {
        if (![IO.File]::Exists($cfg)) { continue }
        foreach ($line in [IO.File]::ReadAllLines($cfg)) {
            if ($line -match '^\s*InstalledPackagesPath\s+"([^"]+)"') {
                $packages = $Matches[1]
                Join-Path $packages 'Community2024'
                Join-Path $packages 'Community'
            }
        }
    }
}

function Initialize-Bundle {
    $bundle = Read-Document (Join-Path $PSScriptRoot 'bundle.json')
    if ($bundle.id -notmatch '^[a-f0-9]{20}$' -or (Get-Digest $exe) -ne $bundle.exe) {
        throw 'Incomplete release. Extract the entire Windows ZIP into a new folder.'
    }
    Write-Host 'Preparing the packaged companion...'
    $proc = Start-Process -FilePath $exe -ArgumentList '--self-test' -WorkingDirectory $homeDir -PassThru -WindowStyle Hidden -Wait
    if ($proc.ExitCode -ne 0) { throw 'Companion startup failed. Use a short writable local folder and check antivirus history.' }
    $base = Join-Path $homeDir "runtime\$($bundle.id)\_internal"
    foreach ($file in $bundle.files.PSObject.Properties) {
        if ((Get-Digest (Join-Path $base $file.Name)) -ne $file.Value) {
            throw "Missing or changed runtime file $($file.Name). Extract a fresh Windows ZIP."
        }
    }
    $script:adb = Join-Path $base 'tools\adb\adb.exe'
    $script:apk = Join-Path $base 'output\Cockpit-QR-Test.apk'
    $script:layer = Join-Path $base 'output\CockpitAlignQRLayer.dll'
    $script:panelArchive = Join-Path $base 'docs\vr-cockpit-align-qr.zip'
    $env:ADB_MDNS_AUTO_CONNECT = '0'
    $env:ADB_MDNS = '0'
}

function Invoke-Quest {
    $result = & $adb -P 5041 -d @args
    if ($LASTEXITCODE) { throw "Quest command failed. $($result -join ' ') Check USB debugging and connect only one authorized headset." }
    $result -join [Environment]::NewLine
}

function Install-Reader {
    Write-Host 'Connect the Quest by USB. Accept USB debugging inside the headset.'
    do {
        $state = & $adb -P 5041 -d get-state
        if (!$LASTEXITCODE -and $state -eq 'device') { break }
        if ((Read-Host 'Check the USB data cable and headset authorization. Enter to retry, Q to cancel') -eq 'q') {
            throw 'Setup cancelled.'
        }
    } while ($true)
    $device = Invoke-Quest shell getprop ro.product.model
    if ($device -notmatch 'Quest') { throw "USB device is not identified as a Quest ($device). Disconnect other devices." }
    $app = Invoke-Quest shell dumpsys package $package
    $exists = $app -match '\bversionCode=(\d+)'
    if ($exists -and [int]$Matches[1] -gt 9) {
        Write-Host 'A newer Quest reader is already installed. Keeping it.'
    } else {
        Write-Host "Install Cockpit QR Test on $device and grant its camera permissions?"
        Write-Host 'The reader uses the passthrough camera to measure the two cards.'
        if ((Read-Host 'Continue [y/N]') -notmatch '^y(es)?$') { throw 'Setup cancelled.' }
        $response = Invoke-Quest install -r -g $apk
        if ($response -notmatch 'Success') { throw "Reader installation failed. $response" }
    }
    $app = Invoke-Quest shell dumpsys package $package
    if ($app -notmatch '\bversionCode=(\d+)' -or [int]$Matches[1] -lt 9) { throw 'Quest did not confirm the reader installation.' }
    foreach ($permission in 'android.permission.CAMERA','horizonos.permission.HEADSET_CAMERA') {
        if ($app -notmatch ([regex]::Escape($permission) + ':\s+granted=true')) {
            Write-Warning 'Allow camera access in Cockpit QR Test on the headset. See Camera permission in README.md.'
            break
        }
    }
    Write-Host 'Quest reader installed.'
    return (!$exists)
}

function Get-Setting($Key, $Name) {
    if (Test-Path -LiteralPath $Key) { (Get-Item -LiteralPath $Key).GetValue($Name, $null) }
}

function Set-Setting($Key, $Name, $Value, $Kind) {
    if (!(Test-Path -LiteralPath $Key)) { New-Item -Path $Key -Force | Out-Null }
    New-ItemProperty -LiteralPath $Key -Name $Name -PropertyType $Kind -Value $Value -Force | Out-Null
}

function Remove-Setting($Key, $Name) {
    if (Test-Path -LiteralPath $Key) { (Get-Item -LiteralPath $Key).DeleteValue($Name, $false) }
}

function Get-PanelFiles($Directory) {
    $hashes = [ordered]@{}
    foreach ($file in Get-ChildItem -LiteralPath $Directory -File -Recurse) {
        $hashes[$file.FullName.Substring($Directory.Length + 1)] = Get-Digest $file.FullName
    }
    if (!$hashes['manifest.json'] -or !$hashes['layout.json']) { throw 'Invalid toolbar package.' }
    return $hashes
}

function Assert-ManagedPath($Root, $Relative) {
    if ([IO.Path]::IsPathRooted($Relative) -or $Relative -match '(^|[\\/])\.\.([\\/]|$)|:') { throw 'Invalid installation path.' }
    $path = [IO.Path]::GetFullPath((Join-Path $Root $Relative))
    if (!$path.StartsWith($Root + '\',[StringComparison]::OrdinalIgnoreCase)) { throw 'Invalid installation path.' }
    for ($dir = $path; $dir.Length -ge $Root.Length; $dir = Split-Path -Parent $dir) {
        if ((Test-Path -LiteralPath $dir) -and ((Get-Item -Force -LiteralPath $dir).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw "Setup cannot manage linked files or folders here: $dir"
        }
    }
    return $path
}

function Remove-EmptyDirectory($Path) {
    if ([IO.Directory]::Exists($Path) -and ![IO.Directory]::GetFileSystemEntries($Path).Length) {
        [IO.Directory]::Delete($Path, $false)
    }
}

function Read-Receipt {
    if (![IO.File]::Exists($receipt)) { return }
    $info = Read-Document $receipt
    if ($info.name -ne $layerName -or $info.hash -notmatch '^[A-Fa-f0-9]{64}$' -or
        [IO.Path]::GetFileName($info.sim) -ine 'FlightSimulator2024.exe' -or
        [IO.Path]::GetFileName($info.panel) -ine $panelName -or ![IO.Path]::IsPathRooted($info.panel)) {
        throw 'Invalid installation record. No changes made.'
    }
    $info
}

function Get-LayerFile($Hash) {
    $suffix = $Hash.Substring(0,16).ToLowerInvariant()
    Assert-ManagedPath $program "qr-$suffix\CockpitAlignQRLayer.dll"
}

function Install-CockpitAlign {
    $prior = Read-Receipt
    $sim = Read-PathChoice 'Use FlightSimulator2024.exe' (@($prior.sim) + @(Find-Simulator))
    $choices = @(Find-Community)
    if ($prior) { $choices = @(Split-Path -Parent $prior.panel) + $choices }
    $community = Read-PathChoice 'Install the toolbar in the MSFS 2024 Community folder' $choices -Folder
    $panel = [IO.Path]::GetFullPath((Join-Path $community $panelName))
    $current = Get-Setting $target 'Simulator'
    $registered = Get-Setting $loader $manifest
    if (!$prior -and ($current -or $null -ne $registered -or (Test-Path -LiteralPath $manifest) -or (Test-Path -LiteralPath $panel))) {
        throw 'An unmanaged Cockpit Align installation already exists. Setup will not overwrite it. See README.md.'
    }
    if ($prior -and ($prior.panel -ne $panel -or $prior.sim -ne $sim -or ($current -and $current -ne $sim))) {
        throw 'Locations changed. Use Uninstall.bat with the previous release first. Keep the data folder.'
    }
    $hash = Get-Digest $layer
    $dll = Get-LayerFile $hash
    if ($prior -and $prior.hash -ne $hash) { throw 'The layer has changed. Run the previous Uninstall.bat before updating.' }
    if ([IO.File]::Exists($dll) -and (Get-Digest $dll) -ne $hash) { throw "Different DLL already exists at $dll" }
    if ([IO.File]::Exists($manifest) -and (Get-Digest $manifest) -ne $prior.manifestHash) {
        throw 'The OpenXR manifest has been changed. Setup will leave it alone.'
    }

    $relative = 'runtime\tmp\panel-' + [guid]::NewGuid().ToString('N')
    $scratch = Assert-ManagedPath $homeDir $relative
    if (Test-Path -LiteralPath $scratch) { throw 'Temporary installation folder already exists.' }
    try {
        Expand-Archive -LiteralPath $panelArchive -DestinationPath $scratch
        $source = Join-Path $scratch $panelName
        $files = Get-PanelFiles $source
        foreach ($rel in $files.Keys) {
            $path = Assert-ManagedPath $panel $rel
            if ([IO.File]::Exists($path) -and (Get-Digest $path) -ne $prior.files.$rel) {
                throw "Toolbar file changed outside setup. Leaving it untouched: $path"
            }
        }
        $doc = [ordered]@{file_format_version='1.0.0';api_layer=[ordered]@{
            name=$layerName;library_path=$dll;api_version='1.1';implementation_version='2'
            description='VR Cockpit Align QR';disable_environment='DISABLE_VR_COCKPIT_ALIGN'
        }}
        $pending = Join-Path $scratch 'layer.json'
        Write-Document $pending $doc
        $createdReader = Install-Reader
        $record = [ordered]@{name=$layerName;sim=$sim;panel=$panel;files=$files;hash=$hash
            manifestHash=(Get-Digest $pending);reader=($createdReader -or $prior.reader)}
        [IO.Directory]::CreateDirectory((Split-Path -Parent $dll)) | Out-Null
        Write-Document $receipt $record
        [IO.File]::Copy($layer, $dll, $true)
        if ((Get-Digest $dll) -ne $hash) { throw 'Layer copy failed verification. Run setup again.' }
        foreach ($rel in $files.Keys) {
            $path = Assert-ManagedPath $panel $rel
            [IO.Directory]::CreateDirectory((Split-Path -Parent $path)) | Out-Null
            [IO.File]::Copy((Join-Path $source $rel), $path, $true)
            if ((Get-Digest $path) -ne $files[$rel]) { throw "Toolbar copy failed verification: $rel" }
        }
        [IO.File]::Copy($pending, $manifest, $true)
        Set-Setting $target 'Simulator' $sim 'String'
        Set-Setting $loader $manifest 0 'DWord'
    } finally {
        if ([IO.Directory]::Exists($scratch) -and (Assert-ManagedPath $homeDir $relative) -eq $scratch) {
            [IO.Directory]::Delete($scratch, $true)
        }
    }
    Write-Host 'Installed the toolbar and OpenXR layer for your Windows account.' -ForegroundColor Green
    Write-Host 'Open Barcode Cockpit Align.exe, then launch MSFS and enter VR. See README.md for first setup.'
}

function Uninstall-CockpitAlign {
    $info = Read-Receipt
    if (!$info) { Write-Host 'No installation managed by this installer was found.'; return }
    $dll = Get-LayerFile $info.hash
    $paths = @()
    foreach ($item in $info.files.PSObject.Properties) {
        $path = Assert-ManagedPath $info.panel $item.Name
        if ((Get-Digest $path) -eq $item.Value) { $paths += $path }
        elseif ([IO.File]::Exists($path)) { Write-Warning "Keeping modified file: $path" }
    }
    if ([IO.File]::Exists($manifest) -and (Get-Digest $manifest) -ne $info.manifestHash) {
        throw 'Layer registration has been modified. Leaving the installation untouched.'
    }
    Write-Host "Remove the Cockpit Align toolbar from $($info.panel) and unregister its OpenXR layer?"
    if ((Read-Host 'Continue [y/N]') -notmatch '^y(es)?$') { return }
    if ($info.reader -and (Read-Host 'Also remove Cockpit QR Test from the connected Quest? [y/N]') -match '^y(es)?$') {
        try {
            Initialize-Bundle
            if ((Invoke-Quest shell getprop ro.product.model) -notmatch 'Quest') { throw 'Connect the original Quest.' }
            $remote = (Invoke-Quest shell pm path $package).Trim()
            if ($remote -notmatch '^package:(/[-a-zA-Z0-9_./=~+]+/base\.apk)$') { throw 'Cannot identify the Quest package.' }
            $installedHash = (Invoke-Quest shell sha256sum $Matches[1]).Split(' ')[0]
            if ($installedHash -ne (Get-Digest $apk)) { throw 'Reader differs from this release. Remove it manually if desired.' }
            Write-Host (Invoke-Quest uninstall $package)
        } catch { Write-Warning "Reader left in place. $_" }
    }
    Remove-Setting $loader $manifest
    if ((Get-Setting $target 'Simulator') -eq $info.sim) { Remove-Setting $target 'Simulator' }
    [IO.File]::Delete($manifest)
    if ((Get-Digest $dll) -eq $info.hash) { [IO.File]::Delete($dll) }
    Remove-EmptyDirectory (Split-Path -Parent $dll)
    foreach ($path in $paths) {
        [IO.File]::Delete($path)
        for ($dir = Split-Path -Parent $path; $dir.Length -gt $info.panel.Length; $dir = Split-Path -Parent $dir) {
            Remove-EmptyDirectory $dir
        }
    }
    Remove-EmptyDirectory $info.panel
    [IO.File]::Delete($receipt)
    Remove-EmptyDirectory $program
    Write-Host 'Uninstalled. The extracted folder and your data are preserved. Keep data if you plan to reinstall.'
}

# Tests dot-source the functions and supply isolated paths and simulated device/registry calls.
if ($MyInvocation.InvocationName -eq '.') { return }
try {
    Write-Host "VR Cockpit Align QR | $Action" -ForegroundColor Cyan
    if (![Environment]::Is64BitProcess) { throw 'Use 64-bit Windows PowerShell.' }
    if (Get-Process -Name FlightSimulator2024,CockpitQR -ErrorAction SilentlyContinue) {
        throw 'Close MSFS 2024 and Barcode Cockpit Align before continuing.'
    }
    if ($Action -eq 'Install') {
        Initialize-Bundle
        Install-CockpitAlign
    } else {
        Uninstall-CockpitAlign
    }
} catch {
    Write-Host "Setup stopped. $($_.Exception.Message)" -ForegroundColor Red
    exit 1
}
