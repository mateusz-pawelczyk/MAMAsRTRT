# Run from the repository root after building Release (provides dxcompiler/dxil).
param([switch]$DebugBuild,
      [string]$Python="$HOME/.cache/codex-runtimes/codex-primary-runtime/dependencies/python/python.exe")
$ErrorActionPreference="Stop"
$vs="C:\Program Files\Microsoft Visual Studio\2022\Community"
Import-Module "$vs\Common7\Tools\Microsoft.VisualStudio.DevShell.dll"
Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments '-arch=x64'
$dir="kerr-captures\gpu"+(Get-Date -Format 'yyyyMMdd-HHmmssfff')
New-Item -ItemType Directory -Path $dir | Out-Null
Write-Output $dir
$binary="bin/x64/Release/K2Probe.exe"
$flags=@('/O2','/MD')
if ($DebugBuild) {
    $flags=@('/D_DEBUG','/MDd','/Od')
    $binary="bin/x64/Release/K2Debug.exe"
}
cl /nologo @flags /EHsc /std:c++17 /Fo"$dir\\" /Fe:$binary Kerr2/K2Probe.cpp Kerr2/K2BVH.cpp Kerr2/K2GPU.cpp d3d12.lib dxcompiler.lib
if ($LASTEXITCODE) {exit $LASTEXITCODE}
$files=@($binary,'bin/x64/Release/dxcompiler.dll','bin/x64/Release/dxil.dll','Kerr2/*.hlsl*',
         'Kerr2/K2GPU.cpp','Kerr2/K2BVH.cpp','Kerr2/K2Probe.cpp','Kerr-Phase2/Kerr-Phase2/Referenz/faelle.json')
$hashes=Get-FileHash -Path $files
$hashes | Export-Csv "$dir/hashes.csv" -NoTypeInformation
& $binary $dir | Tee-Object "$dir/probe.txt"
if ($LASTEXITCODE) {exit $LASTEXITCODE}
if (Compare-Object $hashes (Get-FileHash -Path $files) -Property Path,Hash) {
    throw "Source files changed during the probe. Repeat on a stable build."
}
& $Python Kerr-Phase2/Kerr-Phase2/check_gpu.py $dir | Tee-Object "$dir/check.txt"
exit $LASTEXITCODE
