# Installed-runtime validation

## Inventory on 29 November 2026

| Item | Observation |
| --- | --- |
| Operating system | Windows x64, reported display version 26H2, build 26300.9974 |
| MSFS 2024 | Steam app 2537590, build ID 26385953, FlightSimulator2024.exe 1.9.24.0 |
| Simulator loader | openxr_loader.dll 1.1.43.0 alongside the simulator. SHA-256 B81800CD9D33AF6407982B0BD63FFB86E64E9DCB2FC20B3C5A0C5C7DC96E7B90 |
| PMDG | Installed pmdg-aircraft-738 manifest reports PMDG Simulations, 737-800, package 4.0.76 |
| Virtual Desktop | Streamer 1.34.25.0. Live system registry selects the bundled VirtualDesktopXR manifest. Runtime DLL file version 1.1.0.0, SHA-256 F31354F1A4B3C9C850E8BA3608098DEFF8E6ED62823E327B4E5B5E1E1BE5DE45 |
| Visible registered implicit layers | Virtual Desktop Oculus compatibility layer, implementation 6, enabled in the machine hive, and VR Cockpit Align enabled in the user hive. The actual chain inside MSFS and any optimizer injected by other means require a live trace. |
| Live XR / flight | Live SimConnect reported the PMDG 737-800 PAX BW HD title, its PMDG preset, and the on-ground flag. The owner reported Ready and the aircraft in the panel. A local snapshot also showed the companion waiting for the focused XR session. No physical alignment or performance result was recorded. |

The actual simulator loader discovered the generated absolute-path layer manifest in a process-private, on-disk test hive and respected its disabled value. This exercises the installed loader's discovery path. After the owner authorized live installation, that loader also enumerated XR_APILAYER_NOVENDOR_vr_cockpit_align from the real per-user registration. The toolbar package is installed in E:\MSFS2024\Community\vr-cockpit-align-panel. The workspace-installed application can be opened for inspection.

After a separate Virtual Desktop disconnect the owner recentered the Quest facing approximately 90 degrees away from the cockpit. On reconnect and MSFS VR entry, the physical and virtual cockpit disagreed. The owner confirmed that Center to play space (Stage tracking) was checked. The local event log recorded a room or tracking change. The verified profile was intact and had no saved dock. The angle describes the owner's facing direction, not a measured OpenXR stage rotation. A disconnected recenter cannot be reconstructed from one subsequent head pose.

A local enumeration through the simulator's OpenXR loader returned 34 supported extensions. No persistent spatial-anchor, marker tracking or camera-frame extension was advertised. Windows device enumeration found a network printer/scanner and no webcam. Meta documents headset-side camera access through Horizon OS Android Camera2 with camera permission. The Windows controller implementation requires a fixed physical Touch controller and a stable active pose in the simulator. [Meta camera access](https://developers.meta.com/vr/documentation/native/android/pca-native-overview/)

## Unresolved observations

There is no on-rig evidence yet for which MSFS query consumes a manual Spacebar recenter, which axes the documented reset changes, whether it clears earlier translations, or whether entering VR reuses a running session. During the parked check the MSFS process remained alive in 2D while the layer DLL was absent. On a later load its earlier module-local instance counter could repeat. The corrected layer allocates a Windows locally unique identifier per instance so a fresh instance with the same PID and session and entry counters is distinguishable. On the next live VR entry the companion logged alignment applied with the PMDG aircraft tracked in VirtualDesktopXR. The pilot confirmed this entry and the following entry through the verification workflow. The companion then saved the verified profile. Independent physical measurements remain outstanding. Within one instance, the tool recognizes xrBeginSession as a genuine activation. A retained session producing only focus transitions will conservatively require a manual restore or further integration based on a trace. Stage persistence across Quest relocalization, optimizer ordering, camera sign, absolute alignment and actual simulator/VD frame timing remain unmeasured.

