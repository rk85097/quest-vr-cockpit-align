# Dock setup and first verification attempt

30 November 2026, Israel time (UTC+02). The companion log uses UTC. The Virtual Desktop log includes its local offset.

| Local time | Recorded observation |
| --- | --- |
| 10:10:48 | Diagnostic dock sample had maximum spread 0.376 mm and 0.0263° while stationary. |
| 10:11:21 | First setup capture succeeded in STAGE origin 3. |
| 10:12:24 | The companion observed STAGE origin 4 without a usable continuous transform from origin 3. The wizard deferred dock pairing until after the seated adjustment. |
| 10:13:25–10:15:01 | The current view was approved. The companion acknowledged fine adjustments. |
| 10:15:37 | The wizard held the seat calibration as a candidate for verification. |
| 10:16:57 | VirtualDesktopXR initialized for FS2024 and reported that the simulator uses STAGE space. |
| 10:17:49 | During verification, the companion expired its measured dock estimate while waiting for the headset to return to the seat. |
| 10:18:53 | The running companion displayed zero of two entry confirmations and was waiting for the OpenXR layer. The previously verified profile still matched its pre-test SHA-256. |

The 10:17:49 message is shared by two paths in the installed workflow: a STAGE transition without a usable consecutive transform, or a newly raised recovery flag. The flag can also arise from transient invalid tracking. Overlapping reference-space events in the layer can mark a relationship unknown. The retained records do not distinguish these causes or report headset wear at that instant.

The companion was kept running to preserve the candidate. The captured event log, runtime log and companion status are alongside this timeline.

## Live repeat after the break

The status recorder observed the same MSFS process and companion. In one XR instance, session and entry, the dock operation completed at 10:49:06.554 with STAGE serial 1 while the runtime was VISIBLE. At 10:49:41.025 the runtime was FOCUSED and STAGE serial was 2. At 10:49:41.631 it was 3, and at 10:49:43.250 it was 4. Each had a distinct effective change time and `prior_stage_known=0`. The LOCAL serial stayed at zero. The recovery flag was already set before dock capture, which rules out a newly raised recovery flag alone as the explanation on this repeat. The first increment coincided with the displayed expiry message. The companion stayed at zero confirmed entries and the previously verified profile remained byte-identical.

The status sequence establishes the effective STAGE transitions seen by the companion. The separate event-ring reader lost its connection before pickup, so the raw incoming OpenXR events and any overlap in their handling were not recovered. The trace cannot attribute the unavailable transforms to the runtime or the layer individually.

[Timestamped status samples](../pickup-status-20261130-104749.jsonl)
