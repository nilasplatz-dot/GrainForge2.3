@echo off
REM Voraussetzungen: Visual Studio 2022 (Workload "Desktopentwicklung mit C++"), CMake, Git
REM Dieses Skript im "x64 Native Tools Command Prompt for VS 2022" oder normaler CMD ausfuehren.
cmake -B build -G "Visual Studio 17 2022" -A x64 || goto :err
cmake --build build --config Release --target GrainForge_VST3 --parallel || goto :err
echo.
echo Fertig: build\GrainForge_artefacts\Release\VST3\GrainForge.vst3
echo Diesen Ordner nach C:\Program Files\Common Files\VST3\ kopieren (Admin-Rechte noetig).
goto :eof
:err
echo Build fehlgeschlagen.
exit /b 1
