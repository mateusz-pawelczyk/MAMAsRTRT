@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 -no_logo
cl /EHsc /std:c++17 /MD /O2 /DNOMINMAX /I. /FoKerr2\audit\ /Fe:Kerr2\audit\check.exe Kerr2\audit\check.cpp Kerr2\K2GPU.cpp Kerr2\K2BVH.cpp d3d12.lib dxcompiler.lib
