@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0b580-ldb-remix-test.ps1" -Mode Recover -GameDir "%~1"
set "RESULT=%ERRORLEVEL%"
echo.
echo Recovery exit code: %RESULT%
pause
exit /b %RESULT%
