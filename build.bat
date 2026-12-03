@echo off
rem Baut bin\holiday_port.exe mit den MSVC Build Tools 2022, CMake und Ninja.
setlocal
set "VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if exist "%VCVARS%" goto found
echo vcvars64.bat nicht gefunden - Pfad in build.bat anpassen.
exit /b 1
:found
call "%VCVARS%" >nul 2>nul || exit /b 1
if exist third_party\SDL3-3.4.20\cmake\SDL3Config.cmake goto deps
powershell -NoProfile -ExecutionPolicy Bypass -File tools\fetch_deps.ps1 || exit /b 1
:deps
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release >build_configure.log 2>&1 || (type build_configure.log & exit /b 1)
cmake --build build || exit /b 1
echo OK: bin\holiday_port.exe
