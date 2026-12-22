# Run from Windows PowerShell on an x64 Windows machine.
param([string]$Python = '', [switch]$SkipTests)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
function Invoke-Tool([string]$Tool, [string[]]$Arguments) {
    & $Tool @Arguments
    if ($LASTEXITCODE -ne 0) { throw "Command failed ($LASTEXITCODE): $Tool $Arguments" }
}

Push-Location $root
try {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $env:QR_VS = & $vswhere -version '[17.0,18.0)' -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (!$env:QR_VS) { throw 'Install Visual Studio 2022 with Desktop development with C++.' }
    $cmake = Join-Path $env:QR_VS 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin'
    $crt = Get-ChildItem -Path "$env:QR_VS\VC\Redist\MSVC\*\x64\Microsoft.VC143.CRT" -Directory |
        Sort-Object { [version]$_.Parent.Parent.Name } -Descending | Select-Object -First 1
    if (!$crt) { throw 'Install the Visual C++ x64 14.3 runtime redistributable files.' }
    $env:QR_CRT = $crt.FullName
    if (!$env:ANDROID_HOME -or !$env:JAVA_HOME) { throw 'Set ANDROID_HOME and JAVA_HOME. See docs/BUILD.md.' }
    foreach ($item in @("$env:JAVA_HOME\bin\javac.exe", "$env:ANDROID_HOME\platform-tools\adb.exe",
        "$env:ANDROID_HOME\platforms\android-34\android.jar", "$env:ANDROID_HOME\build-tools\34.0.0\aapt2.exe",
        "$cmake\cmake.exe")) {
        if (!(Test-Path -LiteralPath $item)) { throw "Missing prerequisite: $item" }
    }
    & "$PSScriptRoot\Dependencies.ps1"
    $venv = Join-Path $root 'BarcodeEdition\build\venv'
    $py = Join-Path $venv 'Scripts\python.exe'
    if (!(Test-Path -LiteralPath $py)) {
        if ($Python) { Invoke-Tool $Python @('-m','venv',$venv) }
        else { Invoke-Tool 'py.exe' @('-3.11','-m','venv',$venv) }
    }
    Invoke-Tool $py @('-m','pip','install','-r','requirements-build.txt')
    $jar = Join-Path $root 'BarcodePOC\tools\zxing-core-3.5.3.jar'
    if (!(Test-Path -LiteralPath $jar)) {
        [IO.Directory]::CreateDirectory((Split-Path -Parent $jar)) | Out-Null
        Invoke-Tool 'curl.exe' @('-fsSL','--retry','2','-o',$jar,'https://repo.maven.apache.org/maven2/com/google/zxing/core/3.5.3/core-3.5.3.jar')
    }
    Invoke-Tool "$cmake\cmake.exe" @('--preset','windows-x64')
    Invoke-Tool "$cmake\cmake.exe" @('--build','--preset','release')
    Invoke-Tool $py @('-B','BarcodePOC/build_reader.py')
    if (!$SkipTests) {
        Invoke-Tool "$cmake\ctest.exe" @('--preset','release')
        Invoke-Tool $py @('-B','BarcodeEdition/check.py')
    }
    Invoke-Tool $py @('-B','BarcodeEdition/package.py')
    Invoke-Tool $py @('-B','scripts/release.py')
} finally { Pop-Location }
