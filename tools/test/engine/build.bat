@echo off
rem Builds one engine test: build.bat u   (u.cpp -> u.exe, links ..\..\..\src\Calc.cpp)
rem sw.cpp is a stack sampler for a hung process: sw.exe <pid> <pdb dir>
cd /d "%~dp0"
set PATH=%PATH%;C:\Program Files (x86)\Microsoft Visual Studio\Installer
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
if "%1"=="sw" (cl /nologo /EHsc sw.cpp /Fe:sw.exe >build.log 2>&1 || type build.log) else (cl /nologo /std:c++17 /EHsc /O2 %1.cpp ..\..\..\src\Calc.cpp /Fe:%1.exe >build.log 2>&1 || type build.log)
