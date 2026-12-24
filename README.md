# ColorFlow

A video editor for Windows, written in C++ with SDL2, Dear ImGui and FFmpeg.

## Install
Download `ColorFlow-Setup.exe` from **Releases** and follow the installer.

## Build
Requires CMake, Git and Visual Studio Build Tools (C++). Run `build.bat`.

To create the installer, put `ColorFlow.exe`, `ffmpeg.exe`, `ffprobe.exe` and `FFmpeg-LICENSE.txt` in `dist/`, then run `makensis installer.nsi` (NSIS).

## License
Code under the MIT license. The installer bundles FFmpeg 7.1.1 (GPL), from https://github.com/GyanD/codexffmpeg
