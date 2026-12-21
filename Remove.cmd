@echo off
cd /d "%~dp0"
Monitor.exe --remove
if errorlevel 1 goto end
powershell -NoProfile -Command "$path=Join-Path ([Environment]::GetFolderPath('Startup')) 'RemoteTgBot.lnk'; if(Test-Path -LiteralPath $path){Remove-Item -LiteralPath $path -ErrorAction Stop}"
:end
pause
