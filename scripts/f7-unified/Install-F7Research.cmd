@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Install-F7Research.ps1" -GameRoot "%~dp0"
if errorlevel 1 (
  echo Installation failed. No game files should be changed unless a backup exists.
  pause
  exit /b 1
)
pause
