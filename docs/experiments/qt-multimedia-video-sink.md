# Qt Multimedia + QVideoSink video playback: evaluation

Branch: `experiment/qt-multimedia-video-sink`. This replaced the libmpv
player; libmpv, its loader, the mpv configuration folder and
`--video-library-check` were removed. The current behaviour is described in
[formats and archives](../formats-and-archives.md#video-playback-optional);
this page keeps the evaluation measurements and findings.

## Why

libmpv was hard to ship on Linux: the cross-distro AppImage baseline (Ubuntu
18.04) only has an mpv too old for the render API, and distros ship
different libmpv sonames and builds. Building mpv and its dependency chain
ourselves is a large effort. Qt Multimedia needs only FFmpeg, which Qt already
builds and ships (LGPL) for its FFmpeg media backend.

## Design

- `src/video/qt_video_player.{h,cpp}`: owns `QMediaPlayer`, `QAudioOutput`
  and a `QVideoSink`. The sink's frames are taken on its thread; only the
  newest is kept and one queued delivery converts it with
  `QVideoFrame::toImage()`, so a slow GUI drops frames instead of queuing
  them. Archive members play from memory through `setSourceDevice(QBuffer)`.
- There is **no video widget**. `VideoPlaybackController` passes frames
  through `Callbacks::presentVideoFrame` to `ImageCanvas::setVideoFrame()`,
  which draws them like animation frames, so all view commands, mouse actions
  and overlays behave exactly as for images.
- Click-to-pause (formerly `MBTN_LEFT cycle pause` in KetupaView's mpv
  `input.conf`) and Space (formerly mpv's default binding) are implemented by
  the canvas and the controller.

## Results (2026-11-10, Arch Linux, Qt 6.12.0 system packages, FFmpeg n9.0.2, Debug build of KetupaView, KDE Wayland)

`ketupaview_qt_video_player_tests` (CTest, offscreen) decodes every fixture:
H.264 MP4, HEVC/AAC MKV, VP9/Opus WebM, AV1/Opus MP4, a 90°
display-rotated MP4, and the H.264 clip from memory. Checks frame size,
duration, pause, seek while paused, resume, volume/mute and that no frame
arrives after stop. The full suite passed at the time (36/36, with libmpv still present).

Frame cost, measured with `ketupaview_qt_video_player_tests --measure <file> 8`
(includes a synchronous canvas repaint per frame at 1280×720); decoding was
software (frames arrive as NV12 in CPU memory, `NoHandle`):

| Clip | Platform | Shown / received | toImage avg | Process CPU over 8 s |
|---|---|---|---|---|
| 720p30, rotated | offscreen (CPU conversion) | 240 / 240 | 3.9–4.2 ms | 6.5 s user |
| 1080p60 | offscreen | 480 / 480 | 5.2 ms | 7.2 s user |
| 2160p60 | offscreen | 380 / 480 (**~21% dropped**) | 20.5 ms | 7.4 s user |
| 720p30, rotated | Wayland (RHI conversion) | 240 / 240 | 2.3 ms | 6.7 s user |
| 1080p60 | Wayland | 479 / 480 | 2.7–3.1 ms | 6.4 s user |
| 2160p60 | Wayland | 474 / 480 | 7.3 ms | 5.3 s user |

With a real window Qt converts frames on the GPU, so 4K60 nearly keeps up;
offscreen (no RHI) it does not. The first frame's conversion is slow
(20–66 ms) while the converter initializes.

Verified in the real application window (Wayland): a display-rotated MP4
plays upright and the status bar shows the rotated size.

### Finding: rotation metadata

`QVideoFrame::toImage()` already applies the **surface format's** rotation,
which is where the FFmpeg backend puts a file's display matrix. Only the
frame's own `rotation()`/`mirrored()` must be applied on top. The first
version applied both and showed rotated videos upside down; the
`video_clip_rotated90.mp4` fixture now covers it (size only — orientation was
checked visually).

## Lost compared with mpv

- The user's mpv folder (mpv.conf, scripts, input.conf), forwarding unbound
  keys to mpv, mpv's on-screen controller and filters.
- One seek mode (no fast keyframe seek while dragging).
- No decoder-thread control. Hardware decoding is chosen by Qt automatically
  and can only be steered with private environment variables
  (`QT_FFMPEG_DECODING_HW_DEVICE_TYPES`).

## Not verified

- X11 and a hardware-decoded path (no VA-API/VDPAU decoding happened here).
- A packaged Windows build (windeployqt + `package-release.ps1`) and Windows
  playback in a desktop session.
- The Ubuntu 18.04 conda-forge AppImage environment: whether conda-forge's
  `qt6-multimedia` and FFmpeg work there is the key open question.
- Release-build CPU numbers; large 4K files with audio; A/V sync by ear.
- Packaging and FFmpeg licence/source obligations. Note that Arch's system
  FFmpeg is a GPL build; a shipped build must be LGPL like Qt's.
