$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot\..\..").Path
$build=New-Item -ItemType Directory -Force -Path "$root\obj\energy"
$vs=& "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
Push-Location $build
try {
    cmd.exe /c "call ""$vs\Common7\Tools\VsDevCmd.bat"" -arch=x64 && cl /nologo /EHsc /std:c++17 /O2 /I..\.. ..\..\Kerr2\audit\K2Energy.cpp ..\..\Kerr2\K2GPU.cpp ..\..\Kerr2\K2BVH.cpp /link d3d12.lib dxcompiler.lib dxgi.lib"
    if ($LASTEXITCODE) { exit $LASTEXITCODE }
    Set-Location $root
    $env:PATH="$root\bin\x64\Release;$env:PATH"
    & "$build\K2Energy.exe"
    exit $LASTEXITCODE
} finally { Pop-Location }
