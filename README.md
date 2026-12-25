<p align="center"><img src="docs/logo.png" alt="ColorFlow logo" width="160"></p>
<h1 align="center">ColorFlow</h1>
<p align="center">A free, open-source video editor for Windows, built with C++, SDL2, Dear ImGui and FFmpeg.</p>

<!-- SCREENSHOT: save it as docs/screenshot.png, then delete this line and the closing line below
<p align="center"><img src="docs/screenshot.png" alt="ColorFlow editor" width="900"></p>
-->

**Version 1.3.0** · [Changelog](CHANGELOG.md)

## Contents
[Features](#features) · [Installation](#installation) · [Quick start](#quick-start) · [Shortcuts](#shortcuts) · [Building](#building-from-source) · [Limitations](#known-limitations) · [License](#license)

## Features

**Editing**
- Multi-track timeline with trimming, snapping, magnet mode and markers
- Keyframes for position, scale, rotation, opacity and volume
- Parent & Link: child layers follow the parent's position, scale and rotation
- Motion blur per layer, with adjustable shutter angle
- Effects tab in the properties panel, with motion blur and Camera Shake
- Camera Shake effect that shakes every layer on the tracks below it
- Easing curve editor with presets, bounce, elastic and steps
- Mirror, vertical flip and animatable 3D perspective
- Speed control, fades and simple transitions
- Chroma key with color picker, softness and spill removal
- Speed curves with presets and editable points
- Paste or drag images straight from the browser
- Color filters, brightness, contrast and saturation
- Multi-line text (`Shift+Enter`) with font, size, color, outline, shadow and alignment
- Fit, fill and crop for any aspect ratio

**Audio**
- Waveforms, mute, normalize and voiceover recording

**Export**
- MP4 (H.264 or H.265), MP3 and WAV
- NVIDIA NVENC acceleration (NVIDIA only), with CPU fallback
- Bitrate options and presets for YouTube, TikTok/Reels and square posts

**Projects**
- Save, Save As, autosave and autosave recovery

## Installation
1. Download `ColorFlow-Setup.exe` from **Releases**.
2. Run it and choose the install folder.

Requires 64-bit Windows. FFmpeg is included.

The installer is not code-signed, so Windows SmartScreen may show a warning. Click **More info**, then **Run anyway**.

## Quick start
1. Create a new project and import your videos, images or audio.
2. Click **Add to timeline**, or drag the media onto a track.
3. Cut with `B`, drag clip edges to trim, and adjust the selected clip in the properties panel.
4. Open **Export**, pick the format and save the file.

## Shortcuts

| Keys | Action |
|---|---|
| `Space` | Play or pause |
| `B` or `S` | Split at the playhead |
| `Q` / `W` | Trim the selected clip before / after the playhead |
| `Delete` or `Backspace` | Delete the selected clip or keyframe |
| `Ctrl+C` / `Ctrl+V` | Copy and paste a clip or keyframe; `Ctrl+V` also pastes images, files and text copied in Windows |
| `Ctrl+Shift+V` | Paste properties onto the selected clip |
| `Ctrl+D` | Duplicate clip |
| `Ctrl+Z` / `Ctrl+Y` | Undo / redo |
| `Ctrl+S` / `Ctrl+Shift+S` | Save / Save As |
| `Ctrl+O` | Reload the current project |
| `M` | Add or remove a marker |
| `N` / `P` | Toggle snapping / magnet |
| `←` / `→` | Step one frame |
| `Home` / `End` | Go to start / end |
| `Shift+Z` | Fit the timeline to the window |
| `Ctrl` + wheel | Zoom the timeline |
| Middle-button drag | Pan the timeline |
| Wheel on preview | Scale the selected layer |
| `Ctrl` + wheel on preview | Zoom out to see outside the frame |
| Double-click on preview | Fit the layer to the screen |

## Building from source
Requirements: CMake, Git, Visual Studio Build Tools with C++ and an internet connection. `scripts\build.bat` downloads FFmpeg 7.0.2 automatically. NVIDIA GPU acceleration requires driver 551.76 or newer. `scripts\install_requirements.bat` installs them with winget.

```bat
scripts\build.bat
```

To build the installer (downloads FFmpeg and installs NSIS if needed):

```bat
scripts\build_installer.bat
```

## Project layout

| Path | Contents |
|---|---|
| `src/` | Editor source code |
| `assets/` | Icon and installer artwork |
| `installer/` | NSIS script |
| `scripts/` | Windows build scripts |
| `docs/` | Images used by this README |

## Known limitations
- No effects library, masks, blending modes or LUTs yet
- Timeline thumbnails repeat the first frame
- No track locking, mute or solo, and no multi-clip selection

## Contributing
Bug reports and pull requests are welcome. When reporting a bug, include your Windows version, GPU, the video format and the steps to reproduce it.

## License
ColorFlow is released under the [MIT License](LICENSE). The installer bundles FFmpeg 7.0.2, licensed under the GPL ([build and source information](https://github.com/GyanD/codexffmpeg)).
