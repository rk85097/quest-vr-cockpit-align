param([ValidateSet('Release','Debug')] [string]$Configuration='Release',[string]$BuildDirectory='out')
$ErrorActionPreference='Stop'
$root=(Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$build=[IO.Path]::GetFullPath((Join-Path $root $BuildDirectory))
if (!$build.StartsWith($root+'\',[StringComparison]::OrdinalIgnoreCase)){throw 'Build directory must be inside the workspace'}
$local=Join-Path $build 'temp'
New-Item -ItemType Directory -Force -Path $local | Out-Null
$env:TEMP=$local
$env:TMP=$local
$env:DOTNET_CLI_HOME=$local
$env:DOTNET_CLI_TELEMETRY_OPTOUT='1'
$env:MSBUILDDISABLENODEREUSE='1'
& (Join-Path $PSScriptRoot 'PreparePanelSDK.ps1') -Root $root
$vs=& "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$cmake=Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
$ctest=Join-Path (Split-Path $cmake) 'ctest.exe'
& $cmake -S $root -B $build -G 'Visual Studio 17 2022' -A x64
if($LASTEXITCODE){throw 'Configuration failed'}
& $cmake --build $build --config $Configuration --parallel 4
if($LASTEXITCODE){throw 'Build failed'}
& $ctest --test-dir $build -C $Configuration --output-on-failure
if($LASTEXITCODE){throw 'Tests failed'}
if($Configuration -eq 'Release'){
 $dist=Join-Path $root 'dist'
 New-Item -ItemType Directory -Force -Path $dist | Out-Null
 $checked=Join-Path $build 'Release\VRCockpitAlign.exe'
 Copy-Item -LiteralPath $checked -Destination (Join-Path $dist 'VRCockpitAlign.exe') -Force
 if((Get-FileHash $checked).Hash -ne (Get-FileHash (Join-Path $dist 'VRCockpitAlign.exe')).Hash){throw 'Packaged EXE differs from tested binary'}
 Get-FileHash (Join-Path $root 'dist\VRCockpitAlign.exe')
}

