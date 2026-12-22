param([Parameter(Mandatory)] [string]$Root)
$ErrorActionPreference='Stop'
$cache=Join-Path $Root 'BarcodePOC/tools/msfs-sdk'
$items=@(
    @('include/SimConnect.h','filIfE5b72jhBpk6NwriIOWakGfSfk','CEE6783F81E1139EFEE81407CEB552C0EABEA2FC7324ED28F9AE14FF1E0C7842'),
    @('lib/static/SimConnect.lib','filo.kEUI5tzi3G4sFwPNdT05G1Wm8','52D0E3BE2577BC9E2BA99BC91768D48DD99FADB25BBAF74BF84C1DF3AE87FA87')
)
function Matches($path,$digest) { (Test-Path -LiteralPath $path -PathType Leaf) -and ((Get-FileHash -LiteralPath $path).Hash -eq $digest) }
if(!($items | Where-Object {!(Matches (Join-Path $cache $_[0]) $_[2])})){return}
# Reuse a matching installed SDK or extract only the licensed client from Microsoft's distribution.
$installed='C:/MSFS 2024 SDK/SimConnect SDK'
New-Item -Type Directory -Path $cache -Force | Out-Null
$archive=Join-Path $cache 'core.zip'
$cab=Join-Path $cache 'MSFS2024_SDK_Core_Installer_1.8.2/cab5.cab'
foreach($item in $items){
    $target=Join-Path $cache $item[0]
    New-Item -Type Directory -Path (Split-Path $target) -Force | Out-Null
    $source=Join-Path $installed $item[0]
    if(!(Matches $source $item[2])){
        if(!(Test-Path $cab)){
            $digest='1DD575E47A9C4DE3EFFF39BD0F9AB180602059F4A1C16913F659D018A91B5A0A'
            if(!(Matches $archive $digest)){
                & curl.exe -fsSL --retry 2 -o $archive 'https://sdk.flightsimulator.com/msfs2024/files/installers/1.8.2/MSFS2024_SDK_Core_Installer_1.8.2.zip'
                if($LASTEXITCODE -or !(Matches $archive $digest)){throw 'SDK archive verification failed'}
            }
            & tar.exe -xf $archive -C $cache 'MSFS2024_SDK_Core_Installer_1.8.2/cab5.cab'
            if($LASTEXITCODE){throw 'SDK cabinet extraction failed'}
        }
        & expand.exe $cab ('-f:'+$item[1]) $cache | Out-Null
        if($LASTEXITCODE){throw 'SDK file extraction failed'}
        $source=Join-Path $cache $item[1]
    }
    if(!(Matches $source $item[2])){throw 'SimConnect dependency verification failed'}
    Copy-Item -LiteralPath $source -Destination $target -Force
}
