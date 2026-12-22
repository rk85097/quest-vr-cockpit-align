# VR Cockpit Align QR

Open **Barcode Cockpit Align.exe** on the PC. Enter MSFS 2024 VR in the parked PMDG 737-800 captain view. Open the **VR Cockpit Align QR** toolbar button with the square-code icon. The desktop window has the same controls.

## First setup

1. Fix both 155 mm black squares to the room. Temporarily tape them up first. From your usual seat, you should be able to see all of A and all of B in turn with only a comfortable head turn. Either can be on the front wall. Keep at least 35 cm of horizontal center-to-center separation. Around 60–100 cm is a practical starting point if both are easy to see.
2. Select **Fresh barcode setup**. Listen for the Spacebar instruction. Sit normally and face straight along the cockpit. Press Space as many times as you need. Once the view looks right, select **Use this reset**. This keeps the position and heading from your last confirmed Spacebar press, so you can look at the panel to click.
3. Use the panel to move or turn the virtual viewpoint until the real yoke and both ends of the virtual instrument panel line up. **Change step** switches between coarse, fine and quarter-millimetre adjustments. Check the alignment with a small lean. Select **Cockpit aligned — scan cards**.
4. Listen for A, then B. Look at the whole square and hold still until the next instruction. When prompted, face forward, check the cockpit and select **Save alignment**. Replacing an existing barcode calibration requires this final save.

## A normal flight

Select **Restore from cards** in the parked captain view. Look at A, then B as instructed. When you hear “Both cards read successfully,” face forward in your normal seat and hold still. MSFS recenters once. When the panel says **Aligned**, you can fly. You can select **Restore from cards** again after a Quest recenter or a new VR session.

The first restore for a calibration compares short and full readings from the same captures and uses the full readings to align. Once the results agree closely, subsequent restores can finish each card early. Keep looking at each card until the voice prompts you to move. A less steady reading uses the full measurement window. The Quest camera stops after each pair of scans.

## On this PC

The QR edition uses its installed OpenXR layer, Virtual Desktop with Stage tracking, and the USB-authorized Quest reader. Keep Virtual Desktop in front inside the headset. The companion updates an older reader over USB on restore. A brief switch to the reader and back is part of each pair of scans. After alignment you can close the companion. The OpenXR layer keeps the fixed cockpit offset for this VR session as you move your head.

The QR companion keeps its calibration in **data/barcode-profile.json** beside the EXE. The previous saved copy is **data/barcode-profile.bak**. The PC processes each scan in memory. Camera images stay on the Quest and the reader clears its temporary measurements after scanning. After moving either card relative to the cockpit, complete a fresh setup.

For barcode alignment, keep **Center to play space (Stage tracking)** enabled in Virtual Desktop. You can turn off **Forward tracking data to PC**.

If B needs a forward lean, move or angle it toward your seated eye position before calibrating. If a scan fails, the panel reports the stage that failed. Retry from the cockpit. A change of tracking origin during setup requires a fresh setup.
