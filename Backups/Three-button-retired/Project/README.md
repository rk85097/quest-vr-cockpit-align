# VR Cockpit Align

A native Windows x64 utility for aligning the PMDG 737-800 captain's virtual cockpit to a fixed physical replica using Quest 3 and Virtual Desktop.

Approve your own Spacebar reset, fine-tune the cockpit in the MSFS panel, and touch three fixed guides twice. Each touch gives you five seconds to place your right index finger and a half-second hold until the beep. Two placements at each guide must agree within 5 mm. Two fresh VR entries qualify the initial alignment. Each verification entry and normal flight uses one round of **Three buttons**. Virtual Desktop needs **Forward tracking data to PC** enabled. The pilot previously verified the single-round enrollment build. Physical accuracy with the printed guides and repeat-touch enrollment awaits a headset test.

**Folder-only installation:** Open [the installed workspace app](workspace-install/1.0/VRCockpitAlign.exe) to inspect the setup wizard and offline Quick start. This copy uses a registry substitute under workspace-install. It does not activate a layer in MSFS.

**MSFS toolbar panel:** The [toolbar package](MSFS-Package/vr-cockpit-align-panel) is installed in the active Community folder on this PC. Start the updated live utility, enter the parked cockpit and select **VR Cockpit Align** from the simulator toolbar. The [user guide](docs/UserGuide.md) covers setup, adjustments, verification and recovery in the headset.

**Single-file distribution:** [VRCockpitAlign.exe](dist/VRCockpitAlign.exe) contains the application, OpenXR layer, manifest, SimConnect client, private client dependencies, toolbar package ZIP, guide and notices. A live installation registers an implicit OpenXR layer in the current user's Windows registry and installs under LocalAppData. The owner authorized that installation for this PC.

The Debug and Release automated suites passed. The installed simulator loader discovered the layer in the live registry and in an isolated test hive. Physical alignment, real recenter behavior, VDXR reprojection and simulator performance await on-rig acceptance. No verified cockpit profile is shipped.

- [User guide](docs/UserGuide.md)
- [Architecture, dependencies, licensing and reproducible build commands](docs/Architecture.md)
- [Installed environment and parked validation procedure](docs/RuntimeValidation.md)
- [Test report, H1–H16 status and release checksum](docs/TestReport.md)
- [Authoritative implementation specification](docs/ImplementationPlan.md)

The C++20 source is under src. The vendored public headers and licenses are under third_party. The build uses MSVC, Python 3 and Node.js. It reuses the pinned MSFS 2024 SDK 1.8.2 client when available, or extracts it into the project from Microsoft's SDK archive.

