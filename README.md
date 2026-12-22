# VR Cockpit Align QR

Open [Barcode Cockpit Align.exe](<BarcodeEdition/Barcode Cockpit Align.exe>) and use **VR Cockpit Align QR** in the MSFS 2024 toolbar. The [quick guide](BarcodeEdition/QuickStart.md) covers setup and normal flights.

The active build uses the Quest camera reader, the QR companion, and the native OpenXR layer. The retired three-button application is in **Backups**.

## Building on this PC

Use the x64 Visual Studio 2022 CMake preset. Run `cmake --preset windows-x64`, `cmake --build --preset release`, and `ctest --preset release`. The SDK client and pinned dependencies are already present. Run the QR regression suite with `BarcodeEdition/build/venv/Scripts/python.exe -B BarcodeEdition/check.py`, then run `BarcodeEdition/package.py` with that same interpreter to package the EXE.

The native Release build writes its DLLs and helpers to **BarcodePOC/output**. To register the QR layer again, run **BarcodeEdition/Install-QRLayer.ps1** in 64-bit PowerShell. On a new installation, pass the actual MSFS executable with `-SimulatorPath`.
