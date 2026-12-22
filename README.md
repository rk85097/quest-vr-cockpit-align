# VR Cockpit Align QR

Line up your MSFS 2024 cockpit with your real controls. Save your seat once and restore it in any aircraft with **Spacebar** and two QR cards.

**You’ll need** MSFS 2024 working in VR on 64-bit Windows, a Quest 3 with passthrough, Virtual Desktop and a USB data cable.

<p align="center">
  <img src="docs/vr-cockpit-align.gif" alt="VR Cockpit Auto-Alignment Demo" width="100%">
</p>

[First setup](#first-setup) · [Every flight](#every-flight) · [Troubleshooting](#troubleshooting)

## First setup

### 1. Download and print

From **GitHub Releases → Latest → Assets**, download **`Cockpit-Align-Windows-x64.zip`**. Choose **Extract All** to a writable folder such as `C:\VR\CockpitAlign`.

Choose one option from the `print` folder.

- **Paper** — [Print both cards](print/Cockpit-Wall-Targets-A4.pdf) on separate white A4 sheets at **Actual size (100%)**. The scale line should measure 100 mm. [A only](print/Cockpit-QR-A.pdf) · [B only](print/Cockpit-QR-B.pdf)
- **3D print** — Print [A.3mf](print/Cockpit-QR-A.3mf) and [B.3mf](print/Cockpit-QR-B.3mf) in black and white at original size.

Check that each black pattern measures **155 × 155 mm**. Keep the white border. Mount the cards flat, at least **35 cm apart** horizontally, center to center. You should see each whole card without leaning.

### 2. Connect and install

1. In the Meta Horizon phone app, select your Quest under **Menu → Devices → Headset settings**. If **Developer Mode** is off, enable it and restart the headset. [Get developer access](https://developers.meta.com/vr/documentation/native/android/mobile-device-setup/?device=QUEST)
2. On the PC, set Virtual Desktop Streamer’s **OpenXR runtime** to **VDXR**. In the headset, enable **Virtual Desktop → Streaming → Center to play space (Stage tracking)**.
3. Close MSFS and the companion. Connect the Quest by USB and run **`Install.bat`**. Press **Enter** to confirm each correct path. [Wrong or missing path?](#troubleshooting)
4. Allow **USB debugging** in the headset when prompted. Only authorize a trusted PC. Press **Y** on the PC to install **Cockpit QR Test** and grant camera access.

### 3. Save your seat

1. Open **`Barcode Cockpit Align.exe`**. Connect through Virtual Desktop, load a flight and enter the unpaused VR pilot view.
2. In the MSFS toolbar, open **VR Cockpit Align QR → Fresh barcode setup**. Face forward, press **Spacebar** when prompted, then choose **Use this reset**.
3. Line up the virtual yoke and panel with your controls. Use **Change step** for finer adjustments.
4. Choose **Cockpit aligned — scan cards**. Look at **A**, then **B**, holding still until each voice prompt (about six seconds per card). Face forward, check the view and choose **Save alignment**.

## Every flight

Keep the companion running, USB connected and MSFS in focus. You can restore in any flight phase from the unpaused VR pilot view.

1. Face forward and press **Spacebar** or choose **Restore from cards**.
2. Look at **A**, then **B**, following the voice prompts.
3. When both cards are read, face forward and hold still through the automatic recenter until you see **Aligned**.

Press **Spacebar** again to restart at A. **Stop capture** cancels. Restore after re-entering VR. Repeat fresh setup if you move a card or your physical cockpit.

## Troubleshooting

### Quest missing or unauthorized

Check Developer Mode, use a USB data cable and disconnect other Android devices. Put on the headset and accept **Allow USB debugging**. The file access prompt is separate. Press **Enter** in setup to retry.

If Windows still can’t detect the Quest, download and extract the [Meta Quest ADB driver for Windows](https://developers.meta.com/vr/downloads/package/oculus-adb-drivers/). Right-click `android_winusb.inf`, choose **Install**, reconnect the Quest and retry.

### Wrong or missing path

Press **N** to skip an incorrect suggestion. Paste the full path when asked.

- **Simulator** — In Steam, choose **Manage → Browse local files** and locate `FlightSimulator2024.exe`. Include the filename.
- **Community folder** — In MSFS 2024, use **Marketplace → My Library → Settings → Open** to find the [active Community folder](https://flightsimulator.zendesk.com/hc/en-us/articles/17046732768796-3rd-party-add-ons-and-Community-folder). Copy its path and close MSFS before running setup again.

### No voice prompt

Click the MSFS window on the PC, unpause in VR pilot view and press **Spacebar**. Check the companion’s keypress count and the MSFS VR recenter binding. Allow five seconds for tracking to settle.

### Camera permission or scan error

In the headset, open **Library → Unknown Sources → Cockpit QR Test → Start card measurement (8 min)**. Allow both camera permissions, choose **Stop reader** and return to Virtual Desktop. Check the print size, lighting and visibility of all four corners.

### Missing toolbar or layer

Check the simulator and Community paths, VDXR and Stage tracking. Close MSFS and the companion, rerun `Install.bat` to repair missing files, then restart MSFS. If the paths changed, uninstall the old version first. The desktop companion also has the alignment controls.

### Existing installation or signature conflict

Back up `data`. Use the previous installation’s removal instructions before switching. If Android reports a signature mismatch, remove the old reader from the Quest first.

### Alignment shifted

Check card placement, seat, tracking origin and the selected pilot camera. One calibration is shared across aircraft and liveries. Models and camera presets may differ.

## Updates and removal

Back up `data` beside the EXE. It contains `barcode-profile.json` and the previous `barcode-profile.bak` when available. Close MSFS and the companion before updating or removing.

- **Update** — Run the old `Uninstall.bat`, extract the new ZIP into a fresh folder, copy `data` beside the new EXE and run `Install.bat`. You can keep the reader for updates from the same signer.
- **Remove** — Run `Uninstall.bat`. If setup installed the reader, you can also remove the matching copy from the connected Quest. Setup preserves the extracted folder, calibration and modified toolbar files.

<details>
<summary>Compatibility, installed files and privacy</summary>

The reference setup uses Steam, Quest 3 and VDXR. Microsoft Store installations and Quest 3S are unverified. Setup uses Windows PowerShell 5.1 and `tar.exe`.

Setup installs the toolbar in `Community\vr-cockpit-align-qr` and the OpenXR layer under `%LOCALAPPDATA%\Programs\VRCockpitAlign\1.0`. It records the simulator path in `HKCU\Software\VRCockpitAlign` and registers the layer in `HKCU\Software\Khronos\OpenXR\1\ApiLayers\Implicit`. The runtime extracts beside the EXE.

The Quest reader processes images on the headset and sends measurements and timing over USB. Normal scans clear temporary measurements and stop the camera. The reader is debuggable for local USB access. Keep your calibration files private.

</details>

## Source and license

[Build from source](docs/BUILD.md) · [Third-party notices](THIRD_PARTY_NOTICES.md)

The [PolyForm Noncommercial License 1.0.0](LICENSE) permits personal use, forks, edits and sharing for permitted noncommercial purposes. Include the license and required notices. Commercial use requires separate permission.
