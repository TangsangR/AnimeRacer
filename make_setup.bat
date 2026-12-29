@echo off
setlocal
rem Builds installer\AnimeRacer-Setup-<version>.exe with Inno Setup 6.
set "ISCC=%LOCALAPPDATA%\Programs\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" set "ISCC=%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" (
  echo Inno Setup 6 was not found. Install it from https://jrsoftware.org/isdl.php
  exit /b 1
)
"%ISCC%" "%~dp0installer.iss" || exit /b 1
echo.
echo Setup written to installer\
endlocal
