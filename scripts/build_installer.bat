@echo off
cd /d "%~dp0.."
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release || goto fail
cmake --build build --config Release --parallel || goto fail
if not exist dist mkdir dist
set "EXE=build\Release\ColorFlow.exe"
if not exist "%EXE%" set "EXE=build\ColorFlow.exe"
copy /y "%EXE%" dist\ >nul || goto fail
set "V=ffmpeg-7.1.1-essentials_build"
if exist dist\ffmpeg.exe if exist dist\ffprobe.exe if exist dist\FFmpeg-LICENSE.txt goto nsis
echo Downloading FFmpeg...
curl -fL -o build\ffmpeg.zip https://github.com/GyanD/codexffmpeg/releases/download/7.1.1/%V%.zip || goto fail
tar -xf build\ffmpeg.zip -C build || goto fail
copy /y build\%V%\bin\ffmpeg.exe dist\ >nul || goto fail
copy /y build\%V%\bin\ffprobe.exe dist\ >nul || goto fail
copy /y build\%V%\LICENSE dist\FFmpeg-LICENSE.txt >nul || goto fail
:nsis
set "NSIS=%ProgramFiles(x86)%\NSIS\makensis.exe"
if not exist "%NSIS%" winget install -e --id NSIS.NSIS
if not exist "%NSIS%" goto fail
"%NSIS%" installer\installer.nsi || goto fail
echo.
echo DONE: %cd%\ColorFlow-Setup.exe  (this is the installer)
if not defined CI pause
exit /b 0
:fail
echo.
echo FAILED: the installer was NOT created. See the message above.
if not defined CI pause
exit /b 1
