# VR Cockpit Align QR

Open **Barcode Cockpit Align.exe** on the PC. Enter MSFS 2024 VR in the pilot view of your chosen aircraft. Open the **VR Cockpit Align QR** toolbar button with the square-code icon. The desktop window has the same controls.

## First setup

1. Fix both 155 mm black squares to the room. Temporarily tape them up first. From your usual seat, you should be able to see all of A and all of B in turn with only a comfortable head turn. Either can be on the front wall. Keep at least 35 cm of horizontal center-to-center separation. Around 60–100 cm is a practical starting point if both are easy to see.
2. Select **Fresh barcode setup**. Listen for the Spacebar instruction. Sit normally and face straight along the cockpit. Press Space as many times as you need. Once the view looks right, select **Use this reset**. This keeps the position and heading from your last confirmed Spacebar press, so you can look at the panel to click.
3. Use the panel to move or turn the virtual viewpoint until the real yoke and both ends of the virtual instrument panel line up. **Change step** switches between coarse, fine and quarter-millimetre adjustments. Check the alignment with a small lean. Select **Cockpit aligned — scan cards**.
4. Listen for A, then B. Look at the whole square and hold still until the next instruction. When prompted, face forward, check the cockpit and select **Save alignment**. Replacing an existing barcode calibration requires this final save.

## A normal flight

The companion uses one saved seat calibration across all aircraft and liveries. You can restore alignment during any flight phase, including taxi and flight. Keep the companion running and use the VR pilot view with MSFS unpaused. Keep MSFS in the foreground. Face forward and press **Spacebar** when ready. MSFS recenters. Look at A, then B as instructed. When you hear “Both cards read successfully,” face forward in your normal seat and hold still. The restore recenters MSFS again to measure and apply the correction. The panel says **Aligned** when the correction is active.

Each new Spacebar press starts a restore, even after a successful alignment. During a restore, release and press Spacebar again to discard the current readings and restart at A. Wait for the new voice prompt while the previous scan closes or a camera command finishes. Holding Spacebar counts as one press. **Stop capture** cancels a pending restart. **Restore from cards** in the toolbar also starts a restore.

Setup and normal restores both use the full scan of about 5.6 seconds per card after detection. Keep looking at each card until the voice prompts you to move. The Quest camera stops after each pair of scans.

The desktop companion counts Spacebar presses received while MSFS is in the foreground. If you hear no prompt, check the count and the panel message. Each press gives the pilot view and VR tracking up to five seconds to settle. If the count stays the same, click the MSFS window on the PC and press Space again. The counter resets when you close the companion.

## On this PC

The QR edition uses its installed OpenXR layer, Virtual Desktop with Stage tracking, and the USB-authorized Quest reader. Keep Virtual Desktop in front inside the headset. The companion updates an older reader over USB on restore. A brief switch to the reader and back is part of each pair of scans. Keep the companion open or minimized to use Spacebar for another restore. If you close it after aligning, the OpenXR layer keeps the fixed cockpit offset for the current VR session.

The QR companion keeps its calibration in **data/barcode-profile.json** beside the EXE. The previous saved copy is **data/barcode-profile.bak**. The PC processes each scan in memory. Camera images stay on the Quest and the reader clears its temporary measurements after scanning. After moving either card relative to the cockpit, complete a fresh setup.

For barcode alignment, keep **Center to play space (Stage tracking)** enabled in Virtual Desktop. You can turn off **Forward tracking data to PC**.

If B needs a forward lean, move or angle it toward your seated eye position before calibrating. If a scan fails, the panel reports the stage that failed. Retry from the cockpit. A change of tracking origin during setup requires a fresh setup.
