# BloodRec Architecture

BloodRec is a Windows desktop recorder. Blood code owns application state, configuration, CLI handling, localization, layout, and tests. The C11 layer integrates Win32, Direct2D/DirectWrite, capture, audio, and encoding APIs. `package.blood` links both native C sources and Windows libraries into a Windows-subsystem executable. `src/native.blood` declares the `WinSys` service and ABI structures corresponding to `native/bloodrec_win.h`.

## UI and preview

`src/app.blood` manages Studio state, hit-testing, English and Portuguese strings, and drawing through the native layer. Win32 events are consumed through a polling queue. The native layer owns the window, tray, hotkeys, overlay, and Direct2D/DirectWrite resources. F9 starts or stops recording, F10 pauses or resumes, F11 toggles full screen, and F12 takes a screenshot.

The layout adjusts to the available window size. With preview enabled at 1000 × 612 device-independent pixels or larger, the preview and timer sit beside two vertically stacked panels. Otherwise the panels sit side by side below the timer. A compact inline preview is available in a short window. Layout tests in `src/app.blood` cover multiple widths, heights, and preview states, but visual testing is still needed for text, scaling, and controls.

The preview uses a reusable GDI bitmap displayed through Direct2D. During idle, refreshes are normally limited to when the application is foreground, with a forced refresh also possible. Refreshes stop whenever recording is not idle. The UI displays a paused state during recording. The preview fits the source aspect ratio and can report an unavailable window or source.

At startup, DirectWrite checks the installed font families. Segoe UI, Consolas and Segoe MDL2 Assets provide fallbacks for the interface, timer and icons respectively. Window capture uses [CreateForWindow](https://learn.microsoft.com/en-us/windows/win32/api/windows.graphics.capture.interop/nf-windows-graphics-capture-interop-igraphicscaptureiteminterop-createforwindow) from build 18362. Build 19041 adds [cursor control](https://learn.microsoft.com/en-us/uwp/api/windows.graphics.capture.graphicscapturesession.iscursorcaptureenabled) and [window exclusion](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setwindowdisplayaffinity). Border and cursor settings are queried independently, so missing optional capture interfaces do not prevent recording.

## Recording pipeline

The native capture layer uses DXGI Desktop Duplication for monitor capture or Windows Graphics Capture for a window, D3D11 video processing for conversion to NV12, and AMD AMF for HEVC or H.264 encoding. NV12 textures are pooled, with AMF surface-release callbacks tracking when slots can be reused. Cursor capture uses a separate GDI-compatible texture when needed.

A capture worker handles frame acquisition and encoder submission. On the AMF path, a mux worker consumes queued samples and writes them through Media Foundation. If AMF initialization fails, the fallback uses the Media Foundation H.264 sink writer directly. WASAPI workers capture system audio and optional microphone input. Session diagnostics are buffered and saved to a log. Post-recording AV1 compression runs FFmpeg with SVT-AV1 in a separate worker and uses a temporary output before completing the new file. Actual performance and available encoders depend on the machine and workload.

Configuration calculates target and peak bitrates and quantizer values from codec, preset, resolution, and frame rate. The implementation includes VBR, QVBR, and CQP settings calibrated for AMD Polaris hardware. Estimates in the UI are approximations, and CQP has variable size without a bitrate cap.

### Reading the session log

The log at `%APPDATA%\BloodRec\logs\last_session.log` is replaced after a recording. Run `BloodRec.exe --last-log` to print it.

| Field | How to use it |
|---|---|
| `runtime` | Check the actual encoder, output resolution and use of fragmented MP4. |
| `summary` | Compare average FPS, dropped frames and maximum frame interval with the requested frame rate. |
| `stages_max_ms` | Check which recording stage took longest. Each maximum can come from a different frame. |
| `STALL` | Inspect recorder timing around a delayed frame. |
| `SOURCE_FREEZE` | Check whether the source stopped presenting new frames while BloodRec continued recording. |

## Preferences and migration

Preferences are read from `%APPDATA%\BloodRec\config.json` and saved there. If that file cannot be read, loading tries the former `%APPDATA%\FluxRec\config.json`. A custom output directory is retained. The old file is not removed, and loading alone does not write a new file. An existing but invalid BloodRec configuration uses defaults instead of loading the legacy file. When `APPDATA` is unavailable, the configuration path falls back to the current directory. The default language is Portuguese, and the default output folder is `%USERPROFILE%\Videos\BloodRec` when `USERPROFILE` is available.

## Build and file map

`build.ps1` runs checks, lint, tests, and the Blood build. It compiles `native/bloodrec.rc` with `llvm-rc` and uses `native/embed-resources.ps1` to add the icon and version resources after linking. The window and idle tray load the embedded icon. Recording and paused tray states use generated icons.

| File | Responsibility |
|---|---|
| `package.blood` | Package entry point, native sources, and link settings |
| `src/main.blood` | CLI commands and GUI bootstrap |
| `src/app.blood` | Studio state, localization, interaction, layout, and layout tests |
| `src/config.blood` | Preferences, migration, rate calculations, and output names |
| `src/config_tests.blood` | Configuration, parsing, formatting, and localization tests |
| `src/native.blood` | Blood declarations and wrappers for the native ABI |
| `src/probe.blood`, `src/util.blood` | Hardware probe decoding and utility functions |
| `native/bloodrec_win.h` | Shared native ABI |
| `native/bloodrec_capture.c` | Capture, encoding, audio, muxing, diagnostics, and compression |
| `native/bloodrec_gui.c` | Windowing, drawing, tray, overlay, hotkeys, and preview |
| `native/bloodrec.rc`, `native/bloodrec.ico` | Executable Windows resources and icon |