The code requests the documented pilot view type and index, camera state/substate, aircraft file and title, dialogue state, simulation activity, on-ground flag and speed. The pilot approves the observed camera index. In the live measurement the combined camera packet and the independent ground-speed request agreed with the SDK STRING256 title, five INT32 fields and one packed FLOAT64 at byte 276. Actual reset writability and its visual effect still need the parked recenter check. [MSFS camera variables](https://docs.flightsimulator.com/msfs2024/flighting/programming-apis/simvars/camera-variables/) · [VDXR capabilities](https://github.com/mbucchia/VirtualDesktop-OpenXR/wiki/Developers) · [OpenXR specification](https://registry.khronos.org/OpenXR/specs/1.1-khr/html/xrspec.html)

## Parked validation session

The live companion and Community toolbar package are installed. A physical headset session is needed for the remaining checks.

1. For the performance comparison, collect a baseline with this layer disabled before simulator startup. Record the scenario, package/build versions, world scale, headset refresh, cable mode, hands, SSW, active optimizers and VD performance display. Record baseline captures with the layer disabled.
2. Re-enable the installed layer for the comparison and restart MSFS. Use the wizard to confirm the actual aircraft, ordinary captain view, headset stage setting, active runtime and tracking. Compare transparent operation with the unregistered baseline.
3. Capture separate bounded traces for VR entry, manual Spacebar from different yaw and XYZ positions, and a known camera-arrow displacement. Label each local export with the action, visible displacement and measurement uncertainty. Record whether STAGE or LOCAL changes, whether the app creates a reference offset, which query preceded it and its XrTime. Repeat with the documented SimConnect reset. Check whether all translation axes and yaw return to the same baseline. If the machine signature disagrees with what the pilot sees, keep automatic alignment off.
4. Tune the paired strategy at multiple fixed references. Measure residual position in millimeters and yaw in degrees. If two points separated by a known baseline L have transverse discrepancies d1 and d2, atan2(d2-d1, L) gives a small-angle yaw estimate. Record the ruler resolution and parallax uncertainty. Repeat from several head positions. Compare the transient strategy only if it produces a comfortable and deterministic native reset.
5. Run H3–H13 in TestReport.md. Vary head yaw by at least ±30° and change seat height/lean. For any retained-session VR toggle, compare wait/begin/end, projection submissions and session events before choosing a new entry signal. Verify focus blips and headset sleep remain distinguishable. Use the timed three-button workflow to measure the cockpit after a change of room coordinates.
6. For H14, collect three matched ten-minute runs per baseline and selected configuration and a representative flight of at least 60 minutes. Keep the owner's normal SSW, include parked and flight segments and record frame times, p95/p99, dropped frames and subjective stutter. Measure the QPC instrumentation overhead separately. Repeat individually with each optimizer actually used and record effective order. Do not change third-party configuration without the owner's explicit choice.

The software transaction and the physical panel check are separate results. Record each independently. The acceptance target is 2–3 mm and at most 0.15° across reference points and entries. Report the measured errors if that target is missed.

### Historical testing of the retired wall dock, 30 November 2026

In the parked PMDG, the installed VirtualDesktopXR session continued to supply fully tracked native VIEW-in-STAGE poses with the Quest off the pilot's head. The first printed-dock capture and the next capture straddled three STAGE-origin changes and cannot measure reseating error. A later placement was excluded when the pilot reported incomplete seating.

Two explicitly confirmed placements in the same origin differed by 4.58 mm, 0.705° yaw and 1.46° total rotation. A subsequent stationary measurement differed from those by 3.77 mm / 0.578° yaw and 2.12 mm / 1.272° yaw. That last measurement was requested without confirmation of a full removal and reseat. Each of the three windows had 75 tracked poses spanning 2.05–2.08 seconds. Maximum positional spread within a window was 0.32–0.44 mm. These observations measure native tracking at the fixture. Registration at the real autopilot panel and display still needs a seated physical check.

The headset changed STAGE when moved between the fixture and the pilot. This experimental workflow was retired. The replacement keeps the headset on throughout.

### Three-button hardware check

On 30 November at 11:17 local time, the Virtual Desktop runtime logged both `XR_EXT_hand_tracking` and `XR_EXT_hand_tracking_data_source` requested for MSFS. The parked 737-800 PAX BW HD session reached FOCUSED with fresh headset tracking and reported optical hand tracking available. To check the actual MSFS session, wear the Quest, enter the parked captain view, select **Tools → Test index fingertip**, and rest the right index lightly on one real control for five seconds. The companion logs either the measured spread or the rejection reason. The sensor test leaves the seat uncalibrated. After it succeeds, use the first-setup and daily procedures in the [user guide](UserGuide.md). Measure visual error separately at both ends of the MCP and at the PFD.


At 11:17–11:18 local time, three ten-second tests reported no optical right hand. The runtime had opened the tracker. The pilot found **Streaming → Forward tracking data to PC** disabled in the headset and enabled it for the next attempt. When diagnosing the same symptom, check that option and **Input → Hand tracking** in Virtual Desktop, set the controllers down, and test in the focused parked cockpit. The controller pointer can stay hidden. [Hand tracking setup on a Quest with Virtual Desktop](https://virtualrealcockpit.com/manual/08)


At 11:23:30 local time, the first retry with tracking forwarding enabled returned a tracked right index tip. The maximum spread from its mean was 0.319212 mm over the capture sample. The pilot independently confirmed that the test worked. This establishes live optical fingertip acquisition in the parked MSFS cockpit. Repeated touches, three-point fit accuracy and actual cockpit overlay error require separate measurements.


On the same day the pilot approved the manual baseline and fine-tuned the parked cockpit. Enrollment began at 09:26:33 UTC and accepted all three points by 09:27:03. After distinct VR re-entries, the companion applied the first measured alignment at 09:28:20 and the pilot confirmed at 09:28:41. A manual recenter notification preceded the second three-point sequence. The second alignment applied at 09:29:30 and the pilot confirmed at 09:29:39. The active profile then contained three positions and the new physical verification timestamp. The separate offline Quest recenter and complete simulator restart cases remain open.
