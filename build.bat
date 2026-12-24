@echo off
cd /d "%~dp0"
where cmake >nul 2>nul || (echo Instale: winget install Kitware.CMake & goto fim)
where git >nul 2>nul || (echo Instale: winget install Git.Git & goto fim)
cmake -S . -B build || goto erro
cmake --build build --config Release --parallel || goto erro
copy /y build\Release\ColorFlow.exe . >nul || goto erro
where ffmpeg >nul 2>nul || (echo Falta o FFmpeg: winget install Gyan.FFmpeg  ^(depois reabra o terminal^) & goto fim)
start "" ColorFlow.exe
goto fim
:erro
echo.
echo Falhou. Precisa do Visual Studio Build Tools com "Desenvolvimento para desktop com C++".
:fim
pause
