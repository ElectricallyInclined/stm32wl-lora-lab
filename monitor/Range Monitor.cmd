@echo off
pwsh.exe -NoProfile -File "%~dp0Monitor.ps1" %*
if errorlevel 1 pause
