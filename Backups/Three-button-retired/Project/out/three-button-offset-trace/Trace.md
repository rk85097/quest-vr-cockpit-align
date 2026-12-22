# Post-recenter three-button restore

**30 November 2026, Israel time.** The companion completed six restores between 11:36:33 and 11:39:54. Two occurred in the final VDXR session, at 11:39:21 and 11:39:54. The observed sequences contain no tracking rejection or failed reset. The pilot reported a small physical overlay offset after a Quest recenter. The Quest system action itself was outside the companion's observation.

## Retained measurements

| Item | Result |
| --- | --- |
| Verified profile | Byte-identical to the profile checked at the five-second upgrade |
| Last fitted seat target relative to the enrollment coordinates | −348.3 mm X, +51.7 mm Y, +354.8 mm Z, for a total of 499.8 mm, and +5.564° yaw |
| Second visually confirmed setup entry | Its target was 2.23 mm from enrollment coordinates, with a yaw change of −0.193° |
| Native reset | Expected LOCAL reference-space signature and captain camera index 1. The companion retained an observed native baseline and reported the restore applied. |
| STAGE counter | Zero both at touch-sequence start and in the final retained session state. It cannot report what happened offline. |

The compared seat targets are expressed in their respective tracking frames. Their difference measures the change the app accounted for. The physical overlay error was not measured. The final requested target, applied seat and retained session anchor matched. Each restore starts from the original three-button enrollment.

I read the named pose fields from the companion after VR had exited. Relinking the original Release objects reproduced the exact installed executable. The retained profile fields matched the active profile on disk. [Retained companion fields](last-companion-state.json) · [Restore events in UTC](restore-events-utc.log) · [VDXR log in local time](runtime-1139.log)

## Offline replay

The replay uses the production fitting function and the actual enrolled points. The individual fingertip measurements from the reported restores were cleared after each fit. Applying the inferred translation and yaw to the enrolled buttons in software and fitting the resulting points recovered the retained seat target within 0.0001 mm. This checks the math for a pure change of room position and heading.

The widest horizontal span of the enrolled buttons is 376 mm. The seat lies 652 mm horizontally from their center. Moving just the third simulated measurement 5 mm in the current Z direction changed the calculated seat by 5.89 mm and heading by 0.592°. The largest residual at any button was 1.69 mm, within the app's 12 mm consistency limit. Shifting all three measured positions by the same 5 mm shifted the seat by 5 mm with nearly zero residual. These are sensitivity examples. Neither shift was observed during the pilot's attempt. [Replay output](offline-replay.txt)

## What remains open

The app captures VDXR's optical index-tip joint center. Within-touch stability says little about repeatability between touches or room origins. The fit estimates translation and yaw. Changes in contact angle, a common hand-position bias, or a small difference in room tilt could leave a residual. MSFS could also establish a slightly different camera baseline from the head pose the companion associates with its reset. VDXR logged an inferred eye height of 1.309 m for LOCAL space. There is no matched fixed-head measurement identifying a height error. [VDXR reference-space implementation](https://github.com/mbucchia/VirtualDesktop-OpenXR/blob/6da20fe478e331c05672243fd82a9a1500cd39f5/virtualdesktop-openxr/space.cpp#L595-L630)

A one-minute status observer has been built and checked offline. It sends only status queries and was not started in the simulator. A future controlled comparison can record two restores in one tracking origin and one after a Quest recenter, along with the pilot's observed direction and approximate offset at two landmarks. This captures the accepted point means when observed, their fit residuals, and the native-reset baseline. A common bias still needs a physical reference to detect.

Diagnostics were confined to the project folder. The installed application, settings and saved calibration were unchanged.
