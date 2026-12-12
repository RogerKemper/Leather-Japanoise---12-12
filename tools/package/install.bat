@echo off
rem Installs Leather Sound Module for all users. Right-click this file -> "Run as administrator".
set "SRC=%~dp0Leather Sound Module.vst3"
set "DST=%CommonProgramFiles%\VST3\Leather Sound Module.vst3"
if not exist "%SRC%" ( echo Cannot find "%SRC%" - unzip the whole download first. & pause & exit /b 1 )
xcopy "%SRC%" "%DST%\" /E /I /Y >nul
if errorlevel 1 ( echo Copy failed. Run this file as administrator. & pause & exit /b 1 )
echo Installed to "%DST%"
echo In Reaper: Options - Preferences - Plug-ins - VST - Re-scan, then add "Leather Sound Module" from the FX browser.
pause
