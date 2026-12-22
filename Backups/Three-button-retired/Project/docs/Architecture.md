# Engineering notes

## Cockpit-mounted reference

The optional mount uses the right Touch controller as a rigid reference on the cockpit. The layer observes the simulator's successful Touch profile suggestions for the right grip and aim poses. During an explicit check, enrollment or restore it reads a right-hand action space against its private natural STAGE. It can create an identity-offset space for the simulator's existing action, or remove the simulator's creation offset from a matching application space. Measurement requires the active Touch profile, tracked position and orientation, and a stable sample window. The layer never submits bindings or syncs action sets on behalf of MSFS. It has no controller sampling loop during ordinary flight.

Enrollment pairs the measured controller pose with the calibrated head target. Each restore derives the new target as current controller pose × inverse(saved controller pose) × saved target. The target then enters the qualified native-reset and paired-space path. The saved pair is immutable during automatic restores. The optional profile field stores grip or aim so a restore cannot silently substitute the other pose. A misplaced but level mount, controller emulation and tracking bias still require physical checks. MSFS action availability on a particular rig is exposed through **Check right controller**.

The Windows loader on this machine reported 34 runtime extensions, including no marker-camera or persistent spatial-anchor API. Quest passthrough camera access for a printed marker would require a separate camera-permissioned application and a validated coordinate transfer to the live simulator. No headset camera is requested by the mounted-controller path.

## Build and package

Use Windows 11 x64, Visual Studio 2022 with Desktop development with C++, the Windows SDK and the MSFS 2024 SDK. The build also needs Python 3 and Node.js 20.1 or later. It reuses the pinned SimConnect client from the workspace or a matching installed SDK. On a clean machine it downloads Microsoft's SDK archive and extracts two verified files inside the workspace. From the source folder, run:

```powershell
.\scripts\Dependencies.ps1
.\scripts\Build.ps1 -Configuration Debug -BuildDirectory build-debug
.\scripts\Build.ps1 -Configuration Release -BuildDirectory build-release-clean
```

The build script discovers Visual Studio with vswhere, uses its CMake, directs temporary build files into the selected build tree, builds the tests and runs CTest. Release copies the exact tested executable into dist. To restore a missing vendored dependency from its pinned upstream commit, run `.\scripts\Dependencies.ps1 -Restore`.

With CMake on PATH, the equivalent targets are:

```powershell
cmake --preset windows-x64
cmake --build --preset release
ctest --preset release
cmake --build --preset release --target package_exe
```

CMake builds the layer and private SimConnect client first. Embed.cmake hashes the payloads, generates a resource file and embeds the binaries, private CRTs, manifest template, offline guide, licenses and digest table into the Win32 EXE. The EXE and layer use the static CRT. The application delay-loads a private client that links the pinned SDK's static SimConnect library using its required release dynamic CRT. Windows system libraries suffice to start the distribution EXE. The client, its three Microsoft CRT dependencies and the layer are extracted before live use. The embedded hashes detect accidental corruption. The personal build is unsigned.

The workspace installation command is intended for this source delivery. Run from the project root after a Release build:

```powershell
.\dist\VRCockpitAlign.exe --install-workspace "$PWD\workspace-install"
```

The installed workspace copy detects the marker next to it on launch. It uses its own registry substitute and data directory, and opens the wizard in preview. Normal per-user installation is an explicit choice in the distribution EXE. It requires permission to create a live HKCU entry and files under LocalAppData. Neither mode changes simulator files, aircraft files, the active OpenXR runtime, VD settings or third-party layer settings.

## Dependencies and licensing

| Component | Exact input used |
| --- | --- |
| Khronos OpenXR-SDK | 1.1.49, commit `977f6675bc0057d5a54ed290cb5c71c699b1c0ab`. Three generated headers vendored. Apache-2.0 license included. |
| nlohmann/json | 3.12.0, commit `55f93686c01528224f448c19128836e7df245f72`. Amalgamated header and MIT license included. |
| Microsoft Flight Simulator 2024 SDK | SimConnect header and x64 static client from Microsoft SDK 1.8.2. The installed SDK 1.5.7 predates the native CommBus functions. PreparePanelSDK.ps1 pins and verifies both files. Static library SHA-256 `52D0E3BE2577BC9E2BA99BC91768D48DD99FADB25BBAF74BF84C1DF3AE87FA87`. |
| Visual Studio | Community 2022 17.14.7, MSVC 19.44.35211, platform toolset v143, Windows SDK 10.0.26100.0, CMake 3.31.6-msvc6. Private Microsoft CRT payload from VC Redist 14.44.35112. |

