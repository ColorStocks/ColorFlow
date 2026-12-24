<p align="center"><img src="docs/logo.png" alt="ColorFlow logo" width="160"></p>
<h1 align="center">ColorFlow</h1>
<p align="center">A free, open-source video editor for Windows, built with C++, SDL2, Dear ImGui and FFmpeg.</p>

<!-- SCREENSHOT: save it as docs/screenshot.png, then delete this line and the closing line below
<p align="center"><img src="docs/screenshot.png" alt="ColorFlow editor" width="900"></p>
-->

## Contents
[Features](#features) · [Installation](#installation) · [Quick start](#quick-start) · [Shortcuts](#shortcuts) · [Building](#building-from-source) · [Limitations](#known-limitations) · [License](#license)

## Features

**Editing**
- Multi-track timeline with trimming, snapping, magnet mode and markers
- Keyframes for position, scale, rotation, opacity and volume
- Easing curve editor with presets, bounce, elastic and steps
- Mirror, vertical flip and animatable 3D perspective
- Speed control, fades and simple transitions
- Color filters, brightness, contrast and saturation
- Multi-line text (`Shift+Enter`) with font, size, color, outline, shadow and alignment
- Fit, fill and crop for any aspect ratio

**Audio**
- Waveforms, mute, normalize and voiceover recording

**Export**
- MP4 (H.264 or H.265), MP3 and WAV
- NVIDIA NVENC, AMD AMF and Intel Quick Sync, with CPU fallback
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
| `Ctrl+C` / `Ctrl+V` | Copy and paste a clip or keyframe |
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
| Double-click on preview | Fit the layer to the screen |

## Building from source
Requirements: CMake, Git, Visual Studio Build Tools with C++, FFmpeg and an internet connection. `scripts\install_requirements.bat` installs them with winget.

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
- No effects library, masks, blending modes, LUTs or speed curves yet
- Timeline thumbnails repeat the first frame
- No track locking, mute or solo, and no multi-clip selection

## Contributing
Bug reports and pull requests are welcome. When reporting a bug, include your Windows version, GPU, the video format and the steps to reproduce it.

## License
ColorFlow is released under the [MIT License](LICENSE). The installer bundles FFmpeg 7.1.1, licensed under the GPL ([build and source information](https://github.com/GyanD/codexffmpeg)).
