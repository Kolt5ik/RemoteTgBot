@echo off
chcp 65001 >nul
cd /d "%~dp0"
echo Вход изменит аккаунт Claude Code на этом ПК. Вводи пароль только на сайте Claude.
"%USERPROFILE%\.local\bin\claude.exe" auth login --claudeai
if not errorlevel 1 Monitor.exe --claude-usage
pause
