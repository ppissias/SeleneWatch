# Feature-76 · Shadows and moving silhouettes

Offline comparison, 12 December 2026, Windows x64 Release at `ecc3659`. **Keep one-frame Shadows and investigate a supplementary motion check.** Of 180 four-frame injections, the aligned K = 12 detector recovered 77. Adding a three-frame path recovered 121. The 44 extra crossings appeared on the third or fourth frame. The stricter path added no trigger frames to the seven controls below, but had only 171 seconds of usable input. These data cannot establish a nightly false alarm rate.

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

At 30 fps the ISS recording has 33.3 ms per frame. The combined mean fits, but its 95th percentile exceeds the interval. This is a risk for live capture. No camera drops were measured. Test a bounded search that reuses the standard detector's residuals before considering a live option. Compare it to the independent references here because additional reference protection can change later measurements. Keep the standard path available on crowded frames and on single-frame crossings.

## Repeating the comparison

The manual CLI checks use fresh output directories. Repeat with K = 8 and with `--filter-lunar-artifacts` for the other settings. The motion experiment ran in an isolated probe and is unavailable in the live application.

```powershell
SeleneWatchCli scan test_data/iss/iss_lunar_transit_1080p.ser --watch shadows --scan-only --stabilize --k 12 --output out/shadow-check
```

All test positions below are zero-based. Each depth is a separate trial at the same site. The ISS painter models 8% exposure smear. Scale its velocity by the chosen fraction divided by 0.08 while advancing the centre by the full velocity each frame. On the lunar disk, attenuate only the estimated light above 18 ADU by scaling each rounded drop by max(0, intensity − 18) / intensity, leaving zero unchanged. Real limb positions shift slightly, so ingress and egress describe the planned paths.

- **Moon_171311.ser.** Start at 80, 120, 160, 200, then repeat 160 frames later. Use x = 250, 420, 710, 825 respectively and y = 240 for the first four, 620 for the second four. Lengths 12, 18, 26, 36 pixels, horizontal steps 15, 30, 50, 80 pixels and vertical step 6 pixels. Smear 8% then 32%. Depths 12, 18, 25, 35, 50, 75%. Single-frame checks start at 60 then every 40 frames through 460, initial centre (649.970, 486.599), length 36, velocity (25, 4), 8% smear and depths cycling through 25, 45, 70, 90%.
- **iss_lunar_transit_1080p.ser.** Eight starts at 130 + 45j for j = 0…7. Same lengths, steps and smear, x = 460, 540, 680, 550 repeated twice, y = 400 then 650. Four more starts at 700, 780, 860, 940 with (x, horizontal step) = (273, 32), (366, −32), (1158, −32), (1062, 32), y = 540, vertical step zero, length 20 and 8% smear. Depths 4, 8, 12, 18, 25, 40%.
- **Moon_203806.avi.** Start at (850, 440), frames 60 + 75j + 14k. Velocities (12, 9), (−36, 27), (48, −64) for j = 0…2. Use (length, smear) = (14, 5%), (14, 24%), (30, 5%), (30, 24%) for k = 0…3. Depths 12, 20, 30, 45, 65%.
- **Edge stress.** Frames 75, 120, 165, 210, 255, 300, 345, 390 alternate x = 1192 and 7 on the stepped crop. Use y = 480, length 12, velocity (0, 30), 8% smear, depths 25 and 70%.
