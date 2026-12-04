@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0b580-ldb-remix-test.ps1" -Mode Snapshot -GameDir "%~1"
set "RESULT=%ERRORLEVEL%"
echo.
echo Snapshot exit code: %RESULT%. Close the game to finish the main test and collect one ZIP.
pause
exit /b %RESULT%
