# Building VR Cockpit Align QR

Use this guide in a **source checkout**. For normal installation, follow the [Windows instructions](../README.md). These steps build a release without installing anything into MSFS or onto a headset.

## Windows x64 prerequisites

Use a short writable checkout path. Open Windows PowerShell in the repository root.

- Visual Studio 2022 with Desktop development with C++, MSVC v143 x64 tools and redistributable files, a Windows SDK, and C++ CMake tools for Windows.
- 64-bit CPython 3.11 including Tk, pip, venv and the Windows Python launcher. The packaged release uses Python 3.11.9. Windows `curl.exe` and `tar.exe` must be available.
- [MSFS 2024 SDK](https://docs.flightsimulator.com/msfs2024/retail/programming-apis/simconnect/simconnect-sdk/) with SimConnect. Set `MSFS2024_SDK` to the SDK root if it differs from `C:\MSFS 2024 SDK`. This folder must contain `SimConnect SDK\include\SimConnect.h` and `SimConnect SDK\lib\static\SimConnect.lib`.
- JDK 17 with `JAVA_HOME` set to its root. Install Android SDK Platform 34, Build Tools 34.0.0 and Platform Tools. Set `ANDROID_HOME` to that SDK root. The build uses `adb.exe`, both `AdbWin*.dll` files and `NOTICE.txt` from `platform-tools`.
- Internet access for Python wheels, ZXing Core 3.5.3 and video library source archives. Native dependency headers and the SPB table are already included.

## Build

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\Build.ps1
```

To select an interpreter without the Windows launcher, append `-Python "C:\path\to\python.exe"`. The script verifies the vendored files, prepares a virtual environment, builds the native x64 helpers and Quest reader, runs the native and companion tests, and bundles the panel, runtime and installer. The two outputs in `release\` are `Cockpit-Align-Windows-x64.zip` and its `.sha256` file.

**Keep your signing key private.** The first local build creates `BarcodePOC\build\test-signing.p12` and `BarcodePOC\build\signing-password.local`. Back up both securely before cleaning the build directory. Reuse them when updating your own reader. Android blocks in-place updates signed with a different key. A fork will use its own signing key. Never commit these files or include them in a download.

## Check a release

Extract the new ZIP into an empty, disposable directory. The installer check runs the bundled startup check and exercises installation, repair, conflict handling and removal using isolated paths, a simulated registry and a simulated reader. It leaves its test files in the extracted directory. Never point this check at a live installation.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\tests\setup.ps1 -ReleaseDir "C:\VR\ExtractedTest"
Get-FileHash .\release\Cockpit-Align-Windows-x64.zip -Algorithm SHA256
```

Compare the digest with the adjacent `.sha256`. For a hardware check, follow the README on a separate test setup. The offline checks cannot verify headset permissions, camera tracking or the live simulator.

## Source map

| Directory | Contents |
| --- | --- |
| `BarcodeEdition` | PC companion, alignment workflow, voice prompts, toolbar, launcher and packaging |
| `BarcodePOC` | Active Quest reader, scan processing and Windows helpers |
| `src`, `tests`, `third_party` | Native layer, test sources and pinned dependencies |
| `installer`, `scripts` | Windows setup, removal and release tools |
| `print` | Ready-to-use PDFs and 3MF files |

To regenerate the PDFs, install `reportlab` in your build environment and run `python scripts/print_cards.py`. The script reads the two 25 × 25 patterns from `BarcodePOC/android/CardCorners.java`. It produces individual A4 sheets and a two-page PDF with 6.2 mm cells. The prebuilt PDFs need no Python installation.

## Publishing a build

Keep first setup short. Show only the steps most users need and put optional drivers, manual paths and recovery steps under Troubleshooting.

Keep the source tree, license, third-party notices and print files together. Leave generated files, private keys, local data and `release/` out of the repository. Attach the ZIP and checksum to a GitHub Release. Keep the ZIP intact so the installer, print files, notices and corresponding source archives travel together. Review [third-party terms](../THIRD_PARTY_NOTICES.md) for your build and update notices and sources if your dependencies change.
