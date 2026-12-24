@echo off
winget install -e --id Git.Git
winget install -e --id Kitware.CMake
winget install -e --id Gyan.FFmpeg
winget install -e --id Microsoft.VisualStudio.2022.BuildTools --override "--passive --wait --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
echo Close this window, restart your PC and run scripts\build.bat
pause
