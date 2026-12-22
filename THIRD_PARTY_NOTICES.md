# Third-party software

The [project license](LICENSE) covers the project's own work. The components below retain their respective licenses, copyrights, notices and permissions. Keep these notices, the license files and the accompanying sources with redistributed Windows packages.

## Native code, reader and device tools

| Component | Terms and credits |
| --- | --- |
| Khronos OpenXR headers | Khronos Group, [Apache 2.0](third_party/openxr/LICENSE). See the headers for additional license options. |
| nlohmann/json | Niels Lohmann and contributors, [MIT](third_party/json/LICENSE.MIT) |
| SPB text decoding table | [spb2xml24](https://github.com/vectorial287/spb2xml24) contributors, [MIT](third_party/spb/LICENSE) |
| ZXing Core 3.5.3 | [Apache 2.0](licenses/ZXing.txt) and [notices](licenses/ZXing-Notices.txt) |
| Android Debug Bridge and Windows USB support | Android Open Source Project and other contributors. See [Platform Tools notices](licenses/Android-Platform-Tools.txt) and the copy beside adb in the runtime. Build tools are obtained separately under the [Android SDK terms](https://developer.android.com/tools/releases/platform-tools). |

## Windows runtime

- CPython 3.11 and included libraries, including libffi and bzip2. See the [Python license bundle](licenses/Python.txt).
- [Tcl](licenses/Tcl.txt), [Tk](licenses/Tk.txt) and [OpenSSL](licenses/OpenSSL.txt).
- [PyInstaller](licenses/PyInstaller.txt) with its bootloader exception.
- [NumPy](licenses/NumPy.txt) including its bundled numerical libraries and runtime notices.
- [OpenCV Python](licenses/OpenCV-Python.txt) and [OpenCV third-party notices](licenses/OpenCV-Third-Party.txt).
- Microsoft Visual C++ runtime, Universal CRT and the linked SimConnect client are Microsoft components. Developers should review the [Visual Studio redistribution list](https://learn.microsoft.com/visualstudio/releases/2022/redistribution) and terms supplied with the [MSFS 2024 SDK](https://docs.flightsimulator.com/msfs2024/retail/programming-apis/simconnect/simconnect-sdk/) before distributing their builds. The development SDKs, simulator, headset firmware and Virtual Desktop are separate products.

## OpenCV video plugin

The Windows OpenCV wheel contains a dynamically loaded FFmpeg plugin. FFmpeg is copyright the FFmpeg developers and licensed under [GNU LGPL 2.1 or later](licenses/FFmpeg-LGPL.txt). See the [OpenCV plugin notes](licenses/OpenCV-FFmpeg.txt) and [FFmpeg licensing page](https://ffmpeg.org/legal.html).

The Windows ZIP includes `licenses/sources/` with FFmpeg 4.4.6, libvpx 1.15.2, AOM 3.12.1 and `OpenCV-build-sources.zip`. The latter contains the [OpenCV build scripts](https://github.com/opencv/opencv_3rdparty/tree/ea9240e39bc0d6a69d2b1f0ba4513bdc7612a41e/ffmpeg), [video wrapper sources](https://github.com/opencv/opencv/tree/e9f1da7e8e977a65b8bf8fe7ea8b92eef9171f19/modules/videoio), [OpenH264 1.8.0 API headers](https://github.com/cisco/openh264/tree/v1.8.0/codec/api/svc) and licenses. The repository keeps this smaller archive under `licenses/`. Packaging fetches the three larger archives using URLs and checksums in `scripts/video_sources.py`. No separate OpenH264 binary is included.

After the first extraction, close the companion to replace `runtime/<bundle-id>/_internal/cv2/opencv_videoio_ffmpeg4120_64.dll` with a compatible modified build. The project license does not restrict modification or reverse engineering for debugging modifications to the LGPL component.
