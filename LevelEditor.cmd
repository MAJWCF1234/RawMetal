@echo off
setlocal
cd /d "%~dp0"

if exist "tools\Level Editor\RawMetal.exe" (
    start "" /d "%~dp0tools\Level Editor" "%~dp0tools\Level Editor\RawMetal.exe" %*
    exit /b 0
)

echo The Campaign Builder has not been built here yet.
echo Build it with "tools\Level Editor\Build.cmd", or download it:
echo https://github.com/MAJWCF1234/RawMetal/releases/latest
pause
exit /b 1
