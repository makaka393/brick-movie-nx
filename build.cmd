@echo off
rem Builds the port on Windows 10 or 11. Drop the folder with your game on this file, or start it and pick the folder.
rem What it does is in windows\build.ps1.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0windows\build.ps1" %*
set RESULT=%ERRORLEVEL%
pause
exit /b %RESULT%
