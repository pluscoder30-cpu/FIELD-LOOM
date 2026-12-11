@echo off
rem build-windows.cmd - FIELD LOOM(tm): the one-command Windows
rem build (MinGW-w64).
rem
rem   build-windows.cmd
rem
rem What it does, in order:
rem   1. Checks for the MinGW-w64 gcc on PATH. If it is missing,
rem      prints the exact MSYS2 install steps and stops.
rem   2. Builds the vendored blink objects per-file with blink's
rem      own flags (exactly as the Makefile builds them, minus
rem      the four display/JIT units the tree does not compile),
rem      then field-vm.exe from the field-vm binary's own sources
rem      in one gcc line with shim_windows.c in place of
rem      shim_posix.c.
rem   3. If python is available, proves the build with the
rem      package's own verification (checks\verify_package.py -
rem      on Windows it expects the Shuttle's core_unavailable
rem      refusal, which is the platform-correct result).
rem
rem Windows scope, as the README states it: the RISC-V core is
rem ready by construction; the x86_64 user-mode core's vendored
rem sources are POSIX (Linux-only upstream); the x86_64sys core
rem (PHI SHUTTLE) refuses by name through the agent protocol in
rem this build (core_unavailable) - its session's child-process
rem model is Linux-only here, so no Bochs child is built or
rem needed on Windows.
rem
rem STATUS: this script has NOT been run on Windows. The verified
rem build is the Linux ./build.sh (make build + verification).
rem Every step below mirrors that verified build's source set
rem and flags; treat the first Windows run as a verification run
rem and keep its output.
setlocal
set CC=gcc
set SRC=field-vm\src

where %CC% >nul 2>nul
if errorlevel 1 (
  echo MISSING: MinGW-w64 gcc ^(command 'gcc' not found on PATH^)
  echo.
  echo Install it once, through MSYS2:
  echo   1. Download and run the installer from https://www.msys2.org
  echo   2. Open the "MSYS2 UCRT64" terminal and run:
  echo        pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-zlib
  echo   3. Add C:\msys64\ucrt64\bin to your Windows PATH
  echo      ^(Settings - Environment Variables^), then open a NEW
  echo      terminal so the PATH change takes effect.
  echo   4. Run build-windows.cmd again.
  echo.
  echo BUILD STOPPED: no compiler found.
  exit /b 1
)

if not exist build mkdir build
if not exist build\blink mkdir build\blink

echo [1/3] disassembler (disasm.c + the Zydis amalgamation)
%CC% -std=gnu11 -O1 -Wall -I%SRC% -I%SRC%\zydis -c -o build\disasm.o %SRC%\disasm.c
if errorlevel 1 goto :fail
%CC% -std=gnu11 -O1 -w -I%SRC%\zydis -c -o build\Zydis.o %SRC%\zydis\Zydis.c
if errorlevel 1 goto :fail

echo [2/3] the vendored blink objects (the x86_64 user-mode core's sources)
for %%F in (%SRC%\blink\*.c) do (
  if /i not "%%~nxF"=="bios.c" if /i not "%%~nxF"=="cga.c" if /i not "%%~nxF"=="mda.c" if /i not "%%~nxF"=="jitflush.c" (
    %CC% -std=gnu11 -O1 -fno-common -fpie -pthread -D_GNU_SOURCE -D_DEFAULT_SOURCE -D_BSD_SOURCE -D_DARWIN_C_SOURCE -D_FILE_OFFSET_BITS=64 -w -I%SRC% -c -o build\blink\%%~nF.o %%F
    if errorlevel 1 goto :fail
  )
)

echo [3/3] field-vm.exe
%CC% -O2 -I%SRC% -I%SRC%\zydis -o field-vm.exe %SRC%\main.c %SRC%\agent.c %SRC%\memtool.c %SRC%\vm_session.c %SRC%\x64_session.c %SRC%\syscore\sys_session.c %SRC%\field_gpu.c %SRC%\field_memory.c %SRC%\fjson.c %SRC%\sha256.c %SRC%\md5.c %SRC%\diagnose.c build\disasm.o build\Zydis.o build\blink\*.o %SRC%\shim_windows.c -lm -pthread -lz
if errorlevel 1 goto :fail
echo built field-vm.exe

where python >nul 2>nul
if errorlevel 1 (
  echo.
  echo NOTE: python not found, so the verification step was
  echo skipped. Install python3 from https://www.python.org and
  echo run:  python checks\verify_package.py
  goto :done
)
echo.
echo Verifying the build (checks\verify_package.py)...
python checks\verify_package.py
if errorlevel 1 (
  echo.
  echo VERIFICATION FAILED - the build compiled but the package
  echo checks did not pass. Keep the output above; on Windows the
  echo expected Shuttle result is the core_unavailable refusal.
  exit /b 1
)

:done
echo.
echo BUILD OK
echo   drive it:   field-loom.cmd            (resident agent, fresh store)
echo   or the GUI: field-loom.cmd gui
echo   quickstart: DRIVE-CARD.md - the full manual is AGENT-MANUAL.md
endlocal
exit /b 0

:fail
echo.
echo BUILD FAILED at the step above. The message from gcc names
echo the file and the error; if it is a missing header or library,
echo the MSYS2 packages are mingw-w64-ucrt-x86_64-gcc and
echo mingw-w64-ucrt-x86_64-zlib (see the top of this script).
exit /b 1
