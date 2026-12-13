@echo off
rem Needs CMake and Visual Studio with the C++ desktop workload.
cd /d "%~dp0"
cmake -S . -B build || goto fail
cmake --build build --config Release --parallel || goto fail
start "" "build\Release\Archipelago.exe"
exit /b 0
:fail
echo Build failed. See README.md, section Build.
pause
exit /b 1
