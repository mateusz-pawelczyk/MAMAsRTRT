param([switch]$DebugBuild)
Import-Module "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\Microsoft.VisualStudio.DevShell.dll"
Enter-VsDevShell -VsInstallPath 'C:\Program Files\Microsoft Visual Studio\2022\Community' -SkipAutomaticLocation -DevCmdArguments '-arch=x64'
if ($DebugBuild) {
cl /nologo /D_DEBUG /MDd /Od /EHsc /std:c++17 /Fo"$env:TEMP\\" /Fe:bin/x64/Release/K2Debug.exe Kerr2/K2Probe.cpp Kerr2/K2BVH.cpp Kerr2/K2GPU.cpp d3d12.lib dxcompiler.lib
if ($LASTEXITCODE) {exit $LASTEXITCODE}
} else {
cl /nologo /EHsc /std:c++17 /Fo"$env:TEMP\\" /Fe:bin/x64/Release/K2Probe.exe Kerr2/K2Probe.cpp Kerr2/K2BVH.cpp Kerr2/K2GPU.cpp d3d12.lib dxcompiler.lib
if ($LASTEXITCODE) {exit $LASTEXITCODE}
}
$dir="kerr-captures\gpu"+(Get-Date -Format 'HHmmssfff'); $dir
if ($DebugBuild) { & bin/x64/Release/K2Debug.exe $dir } else { & bin/x64/Release/K2Probe.exe $dir }
if ($LASTEXITCODE) {exit $LASTEXITCODE}
& "$HOME/.cache/codex-runtimes/codex-primary-runtime/dependencies/python/python.exe" Kerr-Phase2/Kerr-Phase2/check_gpu.py $dir
exit $LASTEXITCODE
