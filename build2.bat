@echo off
rem Pull, then build (build.bat), then ask whether to run it. "build2.bat run" starts archstruct without asking.
setlocal
cd /d "%~dp0"
call :pull
if errorlevel 1 (
  echo.
  echo === The pull failed ^(local changes in the way, or no network^): the messages above say why. Nothing was built. ===
  pause
  exit /b 1
)
if "%~1"=="" (call "%~dp0build.bat" ask) else (call "%~dp0build.bat" %*)
exit /b %errorlevel%

:pull
echo === Pulling ===
git remote get-url origin >nul 2>nul
if errorlevel 1 (
  echo No GitHub repo is connected to this folder yet: skipped.
  exit /b 0
)
git pull --ff-only
exit /b %errorlevel%
