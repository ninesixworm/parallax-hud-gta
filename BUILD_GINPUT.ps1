# Build ParallaxHUD for 32-bit GTA SA with the upstream MSVC v145 toolchain.
# Run in a Visual Studio 2026 developer shell; also called from the included GitHub workflow.
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
function Run-Native { param([string]$Exe, [string[]]$Arguments)
    & $Exe @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Exe exited with $LASTEXITCODE" }
}
$Sdk = Join-Path $PSScriptRoot 'third_party\plugin-sdk'
$Pin = '15f15b60bbf74c106e1b496ff92c98764abf4605'
if (-not (Test-Path "$Sdk\tools\premake\premake5.exe")) {
    if (-not (Test-Path $Sdk)) { New-Item -ItemType Directory -Path $Sdk | Out-Null }
    Run-Native git @('-C',$Sdk,'init')
    Run-Native git @('-C',$Sdk,'remote','add','origin','https://github.com/DK22Pac/plugin-sdk.git')
    Run-Native git @('-C',$Sdk,'fetch','--depth=1','origin',$Pin)
    Run-Native git @('-C',$Sdk,'checkout','--detach','FETCH_HEAD')
}
$Head = & git -C $Sdk rev-parse HEAD
if ($LASTEXITCODE -ne 0 -or $Head -ne $Pin) { throw "plugin-sdk must be at $Pin" }
$env:PLUGIN_SDK_DIR = $Sdk
# Avoid upstream post-build copy into a game folder, including on a local Windows machine.
Remove-Item Env:GTA_SA_DIR -ErrorAction SilentlyContinue
Run-Native "$Sdk\tools\premake\premake5.exe" @('vs2026',"--file=$Sdk\tools\premake\premake5.lua")
Run-Native msbuild @("$Sdk\plugin_sa\Plugin_SA.vcxproj",'-p:Configuration=Release','-p:Platform=Win32','-m')
Run-Native msbuild @('src\games\sa\ParallaxHUD.SA.vcxproj','-p:Configuration=Release','-p:Platform=Win32','-m')
if (-not (Test-Path 'bin\Release\ParallaxHUD.SA.asi')) { throw 'ASI missing' }
$out = Join-Path $PSScriptRoot 'dist'
if (Test-Path $out) { Remove-Item $out -Recurse -Force }
$mod = Join-Path $out 'package\modloader\ParallaxHUD'
New-Item -ItemType Directory -Force -Path $mod | Out-Null
Copy-Item 'bin\Release\ParallaxHUD.SA.asi' $mod
Copy-Item 'assets' (Join-Path $mod 'ParallaxHUD') -Recurse
Copy-Item 'README_GINPUT.md' (Join-Path $out 'package\README_GINPUT.md')
Copy-Item 'README_SALF.md' (Join-Path $out 'package\README_SALF.md')
Compress-Archive -Path "$out\package\*" -DestinationPath "$out\ParallaxHUD_GInput_Performance_v0.2.1-beta4.4.0.zip"
Write-Host "Created $out\ParallaxHUD_GInput_Performance_v0.2.1-beta4.4.0.zip"
