# Three-button backup

The verified zip one folder up contains the original installer, source, toolbar package and calibration. **UserData** holds the settings as they were when the old companion exited. **Community** holds the actual package retired from MSFS.

To switch back in the future, close MSFS and both companions first. Open the original installer from the zip and use its installation or repair action to register its OpenXR layer. Copy the saved **vr-cockpit-align-panel** from **Community** into the simulator's Community folder. With the old companion closed, restore its profile and preferences from **UserData** into **%LOCALAPPDATA%/VRCockpitAlign**. Then launch the old companion and MSFS.

The two editions use the same OpenXR layer registration. Running **BarcodeEdition/Install-QRLayer.ps1** restores the QR layer if you switch back to barcode alignment. The QR calibration is under **BarcodeEdition/data**.
