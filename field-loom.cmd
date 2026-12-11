@echo off
rem field-loom.cmd - FIELD LOOM(tm) launcher (Windows).
rem
rem   field-loom.cmd          resident agent, fresh field store
rem   field-loom.cmd gui      the desktop GUI
rem
rem Why a launcher at all: the machine's paths (the field layer,
rem the firmware defaults) resolve relative to the package root,
rem and the standing rule is one fresh field store per run. This
rem script puts you in the package root, points FIELD_STORE_DIR
rem at a new store under .\stores\, and starts the machine.
rem
rem STATUS: not run on Windows (the verified runs are Linux).
rem field-vm.exe comes from build-windows.cmd; the Shuttle core
rem refuses by name in the Windows build (core_unavailable) -
rem the RISC-V core is the Windows build's working core.
setlocal
cd /d %~dp0

if not exist field-vm.exe (
  echo field-vm.exe not found - build first:  build-windows.cmd
  exit /b 1
)

if "%~1"=="gui" (
  where python >nul 2>nul
  if errorlevel 1 (
    echo python not found - the GUI needs python3 from https://www.python.org
    exit /b 1
  )
  python gui\field_loom_gui.py
  exit /b 0
)

if not "%~1"=="" if not "%~1"=="agent" (
  echo usage: field-loom.cmd [agent^|gui]
  exit /b 2
)

set STORE=%CD%\stores\run-%RANDOM%-%RANDOM%
if not exist stores mkdir stores
if not exist "%STORE%" mkdir "%STORE%"
echo field store: %STORE%
set FIELD_STORE_DIR=%STORE%
field-vm.exe agent
endlocal
