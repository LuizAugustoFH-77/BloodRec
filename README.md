# BloodRec

**[Download for Windows x64](https://github.com/LuizAugustoFH-77/BloodRec/releases/latest/download/BloodRec.exe)** · [Release notes and checksums](https://github.com/LuizAugustoFH-77/BloodRec/releases/latest) · [Guia em português](docs/GUIA.pt-BR.md)

Record a monitor or a single window, mix system audio with your microphone, and save an MP4. BloodRec runs from one executable. The interface and recording controls are written in [Blood](https://github.com/anomalyco/blood), with a C11 layer for Windows APIs.

![BloodRec in Portuguese with capture, audio, and video controls](docs/bloodrec.png)

## Features

- Capture a monitor with DXGI Desktop Duplication or a selected window with Windows.Graphics.Capture. Include or hide the cursor.
- Record H.265/HEVC or H.264/AVC with AMD AMF, with a Media Foundation H.264 fallback. Choose QVBR, CQP or VBR rate control and a quality preset.
- Capture system audio and microphone input with selectable devices, independent gain controls and AAC audio.
- Take PNG screenshots, pause and resume recordings, and optionally compress existing videos to 10-bit AV1 using FFmpeg.
- Use the native English or Portuguese interface, optional preview, recording overlay and system tray controls.

## Requirements

- Windows x64 with Media Foundation and a Direct3D 11-compatible GPU. Build 19041 or later is recommended for cursor control and excluding the recorder from capture.
- If Windows reports a missing `VCRUNTIME140.dll`, install the [Microsoft Visual C++ x64 Redistributable](https://aka.ms/vc14/vc_redist.x64.exe).
- An available AMD AMF encoder or compatible Media Foundation H.264 encoder. Codec and encoder availability depend on the system and drivers.
- For optional AV1 compression, `ffmpeg` and `ffprobe` on `PATH`. Use an FFmpeg build with `libsvtav1`.

## Getting started

1. Run `BloodRec.exe`. The default language is Portuguese. Select **PT** in the toolbar to switch to English.
2. Under **Capture**, select a monitor or window, and choose cursor and audio options. Under **Video**, choose resolution, frame rate, quality and codec.
3. Choose the output folder with the pencil icon. Use the folder icon to open it.
4. Select **Record** or press `F9`. Press `F9` again to stop, or `F10` to pause and resume. `F12` saves a PNG screenshot.

Select **Preview** to check the framing. Open **Settings** for the three-second countdown, overlay, capture exclusion, tray behavior, rate control, audio bitrate and gains. H.264 also offers fragmented MP4. Press `Esc` to return.

By default, closing the window leaves BloodRec in the system tray. Right-click the tray icon and choose **Exit** to quit.

| Shortcut | Action |
|---|---|
| `F9` | Start or stop recording, or cancel countdown |
| `F10` | Pause or resume recording |
| `F12` | Save a PNG screenshot |
| `F11` or `Alt+Enter` | Toggle fullscreen |
| `Esc` | Close a menu, cancel countdown, leave settings or exit fullscreen |

The recording and screenshot shortcuts are global. Fullscreen and `Esc` apply to the application window.

## Configuration and migration

BloodRec stores settings in `%APPDATA%\BloodRec\config.json` and saves recordings and screenshots by default in `%USERPROFILE%\Videos\BloodRec`. The last recording's diagnostic log is stored at `%APPDATA%\BloodRec\logs\last_session.log`.

If the BloodRec configuration is absent, the app reads `%APPDATA%\FluxRec\config.json` when available, including its output folder setting. Subsequent saves use the BloodRec configuration path. Existing recordings and the old configuration are left in place.

## Command line

```powershell
# Inspect devices and eligible windows (JSON)
.\BloodRec.exe --probe
.\BloodRec.exe --windows

# Record a monitor or a selected window
.\BloodRec.exe --record-seconds 10 --source monitor --codec hevc --rc qvbr --preset economic --res 1080p --fps 60 --out clip.mp4
.\BloodRec.exe --record-seconds 30 --source window --window "Game" --codec h264 --preset balanced

# Save a screenshot or compress an existing video
.\BloodRec.exe --screenshot --out screen.png
.\BloodRec.exe --compress clip.mp4 --crf 38 --speed 7

# View the last session log or CLI help in English
.\BloodRec.exe --last-log
.\BloodRec.exe --help --lang en
```

| Recording option | Values or effect |
|---|---|
| `--record-seconds N` | 0.5 to 600 seconds in CLI mode |
| `--source` | `monitor` or `window` |
| `--window "Title"` | Select a window by title |
| `--res` | `native`, `1440p`, `1080p`, `900p`, `720p` |
| `--fps` | `30`, `60`, `120` |
| `--codec` | `hevc` or `h264` |
| `--rc` | `qvbr`, `cqp`, `vbr` |
| `--preset` | `ultra`, `economic`, `balanced`, `high` |
| `--no-audio` | Disable both audio inputs |
| `--standard-mp4` | Disable fragmented MP4 for H.264 |
| `--pause-at S` | Test pause and resume for 800 ms at second S |
| `--out path.mp4` | Choose the output file |

AV1 compression accepts `--crf 18..50` and `--speed 4..10`. It keeps the original but replaces any existing output with the same `_av1.mp4` name.

## Build

The supplied [build.ps1](build.ps1) uses the following tools.

- [Blood 0.0.23](https://github.com/anomalyco/blood/releases/tag/v0.0.23) at `%USERPROFILE%\.blood\toolchains\v0.0.23\bin` or on `PATH`.
- LLVM tools at `C:\Program Files\LLVM\bin`, including `clang.exe`, `lld-link.exe` and `llvm-rc.exe`.
- Visual Studio 2019 or 2022 C++ Build Tools and a Windows SDK, installed at one of the locations listed in the script.

From PowerShell in the project directory, run:

```powershell
.\build.ps1
```

The script compiles Windows resources, initializes the MSVC environment, runs `blood check`, `blood lint` and `blood test`, builds `BloodRec.exe`, then embeds its icon and product resources.

## Limitations

- If AMF initialization fails, Media Foundation attempts H.264 even when you selected HEVC. Encoder support and rate-control behavior vary by hardware and driver.
- For H.264 with AMF, BloodRec can request fragmented MP4. If that sink is unavailable, it may use regular MP4. HEVC uses regular MP4. An interrupted recording is not guaranteed to be recoverable.
- Recording suspends preview updates. Automatic refresh normally requires the foreground window. Window capture depends on Windows and the target window. A system capture border may remain visible.
- AV1 compression is a separate post-recording step and requires the optional FFmpeg tools described above.

For implementation details, see [architecture](docs/ARCHITECTURE.md). For contribution guidance, see [CONTRIBUTING.md](CONTRIBUTING.md).
