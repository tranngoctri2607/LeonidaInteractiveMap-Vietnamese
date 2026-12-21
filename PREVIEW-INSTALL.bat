@echo off
setlocal
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0installer\Install-NativeMap.ps1" -Interactive %*
set "RESULT=%ERRORLEVEL%"
echo.
echo This was a read-only preview. No game file was installed.
pause
exit /b %RESULT%
