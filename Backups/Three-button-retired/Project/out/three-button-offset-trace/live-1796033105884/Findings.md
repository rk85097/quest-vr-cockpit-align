# Three-button restore comparison

30 November 2026, Israel time. The pilot performed three restores in the parked PMDG captain view. A and B shared a single MSFS VR entry and tracking origin. Between B and C, the pilot left VR, recentered the Quest and re-entered the cockpit. Each run used the existing five-second captures and the same enrolled profile.

| Run | Pilot's assessment | Application applied at | Largest spread during one accepted touch | Largest button error after fitting the saved triangle | MSFS reset observed and correction acknowledged |
| --- | --- | --- | ---: | ---: | --- |
| A | Slight offset | 12:08:23 | 1.54 mm | 9.85 mm | Yes |
| B | Big offset | 12:08:54 | 2.93 mm | 5.23 mm | Yes |
| C, after Quest recenter | Big offset | 12:09:34 | 1.22 mm | 6.44 mm | Yes |

## What changed in the same VR entry

A and B had the same OpenXR instance, session, entry, and STAGE and LOCAL change counters. The observed optical index-tip positions for buttons 1, 2 and 3 moved by 14.3, 4.1 and 18.3 mm between touches. The recorded distance from button 1 to button 2 changed by 10.8 mm. A rigid change in room origin or heading preserves this distance. At least part of the difference therefore entered through the three measured points. These measurements cannot separate the pilot contacting a different spot or angle from the runtime reporting a different fingertip position.

Running the production yaw-and-translation calculation on these two sets of points gives a change of 16.84 mm in the requested seat position and 1.138° in heading. In A's seat axes, the requested seat moved 15.69 mm right, 6.02 mm down and 1.16 mm backward. With a perfectly reproduced MSFS native reset, the fitted virtual locations of the three enrolled controls would differ between A and B by 9.92, 8.16 and 14.28 mm, respectively. These are predicted differences between fits. The pilot supplied a qualitative visual assessment.

The proper fit for each run was accepted. In A, button 3 initially failed the stillness check and the app accepted its retry. B had a smaller worst fit error even though the pilot saw a larger offset. A threshold based on the final fit error alone cannot distinguish these two visual outcomes. Within-touch stillness likewise cannot establish repeatable contact between runs.

## Native reset and the Quest recenter

Each run acknowledged a LOCAL reference-space creation following the native reset and then applied a correction. There was a second measurable difference. Between the first sampled head pose after the reset was armed and the head pose associated with the observed reference creation, the measured head heading changed by 0.005° in A, 3.055° in B and 0.812° in C. The sample intervals were 68–69 milliseconds. The corresponding head translations were 0.7, 7.0 and 2.4 mm. The recorder captured the app's chosen baseline. It did not capture the exact pose MSFS consumed internally. These changes show that the reset happened during movement on B and C, leaving an independent timing effect possible. They are not measurements of reset or overlay error.

C used a new OpenXR instance. The fitted heading changed by 9.31° from B to C in their respective tracking coordinates. Differences across these origins cannot measure the physical offset. Within the C transaction, both reference-space change counters remained at zero. The pilot saw the large offset on B before recentering and again on C afterward. These observations establish a repeatability problem and leave open whether recentering adds another error.

The recorder stopped after C. The active profile hash remained `93BFFA3EB1DC36A7FA16B1364D7E6AB54FEEE67B46130D86B1CD460A363B7A2A`. No application changes were made for these trials.

[Computed measurements](measurements.json) · [Companion events](windows.log) · [A](capture-1.csv) · [B](capture-2.csv) · [C](capture-3.csv)
