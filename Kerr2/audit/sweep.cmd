@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 -no_logo
cl /EHsc /std:c++17 /O2 /openmp /FoKerr2\audit\ /Fe:Kerr2\audit\sweep.exe Kerr2\audit\sweep.cpp
