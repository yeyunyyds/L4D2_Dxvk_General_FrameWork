@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0b580-ldb-remix-test.ps1" -Mode Run -GameDir "%~1"
set "RESULT=%ERRORLEVEL%"
echo.
echo Tool exit code: %RESULT%. This is not a game-image verdict; upload the result ZIP.
pause
exit /b %RESULT%
