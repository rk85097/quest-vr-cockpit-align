# Vendored headers make the ordinary build offline. Use this to verify or restore them.
param([switch]$Restore)
$ErrorActionPreference='Stop'
$root=(Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$xr='https://raw.githubusercontent.com/KhronosGroup/OpenXR-SDK/977f6675bc0057d5a54ed290cb5c71c699b1c0ab/'
$json='https://raw.githubusercontent.com/nlohmann/json/55f93686c01528224f448c19128836e7df245f72/'
$files=@(
 @('third_party/openxr/openxr/openxr.h',($xr+'include/openxr/openxr.h'),'C95ADD5901E57A0FFB38CAC8AA8E4DD4B234BE43661D819AC55DBC9CA2533170'),
 @('third_party/openxr/openxr/openxr_platform_defines.h',($xr+'include/openxr/openxr_platform_defines.h'),'59A5369C34013BEEEA505AA0465768ACAD558AC016BAB3320780E2A653A07BFB'),
 @('third_party/openxr/openxr/openxr_loader_negotiation.h',($xr+'include/openxr/openxr_loader_negotiation.h'),'07AF7FB1A156B42AD0ABA72B9FBD812B24A8EE2E3FB24E80D4AE31CDCC96B6BB'),
 @('third_party/openxr/LICENSE',($xr+'LICENSE'),'CFC7749B96F63BD31C3C42B5C471BF756814053E847C10F3EB003417BC523D30'),
 @('third_party/json/json.hpp',($json+'single_include/nlohmann/json.hpp'),'AAF127C04CB31C406E5B04A63F1AE89369FCCDE6D8FA7CDDA1ED4F32DFC5DE63'),
 @('third_party/spb/textdecode.bin','https://raw.githubusercontent.com/vectorial287/spb2xml24/e1b73e197b4decf6f17567f590424fb3725b1fae/assets/textdecode.bin','A6493365C0B7F34E4C56DC38D8A893F7B9E7A3035F993A73BC5D1BD3FEFBA872'),
 @('third_party/spb/LICENSE','https://raw.githubusercontent.com/vectorial287/spb2xml24/e1b73e197b4decf6f17567f590424fb3725b1fae/LICENSE','CA577D398711DFA27322D60B35D89D0884F60EF419C752F82AD477579C8C3442'),
 @('third_party/json/LICENSE.MIT',($json+'LICENSE.MIT'),'46A65CFFD1EA955132D95A8DD921640714A8D6B537D2E4E482D31145AE95B603')
)
foreach($item in $files){
 $target=Join-Path $root $item[0]
 if((Test-Path -LiteralPath $target) -and (Get-FileHash -LiteralPath $target).Hash -eq $item[2]){continue}
 if(!$Restore){throw "Invalid or missing $target"}
 New-Item -ItemType Directory -Force -Path (Split-Path $target) | Out-Null
 $download=$target+'.download'
 & curl.exe -fsSL --retry 2 $item[1] -o $download
 if($LASTEXITCODE -or (Get-FileHash -LiteralPath $download).Hash -ne $item[2]){throw "Download verification failed for $target"}
 Move-Item -LiteralPath $download -Destination $target -Force
}
'Pinned sources verified.'

