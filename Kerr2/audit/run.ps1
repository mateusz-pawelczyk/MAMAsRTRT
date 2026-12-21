param([string]$Scene='../k2runs/dense')
$ErrorActionPreference='Stop'
$env:Path="$(Resolve-Path bin/x64/Release);$env:Path"
$dir="../k2runs/audit-"+(Get-Date -Format 'HHmmssfff')
New-Item $dir -ItemType Directory
Get-FileHash Kerr2/*.hlsl*,Kerr2/K2GPU.cpp,Kerr2/audit/check.exe,Kerr2/audit/sweep.exe,"$Scene/*.bin" | Format-List | Out-File "$dir/hash.log"
./Kerr2/audit/check.exe $Scene > "$dir/scene.csv"
if($LASTEXITCODE){exit $LASTEXITCODE}
./Kerr2/audit/check.exe > "$dir/micro.csv"
if($LASTEXITCODE){exit $LASTEXITCODE}
uv run --with numpy --with scipy python Kerr2/audit/metrics.py "$dir/scene.csv" | Tee-Object "$dir/scene.log"
if($LASTEXITCODE){exit $LASTEXITCODE}
foreach($s in '.021','.0105'){
  ./Kerr2/audit/sweep.exe "$Scene/prims.bin" "$dir/scene.csv" $s | Tee-Object "$dir/sweep$s.log"
  if($LASTEXITCODE){exit $LASTEXITCODE}
}
uv run --with numpy --with scipy python Kerr2/audit/metrics.py "$dir/micro.csv" | Tee-Object "$dir/micro.log"
exit $LASTEXITCODE
