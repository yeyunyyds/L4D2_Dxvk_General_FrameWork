@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0b580-rtx-test.ps1" -Mode Run -GameDir "%~1"
set "RESULT=%ERRORLEVEL%"
echo.
echo Test command exit code: %RESULT%
pause
exit /b %RESULT%
