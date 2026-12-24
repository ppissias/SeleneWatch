# Feature-76 · Shadows and moving silhouettes

Offline comparison, 12 December 2026, Windows x64 Release at `ecc3659`. **Keep one-frame Shadows and investigate a supplementary motion check.** Of 180 four-frame injections, the aligned K = 12 detector recovered 77. Adding a three-frame path recovered 121. The 44 extra crossings appeared on the third or fourth frame. The stricter path added no trigger frames to the seven controls below, but had only 171 seconds of usable input. These data cannot establish a nightly false alarm rate.

The [shared search follow-up](#sharing-the-standard-measurements) tested the same idea with one detector reference and 20 more recordings.

## What was compared

The [older experiment](detector-baseline.md#shadows) painted the silhouette after registration. This scratch probe used the production [FrameStabilizer](../src/session/frame_stabilizer.cpp) and [detector](../src/detection/flash_detector.cpp) with automatic alignment, normal two-second learning and the shared-frame analysis call that retains the preceding image for limb checks. The unmodified replay ran continuously. Each trial copied the control's detector and alignment state immediately before the test window. The [ISS silhouette](../src/session/blip_injector.cpp) was painted onto a private copy of each native frame **before** alignment. No recording, time or application setting was changed.

- **Standard** uses the Shadows defaults of K = 12 and a 20-pixel minimum, with stabilization selected. Each new falling patch can trigger on one frame. The standard path keeps and labels suspected lunar artifacts unless filtering is selected.
- **Motion** runs a second Shadows pass with K = 6, six pixels minimum and lunar artifact filtering. It looks for a path through three consecutive frames. It skips a frame on reset, during learning, with a limited patch search, with more than 32 candidates or with any unchecked limb candidate. It ignores fresh reference strips, limb motion and boxes wider or taller than 96 pixels.
- **Path rule.** Use native bounding-box centres. Each step must cover 12–400 pixels, the second step must be 0.4–2.5 times the first, the turn at most 15 degrees and the largest patch area at most four times the smallest. No velocity or location from the injection plan enters this decision. The combined result keeps every standard trigger and accepts a qualifying path at its third frame.
- **Scoring.** A new standard candidate must peak on a pixel actually darkened by the injection. Each of the three motion peaks must do so in its own frame. Exclude trials with an unmodified candidate within one silhouette length of the test position. None of the 180 had a conflict in either pass. Count a crossing once and measure delay from its first injected frame. No trial changed lock state or hit the detector search limit. The largest measured shift difference from the control was 0.047 pixels or less.

## Results on injections

| Four-frame crossings | Trials | Standard | Direct K = 8, 20 pixels | Motion alone | Standard plus motion |
|---|---:|---:|---:|---:|---:|
| Drifting lunar terrain, Moon_171311 | 48 | 15 | 26 | 29 | 29 |
| Lunar disk, including ingress and egress | 72 | 46 | 57 | 55 | 56 |
| Diagonal paths, Moon_203806 | 60 | 16 | 27 | 28 | 36 |
| **Total** | **180** | **77** | **110** | **112** | **121** |

Trials at the same site share a background. The diagonal plan was run after fixing the stricter path rule. It varied size and speed independently. The 44 additional hits included 43 on the third frame and one on the fourth, about 67–165 ms after onset at the recorded rates. Nine standard hits would have been lost with motion alone. Of the 24 near-limb trials, the standard and combined counts were respectively 8 and 9 of 12 at ingress and 8 and 10 of 12 at egress.

On the first 120 trials, turning alignment off lowered standard recovery from 61 to 49. A supplemental path at K = 8 raised the aligned 61 to 69 with a 20-pixel minimum, or 75 with a six-pixel minimum. K = 6 and six pixels raised it to 85. Admitting the weak patches directly would have recovered 149 of 180 across all three plans, but produced 468 candidates on the 1,219-frame ISS control alone.

**Single-frame stress test.** On Moon_171311, repeat the historical 11 positions in time using the first frame's brightness-weighted centre plus the clean production shift. Unaligned K = 12 recovered 5, aligned K = 12 recovered 8 and aligned K = 8 recovered 10. Frame 60 at 25% depth still failed at K = 8. The weak pass saw it, but a one-frame silhouette cannot form a three-frame path. The combined detector therefore retained 8 of 11. The same counts occurred at the fixed initial camera coordinates.

## Unmodified controls

| Replay | Standard searched seconds | Usable motion seconds | Standard peaks | Standard with lunar filter | Frames with a path |
|---|---:|---:|---:|---:|---:|
| Moon_171311 | 25.20 | 25.10 | 0 | 0 | 0 |
| ISS lunar transit 1080p | 38.57 | 38.00 | 12 | 12 | 9 |
| NASA lunar ISS 2019 with lead-in | 6.40 | 2.70 | 7 | 7 | 0 |
| Copernicus | 57.37 | 55.40 | 1 | 0 | 0 |
| Moon_203806 | 14.37 | 14.26 | 0 | 0 | 0 |
| 2015-03-24, 19:53:31 recording | 17.87 | 17.73 | 4 | 0 | 0 |
| 2015-03-24, 19:54:48 recording | 17.87 | 17.73 | 6 | 0 | 0 |

Usable motion time sums the source intervals ending on frames where all three consecutive frames passed the coverage checks. It totals 170.92 seconds against 177.65 seconds searched by the standard detector. Some footage is repeated. Grouping trigger frames separated by at most 0.5 s gave four unclassified groups outside the two known crossings. All 11 peaks in those groups were labelled as fresh reference strips. The existing lunar filter removed them and preserved both crossings and all standard injection recoveries. A real shadow crossing a new strip could also be suppressed. The test did not establish that all 11 were false.

The production CLI and probe agreed on every candidate frame and peak coordinate across the 1,219 frames of `iss_lunar_transit_1080p.ser`. K = 12 found frames 583–594 only. Direct K = 8 added five earlier peaks even with the lunar filter enabled in the probe. The weak path confirmed the real crossing first at 585. On the NASA sequence, the standard detector triggered on all five crossing frames, 50–54. The weak path abstained there. It encountered one limited frame and 4,774 unchecked peaks out of 5,038 overall. The ISS disk input had 93 unchecked weak peaks and Copernicus had five.

**Why the stricter rule matters.** Initially we allowed 8–180 pixels per frame and took up to 64 checked patches, even on crowded frames. That linked three patches near x = 706 ending at frame 1062 outside the known ISS crossing. It also reported paths at 53, 55 and 56 on NASA, where the actual ISS moved about 300 pixels per frame. We changed the speed range and skipped crowded or unchecked frames. Those choices used these data, so the clean result needs independent validation.

**Simulated guide corrections.** A 1,200-pixel-wide crop of Moon_171311 alternated between x offsets 48 and 56 every 15 frames. It produced one recentering and no control triggers. Sixteen one-frame injections near the newly revealed edges yielded only two standard recoveries with filtering on or off. Filtering suppressed one fresh patch while another patch still caught that shadow. Actual mount corrections, atmospheric conditions and the timing of real ingress and egress were not independently labelled.

## Processing cost

A separate C++ timing pass shared one registration step between the two detector references and included the path test. It reproduced every standard peak, per-frame weak candidate count and motion trigger frame from separate replays. The standard time ends before the weak pass. Measurements cover searched frames in one run and exclude reading, drawing, clip writing and test injections.

| Input | Standard mean / p95, ms | Combined mean / p95, ms |
|---|---:|---:|
| Moon_171311 | 7.24 / 8.59 | 13.62 / 15.83 |
| ISS lunar transit 1080p | 12.00 / 20.54 | 24.01 / 39.88 |
| NASA lunar ISS 2019 | 23.14 / 27.36 | 52.83 / 67.17 |

At 30 fps the ISS recording has 33.3 ms per frame. The combined mean fits, but its 95th percentile exceeds the interval. This is a risk for live capture. No camera drops were measured. This motivated the shared search below. A second detector protects its own reference, so removing that reference could change later measurements.

## Sharing the standard measurements

**Phase 3 follow-up, 12 December 2026.** The offline prototype kept all 77 standard recoveries and added the same 44 crossings as the second detector. Longer replays revealed chance alignments of weak patches as a risk. Requiring stable alignment and a steadier path removed all eight additional trigger frames on 20 more recordings. The tighter check also missed one extra injected crossing on a new recording. Keep the live settings unchanged while testing more sessions.

### How the shared search works

The probe collects falling pixels at K = 6 during the standard detector's scan. Both paths use the same brightness differences, noise estimates, masks and reference. Only the standard path updates and protects that reference. The second search groups adjacent pixels, including diagonals, requires at least six pixels and excludes fresh strips and patches that follow the lunar limb. A patch overlapping one from the preceding frame in reference coordinates counts as a continuation. Only new patches can start or extend the motion path.

The motion search skips the entire frame if it needs more than 4,096 pixels or 32 limb checks. It drops the path history at a gap in coverage, a reference reset or a recentering. The probe checked source frame numbers and increasing timestamps. The standard detector still runs on crowded frames, including all five frames of the NASA crossing.

### What changed after the longer replays

On the first eight additional recordings the [original path rule](#what-was-compared) added four trigger frames. Two involved a held alignment estimate during the eclipse recording. The other two passed with alignment locked, at frames 195 and 201 of `Moon_221154.avi`. Their middle positions missed the predicted positions by 20.4 and 13.3 pixels. The recordings have no ground truth for those candidates.

We then required **three locked frames** and a **middle position within eight pixels** of the linearly interpolated position between the first and last box centres. Use the fraction of elapsed source time at the middle frame. Keep the original speed, turn and area checks. Four pixels lost one of the original 44 additional crossings. Eight retained all 44. We kept eight fixed for the follow-up clips.

| Unmodified recordings | Frames | Standard seconds | Shared motion seconds | Locked motion seconds | Extra trigger frames before / after tightening |
|---|---:|---:|---:|---:|---:|
| Original seven | 2,857 | 177.65 | 171.44 | 171.44 | 0 / 0 |
| First eight archive clips | 7,388 | 481.00 | 475.72 | 254.69 | 4 / 0 |
| Three more archive clips | 1,916 | 198.97 | 197.43 | 197.43 | 1 / 0 |
| Eight more clips from the two difficult sessions | 3,633 | 175.57 | 167.94 | 154.63 | 3 / 0 |
| New injection background, unmodified | 403 | 19.92 | 19.81 | 19.81 | 0 / 0 |

The first eight clips included the 2013 ISS session, Moon_200059, Moon_165104, the September 2019 recording, Moon_180548, Moon_221339, Moon_232825 and Moon_221154. The next three were older FireCapture, ALCCD5 and K3CCD recordings. The follow-up from the two difficult sessions used Moon_220119, 220434, 220839, 221111, 231705, 231850, 233129 and 233223.

An extra trigger frame has a qualifying path and no standard trigger. On the 20 additional clips the original rule added five groups at the 0.5 s grouping interval. The tighter rule produced no paths at all there. The standard detector triggered on 50 frames. We cannot classify those as true or false. Of 875.45 seconds searched by standard detection, 626.56 seconds were eligible for locked motion. One 2013 recording never acquired lock, accounting for 210.43 seconds of the difference from shared motion. Across all 27 recordings, 66 frames exceeded the pixel budget and nine exceeded the limb budget.

On the real 1080p ISS crossing, the standard detector still fired on frames 583–594. The tighter rule confirmed motion at 586, 589 and 592. The first confirmation moved from 585 to 586. Even a real transit can show uneven steps in recorded frames.

### Recovery on a different background

On the original 180 four-frame trials, all standard peaks and first motion confirmations matched the two-pass replay. The combined result kept 8 of 11 single-frame tests on drifting terrain and 2 of 16 at the stepped crop edges. A new test on `Moon_220949.avi` varied duration, speed, size and smear. No test site conflicted with a control patch or reached the search limits.

| New crossings | Trials | Standard | With original path | With tighter path |
|---|---:|---:|---:|---:|
| Two frames | 20 | 1 | 1 | 1 |
| Three frames | 20 | 3 | 4 | 4 |
| Four frames, 8% smear | 20 | 2 | 5 | 5 |
| Four frames, 25% smear | 20 | 3 | 7 | 6 |
| **Total** | **80** | **9** | **17** | **16** |

The lost crossing started at frame 345 with 75% depth. Its closest matching patches missed the predicted middle position by 13.21 pixels for frames 345–347 and 8.87 for frames 346–348. A nine-pixel tolerance would recover it on the fourth frame. The closest locked path in the additional unmodified recordings missed by 12.12 pixels. This comparison used the test results, so nine pixels is a hypothesis for new data. The figures above retain the original eight-pixel tolerance.

To repeat, use starting positions and velocities (930, 400, 21, 15), (1150, 600, −73, −30), (1170, 380, −150, 60), (665, 570, 180, −50). For position j and table row k, both zero-based, start at frame 60 + 80j + 15k. Use length 24 and 8% smear for the first three rows, length 40 and 25% for the fourth. Use depths 15, 25, 35, 50 and 75%.

### Cost of the shared search

A Release probe timed two independent replay states on each input frame, alternating which ran first. Both included alignment, detection and reference updates. Only one collected weak pixels and applied the tighter path check. Timing excluded decoding, injection trials, drawing and recording. The baseline uses the same instrumented code with the extra search disabled. Across 12 paired replays, standard peaks, shifts and lock states agreed frame by frame. A separate calculation using the saved weak patches agreed with the C++ motion decisions on those controls and their injected trials.

| Recording | Searched frames | Standard mean / p95, ms | Standard plus tighter motion mean / p95, ms |
|---|---:|---:|---:|
| Moon_171311 | 462 | 8.22 / 11.54 | 8.42 / 11.77 |
| ISS lunar transit 1080p | 1,157 | 14.07 / 18.28 | 14.76 / 19.38 |
| NASA lunar ISS 2019 | 64 | 26.63 / 40.31 | 27.03 / 41.89 |

On the 30 fps ISS clip, one frame with motion enabled and none with it disabled exceeded 33.3 ms. In two separate runs the earlier two-pass prototype took 23.43 and 27.44 ms on average, with p95 of 30.54 and 40.27 ms. System load varied. These are replay measurements. They cannot establish a live frame rate or camera drop rate.

### Integrated detector checks

On 13 December 2026 the Windows x64 Release build reproduced the two recovery comparisons above. With stabilization on, standard detection recovered 77 of 180 four-frame injections. Enabling the eight-pixel motion rule raised that to 121. On the new 80-trial background the counts were 9 and 16. The 11 single-frame cases and 16 edge cases stayed at 8 and 2 respectively. Across the 27 unmodified recordings (16,197 frames), all 167 standard peaks matched the earlier controls. The integrated search added no motion-only triggers in 798.00 seconds of eligible three-frame windows. It skipped 1,762 individual frames after initial learning, including 1,273 without lock in the 2013 recording. A skip also breaks continuity for the following two frames. The two known ISS transits still triggered through standard detection. These are replays of the same data used in development.

To check the saved evidence, a separate CLI test used the first 120 frames of Moon_171311. On a private copy, set a 6 × 6 square to zero at y = 436 and x = 450, 490 and 530 on frames 80, 81 and 82. Set the standard minimum to 80 pixels and use K = 12 with stabilization. Standard detection found nothing. With enhanced detection on, the CLI saved one clip with onset 80, confirmation 82 and `shadow_method=motion`. All 120 frames and their SER timestamps matched the injected input byte for byte. A longer copy with the same crossing on frames 140–142 gave one event at every K from 11 to 14 in a three-second auto-tune watch.

### The night of 16 December 2026 (Feature-85)

A crossings watch of 81.6 minutes ran inside a Moon time-lapse (1280 × 960, K = 11.9, minimum 8 pixels, Enhanced shadows on, lunar artifacts kept). It saved 49 clips with 186 triggers. None was a crossing. On 24 December 2026 every clip was replayed frame by frame.

**What the triggers were.** 140 lay on the border of the stabilized view. Those pixels had been in view only a few times, so their noise was not known, and an ordinary change of brightness there counted as 20 to 40 times the noise. The other 46 lay on the edge of a crater's shadow. Seeing had moved the ground by a pixel or two for one frame, and bright ground was then in the shadow. No object was there.

**What was changed.**

- **Edge of the view.** With stabilization the detector counts for how many frames each pixel has been in view. A pixel is searched after five, is called new until it has about a second (or half of what has been learned so far), and is forgotten at the same pace when it leaves the view.
- **Moved ground.** A patch counts only when at least a quarter of the smallest patch is darker than *all* the learned ground within three pixels, by the threshold of the check. In a raw colour picture the pixels of the same colour within four pixels are compared. An object in front of the Moon is darker than the ground around it. A shadow's edge that moved is not.
- **Tracks in the report.** On the Moon, three or four dark patches on a line are a track only when they also keep one speed.

**Replay of the 49 clips**, with the settings of that night:

| | Triggers |
|---|---:|
| Recorded that night | 186 |
| Replayed with the detector before the change | 65 |
| After, artifacts kept and labelled | 4 |
| After, artifacts filtered (the new default) | 0 |

The replay starts anew with each clip, so it sees less than the night did. The 4 that stay are the ones that the standard check found on moved ground.

**What it costs.** The 180 four-frame crossings from the start of this page, drawn into the same recordings:

| | Standard | Standard plus motion |
|---|---:|---:|
| Before | 77 | 121 |
| After | 77 | 116 |

Five weak crossings of 121 are lost, all of them found only by the motion check: thin or faint ones close to darker ground. A first version of the test, stricter (all of the smallest patch, within two pixels), lost 13. The limits were chosen on these recordings, so other nights can give other numbers.

**Real crossings.** The ISS in the 1080p recording triggers on the same frames as before, 583 to 594, and with the motion check alone on 586, 589 and 592. NASA's lunar and solar transits and the Heigan recording trigger on the same frames as before. On the 80 mm recording of 13 December 2026 (no crossing known), 8 triggers became 2. Copernicus and the 8-inch recording of 16 December have none.

### Next test

Keep the tighter rule fixed. Test longer, independently recorded sessions with known guide corrections and real faint transits. Compare additional events per hour of eligible motion time, missed short crossings, time to first trigger and end-to-end frame losses. The later clips from the same two sessions share observing conditions. The injected silhouettes also follow straighter paths than some recorded transits. Both limit how far we can generalize from zero additional triggers.

## Repeating the comparison

The manual CLI checks use fresh output directories. Repeat with K = 8 and with `--filter-lunar-artifacts` for the other settings. The two-pass comparison ran in an isolated probe. For the integrated [experimental motion check](../MANUAL.md#enhanced-shadow-detection-experimental), repeat the command below with `--enhanced-shadows` and a fresh output directory. Compare `shadow_method` in the candidate rows and `skipped_shadow_frames` in the batch summary.

```powershell
SeleneWatchCli scan test_data/iss/iss_lunar_transit_1080p.ser --watch shadows --scan-only --stabilize --k 12 --output out/shadow-check
```

All test positions below are zero-based. Each depth is a separate trial at the same site. The ISS painter models 8% exposure smear. Scale its velocity by the chosen fraction divided by 0.08 while advancing the centre by the full velocity each frame. On the lunar disk, attenuate only the estimated light above 18 ADU by scaling each rounded drop by max(0, intensity − 18) / intensity, leaving zero unchanged. Real limb positions shift slightly, so ingress and egress describe the planned paths.

- **Moon_171311.ser.** Start at 80, 120, 160, 200, then repeat 160 frames later. Use x = 250, 420, 710, 825 respectively and y = 240 for the first four, 620 for the second four. Lengths 12, 18, 26, 36 pixels, horizontal steps 15, 30, 50, 80 pixels and vertical step 6 pixels. Smear 8% then 32%. Depths 12, 18, 25, 35, 50, 75%. Single-frame checks start at 60 then every 40 frames through 460, initial centre (649.970, 486.599), length 36, velocity (25, 4), 8% smear and depths cycling through 25, 45, 70, 90%.
- **iss_lunar_transit_1080p.ser.** Eight starts at 130 + 45j for j = 0…7. Same lengths, steps and smear, x = 460, 540, 680, 550 repeated twice, y = 400 then 650. Four more starts at 700, 780, 860, 940 with (x, horizontal step) = (273, 32), (366, −32), (1158, −32), (1062, 32), y = 540, vertical step zero, length 20 and 8% smear. Depths 4, 8, 12, 18, 25, 40%.
- **Moon_203806.avi.** Start at (850, 440), frames 60 + 75j + 14k. Velocities (12, 9), (−36, 27), (48, −64) for j = 0…2. Use (length, smear) = (14, 5%), (14, 24%), (30, 5%), (30, 24%) for k = 0…3. Depths 12, 20, 30, 45, 65%.
- **Edge stress.** Frames 75, 120, 165, 210, 255, 300, 345, 390 alternate x = 1192 and 7 on the stepped crop. Use y = 480, length 12, velocity (0, 30), 8% smear, depths 25 and 70%.
