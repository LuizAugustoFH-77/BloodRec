# Contributing to BloodRec

Contributions and bug reports are welcome. Describe the problem and the behavior you observed, and keep changes focused.

## Build requirements

- Windows 11 x64 and PowerShell 5.1 or later.
- Blood 0.0.23 at `%USERPROFILE%\.blood\toolchains\v0.0.23\bin` or on `PATH`.
- LLVM tools, including `clang.exe`, `lld-link.exe`, and `llvm-rc.exe`, at `C:\Program Files\LLVM\bin`.
- Visual Studio 2019 or 2022 C++ Build Tools or Community, with the Windows SDK. `build.ps1` searches its listed `vcvars64.bat` locations. Adjust the script for another installation layout.
- An AMD GPU with AMF support for hardware recording tests. AV1 post-compression additionally needs `ffmpeg` with `libsvtav1` and `ffprobe` on `PATH`.

From the project root, run:

```powershell
.\build.ps1
```

The script compiles the Windows resource, initializes the Visual C++ environment, runs `blood check`, `blood lint`, and `blood test`, builds `BloodRec.exe`, and embeds the icon and version resources. Resolve failures and review warnings before submitting changes. The test suite includes configuration, CLI helpers, localization, and Studio layout checks. Also test the Windows UI and recording on hardware.

## Making changes

- Keep Blood effects explicit. When changing a native ABI struct or function in `native/bloodrec_win.h`, update its counterpart in `src/native.blood` as well.
- Update English and Portuguese UI text together. Test the toolbar language toggle, tray, and affected dialogs.
- Add or update relevant tests when changing configuration, rates, parsing, or layout. Exercise the Studio at small and wide window sizes, with preview enabled and disabled, after visual changes.
- For capture, encoding, or audio changes, make a short recording on supported hardware and check the resulting media and session log. The following commands record five seconds and display the log.

```powershell
.\BloodRec.exe --record-seconds 5 --source monitor --codec hevc --rc qvbr --preset economic --res 1080p --fps 60 --out test.mp4
.\BloodRec.exe --last-log
```

Review dropped frames, stalls, pool reclaims, and frame gaps in the context of the test workload. Remove temporary recordings before submitting. Test pause/resume, window and monitor capture, and audio when relevant.

## Reporting issues

Include reproduction steps, Windows version, GPU and driver version, and the affected application. For recording or performance issues, include the output of `BloodRec.exe --probe` and `BloodRec.exe --last-log` where available. Review logs and paths for personal information before sharing them.
