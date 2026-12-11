@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Restore-F7Research.ps1" -GameRoot "%~dp0"
if errorlevel 1 (
  echo Restore failed; verify the backup and game folder.
  pause
  exit /b 1
)
pause
