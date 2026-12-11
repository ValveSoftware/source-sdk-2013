@echo off
rem Installs or updates the mod, or only adds songs. Double-click to run.
rem Uses install.ps1 from this folder, or downloads it from the latest release.
rem Added for this mod; not part of Valve's Source SDK.
setlocal

set "SCRIPT=%~dp0install.ps1"
if exist "%SCRIPT%" goto run

set "SCRIPT=%TEMP%\mod_hl2mp_install.ps1"
echo Downloading the installer...
powershell -NoProfile -ExecutionPolicy Bypass -Command "[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12; Invoke-WebRequest -UseBasicParsing -Uri 'https://github.com/bharp8/game/releases/latest/download/install.ps1' -OutFile $env:TEMP\mod_hl2mp_install.ps1"
if errorlevel 1 goto failed

:run
powershell -NoProfile -ExecutionPolicy Bypass -File "%SCRIPT%"
if errorlevel 1 goto failed
pause
exit /b 0

:failed
echo.
echo Install failed. See the messages above.
pause
exit /b 1
