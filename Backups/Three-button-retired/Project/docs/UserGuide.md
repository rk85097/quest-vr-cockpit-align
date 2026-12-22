# VR Cockpit Align

## First launch

For folder-only inspection, open workspace-install/1.0/VRCockpitAlign.exe. Its installer files and registry substitute stay under workspace-install. It does not connect to the simulator. The single distribution file is dist/VRCockpitAlign.exe. Live operation needs a per-user installation and OpenXR registration. Use Install for live VR only when you intend to permit those changes. Exit MSFS first. A normal installation puts the EXE, CockpitAlignLayer.dll, layer.json, CockpitSimClient.dll and three private Microsoft Visual C++ runtime DLLs in %LOCALAPPDATA%\Programs\VRCockpitAlign\1.0. Only its own manifest is registered in the current user's 64-bit OpenXR implicit-layer key. Run the simulator under your ordinary Windows account. The setup wizard shows the detected simulator path and lets you select FlightSimulator2024.exe if discovery fails.

Use your usual Quest 3 cable connection to Virtual Desktop. Choose VDXR as the OpenXR runtime in Streamer. In the headset, open Virtual Desktop > Streaming > Advanced Options and enable Center to play space (Stage tracking). Keep your usual hand passthrough and SSW settings. Retain the same Quest room and boundary, lighting and MSFS world scale. Confirm the headset setting in the wizard. [Stage setting reference](https://www.passthroughforge.com/getting-started.html)

## Use the MSFS toolbar in VR

The **VR Cockpit Align** toolbar panel controls the running desktop utility. Before the first flight, close MSFS, install the updated distribution EXE for live VR, and copy the complete `vr-cockpit-align-panel` folder from `MSFS-Package` into the active MSFS Community folder. The package's `manifest.json` must sit directly inside that folder. The EXE also supplies `vr-cockpit-align-panel.zip` in its installation directory. Extracting that ZIP into Community is an equivalent installation method. On the inspected Steam installation the Community folder is `E:\MSFS2024\Community`. Installation outside the project requires the owner's permission. Restart MSFS and start the utility, which can stay in the tray.

In the parked PMDG 737-800, enter VR, bring up the normal in-flight toolbar and select the crosshair icon for **VR Cockpit Align**. If it is hidden, check the toolbar's panel list. Use the simulator pointer to operate the panel. Move it beside the PFD so the comparison points stay visible.

### First setup with three buttons

1. Wear the Quest throughout. In the parked captain view, face parallel to the real cockpit and press **Spacebar** once. Open **Flight → Set up alignment → Use current alignment**. If the panel reports that the Spacebar pose was recorded, you can turn to read it. Otherwise hold the same position and heading while you approve.
2. Use **Fine tune** to align the PFD edge and both ends of the autopilot panel. Lean slightly and compare a reference at another depth. Approval preserves your manual reset. The first nudge applies your adjustment.
3. Select **Record three buttons**. Choose three fixed guides in a wide triangle, with two at least 30 cm apart horizontally. Touch guides **1 → 2 → 3**, then repeat **1 → 2 → 3** with the same bare right index fingertip. At each guide, you have **5 seconds to place your finger**. Look toward it and **hold still for 0.5 seconds until the beep**, then lift. Each guide needs two independently placed touches within **5 mm** of each other. When a pair disagrees, the panel starts a fresh countdown for that guide. Lift your finger about 2 cm in view of the headset and reseat it. The wizard keeps the other guides and saves the mean of each agreeing pair.
4. During the first setup only, switch MSFS to 2D and re-enter VR from a different head pose. Open **Flight → Three buttons** and repeat those touches. After alignment, compare both ends of the autopilot panel and the display edge while leaning. If they match, select **Confirm this entry → Yes, they line up**. Repeat once on a second distinct VR entry. The second confirmation saves the new seat and its three physical references. Keep the companion running throughout enrollment.

**Tools → Test index fingertip** checks one touch without changing the camera. The headset must supply optical hand joints to VDXR. A pointer, hand passthrough image or emulated controller alone cannot supply the measurement. After a missed capture, look toward the hand and choose **Retry this point**. A changed tracking origin requires restarting the sequence. If the three measured centers disagree with the saved shape, check the order and touch all three again.

- If **Waiting for VR Cockpit Align** persists, check that the updated live utility is running and reopen the toolbar panel. **Waiting for the OpenXR layer** means that the desktop link answered. Check live installation and restart MSFS. Workspace preview supports offline inspection only.

## Park and establish the camera baseline

Park the PMDG 737-800 at a gate. Use the ordinary captain Pilot view and enter VR. Leave quickviews, instrument views and the simulator menu. Confirm the detected aircraft title and captain view. Start with the default unmodified captain camera. Undo any previously saved camera translations using the simulator's normal camera controls and verify the same baseline can be reproduced after VR re-entry. A cockpit-view reset and a VR recenter are separate commands.

Face parallel to the physical cockpit, sit at your usual height and press your normal MSFS Spacebar recenter once. Hold that pose through the simulator reset and check the result. In **Flight → Set up alignment**, select **Use current alignment**. Approval reads a tracked pose and preserves the viewpoint and any correction already active.

When the panel says **Spacebar pose recorded**, you can turn to read the panel before approving. The companion observes the simulator's Spacebar notification and requests one pose at the corresponding predicted XR frame. If the panel asks you to keep the same head position and heading, return to the pose you used for Spacebar and approve while steady. This also works with a different recenter binding. An explicit nudge or **Preview recovered reference** applies the first change.

On later verification entries and deliberate restores, the native strategy requests a fresh simulator recenter and checks for a tracked view query followed by a matching reference-space creation. The first verification establishes the reference-space type and the second must reproduce it. The stationary manual restore option asks you to use your binding and confirm its visible result.

## Align the panels

Use widely spaced PFD and MCP edges to set yaw. Then line up the left and right MCP knobs, the PFD edge and a third reference at another depth. Controls move the virtual pilot viewpoint in fixed cockpit axes. Yaw pivots at the reference head. With calibration armed, the default modifier is Ctrl+Alt. The window identifies the active modifier and any conflicts.

| Key with active modifier | Action |
| --- | --- |
| F8 | Restore while parked |
| F9 | Pause or resume future automatic alignment |
| F10 | Enter fine tuning or cancel it |
| Left / Right | Move viewpoint left / right |
| Down / Up | Move viewpoint down / up |
| Page Up / Page Down | Move forward / back |
| Home / End | Turn viewpoint left / right |
| F7 | Cycle 10 mm and 1°, 1 mm and 0.1°, 0.25 mm and 0.025° |
| Backspace | Undo |
| Enter | Record three buttons when aligned, or confirm a verification entry |

Use the desktop buttons for the same movements. Reset tuning returns to the starting reference. Cancel restores the previous preview. Verify the overlay while leaning forward, sideways and turning. Check stereo, hand passthrough, reprojection and an overhead or pedestal reference if modeled. If different depths disagree, check world scale, IPD, model dimensions and physical construction. Step size indicates adjustment resolution.

Qualifying all three guides starts verification. Exit and re-enter VR twice, varying your head yaw and sitting position. On each entry use one round of three touches, then check the physical alignment. Only the final confirmation writes the verified profile. Previous calibration is retained in profile.json.bak. Enable auto-align and Windows startup independently.

## Daily use

Enter VR in the parked captain view. Open **Flight → Three buttons**. Touch guides **1 → 2 → 3 once**. At each guide, place your right index finger during the five-second countdown and hold still for half a second until the beep. After the third valid touch the companion requests the native MSFS recenter, observes its baseline, and applies the recovered cockpit position. Keep the headset on. Spacebar and fine-tuning are setup steps. Check the real controls and fly. Existing profiles work with their original guide locations. Use first setup when you mount new guides.

The profile preserves the original three-point calibration across restarts. New measurements locate those controls in the current tracking coordinates. If your Quest recenters or the view shifts during a flight, park and run **Three buttons** again. Finger sampling ends as soon as the transaction completes.

## Other reference options

### Fixed right Touch controller

Secure the right Quest controller to a stationary part of the physical cockpit. Use a rigid holder that seats it in the same position and angle. Keep its tracking features visible to the headset. Use the left controller or mouse for the toolbar. Reserve the mounted controller for alignment. Moving the holder or emulating that controller with a hand can give a plausible but wrong result.

1. In the parked captain view, select **Tools → Check right controller**. Keep the controller awake and still. A successful check reports the spread of a short measurement. The check leaves your view and profile untouched.
2. Establish correct physical alignment once. If the room is already wrong and you have no previous mount measurement, use the ordinary alignment setup. While the controls match, select **Fine tune → Save mounted right controller**, then **Verify alignment**. Both verification entries use the controller. If the saved calibration is already applied and visibly matches, use **Tools → Save mounted right controller** directly.
3. Leave automatic alignment enabled. Each eligible parked VR entry measures the controller in the current room coordinates. The companion issues the MSFS reset automatically while you wear the headset. You can enter looking sideways. A later restart reads the same controller-to-cockpit relationship from the profile.
4. If measurement fails, wake and reseat the controller and bring it into view. Select **Flight → Restore alignment**, or **Retry this entry** during verification. The tool checks tracking, stability and tilt before starting the reset. A sideways slide or yaw change of the mount itself can escape those checks. After moving the holder, establish the correct overlay again and register it there.

For the first on-rig test, compare panel edges after ordinary re-entry, then after disconnecting Virtual Desktop and recentering the Quest facing sideways. Repeat after restarting MSFS. Leave Spacebar alone during these checks. With mounted automatic alignment enabled, a detected MSFS Spacebar press in the parked captain view also requests a fresh controller measurement and restore. Pause automation first if you intend to change the calibration manually. **Tools → Remove controller reference** returns the app to room verification.

## Diagnostics and recovery

- Waiting for simulator or layer. Confirm the actual MSFS 2024 executable, start the app before VR, and restart the simulator after installing or enabling the layer. Check that VDXR is the active runtime and launch MSFS without elevation.
- Waiting for tracking. Confirm Stage tracking in the headset and an unobstructed, normally awake headset in a focused VR session. Setup requires both STAGE and VIEW.
- Wrong aircraft or camera. Use PMDG 737-800, the verified pilot camera index, a parked aircraft and a running simulation. An old or ambiguous aircraft/camera reading prevents reset.
- Reset timed out. Verify the actual VR binding, collect a trace while using it once, and use the manual baseline if needed. Simulator command delivery alone cannot certify consumption.
- A new build, room change or tracking loss can require verification. Restore while parked. If coincidence varies with depth, check geometry and scale.
- Optimizer problems. Record active layer order and test individual configurations with your normal SSW and passthrough. Any change to a third-party layer is your choice. Enable or disable only this utility from its own window.
- Diagnostics captures up to ten seconds or 4096 records. Use Export trace after capture to save a local JSON file. The app sends nothing automatically. Retain sim/runtime versions, the actions you performed and the physical result alongside the file when sharing it.
- Profiles, backups, bounded logs and diagnostic exports are under %LOCALAPPDATA%\VRCockpitAlign in live use. Import and rollback require fresh verification.
- To rescue a bad session, use Disable layer, then restart MSFS. The loader also supports the process environment variable DISABLE_VR_COCKPIT_ALIGN=1. Repair and Uninstall are available in Tools. Exit MSFS before replacing or removing files. Uninstall offers to keep calibration. The distribution EXE supports --repair, --disable-layer, --uninstall and --diagnostics.

## Physical acceptance

Use a ruler or grid at repeatable marked panel edges. Record uncertainty, maximum position error and yaw across multiple viewpoints. The targets are 2–3 mm and at most 0.15°. Check at least ten varied VR entries, three sim restarts, three VD reconnects and three headset reboots. Compare matched baseline, transparent and active runs with normal SSW and optimizer settings. Full acceptance conditions and results are in docs/TestReport.md in the source folder.

