@echo off
cd /d "%~dp0.."
where cmake >nul 2>nul || (echo Install: winget install Kitware.CMake & goto done)
where git >nul 2>nul || (echo Install: winget install Git.Git & goto done)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release || goto fail
cmake --build build --config Release --parallel || goto fail
set "EXE=build\Release\ColorFlow.exe"
if not exist "%EXE%" set "EXE=build\ColorFlow.exe"
copy /y "%EXE%" . >nul || goto fail
where ffmpeg >nul 2>nul || (echo FFmpeg is missing: winget install Gyan.FFmpeg  ^(then reopen the terminal^) & goto done)
start "" ColorFlow.exe
goto done
:fail
echo.
echo Build failed. You need Visual Studio Build Tools with "Desktop development with C++".
:done
pause
