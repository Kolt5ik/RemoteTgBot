@echo off
setlocal
cd /d "%~dp0"
set "finder=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%finder%" goto missing
for /f "usebackq tokens=*" %%D in (`"%finder%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "vs=%%D"
if not defined vs goto missing
call "%vs%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /utf-8 /EHsc /O1 /MT /W4 Monitor.cpp /link /Brepro windowsapp.lib winhttp.lib advapi32.lib shell32.lib user32.lib ole32.lib
if errorlevel 1 exit /b 1
del Monitor.obj
Monitor.exe --test
exit /b %errorlevel%
:missing
echo Install Visual Studio Build Tools with Desktop development with C++ and a Windows SDK.
exit /b 1
