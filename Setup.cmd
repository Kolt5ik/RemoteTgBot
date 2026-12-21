@echo off
chcp 65001 >nul
cd /d "%~dp0"
if not exist Monitor.exe (
    call Build.cmd
    if errorlevel 1 goto failed
)
if not exist Monitor.exe goto failed
powershell -NoProfile -Command "$exe=(Resolve-Path '.\Monitor.exe').Path; if(Get-CimInstance Win32_Process -Filter 'Name=''Monitor.exe''' | Where-Object { $_.ExecutablePath -eq $exe -and $_.CommandLine -match '--setup' }){exit 2}"
if %errorlevel% equ 2 goto duplicate
echo Если после копирования /start текст остался выделенным, нажми Esc в этом окне.
Monitor.exe --setup
if %errorlevel% equ 2 exit /b 2
if errorlevel 1 goto failed
choice /c YN /n /m "Запускать RemoteTgBot при входе в Windows? [Y/N] "
if errorlevel 2 goto launch
powershell -NoProfile -Command "$ErrorActionPreference='Stop'; $path=Join-Path ([Environment]::GetFolderPath('Startup')) 'RemoteTgBot.lnk'; $link=(New-Object -ComObject WScript.Shell).CreateShortcut($path); $link.TargetPath=(Resolve-Path '.\Monitor.exe').Path; $link.WorkingDirectory=$PWD.Path; $link.Arguments=''; $link.WindowStyle=7; $link.Save()"
if errorlevel 1 goto failed
goto startbot
:launch
powershell -NoProfile -Command "$path=Join-Path ([Environment]::GetFolderPath('Startup')) 'RemoteTgBot.lnk'; if(Test-Path -LiteralPath $path){Remove-Item -LiteralPath $path -ErrorAction Stop}"
if errorlevel 1 goto failed
:startbot
start "" /min "%~dp0Monitor.exe"
if not errorlevel 1 exit /b 0
goto failed
:duplicate
echo Установка уже открыта. Если в первом окне выделен текст, нажми там Esc.
:failed
pause
