@echo off
rem Requiere Visual Studio 2022 (C++), CMake y Git.
cd /d "%~dp0\.."
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 || goto :error
cmake --build build --config Release --parallel || goto :error
ctest --test-dir build -C Release --output-on-failure || goto :error
echo LISTO. Copia build\VYBE_artefacts\Release\VST3\VYBE.vst3 a "C:\Program Files\Common Files\VST3"
pause
exit /b 0
:error
echo Ha fallado la compilacion.
pause
exit /b 1
