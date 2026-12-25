# Changelog

## 1.4.0
**Changed**
- Installer bundles FFmpeg 7.0.2, so NVENC works with older NVIDIA drivers
- GPU acceleration is now NVIDIA only (NVENC export, CUDA decoding); AMD AMF and Intel Quick Sync were removed
- Dropping a clip on a busy track opens a new track there

**Added**
- Layers outside the frame are shown dimmed and can be selected and dragged
- `Ctrl` + wheel zooms out the preview

## 1.3.0
**Added**
- Motion blur per layer, with adjustable shutter angle
- Parent & Link: child layers follow the parent's position, scale and rotation
- Camera Shake effect on the timeline
- Motion blur of footage follows the direction of movement (motion estimation)

**Changed**
- New CF logo in the app, the executable and the installer

## 1.2.0
Stability and performance.

**Fixed**
- Freeze when pressing Play on a PC with no audio output
- Crash or lost timeline when opening a damaged project
- Wrong preview size after an export failed to start
- Exporting over a file used in the project is now refused
- A new FFmpeg process every few frames past the end of a video
- Curly quotes, dashes and other characters broken in text layers
- Half-written export left behind when closing during an export
- Preview textures after the graphics device is reset
- File names with `%` could be changed by the command line

**Faster and lighter**
- FFmpeg starts directly, without `cmd.exe`, and stops at once when seeking
- Decoders far from the playhead are released
- Export audio is written in blocks instead of all in memory
- Faster chroma key
- About 30 fps when idle, and autosave only when something changed

## 1.1.0
- Chroma key, speed curves, paste and drag images from the browser
