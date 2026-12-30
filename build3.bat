@echo off
rem Like build2.bat, but it stays open: pull and build, then
rem   Space: pull and build again,  R: run archstruct (and stay),  T: run the tests,  Q or Esc: close.
rem (Close archstruct before building again: Windows won't let a running archstruct.exe be replaced.)
setlocal
cd /d "%~dp0"

:again
cls
echo === Pulling ===
git remote get-url origin >nul 2>nul
if errorlevel 1 (
  echo No GitHub repo is connected to this folder yet: skipped.
  goto build
)
git pull --ff-only
if errorlevel 1 (
  echo.
  echo === The pull failed ^(local changes in the way, or no network^): the messages above say why. Nothing was built. ===
  goto ask
)

:build
call "%~dp0build.bat" nopause

:ask
set "APP=build\Release\archstruct.exe"
if not exist "%APP%" set "APP=build\archstruct.exe"
set "TESTS=build\Release\archstruct-tests.exe"
if not exist "%TESTS%" set "TESTS=build\archstruct-tests.exe"
echo.
rem the commit this build is of
git log -1 --format="%%h  %%ad  %%s" --date=short 2>nul
echo.
echo Space: pull and build again    R: run archstruct    T: run the tests    Q: close
rem (choice can't take Space, so PowerShell reads the key)
for /f "usebackq delims=" %%k in (`powershell -NoProfile -Command "[Console]::ReadKey($true).Key"`) do set "KEY=%%k"
if /i "%KEY%"=="Spacebar" goto again
if /i "%KEY%"=="R" (
  if exist "%APP%" (start "" "%APP%") else (echo archstruct hasn't been built yet.)
  goto ask
)
if /i "%KEY%"=="T" (
  if exist "%TESTS%" ("%TESTS%") else (echo The tests haven't been built yet.)
  goto ask
)
if /i "%KEY%"=="Q" exit /b 0
if /i "%KEY%"=="Escape" exit /b 0
goto ask
