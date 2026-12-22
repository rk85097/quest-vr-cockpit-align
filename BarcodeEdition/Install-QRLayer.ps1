param([string]$SimulatorPath)
$ErrorActionPreference = 'Stop'
$dll = Join-Path $PSScriptRoot '../BarcodePOC/output/CockpitAlignQRLayer.dll'
if (-not (Test-Path -LiteralPath $dll)) { $dll = Join-Path $PSScriptRoot '../output/CockpitAlignQRLayer.dll' }
$hash = (Get-FileHash -LiteralPath $dll).Hash
$target = 'HKCU:\Software\VRCockpitAlign'
if (-not $SimulatorPath) { $SimulatorPath = (Get-ItemProperty -LiteralPath $target -Name Simulator).Simulator }
$sim = Get-Item -LiteralPath $SimulatorPath
if ($sim.Name -ine 'FlightSimulator2024.exe') { throw 'Select the MSFS 2024 executable.' }

# Reuse the registered manifest path to preserve the loader's existing layer order.
$dir = Join-Path $env:LOCALAPPDATA 'Programs/VRCockpitAlign/1.0'
$manifest = Join-Path $dir 'layer.json'
$layerName = 'XR_APILAYER_NOVENDOR_vr_cockpit_align'
if ((Test-Path -LiteralPath $manifest) -and
    (Get-Content -LiteralPath $manifest -Raw | ConvertFrom-Json).api_layer.name -ne $layerName) {
    throw 'This manifest belongs to a different layer.'
}
$release = Join-Path $dir ('qr-' + $hash.Substring(0,16).ToLowerInvariant())
New-Item -ItemType Directory -Path $release -Force | Out-Null
$installed = Join-Path $release 'CockpitAlignQRLayer.dll'
if (-not (Test-Path -LiteralPath $installed)) { Copy-Item -LiteralPath $dll -Destination $installed }
if ((Get-FileHash -LiteralPath $installed).Hash -ne $hash) { throw 'The installed QR layer hash differs.' }
$doc = [ordered]@{file_format_version='1.0.0'; api_layer=[ordered]@{
    name=$layerName; library_path=$installed; api_version='1.1'; implementation_version='2'
    description='VR Cockpit Align QR'; disable_environment='DISABLE_VR_COCKPIT_ALIGN'
}}
$pending = "$manifest.$([guid]::NewGuid().ToString('N')).tmp"
try {
    [IO.File]::WriteAllText($pending, ($doc | ConvertTo-Json), [Text.UTF8Encoding]::new($false))
    if ([IO.File]::Exists($manifest)) { [IO.File]::Replace($pending,$manifest,[NullString]::Value) }
    else { [IO.File]::Move($pending,$manifest) }
} finally { if (Test-Path -LiteralPath $pending) { Remove-Item -LiteralPath $pending } }
$loader = 'HKCU:\SOFTWARE\Khronos\OpenXR\1\ApiLayers\Implicit'
foreach ($key in @($loader,$target)) {if (-not (Test-Path -LiteralPath $key)) {New-Item -Path $key -Force | Out-Null}}
New-ItemProperty -LiteralPath $target -Name Simulator -PropertyType String -Value $sim.FullName -Force | Out-Null
New-ItemProperty -LiteralPath $loader -Name $manifest -PropertyType DWord -Value 0 -Force | Out-Null
Write-Output "Registered $installed"