Microsoft retains its rights to the licensed SDK client and unmodified VC redistributables. The SDK's installed SimConnectClient.props selects the static client library for x64. This package was built for personal use on the owner's licensed target. The VDXR runtime, layer template, Motion Compensation, PassthroughForge and the simulator loader are not bundled. [OpenXR SDK](https://github.com/KhronosGroup/OpenXR-SDK/tree/977f6675bc0057d5a54ed290cb5c71c699b1c0ab) · [JSON source](https://github.com/nlohmann/json/tree/55f93686c01528224f448c19128836e7df245f72) · [SimConnect SDK](https://docs.flightsimulator.com/msfs2024/retail/programming-apis/simconnect/simconnect-sdk/) · [SDK terms](https://docs.flightsimulator.com/msfs2024/flighting/introduction/sdk-eula/) · [Visual Studio redistribution](https://learn.microsoft.com/en-us/visualstudio/releases/2022/redistribution)

## Simulator toolbar

The toolbar is a Community package with one HTML view, stylesheet, script, icon and compiled InGamePanels registration. The build-time property IDs come from the MSFS 2024 Common propdefs. The position-dependent text table comes from spb2xml24 commit `e1b73e197b4decf6f17567f590424fb3725b1fae`, with the upstream license in third_party/spb. The deterministic builder emits a folder and ZIP. The EXE embeds the ZIP and extracts it into its own install directory. [Property format](https://github.com/vectorial287/spb2xml24/blob/e1b73e197b4decf6f17567f590424fb3725b1fae/docs/FORMAT.md)

The simulator's HTML toolbar calls the native desktop engine through the official JavaScript-to-SimConnect CommBus API. Opening the panel starts one status request every 750 ms while the link is responsive. Closing the panel ends its timer and releases the listener. Each action carries a short-lived, single-use ticket bound to the current pilot view, runtime entry and workflow. Desktop controls and toolbar controls use the same workflow. Camera writes still require its fresh parked-cockpit and tracking checks. The render-path DLL is unchanged by this feature. [Microsoft CommBus API](https://docs.flightsimulator.com/msfs2024/retail/programming-apis/simconnect/api-reference/communication/communication-api/)

## Spaces and reset transactions

Coordinates use meters in right-handed OpenXR STAGE, +X right, +Y up and -Z forward. Quaternions use x, y, z, w. T_A_B maps B into A. The application persists the upright reference K and captures a fresh R at each qualified baseline. Viewpoint translation moves K in the opposite direction along fixed cockpit axes. Yaw changes K's orientation about its own position.

The default candidate engine uses paired spaces. For an app stationary space B, the layer measures its full pose in native STAGE, including the application's creation offset. It creates a private STAGE space at inverse(F) × T_S_B, with F = R × inverse(K). Both stationary arguments of space locates are routed through the current generation. VIEW, hand and action poses remain physically tracked. Stereo views and composition submissions use the same paired base. This preserves the runtime's physical eye pose and native prediction. The renderer, swapchains, layers' images, depth and FOV are untouched. The layer also implements the transient variant G = K × inverse(H), with an independent one-second active deadline enforced at frame boundaries. The native variant is available for deliberate parked testing. Automatic use is restricted to the paired strategy with a verified profile and qualifying signature.

During setup, a nonmasking MSFS Space input notification requests one tracked VIEW-in-STAGE sample at the layer's latest predicted frame timestamp. The layer keeps that reference in memory and invalidates it on session, focus, reference-origin or mapping changes. The companion also checks the pilot camera and aircraft. Approving uses this reference, or a read-only sample at approval when the pilot confirms the same posture. With a prior mapping M and upright reference R, the native baseline is M × R and the initial target is R. Approval preserves M, including an already-adjusted cockpit. A later nudge composes the correction from that baseline. On verification and restore, the desktop workflow clears the previous mapping after a tracking check, arms the layer and requests a fresh simulator camera sample and dialog state. The layer records a reset marker, then the desktop sends one CAMERA REQUEST ACTION value of 1. A candidate observation requires an app-facing tracked view query followed by an app-created LOCAL or STAGE reference while armed. It samples raw center-head tracking at that query time. Later restores must reproduce the calibrated reference-space type. The wizard additionally requires visual confirmation over two distinct VR entries. This sequence is a testable hypothesis for the installed simulator. A reference creation may be unrelated to a reset. HRESULT, elapsed time and a successful fake-runtime test cannot establish the model on the rig.

The parked manual mode uses the owner's existing VR binding and visual acknowledgement. It compares tracked poses before and after the reset to reject movement. Automatic entry is disabled for this mode. Simulation camera offsets from past arrow nudges are unobservable in XR. Calibration starts only after the pilot confirms a reproducible captain-camera baseline. If this simulator preserves a native offset or ignores an axis, establish the real model from traces before qualifying automation.

## Dispatch, concurrency and recovery

The loader calls the exported negotiation function. Downstream instance creation advances the layer chain. Instance identity, an exact approved MSFS executable path and runtime properties determine interception. Other processes receive downstream functions directly apart from instance bookkeeping. The runtime worker communicates through a local-only, current-user-SID named pipe. The app verifies the pipe server PID. Messages have fixed size, protocol version, simulator PID, instance/session/entry generations, monotonic request ID and expiration. A slow or broken client cannot block an XR call. The desktop's message loop owns SimConnect, including asynchronous exceptions.

Four bounded mapping banks retain current and previous generations. A reader pins its bank through the downstream call. Publication happens during a frame boundary. Predicted display times, begin-frame association and the calling thread's frame identify overlapping generations. An unassociated worker querying an ambiguous time during a transition causes a compatibility failure. Obsolete handles are retired after submission and readers complete. Application space registry capacity is 96 stationary spaces. Batch requests support 128 handles and submissions support 32 layers. Unsupported extensions, chains and capacity limits block correction. Transparent dispatch preserves downstream errors. New extension support requires a trace and routing test.

The ordinary path has no additional private locate calls after completion. An active persistent mapping survives loss of the UI. A finite tracking probe or fingertip capture samples only during its transaction. Bounded diagnostics are off by default. The trace stores up to 4096 records for up to ten seconds. Its CPU records use QPC, exclude the intercepted downstream call interval, and include diagnostic overhead. The local export contains the counter frequency and raw ticks. Trace event values follow the Event enum in src/core/protocol.hpp. CPU records identify the function in detail and place local elapsed ticks in a and excluded downstream ticks in b.

Valid STAGE transitions re-express a session anchor with inverse(P) × K. Persistent transforms are conjugated into the new frame. LOCAL changes rebuild the paired bases at the runtime's change time. An unknown relation, a missed sequence or invalid tracking requires verification.

Profiles are bounded schema-versioned JSON. Writes use a temporary file, flush, then atomic replacement. Verified calibration is backed up. Uncommitted edits are held in memory. A changed simulator or XR signature, runtime build, camera index or aircraft model prevents automatic restore. Exact physical aircraft or room changes that preserve these identifiers require the user to revalidate. Session activation is conservatively counted at xrBeginSession. Focus loss, missed frames and camera switches do not increment it. RuntimeValidation.md describes the unresolved retained-session case.

The offline harness links the production dispatch and controller with a fake XR downstream and injects SimConnect test functions only in WorkflowTests. PackageTests uses the distributed EXE's actual resources, the production installer and the installed MSFS loader with process-private Windows registry hives backed by workspace files. UiTests exercises the packaged Win32 entry point, keyboard-accessible wizard, offline guide and absent-hardware gate.


Three-button enrollment measures two rounds in raw STAGE coordinates. Each guide needs two independently placed means within 5 mm. A mismatch retries that guide and requires an observed lift of at least 15 mm from the last touch before remeasurement. The closest agreeing pair is averaged into the existing profile format. Verification entries and daily restores measure one round. A change of tracking context discards partial enrollment.

The selected simulator instance requests the hand tracking and hand data source extensions. Each touch allows 5 seconds for placement. The layer then takes tracked optical index-tip readings at distinct predicted frame times for at least 500 ms, with a minimum of ten samples and a maximum radius of 3 mm from the mean. Only a same-guide retouch reads during placement to detect the lift. The tracker is released on completion, abort or session loss. The panel displays the placement deadline and the hold cue independently of its status poll.

The saved centers must span at least 30 cm horizontally, with all edges at least 12 cm and a minimum triangle altitude of 6 cm. On restore the companion estimates yaw about gravity by least squares in the horizontal plane and maps the saved centroid to the measured centroid in three dimensions. Each residual must be at most 12 mm. The resulting transform carries the original target into the new STAGE. A fresh parked camera and the existing observed native reset transaction gate application. Verification and daily restores keep the original centers and target. No joint queries run during ordinary flight. See the [OpenXR hand tracking specification](https://registry.khronos.org/OpenXR/specs/1.1/man/html/XR_EXT_hand_tracking.html) and the [data source extension](https://registry.khronos.org/OpenXR/specs/1.1/man/html/XR_EXT_hand_tracking_data_source.html).
