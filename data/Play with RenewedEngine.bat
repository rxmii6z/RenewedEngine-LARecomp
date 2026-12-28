@echo off
rem Starts the game directly. LARecomp's launcher makes Windows ignore the mod's MFReadWrite.dll: the game then starts without the mod.
cd /d "%~dp0"
if not exist "larecomp.exe" (
  echo larecomp.exe is not in this folder.
  echo Extract everything in the zip to LARecomp's "game" folder, then start this file from there.
  pause
  exit /b 1
)
start "" "larecomp.exe" %*
