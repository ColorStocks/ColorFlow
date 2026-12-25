@echo off
cd /d "%~dp0.."
where cmake >nul 2>nul || (echo Install: winget install Kitware.CMake & goto done)
where git >nul 2>nul || (echo Install: winget install Git.Git & goto done)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release || goto fail
cmake --build build --config Release --parallel || goto fail
set "EXE=build\Release\ColorFlow.exe"
if not exist "%EXE%" set "EXE=build\ColorFlow.exe"
copy /y "%EXE%" . >nul || goto fail
rem FFmpeg 7.0.2 next to the exe: newer versions require a much newer NVIDIA driver
set "V=ffmpeg-7.0.2-essentials_build"
if exist ffprobe.exe ffmpeg.exe -version 2>nul | findstr /c:"version 7.0.2" >nul && goto run
echo Downloading FFmpeg 7.0.2...
curl -fL -o build\ffmpeg.zip https://github.com/GyanD/codexffmpeg/releases/download/7.0.2/%V%.zip || goto nofx
tar -xf build\ffmpeg.zip -C build || goto nofx
copy /y build\%V%\bin\ffmpeg.exe . >nul || goto nofx
copy /y build\%V%\bin\ffprobe.exe . >nul || goto nofx
:run
start "" ColorFlow.exe
goto done
:nofx
echo.
echo Could not download FFmpeg. Check your internet connection, close ColorFlow and try again.
goto done
:fail
echo.
echo Build failed. You need Visual Studio Build Tools with "Desktop development with C++".
:done
pause
