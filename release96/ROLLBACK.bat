@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0installer\Release-Menu.ps1" -Mode Rollback
set "RESULT=%ERRORLEVEL%"
echo.
echo Result code: %RESULT%
pause
exit /b %RESULT%
